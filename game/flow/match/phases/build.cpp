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
f32 buildLimit(const MatchState& s, const Tuning& t) {
    return s.round == 0 ? t.durations.build : t.durations.rebuild;
}

} // namespace

void buildEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    const Tuning& t = matchTuning(w);
    s.timer = buildLimit(s, t);
    s.screen = kHumanSeat; // 1P builds first, then 2P, ...
    auto bench = std::make_unique<BuildBench>(t, ecs::singleton<MatchSettings>(w).players);
    forSeats(w, [&](MatchPlayer& mp) {
        const Coupon coupon{mp.coupon, static_cast<u8>(paidParts(mp.design, mp.coupon))};
        if (mp.human == 0) {
            const BotDesign built = botBuild(s, mp, s.round, mp.budget, coupon, t);
            mp.design = built.design;
            ++mp.poolUse[built.option];
        }
        mp.ready = mp.human == 0 ? 1 : 0;
        bench->setDesign(mp.player, mp.design);
        BenchPlayer& bp = *bench->world.get<BenchPlayer>(bench->playerEntity(mp.player));
        bp.budget = mp.budget;
        bp.coupon = coupon;
    });
    matchStage(w).bench = std::move(bench);
}

void buildTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    BuildBench& bench = *matchStage(w).bench;
    for (const MatchCommand& c : commandsOf(w)) {
        MatchPlayer* person = humanSeat(w);
        if (person == nullptr) {
            break;
        }
        if (c.kind == MatchCommandKind::Bench) {
            bench.command(person->player, c.bench);
        } else if (c.kind == MatchCommandKind::Ready) {
            // Done: the screen passes to the next person still building.
            person->ready = 1;
            const u8 next = nextPerson(w, person->player, true);
            if (next != kNoPlayer) {
                s.screen = next;
            }
        }
    }
    std::array<InputFrame, kMaxContestants> frames{};
    bool allReady = true;
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.human == 0) {
            return;
        }
        frames[mp.player] = ctx.input(mp.player);
        allReady = allReady && mp.ready != 0;
    });
    bench.step(seatsOf(w, frames));
    bool timeUp = false;
    if (buildLimit(s, matchTuning(w)) > 0.0f) {
        s.timer -= ctx.dt;
        timeUp = s.timer <= 0.0f;
    }
    if (timeUp || allReady) {
        s.next = MatchPhase::Countdown;
    }
}

void buildExit(ecs::World& w) {
    BuildBench& bench = *matchStage(w).bench;
    const Tuning& t = matchTuning(w);
    forSeats(w, [&](MatchPlayer& mp) {
        const BenchPlayer& bp = *bench.world.get<BenchPlayer>(bench.playerEntity(mp.player));
        mp.design = bp.design;
        RoundResult& round = matchState(w).results[matchState(w).round];
        round.budget[mp.player] = mp.budget;
        round.spent[mp.player] = costWithCoupon(mp.design, t, bp.coupon);
        // A used coupon becomes budget, so later builds can count the part at full price.
        mp.budget += couponDiscount(mp.design, t, bp.coupon);
        mp.coupon = PartType::Count;
    });
    matchStage(w).bench.reset();
}

} // namespace nuts_bolts::game
