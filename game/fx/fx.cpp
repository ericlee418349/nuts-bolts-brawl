#include "fx/fx.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "arena/event_arena.hpp"
#include "ecs/singleton.hpp"
#include "fx/banter.hpp"

namespace nuts_bolts::game {

namespace {

enum class FxPhase : u8 { Banter, Music, Voices, Juice, Mix, Count };

// Singleton: this frame's request and the mixed block (interleaved stereo).
struct MixBlock {
    u32 frames = 0;
    f32 seconds = 0.0f;
    std::vector<f32> samples;
};

// Each player's voice: the rigs sound like four different little robots.
// Seats 1-3 match their personas' babble (bot/bot.hpp): the brute low, the coward high.
constexpr std::array<f32, kMaxContestants> kVoicePitch{1.0f, 0.75f, 1.4f, 1.15f};

// Music: the chord roots of the four bars and the triads an octave up.
constexpr std::array<f32, 4> kBassRoot{130.81f, 110.0f, 87.31f, 98.0f}; // C3, A2, F2, G2
constexpr std::array<std::array<f32, 3>, 4> kTriad{{
    {261.63f, 329.63f, 392.0f}, // C
    {220.0f, 261.63f, 329.63f}, // Am
    {174.61f, 220.0f, 261.63f}, // F
    {196.0f, 246.94f, 293.66f}, // G
}};
constexpr u32 kStepsPerBar = 16;
constexpr f32 kHurrySeconds = 10.0f;

f32 rand01(Mixer& m) {
    m.seed ^= m.seed << 13;
    m.seed ^= m.seed >> 17;
    m.seed ^= m.seed << 5;
    return static_cast<f32>(m.seed >> 8) * 0x1p-24f;
}

// --- Systems ----------------------------------------------------------------------------

void musicSystem(ecs::World& w, const ecs::TickContext& ctx) {
    Music& music = ecs::singleton<Music>(w);
    Mixer& mixer = ecs::singleton<Mixer>(w);
    mixer.musicLevel += (music.level - mixer.musicLevel) * std::min(1.0f, ctx.dt * 3.0f);
    if (mixer.musicLevel < 0.02f) {
        music.stepTimer = 0.0f;
        return;
    }
    const f32 stepSeconds = 60.0f / (music.bpm * (music.hurry ? 1.25f : 1.0f)) / 4.0f;
    music.stepTimer -= ctx.dt;
    while (music.stepTimer <= 0.0f) {
        music.stepTimer += stepSeconds;
        const u32 bar = (music.step / kStepsPerBar) % 4;
        const u32 s = music.step % kStepsPerBar;
        const f32 level = mixer.musicLevel;
        // Oom: the root on the beat, the fifth before the half bar.
        if (s == 0 || s == 8) {
            w.spawnWith(SoundCue{Sound::Bass, kBassRoot[bar], 0.9f * level, 0.0f});
        } else if (s == 6 || s == 14) {
            w.spawnWith(SoundCue{Sound::Bass, kBassRoot[bar] * 1.5f, 0.6f * level, 0.0f});
        }
        // Pah: the chord on the off-beats, spread a little left and right.
        if (s == 4 || s == 12) {
            for (u32 i = 0; i < 3; ++i) {
                const f32 pan = (static_cast<f32>(i) - 1.0f) * 0.4f;
                w.spawnWith(SoundCue{Sound::Pluck, kTriad[bar][i], 0.7f * level, pan});
            }
        }
        if (music.shaker && s % 2 == 0) {
            w.spawnWith(SoundCue{Sound::Shaker, 1.0f, (s % 4 == 2 ? 1.0f : 0.55f) * level, 0.3f});
        }
        music.step = (music.step + 1) % (4 * kStepsPerBar);
    }
}

} // namespace

f32 soundGap(Sound s) {
    switch (s) {
    case Sound::Thud:
        return 0.09f;
    case Sound::Jump:
    case Sound::Spring:
    case Sound::Snap:
        return 0.06f;
    default:
        return 0.04f;
    }
}

namespace {

bool isMusic(Sound s) {
    return s == Sound::Bass || s == Sound::Pluck || s == Sound::Shaker;
}

// Turns this frame's cues into voices, dropping what would only make mud: a sound that started
// a moment ago, a fourth copy of one, anything past the voice limit.
void voiceSystem(ecs::World& w, const ecs::TickContext&) {
    Mixer& mixer = ecs::singleton<Mixer>(w);
    std::array<u32, kSoundCount> playing{};
    u32 voices = 0;
    w.query<Voice>().each([&](ecs::Entity, const Voice& v) {
        ++playing[static_cast<u32>(v.sound)];
        ++voices;
    });
    std::array<SoundCue, 64> cues{};
    std::array<ecs::Entity, 64> spent{};
    u32 count = 0;
    w.query<SoundCue>().each([&](ecs::Entity e, const SoundCue& c) {
        if (count < cues.size()) {
            cues[count] = c;
            spent[count] = e;
            ++count;
        } else {
            w.commands().destroy(e);
        }
    });
    for (u32 i = 0; i < count; ++i) {
        w.destroy(spent[i]);
        const SoundCue& c = cues[i];
        const u32 k = static_cast<u32>(c.sound);
        const bool music = isMusic(c.sound);
        if (voices >= kMaxVoices || (!music && playing[k] >= kMaxSameSound) ||
            (!music && mixer.time - static_cast<f64>(mixer.lastStart[k]) < soundGap(c.sound) &&
             playing[k] > 0)) {
            continue;
        }
        const f32 gain = c.gain * (music ? mixer.music : 1.0f);
        w.spawnWith(
            makeVoice(c.sound, c.pitch, gain, c.pan, kSampleRate, mixer.seed ^ (k * 2654435761u) ^ voices));
        rand01(mixer);
        mixer.lastStart[k] = static_cast<f32>(mixer.time);
        ++playing[k];
        ++voices;
    }
}

void juiceSystem(ecs::World& w, const ecs::TickContext& ctx) {
    Juice& j = ecs::singleton<Juice>(w);
    j.time += ctx.dt;
    j.trauma = std::max(0.0f, j.trauma - kTraumaFade * ctx.dt);
    if (j.hitstop > 0.0f) {
        j.hitstop = std::max(0.0f, j.hitstop - ctx.dt);
    } else {
        j.cooldown = std::max(0.0f, j.cooldown - ctx.dt);
    }
}

// Renders every voice into the block, then a soft clip so a pile-up saturates instead of cracking.
void mixSystem(ecs::World& w, const ecs::TickContext&) {
    MixBlock& block = ecs::singleton<MixBlock>(w);
    Mixer& mixer = ecs::singleton<Mixer>(w);
    block.samples.assign(static_cast<std::size_t>(block.frames) * 2, 0.0f);
    std::array<ecs::Entity, kMaxVoices * 2> done{};
    u32 finished = 0;
    w.query<Voice>().each([&](ecs::Entity e, Voice& v) {
        if (!renderVoice(v, block.samples, kSampleRate) && finished < done.size()) {
            done[finished++] = e;
        }
    });
    for (u32 i = 0; i < finished; ++i) {
        w.destroy(done[i]);
    }
    const f32 master = mixer.muted ? 0.0f : mixer.master;
    for (f32& s : block.samples) {
        s = std::tanh(s * master * 1.2f);
    }
    mixer.time += static_cast<f64>(block.frames) / static_cast<f64>(kSampleRate);
}

// --- Listening to the match ---------------------------------------------------------------

f32 musicLevelFor(MatchPhase p) {
    switch (p) {
    case MatchPhase::Brief:
    case MatchPhase::Build:
    case MatchPhase::Market:
        return 0.6f;
    case MatchPhase::Countdown:
        return 0.45f;
    case MatchPhase::Play:
        return 1.0f;
    case MatchPhase::Results:
    case MatchPhase::Awards:
    case MatchPhase::Final:
        return 0.35f; // under the fanfares and dings
    case MatchPhase::Highlight:
        return 0.25f;
    default:
        return 0.0f; // the outro lets the referee's whistle ring
    }
}

bool isPerson(const MatchEar& ear, u8 seat) {
    return seat < kMaxContestants && (ear.people & (1u << seat)) != 0;
}

bool involvesPerson(const MatchEar& ear, const GameEvent& e) {
    return isPerson(ear, e.player) || isPerson(ear, e.other);
}

// How an event is heard: live, or in the highlight's slow motion (lower, a little quieter,
// no trash talk, no freeze, half the shake).
struct Hearing {
    bool live = true;
    f32 pitch = 1.0f;
    f32 gain = 1.0f;
};
constexpr Hearing kLive{};
constexpr Hearing kSlowMotion{false, kReplayPitch, 0.85f};

void hear(ecs::World& fx, MatchEar& ear, const GameEvent& e, const Hearing& how = kLive) {
    if (how.live) {
        banterHear(fx, e);
    }
    const auto play = [&](Sound sound, f32 gain, f32 pitch = 1.0f, bool exact = false) {
        cue(fx, sound, gain * how.gain, pitch * how.pitch, exact);
    };
    const auto shakeBy = [&](f32 trauma, f32 hitstop) {
        if (how.live) {
            kick(fx, trauma, hitstop);
        } else {
            kick(fx, 0.5f * trauma, 0.0f);
        }
    };
    const bool mine = isPerson(ear, e.player);
    const f32 near = mine ? 1.0f : 0.7f;
    switch (e.type) {
    case GameEventType::Jump:
        play(Sound::Jump, mine ? 0.55f : 0.25f);
        break;
    case GameEventType::Piston:
        if (e.part == static_cast<u8>(PartType::Glove)) {
            play(Sound::Punch, 0.8f * near);
        } else if (e.part == static_cast<u8>(PartType::Horn)) {
            play(Sound::Honk, 0.9f * near);
        } else {
            play(Sound::Spring, 0.55f * near);
        }
        break;
    case GameEventType::Grab:
        if (e.part == static_cast<u8>(PartType::Tape)) {
            play(Sound::Tape, 0.8f * near); // a piece stuck to the tape roll
        } else if (e.part == static_cast<u8>(PartType::Suction)) {
            play(Sound::Spring, 0.5f * near, 1.6f); // a high, short thwop
        } else {
            play(Sound::Clamp, 0.8f * near);
        }
        break;
    case GameEventType::Hit:
        play(Sound::Thud, involvesPerson(ear, e) ? 1.0f : 0.7f);
        if (e.player < kMaxContestants && ear.oofCooldown[e.player] <= 0.0f) {
            ear.oofCooldown[e.player] = 0.3f;
            play(Sound::Oof, mine ? 0.9f : 0.6f, kVoicePitch[e.player]);
        }
        shakeBy(involvesPerson(ear, e) ? 0.3f : 0.18f, 0.0f);
        break;
    case GameEventType::Break:
        play(e.part == static_cast<u8>(PartType::Balloon) ? Sound::Pop : Sound::Snap, mine ? 1.0f : 0.8f);
        shakeBy(mine ? 0.5f : 0.35f, 0.05f);
        break;
    case GameEventType::Attach:
        play(Sound::Tape, 0.8f * near);
        break;
    case GameEventType::Respawn:
        play(Sound::Respawn, 0.7f * near);
        break;
    case GameEventType::Fall:
        play(Sound::Whistle, mine ? 0.9f : 0.6f, kVoicePitch[e.player % kMaxContestants]);
        if (e.other != kNoPlayer) {
            shakeBy(0.7f, 0.09f); // a knockout
        }
        break;
    case GameEventType::Eliminated:
        play(Sound::Wah, mine ? 1.0f : 0.55f, 1.0f, true);
        break;
    case GameEventType::Finish:
        // other is the place (1-based): first rings highest.
        play(Sound::Ding, mine ? 1.0f : 0.6f, 1.0f / (1.0f + 0.12f * static_cast<f32>(e.other - 1)), true);
        break;
    case GameEventType::Goal:
        play(Sound::Goal, 1.0f, 1.0f, true);
        shakeBy(0.5f, 0.07f);
        break;
    case GameEventType::OwnGoal:
        play(Sound::OwnGoal, 1.0f, 1.0f, true);
        shakeBy(0.4f, 0.0f);
        break;
    case GameEventType::GhostDrop:
        play(Sound::Spook, mine ? 0.9f : 0.5f);
        break;
    }
}

void enterPhase(ecs::World& fx, MatchFlow& match, MatchPhase phase) {
    banterPhase(fx, match, phase);
    const MatchEar& ear = ecs::singleton<MatchEar>(fx);
    const MatchState& s = match.state();
    switch (phase) {
    case MatchPhase::Brief:
    case MatchPhase::Build:
    case MatchPhase::Market:
        cue(fx, Sound::Paper, 0.8f);
        break;
    case MatchPhase::Play:
        cue(fx, Sound::Go, 0.9f, 1.0f, true);
        break;
    case MatchPhase::Outro:
        cue(fx, Sound::Referee, 0.8f, 1.0f, true);
        break;
    case MatchPhase::Highlight:
        cue(fx, Sound::Whistle, 0.6f, 1.6f, true); // a quick rewind swoop
        break;
    case MatchPhase::Results:
        if (s.results[s.round].ranking.count > 0 && isPerson(ear, s.results[s.round].ranking.order[0])) {
            cue(fx, Sound::Fanfare, 0.8f, 1.0f, true);
        } else {
            cue(fx, Sound::Paper, 0.8f);
        }
        break;
    case MatchPhase::Final:
        if (const Ranking standing = match.standings();
            standing.count > 0 && isPerson(ear, standing.order[0])) {
            cue(fx, Sound::Fanfare, 1.0f, 1.0f, true);
        } else {
            cue(fx, Sound::Wah, 0.8f, 1.0f, true);
        }
        break;
    default:
        break;
    }
}

} // namespace

void cue(ecs::World& fx, Sound s, f32 gain, f32 pitch, bool exact) {
    Mixer& mixer = ecs::singleton<Mixer>(fx);
    const f32 vary = exact ? 1.0f : 0.93f + 0.14f * rand01(mixer);
    fx.spawnWith(SoundCue{s, pitch * vary, gain, 0.0f});
}

void kick(ecs::World& fx, f32 trauma, f32 hitstop) {
    Juice& j = ecs::singleton<Juice>(fx);
    j.trauma = std::min(1.0f, j.trauma + trauma);
    if (hitstop > 0.0f && j.hitstop <= 0.0f && j.cooldown <= 0.0f) {
        j.hitstop = hitstop;
        j.cooldown = kHitstopCooldown;
    }
}

void listenReplay(ecs::World& fx, const SoundFeed& feed) {
    MatchEar& ear = ecs::singleton<MatchEar>(fx);
    ReplayEar& replay = ecs::singleton<ReplayEar>(fx);
    if (!replay.listening) {
        replay.listening = true; // a new highlight: anything left from the last one is stale
        replay.serial = feed.serial;
        return;
    }
    const u32 size = static_cast<u32>(feed.items.size());
    u32 from = replay.serial + 1;
    if (feed.serial >= size && from + size <= feed.serial) {
        from = feed.serial - size + 1;
    }
    for (u32 serial = from; serial <= feed.serial && serial != 0; ++serial) {
        const SoundEvent& item = feed.items[serial % size];
        if (item.serial == serial) {
            hear(fx, ear, item.event, kSlowMotion);
        }
    }
    replay.serial = feed.serial;
}

void listenMatch(ecs::World& fx, MatchFlow& match) {
    MatchEar& ear = ecs::singleton<MatchEar>(fx);
    u8 people = 0;
    for (u32 p = 0; p < match.players(); ++p) {
        people = static_cast<u8>(people | (match.player(p).human != 0 ? 1u << p : 0u));
    }
    ear.people = people;
    ecs::singleton<BanterState>(fx).people = people;
    const SoundFeed& feed = ecs::singleton<SoundFeed>(match.world);
    const MatchState& s = match.state();
    if (!ear.primed) {
        // Join a match already under way without replaying its history.
        ear.primed = true;
        ear.soundSerial = feed.serial;
        ear.phase = s.phase;
        ear.round = s.round;
    }
    // Events since last time; past the ring's size the oldest are gone, so start at the oldest kept.
    const u32 size = static_cast<u32>(feed.items.size());
    u32 from = ear.soundSerial + 1;
    if (feed.serial >= size && from + size <= feed.serial) {
        from = feed.serial - size + 1;
    }
    for (u32 serial = from; serial <= feed.serial && serial != 0; ++serial) {
        const SoundEvent& item = feed.items[serial % size];
        if (item.serial == serial) {
            hear(fx, ear, item.event);
        }
    }
    ear.soundSerial = feed.serial;

    if (s.phase != ear.phase) {
        ear.phase = s.phase;
        ear.countdown = -1;
        ear.marketTaken = 0;
        ear.awardsShown = 0;
        enterPhase(fx, match, s.phase);
    }
    ear.round = s.round;
    if (s.phase == MatchPhase::Countdown) {
        const i32 whole = static_cast<i32>(std::ceil(s.timer));
        if (whole != ear.countdown && whole >= 1 && whole <= 3) {
            cue(fx, Sound::Beep, 0.8f, 1.0f, true);
        }
        ear.countdown = whole;
    }
    if (s.phase == MatchPhase::Market) {
        const MarketState& market = ecs::singleton<MarketState>(match.world);
        u32 taken = 0;
        for (const u8 by : market.takenBy) {
            taken += by != kNoPlayer ? 1u : 0u;
        }
        if (taken > ear.marketTaken) {
            cue(fx, Sound::Tape, 0.9f);
        }
        ear.marketTaken = taken;
    }
    if (s.phase == MatchPhase::Awards) {
        const AwardState& awards = ecs::singleton<AwardState>(match.world);
        const u32 shown =
            std::min<u32>(awards.count, static_cast<u32>(awards.time / kAwardRevealSeconds) + 1u);
        if (shown > ear.awardsShown && awards.count > 0) {
            cue(fx, Sound::Ding, 0.8f, 0.75f + 0.12f * static_cast<f32>(shown), true);
        }
        ear.awardsShown = shown;
    }

    Music& music = ecs::singleton<Music>(fx);
    music.level = musicLevelFor(s.phase);
    music.shaker = s.phase == MatchPhase::Play;
    music.hurry = s.phase == MatchPhase::Play && s.timer < kHurrySeconds;
}

FxContext::FxContext() {
    world.registerComponent<SoundCue>("SoundCue");
    world.registerComponent<Voice>("Voice");
    world.registerComponent<Mixer>("Mixer");
    world.registerComponent<Music>("Music");
    world.registerComponent<MatchEar>("MatchEar");
    world.registerComponent<ReplayEar>("ReplayEar");
    world.registerComponent<Juice>("Juice");
    world.registerComponent<MixBlock>("MixBlock");
    world.spawnWith(Mixer{});
    world.spawnWith(Music{});
    world.spawnWith(MatchEar{});
    world.spawnWith(ReplayEar{});
    world.spawnWith(Juice{});
    world.spawnWith(MixBlock{});
    registerBanter(world);
    scheduler.add(FxPhase::Banter, "banter", &banterSystem);
    scheduler.add(FxPhase::Music, "music", &musicSystem);
    scheduler.add(FxPhase::Voices, "voices", &voiceSystem);
    scheduler.add(FxPhase::Juice, "juice", &juiceSystem);
    scheduler.add(FxPhase::Mix, "mix", &mixSystem);
}

std::span<const f32> FxContext::update(MatchFlow* match, f32 seconds, u32 frames, const SoundFeed* replay) {
    MatchEar& ear = ecs::singleton<MatchEar>(world);
    for (f32& c : ear.oofCooldown) {
        c -= seconds;
    }
    if (match != nullptr) {
        listenMatch(world, *match);
        if (replay != nullptr) {
            listenReplay(world, *replay);
        } else {
            ecs::singleton<ReplayEar>(world).listening = false;
        }
    } else {
        ecs::singleton<Music>(world).level = 0.0f;
    }
    MixBlock& block = ecs::singleton<MixBlock>(world);
    block.frames = frames;
    block.seconds = seconds;
    scheduler.tick(world, ecs::TickContext{frame++, seconds, {}});
    mix = ecs::singleton<MixBlock>(world).samples;
    return mix;
}

bool FxContext::frozen() {
    return ecs::singleton<Juice>(world).hitstop > 0.0f;
}

Vec2 FxContext::shake() {
    const Juice& j = ecs::singleton<Juice>(world);
    const f32 amount = kShakePixels * j.trauma * j.trauma;
    // Two incommensurate wobbles per axis: looks random, costs nothing, stays smooth.
    const f32 x = 0.5f * (std::sin(j.time * 47.0f) + std::sin(j.time * 83.0f + 1.3f));
    const f32 y = 0.5f * (std::sin(j.time * 59.0f + 0.7f) + std::sin(j.time * 97.0f + 2.1f));
    return Vec2{amount * x, amount * y};
}

void FxContext::setMuted(bool muted) {
    ecs::singleton<Mixer>(world).muted = muted;
}

bool FxContext::muted() {
    return ecs::singleton<Mixer>(world).muted;
}

} // namespace nuts_bolts::game
