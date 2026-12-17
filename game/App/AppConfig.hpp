#pragma once

#include "Core/Types.hpp"
#include "Input/InputComponents.hpp"
#include "Match/MatchFlow.hpp"

// The executable's settings: window size, scripted-run lengths and the command-line options of
// a windowed run. Everything under game/App/ is the program around the game: command
// line modes, the window loop and what the person does to the screen.
namespace nuts_bolts::app {

inline constexpr nuts_bolts::u32 PLAYERS = nuts_bolts::input::MAX_LOCAL_PLAYERS; // seats in a match
// Input players, one per seat: 1P has the keyboard, mouse and touch (and the first gamepad while
// nobody else plays); 2P-4P get a gamepad when they join. Seats nobody plays are the computers'.
inline constexpr nuts_bolts::u32 LOCAL_PLAYERS = PLAYERS;
inline constexpr nuts_bolts::u32 BENCH_PLAYERS = 1; // --bench: the person's bench alone
inline constexpr std::size_t MAX_CLICKS_PER_FRAME = 16;
inline constexpr int MAX_STEPS_PER_FRAME = 5;
inline constexpr int WINDOW_WIDTH = 1280;
inline constexpr int WINDOW_HEIGHT = 720;
inline constexpr int BENCH_SHOT_FRAME = 120; // frame --screenshot captures on the bench (2 s at 60 Hz)
inline constexpr int MATCH_SHOT_FRAME = 600; // ... and in a bots-only match (7 s into the first contest)
inline constexpr int RECORD_FRAMES = 480;    // frames saved by --record (8 s at 60 Hz)
// --demo --video: one frame every second tick (30 a second at 60 Hz), and a demo that never
// finishes still stops after 20 minutes of video.
inline constexpr int VIDEO_TICKS_PER_FRAME = 2;
inline constexpr int VIDEO_MAX_FRAMES = 30 * 60 * 20;
inline constexpr const char* TITLE = "螺絲大亂鬥"; // user-facing string; sources are UTF-8
// The UI font, copied next to the executable (or into the iOS bundle) by the build.
inline constexpr const char* FONT_FILE = "fonts/Iansui-Regular.ttf";

struct WindowedOptions {
    // Capture one frame to this file and exit; the run is scripted (bots, fixed steps).
    const char* screenshotPath = nullptr;
    int screenshotFrame = 0; // 0: the mode's default
    // Only the build bench (no lobby or contests); --record implies it.
    bool isBenchOnly = false;
    // No lobby: bots fill every seat and play match after match.
    bool isBotsOnly = false;
    // With a screenshot: the person's match instead of a bots-only one, which waits on the
    // first contest card because nobody presses anything.
    bool isBriefShot = false;
    nuts_bolts::u64 seed = 1;
    nuts_bolts::u32 rounds = nuts_bolts::game::DEFAULT_ROUNDS;
    // People playing from the start (1-4): 1P on the keyboard, 2P-4P on gamepads in the order
    // they were connected. More can join on the first contest card by pressing Start.
    nuts_bolts::u32 peopleCount = 1;
    // Always draw the touch overlay and let the mouse act as a finger (desktop testing).
    bool hasTouchOverlay = false;
    // Save recordFrames frames as DIR/frame_NNNN.bmp and exit. On the bench animated touches
    // drive player 1; with isBotsOnly the match plays and recording starts at screenshotFrame.
    const char* recordDir = nullptr;
    int recordFrames = RECORD_FRAMES;
    // The person's match played by Match/Autopilot.hpp: it reads each screen, edits the first
    // bench, test-drives and plays the contests (live, or for --video).
    bool isDemo = false;
    // With demo: every VIDEO_TICKS_PER_FRAME-th tick's frame as raw RGB24 (WINDOW_WIDTH x WINDOW_HEIGHT,
    // 30 a second) into this file until the match is over, then exit. Meant for a pipe to ffmpeg.
    const char* videoPath = nullptr;
    // With videoPath: the sound of those frames as a 48 kHz stereo 16-bit WAV, sample-exact
    // (1600 frames of audio per video frame), so ffmpeg can mux the two.
    const char* audioPath = nullptr;
    // No sound (M toggles it while playing).
    bool isMuted = false;
    // Watch this input log re-simulate instead of playing.
    const char* replayPath = nullptr;
    // Read data files from this directory instead of the default (see FindAssetDirectory).
    const char* assetDir = nullptr;
};

} // namespace nuts_bolts::app
