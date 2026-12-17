#include "fx/synth.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace nuts_bolts::game {

namespace {

constexpr f32 kTau = 6.28318530718f;

constexpr std::array<f32, kSoundCount> kSeconds{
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
f32 computeHitEnvelope(f32 t, f32 attack, f32 decay) {
    return t < attack ? t / attack : std::exp(-(t - attack) / decay);
}
// Attack, hold, linear release to zero at `len`.
f32 computeHoldEnvelope(f32 t, f32 attack, f32 len, f32 release) {
    if (t < attack) {
        return t / attack;
    }
    if (t > len - release) {
        return std::max(0.0f, (len - t) / release);
    }
    return 1.0f;
}

// Oscillators: advance the phase by hz * dt and return the wave at the old phase.
f32 advancePhase(f32& phase, f32 hz, f32 dt) {
    const f32 p = phase;
    phase += hz * dt;
    phase -= std::floor(phase);
    return p;
}
f32 generateSine(f32& phase, f32 hz, f32 dt) {
    return std::sin(kTau * advancePhase(phase, hz, dt));
}
f32 generateTriangle(f32& phase, f32 hz, f32 dt) {
    return 4.0f * std::abs(advancePhase(phase, hz, dt) - 0.5f) - 1.0f;
}
f32 generateSaw(f32& phase, f32 hz, f32 dt) {
    return 2.0f * advancePhase(phase, hz, dt) - 1.0f;
}
f32 generateSquare(f32& phase, f32 hz, f32 dt) {
    return advancePhase(phase, hz, dt) < 0.5f ? 1.0f : -1.0f;
}

f32 generateNoise(u32& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<f32>(s) * (2.0f / 4294967295.0f) - 1.0f;
}
// One-pole low-pass towards x at cutoff hz.
f32 applyLowPass(f32& state, f32 x, f32 hz, f32 dt) {
    const f32 a = 1.0f - std::exp(-kTau * hz * dt);
    state += a * (x - state);
    return state;
}

// Notes of a little tune: which one plays at time t, and how far into it.
struct NoteAt {
    u32 index;
    f32 t;
};
template <std::size_t N>
NoteAt findNoteAt(const std::array<f32, N>& starts, f32 t) {
    u32 i = 0;
    while (i + 1 < N && t >= starts[i + 1]) {
        ++i;
    }
    return NoteAt{i, t - starts[i]};
}

f32 sampleVoice(Voice& v, f32 t, f32 u, f32 dt) {
    const f32 p = v.pitch;
    f32* ph = v.phase;
    switch (v.sound) {
    case Sound::Jump:
        return 0.5f * generateTriangle(ph[0], (260.0f + 520.0f * u) * p, dt) *
               computeHitEnvelope(t, 0.004f, 0.05f);
    case Sound::Spring: {
        const f32 rise = std::min(t / 0.1f, 1.0f);
        const f32 wobble = 1.0f + 0.18f * std::sin(kTau * 16.0f * t) * std::exp(-4.0f * t);
        return 0.7f * generateSine(ph[0], (170.0f + 260.0f * rise) * p * wobble, dt) *
               computeHitEnvelope(t, 0.003f, 0.13f);
    }
    case Sound::Punch: {
        const f32 body = generateSine(ph[0], (140.0f - 80.0f * std::min(t / 0.12f, 1.0f)) * p, dt) *
                         computeHitEnvelope(t, 0.002f, 0.06f);
        const f32 slap = applyLowPass(v.lowPass[0], generateNoise(v.noise), 1800.0f, dt) *
                         computeHitEnvelope(t, 0.001f, 0.02f);
        return 0.8f * (body + 1.6f * slap);
    }
    case Sound::Honk: {
        const f32 bend = 1.0f - 0.03f * u;
        const f32 reeds =
            generateSquare(ph[0], 420.0f * p * bend, dt) + generateSquare(ph[1], 530.0f * p * bend, dt);
        return 0.22f * applyLowPass(v.lowPass[0], reeds, 2500.0f, dt) *
               computeHoldEnvelope(t, 0.01f, 0.32f, 0.08f);
    }
    case Sound::Clamp: {
        const f32 n = generateNoise(v.noise);
        const f32 high = n - applyLowPass(v.lowPass[0], n, 3000.0f, dt);
        return 0.6f * (high * computeHitEnvelope(t, 0.0005f, 0.008f) +
                       0.4f * generateSine(ph[0], 1500.0f * p, dt) * computeHitEnvelope(t, 0.001f, 0.02f));
    }
    case Sound::Thud: {
        // Cardboard: a band of noise around 300-1200 Hz that dies fast, over a short low knock.
        const f32 n = generateNoise(v.noise);
        const f32 band =
            applyLowPass(v.lowPass[0], n, 1200.0f * p, dt) - applyLowPass(v.lowPass[1], n, 300.0f * p, dt);
        const f32 box = band * computeHitEnvelope(t, 0.001f, 0.035f);
        const f32 knock =
            generateSine(ph[0], (150.0f - 50.0f * u) * p, dt) * computeHitEnvelope(t, 0.002f, 0.04f);
        return 0.7f * (3.2f * box + 0.6f * knock);
    }
    case Sound::Snap: {
        const f32 n = generateNoise(v.noise);
        const f32 crack =
            (n - applyLowPass(v.lowPass[0], n, 2500.0f, dt)) * computeHitEnvelope(t, 0.0005f, 0.012f);
        // Tape tearing: band-passed noise, chopped by a 90 Hz random gate.
        if (advancePhase(ph[0], 90.0f * p, dt) < 0.05f) {
            v.heldSample = generateNoise(v.noise) > -0.2f ? 1.0f : 0.35f;
        }
        const f32 band =
            applyLowPass(v.lowPass[1], n, 4500.0f, dt) - applyLowPass(v.lowPass[2], n, 900.0f, dt);
        const f32 rip = band * v.heldSample * computeHitEnvelope(t, 0.004f, 0.12f);
        return 0.6f * (1.2f * crack + 1.6f * rip);
    }
    case Sound::Pop: {
        const f32 n = generateNoise(v.noise);
        const f32 snap =
            (n - applyLowPass(v.lowPass[0], n, 2000.0f, dt)) * computeHitEnvelope(t, 0.0003f, 0.01f);
        return 1.5f * snap + 0.6f * generateSine(ph[0], (800.0f - 600.0f * u) * p, dt) *
                                 computeHitEnvelope(t, 0.001f, 0.03f);
    }
    case Sound::Tape:
        return 0.9f * applyLowPass(v.lowPass[0], generateNoise(v.noise), (1500.0f + 6000.0f * u) * p, dt) *
               computeHitEnvelope(t, 0.01f, 0.06f);
    case Sound::Whistle: {
        const f32 f =
            (1500.0f - 1150.0f * std::pow(u, 0.8f)) * p * (1.0f + 0.03f * std::sin(kTau * 7.0f * t));
        const f32 breath = applyLowPass(v.lowPass[0], generateNoise(v.noise), 3000.0f, dt);
        return (0.28f * generateSine(ph[0], f, dt) + 0.05f * breath) *
               computeHoldEnvelope(t, 0.02f, 0.8f, 0.1f);
    }
    case Sound::Wah: {
        static constexpr std::array<f32, 4> kStarts{0.0f, 0.3f, 0.6f, 0.9f};
        static constexpr std::array<f32, 4> kNotes{233.1f, 220.0f, 207.7f, 196.0f};
        const NoteAt n = findNoteAt(kStarts, t);
        const bool isLast = n.index + 1 == kNotes.size();
        const f32 vib = isLast ? 1.0f + 0.02f * std::sin(kTau * 5.0f * n.t) : 1.0f;
        const f32 len = isLast ? 0.8f : 0.3f;
        const f32 env = computeHoldEnvelope(n.t, 0.03f, len, isLast ? 0.3f : 0.06f);
        const f32 tone = applyLowPass(v.lowPass[0], generateSaw(ph[0], kNotes[n.index] * p * vib, dt),
                                      500.0f + 1500.0f * env, dt);
        return 0.32f * tone * env;
    }
    case Sound::Respawn: {
        static constexpr std::array<f32, 3> kStarts{0.0f, 0.07f, 0.14f};
        static constexpr std::array<f32, 3> kNotes{523.3f, 659.3f, 784.0f};
        const NoteAt n = findNoteAt(kStarts, t);
        return 0.2f *
               applyLowPass(v.lowPass[0], generateSquare(ph[0], kNotes[n.index] * p, dt), 3000.0f, dt) *
               computeHitEnvelope(n.t, 0.003f, 0.04f);
    }
    case Sound::Ding: {
        const f32 f = 1046.5f * p;
        const f32 bell = generateSine(ph[0], f, dt) + 0.5f * generateSine(ph[1], 2.76f * f, dt) +
                         0.25f * generateSine(ph[2], 5.4f * f, dt);
        return 0.3f * bell * computeHitEnvelope(t, 0.002f, 0.3f);
    }
    case Sound::Goal: {
        static constexpr std::array<f32, 4> kStarts{0.0f, 0.08f, 0.16f, 0.24f};
        static constexpr std::array<f32, 4> kNotes{523.3f, 659.3f, 784.0f, 1046.5f};
        const NoteAt n = findNoteAt(kStarts, t);
        const f32 decay = n.index + 1 == kNotes.size() ? 0.3f : 0.08f;
        return 0.35f * generateTriangle(ph[0], kNotes[n.index] * p, dt) *
               computeHitEnvelope(n.t, 0.004f, decay);
    }
    case Sound::OwnGoal:
        return 0.35f *
               applyLowPass(v.lowPass[0], generateSquare(ph[0], (160.0f - 70.0f * u) * p, dt), 900.0f, dt) *
               computeHoldEnvelope(t, 0.01f, 0.6f, 0.2f);
    case Sound::Spook: {
        const f32 f = (520.0f - 200.0f * u) * p * (1.0f + 0.04f * std::sin(kTau * 6.0f * t));
        return 0.24f * generateSine(ph[0], f, dt) * computeHoldEnvelope(t, 0.08f, 0.65f, 0.25f);
    }
    case Sound::Beep:
        return 0.35f * generateSine(ph[0], 660.0f * p, dt) * computeHoldEnvelope(t, 0.005f, 0.15f, 0.04f);
    case Sound::Go:
        return 0.3f * (generateSine(ph[0], 990.0f * p, dt) + 0.3f * generateSine(ph[1], 1980.0f * p, dt)) *
               computeHoldEnvelope(t, 0.005f, 0.45f, 0.2f);
    case Sound::Referee: {
        const f32 trill = 0.6f + 0.4f * std::sin(kTau * 28.0f * t);
        const f32 breath = applyLowPass(v.lowPass[0], generateNoise(v.noise), 4000.0f, dt);
        return (0.22f * generateSine(ph[0], 2800.0f * p, dt) * trill + 0.05f * breath) *
               computeHoldEnvelope(t, 0.01f, 0.55f, 0.08f);
    }
    case Sound::Paper: {
        const f32 sweep = u < 0.4f ? u / 0.4f : (1.0f - u) / 0.6f;
        return 0.5f * applyLowPass(v.lowPass[0], generateNoise(v.noise), 700.0f + 2600.0f * sweep, dt) *
               computeHoldEnvelope(t, 0.05f, 0.32f, 0.14f);
    }
    case Sound::Fanfare: {
        static constexpr std::array<f32, 4> kStarts{0.0f, 0.12f, 0.24f, 0.36f};
        static constexpr std::array<f32, 3> kNotes{523.3f, 659.3f, 784.0f};
        const NoteAt n = findNoteAt(kStarts, t);
        if (n.index < kNotes.size()) {
            return 0.16f *
                   applyLowPass(v.lowPass[0], generateSquare(ph[0], kNotes[n.index] * p, dt), 2500.0f, dt) *
                   computeHitEnvelope(n.t, 0.005f, 0.1f);
        }
        // Then the whole chord with the octave on top, held and fading.
        const f32 chord = generateSquare(ph[0], 523.3f * p, dt) + generateSquare(ph[1], 659.3f * p, dt) +
                          generateSquare(ph[2], 784.0f * p, dt) + generateSquare(ph[3], 1046.5f * p, dt);
        return 0.07f * applyLowPass(v.lowPass[1], chord, 2200.0f, dt) * computeHitEnvelope(n.t, 0.01f, 0.45f);
    }
    case Sound::Oof:
        return 0.24f *
               applyLowPass(v.lowPass[0], generateSquare(ph[0], 300.0f * p * (1.0f - 0.35f * u), dt), 1800.0f,
                            dt) *
               computeHitEnvelope(t, 0.003f, 0.04f);
    case Sound::Babble: {
        // Syllables of 75 ms, each on a new random pitch, through a mouth-ish low-pass: the
        // "blah blah" of a cartoon character, never words.
        constexpr f32 kSyllable = 0.075f;
        if (advancePhase(ph[1], 1.0f / kSyllable, dt) < dt / kSyllable) {
            v.heldSample = 0.8f + 0.45f * (0.5f + 0.5f * generateNoise(v.noise));
        }
        const f32 inSyllable = std::fmod(t, kSyllable);
        const f32 env = computeHoldEnvelope(inSyllable, 0.008f, kSyllable, 0.025f) *
                        computeHoldEnvelope(t, 0.01f, 0.55f, 0.08f);
        const f32 f = 240.0f * p * v.heldSample;
        const f32 buzz = 0.6f * generateSquare(ph[0], f, dt) + 0.4f * generateSaw(ph[2], 2.0f * f, dt);
        return 0.28f * applyLowPass(v.lowPass[0], buzz, 1400.0f * p, dt) * env;
    }
    case Sound::Bass:
        return 0.5f * generateTriangle(ph[0], p, dt) * computeHitEnvelope(t, 0.005f, 0.15f);
    case Sound::Pluck: {
        const f32 cutoff = 600.0f + 2400.0f * std::exp(-t / 0.08f);
        return 0.2f * applyLowPass(v.lowPass[0], generateSaw(ph[0], p, dt), cutoff, dt) *
               computeHitEnvelope(t, 0.002f, 0.12f);
    }
    case Sound::Shaker: {
        const f32 n = generateNoise(v.noise);
        return 0.12f * (n - applyLowPass(v.lowPass[0], n, 5000.0f, dt)) *
               computeHitEnvelope(t, 0.002f, 0.02f);
    }
    case Sound::Count:
        break;
    }
    return 0.0f;
}

} // namespace

f32 getSoundSeconds(Sound s) {
    return kSeconds[static_cast<u32>(s)];
}

Voice makeVoice(Sound s, f32 pitch, f32 gain, f32 pan, u32 rate, u32 seed) {
    Voice v;
    v.sound = s;
    v.pitch = pitch;
    v.gain = gain;
    v.pan = std::clamp(pan, -1.0f, 1.0f);
    v.length = static_cast<u32>(getSoundSeconds(s) * static_cast<f32>(rate));
    v.noise = seed != 0 ? seed : 0x9e3779b9u;
    return v;
}

bool renderVoice(Voice& v, std::span<f32> out, u32 rate) {
    const f32 dt = 1.0f / static_cast<f32>(rate);
    // Equal-power pan.
    const f32 angle = (v.pan + 1.0f) * 0.25f * 3.14159265f;
    const f32 left = v.gain * std::cos(angle);
    const f32 right = v.gain * std::sin(angle);
    const std::size_t frames = out.size() / 2;
    for (std::size_t i = 0; i < frames && v.sampleIndex < v.length; ++i, ++v.sampleIndex) {
        const f32 t = static_cast<f32>(v.sampleIndex) * dt;
        const f32 u = static_cast<f32>(v.sampleIndex) / static_cast<f32>(v.length);
        const f32 s = sampleVoice(v, t, u, dt);
        out[2 * i] += s * left;
        out[2 * i + 1] += s * right;
    }
    return v.sampleIndex < v.length;
}

} // namespace nuts_bolts::game
