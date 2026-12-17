#include "Fx/Banter.hpp"

#include <algorithm>

#include "Arena/ContestArena.hpp"
#include "Ecs/Singleton.hpp"
#include "Fx/FxContext.hpp"

namespace nuts_bolts::game {

namespace {

// How often a computer bothers to say something about each kind of moment (percent).
constexpr std::array<u32, QUIP_COUNT> CHANCE{
    100, // RoundStart (one computer is picked)
    100, // KnockedYou
    50,  // KnockedOther
    100, // KnockedOutByYou
    100, // Revenge
    35,  // LostPart
    100, // Eliminated
    100, // Scored
    100, // Finished
    100, // Won
    100, // YouWon (one computer is picked)
    25,  // Respawned
    40,  // Haunt
};

// Lines about the person come first: they bypass the room's quiet spell.
bool IsAboutPerson(Quip q) {
    return q == Quip::KnockedYou || q == Quip::Revenge || q == Quip::KnockedOutByYou || q == Quip::Won ||
           q == Quip::YouWon;
}

u32 RollRandom(BanterState& b, u32 bound) {
    b.seed ^= b.seed << 13;
    b.seed ^= b.seed >> 17;
    b.seed ^= b.seed << 5;
    return b.seed % bound;
}

bool IsPerson(const BanterState& b, u8 seat) {
    return seat < MAX_CONTESTANTS && (b.peopleMask & (1u << seat)) != 0;
}

bool CanTalk(const BanterState& b, u8 seat) {
    return seat < MAX_CONTESTANTS && !IsPerson(b, seat) && GetSeatPersona(seat) != Persona::None;
}

// Each persona's voice for its babble: the brute low, the coward high.
f32 GetVoicePitch(u8 seat) {
    switch (GetSeatPersona(seat)) {
    case Persona::Brute:
        return 0.72f;
    case Persona::Coward:
        return 1.45f;
    case Persona::Prankster:
        return 1.15f;
    default:
        return 1.0f;
    }
}

void SayLine(ecs::World& fx, u8 seat, Quip q) {
    if (!CanTalk(ecs::GetSingleton<BanterState>(fx), seat)) {
        return;
    }
    BanterState& b = ecs::GetSingleton<BanterState>(fx);
    const u32 k = static_cast<u32>(q);
    const bool isUrgent = IsAboutPerson(q);
    if (b.quietSeconds[seat] > 0.0f || (!isUrgent && b.roomQuietSeconds > 0.0f) ||
        RollRandom(b, 100) >= CHANCE[k]) {
        return;
    }
    u32 showing = 0;
    fx.Query<BanterLine>().Each([&](ecs::Entity, const BanterLine&) { ++showing; });
    if (showing >= MAX_CHATTER) {
        return;
    }
    fx.SpawnWith(BanterLine{seat, q, static_cast<u8>(RollRandom(b, QUIP_VARIANTS)), 0.0f});
    b.quietSeconds[seat] = SEAT_QUIET;
    b.roomQuietSeconds = ROOM_QUIET;
    CueSound(fx, Sound::Babble, 0.8f, GetVoicePitch(seat));
}

// A computer seat, picked at random (one nobody plays; NO_PLAYER when people fill every seat).
u8 PickComputerSeat(BanterState& b) {
    const u8 first = static_cast<u8>(1u + RollRandom(b, MAX_CONTESTANTS - 1u));
    for (u32 k = 0; k < MAX_CONTESTANTS; ++k) {
        const u8 seat = static_cast<u8>((first + k) % MAX_CONTESTANTS);
        if (CanTalk(b, seat)) {
            return seat;
        }
    }
    return NO_PLAYER;
}

} // namespace

void RegisterBanter(ecs::World& fx) {
    fx.RegisterComponent<BanterLine>("BanterLine");
    fx.RegisterComponent<BanterState>("BanterState");
    fx.SpawnWith(BanterState{});
}

void ReactToGameEvent(ecs::World& fx, const GameEvent& e) {
    BanterState& b = ecs::GetSingleton<BanterState>(fx);
    switch (e.type) {
    case GameEventType::Fall:
        if (e.other == NO_PLAYER || e.other == e.player) {
            break;
        }
        if (IsPerson(b, e.player) && CanTalk(b, e.other)) {
            // The computer that knocked the person out gloats, or settles a score.
            if (b.grudgeCounts[e.other] > 0) {
                --b.grudgeCounts[e.other];
                SayLine(fx, e.other, Quip::Revenge);
            } else {
                SayLine(fx, e.other, Quip::KnockedYou);
            }
        } else if (IsPerson(b, e.other) && CanTalk(b, e.player)) {
            b.grudgeCounts[e.player] = static_cast<u8>(std::min<u32>(b.grudgeCounts[e.player] + 1u, 9u));
            SayLine(fx, e.player, Quip::KnockedOutByYou);
        } else {
            SayLine(fx, e.other, Quip::KnockedOther);
        }
        break;
    case GameEventType::Break:
        SayLine(fx, e.player, Quip::LostPart);
        break;
    case GameEventType::Eliminated:
        SayLine(fx, e.player, Quip::Eliminated);
        break;
    case GameEventType::Goal:
        SayLine(fx, e.player, Quip::Scored);
        break;
    case GameEventType::Finish:
        if (e.other == 1) { // first place
            SayLine(fx, e.player, Quip::Finished);
        }
        break;
    case GameEventType::Respawn:
        SayLine(fx, e.player, Quip::Respawned);
        break;
    case GameEventType::GhostDrop:
        SayLine(fx, e.player, Quip::Haunt);
        break;
    default:
        break;
    }
}

void ReactToPhase(ecs::World& fx, MatchFlow& match, MatchPhase phase) {
    BanterState& b = ecs::GetSingleton<BanterState>(fx);
    if (phase == MatchPhase::Countdown) {
        SayLine(fx, PickComputerSeat(b), Quip::RoundStart);
    } else if (phase == MatchPhase::Results) {
        const MatchState& s = match.State();
        const Ranking& r = s.results[s.round].ranking;
        if (r.count == 0) {
            return;
        }
        const u8 winner = r.order[0];
        if (IsPerson(b, winner)) {
            SayLine(fx, PickComputerSeat(b), Quip::YouWon);
        } else {
            SayLine(fx, winner, Quip::Won);
        }
    }
}

void UpdateBanterSystem(ecs::World& fx, const ecs::TickContext& ctx) {
    BanterState& b = ecs::GetSingleton<BanterState>(fx);
    for (f32& q : b.quietSeconds) {
        q = std::max(0.0f, q - ctx.dt);
    }
    b.roomQuietSeconds = std::max(0.0f, b.roomQuietSeconds - ctx.dt);
    std::array<ecs::Entity, 16> done{};
    u32 n = 0;
    fx.Query<BanterLine>().Each([&](ecs::Entity e, BanterLine& c) {
        c.ageSeconds += ctx.dt;
        if (c.ageSeconds >= CHATTER_SECONDS && n < done.size()) {
            done[n++] = e;
        }
    });
    for (u32 i = 0; i < n; ++i) {
        fx.Destroy(done[i]);
    }
}

} // namespace nuts_bolts::game
