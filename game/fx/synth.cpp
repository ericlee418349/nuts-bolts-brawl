#include "fx/synth.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace nuts_bolts::game {

namespace {

constexpr f32 TAU = 6.28318530718f;

constexpr std::array<f32, SOUND_COUNT> SECONDS{
    0.14f, // Jump
    0.40f, // Spring
    0.20f, // Punch
    0.32f, // Honk
    0.07f, // Clamp
    0.24f, // Thud
    0.30f, // Snap
    0.12f, // Pop
    0.16f, // Tape
    0.80f, // Whistle
    1.70f, // Wah
    0.24f, // Respawn
    0.90f, // Ding
    0.95f, // Goal
    0.60f, // OwnGoal
    0.65f, // Spook
    0.15f, // Beep
    0.45f, // Go
    0.55f, // Referee
    0.32f, // Paper
    1.50f, // Fanfare
    0.12f, // Oof
    0.55f, // Babble
    0.36f, // Bass
    0.42f, // Pluck
    0.06f, // Shaker
};

// Attack, then exponential decay with time constant `decay`.
f32 ComputeHitEnvelope(f32 t, f32 attack, f32 decay) {
    return t < attack ? t / attack : std::exp(-(t - attack) / decay);
}
// Attack, hold, linear release to zero at `len`.
f32 ComputeHoldEnvelope(f32 t, f32 attack, f32 len, f32 release) {
    if (t < attack) {
        return t / attack;
    }
    if (t > len - release) {
        return std::max(0.0f, (len - t) / release);
    }
    return 1.0f;
}

// Oscillators: advance the phase by hz * dt and return the wave at the old phase.
f32 AdvancePhase(f32& phase, f32 hz, f32 dt) {
    const f32 p = phase;
    phase += hz * dt;
    phase -= std::floor(phase);
    return p;
}
f32 GenerateSine(f32& phase, f32 hz, f32 dt) {
    return std::sin(TAU * AdvancePhase(phase, hz, dt));
}
f32 GenerateTriangle(f32& phase, f32 hz, f32 dt) {
    return 4.0f * std::abs(AdvancePhase(phase, hz, dt) - 0.5f) - 1.0f;
}
f32 GenerateSaw(f32& phase, f32 hz, f32 dt) {
    return 2.0f * AdvancePhase(phase, hz, dt) - 1.0f;
}
f32 GenerateSquare(f32& phase, f32 hz, f32 dt) {
    return AdvancePhase(phase, hz, dt) < 0.5f ? 1.0f : -1.0f;
}

f32 GenerateNoise(u32& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<f32>(s) * (2.0f / 4294967295.0f) - 1.0f;
}
// One-pole low-pass towards x at cutoff hz.
f32 ApplyLowPass(f32& state, f32 x, f32 hz, f32 dt) {
    const f32 a = 1.0f - std::exp(-TAU * hz * dt);
    state += a * (x - state);
    return state;
}

// Notes of a little tune: which one plays at time t, and how far into it.
struct NoteAt {
    u32 index;
    f32 t;
};
template <std::size_t N>
NoteAt FindNoteAt(const std::array<f32, N>& starts, f32 t) {
    u32 i = 0;
    while (i + 1 < N && t >= starts[i + 1]) {
        ++i;
    }
    return NoteAt{i, t - starts[i]};
}

f32 SampleVoice(Voice& v, f32 t, f32 u, f32 dt) {
    const f32 p = v.pitch;
    f32* ph = v.phase;
    switch (v.sound) {
    case Sound::Jump:
        return 0.5f * GenerateTriangle(ph[0], (260.0f + 520.0f * u) * p, dt) *
               ComputeHitEnvelope(t, 0.004f, 0.05f);
    case Sound::Spring: {
        const f32 rise = std::min(t / 0.1f, 1.0f);
        const f32 wobble = 1.0f + 0.18f * std::sin(TAU * 16.0f * t) * std::exp(-4.0f * t);
        return 0.7f * GenerateSine(ph[0], (170.0f + 260.0f * rise) * p * wobble, dt) *
               ComputeHitEnvelope(t, 0.003f, 0.13f);
    }
    case Sound::Punch: {
        const f32 body = GenerateSine(ph[0], (140.0f - 80.0f * std::min(t / 0.12f, 1.0f)) * p, dt) *
                         ComputeHitEnvelope(t, 0.002f, 0.06f);
        const f32 slap = ApplyLowPass(v.lowPass[0], GenerateNoise(v.noise), 1800.0f, dt) *
                         ComputeHitEnvelope(t, 0.001f, 0.02f);
        return 0.8f * (body + 1.6f * slap);
    }
    case Sound::Honk: {
        const f32 bend = 1.0f - 0.03f * u;
        const f32 reeds =
            GenerateSquare(ph[0], 420.0f * p * bend, dt) + GenerateSquare(ph[1], 530.0f * p * bend, dt);
        return 0.22f * ApplyLowPass(v.lowPass[0], reeds, 2500.0f, dt) *
               ComputeHoldEnvelope(t, 0.01f, 0.32f, 0.08f);
    }
    case Sound::Clamp: {
        const f32 n = GenerateNoise(v.noise);
        const f32 high = n - ApplyLowPass(v.lowPass[0], n, 3000.0f, dt);
        return 0.6f * (high * ComputeHitEnvelope(t, 0.0005f, 0.008f) +
                       0.4f * GenerateSine(ph[0], 1500.0f * p, dt) * ComputeHitEnvelope(t, 0.001f, 0.02f));
    }
    case Sound::Thud: {
        // Cardboard: a band of noise around 300-1200 Hz that dies fast, over a short low knock.
        const f32 n = GenerateNoise(v.noise);
        const f32 band =
            ApplyLowPass(v.lowPass[0], n, 1200.0f * p, dt) - ApplyLowPass(v.lowPass[1], n, 300.0f * p, dt);
        const f32 box = band * ComputeHitEnvelope(t, 0.001f, 0.035f);
        const f32 knock =
            GenerateSine(ph[0], (150.0f - 50.0f * u) * p, dt) * ComputeHitEnvelope(t, 0.002f, 0.04f);
        return 0.7f * (3.2f * box + 0.6f * knock);
    }
    case Sound::Snap: {
        const f32 n = GenerateNoise(v.noise);
        const f32 crack =
            (n - ApplyLowPass(v.lowPass[0], n, 2500.0f, dt)) * ComputeHitEnvelope(t, 0.0005f, 0.012f);
        // Tape tearing: band-passed noise, chopped by a 90 Hz random gate.
        if (AdvancePhase(ph[0], 90.0f * p, dt) < 0.05f) {
            v.heldSample = GenerateNoise(v.noise) > -0.2f ? 1.0f : 0.35f;
        }
        const f32 band =
            ApplyLowPass(v.lowPass[1], n, 4500.0f, dt) - ApplyLowPass(v.lowPass[2], n, 900.0f, dt);
        const f32 rip = band * v.heldSample * ComputeHitEnvelope(t, 0.004f, 0.12f);
        return 0.6f * (1.2f * crack + 1.6f * rip);
    }
    case Sound::Pop: {
        const f32 n = GenerateNoise(v.noise);
        const f32 snap =
            (n - ApplyLowPass(v.lowPass[0], n, 2000.0f, dt)) * ComputeHitEnvelope(t, 0.0003f, 0.01f);
        return 1.5f * snap + 0.6f * GenerateSine(ph[0], (800.0f - 600.0f * u) * p, dt) *
                                 ComputeHitEnvelope(t, 0.001f, 0.03f);
    }
    case Sound::Tape:
        return 0.9f * ApplyLowPass(v.lowPass[0], GenerateNoise(v.noise), (1500.0f + 6000.0f * u) * p, dt) *
               ComputeHitEnvelope(t, 0.01f, 0.06f);
    case Sound::Whistle: {
        const f32 f = (1500.0f - 1150.0f * std::pow(u, 0.8f)) * p * (1.0f + 0.03f * std::sin(TAU * 7.0f * t));
        const f32 breath = ApplyLowPass(v.lowPass[0], GenerateNoise(v.noise), 3000.0f, dt);
        return (0.28f * GenerateSine(ph[0], f, dt) + 0.05f * breath) *
               ComputeHoldEnvelope(t, 0.02f, 0.8f, 0.1f);
    }
    case Sound::Wah: {
        static constexpr std::array<f32, 4> STARTS{0.0f, 0.3f, 0.6f, 0.9f};
        static constexpr std::array<f32, 4> NOTES{233.1f, 220.0f, 207.7f, 196.0f};
        const NoteAt n = FindNoteAt(STARTS, t);
        const bool isLast = n.index + 1 == NOTES.size();
        const f32 vib = isLast ? 1.0f + 0.02f * std::sin(TAU * 5.0f * n.t) : 1.0f;
        const f32 len = isLast ? 0.8f : 0.3f;
        const f32 env = ComputeHoldEnvelope(n.t, 0.03f, len, isLast ? 0.3f : 0.06f);
        const f32 tone = ApplyLowPass(v.lowPass[0], GenerateSaw(ph[0], NOTES[n.index] * p * vib, dt),
                                      500.0f + 1500.0f * env, dt);
        return 0.32f * tone * env;
    }
    case Sound::Respawn: {
        static constexpr std::array<f32, 3> STARTS{0.0f, 0.07f, 0.14f};
        static constexpr std::array<f32, 3> NOTES{523.3f, 659.3f, 784.0f};
        const NoteAt n = FindNoteAt(STARTS, t);
        return 0.2f * ApplyLowPass(v.lowPass[0], GenerateSquare(ph[0], NOTES[n.index] * p, dt), 3000.0f, dt) *
               ComputeHitEnvelope(n.t, 0.003f, 0.04f);
    }
    case Sound::Ding: {
        const f32 f = 1046.5f * p;
        const f32 bell = GenerateSine(ph[0], f, dt) + 0.5f * GenerateSine(ph[1], 2.76f * f, dt) +
                         0.25f * GenerateSine(ph[2], 5.4f * f, dt);
        return 0.3f * bell * ComputeHitEnvelope(t, 0.002f, 0.3f);
    }
    case Sound::Goal: {
        static constexpr std::array<f32, 4> STARTS{0.0f, 0.08f, 0.16f, 0.24f};
        static constexpr std::array<f32, 4> NOTES{523.3f, 659.3f, 784.0f, 1046.5f};
        const NoteAt n = FindNoteAt(STARTS, t);
        const f32 decay = n.index + 1 == NOTES.size() ? 0.3f : 0.08f;
        return 0.35f * GenerateTriangle(ph[0], NOTES[n.index] * p, dt) *
               ComputeHitEnvelope(n.t, 0.004f, decay);
    }
    case Sound::OwnGoal:
        return 0.35f *
               ApplyLowPass(v.lowPass[0], GenerateSquare(ph[0], (160.0f - 70.0f * u) * p, dt), 900.0f, dt) *
               ComputeHoldEnvelope(t, 0.01f, 0.6f, 0.2f);
    case Sound::Spook: {
        const f32 f = (520.0f - 200.0f * u) * p * (1.0f + 0.04f * std::sin(TAU * 6.0f * t));
        return 0.24f * GenerateSine(ph[0], f, dt) * ComputeHoldEnvelope(t, 0.08f, 0.65f, 0.25f);
    }
    case Sound::Beep:
        return 0.35f * GenerateSine(ph[0], 660.0f * p, dt) * ComputeHoldEnvelope(t, 0.005f, 0.15f, 0.04f);
    case Sound::Go:
        return 0.3f * (GenerateSine(ph[0], 990.0f * p, dt) + 0.3f * GenerateSine(ph[1], 1980.0f * p, dt)) *
               ComputeHoldEnvelope(t, 0.005f, 0.45f, 0.2f);
    case Sound::Referee: {
        const f32 trill = 0.6f + 0.4f * std::sin(TAU * 28.0f * t);
        const f32 breath = ApplyLowPass(v.lowPass[0], GenerateNoise(v.noise), 4000.0f, dt);
        return (0.22f * GenerateSine(ph[0], 2800.0f * p, dt) * trill + 0.05f * breath) *
               ComputeHoldEnvelope(t, 0.01f, 0.55f, 0.08f);
    }
    case Sound::Paper: {
        const f32 sweep = u < 0.4f ? u / 0.4f : (1.0f - u) / 0.6f;
        return 0.5f * ApplyLowPass(v.lowPass[0], GenerateNoise(v.noise), 700.0f + 2600.0f * sweep, dt) *
               ComputeHoldEnvelope(t, 0.05f, 0.32f, 0.14f);
    }
    case Sound::Fanfare: {
        static constexpr std::array<f32, 4> STARTS{0.0f, 0.12f, 0.24f, 0.36f};
        static constexpr std::array<f32, 3> NOTES{523.3f, 659.3f, 784.0f};
        const NoteAt n = FindNoteAt(STARTS, t);
        if (n.index < NOTES.size()) {
            return 0.16f *
                   ApplyLowPass(v.lowPass[0], GenerateSquare(ph[0], NOTES[n.index] * p, dt), 2500.0f, dt) *
                   ComputeHitEnvelope(n.t, 0.005f, 0.1f);
        }
        // Then the whole chord with the octave on top, held and fading.
        const f32 chord = GenerateSquare(ph[0], 523.3f * p, dt) + GenerateSquare(ph[1], 659.3f * p, dt) +
                          GenerateSquare(ph[2], 784.0f * p, dt) + GenerateSquare(ph[3], 1046.5f * p, dt);
        return 0.07f * ApplyLowPass(v.lowPass[1], chord, 2200.0f, dt) * ComputeHitEnvelope(n.t, 0.01f, 0.45f);
    }
    case Sound::Oof:
        return 0.24f *
               ApplyLowPass(v.lowPass[0], GenerateSquare(ph[0], 300.0f * p * (1.0f - 0.35f * u), dt), 1800.0f,
                            dt) *
               ComputeHitEnvelope(t, 0.003f, 0.04f);
    case Sound::Babble: {
        // Syllables of 75 ms, each on a new random pitch, through a mouth-ish low-pass: the
        // "blah blah" of a cartoon character, never words.
        constexpr f32 SYLLABLE = 0.075f;
        if (AdvancePhase(ph[1], 1.0f / SYLLABLE, dt) < dt / SYLLABLE) {
            v.heldSample = 0.8f + 0.45f * (0.5f + 0.5f * GenerateNoise(v.noise));
        }
        const f32 inSyllable = std::fmod(t, SYLLABLE);
        const f32 env = ComputeHoldEnvelope(inSyllable, 0.008f, SYLLABLE, 0.025f) *
                        ComputeHoldEnvelope(t, 0.01f, 0.55f, 0.08f);
        const f32 f = 240.0f * p * v.heldSample;
        const f32 buzz = 0.6f * GenerateSquare(ph[0], f, dt) + 0.4f * GenerateSaw(ph[2], 2.0f * f, dt);
        return 0.28f * ApplyLowPass(v.lowPass[0], buzz, 1400.0f * p, dt) * env;
    }
    case Sound::Bass:
        return 0.5f * GenerateTriangle(ph[0], p, dt) * ComputeHitEnvelope(t, 0.005f, 0.15f);
    case Sound::Pluck: {
        const f32 cutoff = 600.0f + 2400.0f * std::exp(-t / 0.08f);
        return 0.2f * ApplyLowPass(v.lowPass[0], GenerateSaw(ph[0], p, dt), cutoff, dt) *
               ComputeHitEnvelope(t, 0.002f, 0.12f);
    }
    case Sound::Shaker: {
        const f32 n = GenerateNoise(v.noise);
        return 0.12f * (n - ApplyLowPass(v.lowPass[0], n, 5000.0f, dt)) *
               ComputeHitEnvelope(t, 0.002f, 0.02f);
    }
    case Sound::Count:
        break;
    }
    return 0.0f;
}

} // namespace

f32 GetSoundSeconds(Sound s) {
    return SECONDS[static_cast<u32>(s)];
}

Voice MakeVoice(Sound s, f32 pitch, f32 gain, f32 pan, u32 rate, u32 seed) {
    Voice v;
    v.sound = s;
    v.pitch = pitch;
    v.gain = gain;
    v.pan = std::clamp(pan, -1.0f, 1.0f);
    v.length = static_cast<u32>(GetSoundSeconds(s) * static_cast<f32>(rate));
    v.noise = seed != 0 ? seed : 0x9e3779b9u;
    return v;
}

bool RenderVoice(Voice& v, std::span<f32> out, u32 rate) {
    const f32 dt = 1.0f / static_cast<f32>(rate);
    // Equal-power pan.
    const f32 angle = (v.pan + 1.0f) * 0.25f * 3.14159265f;
    const f32 left = v.gain * std::cos(angle);
    const f32 right = v.gain * std::sin(angle);
    const std::size_t frames = out.size() / 2;
    for (std::size_t i = 0; i < frames && v.sampleIndex < v.length; ++i, ++v.sampleIndex) {
        const f32 t = static_cast<f32>(v.sampleIndex) * dt;
        const f32 u = static_cast<f32>(v.sampleIndex) / static_cast<f32>(v.length);
        const f32 s = SampleVoice(v, t, u, dt);
        out[2 * i] += s * left;
        out[2 * i + 1] += s * right;
    }
    return v.sampleIndex < v.length;
}

} // namespace nuts_bolts::game
