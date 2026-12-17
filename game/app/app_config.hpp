#pragma once

#include "core/types.hpp"
#include "input/input_components.hpp"
#include "match/match.hpp"

// The executable's settings: window size, scripted-run lengths and the command-line options of
// a windowed run. Everything under game/app/ is the program around the game: command
// line modes, the window loop and what the person does to the screen.
namespace nuts_bolts::app {

inline constexpr nuts_bolts::u32 kPlayers = nuts_bolts::input::kMaxLocalPlayers; // seats in a match
// Input players, one per seat: 1P has the keyboard, mouse and touch (and the first gamepad while
// nobody else plays); 2P-4P get a gamepad when they join. Seats nobody plays are the computers'.
inline constexpr nuts_bolts::u32 kLocalPlayers = kPlayers;
inline constexpr nuts_bolts::u32 kBenchPlayers = 1; // --bench: the person's bench alone
inline constexpr std::size_t kMaxClicksPerFrame = 16;
inline constexpr int kMaxStepsPerFrame = 5;
inline constexpr int kWindowWidth = 1280;
inline constexpr int kWindowHeight = 720;
inline constexpr int kBenchShotFrame = 120; // frame --screenshot captures on the bench (2 s at 60 Hz)
inline constexpr int kMatchShotFrame = 600; // ... and in a bots-only match (7 s into the first contest)
inline constexpr int kRecordFrames = 480;   // frames saved by --record (8 s at 60 Hz)
// --demo --video: one frame every second tick (30 a second at 60 Hz), and a demo that never
// finishes still stops after 20 minutes of video.
inline constexpr int kVideoTicksPerFrame = 2;
inline constexpr int kVideoMaxFrames = 30 * 60 * 20;
inline constexpr const char* kTitle = "螺絲大亂鬥"; // user-facing string; sources are UTF-8
// The UI font, copied next to the executable (or into the iOS bundle) by the build.
inline constexpr const char* kFontFile = "fonts/Iansui-Regular.ttf";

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
    nuts_bolts::u32 rounds = nuts_bolts::game::kDefaultRounds;
    // People playing from the start (1-4): 1P on the keyboard, 2P-4P on gamepads in the order
    // they were connected. More can join on the first contest card by pressing Start.
    nuts_bolts::u32 peopleCount = 1;
    // Always draw the touch overlay and let the mouse act as a finger (desktop testing).
    bool hasTouchOverlay = false;
    // Save recordFrames frames as DIR/frame_NNNN.bmp and exit. On the bench animated touches
    // drive player 1; with isBotsOnly the match plays and recording starts at screenshotFrame.
    const char* recordDir = nullptr;
    int recordFrames = kRecordFrames;
    // The person's match played by match/autopilot.hpp: it reads each screen, edits the first
    // bench, test-drives and plays the contests (live, or for --video).
    bool isDemo = false;
    // With demo: every kVideoTicksPerFrame-th tick's frame as raw RGB24 (kWindowWidth x kWindowHeight,
    // 30 a second) into this file until the match is over, then exit. Meant for a pipe to ffmpeg.
    const char* videoPath = nullptr;
    // With videoPath: the sound of those frames as a 48 kHz stereo 16-bit WAV, sample-exact
    // (1600 frames of audio per video frame), so ffmpeg can mux the two.
    const char* audioPath = nullptr;
    // No sound (M toggles it while playing).
    bool isMuted = false;
    // Watch this input log re-simulate instead of playing.
    const char* replayPath = nullptr;
    // Read data files from this directory instead of the default (see findAssetDirectory).
    const char* assetDir = nullptr;
};

} // namespace nuts_bolts::app
