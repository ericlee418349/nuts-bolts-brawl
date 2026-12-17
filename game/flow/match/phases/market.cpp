#include "match/phases/phases.hpp"

#include <algorithm>
#include <array>

#include "blueprint/blueprint.hpp"
#include "bot/bot_design.hpp"
#include "core/input_frame.hpp"
#include "core/rng.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/bot_seats.hpp"
#include "match/commands.hpp"
#include "match/market.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kBotPickSeconds = 0.3f; // a bot picks after this long, up to twice it

MarketState& marketOf(ecs::World& w) {
    return ecs::singleton<MarketState>(w);
}

u8 firstOpenOffer(const MarketState& m, u8 from, int dir) {
    for (u32 i = 0; i < kMarketOffers; ++i) {
        const u32 step = dir > 0 ? i : kMarketOffers - i;
        const u8 o = static_cast<u8>((from + step) % kMarketOffers);
        if (m.takenBy[o] == kNoPlayer) {
            return o;
        }
    }
    return 0;
}

bool offersLeft(const MarketState& m) {
    return std::any_of(m.takenBy.begin(), m.takenBy.end(), [](u8 p) { return p == kNoPlayer; });
}

void startPick(ecs::World& w, MarketState& m, Pcg32& rng) {
    const u32 players = ecs::singleton<MatchSettings>(w).players;
    if (m.turn >= players || !offersLeft(m)) {
        m.turn = static_cast<u8>(players);
        m.timer = kMarketCloseSeconds;
        return;
    }
    m.cursor = firstOpenOffer(m, 0, 1);
    m.timer = matchTuning(w).market.pickSeconds;
    m.botDelay = kBotPickSeconds + kBotPickSeconds * rng.nextFloat01();
}

void takeOffer(ecs::World& w, MarketState& m, u8 offer, Pcg32& rng) {
    const u8 picker = m.order[m.turn];
    m.takenBy[offer] = picker;
    if (MatchPlayer* mp = findPlayer(w, picker)) {
        mp->coupon = m.offers[offer];
    }
    ++m.turn;
    startPick(w, m, rng);
}

} // namespace

void marketEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    MarketState& m = marketOf(w);
    m = MarketState{};
    Pcg32 rng(s.seed * 1000u + s.round, 0x6d6b74ull);
    std::array<PartType, kPartTypeCount> pool{};
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        pool[i] = static_cast<PartType>(i);
    }
    for (u32 i = 0; i < kMarketOffers; ++i) {
        std::swap(pool[i], pool[i + rng.nextBelow(kPartTypeCount - i)]);
        m.offers[i] = pool[i];
    }
    m.takenBy.fill(kNoPlayer);
    std::array<u16, kMaxContestants> scores{};
    forSeats(w, [&](MatchPlayer& mp) { scores[mp.player] = mp.score; });
    m.order = marketOrder(scores, ecs::singleton<MatchSettings>(w).players, matchState(w).round);
    startPick(w, m, rng);
}

void marketTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    MarketState& m = marketOf(w);
    const Tuning& t = matchTuning(w);
    const u32 players = ecs::singleton<MatchSettings>(w).players;
    Pcg32 rng(s.seed * 1000u + s.round + ctx.tick, 0x6d6b75ull);
    m.timer -= ctx.dt;
    if (m.turn >= players) {
        if (m.timer <= 0.0f) {
            s.next = MatchPhase::Brief;
        }
        return;
    }
    const u8 picker = m.order[m.turn];
    bool took = false;
    forSeats(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.input(mp.player);
        if (!took && mp.player == picker) {
            if (mp.human != 0) {
                // Clicks first, in order: the first that means something counts.
                for (const MatchCommand& c : commandsOf(w)) {
                    if (c.kind == MatchCommandKind::Buy && c.arg < kMarketOffers &&
                        m.takenBy[c.arg] == kNoPlayer) {
                        m.cursor = c.arg;
                        took = true;
                        return;
                    }
                    if (c.kind == MatchCommandKind::Pass) {
                        ++m.turn;
                        startPick(w, m, rng);
                        return;
                    }
                }
                if (now.moveX >= 64 && mp.last.moveX < 64) {
                    m.cursor = firstOpenOffer(m, static_cast<u8>(m.cursor + 1), 1);
                } else if (now.moveX <= -64 && mp.last.moveX > -64) {
                    m.cursor = firstOpenOffer(m, static_cast<u8>(m.cursor + kMarketOffers - 1), -1);
                }
                if (pressed(now, mp.last, actionButton(0)) || m.timer <= 0.0f) {
                    took = true;
                } else if (pressed(now, mp.last, kButtonJump)) { // pass
                    ++m.turn;
                    startPick(w, m, rng);
                }
            } else {
                m.botDelay -= ctx.dt;
                if (m.botDelay <= 0.0f) {
                    // Bots take the part that lets them build the best design for the next event;
                    // on a tie the dearest, where the discount is worth the most.
                    const f32 budget = mp.budget + t.budget.perRound;
                    auto worth = [&](u8 o) {
                        const Coupon c{m.offers[o], static_cast<u8>(paidParts(mp.design, m.offers[o]))};
                        const BotDesign d = botBuild(s, mp, s.round + 1u, budget, c, t);
                        return (d.trimmed ? 0 : 1000) + d.winRate * 10 +
                               static_cast<i32>(partStats(t, m.offers[o]).cost);
                    };
                    u8 best = firstOpenOffer(m, 0, 1);
                    for (u8 o = 0; o < kMarketOffers; ++o) {
                        if (m.takenBy[o] == kNoPlayer && worth(o) > worth(best)) {
                            best = o;
                        }
                    }
                    m.cursor = best;
                    took = true;
                }
            }
        }
    });
    if (took) {
        takeOffer(w, m, m.cursor, rng);
    }
}

} // namespace nuts_bolts::game
