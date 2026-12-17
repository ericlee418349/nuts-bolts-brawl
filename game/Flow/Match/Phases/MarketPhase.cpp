#include "Match/Phases/MatchPhases.hpp"

#include <algorithm>
#include <array>

#include "Blueprint/Blueprint.hpp"
#include "Bot/BotDesign.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/BotSeats.hpp"
#include "Match/Market.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchRequests.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 BOT_PICK_SECONDS = 0.3f; // a bot picks after this long, up to twice it

MarketState& GetMarketState(ecs::World& w) {
    return ecs::GetSingleton<MarketState>(w);
}

u8 FindOpenOffer(const MarketState& m, u8 from, int dir) {
    for (u32 i = 0; i < MARKET_OFFERS; ++i) {
        const u32 step = dir > 0 ? i : MARKET_OFFERS - i;
        const u8 o = static_cast<u8>((from + step) % MARKET_OFFERS);
        if (m.takenBy[o] == NO_PLAYER) {
            return o;
        }
    }
    return 0;
}

bool HasOffersLeft(const MarketState& m) {
    return std::any_of(m.takenBy.begin(), m.takenBy.end(), [](u8 p) { return p == NO_PLAYER; });
}

void StartPick(ecs::World& w, MarketState& m, Pcg32& rng) {
    const u32 players = ecs::GetSingleton<MatchSettings>(w).playerCount;
    if (m.turnIndex >= players || !HasOffersLeft(m)) {
        m.turnIndex = static_cast<u8>(players);
        m.timer = MARKET_CLOSE_SECONDS;
        return;
    }
    m.cursorIndex = FindOpenOffer(m, 0, 1);
    m.timer = GetMatchTuning(w).market.pickSeconds;
    m.botDelay = BOT_PICK_SECONDS + BOT_PICK_SECONDS * rng.NextFloat01();
}

void TakeOffer(ecs::World& w, MarketState& m, u8 offer, Pcg32& rng) {
    const u8 picker = m.order[m.turnIndex];
    m.takenBy[offer] = picker;
    if (MatchPlayer* mp = FindPlayer(w, picker)) {
        mp->coupon = m.offers[offer];
    }
    ++m.turnIndex;
    StartPick(w, m, rng);
}

} // namespace

void EnterMarket(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    MarketState& m = GetMarketState(w);
    m = MarketState{};
    Pcg32 rng(s.seed * 1000u + s.round, 0x6d6b74ull);
    std::array<PartType, PART_TYPE_COUNT> pool{};
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        pool[i] = static_cast<PartType>(i);
    }
    for (u32 i = 0; i < MARKET_OFFERS; ++i) {
        std::swap(pool[i], pool[i + rng.NextBelow(PART_TYPE_COUNT - i)]);
        m.offers[i] = pool[i];
    }
    m.takenBy.fill(NO_PLAYER);
    std::array<u16, MAX_CONTESTANTS> scores{};
    ForEachSeat(w, [&](MatchPlayer& mp) { scores[mp.player] = mp.score; });
    m.order =
        ComputeMarketOrder(scores, ecs::GetSingleton<MatchSettings>(w).playerCount, GetMatchState(w).round);
    StartPick(w, m, rng);
}

void TickMarket(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    MarketState& m = GetMarketState(w);
    const Tuning& t = GetMatchTuning(w);
    const u32 players = ecs::GetSingleton<MatchSettings>(w).playerCount;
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
    ForEachSeat(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.GetInput(mp.player);
        if (!hasTaken && mp.player == picker) {
            if (mp.isHuman != 0) {
                // Clicks first, in order: the first that means something counts.
                for (const MatchRequest& request : GetRequests(w)) {
                    if (request.type == MatchRequestType::Buy && request.arg < MARKET_OFFERS &&
                        m.takenBy[request.arg] == NO_PLAYER) {
                        m.cursorIndex = request.arg;
                        hasTaken = true;
                        return;
                    }
                    if (request.type == MatchRequestType::Pass) {
                        ++m.turnIndex;
                        StartPick(w, m, rng);
                        return;
                    }
                }
                if (now.moveX >= 64 && mp.lastFrame.moveX < 64) {
                    m.cursorIndex = FindOpenOffer(m, static_cast<u8>(m.cursorIndex + 1), 1);
                } else if (now.moveX <= -64 && mp.lastFrame.moveX > -64) {
                    m.cursorIndex = FindOpenOffer(m, static_cast<u8>(m.cursorIndex + MARKET_OFFERS - 1), -1);
                }
                if (IsJustPressed(now, mp.lastFrame, GetActionButton(0)) || m.timer <= 0.0f) {
                    hasTaken = true;
                } else if (IsJustPressed(now, mp.lastFrame, ButtonJump)) { // pass
                    ++m.turnIndex;
                    StartPick(w, m, rng);
                }
            } else {
                m.botDelay -= ctx.dt;
                if (m.botDelay <= 0.0f) {
                    // Bots take the part that lets them build the best design for the next contest;
                    // on a tie the dearest, where the discount is worth the most.
                    const f32 budget = mp.budget + t.budget.perRound;
                    auto worth = [&](u8 o) {
                        const Coupon c{m.offers[o], static_cast<u8>(CountPaidParts(mp.design, m.offers[o]))};
                        const BotDesign d = CreateSeatBotDesign(s, mp, s.round + 1u, budget, c, t);
                        return (d.isTrimmed ? 0 : 1000) + d.winRate * 10 +
                               static_cast<i32>(GetPartStats(t, m.offers[o]).cost);
                    };
                    u8 best = FindOpenOffer(m, 0, 1);
                    for (u8 o = 0; o < MARKET_OFFERS; ++o) {
                        if (m.takenBy[o] == NO_PLAYER && worth(o) > worth(best)) {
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
        TakeOffer(w, m, m.cursorIndex, rng);
    }
}

} // namespace nuts_bolts::game
