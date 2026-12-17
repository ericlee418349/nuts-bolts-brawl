#include "Fx/FxContext.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <variant>

#include "Arena/ContestArena.hpp"
#include "Arena/GameEvents.hpp"
#include "Core/Overloaded.hpp"
#include "Ecs/Singleton.hpp"
#include "Fx/Banter.hpp"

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
// Seats 1-3 match their personas' babble (Bot/BotBrain.hpp): the brute low, the coward high.
constexpr std::array<f32, MAX_CONTESTANTS> VOICE_PITCH{1.0f, 0.75f, 1.4f, 1.15f};

// Music: the chord roots of the four bars and the triads an octave up.
constexpr std::array<f32, 4> BASS_ROOT{130.81f, 110.0f, 87.31f, 98.0f}; // C3, A2, F2, G2
constexpr std::array<std::array<f32, 3>, 4> TRIAD{{
    {261.63f, 329.63f, 392.0f}, // C
    {220.0f, 261.63f, 329.63f}, // Am
    {174.61f, 220.0f, 261.63f}, // F
    {196.0f, 246.94f, 293.66f}, // G
}};
constexpr u32 STEPS_PER_BAR = 16;
constexpr f32 HURRY_SECONDS = 10.0f;

f32 NextRandom01(Mixer& m) {
    m.seed ^= m.seed << 13;
    m.seed ^= m.seed >> 17;
    m.seed ^= m.seed << 5;
    return static_cast<f32>(m.seed >> 8) * 0x1p-24f;
}

// --- Systems ----------------------------------------------------------------------------

void UpdateMusicSystem(ecs::World& w, const ecs::TickContext& ctx) {
    Music& music = ecs::GetSingleton<Music>(w);
    Mixer& mixer = ecs::GetSingleton<Mixer>(w);
    mixer.musicLevel += (music.level - mixer.musicLevel) * std::min(1.0f, ctx.dt * 3.0f);
    if (mixer.musicLevel < 0.02f) {
        music.stepTimer = 0.0f;
        return;
    }
    const f32 stepSeconds = 60.0f / (music.bpm * (music.isHurrying ? 1.25f : 1.0f)) / 4.0f;
    music.stepTimer -= ctx.dt;
    while (music.stepTimer <= 0.0f) {
        music.stepTimer += stepSeconds;
        const u32 bar = (music.step / STEPS_PER_BAR) % 4;
        const u32 s = music.step % STEPS_PER_BAR;
        const f32 level = mixer.musicLevel;
        // Oom: the root on the beat, the fifth before the half bar.
        if (s == 0 || s == 8) {
            w.SpawnWith(SoundCue{Sound::Bass, BASS_ROOT[bar], 0.9f * level, 0.0f});
        } else if (s == 6 || s == 14) {
            w.SpawnWith(SoundCue{Sound::Bass, BASS_ROOT[bar] * 1.5f, 0.6f * level, 0.0f});
        }
        // Pah: the chord on the off-beats, spread a little left and right.
        if (s == 4 || s == 12) {
            for (u32 i = 0; i < 3; ++i) {
                const f32 pan = (static_cast<f32>(i) - 1.0f) * 0.4f;
                w.SpawnWith(SoundCue{Sound::Pluck, TRIAD[bar][i], 0.7f * level, pan});
            }
        }
        if (music.hasShaker && s % 2 == 0) {
            w.SpawnWith(SoundCue{Sound::Shaker, 1.0f, (s % 4 == 2 ? 1.0f : 0.55f) * level, 0.3f});
        }
        music.step = (music.step + 1) % (4 * STEPS_PER_BAR);
    }
}

} // namespace

f32 GetSoundGap(Sound s) {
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

bool IsMusic(Sound s) {
    return s == Sound::Bass || s == Sound::Pluck || s == Sound::Shaker;
}

// Turns this frame's cues into voices, dropping what would only make mud: a sound that started
// a moment ago, a fourth copy of one, anything past the voice limit.
void SpawnVoiceSystem(ecs::World& w, const ecs::TickContext&) {
    Mixer& mixer = ecs::GetSingleton<Mixer>(w);
    std::array<u32, SOUND_COUNT> playing{};
    u32 voices = 0;
    w.Query<Voice>().Each([&](ecs::Entity, const Voice& v) {
        ++playing[static_cast<u32>(v.sound)];
        ++voices;
    });
    std::array<SoundCue, 64> cues{};
    std::array<ecs::Entity, 64> spent{};
    u32 count = 0;
    w.Query<SoundCue>().Each([&](ecs::Entity e, const SoundCue& c) {
        if (count < cues.size()) {
            cues[count] = c;
            spent[count] = e;
            ++count;
        } else {
            w.Commands().Destroy(e);
        }
    });
    for (u32 i = 0; i < count; ++i) {
        w.Destroy(spent[i]);
        const SoundCue& c = cues[i];
        const u32 k = static_cast<u32>(c.sound);
        const bool isMusicVoice = IsMusic(c.sound);
        if (voices >= MAX_VOICES || (!isMusicVoice && playing[k] >= MAX_SAME_SOUND) ||
            (!isMusicVoice && mixer.time - static_cast<f64>(mixer.lastStart[k]) < GetSoundGap(c.sound) &&
             playing[k] > 0)) {
            continue;
        }
        const f32 gain = c.gain * (isMusicVoice ? mixer.music : 1.0f);
        w.SpawnWith(
            MakeVoice(c.sound, c.pitch, gain, c.pan, SAMPLE_RATE, mixer.seed ^ (k * 2654435761u) ^ voices));
        NextRandom01(mixer);
        mixer.lastStart[k] = static_cast<f32>(mixer.time);
        ++playing[k];
        ++voices;
    }
}

void UpdateHitFeelSystem(ecs::World& w, const ecs::TickContext& ctx) {
    HitFeel& j = ecs::GetSingleton<HitFeel>(w);
    j.time += ctx.dt;
    j.trauma = std::max(0.0f, j.trauma - TRAUMA_FADE * ctx.dt);
    if (j.hitstop > 0.0f) {
        j.hitstop = std::max(0.0f, j.hitstop - ctx.dt);
    } else {
        j.cooldown = std::max(0.0f, j.cooldown - ctx.dt);
    }
}

// Renders every voice into the block, then a soft clip so a pile-up saturates instead of cracking.
void MixVoicesSystem(ecs::World& w, const ecs::TickContext&) {
    MixBlock& block = ecs::GetSingleton<MixBlock>(w);
    Mixer& mixer = ecs::GetSingleton<Mixer>(w);
    block.samples.assign(static_cast<std::size_t>(block.frames) * 2, 0.0f);
    std::array<ecs::Entity, MAX_VOICES * 2> done{};
    u32 finished = 0;
    w.Query<Voice>().Each([&](ecs::Entity e, Voice& v) {
        if (!RenderVoice(v, block.samples, SAMPLE_RATE) && finished < done.size()) {
            done[finished++] = e;
        }
    });
    for (u32 i = 0; i < finished; ++i) {
        w.Destroy(done[i]);
    }
    const f32 master = mixer.isMuted ? 0.0f : mixer.master;
    for (f32& s : block.samples) {
        s = std::tanh(s * master * 1.2f);
    }
    mixer.time += static_cast<f64>(block.frames) / static_cast<f64>(SAMPLE_RATE);
}

// --- Listening to the match ---------------------------------------------------------------

f32 GetMusicLevel(MatchPhase p) {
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

bool IsPerson(const MatchSoundCursor& cursor, u8 seat) {
    return seat < MAX_CONTESTANTS && (cursor.peopleMask & (1u << seat)) != 0;
}

// How an event is heard: live, or in the highlight's slow motion (lower, a little quieter,
// no trash talk, no freeze, half the shake).
struct SoundPlayback {
    bool isLive = true;
    f32 pitch = 1.0f;
    f32 gain = 1.0f;
};
constexpr SoundPlayback LIVE_PLAYBACK{};
constexpr SoundPlayback SLOW_MOTION_PLAYBACK{false, REPLAY_PITCH, 0.85f};

void PlayGameEventSound(ecs::World& fx, MatchSoundCursor& cursor, const GameEvent& event,
                        const SoundPlayback& playback = LIVE_PLAYBACK) {
    if (playback.isLive) {
        ReactToGameEvent(fx, event);
    }
    const auto play = [&](Sound sound, f32 gain, f32 pitch = 1.0f, bool isExact = false) {
        CueSound(fx, sound, gain * playback.gain, pitch * playback.pitch, isExact);
    };
    const auto shakeBy = [&](f32 trauma, f32 hitstop) {
        if (playback.isLive) {
            AddHitFeel(fx, trauma, hitstop);
        } else {
            AddHitFeel(fx, 0.5f * trauma, 0.0f);
        }
    };
    const bool isMine = IsPerson(cursor, GetEventPlayer(event));
    const f32 near = isMine ? 1.0f : 0.7f;
    std::visit(
        Overloaded{[&](const JumpEvent&) { play(Sound::Jump, isMine ? 0.55f : 0.25f); },
                   [&](const PartFiredEvent& e) {
                       if (e.part == PartType::Glove) {
                           play(Sound::Punch, 0.8f * near);
                       } else if (e.part == PartType::Horn) {
                           play(Sound::Honk, 0.9f * near);
                       } else {
                           play(Sound::Spring, 0.55f * near);
                       }
                   },
                   [&](const GrabEvent& e) {
                       if (e.part == PartType::Tape) {
                           play(Sound::Tape, 0.8f * near); // a piece stuck to the tape roll
                       } else if (e.part == PartType::Suction) {
                           play(Sound::Spring, 0.5f * near, 1.6f); // a high, short thwop
                       } else {
                           play(Sound::Clamp, 0.8f * near);
                       }
                   },
                   [&](const RigHitEvent& e) {
                       const bool hasPerson = isMine || IsPerson(cursor, e.attacker);
                       play(Sound::Thud, hasPerson ? 1.0f : 0.7f);
                       if (e.player < MAX_CONTESTANTS && cursor.oofCooldown[e.player] <= 0.0f) {
                           cursor.oofCooldown[e.player] = 0.3f;
                           play(Sound::Oof, isMine ? 0.9f : 0.6f, VOICE_PITCH[e.player]);
                       }
                       shakeBy(hasPerson ? 0.3f : 0.18f, 0.0f);
                   },
                   [&](const BreakEvent& e) {
                       play(e.part == PartType::Balloon ? Sound::Pop : Sound::Snap, isMine ? 1.0f : 0.8f);
                       shakeBy(isMine ? 0.5f : 0.35f, 0.05f);
                   },
                   [&](const AttachEvent&) { play(Sound::Tape, 0.8f * near); },
                   [&](const RespawnEvent&) { play(Sound::Respawn, 0.7f * near); },
                   [&](const FallEvent& e) {
                       play(Sound::Whistle, isMine ? 0.9f : 0.6f, VOICE_PITCH[e.player % MAX_CONTESTANTS]);
                       if (e.knockout) {
                           shakeBy(0.7f, 0.09f);
                       }
                   },
                   [&](const EliminatedEvent&) { play(Sound::Wah, isMine ? 1.0f : 0.55f, 1.0f, true); },
                   [&](const FinishEvent& e) { // first place rings highest
                       play(Sound::Ding, isMine ? 1.0f : 0.6f,
                            1.0f / (1.0f + 0.12f * static_cast<f32>(e.place - 1)), true);
                   },
                   [&](const GoalEvent&) {
                       play(Sound::Goal, 1.0f, 1.0f, true);
                       shakeBy(0.5f, 0.07f);
                   },
                   [&](const OwnGoalEvent&) {
                       play(Sound::OwnGoal, 1.0f, 1.0f, true);
                       shakeBy(0.4f, 0.0f);
                   },
                   [&](const GhostDropEvent&) { play(Sound::Spook, isMine ? 0.9f : 0.5f); }},
        event);
}

void PlayPhaseSound(ecs::World& fx, MatchFlow& match, MatchPhase phase) {
    ReactToPhase(fx, match, phase);
    const MatchSoundCursor& cursor = ecs::GetSingleton<MatchSoundCursor>(fx);
    const MatchState& s = match.State();
    switch (phase) {
    case MatchPhase::Brief:
    case MatchPhase::Build:
    case MatchPhase::Market:
        CueSound(fx, Sound::Paper, 0.8f);
        break;
    case MatchPhase::Play:
        CueSound(fx, Sound::Go, 0.9f, 1.0f, true);
        break;
    case MatchPhase::Outro:
        CueSound(fx, Sound::Referee, 0.8f, 1.0f, true);
        break;
    case MatchPhase::Highlight:
        CueSound(fx, Sound::Whistle, 0.6f, 1.6f, true); // a quick rewind swoop
        break;
    case MatchPhase::Results:
        if (s.results[s.round].ranking.count > 0 && IsPerson(cursor, s.results[s.round].ranking.order[0])) {
            CueSound(fx, Sound::Fanfare, 0.8f, 1.0f, true);
        } else {
            CueSound(fx, Sound::Paper, 0.8f);
        }
        break;
    case MatchPhase::Final:
        if (const Ranking standing = match.ComputeStandings();
            standing.count > 0 && IsPerson(cursor, standing.order[0])) {
            CueSound(fx, Sound::Fanfare, 1.0f, 1.0f, true);
        } else {
            CueSound(fx, Sound::Wah, 0.8f, 1.0f, true);
        }
        break;
    default:
        break;
    }
}

} // namespace

void CueSound(ecs::World& fx, Sound s, f32 gain, f32 pitch, bool isExact) {
    Mixer& mixer = ecs::GetSingleton<Mixer>(fx);
    const f32 vary = isExact ? 1.0f : 0.93f + 0.14f * NextRandom01(mixer);
    fx.SpawnWith(SoundCue{s, pitch * vary, gain, 0.0f});
}

void AddHitFeel(ecs::World& fx, f32 trauma, f32 hitstop) {
    HitFeel& j = ecs::GetSingleton<HitFeel>(fx);
    j.trauma = std::min(1.0f, j.trauma + trauma);
    if (hitstop > 0.0f && j.hitstop <= 0.0f && j.cooldown <= 0.0f) {
        j.hitstop = hitstop;
        j.cooldown = HITSTOP_COOLDOWN;
    }
}

void ListenToReplay(ecs::World& fx, const SoundFeed& feed) {
    MatchSoundCursor& cursor = ecs::GetSingleton<MatchSoundCursor>(fx);
    ReplaySoundCursor& replay = ecs::GetSingleton<ReplaySoundCursor>(fx);
    if (!replay.isListening) {
        replay.isListening = true; // a new highlight: anything left from the last one is stale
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
            PlayGameEventSound(fx, cursor, item.event, SLOW_MOTION_PLAYBACK);
        }
    }
    replay.serial = feed.serial;
}

void ListenToMatch(ecs::World& fx, MatchFlow& match) {
    MatchSoundCursor& cursor = ecs::GetSingleton<MatchSoundCursor>(fx);
    u8 peopleMask = 0;
    for (u32 p = 0; p < match.PlayerCount(); ++p) {
        peopleMask = static_cast<u8>(peopleMask | (match.GetPlayer(p).isHuman != 0 ? 1u << p : 0u));
    }
    cursor.peopleMask = peopleMask;
    ecs::GetSingleton<BanterState>(fx).peopleMask = peopleMask;
    const SoundFeed& feed = ecs::GetSingleton<SoundFeed>(match.world);
    const MatchState& s = match.State();
    if (!cursor.isPrimed) {
        // Join a match already under way without replaying its history.
        cursor.isPrimed = true;
        cursor.soundSerial = feed.serial;
        cursor.phase = s.phase;
        cursor.round = s.round;
    }
    // Events since last time; past the ring's size the oldest are gone, so start at the oldest kept.
    const u32 size = static_cast<u32>(feed.items.size());
    u32 from = cursor.soundSerial + 1;
    if (feed.serial >= size && from + size <= feed.serial) {
        from = feed.serial - size + 1;
    }
    for (u32 serial = from; serial <= feed.serial && serial != 0; ++serial) {
        const SoundEvent& item = feed.items[serial % size];
        if (item.serial == serial) {
            PlayGameEventSound(fx, cursor, item.event);
        }
    }
    cursor.soundSerial = feed.serial;

    if (s.phase != cursor.phase) {
        cursor.phase = s.phase;
        cursor.lastCountdownSecond = -1;
        cursor.marketTakenCount = 0;
        cursor.awardsShownCount = 0;
        PlayPhaseSound(fx, match, s.phase);
    }
    cursor.round = s.round;
    if (s.phase == MatchPhase::Countdown) {
        const i32 whole = static_cast<i32>(std::ceil(s.timer));
        if (whole != cursor.lastCountdownSecond && whole >= 1 && whole <= 3) {
            CueSound(fx, Sound::Beep, 0.8f, 1.0f, true);
        }
        cursor.lastCountdownSecond = whole;
    }
    if (s.phase == MatchPhase::Market) {
        const MarketState& market = ecs::GetSingleton<MarketState>(match.world);
        u32 taken = 0;
        for (const u8 by : market.takenBy) {
            taken += by != NO_PLAYER ? 1u : 0u;
        }
        if (taken > cursor.marketTakenCount) {
            CueSound(fx, Sound::Tape, 0.9f);
        }
        cursor.marketTakenCount = taken;
    }
    if (s.phase == MatchPhase::Awards) {
        const AwardState& awards = ecs::GetSingleton<AwardState>(match.world);
        const u32 shown =
            std::min<u32>(awards.count, static_cast<u32>(awards.time / AWARD_REVEAL_SECONDS) + 1u);
        if (shown > cursor.awardsShownCount && awards.count > 0) {
            CueSound(fx, Sound::Ding, 0.8f, 0.75f + 0.12f * static_cast<f32>(shown), true);
        }
        cursor.awardsShownCount = shown;
    }

    Music& music = ecs::GetSingleton<Music>(fx);
    music.level = GetMusicLevel(s.phase);
    music.hasShaker = s.phase == MatchPhase::Play;
    music.isHurrying = s.phase == MatchPhase::Play && s.timer < HURRY_SECONDS;
}

FxContext::FxContext() {
    world.RegisterComponent<SoundCue>("SoundCue");
    world.RegisterComponent<Voice>("Voice");
    world.RegisterComponent<Mixer>("Mixer");
    world.RegisterComponent<Music>("Music");
    world.RegisterComponent<MatchSoundCursor>("MatchSoundCursor");
    world.RegisterComponent<ReplaySoundCursor>("ReplaySoundCursor");
    world.RegisterComponent<HitFeel>("HitFeel");
    world.RegisterComponent<MixBlock>("MixBlock");
    world.SpawnWith(Mixer{});
    world.SpawnWith(Music{});
    world.SpawnWith(MatchSoundCursor{});
    world.SpawnWith(ReplaySoundCursor{});
    world.SpawnWith(HitFeel{});
    world.SpawnWith(MixBlock{});
    RegisterBanter(world);
    scheduler.Add(FxPhase::Banter, "UpdateBanter", &UpdateBanterSystem);
    scheduler.Add(FxPhase::Music, "UpdateMusic", &UpdateMusicSystem);
    scheduler.Add(FxPhase::Voices, "SpawnVoice", &SpawnVoiceSystem);
    scheduler.Add(FxPhase::Juice, "UpdateHitFeel", &UpdateHitFeelSystem);
    scheduler.Add(FxPhase::Mix, "MixVoices", &MixVoicesSystem);
}

std::span<const f32> FxContext::Update(MatchFlow* match, f32 seconds, u32 frames, const SoundFeed* replay) {
    MatchSoundCursor& cursor = ecs::GetSingleton<MatchSoundCursor>(world);
    for (f32& c : cursor.oofCooldown) {
        c -= seconds;
    }
    if (match != nullptr) {
        ListenToMatch(world, *match);
        if (replay != nullptr) {
            ListenToReplay(world, *replay);
        } else {
            ecs::GetSingleton<ReplaySoundCursor>(world).isListening = false;
        }
    } else {
        ecs::GetSingleton<Music>(world).level = 0.0f;
    }
    MixBlock& block = ecs::GetSingleton<MixBlock>(world);
    block.frames = frames;
    block.seconds = seconds;
    scheduler.Tick(world, ecs::TickContext{frame++, seconds, {}});
    mix = ecs::GetSingleton<MixBlock>(world).samples;
    return mix;
}

bool FxContext::IsFrozen() {
    return ecs::GetSingleton<HitFeel>(world).hitstop > 0.0f;
}

Vec2 FxContext::ShakeOffset() {
    const HitFeel& j = ecs::GetSingleton<HitFeel>(world);
    const f32 amount = SHAKE_PIXELS * j.trauma * j.trauma;
    // Two incommensurate wobbles per axis: looks random, costs nothing, stays smooth.
    const f32 x = 0.5f * (std::sin(j.time * 47.0f) + std::sin(j.time * 83.0f + 1.3f));
    const f32 y = 0.5f * (std::sin(j.time * 59.0f + 0.7f) + std::sin(j.time * 97.0f + 2.1f));
    return Vec2{amount * x, amount * y};
}

void FxContext::SetMuted(bool shouldMute) {
    ecs::GetSingleton<Mixer>(world).isMuted = shouldMute;
}

bool FxContext::IsMuted() {
    return ecs::GetSingleton<Mixer>(world).isMuted;
}

} // namespace nuts_bolts::game
