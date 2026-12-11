#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "bench/bench.hpp"
#include "core/fixed_step_clock.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "draw.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "game_assets.hpp"
#include "input/input_components.hpp"
#include "input/touch_systems.hpp"
#include "match/autopilot.hpp"
#include "match/match.hpp"
#include "platform/input_devices.hpp"
#include "platform/sdl_context.hpp"
#include "platform/window.hpp"
#include "replay/input_log.hpp"
#include "sandbox/sandbox_level.hpp"
#include "view/draw2d.hpp"
#include "view/font.hpp"
#include "view/match_view.hpp"
#include "view/replay_screen.hpp"

namespace {

constexpr prosthetic::u32 kPlayers = prosthetic::input::kMaxLocalPlayers; // seats in a match
constexpr prosthetic::u32 kLocalPlayers = 1; // one person plays; the computers take the other seats
constexpr prosthetic::u32 kBenchPlayers = 1; // --bench: the person's bench alone
constexpr std::size_t kMaxClicksPerFrame = 16;
constexpr int kMaxStepsPerFrame = 5;
constexpr int kWindowW = 1280;
constexpr int kWindowH = 720;
constexpr int kBenchShotFrame = 120; // frame --screenshot captures on the bench (2 s at 60 Hz)
constexpr int kMatchShotFrame = 600; // ... and in a bots-only match (7 s into the first event)
constexpr int kRecordFrames = 480;   // frames saved by --record (8 s at 60 Hz)
// --demo --video: one frame every second tick (30 a second at 60 Hz), and a demo that never
// finishes still stops after 20 minutes of video.
constexpr int kVideoTicksPerFrame = 2;
constexpr int kVideoMaxFrames = 30 * 60 * 20;
constexpr const char* kTitle = "義肢奧運會"; // user-facing string; sources are UTF-8
// The UI font, copied next to the executable (or into the iOS bundle) by the build.
constexpr const char* kFontFile = "fonts/Iansui-Regular.ttf";

// Runs the test-drive sandbox with every player's starter rig and a fixed input script on the
// built-in tuning, and prints the final state hash. Two runs must print the same line.
int runHeadless(prosthetic::u64 ticks) {
    const prosthetic::u64 digest = prosthetic::game::runScriptedSandbox(ticks, kPlayers);
    std::printf("ticks=%llu hash=%016llx\n", static_cast<unsigned long long>(ticks),
                static_cast<unsigned long long>(digest));
    return 0;
}

// Plays a whole bots-only match on the built-in tuning and prints the scores and state hash.
// With a record directory, also saves every event's input log there (one .porec per event).
int runHeadlessMatch(prosthetic::u64 seed, const char* recordDir) {
    const prosthetic::game::MatchSummary m =
        prosthetic::game::runHeadlessMatch(prosthetic::game::defaultTuning(), seed);
    std::printf("seed=%llu events=", static_cast<unsigned long long>(seed));
    for (prosthetic::u32 r = 0; r < m.rounds; ++r) {
        std::printf("%s%s", r == 0 ? "" : ",", prosthetic::game::eventRules(m.order[r]).name);
    }
    std::printf(" scores=%u,%u,%u,%u ticks=%llu hash=%016llx\n", m.scores[0], m.scores[1], m.scores[2],
                m.scores[3], static_cast<unsigned long long>(m.ticks),
                static_cast<unsigned long long>(m.hash));
    if (recordDir == nullptr) {
        return 0;
    }
    for (prosthetic::u32 r = 0; r < m.rounds; ++r) {
        if (m.logs[r] == nullptr) {
            continue;
        }
        char path[512];
        std::snprintf(path, sizeof path, "%s/seed%llu_round%u.porec", recordDir,
                      static_cast<unsigned long long>(seed), r + 1);
        std::string error;
        if (!prosthetic::game::saveInputLog(path, *m.logs[r], error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        std::printf("record %s\n", path);
    }
    return 0;
}

// Plays a bots-only match and reports how long the simulation takes: every tick of the
// events timed (mean, p99, worst) and each arena system's share. Run it on a Release build.
int runProfileMatch(prosthetic::u64 seed) {
    using Clock = std::chrono::steady_clock;
    prosthetic::game::MatchOptions o;
    o.botsOnly = true;
    o.seed = seed;
    prosthetic::game::MatchFlow m(prosthetic::game::defaultTuning(), o);
    const std::array<prosthetic::InputFrame, 4> none{};
    std::vector<double> playMs;
    playMs.reserve(60 * 60 * 6);
    struct Share {
        const char* name;
        double ms;
    };
    std::vector<Share> shares;
    double totalMs = 0.0;
    constexpr prosthetic::u64 kLimit = 60ULL * 60ULL * 30ULL;
    while (m.state().phase != prosthetic::game::MatchPhase::Final && m.tick < kLimit) {
        const auto t0 = Clock::now();
        m.step(none);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        totalMs += ms;
        if (m.state().phase != prosthetic::game::MatchPhase::Play || m.stage().arena == nullptr) {
            continue;
        }
        playMs.push_back(ms);
        for (const prosthetic::ecs::SystemStat& st : m.stage().arena->scheduler.stats()) {
            auto it = std::find_if(shares.begin(), shares.end(),
                                   [&](const Share& sh) { return std::strcmp(sh.name, st.name) == 0; });
            if (it == shares.end()) {
                shares.push_back(Share{st.name, 0.0});
                it = shares.end() - 1;
            }
            it->ms += st.lastMs;
        }
    }
    if (playMs.empty()) {
        return 1;
    }
    double playTotal = 0.0;
    for (const double v : playMs) {
        playTotal += v;
    }
    std::sort(playMs.begin(), playMs.end());
    const double p99 = playMs[std::min(playMs.size() - 1, playMs.size() * 99 / 100)];
    std::printf("seed=%llu ticks=%llu whole match %.1f ms (%.0f ticks/s)\n",
                static_cast<unsigned long long>(seed), static_cast<unsigned long long>(m.tick), totalMs,
                static_cast<double>(m.tick) / (totalMs / 1000.0));
    std::printf("event ticks=%zu mean %.1f us p99 %.1f us max %.1f us (budget 16667 us)\n", playMs.size(),
                1000.0 * playTotal / static_cast<double>(playMs.size()), 1000.0 * p99,
                1000.0 * playMs.back());
    std::sort(shares.begin(), shares.end(), [](const Share& a, const Share& b) { return a.ms > b.ms; });
    for (const Share& sh : shares) {
        std::printf("  %-20s %6.2f us/tick %5.1f%%\n", sh.name,
                    1000.0 * sh.ms / static_cast<double>(playMs.size()), 100.0 * sh.ms / playTotal);
    }
    return 0;
}

// Re-simulates a saved input log and checks every tick's hash against the recording.
int verifyReplay(const char* path) {
    prosthetic::game::InputLog log;
    std::string error;
    if (!prosthetic::game::loadInputLog(path, log, error)) {
        std::fprintf(stderr, "%s: %s\n", path, error.c_str());
        return 1;
    }
    const prosthetic::game::ReplayCheck check = prosthetic::game::verifyInputLog(log);
    if (check.firstMismatch != prosthetic::game::kNoMismatch) {
        std::printf("replay mismatch tick=%u of %u\n", check.firstMismatch, check.ticks);
        return 1;
    }
    std::printf("replay ok ticks=%u hash=%016llx\n", check.ticks,
                static_cast<unsigned long long>(check.finalHash));
    return 0;
}

// Saves the current render target as a BMP. Must be called before SDL_RenderPresent.
bool saveScreenshot(SDL_Renderer* r, const char* path) {
    SDL_Surface* surface = SDL_RenderReadPixels(r, nullptr);
    if (surface == nullptr) {
        SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
        return false;
    }
    const bool ok = SDL_SaveBMP(surface, path);
    if (!ok) {
        SDL_Log("SDL_SaveBMP failed: %s", SDL_GetError());
    }
    SDL_DestroySurface(surface);
    return ok;
}

struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};

// Appends the frame as raw RGB24 rows, kWindowW x kWindowH whatever the output's pixel size.
bool writeVideoFrame(SDL_Renderer* r, std::FILE* out) {
    SDL_Surface* shot = SDL_RenderReadPixels(r, nullptr);
    if (shot == nullptr) {
        SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
        return false;
    }
    if (shot->w != kWindowW || shot->h != kWindowH) {
        SDL_Surface* sized = SDL_ScaleSurface(shot, kWindowW, kWindowH, SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(shot);
        shot = sized;
    }
    SDL_Surface* rgb = shot != nullptr ? SDL_ConvertSurface(shot, SDL_PIXELFORMAT_RGB24) : nullptr;
    SDL_DestroySurface(shot);
    if (rgb == nullptr) {
        SDL_Log("converting a video frame failed: %s", SDL_GetError());
        return false;
    }
    const auto* pixels = static_cast<const std::byte*>(rgb->pixels);
    const std::size_t row = static_cast<std::size_t>(rgb->w) * 3u;
    bool ok = true;
    for (int y = 0; y < rgb->h && ok; ++y) {
        ok = std::fwrite(pixels + static_cast<std::size_t>(y) * static_cast<std::size_t>(rgb->pitch), 1, row,
                         out) == row;
    }
    SDL_DestroySurface(rgb);
    if (!ok) {
        SDL_Log("writing a video frame failed");
    }
    return ok;
}

struct WindowedOptions {
    // Capture one frame to this file and exit; the run is scripted (bots, fixed steps).
    const char* screenshotPath = nullptr;
    int screenshotFrame = 0; // 0: the mode's default
    // Only the build bench (no lobby or events); --record implies it.
    bool benchOnly = false;
    // No lobby: bots fill every seat and play match after match.
    bool botsOnly = false;
    // With a screenshot: the person's match instead of a bots-only one, which waits on the
    // first event card because nobody presses anything.
    bool briefShot = false;
    prosthetic::u64 seed = 1;
    prosthetic::u32 rounds = prosthetic::game::kDefaultRounds;
    // Always draw the touch overlay and let the mouse act as a finger (desktop testing).
    bool touchOverlay = false;
    // Save recordFrames frames as DIR/frame_NNNN.bmp and exit. On the bench animated touches
    // drive player 1; with botsOnly the match plays and recording starts at screenshotFrame.
    const char* recordDir = nullptr;
    int recordFrames = kRecordFrames;
    // The person's match played by match/autopilot.hpp: it reads each screen, edits the first
    // bench, test-drives and plays the events (live, or for --video).
    bool demo = false;
    // With demo: every kVideoTicksPerFrame-th tick's frame as raw RGB24 (kWindowW x kWindowH,
    // 30 a second) into this file until the match is over, then exit. Meant for a pipe to ffmpeg.
    const char* videoPath = nullptr;
    // Watch this input log re-simulate instead of playing.
    const char* replayPath = nullptr;
    // Read data files from this directory instead of the default (see findAssetDirectory).
    const char* assetDir = nullptr;
};

// The input World: local players, their device bindings, connected gamepads, fingers and
// the on-screen controls are entities; device and touch systems turn them into one InputFrame
// per player each rendered frame. Separate from the simulation World, which only receives
// the resulting frames, so recordings and replays never depend on devices.
struct InputContext {
    prosthetic::ecs::World world;
    prosthetic::ecs::Scheduler scheduler;
    prosthetic::u64 frame = 0;

    explicit InputContext(const prosthetic::input::TouchLayout& layout) {
        prosthetic::input::registerInputComponents(world);
        prosthetic::input::spawnTouchControls(world, layout);
        prosthetic::input::spawnLocalPlayers(world, kLocalPlayers,
                                             prosthetic::platform::kKeyboardSchemeCount);
        prosthetic::platform::addInputSystems(scheduler);
    }
    ~InputContext() { prosthetic::platform::closeGamepads(world); }
    InputContext(const InputContext&) = delete;
    InputContext& operator=(const InputContext&) = delete;

    std::array<prosthetic::InputFrame, kPlayers> sample() {
        scheduler.tick(world, prosthetic::ecs::TickContext{frame++, 0.0f, {}});
        std::array<prosthetic::InputFrame, kPlayers> frames{};
        prosthetic::input::collectInputFrames(world, frames);
        return frames;
    }
};

// What the person did to the screen itself while events were pumped: clicks on the controls
// drawn last frame and the screen shortcuts. GameScreen::handle turns it into commands after
// the pump, before the frame's steps.
struct ScreenInput {
    struct Click {
        prosthetic::Vec2 at;
        bool right;
    };
    std::vector<Click> clicks;
    prosthetic::Vec2 pointer{-1.0f, -1.0f}; // render coordinates; kept between frames
    bool confirm = false;                   // Enter, or a gamepad's Start: start building, ready, play again
    bool remove = false;                    // Delete or Backspace: the selected part
    int browse = 0;                         // Left / right arrows: another card on the event card screen

    ScreenInput() { clicks.reserve(kMaxClicksPerFrame); }
    void reset() {
        clicks.clear();
        confirm = remove = false;
        browse = 0;
    }
};

// The device input and the screen input, both fed from one event pump.
struct EventSink {
    InputContext& input;
    ScreenInput screen;
};

void handleEvent(void* user, const SDL_Event& ev) {
    EventSink& sink = *static_cast<EventSink*>(user);
    prosthetic::platform::handleInputEvent(sink.input.world, ev);
    ScreenInput& s = sink.screen;
    switch (ev.type) {
    case SDL_EVENT_MOUSE_MOTION:
        s.pointer = prosthetic::Vec2{ev.motion.x, ev.motion.y};
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        s.pointer = prosthetic::Vec2{ev.button.x, ev.button.y};
        if ((ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT) &&
            s.clicks.size() < kMaxClicksPerFrame) {
            s.clicks.push_back(ScreenInput::Click{s.pointer, ev.button.button == SDL_BUTTON_RIGHT});
        }
        break;
    case SDL_EVENT_KEY_DOWN:
        if (ev.key.repeat) {
            break;
        }
        s.confirm =
            s.confirm || ev.key.scancode == SDL_SCANCODE_RETURN || ev.key.scancode == SDL_SCANCODE_KP_ENTER;
        s.remove =
            s.remove || ev.key.scancode == SDL_SCANCODE_DELETE || ev.key.scancode == SDL_SCANCODE_BACKSPACE;
        s.browse +=
            ev.key.scancode == SDL_SCANCODE_RIGHT ? 1 : (ev.key.scancode == SDL_SCANCODE_LEFT ? -1 : 0);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        s.confirm = s.confirm || ev.gbutton.button == SDL_GAMEPAD_BUTTON_START;
        break;
    default:
        break;
    }
}

// Pushes one finger event the way a real touch screen would (normalized window coordinates),
// so scripted runs exercise SDL's coordinate conversion, the touch systems and the overlay.
void pushFinger(SDL_EventType type, SDL_FingerID id, prosthetic::Vec2 pos) {
    SDL_Event ev{};
    ev.type = type;
    ev.tfinger.touchID = 1;
    ev.tfinger.fingerID = id;
    ev.tfinger.x = pos.x / static_cast<prosthetic::f32>(kWindowW);
    ev.tfinger.y = pos.y / static_cast<prosthetic::f32>(kWindowH);
    ev.tfinger.pressure = 1.0f;
    SDL_PushEvent(&ev);
}

// Animated touches for --record: the stick finger circles, jump is held in two bursts, pick is
// held once, and the four action buttons are tapped in turn. A pure function of the frame.
void pushRecordedTouches(const prosthetic::input::TouchLayout& layout, int frame) {
    const prosthetic::Vec2 stickStart{220.0f, 520.0f};
    if (frame == 10) pushFinger(SDL_EVENT_FINGER_DOWN, 1, stickStart);
    if (frame > 10) {
        const prosthetic::f32 a = static_cast<prosthetic::f32>(frame - 10) * 0.035f;
        pushFinger(SDL_EVENT_FINGER_MOTION, 1,
                   stickStart + prosthetic::Vec2{70.0f * std::cos(a), 70.0f * std::sin(a)});
    }
    if (frame == 60 || frame == 300) pushFinger(SDL_EVENT_FINGER_DOWN, 2, layout.buttons[0].center);
    if (frame == 150 || frame == 360) pushFinger(SDL_EVENT_FINGER_UP, 2, layout.buttons[0].center);
    if (frame == 200) pushFinger(SDL_EVENT_FINGER_DOWN, 4, layout.buttons[1].center);
    if (frame == 260) pushFinger(SDL_EVENT_FINGER_UP, 4, layout.buttons[1].center);
    if (frame >= 90) {
        const int k = (frame - 90) / 30;
        const prosthetic::Vec2 at = layout.buttons[static_cast<std::size_t>(2 + k % 4)].center;
        if ((frame - 90) % 30 == 0) pushFinger(SDL_EVENT_FINGER_DOWN, 3, at);
        if ((frame - 90) % 30 == 20) pushFinger(SDL_EVENT_FINGER_UP, 3, at);
    }
}

// What the window shows: a match (build, events, results) or just the person's build bench.
struct GameScreen {
    std::unique_ptr<prosthetic::game::ReplayScreen> replay;
    std::unique_ptr<prosthetic::game::MatchFlow> match;
    std::unique_ptr<prosthetic::game::BuildBench> bench;
    prosthetic::game::MatchView view;
    prosthetic::game::BenchPane pane;
    prosthetic::game::ClickZones benchZones; // the bench's controls (a match keeps its own)
    prosthetic::u64 tuningHash = 0;
    prosthetic::u32 tuningVersion = 0;
    // The fixed step the window loop runs at: physics.tickHz when the program started (or the
    // replay's). A saved tuning.json cannot change it; everything else it can.
    prosthetic::f32 tickHz = 60.0f;

    GameScreen(SDL_Renderer* r, const WindowedOptions& opt, const prosthetic::game::Tuning& tuning,
               prosthetic::u32 version)
        : view(r, static_cast<prosthetic::f32>(kWindowW), static_cast<prosthetic::f32>(kWindowH)) {
        using namespace prosthetic::game;
        tuningHash = hashTuning(tuning);
        tuningVersion = version;
        tickHz = tuning.physics.tickHz;
        if (opt.replayPath != nullptr) {
            InputLog log;
            std::string error;
            if (!loadInputLog(opt.replayPath, log, error)) {
                std::fprintf(stderr, "%s: %s\n", opt.replayPath, error.c_str());
                return; // nothing to show: runWindowed exits
            }
            tickHz = log.tuning.physics.tickHz;
            replay = std::make_unique<ReplayScreen>(r, static_cast<prosthetic::f32>(kWindowW),
                                                    static_cast<prosthetic::f32>(kWindowH), std::move(log));
            return;
        }
        if (opt.benchOnly) {
            bench = std::make_unique<BuildBench>(tuning, kBenchPlayers);
            return;
        }
        MatchOptions mo;
        mo.players = kPlayers;
        mo.seed = opt.seed;
        mo.botsOnly = opt.botsOnly;
        mo.loop = opt.botsOnly;
        mo.rounds = opt.rounds;
        match = std::make_unique<MatchFlow>(tuning, mo);
    }

    void step(std::span<const prosthetic::InputFrame> frames) {
        if (replay != nullptr) {
            replay->step(1.0f / tickHz);
        } else if (match != nullptr) {
            match->step(frames);
        } else {
            bench->step(frames);
        }
    }

    // A saved tuning.json reaches the bench at once (rebuilt) and a match at its next round;
    // a running event keeps its numbers, and so does a replay.
    void retune(const prosthetic::game::Tuning& saved, prosthetic::u32 version) {
        using namespace prosthetic::game;
        if (version == tuningVersion || replay != nullptr) {
            return;
        }
        tuningVersion = version;
        Tuning tuning = saved;
        if (tuning.physics.tickHz != tickHz) {
            std::fprintf(stderr, "tuning.json: physics.tickHz takes effect on the next start\n");
            tuning.physics.tickHz = tickHz;
        }
        const prosthetic::u64 h = hashTuning(tuning);
        if (h == tuningHash) { // saved without a change, or refused
            return;
        }
        tuningHash = h;
        if (match != nullptr) {
            match->retune(tuning);
            return;
        }
        std::array<BenchPlayer, kBenchPlayers> kept{};
        for (prosthetic::u32 p = 0; p < kBenchPlayers; ++p) {
            kept[p] = *bench->world.get<BenchPlayer>(bench->playerEntity(p));
        }
        bench = std::make_unique<BuildBench>(tuning, kBenchPlayers);
        for (prosthetic::u32 p = 0; p < kBenchPlayers; ++p) {
            bench->setDesign(p, kept[p].design);
        }
    }

    // Turns clicks on last frame's controls and the screen shortcuts into commands.
    void handle(const ScreenInput& in) {
        using namespace prosthetic::game;
        if (replay != nullptr) {
            return;
        }
        ClickZones& zones = match != nullptr ? view.zones : benchZones;
        zones.pointer = in.pointer;
        for (const ScreenInput::Click& c : in.clicks) {
            if (const std::optional<MatchCommand> command = zones.click(c.at, c.right)) {
                send(*command);
            }
        }
        if (in.remove) {
            if (const BenchPlayer* bp = personsBench()) {
                send(MatchCommand{MatchCommandKind::Bench, 0,
                                  BenchCommand{BenchCommandKind::Remove, bp->cursor}});
            }
        }
        if (in.browse != 0 && match != nullptr && match->state().phase == MatchPhase::Brief) {
            const BriefOptions options = briefOptions(match->world, kHumanSeat);
            const int choice = static_cast<int>(match->player(kHumanSeat).choice) + in.browse;
            if (options.count > 0) {
                send(MatchCommand{
                    MatchCommandKind::Choose,
                    static_cast<prosthetic::u8>(std::clamp(choice, 0, static_cast<int>(options.count) - 1))});
            }
        }
        if (in.confirm && match != nullptr) {
            const MatchPhase phase = match->state().phase;
            if (phase == MatchPhase::Brief || phase == MatchPhase::Build) {
                send(MatchCommand{MatchCommandKind::Ready});
            } else if (phase == MatchPhase::Final) {
                send(MatchCommand{MatchCommandKind::Continue});
            }
        }
    }

    void send(const prosthetic::game::MatchCommand& c) {
        if (match != nullptr) {
            match->command(c);
        } else if (bench != nullptr && c.kind == prosthetic::game::MatchCommandKind::Bench) {
            bench->command(prosthetic::game::kHumanSeat, c.bench);
        }
    }

    // The person's bench player while a bench is open, else nullptr.
    const prosthetic::game::BenchPlayer* personsBench() {
        prosthetic::game::BuildBench* b = match != nullptr ? match->stage().bench.get() : bench.get();
        return b != nullptr ? b->world.get<prosthetic::game::BenchPlayer>(
                                  b->playerEntity(prosthetic::game::kHumanSeat))
                            : nullptr;
    }

    void render(SDL_Renderer* r, prosthetic::f32 alpha, prosthetic::f32 frameSeconds,
                const prosthetic::game::Theme& theme) {
        if (replay != nullptr) {
            replay->render(theme, alpha);
        } else if (match != nullptr) {
            view.render(*match, theme, alpha, frameSeconds);
        } else {
            benchZones.clear();
            pane.render(r, *bench, prosthetic::game::kHumanSeat,
                        SDL_FRect{0.0f, 0.0f, static_cast<prosthetic::f32>(kWindowW),
                                  static_cast<prosthetic::f32>(kWindowH)},
                        alpha, theme, benchZones, prosthetic::game::BenchHeader{"組裝台"});
        }
    }
};

// Smoothed per-frame timings for the window title (spec 3.7: measure the view side too).
struct RunningMean {
    static constexpr prosthetic::f64 kWeight = 0.05; // about the last 20 frames
    prosthetic::f64 mean = 0.0;
    bool seeded = false;
    void add(prosthetic::f64 v) {
        mean = seeded ? mean + kWeight * (v - mean) : v;
        seeded = true;
    }
};

// Runs the game (or the bench alone). With a screenshot path the run is scripted: a bots-only
// match, the person's match waiting on its first event card (--brief), or the bench with a
// starter rig; one frame is saved to that file and the program exits (returns 1 if saving failed).
int runWindowed(const WindowedOptions& opt) {
#ifdef SDL_PLATFORM_IOS
    constexpr bool kTouchDevice = true;
#else
    constexpr bool kTouchDevice = false;
#endif
    if (opt.touchOverlay) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    }
    prosthetic::SdlContext sdl;
    if (!sdl.ok()) {
        return 1;
    }
    auto window = prosthetic::Window::create(kTitle, kWindowW, kWindowH);
    if (!window) {
        return 1;
    }
    // Without the font the game still runs, in SDL's ASCII-only debug font.
    const char* base = SDL_GetBasePath();
    const std::string fontPath = std::string(base != nullptr ? base : "") + kFontFile;
    const std::unique_ptr<prosthetic::game::Font> font =
        prosthetic::game::Font::load(window->renderer(), fontPath.c_str());
    prosthetic::game::setUiFont(font.get());
    // Scripted runs (screenshots, recordings) render as fast as they can.
    const bool unthrottled =
        opt.screenshotPath != nullptr || opt.recordDir != nullptr || opt.videoPath != nullptr;
    SDL_SetRenderVSync(window->renderer(), unthrottled ? 0 : 1);

    prosthetic::game::GameAssets assets(prosthetic::game::findAssetDirectory(opt.assetDir));
    assets.update(); // read the data files before the match copies the tuning
    GameScreen screen(window->renderer(), opt, assets.currentTuning(), assets.tuningVersion());
    if (opt.replayPath != nullptr && screen.replay == nullptr) {
        return 1; // the input log could not be read (the reason is on stderr)
    }
    const prosthetic::f64 tickSeconds = 1.0 / static_cast<prosthetic::f64>(screen.tickHz);
    const prosthetic::input::TouchLayout layout = prosthetic::input::TouchLayout::standard(
        static_cast<prosthetic::f32>(kWindowW), static_cast<prosthetic::f32>(kWindowH));
    InputContext input(layout);
    EventSink sink{input, {}};
    prosthetic::FixedStepClock clock(tickSeconds, kMaxStepsPerFrame);
    prosthetic::u64 last = SDL_GetTicksNS();
    prosthetic::u64 titleTimer = 0;
    RunningMean simMs;   // input and simulation steps per frame
    RunningMean drawMs;  // view Worlds and draw calls per frame (without present)
    RunningMean frameMs; // whole frame, vsync included
    int frame = 0;
    constexpr prosthetic::u64 kSecondNs = 1'000'000'000ULL;
    const bool recording = opt.recordDir != nullptr;
    const bool video = opt.videoPath != nullptr;
    const bool scripted = opt.screenshotPath != nullptr || recording || video;
    // Scripted runs step a fixed time per frame so the pictures are the same on every machine.
    const prosthetic::f64 scriptedStep = tickSeconds * (video ? kVideoTicksPerFrame : 1);
    std::optional<prosthetic::game::Autopilot> pilot;
    if (opt.demo && screen.match != nullptr) {
        pilot.emplace(opt.seed);
    }
    std::unique_ptr<std::FILE, FileCloser> videoOut;
    if (video) {
        videoOut.reset(std::fopen(opt.videoPath, "wb"));
        if (videoOut == nullptr) {
            SDL_Log("cannot open %s for the video", opt.videoPath);
            return 1;
        }
    }
    const bool benchShot = opt.screenshotPath != nullptr && screen.bench != nullptr;
    const bool briefShot = opt.screenshotPath != nullptr && opt.briefShot;
    const int shotFrame =
        opt.screenshotFrame > 0 ? opt.screenshotFrame : (benchShot ? kBenchShotFrame : kMatchShotFrame);
    if (benchShot) {
        screen.bench->setDesign(0, prosthetic::game::starterBlueprint(0));
        // Show a chosen socket's card too: slot 1 is the core's socket 1, where this starter has its arm.
        screen.bench->command(
            0, prosthetic::game::BenchCommand{prosthetic::game::BenchCommandKind::SelectSocket, 1});
    }

    while (window->pumpEvents(&handleEvent, &sink)) {
        const prosthetic::u64 now = SDL_GetTicksNS();
        const prosthetic::u64 frameNs = now - last;
        last = now;

        if (recording && !opt.botsOnly) {
            pushRecordedTouches(layout, frame);
        }
        // Sample once per rendered frame; every tick of this frame sees the same input.
        auto frames = input.sample();
        if (benchShot || briefShot) {
            frames[0] = prosthetic::InputFrame{}; // the same picture whatever the machine has plugged in
        }
        screen.handle(sink.screen);
        sink.screen.reset();

        // A screenshot run steps exactly one tick per frame so the image is reproducible.
        const int steps = scripted ? clock.advance(scriptedStep)
                                   : clock.advance(static_cast<prosthetic::f64>(frameNs) * 1e-9);
        for (int s = 0; s < steps; ++s) {
            if (pilot.has_value()) {
                frames[0] = pilot->step(*screen.match, static_cast<prosthetic::f32>(tickSeconds));
            }
            screen.step(frames);
        }
        const prosthetic::u64 simulated = SDL_GetTicksNS();

        titleTimer += frameNs;
        if (titleTimer >= kSecondNs) {
            titleTimer -= kSecondNs;
            char perf[96];
            std::snprintf(perf, sizeof perf, " - tick %llu  sim %.2f ms  draw %.2f ms  %.0f fps",
                          static_cast<unsigned long long>(clock.tickCount()), simMs.mean, drawMs.mean,
                          frameMs.mean > 0.0 ? 1000.0 / frameMs.mean : 0.0);
            const std::string title = std::string(kTitle) + perf;
            SDL_SetWindowTitle(window->sdl(), title.c_str());
        }

        assets.update(); // picks up edited data files
        screen.retune(assets.currentTuning(), assets.tuningVersion());
        // View Worlds read the arenas, interpolate between the last two ticks and draw.
        screen.render(window->renderer(), static_cast<prosthetic::f32>(clock.alpha()),
                      scripted ? static_cast<prosthetic::f32>(scriptedStep)
                               : static_cast<prosthetic::f32>(static_cast<prosthetic::f64>(frameNs) * 1e-9),
                      assets.currentTheme());
        if (kTouchDevice || opt.touchOverlay || prosthetic::input::touchSeen(input.world)) {
            prosthetic::game::drawTouchOverlay(window->renderer(), input.world);
        }
        // Draw time stops before present, which waits for vsync.
        const prosthetic::u64 drawn = SDL_GetTicksNS();
        simMs.add(static_cast<prosthetic::f64>(simulated - now) * 1e-6);
        drawMs.add(static_cast<prosthetic::f64>(drawn - simulated) * 1e-6);
        frameMs.add(static_cast<prosthetic::f64>(frameNs) * 1e-6);
        if (video) {
            if (!writeVideoFrame(window->renderer(), videoOut.get())) {
                return 1;
            }
            if ((pilot.has_value() && pilot->finished()) || ++frame == kVideoMaxFrames) {
                return 0;
            }
        } else if (recording) {
            const int first = opt.botsOnly ? opt.screenshotFrame : 0;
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
        } else if (scripted && ++frame == shotFrame) {
            return saveScreenshot(window->renderer(), opt.screenshotPath) ? 0 : 1;
        }
        SDL_RenderPresent(window->renderer());
    }
    return 0;
}

int usage() {
    std::fprintf(
        stderr,
        "usage: prosthetic_olympics [--assets DIR] [--bots-only | --bench] [--seed N] [--rounds 1-3] "
        "[--touch]\n"
        "                           [--screenshot FILE.bmp [--frame N] [--brief] | --record DIR]\n"
        "       prosthetic_olympics --demo [--video FILE] [--seed N] [--rounds 1-3]\n"
        "                           the person's match played by itself; --video writes raw RGB24\n"
        "                           1280x720 frames at 30 fps (for ffmpeg) and exits after the match\n"
        "       prosthetic_olympics --headless-ticks N     sandbox script, prints the state hash\n"
        "       prosthetic_olympics --replay FILE.porec     watch a saved input log re-simulate\n"
        "       prosthetic_olympics --headless-match SEED [--save-records DIR]\n"
        "                           bots-only match: prints scores and hash, saves input logs\n"
        "       prosthetic_olympics --verify-replay FILE.porec  re-simulate, compare every tick's hash\n"
        "       prosthetic_olympics --profile-match SEED    time a bots-only match tick by tick\n"
        "       with --bots-only, --record DIR saves --frames N frames (default 480) from --frame on\n");
    return 2;
}

bool parsePositive(const char* s, prosthetic::u64& out) {
    if (s == nullptr || *s < '0' || *s > '9') {
        return false; // also rejects signs and leading whitespace
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0' || v == 0) {
        return false;
    }
    out = static_cast<prosthetic::u64>(v);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    // Headless runs never read data files: they must hash the same on every machine.
    if (argc == 3 && std::strcmp(argv[1], "--headless-ticks") == 0) {
        prosthetic::u64 ticks = 0;
        return parsePositive(argv[2], ticks) ? runHeadless(ticks) : usage();
    }
    if ((argc == 3 || argc == 5) && std::strcmp(argv[1], "--headless-match") == 0) {
        prosthetic::u64 seed = 0;
        const bool records = argc == 5 && std::strcmp(argv[3], "--save-records") == 0;
        if (!parsePositive(argv[2], seed) || (argc == 5 && !records)) {
            return usage();
        }
        return runHeadlessMatch(seed, records ? argv[4] : nullptr);
    }
    if (argc == 3 && std::strcmp(argv[1], "--profile-match") == 0) {
        prosthetic::u64 seed = 0;
        return parsePositive(argv[2], seed) ? runProfileMatch(seed) : usage();
    }
    if (argc == 3 && std::strcmp(argv[1], "--verify-replay") == 0) {
        return verifyReplay(argv[2]);
    }
    WindowedOptions opt;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool hasValue = i + 1 < argc;
        prosthetic::u64 n = 0;
        if (std::strcmp(a, "--assets") == 0 && hasValue) {
            opt.assetDir = argv[++i];
        } else if (std::strcmp(a, "--touch") == 0) {
            opt.touchOverlay = true;
        } else if (std::strcmp(a, "--bots-only") == 0) {
            opt.botsOnly = true;
        } else if (std::strcmp(a, "--bench") == 0) {
            opt.benchOnly = true;
        } else if (std::strcmp(a, "--demo") == 0) {
            opt.demo = true;
        } else if (std::strcmp(a, "--video") == 0 && hasValue) {
            opt.videoPath = argv[++i];
        } else if (std::strcmp(a, "--brief") == 0) {
            opt.briefShot = true;
        } else if (std::strcmp(a, "--seed") == 0 && hasValue && parsePositive(argv[i + 1], n)) {
            opt.seed = n;
            ++i;
        } else if (std::strcmp(a, "--rounds") == 0 && hasValue && parsePositive(argv[i + 1], n) &&
                   n <= prosthetic::game::kMaxRounds) {
            opt.rounds = static_cast<prosthetic::u32>(n);
            ++i;
        } else if (std::strcmp(a, "--record") == 0 && hasValue) {
            opt.recordDir = argv[++i];
        } else if (std::strcmp(a, "--frames") == 0 && hasValue && parsePositive(argv[i + 1], n) &&
                   n <= 36000) {
            opt.recordFrames = static_cast<int>(n);
            ++i;
        } else if (std::strcmp(a, "--replay") == 0 && hasValue) {
            opt.replayPath = argv[++i];
        } else if (std::strcmp(a, "--screenshot") == 0 && hasValue) {
            opt.screenshotPath = argv[++i];
        } else if (std::strcmp(a, "--frame") == 0 && hasValue && parsePositive(argv[i + 1], n) &&
                   n < 100000) {
            opt.screenshotFrame = static_cast<int>(n);
            ++i;
        } else {
            return usage();
        }
    }
    if (opt.videoPath != nullptr && !opt.demo) {
        return usage(); // the video is of the demo match
    }
    if (opt.demo && (opt.benchOnly || opt.botsOnly || opt.briefShot || opt.replayPath != nullptr ||
                     opt.screenshotPath != nullptr || opt.recordDir != nullptr)) {
        return usage(); // the demo is the person's match, played through
    }
    if (opt.replayPath != nullptr && (opt.benchOnly || opt.botsOnly || opt.recordDir != nullptr)) {
        return usage(); // a replay plays what it recorded: no bench, no bots, no recording
    }
    if (opt.recordDir != nullptr && !opt.botsOnly) {
        opt.benchOnly = true; // touches drive player 1 on the bench
    }
    if (opt.briefShot && (opt.screenshotPath == nullptr || opt.benchOnly || opt.botsOnly)) {
        return usage(); // the event card is only on screen while the person's match waits
    }
    if (opt.screenshotPath != nullptr && !opt.benchOnly && !opt.briefShot && opt.replayPath == nullptr) {
        opt.botsOnly = true; // a scripted match: nobody to press anything
    }
    return runWindowed(opt);
}
