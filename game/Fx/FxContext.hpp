#pragma once

#include <span>
#include <vector>

#include "Core/Math.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"
#include "Fx/Synth.hpp"
#include "Match/MatchFlow.hpp"

namespace nuts_bolts::game {

// The FX World (a fifth World beside simulation, input, view and assets; ADR 0011): what the
// match does turns into sounds, music and hit feel (hitstop and screen shake). It only reads
// the match, after its steps, so nothing here can change a hash or a replay.

inline constexpr u32 SAMPLE_RATE = 48000;
inline constexpr u32 MAX_VOICES = 24;
inline constexpr u32 MAX_SAME_SOUND = 3; // one more of a sound already playing this often is dropped
// Seconds between two starts of the same sound: a scrum's dozen hits a second become a few.
f32 GetSoundGap(Sound s);

// A sound asked for this frame. Entity per request; playCues turns it into a Voice entity.
struct SoundCue {
    Sound sound;
    f32 pitch;
    f32 gain;
    f32 pan;
};

// Singleton: the master bus.
struct Mixer {
    f32 master = 1.0f;
    f32 music = 0.7f;      // music bus, under master
    f32 musicLevel = 0.0f; // eases towards the phase's level
    bool isMuted = false;
    u32 seed = 0x2545f491u;                   // noise seeds for new voices
    std::array<f32, SOUND_COUNT> lastStart{}; // fx time of each sound's newest voice
    f64 time = 0.0;                           // seconds of audio mixed
};

// Singleton: the little band. Four bars of C, Am, F, G in sixteenth steps.
struct Music {
    f32 bpm = 112.0f;
    f32 stepTimer = 0.0f;
    u32 step = 0;
    f32 level = 0.0f;        // 0 silent, 1 full, from the match phase
    bool hasShaker = false;  // the shaker joins while a contest plays
    bool isHurrying = false; // the last seconds of a contest: a quarter faster
};

// Singleton: where ListenToMatch left off in the match's feeds and phases.
struct MatchSoundCursor {
    bool isPrimed = false;
    u32 soundSerial = 0;
    MatchPhase phase = MatchPhase::Lobby;
    u8 round = 0;
    i32 lastCountdownSecond = -1; // whole seconds left when last beeped
    u32 marketTakenCount = 0;     // offers taken so far
    u32 awardsShownCount = 0;     // titles revealed so far
    std::array<f32, MAX_CONTESTANTS> oofCooldown{};
    u8 peopleMask = 1u << HUMAN_SEAT; // a bit per seat a person plays (their sounds are nearer)
};

// Singleton: how far the highlight replay's sound feed has been heard.
struct ReplaySoundCursor {
    u32 serial = 0;
    bool isListening = false; // a highlight is on; when one starts the cursor skips what came before
};
// The highlight replays at half speed; its sounds play this much lower.
inline constexpr f32 REPLAY_PITCH = 0.72f;

// Singleton: the hit feel. Trauma eases off; the shake is trauma squared, so small hits barely
// move the screen and big ones shake it hard.
inline constexpr f32 SHAKE_PIXELS = 10.0f;
inline constexpr f32 TRAUMA_FADE = 1.6f;      // per second
inline constexpr f32 HITSTOP_COOLDOWN = 0.4f; // seconds after a freeze before the next can start
struct HitFeel {
    f32 trauma = 0.0f;
    f32 hitstop = 0.0f;  // seconds the simulation still holds
    f32 cooldown = 0.0f; // seconds before another hitstop may start
    f32 time = 0.0f;
};

// Asks for a sound (pitch varied a little unless exact).
void CueSound(ecs::World& fx, Sound s, f32 gain, f32 pitch = 1.0f, bool isExact = false);
// Adds trauma and asks for a freeze (ignored while the last one cools down).
void AddHitFeel(ecs::World& fx, f32 trauma, f32 hitstop);

// Reads the match's sound feed and phase changes since last call and cues what they sound like.
void ListenToMatch(ecs::World& fx, MatchFlow& match);
// Reads a highlight replay's events since last call and cues them in slow motion: lower,
// quieter, no trash talk or freeze. The feed's serial only ever grows.
void ListenToReplay(ecs::World& fx, const SoundFeed& feed);

struct FxContext {
    ecs::World world;
    ecs::Scheduler scheduler;
    std::vector<f32> mix; // the last mixed block, interleaved stereo
    u64 frame = 0;

    FxContext();
    FxContext(const FxContext&) = delete;
    FxContext& operator=(const FxContext&) = delete;

    // After the frame's steps: listens to the match (if any) and to a highlight replay's feed
    // (if one is playing), runs the music and the hit feel for `seconds` of presentation time, and
    // mixes `frames` stereo frames into mix.
    std::span<const f32> Update(MatchFlow* match, f32 seconds, u32 frames, const SoundFeed* replay = nullptr);
    // True while a hitstop holds the simulation.
    bool IsFrozen();
    // This frame's screen shake, in render pixels.
    Vec2 ShakeOffset();
    void SetMuted(bool isMuted);
    bool IsMuted();
};

} // namespace nuts_bolts::game
