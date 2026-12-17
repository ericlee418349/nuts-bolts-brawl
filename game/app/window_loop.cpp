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
constexpr u64 kSlowFrameNs = 25'000'000ULL;

// Smoothed per-frame timings for the window title (spec 3.7: measure the view side too).
struct RunningMean {
    static constexpr f64 kWeight = 0.05; // about the last 20 frames
    f64 mean = 0.0;
    bool isSeeded = false;
    void add(f64 v) {
        mean = isSeeded ? mean + kWeight * (v - mean) : v;
        isSeeded = true;
    }
};

} // namespace

int runWindowed(const WindowedOptions& opt) {
#ifdef SDL_PLATFORM_IOS
    constexpr bool kTouchDevice = true;
#else
    constexpr bool kTouchDevice = false;
#endif
    if (opt.hasTouchOverlay) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    }
    SdlContext sdl;
    if (!sdl.isOk()) {
        return 1;
    }
    auto window = Window::create(kTitle, kWindowWidth, kWindowHeight);
    if (!window) {
        return 1;
    }
    // Without the font the game still runs, in SDL's ASCII-only debug font.
    const char* base = SDL_GetBasePath();
    const std::string fontPath = std::string(base != nullptr ? base : "") + kFontFile;
    const std::unique_ptr<game::Font> font = game::Font::load(window->renderer(), fontPath.c_str());
    game::setUiFont(font.get());
    // Scripted runs (screenshots, recordings) render as fast as they can.
    const bool isUnthrottled =
        opt.screenshotPath != nullptr || opt.recordDir != nullptr || opt.videoPath != nullptr;
    SDL_SetRenderVSync(window->renderer(), isUnthrottled ? 0 : 1);

    const std::filesystem::path assetDir = game::findAssetDirectory(opt.assetDir);
    if (std::error_code ec; !std::filesystem::is_directory(assetDir, ec)) {
        if (opt.assetDir != nullptr) {
            std::fprintf(stderr, "--assets %s: no such folder\n", opt.assetDir);
            return 2;
        }
        // Found no data folder: say so rather than quietly playing on the built-in values.
        SDL_Log("no asset folder at %s; using the built-in tuning and theme", assetDir.string().c_str());
    }
    game::GameAssets assets(assetDir);
    assets.update(); // read the data files before the match copies the tuning
    GameScreen screen(window->renderer(), opt, assets.currentTuning(), assets.tuningVersion());
    if (opt.replayPath != nullptr && screen.replay == nullptr) {
        return 1; // the input log could not be read (the reason is on stderr)
    }
    const f64 tickSeconds = 1.0 / static_cast<f64>(screen.tickHz);
    const input::TouchLayout layout =
        input::TouchLayout::standard(static_cast<f32>(kWindowWidth), static_cast<f32>(kWindowHeight));
    InputContext input(layout);
    EventSink sink{input, {}};
    FixedStepClock clock(tickSeconds, kMaxStepsPerFrame);
    u64 last = SDL_GetTicksNS();
    u64 titleTimer = 0;
    RunningMean simMs;   // input and simulation steps per frame
    RunningMean drawMs;  // view Worlds and draw calls per frame (without present)
    RunningMean frameMs; // whole frame, vsync included
    int frame = 0;
    constexpr u64 kSecondNs = 1'000'000'000ULL;
    const bool isRecording = opt.recordDir != nullptr;
    const bool isRecordingVideo = opt.videoPath != nullptr;
    const bool isScripted = opt.screenshotPath != nullptr || isRecording || isRecordingVideo;
    // Scripted runs step a fixed time per frame so the pictures are the same on every machine.
    const f64 scriptedStep = tickSeconds * (isRecordingVideo ? kVideoTicksPerFrame : 1);
    std::optional<game::Autopilot> pilot;
    if (opt.isDemo && screen.match != nullptr) {
        pilot = game::makeAutopilot(opt.seed);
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
    fx.setMuted(opt.isMuted);
    std::optional<AudioOut> speaker;
    if (!isScripted && !opt.isMuted) {
        speaker.emplace(game::kSampleRate);
    }
    std::optional<WavFile> soundTrack;
    if (isRecordingVideo && opt.audioPath != nullptr) {
        soundTrack.emplace(opt.audioPath, game::kSampleRate);
        if (!soundTrack->isOk()) {
            SDL_Log("cannot open %s for the sound", opt.audioPath);
            return 1;
        }
    }
    const u32 videoAudioFrames = static_cast<u32>(scriptedStep * static_cast<f64>(game::kSampleRate) + 0.5);
    f32 heldAlpha = 0.0f; // the interpolation a hitstop holds the picture at

    const bool isBenchShot = opt.screenshotPath != nullptr && screen.bench != nullptr;
    const bool isBriefShot = opt.screenshotPath != nullptr && opt.isBriefShot;
    const int shotFrame =
        opt.screenshotFrame > 0 ? opt.screenshotFrame : (isBenchShot ? kBenchShotFrame : kMatchShotFrame);
    if (isBenchShot) {
        screen.bench->setDesign(0, game::createStarterBlueprint(0));
        // Show a chosen socket's card too: slot 1 is the core's socket 1, where this starter has its arm.
        screen.bench->pushCommand(0, game::BenchCommand{game::BenchCommandType::SelectSocket, 1});
    }

    u64 presented = SDL_GetTicksNS(); // when the last frame's present returned
    u64 glyphsBefore = font != nullptr ? font->stats().glyphsMade : 0;
    u64 resetsBefore = font != nullptr ? font->stats().atlasResets : 0;
    while (window->pumpEvents(&handleEvent, &sink)) {
        const u64 now = SDL_GetTicksNS();
        const u64 pumpNs = now - presented;
        const u64 frameNs = now - last;
        last = now;

        if (isRecording && !opt.isBotsOnly) {
            pushRecordedTouches(layout, frame);
        }
        // Sample once per rendered frame; every tick of this frame sees the same input.
        auto frames = input.sampleInput();
        if (isBenchShot || isBriefShot) {
            frames[0] = InputFrame{}; // the same picture whatever the machine has plugged in
        }
        if (sink.screen.isMutePressed) {
            fx.setMuted(!fx.isMuted());
        }
        screen.handleInput(sink.screen, input);
        sink.screen.reset();

        // A screenshot run steps exactly one tick per frame so the image is reproducible.
        const int steps =
            isScripted ? clock.advance(scriptedStep) : clock.advance(static_cast<f64>(frameNs) * 1e-9);
        // A hitstop holds the simulation for a few frames: those ticks are skipped, not delayed,
        // so the match runs a moment longer and nothing in it changes.
        const bool isHeldStill = fx.isFrozen();
        for (int s = 0; s < (isHeldStill ? 0 : steps); ++s) {
            if (pilot.has_value()) {
                const auto piloted =
                    game::thinkAutopilot(*pilot, *screen.match, static_cast<f32>(tickSeconds));
                std::copy(piloted.begin(), piloted.begin() + static_cast<std::ptrdiff_t>(frames.size()),
                          frames.begin());
            }
            screen.step(frames);
        }
        const u64 simulated = SDL_GetTicksNS();
        const f32 frameSeconds =
            isScripted ? static_cast<f32>(scriptedStep) : static_cast<f32>(static_cast<f64>(frameNs) * 1e-9);
        const u32 audioFrames = soundTrack.has_value() ? videoAudioFrames
                                : speaker.has_value()  ? speaker->countFramesWanted()
                                                       : 0u;
        const bool isReplaying =
            screen.match != nullptr && screen.match->state().phase == game::MatchPhase::Highlight;
        const std::span<const f32> sound = fx.update(screen.match.get(), frameSeconds, audioFrames,
                                                     isReplaying ? &screen.view.highlight.sounds : nullptr);
        if (soundTrack.has_value()) {
            soundTrack->write(sound);
        } else if (speaker.has_value()) {
            speaker->push(sound);
        }
        if (!isHeldStill) {
            heldAlpha = static_cast<f32>(clock.alpha());
        }

        titleTimer += frameNs;
        if (titleTimer >= kSecondNs) {
            titleTimer -= kSecondNs;
            char perf[96];
            std::snprintf(perf, sizeof perf, " - tick %llu  sim %.2f ms  draw %.2f ms  %.0f fps",
                          static_cast<unsigned long long>(clock.tickCount()), simMs.mean, drawMs.mean,
                          frameMs.mean > 0.0 ? 1000.0 / frameMs.mean : 0.0);
            const std::string title = std::string(kTitle) + perf;
            SDL_SetWindowTitle(window->sdlWindow(), title.c_str());
        }

        assets.update(); // picks up edited data files
        screen.retune(assets.currentTuning(), assets.tuningVersion());
        const u64 assetsDone = SDL_GetTicksNS();
        // View Worlds read the arenas, interpolate between the last two ticks and draw. A shake
        // moves the whole picture by a few pixels.
        const Vec2 shake = fx.shakeOffset();
        const bool isShaking = std::abs(shake.x) >= 0.5f || std::abs(shake.y) >= 0.5f;
        if (isShaking) {
            // The strip the shake uncovers at the edge is kraft paper, not last frame's pixels.
            const Color paper = assets.currentTheme().background;
            SDL_SetRenderDrawColorFloat(window->renderer(), paper.r, paper.g, paper.b, 1.0f);
            SDL_RenderFillRect(window->renderer(), nullptr);
            const SDL_Rect moved{static_cast<int>(std::lround(shake.x)),
                                 static_cast<int>(std::lround(shake.y)), kWindowWidth, kWindowHeight};
            SDL_SetRenderViewport(window->renderer(), &moved);
        }
        screen.render(window->renderer(), heldAlpha, frameSeconds, assets.currentTheme());
        if (screen.match != nullptr) {
            game::drawBanter(window->renderer(), fx.world, *screen.match, screen.view, assets.currentTheme());
        }
        if (isShaking) {
            SDL_SetRenderViewport(window->renderer(), nullptr);
        }
        if (kTouchDevice || opt.hasTouchOverlay || input::hasSeenTouch(input.world)) {
            game::drawTouchOverlay(window->renderer(), input.world);
        }
        // Draw time stops before present, which waits for vsync.
        const u64 drawn = SDL_GetTicksNS();
        simMs.add(static_cast<f64>(simulated - now) * 1e-6);
        drawMs.add(static_cast<f64>(drawn - simulated) * 1e-6);
        frameMs.add(static_cast<f64>(frameNs) * 1e-6);
        if (isRecordingVideo) {
            if (!writeVideoFrame(window->renderer(), videoOut)) {
                return 1;
            }
            if ((pilot.has_value() && pilot->isFinished != 0) || ++frame == kVideoMaxFrames) {
                return 0;
            }
        } else if (isRecording) {
            const int first = opt.isBotsOnly ? opt.screenshotFrame : 0;
            if (frame >= first) {
                char path[512];
                std::snprintf(path, sizeof path, "%s/frame_%04d.bmp", opt.recordDir, frame - first);
                if (!saveScreenshot(window->renderer(), path)) {
                    return 1;
                }
            }
            if (++frame == first + opt.recordFrames) {
                return 0;
            }
        } else if (isScripted && ++frame == shotFrame) {
            return saveScreenshot(window->renderer(), opt.screenshotPath) ? 0 : 1;
        }
        SDL_RenderPresent(window->renderer());
        const u64 presentedNow = SDL_GetTicksNS();
        // A frame that missed more than one vsync, broken down so a hitch can be traced. Only
        // in live play: scripted runs are not paced by the display.
        const u64 glyphs = font != nullptr ? font->stats().glyphsMade : 0;
        const u64 resets = font != nullptr ? font->stats().atlasResets : 0;
        if (!isScripted && presentedNow - presented > kSlowFrameNs) {
            SDL_Log(
                "slow frame: %.1f ms = events %.1f + sim %.1f (%d ticks) + assets %.1f + draw %.1f + present "
                "%.1f; %llu new glyphs%s; phase %d",
                static_cast<f64>(presentedNow - presented) * 1e-6, static_cast<f64>(pumpNs) * 1e-6,
                static_cast<f64>(simulated - now) * 1e-6, steps,
                static_cast<f64>(assetsDone - simulated) * 1e-6, static_cast<f64>(drawn - assetsDone) * 1e-6,
                static_cast<f64>(presentedNow - drawn) * 1e-6,
                static_cast<unsigned long long>(glyphs - glyphsBefore),
                resets != resetsBefore ? ", atlas reset" : "",
                screen.match != nullptr ? static_cast<int>(screen.match->state().phase) : -1);
        }
        glyphsBefore = glyphs;
        resetsBefore = resets;
        presented = presentedNow;
    }
    return 0;
}

} // namespace nuts_bolts::app
