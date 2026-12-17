#include "Match/Phases/MatchPhases.hpp"

#include <array>
#include <memory>
#include <utility>

#include "Bench/BuildBench.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Bot/BotDesign.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/BotSeats.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchRequests.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

// The build's time limit in seconds; 0 waits for the people however long they take.
f32 GetBuildLimit(const MatchState& s, const Tuning& t) {
    return s.round == 0 ? t.durations.build : t.durations.rebuild;
}

} // namespace

void EnterBuild(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    const Tuning& t = GetMatchTuning(w);
    s.timer = GetBuildLimit(s, t);
    s.screenSeat = HUMAN_SEAT; // 1P builds first, then 2P, ...
    auto bench = std::make_unique<BuildBench>(t, ecs::GetSingleton<MatchSettings>(w).playerCount);
    ForEachSeat(w, [&](MatchPlayer& mp) {
        const Coupon coupon{mp.coupon, static_cast<u8>(CountPaidParts(mp.design, mp.coupon))};
        if (mp.isHuman == 0) {
            const BotDesign built = CreateSeatBotDesign(s, mp, s.round, mp.budget, coupon, t);
            mp.design = built.design;
            ++mp.poolUse[built.optionIndex];
        }
        mp.isReady = mp.isHuman == 0 ? 1 : 0;
        bench->SetDesign(mp.player, mp.design);
        BenchPlayer& bp = *bench->world.Get<BenchPlayer>(bench->GetPlayerEntity(mp.player));
        bp.budget = mp.budget;
        bp.coupon = coupon;
    });
    GetMatchStage(w).bench = std::move(bench);
}

void TickBuild(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    BuildBench& bench = *GetMatchStage(w).bench;
    for (const MatchRequest& request : GetRequests(w)) {
        MatchPlayer* person = FindHumanSeat(w);
        if (person == nullptr) {
            break;
        }
        if (request.type == MatchRequestType::Bench) {
            bench.PushCommand(person->player, request.bench);
        } else if (request.type == MatchRequestType::Ready) {
            // Done: the screen passes to the next person still building.
            person->isReady = 1;
            const u8 next = FindNextPerson(w, person->player, true);
            if (next != NO_PLAYER) {
                s.screenSeat = next;
            }
        }
    }
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
    bool isEveryoneReady = true;
    ForEachSeat(w, [&](MatchPlayer& mp) {
        if (mp.isHuman == 0) {
            return;
        }
        frames[mp.player] = ctx.GetInput(mp.player);
        isEveryoneReady = isEveryoneReady && mp.isReady != 0;
    });
    bench.Step(GetSeatFrames(w, frames));
    bool isTimeUp = false;
    if (GetBuildLimit(s, GetMatchTuning(w)) > 0.0f) {
        s.timer -= ctx.dt;
        isTimeUp = s.timer <= 0.0f;
    }
    if (isTimeUp || isEveryoneReady) {
        s.nextPhase = MatchPhase::Countdown;
    }
}

void ExitBuild(ecs::World& w) {
    BuildBench& bench = *GetMatchStage(w).bench;
    const Tuning& t = GetMatchTuning(w);
    ForEachSeat(w, [&](MatchPlayer& mp) {
        const BenchPlayer& bp = *bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(mp.player));
        mp.design = bp.design;
        RoundResult& round = GetMatchState(w).results[GetMatchState(w).round];
        round.budget[mp.player] = mp.budget;
        round.spent[mp.player] = ComputeCostWithCoupon(mp.design, t, bp.coupon);
        // A used coupon becomes budget, so later builds can count the part at full price.
        mp.budget += ComputeCouponDiscount(mp.design, t, bp.coupon);
        mp.coupon = PartType::Count;
    });
    GetMatchStage(w).bench.reset();
}

} // namespace nuts_bolts::game
