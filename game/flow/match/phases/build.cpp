#include "match/phases/phases.hpp"

#include <array>
#include <memory>
#include <utility>

#include "bench/bench.hpp"
#include "blueprint/blueprint.hpp"
#include "bot/bot_design.hpp"
#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/bot_seats.hpp"
#include "match/commands.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

// The build's time limit in seconds; 0 waits for the people however long they take.
f32 getBuildLimit(const MatchState& s, const Tuning& t) {
    return s.round == 0 ? t.durations.build : t.durations.rebuild;
}

} // namespace

void enterBuild(ecs::World& w) {
    MatchState& s = getMatchState(w);
    const Tuning& t = getMatchTuning(w);
    s.timer = getBuildLimit(s, t);
    s.screenSeat = kHumanSeat; // 1P builds first, then 2P, ...
    auto bench = std::make_unique<BuildBench>(t, ecs::getSingleton<MatchSettings>(w).playerCount);
    forEachSeat(w, [&](MatchPlayer& mp) {
        const Coupon coupon{mp.coupon, static_cast<u8>(countPaidParts(mp.design, mp.coupon))};
        if (mp.isHuman == 0) {
            const BotDesign built = createSeatBotDesign(s, mp, s.round, mp.budget, coupon, t);
            mp.design = built.design;
            ++mp.poolUse[built.optionIndex];
        }
        mp.isReady = mp.isHuman == 0 ? 1 : 0;
        bench->setDesign(mp.player, mp.design);
        BenchPlayer& bp = *bench->world.get<BenchPlayer>(bench->getPlayerEntity(mp.player));
        bp.budget = mp.budget;
        bp.coupon = coupon;
    });
    getMatchStage(w).bench = std::move(bench);
}

void tickBuild(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    BuildBench& bench = *getMatchStage(w).bench;
    for (const MatchCommand& c : getCommands(w)) {
        MatchPlayer* person = findHumanSeat(w);
        if (person == nullptr) {
            break;
        }
        if (c.type == MatchCommandType::Bench) {
            bench.pushCommand(person->player, c.bench);
        } else if (c.type == MatchCommandType::Ready) {
            // Done: the screen passes to the next person still building.
            person->isReady = 1;
            const u8 next = findNextPerson(w, person->player, true);
            if (next != kNoPlayer) {
                s.screenSeat = next;
            }
        }
    }
    std::array<InputFrame, kMaxContestants> frames{};
    bool isEveryoneReady = true;
    forEachSeat(w, [&](MatchPlayer& mp) {
        if (mp.isHuman == 0) {
            return;
        }
        frames[mp.player] = ctx.getInput(mp.player);
        isEveryoneReady = isEveryoneReady && mp.isReady != 0;
    });
    bench.step(getSeatFrames(w, frames));
    bool isTimeUp = false;
    if (getBuildLimit(s, getMatchTuning(w)) > 0.0f) {
        s.timer -= ctx.dt;
        isTimeUp = s.timer <= 0.0f;
    }
    if (isTimeUp || isEveryoneReady) {
        s.nextPhase = MatchPhase::Countdown;
    }
}

void exitBuild(ecs::World& w) {
    BuildBench& bench = *getMatchStage(w).bench;
    const Tuning& t = getMatchTuning(w);
    forEachSeat(w, [&](MatchPlayer& mp) {
        const BenchPlayer& bp = *bench.world.get<BenchPlayer>(bench.getPlayerEntity(mp.player));
        mp.design = bp.design;
        RoundResult& round = getMatchState(w).results[getMatchState(w).round];
        round.budget[mp.player] = mp.budget;
        round.spent[mp.player] = computeCostWithCoupon(mp.design, t, bp.coupon);
        // A used coupon becomes budget, so later builds can count the part at full price.
        mp.budget += computeCouponDiscount(mp.design, t, bp.coupon);
        mp.coupon = PartType::Count;
    });
    getMatchStage(w).bench.reset();
}

} // namespace nuts_bolts::game
