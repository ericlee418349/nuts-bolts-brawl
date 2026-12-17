#include "Match/Phases/MatchPhases.hpp"

#include <algorithm>
#include <array>

#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/BriefOptions.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchRequests.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

// Join: the lowest bot seat becomes a person's, on the first contest card only (the bots have
// built nothing yet, so nobody takes over a half-played design).
void AddPerson(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    if (s.round != 0 || s.isBotsOnly != 0 ||
        s.peopleCount >= ecs::GetSingleton<MatchSettings>(w).playerCount) {
        return;
    }
    std::array<ecs::Entity, MAX_CONTESTANTS> seats{};
    u32 n = 0;
    w.Query<MatchPlayer>().Each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        MatchPlayer& mp = *w.Get<MatchPlayer>(seats[i]);
        if (mp.player == s.peopleCount) {
            mp.isHuman = 1;
            mp.choiceIndex = 0;
            mp.isReady = 0;
            if (w.Has<BotBrain>(seats[i])) {
                w.Remove<BotBrain>(seats[i]);
            }
        }
    }
    ++s.peopleCount;
}

} // namespace

void EnterBrief(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    if (MatchSettings& settings = ecs::GetSingleton<MatchSettings>(w); settings.pendingTuning.has_value()) {
        settings.tuning = *settings.pendingTuning;
        settings.pendingTuning.reset();
    }
    const Tuning& t = GetMatchTuning(w);
    ForEachSeat(w, [&](MatchPlayer& mp) {
        if (s.round > 0) {
            mp.budget += t.budget.perRound;
        }
        mp.choiceIndex = 0;
        mp.isReady = 0;
    });
    s.screenSeat = HUMAN_SEAT;
    if (FindHumanSeat(w) == nullptr) {
        s.nextPhase = MatchPhase::Build; // nobody to brief
    }
}

void TickBrief(ecs::World& w, const ecs::TickContext&) {
    MatchState& s = GetMatchState(w);
    MatchPlayer* person = FindHumanSeat(w);
    if (person == nullptr) {
        s.nextPhase = MatchPhase::Build;
        return;
    }
    for (const MatchRequest& request : GetRequests(w)) {
        if (request.type == MatchRequestType::Join && s.nextPhase == MatchPhase::Brief) {
            AddPerson(w);
            continue;
        }
        person = FindHumanSeat(w);
        if (person == nullptr) {
            break;
        }
        const BriefOptions options = CreateBriefOptions(w, person->player);
        if (request.type == MatchRequestType::Choose && request.arg < options.count) {
            person->choiceIndex = request.arg;
        } else if (request.type == MatchRequestType::Ready && s.nextPhase == MatchPhase::Brief) {
            if (options.count > 0) { // nothing affordable: build from what there is
                const BriefOption& o = options.items[std::min<u32>(person->choiceIndex, options.count - 1)];
                if (!o.isLastRoundRig) {
                    person->design = o.design;
                }
            }
            person->isReady = 1;
            // Each person picks in turn at the shared screen; the last one starts the build.
            const u8 next = FindNextPerson(w, person->player, true);
            if (next == NO_PLAYER) {
                s.nextPhase = MatchPhase::Build;
            } else {
                s.screenSeat = next;
            }
        }
    }
}

} // namespace nuts_bolts::game
