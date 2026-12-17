#include "app/window_loop.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>

#include "app/audio_out.hpp"
#include "app/frame_capture.hpp"
#include "app/game_assets.hpp"
#include "app/game_screen.hpp"
#include "app/screen_input.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "core/fixed_step_clock.hpp"
#include "fx/fx.hpp"
#include "input/touch_systems.hpp"
#include "match/autopilot.hpp"
#include "platform/sdl_context.hpp"
#include "platform/window.hpp"
#include "view/banter_layer.hpp"
#include "view/draw2d.hpp"
#include "view/font.hpp"
#include "view/touch_overlay.hpp"

namespace nuts_bolts::app {

namespace {

// 60 Hz is 16.7 ms a frame; past this a frame missed a vsync.
constexpr u64 SLOW_FRAME_NS = 25'000'000ULL;

// Smoothed per-frame timings for the window title (spec 3.7: measure the view side too).
struct RunningMean {
    static constexpr f64 WEIGHT = 0.05; // about the last 20 frames
    f64 mean = 0.0;
    bool isSeeded = false;
    void Add(f64 v) {
        mean = isSeeded ? mean + WEIGHT * (v - mean) : v;
        isSeeded = true;
    }
};

} // namespace

int RunWindowed(const WindowedOptions& opt) {
#ifdef SDL_PLATFORM_IOS
    constexpr bool TOUCH_DEVICE = true;
#else
    constexpr bool TOUCH_DEVICE = false;
#endif
    if (opt.hasTouchOverlay) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    }
    SdlContext sdl;
    if (!sdl.IsOk()) {
        return 1;
    }
    auto window = Window::Create(TITLE, WINDOW_WIDTH, WINDOW_HEIGHT);
    if (!window) {
        return 1;
    }
    // Without the font the game still runs, in SDL's ASCII-only debug font.
    const char* base = SDL_GetBasePath();
    const std::string fontPath = std::string(base != nullptr ? base : "") + FONT_FILE;
    const std::unique_ptr<game::Font> font = game::Font::Load(window->Renderer(), fontPath.c_str());
    game::SetUiFont(font.get());
    // Scripted runs (screenshots, recordings) render as fast as they can.
    const bool isUnthrottled =
        opt.screenshotPath != nullptr || opt.recordDir != nullptr || opt.videoPath != nullptr;
    SDL_SetRenderVSync(window->Renderer(), isUnthrottled ? 0 : 1);

    const std::filesystem::path assetDir = game::FindAssetDirectory(opt.assetDir);
    if (std::error_code ec; !std::filesystem::is_directory(assetDir, ec)) {
        if (opt.assetDir != nullptr) {
            std::fprintf(stderr, "--assets %s: no such folder\n", opt.assetDir);
            return 2;
        }
        // Found no data folder: say so rather than quietly playing on the built-in values.
        SDL_Log("no asset folder at %s; using the built-in tuning and theme", assetDir.string().c_str());
    }
    game::GameAssets assets(assetDir);
    assets.Update(); // read the data files before the match copies the tuning
    GameScreen screen(window->Renderer(), opt, assets.CurrentTuning(), assets.TuningVersion());
    if (opt.replayPath != nullptr && screen.replay == nullptr) {
        return 1; // the input log could not be read (the reason is on stderr)
    }
    const f64 tickSeconds = 1.0 / static_cast<f64>(screen.tickHz);
    const input::TouchLayout layout =
        input::TouchLayout::Standard(static_cast<f32>(WINDOW_WIDTH), static_cast<f32>(WINDOW_HEIGHT));
    InputContext input(layout);
    EventSink sink{input, {}};
    FixedStepClock clock(tickSeconds, MAX_STEPS_PER_FRAME);
    u64 last = SDL_GetTicksNS();
    u64 titleTimer = 0;
    RunningMean simMs;   // input and simulation steps per frame
    RunningMean drawMs;  // view Worlds and draw calls per frame (without present)
    RunningMean frameMs; // whole frame, vsync included
    int frame = 0;
    constexpr u64 SECOND_NS = 1'000'000'000ULL;
    const bool isRecording = opt.recordDir != nullptr;
    const bool isRecordingVideo = opt.videoPath != nullptr;
    const bool isScripted = opt.screenshotPath != nullptr || isRecording || isRecordingVideo;
    // Scripted runs step a fixed time per frame so the pictures are the same on every machine.
    const f64 scriptedStep = tickSeconds * (isRecordingVideo ? VIDEO_TICKS_PER_FRAME : 1);
    std::optional<game::Autopilot> pilot;
    if (opt.isDemo && screen.match != nullptr) {
        pilot = game::MakeAutopilot(opt.seed);
    }
    std::ofstream videoOut;
    if (isRecordingVideo) {
        videoOut.open(opt.videoPath, std::ios::binary | std::ios::trunc);
        if (!videoOut) {
            SDL_Log("cannot open %s for the video", opt.videoPath);
            return 1;
        }
    }
    // Sound and hit feel. Live play goes to the sound card; a video run writes the WAV that goes
    // with its frames; other scripted runs (screenshots, recordings) stay silent.
    game::FxContext fx;
    fx.SetMuted(opt.isMuted);
    std::optional<AudioOut> speaker;
    if (!isScripted && !opt.isMuted) {
        speaker.emplace(game::SAMPLE_RATE);
    }
    std::optional<WavFile> soundTrack;
    if (isRecordingVideo && opt.audioPath != nullptr) {
        soundTrack.emplace(opt.audioPath, game::SAMPLE_RATE);
        if (!soundTrack->IsOk()) {
            SDL_Log("cannot open %s for the sound", opt.audioPath);
            return 1;
        }
    }
    const u32 videoAudioFrames = static_cast<u32>(scriptedStep * static_cast<f64>(game::SAMPLE_RATE) + 0.5);
    f32 heldAlpha = 0.0f; // the interpolation a hitstop holds the picture at

    const bool isBenchShot = opt.screenshotPath != nullptr && screen.bench != nullptr;
    const bool isBriefShot = opt.screenshotPath != nullptr && opt.isBriefShot;
    const int shotFrame =
        opt.screenshotFrame > 0 ? opt.screenshotFrame : (isBenchShot ? BENCH_SHOT_FRAME : MATCH_SHOT_FRAME);
    if (isBenchShot) {
        screen.bench->SetDesign(0, game::CreateStarterBlueprint(0));
        // Show a chosen socket's card too: slot 1 is the core's socket 1, where this starter has its arm.
        screen.bench->PushCommand(0, game::BenchCommand{game::BenchCommandType::SelectSocket, 1});
    }

    u64 presented = SDL_GetTicksNS(); // when the last frame's present returned
    u64 glyphsBefore = font != nullptr ? font->Stats().glyphsMade : 0;
    u64 resetsBefore = font != nullptr ? font->Stats().atlasResets : 0;
    while (window->PumpEvents(&HandleEvent, &sink)) {
        const u64 now = SDL_GetTicksNS();
        const u64 pumpNs = now - presented;
        const u64 frameNs = now - last;
        last = now;

        if (isRecording && !opt.isBotsOnly) {
            PushRecordedTouches(layout, frame);
        }
        // Sample once per rendered frame; every tick of this frame sees the same input.
        auto frames = input.SampleInput();
        if (isBenchShot || isBriefShot) {
            frames[0] = InputFrame{}; // the same picture whatever the machine has plugged in
        }
        if (sink.screen.isMutePressed) {
            fx.SetMuted(!fx.IsMuted());
        }
        screen.HandleInput(sink.screen, input);
        sink.screen.Reset();

        // A screenshot run steps exactly one tick per frame so the image is reproducible.
        const int steps =
            isScripted ? clock.Advance(scriptedStep) : clock.Advance(static_cast<f64>(frameNs) * 1e-9);
        // A hitstop holds the simulation for a few frames: those ticks are skipped, not delayed,
        // so the match runs a moment longer and nothing in it changes.
        const bool isHeldStill = fx.IsFrozen();
        for (int s = 0; s < (isHeldStill ? 0 : steps); ++s) {
            if (pilot.has_value()) {
                const auto piloted =
                    game::ThinkAutopilot(*pilot, *screen.match, static_cast<f32>(tickSeconds));
                std::copy(piloted.begin(), piloted.begin() + static_cast<std::ptrdiff_t>(frames.size()),
                          frames.begin());
            }
            screen.Step(frames);
        }
        const u64 simulated = SDL_GetTicksNS();
        const f32 frameSeconds =
            isScripted ? static_cast<f32>(scriptedStep) : static_cast<f32>(static_cast<f64>(frameNs) * 1e-9);
        const u32 audioFrames = soundTrack.has_value() ? videoAudioFrames
                                : speaker.has_value()  ? speaker->CountFramesWanted()
                                                       : 0u;
        const bool isReplaying =
            screen.match != nullptr && screen.match->State().phase == game::MatchPhase::Highlight;
        const std::span<const f32> sound = fx.Update(screen.match.get(), frameSeconds, audioFrames,
                                                     isReplaying ? &screen.view.highlight.sounds : nullptr);
        if (soundTrack.has_value()) {
            soundTrack->Write(sound);
        } else if (speaker.has_value()) {
            speaker->Push(sound);
        }
        if (!isHeldStill) {
            heldAlpha = static_cast<f32>(clock.Alpha());
        }

        titleTimer += frameNs;
        if (titleTimer >= SECOND_NS) {
            titleTimer -= SECOND_NS;
            char perf[96];
            std::snprintf(perf, sizeof perf, " - tick %llu  sim %.2f ms  draw %.2f ms  %.0f fps",
                          static_cast<unsigned long long>(clock.TickCount()), simMs.mean, drawMs.mean,
                          frameMs.mean > 0.0 ? 1000.0 / frameMs.mean : 0.0);
            const std::string title = std::string(TITLE) + perf;
            SDL_SetWindowTitle(window->SdlWindow(), title.c_str());
        }

        assets.Update(); // picks up edited data files
        screen.Retune(assets.CurrentTuning(), assets.TuningVersion());
        const u64 assetsDone = SDL_GetTicksNS();
        // View Worlds read the arenas, interpolate between the last two ticks and draw. A shake
        // moves the whole picture by a few pixels.
        const Vec2 shake = fx.ShakeOffset();
        const bool isShaking = std::abs(shake.x) >= 0.5f || std::abs(shake.y) >= 0.5f;
        if (isShaking) {
            // The strip the shake uncovers at the edge is kraft paper, not last frame's pixels.
            const Color paper = assets.CurrentTheme().background;
            SDL_SetRenderDrawColorFloat(window->Renderer(), paper.r, paper.g, paper.b, 1.0f);
            SDL_RenderFillRect(window->Renderer(), nullptr);
            const SDL_Rect moved{static_cast<int>(std::lround(shake.x)),
                                 static_cast<int>(std::lround(shake.y)), WINDOW_WIDTH, WINDOW_HEIGHT};
            SDL_SetRenderViewport(window->Renderer(), &moved);
        }
        screen.Render(window->Renderer(), heldAlpha, frameSeconds, assets.CurrentTheme());
        if (screen.match != nullptr) {
            game::DrawBanter(window->Renderer(), fx.world, *screen.match, screen.view, assets.CurrentTheme());
        }
        if (isShaking) {
            SDL_SetRenderViewport(window->Renderer(), nullptr);
        }
        if (TOUCH_DEVICE || opt.hasTouchOverlay || input::HasSeenTouch(input.world)) {
            game::DrawTouchOverlay(window->Renderer(), input.world);
        }
        // Draw time stops before present, which waits for vsync.
        const u64 drawn = SDL_GetTicksNS();
        simMs.Add(static_cast<f64>(simulated - now) * 1e-6);
        drawMs.Add(static_cast<f64>(drawn - simulated) * 1e-6);
        frameMs.Add(static_cast<f64>(frameNs) * 1e-6);
        if (isRecordingVideo) {
            if (!WriteVideoFrame(window->Renderer(), videoOut)) {
                return 1;
            }
            if ((pilot.has_value() && pilot->isFinished != 0) || ++frame == VIDEO_MAX_FRAMES) {
                return 0;
            }
        } else if (isRecording) {
            const int first = opt.isBotsOnly ? opt.screenshotFrame : 0;
            if (frame >= first) {
                char path[512];
                std::snprintf(path, sizeof path, "%s/frame_%04d.bmp", opt.recordDir, frame - first);
                if (!SaveScreenshot(window->Renderer(), path)) {
                    return 1;
                }
            }
            if (++frame == first + opt.recordFrames) {
                return 0;
            }
        } else if (isScripted && ++frame == shotFrame) {
            return SaveScreenshot(window->Renderer(), opt.screenshotPath) ? 0 : 1;
        }
        SDL_RenderPresent(window->Renderer());
        const u64 presentedNow = SDL_GetTicksNS();
        // A frame that missed more than one vsync, broken down so a hitch can be traced. Only
        // in live play: scripted runs are not paced by the display.
        const u64 glyphs = font != nullptr ? font->Stats().glyphsMade : 0;
        const u64 resets = font != nullptr ? font->Stats().atlasResets : 0;
        if (!isScripted && presentedNow - presented > SLOW_FRAME_NS) {
            SDL_Log(
                "slow frame: %.1f ms = events %.1f + sim %.1f (%d ticks) + assets %.1f + draw %.1f + present "
                "%.1f; %llu new glyphs%s; phase %d",
                static_cast<f64>(presentedNow - presented) * 1e-6, static_cast<f64>(pumpNs) * 1e-6,
                static_cast<f64>(simulated - now) * 1e-6, steps,
                static_cast<f64>(assetsDone - simulated) * 1e-6, static_cast<f64>(drawn - assetsDone) * 1e-6,
                static_cast<f64>(presentedNow - drawn) * 1e-6,
                static_cast<unsigned long long>(glyphs - glyphsBefore),
                resets != resetsBefore ? ", atlas reset" : "",
                screen.match != nullptr ? static_cast<int>(screen.match->State().phase) : -1);
        }
        glyphsBefore = glyphs;
        resetsBefore = resets;
        presented = presentedNow;
    }
    return 0;
}

} // namespace nuts_bolts::app
