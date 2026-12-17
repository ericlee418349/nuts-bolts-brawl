#include "match/phases/phases.hpp"

#include <algorithm>
#include <array>

#include "bot/bot.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/brief.hpp"
#include "match/commands.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

// Join: the lowest bot seat becomes a person's, on the first event card only (the bots have
// built nothing yet, so nobody takes over a half-played design).
void join(ecs::World& w) {
    MatchState& s = matchState(w);
    if (s.round != 0 || s.botsOnly != 0 || s.people >= ecs::singleton<MatchSettings>(w).players) {
        return;
    }
    std::array<ecs::Entity, kMaxContestants> seats{};
    u32 n = 0;
    w.query<MatchPlayer>().each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        MatchPlayer& mp = *w.get<MatchPlayer>(seats[i]);
        if (mp.player == s.people) {
            mp.human = 1;
            mp.choice = 0;
            mp.ready = 0;
            if (w.has<BotBrain>(seats[i])) {
                w.remove<BotBrain>(seats[i]);
            }
        }
    }
    ++s.people;
}

} // namespace

void briefEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    if (MatchSettings& settings = ecs::singleton<MatchSettings>(w); settings.pending.has_value()) {
        settings.tuning = *settings.pending;
        settings.pending.reset();
    }
    const Tuning& t = matchTuning(w);
    forSeats(w, [&](MatchPlayer& mp) {
        if (s.round > 0) {
            mp.budget += t.budget.perRound;
        }
        mp.choice = 0;
        mp.ready = 0;
    });
    s.screen = kHumanSeat;
    if (humanSeat(w) == nullptr) {
        s.next = MatchPhase::Build; // nobody to brief
    }
}

void briefTick(ecs::World& w, const ecs::TickContext&) {
    MatchState& s = matchState(w);
    MatchPlayer* person = humanSeat(w);
    if (person == nullptr) {
        s.next = MatchPhase::Build;
        return;
    }
    for (const MatchCommand& c : commandsOf(w)) {
        if (c.kind == MatchCommandKind::Join && s.next == MatchPhase::Brief) {
            join(w);
            continue;
        }
        person = humanSeat(w);
        if (person == nullptr) {
            break;
        }
        const BriefOptions options = briefOptions(w, person->player);
        if (c.kind == MatchCommandKind::Choose && c.arg < options.count) {
            person->choice = c.arg;
        } else if (c.kind == MatchCommandKind::Ready && s.next == MatchPhase::Brief) {
            if (options.count > 0) { // nothing affordable: build from what there is
                const BriefOption& o = options.items[std::min<u32>(person->choice, options.count - 1)];
                if (!o.keep) {
                    person->design = o.design;
                }
            }
            person->ready = 1;
            // Each person picks in turn at the shared screen; the last one starts the build.
            const u8 next = nextPerson(w, person->player, true);
            if (next == kNoPlayer) {
                s.next = MatchPhase::Build;
            } else {
                s.screen = next;
            }
        }
    }
}

} // namespace nuts_bolts::game
