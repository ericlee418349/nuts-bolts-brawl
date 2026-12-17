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

MarketState& getMarketState(ecs::World& w) {
    return ecs::getSingleton<MarketState>(w);
}

u8 findOpenOffer(const MarketState& m, u8 from, int dir) {
    for (u32 i = 0; i < kMarketOffers; ++i) {
        const u32 step = dir > 0 ? i : kMarketOffers - i;
        const u8 o = static_cast<u8>((from + step) % kMarketOffers);
        if (m.takenBy[o] == kNoPlayer) {
            return o;
        }
    }
    return 0;
}

bool hasOffersLeft(const MarketState& m) {
    return std::any_of(m.takenBy.begin(), m.takenBy.end(), [](u8 p) { return p == kNoPlayer; });
}

void startPick(ecs::World& w, MarketState& m, Pcg32& rng) {
    const u32 players = ecs::getSingleton<MatchSettings>(w).playerCount;
    if (m.turnIndex >= players || !hasOffersLeft(m)) {
        m.turnIndex = static_cast<u8>(players);
        m.timer = kMarketCloseSeconds;
        return;
    }
    m.cursorIndex = findOpenOffer(m, 0, 1);
    m.timer = getMatchTuning(w).market.pickSeconds;
    m.botDelay = kBotPickSeconds + kBotPickSeconds * rng.nextFloat01();
}

void takeOffer(ecs::World& w, MarketState& m, u8 offer, Pcg32& rng) {
    const u8 picker = m.order[m.turnIndex];
    m.takenBy[offer] = picker;
    if (MatchPlayer* mp = findPlayer(w, picker)) {
        mp->coupon = m.offers[offer];
    }
    ++m.turnIndex;
    startPick(w, m, rng);
}

} // namespace

void enterMarket(ecs::World& w) {
    MatchState& s = getMatchState(w);
    MarketState& m = getMarketState(w);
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
    forEachSeat(w, [&](MatchPlayer& mp) { scores[mp.player] = mp.score; });
    m.order =
        computeMarketOrder(scores, ecs::getSingleton<MatchSettings>(w).playerCount, getMatchState(w).round);
    startPick(w, m, rng);
}

void tickMarket(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    MarketState& m = getMarketState(w);
    const Tuning& t = getMatchTuning(w);
    const u32 players = ecs::getSingleton<MatchSettings>(w).playerCount;
    Pcg32 rng(s.seed * 1000u + s.round + ctx.tick, 0x6d6b75ull);
    m.timer -= ctx.dt;
    if (m.turnIndex >= players) {
        if (m.timer <= 0.0f) {
            s.nextPhase = MatchPhase::Brief;
        }
        return;
    }
    const u8 picker = m.order[m.turnIndex];
    bool hasTaken = false;
    forEachSeat(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.getInput(mp.player);
        if (!hasTaken && mp.player == picker) {
            if (mp.isHuman != 0) {
                // Clicks first, in order: the first that means something counts.
                for (const MatchCommand& c : getCommands(w)) {
                    if (c.type == MatchCommandType::Buy && c.arg < kMarketOffers &&
                        m.takenBy[c.arg] == kNoPlayer) {
                        m.cursorIndex = c.arg;
                        hasTaken = true;
                        return;
                    }
                    if (c.type == MatchCommandType::Pass) {
                        ++m.turnIndex;
                        startPick(w, m, rng);
                        return;
                    }
                }
                if (now.moveX >= 64 && mp.lastFrame.moveX < 64) {
                    m.cursorIndex = findOpenOffer(m, static_cast<u8>(m.cursorIndex + 1), 1);
                } else if (now.moveX <= -64 && mp.lastFrame.moveX > -64) {
                    m.cursorIndex = findOpenOffer(m, static_cast<u8>(m.cursorIndex + kMarketOffers - 1), -1);
                }
                if (isJustPressed(now, mp.lastFrame, getActionButton(0)) || m.timer <= 0.0f) {
                    hasTaken = true;
                } else if (isJustPressed(now, mp.lastFrame, kButtonJump)) { // pass
                    ++m.turnIndex;
                    startPick(w, m, rng);
                }
            } else {
                m.botDelay -= ctx.dt;
                if (m.botDelay <= 0.0f) {
                    // Bots take the part that lets them build the best design for the next contest;
                    // on a tie the dearest, where the discount is worth the most.
                    const f32 budget = mp.budget + t.budget.perRound;
                    auto worth = [&](u8 o) {
                        const Coupon c{m.offers[o], static_cast<u8>(countPaidParts(mp.design, m.offers[o]))};
                        const BotDesign d = createSeatBotDesign(s, mp, s.round + 1u, budget, c, t);
                        return (d.isTrimmed ? 0 : 1000) + d.winRate * 10 +
                               static_cast<i32>(getPartStats(t, m.offers[o]).cost);
                    };
                    u8 best = findOpenOffer(m, 0, 1);
                    for (u8 o = 0; o < kMarketOffers; ++o) {
                        if (m.takenBy[o] == kNoPlayer && worth(o) > worth(best)) {
                            best = o;
                        }
                    }
                    m.cursorIndex = best;
                    hasTaken = true;
                }
            }
        }
    });
    if (hasTaken) {
        takeOffer(w, m, m.cursorIndex, rng);
    }
}

} // namespace nuts_bolts::game
