#pragma once

#include "core/types.hpp"
#include "input/input_components.hpp"
#include "match/match.hpp"

// The executable's settings: window size, scripted-run lengths and the command-line options of
// a windowed run. Everything under game/app/ is the program around the game library: command
// line modes, the window loop and what the person does to the screen.
namespace prosthetic::app {

inline constexpr prosthetic::u32 kPlayers = prosthetic::input::kMaxLocalPlayers; // seats in a match
// Input players, one per seat: 1P has the keyboard, mouse and touch (and the first gamepad while
// nobody else plays); 2P-4P get a gamepad when they join. Seats nobody plays are the computers'.
inline constexpr prosthetic::u32 kLocalPlayers = kPlayers;
inline constexpr prosthetic::u32 kBenchPlayers = 1; // --bench: the person's bench alone
inline constexpr std::size_t kMaxClicksPerFrame = 16;
inline constexpr int kMaxStepsPerFrame = 5;
inline constexpr int kWindowW = 1280;
inline constexpr int kWindowH = 720;
inline constexpr int kBenchShotFrame = 120; // frame --screenshot captures on the bench (2 s at 60 Hz)
inline constexpr int kMatchShotFrame = 600; // ... and in a bots-only match (7 s into the first event)
inline constexpr int kRecordFrames = 480;   // frames saved by --record (8 s at 60 Hz)
// --demo --video: one frame every second tick (30 a second at 60 Hz), and a demo that never
// finishes still stops after 20 minutes of video.
inline constexpr int kVideoTicksPerFrame = 2;
inline constexpr int kVideoMaxFrames = 30 * 60 * 20;
inline constexpr const char* kTitle = "義肢奧運會"; // user-facing string; sources are UTF-8
// The UI font, copied next to the executable (or into the iOS bundle) by the build.
inline constexpr const char* kFontFile = "fonts/Iansui-Regular.ttf";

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
    // People playing from the start (1-4): 1P on the keyboard, 2P-4P on gamepads in the order
    // they were connected. More can join on the first event card by pressing Start.
    prosthetic::u32 people = 1;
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
    // With videoPath: the sound of those frames as a 48 kHz stereo 16-bit WAV, sample-exact
    // (1600 frames of audio per video frame), so ffmpeg can mux the two.
    const char* audioPath = nullptr;
    // No sound (M toggles it while playing).
    bool mute = false;
    // Watch this input log re-simulate instead of playing.
    const char* replayPath = nullptr;
    // Read data files from this directory instead of the default (see findAssetDirectory).
    const char* assetDir = nullptr;
};

} // namespace prosthetic::app
