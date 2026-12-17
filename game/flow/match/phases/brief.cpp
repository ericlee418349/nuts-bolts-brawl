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

// Join: the lowest bot seat becomes a person's, on the first contest card only (the bots have
// built nothing yet, so nobody takes over a half-played design).
void addPerson(ecs::World& w) {
    MatchState& s = getMatchState(w);
    if (s.round != 0 || s.isBotsOnly != 0 ||
        s.peopleCount >= ecs::getSingleton<MatchSettings>(w).playerCount) {
        return;
    }
    std::array<ecs::Entity, kMaxContestants> seats{};
    u32 n = 0;
    w.query<MatchPlayer>().each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        MatchPlayer& mp = *w.get<MatchPlayer>(seats[i]);
        if (mp.player == s.peopleCount) {
            mp.isHuman = 1;
            mp.choiceIndex = 0;
            mp.isReady = 0;
            if (w.has<BotBrain>(seats[i])) {
                w.remove<BotBrain>(seats[i]);
            }
        }
    }
    ++s.peopleCount;
}

} // namespace

void enterBrief(ecs::World& w) {
    MatchState& s = getMatchState(w);
    if (MatchSettings& settings = ecs::getSingleton<MatchSettings>(w); settings.pendingTuning.has_value()) {
        settings.tuning = *settings.pendingTuning;
        settings.pendingTuning.reset();
    }
    const Tuning& t = getMatchTuning(w);
    forEachSeat(w, [&](MatchPlayer& mp) {
        if (s.round > 0) {
            mp.budget += t.budget.perRound;
        }
        mp.choiceIndex = 0;
        mp.isReady = 0;
    });
    s.screenSeat = kHumanSeat;
    if (findHumanSeat(w) == nullptr) {
        s.nextPhase = MatchPhase::Build; // nobody to brief
    }
}

void tickBrief(ecs::World& w, const ecs::TickContext&) {
    MatchState& s = getMatchState(w);
    MatchPlayer* person = findHumanSeat(w);
    if (person == nullptr) {
        s.nextPhase = MatchPhase::Build;
        return;
    }
    for (const MatchCommand& c : getCommands(w)) {
        if (c.type == MatchCommandType::Join && s.nextPhase == MatchPhase::Brief) {
            addPerson(w);
            continue;
        }
        person = findHumanSeat(w);
        if (person == nullptr) {
            break;
        }
        const BriefOptions options = createBriefOptions(w, person->player);
        if (c.type == MatchCommandType::Choose && c.arg < options.count) {
            person->choiceIndex = c.arg;
        } else if (c.type == MatchCommandType::Ready && s.nextPhase == MatchPhase::Brief) {
            if (options.count > 0) { // nothing affordable: build from what there is
                const BriefOption& o = options.items[std::min<u32>(person->choiceIndex, options.count - 1)];
                if (!o.isLastRoundRig) {
                    person->design = o.design;
                }
            }
            person->isReady = 1;
            // Each person picks in turn at the shared screen; the last one starts the build.
            const u8 next = findNextPerson(w, person->player, true);
            if (next == kNoPlayer) {
                s.nextPhase = MatchPhase::Build;
            } else {
                s.screenSeat = next;
            }
        }
    }
}

} // namespace nuts_bolts::game
