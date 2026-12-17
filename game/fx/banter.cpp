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
bool aboutPerson(Quip q) {
    return q == Quip::KnockedYou || q == Quip::Revenge || q == Quip::KnockedOutByYou || q == Quip::Won ||
           q == Quip::YouWon;
}

u32 roll(BanterState& b, u32 bound) {
    b.seed ^= b.seed << 13;
    b.seed ^= b.seed >> 17;
    b.seed ^= b.seed << 5;
    return b.seed % bound;
}

bool isPerson(const BanterState& b, u8 seat) {
    return seat < kMaxContestants && (b.people & (1u << seat)) != 0;
}

bool talks(const BanterState& b, u8 seat) {
    return seat < kMaxContestants && !isPerson(b, seat) && seatPersona(seat) != Persona::None;
}

// Each persona's voice for its babble: the brute low, the coward high.
f32 voiceOf(u8 seat) {
    switch (seatPersona(seat)) {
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

void say(ecs::World& fx, u8 seat, Quip q) {
    if (!talks(ecs::singleton<BanterState>(fx), seat)) {
        return;
    }
    BanterState& b = ecs::singleton<BanterState>(fx);
    const u32 k = static_cast<u32>(q);
    const bool urgent = aboutPerson(q);
    if (b.quiet[seat] > 0.0f || (!urgent && b.roomQuiet > 0.0f) || roll(b, 100) >= kChance[k]) {
        return;
    }
    u32 showing = 0;
    fx.query<Chatter>().each([&](ecs::Entity, const Chatter&) { ++showing; });
    if (showing >= kMaxChatter) {
        return;
    }
    fx.spawnWith(Chatter{seat, q, static_cast<u8>(roll(b, kQuipVariants)), 0.0f});
    b.quiet[seat] = kSeatQuiet;
    b.roomQuiet = kRoomQuiet;
    cue(fx, Sound::Babble, 0.8f, voiceOf(seat));
}

// A computer seat, picked at random (one nobody plays; kNoPlayer when people fill every seat).
u8 anyComputer(BanterState& b) {
    const u8 first = static_cast<u8>(1u + roll(b, kMaxContestants - 1u));
    for (u32 k = 0; k < kMaxContestants; ++k) {
        const u8 seat = static_cast<u8>((first + k) % kMaxContestants);
        if (talks(b, seat)) {
            return seat;
        }
    }
    return kNoPlayer;
}

} // namespace

void registerBanter(ecs::World& fx) {
    fx.registerComponent<Chatter>("Chatter");
    fx.registerComponent<BanterState>("BanterState");
    fx.spawnWith(BanterState{});
}

void banterHear(ecs::World& fx, const GameEvent& e) {
    BanterState& b = ecs::singleton<BanterState>(fx);
    switch (e.type) {
    case GameEventType::Fall:
        if (e.other == kNoPlayer || e.other == e.player) {
            break;
        }
        if (isPerson(b, e.player) && talks(b, e.other)) {
            // The computer that knocked the person out gloats, or settles a score.
            if (b.grudge[e.other] > 0) {
                --b.grudge[e.other];
                say(fx, e.other, Quip::Revenge);
            } else {
                say(fx, e.other, Quip::KnockedYou);
            }
        } else if (isPerson(b, e.other) && talks(b, e.player)) {
            b.grudge[e.player] = static_cast<u8>(std::min<u32>(b.grudge[e.player] + 1u, 9u));
            say(fx, e.player, Quip::KnockedOutByYou);
        } else {
            say(fx, e.other, Quip::KnockedOther);
        }
        break;
    case GameEventType::Break:
        say(fx, e.player, Quip::LostPart);
        break;
    case GameEventType::Eliminated:
        say(fx, e.player, Quip::Eliminated);
        break;
    case GameEventType::Goal:
        say(fx, e.player, Quip::Scored);
        break;
    case GameEventType::Finish:
        if (e.other == 1) { // first place
            say(fx, e.player, Quip::Finished);
        }
        break;
    case GameEventType::Respawn:
        say(fx, e.player, Quip::Respawned);
        break;
    case GameEventType::GhostDrop:
        say(fx, e.player, Quip::Haunt);
        break;
    default:
        break;
    }
}

void banterPhase(ecs::World& fx, MatchFlow& match, MatchPhase phase) {
    BanterState& b = ecs::singleton<BanterState>(fx);
    if (phase == MatchPhase::Countdown) {
        say(fx, anyComputer(b), Quip::RoundStart);
    } else if (phase == MatchPhase::Results) {
        const MatchState& s = match.state();
        const Ranking& r = s.results[s.round].ranking;
        if (r.count == 0) {
            return;
        }
        const u8 winner = r.order[0];
        if (isPerson(b, winner)) {
            say(fx, anyComputer(b), Quip::YouWon);
        } else {
            say(fx, winner, Quip::Won);
        }
    }
}

void banterSystem(ecs::World& fx, const ecs::TickContext& ctx) {
    BanterState& b = ecs::singleton<BanterState>(fx);
    for (f32& q : b.quiet) {
        q = std::max(0.0f, q - ctx.dt);
    }
    b.roomQuiet = std::max(0.0f, b.roomQuiet - ctx.dt);
    std::array<ecs::Entity, 16> done{};
    u32 n = 0;
    fx.query<Chatter>().each([&](ecs::Entity e, Chatter& c) {
        c.age += ctx.dt;
        if (c.age >= kChatterSeconds && n < done.size()) {
            done[n++] = e;
        }
    });
    for (u32 i = 0; i < n; ++i) {
        fx.destroy(done[i]);
    }
}

} // namespace nuts_bolts::game
