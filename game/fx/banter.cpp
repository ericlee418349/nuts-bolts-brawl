#include "fx/banter.hpp"

#include <algorithm>

#include "arena/event_arena.hpp"
#include "ecs/singleton.hpp"
#include "fx/fx.hpp"

namespace nuts_bolts::game {

namespace {

// How often a computer bothers to say something about each kind of moment (percent).
constexpr std::array<u32, kQuipCount> kChance{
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
bool isAboutPerson(Quip q) {
    return q == Quip::KnockedYou || q == Quip::Revenge || q == Quip::KnockedOutByYou || q == Quip::Won ||
           q == Quip::YouWon;
}

u32 rollRandom(BanterState& b, u32 bound) {
    b.seed ^= b.seed << 13;
    b.seed ^= b.seed >> 17;
    b.seed ^= b.seed << 5;
    return b.seed % bound;
}

bool isPerson(const BanterState& b, u8 seat) {
    return seat < kMaxContestants && (b.peopleMask & (1u << seat)) != 0;
}

bool canTalk(const BanterState& b, u8 seat) {
    return seat < kMaxContestants && !isPerson(b, seat) && getSeatPersona(seat) != Persona::None;
}

// Each persona's voice for its babble: the brute low, the coward high.
f32 getVoicePitch(u8 seat) {
    switch (getSeatPersona(seat)) {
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

void sayLine(ecs::World& fx, u8 seat, Quip q) {
    if (!canTalk(ecs::getSingleton<BanterState>(fx), seat)) {
        return;
    }
    BanterState& b = ecs::getSingleton<BanterState>(fx);
    const u32 k = static_cast<u32>(q);
    const bool isUrgent = isAboutPerson(q);
    if (b.quietSeconds[seat] > 0.0f || (!isUrgent && b.roomQuietSeconds > 0.0f) ||
        rollRandom(b, 100) >= kChance[k]) {
        return;
    }
    u32 showing = 0;
    fx.query<BanterLine>().each([&](ecs::Entity, const BanterLine&) { ++showing; });
    if (showing >= kMaxChatter) {
        return;
    }
    fx.spawnWith(BanterLine{seat, q, static_cast<u8>(rollRandom(b, kQuipVariants)), 0.0f});
    b.quietSeconds[seat] = kSeatQuiet;
    b.roomQuietSeconds = kRoomQuiet;
    cueSound(fx, Sound::Babble, 0.8f, getVoicePitch(seat));
}

// A computer seat, picked at random (one nobody plays; kNoPlayer when people fill every seat).
u8 pickComputerSeat(BanterState& b) {
    const u8 first = static_cast<u8>(1u + rollRandom(b, kMaxContestants - 1u));
    for (u32 k = 0; k < kMaxContestants; ++k) {
        const u8 seat = static_cast<u8>((first + k) % kMaxContestants);
        if (canTalk(b, seat)) {
            return seat;
        }
    }
    return kNoPlayer;
}

} // namespace

void registerBanter(ecs::World& fx) {
    fx.registerComponent<BanterLine>("Chatter");
    fx.registerComponent<BanterState>("BanterState");
    fx.spawnWith(BanterState{});
}

void reactToGameEvent(ecs::World& fx, const GameEvent& e) {
    BanterState& b = ecs::getSingleton<BanterState>(fx);
    switch (e.type) {
    case GameEventType::Fall:
        if (e.other == kNoPlayer || e.other == e.player) {
            break;
        }
        if (isPerson(b, e.player) && canTalk(b, e.other)) {
            // The computer that knocked the person out gloats, or settles a score.
            if (b.grudgeCounts[e.other] > 0) {
                --b.grudgeCounts[e.other];
                sayLine(fx, e.other, Quip::Revenge);
            } else {
                sayLine(fx, e.other, Quip::KnockedYou);
            }
        } else if (isPerson(b, e.other) && canTalk(b, e.player)) {
            b.grudgeCounts[e.player] = static_cast<u8>(std::min<u32>(b.grudgeCounts[e.player] + 1u, 9u));
            sayLine(fx, e.player, Quip::KnockedOutByYou);
        } else {
            sayLine(fx, e.other, Quip::KnockedOther);
        }
        break;
    case GameEventType::Break:
        sayLine(fx, e.player, Quip::LostPart);
        break;
    case GameEventType::Eliminated:
        sayLine(fx, e.player, Quip::Eliminated);
        break;
    case GameEventType::Goal:
        sayLine(fx, e.player, Quip::Scored);
        break;
    case GameEventType::Finish:
        if (e.other == 1) { // first place
            sayLine(fx, e.player, Quip::Finished);
        }
        break;
    case GameEventType::Respawn:
        sayLine(fx, e.player, Quip::Respawned);
        break;
    case GameEventType::GhostDrop:
        sayLine(fx, e.player, Quip::Haunt);
        break;
    default:
        break;
    }
}

void reactToPhase(ecs::World& fx, MatchFlow& match, MatchPhase phase) {
    BanterState& b = ecs::getSingleton<BanterState>(fx);
    if (phase == MatchPhase::Countdown) {
        sayLine(fx, pickComputerSeat(b), Quip::RoundStart);
    } else if (phase == MatchPhase::Results) {
        const MatchState& s = match.state();
        const Ranking& r = s.results[s.round].ranking;
        if (r.count == 0) {
            return;
        }
        const u8 winner = r.order[0];
        if (isPerson(b, winner)) {
            sayLine(fx, pickComputerSeat(b), Quip::YouWon);
        } else {
            sayLine(fx, winner, Quip::Won);
        }
    }
}

void updateBanterSystem(ecs::World& fx, const ecs::TickContext& ctx) {
    BanterState& b = ecs::getSingleton<BanterState>(fx);
    for (f32& q : b.quietSeconds) {
        q = std::max(0.0f, q - ctx.dt);
    }
    b.roomQuietSeconds = std::max(0.0f, b.roomQuietSeconds - ctx.dt);
    std::array<ecs::Entity, 16> done{};
    u32 n = 0;
    fx.query<BanterLine>().each([&](ecs::Entity e, BanterLine& c) {
        c.ageSeconds += ctx.dt;
        if (c.ageSeconds >= kChatterSeconds && n < done.size()) {
            done[n++] = e;
        }
    });
    for (u32 i = 0; i < n; ++i) {
        fx.destroy(done[i]);
    }
}

} // namespace nuts_bolts::game
