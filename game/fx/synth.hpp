#pragma once

#include <span>

#include "core/types.hpp"

namespace nuts_bolts::game {

// Every sound the game makes, synthesized on the fly: no audio files to ship, and the
// cardboard-and-tape look gets cardboard-and-tape noises (spec 1.x: sound).
enum class Sound : u8 {
    Jump,    // a quick rising blip
    Spring,  // piston: a wobbly boing
    Punch,   // glove: a slap with a low body
    Honk,    // horn: a two-reed clown honk
    Clamp,   // claw closing on something: a click
    Thud,    // a hard hit: cardboard thump
    Snap,    // a part breaking off: crack and tape rip
    Pop,     // a balloon breaking off
    Tape,    // picking a part up, or a market card: a short zip
    Whistle, // falling out: a descending slide whistle
    Wah,     // eliminated: four sad trombone notes
    Respawn, // back in: three rising blips
    Ding,    // crossing the finish line: a bell (pitch by place)
    Goal,    // a goal: a rising arpeggio
    OwnGoal, // the ball went in for nobody: a low bwomp
    Spook,   // a ghost drops a hazard: a wobbly woo
    Beep,    // countdown 3, 2, 1
    Go,      // countdown done
    Referee, // the contest is over: a trilled whistle
    Paper,   // a screen change: a paper whoosh
    Fanfare, // you won the round or the match
    Oof,     // a rig's voice when hit (pitch = the player's voice)
    Babble,  // a computer talking: gibberish syllables (pitch = its voice)
    Bass,    // music: pitch is the note in Hz
    Pluck,   // music: pitch is the note in Hz
    Shaker,  // music: a soft tick
    Count
};
inline constexpr u32 SOUND_COUNT = static_cast<u32>(Sound::Count);

// How long a sound plays at pitch 1, in seconds.
f32 GetSoundSeconds(Sound s);

// One playing sound: which, how, and how far along. Plain data; the oscillator phases and
// filter states live here so a voice renders the same samples however the mix is chunked.
struct Voice {
    Sound sound = Sound::Jump;
    f32 pitch = 1.0f; // a frequency multiplier, or the note in Hz for the music sounds
    f32 gain = 1.0f;
    f32 pan = 0.0f;      // -1 left .. 1 right
    u32 sampleIndex = 0; // samples rendered so far
    u32 length = 0;      // samples in all
    f32 phase[4] = {};
    f32 lowPass[3] = {};
    f32 heldSample = 0.0f; // sample-and-hold for crackle
    u32 noise = 1;         // xorshift state, never 0
};

// A voice for sound s, ready to render at the given sample rate. seed varies the noise.
Voice MakeVoice(Sound s, f32 pitch, f32 gain, f32 pan, u32 rate, u32 seed);
// Adds the voice's next frames into out (interleaved stereo, out.size() / 2 frames) and
// advances it. Returns false once it has played to its end.
bool RenderVoice(Voice& v, std::span<f32> out, u32 rate);

} // namespace nuts_bolts::game
