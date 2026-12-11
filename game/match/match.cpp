#include "match/match.hpp"

#include <algorithm>

#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "parts/part_catalog.hpp"
#include "replay/highlights.hpp"
#include "replay/input_log.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/sandbox_level.hpp"

namespace prosthetic::game {

namespace {

const Tuning& tuningOf(ecs::World& w) {
    return ecs::singleton<MatchSettings>(w).tuning;
}

MatchState& stateOf(ecs::World& w) {
    return ecs::singleton<MatchState>(w);
}

MatchStage& stageOf(ecs::World& w) {
    return ecs::singleton<MatchStage>(w);
}

// The frame seat p plays with this tick.
InputFrame seatFrame(ecs::World& w, const MatchPlayer& mp, const ecs::TickContext& ctx) {
    return mp.human != 0 ? ctx.input(mp.player) : ecs::singleton<MatchFrames>(w).frames[mp.player];
}

template <class Fn>
void forSeats(ecs::World& w, Fn&& fn) {
    w.query<MatchPlayer>().each([&](ecs::Entity, MatchPlayer& mp) { fn(mp); });
}

std::array<InputFrame, kMaxContestants> neutralFrames() {
    return {};
}

std::array<InputFrame, kMaxContestants> playFrames(ecs::World& w, const ecs::TickContext& ctx) {
    std::array<InputFrame, kMaxContestants> frames{};
    forSeats(w, [&](MatchPlayer& mp) { frames[mp.player] = seatFrame(w, mp, ctx); });
    return frames;
}

std::span<const InputFrame> seatsOf(ecs::World& w, const std::array<InputFrame, kMaxContestants>& frames) {
    return std::span<const InputFrame>(frames.data(), ecs::singleton<MatchSettings>(w).players);
}

// ---- Lobby: press jump to join, action 1 to start; empty seats become bots ----

void lobbyEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    const Tuning& t = tuningOf(w);
    s.round = 0;
    s.hash = 0;
    s.results = {};
    // A fresh event order every match.
    Pcg32 rng(s.seed, 0x6f72646572ull);
    std::array<EventId, kEventCount> pool{EventId::Bridge, EventId::Ring, EventId::Heist, EventId::Sumo};
    for (u32 i = kEventCount - 1; i > 0; --i) {
        std::swap(pool[i], pool[rng.nextBelow(i + 1)]);
    }
    std::copy(pool.begin(), pool.begin() + s.rounds, s.order.begin());
    forSeats(w, [&](MatchPlayer& mp) {
        mp.design = Blueprint{};
        mp.budget = t.budget.initial;
        mp.score = 0;
        mp.ready = 0;
        mp.coupon = PartType::Count;
        mp.breaks = 0;
        mp.falls = 0;
        mp.ghostDrops = 0;
        mp.longestAir = 0.0f;
        if (s.botsOnly != 0) {
            mp.joined = 0;
        }
    });
    if (s.botsOnly != 0) {
        s.next = MatchPhase::Build;
    }
}

void lobbyTick(ecs::World& w, const ecs::TickContext& ctx) {
    bool start = false;
    forSeats(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.input(mp.player);
        if (pressed(now, mp.last, kButtonJump)) {
            mp.joined = mp.joined != 0 ? 0 : 1;
        }
        start = start || (mp.joined != 0 && pressed(now, mp.last, actionButton(0)));
    });
    if (start) {
        stateOf(w).next = MatchPhase::Build;
    }
}

void lobbyExit(ecs::World& w) {
    const MatchState& s = stateOf(w);
    std::array<ecs::Entity, kMaxContestants> seats{};
    u32 n = 0;
    w.query<MatchPlayer>().each([&](ecs::Entity e, MatchPlayer& mp) {
        mp.human = mp.joined;
        seats[n++] = e;
    });
    for (u32 i = 0; i < n; ++i) {
        const MatchPlayer& mp = *w.get<MatchPlayer>(seats[i]);
        const bool bot = mp.human == 0;
        if (bot && !w.has<BotBrain>(seats[i])) {
            w.add<BotBrain>(seats[i], makeBot(s.botKind, mp.player, s.seed));
        } else if (!bot && w.has<BotBrain>(seats[i])) {
            w.remove<BotBrain>(seats[i]);
        }
    }
}

// ---- Build: every seat edits its design on the bench; people say ready by driving + up ----

void buildEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    if (MatchSettings& settings = ecs::singleton<MatchSettings>(w); settings.pending.has_value()) {
        settings.tuning = *settings.pending;
        settings.pending.reset();
    }
    const Tuning& t = tuningOf(w);
    s.timer = s.round == 0 ? t.durations.build : t.durations.rebuild;
    auto bench = std::make_unique<BuildBench>(t, ecs::singleton<MatchSettings>(w).players);
    forSeats(w, [&](MatchPlayer& mp) {
        if (s.round > 0) {
            mp.budget += t.budget.perRound;
        }
        const Coupon coupon{mp.coupon, static_cast<u8>(paidParts(mp.design, mp.coupon))};
        if (mp.human == 0) {
            // Bots rebuild their starter design whenever they can afford it.
            const Blueprint starter = starterBlueprint(mp.player + s.round);
            if (totalCost(starter, t) - couponDiscount(starter, t, coupon) <= mp.budget) {
                mp.design = starter;
            }
        }
        mp.ready = mp.human == 0 ? 1 : 0;
        bench->setDesign(mp.player, mp.design, BenchMode::Edit);
        BenchPlayer& bp = *bench->world.get<BenchPlayer>(bench->playerEntity(mp.player));
        bp.budget = mp.budget;
        bp.coupon = coupon;
    });
    stageOf(w).bench = std::move(bench);
}

void buildTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    BuildBench& bench = *stageOf(w).bench;
    std::array<InputFrame, kMaxContestants> frames{};
    bool allReady = true;
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.human == 0) {
            return;
        }
        const InputFrame now = ctx.input(mp.player);
        frames[mp.player] = now;
        const BenchPlayer& bp = *bench.world.get<BenchPlayer>(bench.playerEntity(mp.player));
        // Up while test-driving: ready (or not). Up in edit mode picks the part type instead.
        const bool up = now.moveY >= 64 && mp.last.moveY < 64;
        if (up && bp.mode == BenchMode::Drive) {
            mp.ready = mp.ready != 0 ? 0 : 1;
        }
        allReady = allReady && mp.ready != 0;
    });
    bench.step(seatsOf(w, frames));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f || allReady) {
        s.next = MatchPhase::Countdown;
    }
}

void buildExit(ecs::World& w) {
    BuildBench& bench = *stageOf(w).bench;
    const Tuning& t = tuningOf(w);
    forSeats(w, [&](MatchPlayer& mp) {
        const BenchPlayer& bp = *bench.world.get<BenchPlayer>(bench.playerEntity(mp.player));
        mp.design = bp.design;
        // A used coupon becomes budget, so later builds can count the part at full price.
        mp.budget += couponDiscount(mp.design, t, bp.coupon);
        mp.coupon = PartType::Count;
    });
    stageOf(w).bench.reset();
}

// ---- Countdown / Play / Outro: one event arena ----

void countdownEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    EventSetup setup;
    setup.id = s.order[s.round];
    setup.players = ecs::singleton<MatchSettings>(w).players;
    setup.seed = s.seed * 1000u + s.round;
    Pcg32 roll(setup.seed, 0x6d7574ull);
    if (roll.nextFloat01() < tuningOf(w).mutators.chance) {
        setup.mutator = static_cast<Mutator>(1u + roll.nextBelow(kMutatorCount - 1u)); // any but None
    }
    forSeats(w, [&](MatchPlayer& mp) { setup.designs[mp.player] = mp.design; });
    stageOf(w).arena = createEventArena(tuningOf(w), setup);
    attachInputLog(*stageOf(w).arena, setup, tuningOf(w), eventTickBudget(tuningOf(w)));
    attachSnapshots(*stageOf(w).arena, tuningOf(w));
    attachHighlights(*stageOf(w).arena);
    s.timer = tuningOf(w).durations.countdown;
}

void countdownTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    stageOf(w).arena->step(seatsOf(w, neutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.next = MatchPhase::Play;
    }
}

void playEnter(ecs::World& w) {
    startEvent(*stageOf(w).arena);
    stateOf(w).timer = tuningOf(w).durations.event;
}

// Copies this tick's announceable arena events into the feed.
void announce(ecs::World& w, ecs::World& arena) {
    MatchFeed& feed = ecs::singleton<MatchFeed>(w);
    const EventId id = eventClock(arena).id;
    const bool ring = id == EventId::Ring || id == EventId::Sumo;
    for (const GameEvent& e : ecs::singleton<GameEvents>(arena).events) {
        if (e.type == GameEventType::Break || e.type == GameEventType::GhostDrop) {
            forSeats(w, [&](MatchPlayer& mp) {
                if (mp.player == e.player && eventLive(eventClock(arena))) {
                    u16& count = e.type == GameEventType::Break ? mp.breaks : mp.ghostDrops;
                    ++count;
                }
            });
        }
        bool keep = false;
        switch (e.type) {
        case GameEventType::Finish:
        case GameEventType::Eliminated:
        case GameEventType::Goal:
        case GameEventType::OwnGoal:
            keep = true;
            break;
        case GameEventType::Fall:
            keep = ring || e.other != kNoPlayer; // a plain fall only matters where lives count
            break;
        default:
            break;
        }
        if (keep) {
            ++feed.serial;
            feed.items[feed.serial % feed.items.size()] =
                Announcement{e.type, e.player, e.other, feed.serial};
        }
    }
}

void playTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    Arena& arena = *stageOf(w).arena;
    arena.step(seatsOf(w, playFrames(w, ctx)));
    announce(w, arena.world);
    // The simulation decides when the event ends (so replays end on the same tick); the match
    // only shows the time left and moves on.
    const EventClock& clock = eventClock(arena.world);
    s.timer = eventTimeLimit(ecs::singleton<ActiveTuning>(arena.world).value, clock) - clock.time;
    if (eventEnded(arena)) {
        s.next = MatchPhase::Outro;
    }
}

void outroEnter(ecs::World& w) {
    stateOf(w).timer = tuningOf(w).durations.outro;
}

void outroTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    stageOf(w).arena->step(seatsOf(w, neutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.next = MatchPhase::Highlights;
    }
}

// ---- Highlights: four clips from the snapshot ring, three rounds of votes ----

bool canVoteFor(const VoteState& v, u8 voter, u8 clip) {
    return clip < v.pick.count && v.pick.clips[clip].player != voter;
}

// Next clip index in direction dir (+1/-1) the voter may vote for, starting after from.
u8 stepCursor(const VoteState& v, u8 voter, u8 from, int dir) {
    for (u32 i = 1; i <= v.pick.count; ++i) {
        const u8 c = static_cast<u8>(
            (static_cast<int>(from) + dir * static_cast<int>(i) + static_cast<int>(v.pick.count) * 2) %
            static_cast<int>(v.pick.count));
        if (canVoteFor(v, voter, c)) {
            return c;
        }
    }
    return kAbstain;
}

void startCategory(ecs::World& w, VoteState& v, u8 category) {
    const f32 perCategory = tuningOf(w).durations.vote / static_cast<f32>(kVoteCategories);
    v.category = category;
    v.categoryTime = 0.0f;
    if (category == kVoteCategories) {
        v.timer = tuningOf(w).durations.voteReveal;
        return;
    }
    v.timer = perCategory;
    forSeats(w, [&](MatchPlayer& mp) {
        const u8 p = mp.player;
        v.cursor[p] = stepCursor(v, p, static_cast<u8>(v.pick.count - 1), +1);
        v.cast[p][category] = v.cursor[p] == kAbstain ? kAbstain : kNoVote;
        v.botDelay[p] = perCategory * (0.25f + 0.5f * v.rng.nextFloat01());
    });
}

void highlightsEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    Arena& arena = *stageOf(w).arena;
    VoteState& v = ecs::singleton<VoteState>(w);
    v = VoteState{};
    v.rng = Pcg32(s.seed * 1000u + s.round, 11);
    v.pick = pickClips(ecs::singleton<HighlightLog>(arena.world), ecs::singleton<SnapshotRing>(arena.world),
                       tuningOf(w));
    if (v.pick.count < 2) {
        s.next = MatchPhase::Results; // nothing to compare: no vote
        return;
    }
    startCategory(w, v, 0);
}

void highlightsTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    VoteState& v = ecs::singleton<VoteState>(w);
    v.time += ctx.dt;
    v.timer -= ctx.dt;
    v.categoryTime += ctx.dt;
    if (v.category == kVoteCategories) {
        if (v.timer <= 0.0f) {
            s.next = MatchPhase::Results;
        }
        return;
    }
    bool allCast = true;
    forSeats(w, [&](MatchPlayer& mp) {
        const u8 p = mp.player;
        u8& vote = v.cast[p][v.category];
        const InputFrame now = mp.human != 0 ? ctx.input(p) : InputFrame{};
        if (vote == kNoVote) {
            if (mp.human != 0) {
                const bool right = now.moveX >= 64 && mp.last.moveX < 64;
                const bool left = now.moveX <= -64 && mp.last.moveX > -64;
                if (right || left) {
                    v.cursor[p] = stepCursor(v, p, v.cursor[p], right ? +1 : -1);
                }
                if (pressed(now, mp.last, actionButton(0))) {
                    vote = v.cursor[p];
                }
            } else if (v.categoryTime >= v.botDelay[p]) {
                const u8 pickAt = static_cast<u8>(v.rng.nextBelow(v.pick.count));
                v.cursor[p] = canVoteFor(v, p, pickAt) ? pickAt : stepCursor(v, p, pickAt, +1);
                vote = v.cursor[p];
            }
        }
        allCast = allCast && vote != kNoVote;
    });
    if (!allCast && v.timer > 0.0f) {
        return;
    }
    forSeats(w, [&](MatchPlayer& mp) {
        u8& vote = v.cast[mp.player][v.category];
        if (vote == kNoVote) {
            vote = kAbstain; // time is up
        }
        if (vote < kMaxClips) {
            ++v.tally[vote][v.category];
        }
    });
    startCategory(w, v, static_cast<u8>(v.category + 1));
}

void highlightsExit(ecs::World& w) {
    MatchState& s = stateOf(w);
    const VoteState& v = ecs::singleton<VoteState>(w);
    RoundResult& r = s.results[s.round];
    r.votes = {};
    if (v.pick.count < 2) {
        return;
    }
    for (u32 c = 0; c < v.pick.count; ++c) {
        for (u32 k = 0; k < kVoteCategories; ++k) {
            r.votes[v.pick.clips[c].player] =
                static_cast<u16>(r.votes[v.pick.clips[c].player] + v.tally[c][k]);
        }
    }
    const f32 points = tuningOf(w).votePoints;
    forSeats(w, [&](MatchPlayer& mp) {
        mp.score =
            static_cast<u16>(mp.score + static_cast<u16>(static_cast<f32>(r.votes[mp.player]) * points));
    });
}

// ---- Results: rank, score, carry damage over ----

void resultsEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    const Tuning& t = tuningOf(w);
    Arena& arena = *stageOf(w).arena;
    RoundResult& r = s.results[s.round];
    r.id = s.order[s.round];
    r.ranking = rankEvent(arena);
    const bool multi = r.ranking.count > 1;
    const EventRules& rules = eventRules(r.id);
    for (u32 i = 0; i < r.ranking.count; ++i) {
        const u32 place = r.ranking.place[i];
        r.gains[r.ranking.order[i]] =
            multi && place < t.placementPoints.size() ? static_cast<u16>(t.placementPoints[place]) : 0;
    }
    forSeats(w, [&](MatchPlayer& mp) {
        mp.score = static_cast<u16>(mp.score + r.gains[mp.player]);
        if (const Contestant* c = findContestant(arena.world, mp.player)) {
            mp.falls = static_cast<u16>(mp.falls + c->falls);
            mp.design = c->design; // what is left of the rig is what the next build starts from
            rules.describe(*c, r.detail[mp.player].data(), r.detail[mp.player].size());
        }
    });
    for (const HighlightCandidate& c : ecs::singleton<HighlightLog>(arena.world).items) {
        if (c.kind == HighlightKind::Airtime) {
            forSeats(w, [&](MatchPlayer& mp) {
                if (mp.player == c.player) {
                    mp.longestAir = std::max(mp.longestAir, c.value);
                }
            });
        }
    }
    Fnv1a64 h;
    h.value(s.hash);
    h.value(arena.stateHash());
    s.hash = h.digest();
    stageOf(w).logs[s.round] = std::make_unique<InputLog>(std::move(ecs::singleton<InputLog>(arena.world)));
    s.timer = kResultsSeconds;
}

void resultsTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.next = s.round + 1u < s.rounds ? MatchPhase::Market : MatchPhase::Awards;
    }
}

void resultsExit(ecs::World& w) {
    stageOf(w).arena.reset();
    ++stateOf(w).round;
}

// ---- Market: three discounted parts, trailing players pick first ----

MarketState& marketOf(ecs::World& w) {
    return ecs::singleton<MarketState>(w);
}

MatchPlayer* seat(ecs::World& w, u8 player) {
    MatchPlayer* found = nullptr;
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.player == player) {
            found = &mp;
        }
    });
    return found;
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
    m.timer = tuningOf(w).market.pickSeconds;
    m.botDelay = 0.6f + rng.nextFloat01();
}

void takeOffer(ecs::World& w, MarketState& m, u8 offer, Pcg32& rng) {
    const u8 picker = m.order[m.turn];
    m.takenBy[offer] = picker;
    if (MatchPlayer* mp = seat(w, picker)) {
        mp->coupon = m.offers[offer];
    }
    ++m.turn;
    startPick(w, m, rng);
}

void marketEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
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
    m.order = marketOrder(scores, ecs::singleton<MatchSettings>(w).players);
    startPick(w, m, rng);
}

void marketTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    MarketState& m = marketOf(w);
    const Tuning& t = tuningOf(w);
    const u32 players = ecs::singleton<MatchSettings>(w).players;
    Pcg32 rng(s.seed * 1000u + s.round + ctx.tick, 0x6d6b75ull);
    m.timer -= ctx.dt;
    if (m.turn >= players) {
        if (m.timer <= 0.0f) {
            s.next = MatchPhase::Build;
        }
        return;
    }
    const u8 picker = m.order[m.turn];
    bool took = false;
    forSeats(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.input(mp.player);
        if (!took && mp.player == picker) {
            if (mp.human != 0) {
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
                    // Bots take the dearest part on offer: the discount is worth the most there.
                    u8 best = firstOpenOffer(m, 0, 1);
                    for (u8 o = 0; o < kMarketOffers; ++o) {
                        if (m.takenBy[o] == kNoPlayer &&
                            partStats(t, m.offers[o]).cost > partStats(t, m.offers[best]).cost) {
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

// ---- Awards: titles revealed one by one, points added when they have all been seen ----

void awardsEnter(ecs::World& w) {
    const MatchState& s = stateOf(w);
    std::array<AwardStats, kMaxContestants> stats{};
    std::array<u16, kMaxContestants> scores{};
    forSeats(w, [&](MatchPlayer& mp) {
        AwardStats& a = stats[mp.player];
        a.breaks = mp.breaks;
        a.falls = mp.falls;
        a.ghostDrops = mp.ghostDrops;
        a.longestAir = mp.longestAir;
        scores[mp.player] = mp.score;
    });
    // Awards come after the last event, so every round has been played (the round counter
    // stays on the last one).
    for (u32 r = 0; r < s.rounds && r < kMaxRounds; ++r) {
        const RoundResult& res = s.results[r];
        for (u32 p = 0; p < kMaxContestants; ++p) {
            stats[p].votes = static_cast<u16>(stats[p].votes + res.votes[p]);
        }
        for (u32 i = 0; i < res.ranking.count && res.ranking.count > 1; ++i) {
            if (res.ranking.place[i] == 0) { // a shared first place is a win for each
                ++stats[res.ranking.order[i]].wins;
            }
        }
    }
    AwardState& a = ecs::singleton<AwardState>(w);
    a = computeAwards(stats, scores, ecs::singleton<MatchSettings>(w).players);
    a.timer = static_cast<f32>(a.count) * kAwardRevealSeconds + kAwardHoldSeconds;
    if (a.count == 0) {
        stateOf(w).next = MatchPhase::Final;
    }
}

void awardsTick(ecs::World& w, const ecs::TickContext& ctx) {
    AwardState& a = ecs::singleton<AwardState>(w);
    a.time += ctx.dt;
    a.timer -= ctx.dt;
    if (a.timer <= 0.0f) {
        stateOf(w).next = MatchPhase::Final;
    }
}

void awardsExit(ecs::World& w) {
    const AwardState& a = ecs::singleton<AwardState>(w);
    const f32 points = tuningOf(w).awardPoints;
    for (u32 i = 0; i < a.count; ++i) {
        if (MatchPlayer* mp = seat(w, a.awards[i].player)) {
            mp->score = static_cast<u16>(mp->score + static_cast<u16>(points));
        }
    }
}

// ---- Final standings ----

void finalEnter(ecs::World& w) {
    stateOf(w).timer = kFinalSeconds;
}

void finalTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    bool leave = false;
    forSeats(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.input(mp.player);
        leave = leave || (mp.human != 0 && pressed(now, mp.last, actionButton(0)));
    });
    s.timer -= ctx.dt;
    const bool anyHuman = s.botsOnly == 0;
    if (leave || (s.timer <= 0.0f && (anyHuman || s.loop != 0))) {
        s.next = MatchPhase::Lobby;
        if (s.botsOnly != 0) {
            ++s.seed; // a different match next time round
        }
    }
}

void noExit(ecs::World&) {}

struct PhaseRow {
    const char* name;
    void (*enter)(ecs::World&);
    void (*tick)(ecs::World&, const ecs::TickContext&);
    void (*exit)(ecs::World&);
};

constexpr std::array<PhaseRow, static_cast<u32>(MatchPhase::Count)> kPhases{{
    {"LOBBY", &lobbyEnter, &lobbyTick, &lobbyExit},
    {"BUILD", &buildEnter, &buildTick, &buildExit},
    {"COUNTDOWN", &countdownEnter, &countdownTick, &noExit},
    {"PLAY", &playEnter, &playTick, &noExit},
    {"OUTRO", &outroEnter, &outroTick, &noExit},
    {"HIGHLIGHTS", &highlightsEnter, &highlightsTick, &highlightsExit},
    {"RESULTS", &resultsEnter, &resultsTick, &resultsExit},
    {"MARKET", &marketEnter, &marketTick, &noExit},
    {"AWARDS", &awardsEnter, &awardsTick, &awardsExit},
    {"FINAL", &finalEnter, &finalTick, &noExit},
}};

const PhaseRow& rowOf(MatchPhase p) {
    return kPhases[static_cast<u32>(p)];
}

} // namespace

std::array<u8, kMaxContestants> marketOrder(const std::array<u16, kMaxContestants>& scores, u32 players) {
    std::array<u8, kMaxContestants> order{0, 1, 2, 3};
    const u32 n = std::min(players, kMaxContestants);
    std::stable_sort(order.begin(), order.begin() + n, [&](u8 a, u8 b) { return scores[a] < scores[b]; });
    return order;
}

AwardState computeAwards(const std::array<AwardStats, kMaxContestants>& stats,
                         const std::array<u16, kMaxContestants>& scores, u32 players) {
    AwardState out;
    const u32 n = std::min(players, kMaxContestants);
    for (u32 k = 0; k < kAwardKinds; ++k) {
        const AwardKind kind = static_cast<AwardKind>(k);
        u8 best = kNoPlayer;
        f32 bestValue = 0.0f;
        for (u32 p = 0; p < n; ++p) {
            const AwardStats& a = stats[p];
            f32 v = 0.0f;
            switch (kind) {
            case AwardKind::MostBroken:
                v = a.breaks;
                break;
            case AwardKind::FrequentFlyer:
                v = a.longestAir;
                break;
            case AwardKind::BestSupporting:
                v = a.wins == 0 ? a.votes : 0.0f;
                break;
            case AwardKind::Poltergeist:
                v = a.ghostDrops;
                break;
            case AwardKind::Daredevil:
                v = a.falls;
                break;
            case AwardKind::Count:
                break;
            }
            const bool better = v > bestValue ||
                                (v == bestValue && v > 0.0f && best != kNoPlayer && scores[p] < scores[best]);
            if (v > 0.0f && better) {
                best = static_cast<u8>(p);
                bestValue = v;
            }
        }
        if (best != kNoPlayer) {
            out.awards[out.count++] = Award{kind, best, bestValue};
        }
    }
    return out;
}

const char* phaseName(MatchPhase phase) {
    return rowOf(phase).name;
}

void botFramesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchFrames& out = ecs::singleton<MatchFrames>(w);
    out.frames = {};
    Arena* arena = stageOf(w).arena.get();
    if (arena == nullptr || stateOf(w).phase != MatchPhase::Play) {
        return;
    }
    w.query<MatchPlayer, BotBrain>().each([&](ecs::Entity, const MatchPlayer& mp, BotBrain& brain) {
        out.frames[mp.player] = botThink(arena->world, brain, ctx.dt);
    });
}

void matchFlowSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    rowOf(s.phase).tick(w, ctx);
    // Enter may ask for another change at once (the bots-only lobby goes straight to Build).
    for (u32 guard = 0; s.next != s.phase && guard < static_cast<u32>(MatchPhase::Count); ++guard) {
        rowOf(s.phase).exit(w);
        s.phase = s.next;
        rowOf(s.phase).enter(w);
    }
    // Edges (a press, a stick flick) are against the input of the tick before, whatever the
    // phase: a button held through a phase change is not a press in the next phase.
    forSeats(w, [&](MatchPlayer& mp) { mp.last = ctx.input(mp.player); });
}

MatchFlow::MatchFlow(const Tuning& tuning, const MatchOptions& options)
    : players_(std::min(options.players, kMaxContestants)) {
    world.registerComponent<MatchPlayer>("MatchPlayer");
    world.registerComponent<BotBrain>("BotBrain");
    world.registerComponent<MatchState>("MatchState");
    world.registerComponent<MatchStage>("MatchStage");
    world.registerComponent<MatchSettings>("MatchSettings");
    world.registerComponent<MatchFrames>("MatchFrames");
    world.registerComponent<MatchFeed>("MatchFeed");
    world.registerComponent<VoteState>("VoteState");
    world.registerComponent<MarketState>("MarketState");
    world.registerComponent<AwardState>("AwardState");
    world.spawnWith(MarketState{});
    world.spawnWith(AwardState{});
    world.spawnWith(MatchFeed{});
    world.spawnWith(VoteState{});
    world.spawnWith(MatchSettings{tuning, players_, std::nullopt});
    world.spawnWith(MatchFrames{});
    world.spawnWith(MatchStage{});
    MatchState s{};
    s.phase = MatchPhase::Lobby;
    s.next = MatchPhase::Lobby;
    s.rounds = static_cast<u8>(std::clamp(options.rounds, 1u, kMaxRounds));
    s.loop = options.loop ? 1 : 0;
    s.botsOnly = options.botsOnly ? 1 : 0;
    s.botKind = options.bots;
    s.seed = options.seed;
    world.spawnWith(std::move(s));
    for (u32 p = 0; p < players_; ++p) {
        MatchPlayer mp{};
        mp.player = static_cast<u8>(p);
        seats_[p] = world.spawnWith(std::move(mp));
    }
    scheduler.add(MatchFlowPhase::Think, "botFrames", &botFramesSystem);
    scheduler.add(MatchFlowPhase::Flow, "matchFlow", &matchFlowSystem);
    lobbyEnter(world);
    if (stateOf(world).next != MatchPhase::Lobby) { // bots only: straight to the first build
        lobbyExit(world);
        stateOf(world).phase = stateOf(world).next;
        rowOf(stateOf(world).phase).enter(world);
    }
}

void MatchFlow::step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / tuningOf(world).physics.tickHz;
    scheduler.tick(world, ecs::TickContext{tick++, dt, inputs});
}

void MatchFlow::retune(const Tuning& tuning) {
    ecs::singleton<MatchSettings>(world).pending = tuning;
}

MatchState& MatchFlow::state() {
    return stateOf(world);
}

MatchStage& MatchFlow::stage() {
    return stageOf(world);
}

MatchPlayer& MatchFlow::player(u32 seat) {
    return *world.get<MatchPlayer>(seats_[seat % kMaxContestants]);
}

std::array<u8, kMaxContestants> MatchFlow::standings() {
    std::array<u8, kMaxContestants> order{0, 1, 2, 3};
    std::stable_sort(order.begin(), order.begin() + players_,
                     [&](u8 a, u8 b) { return player(a).score > player(b).score; });
    return order;
}

MatchSummary runHeadlessMatch(const Tuning& tuning, u64 seed, BotKind bots) {
    MatchOptions options;
    options.seed = seed;
    options.botsOnly = true;
    options.bots = bots;
    MatchFlow match(tuning, options);
    constexpr u64 kTickLimit = 60ull * 60ull * 30ull; // a match that runs 30 minutes is stuck
    while (match.state().phase != MatchPhase::Final && match.tick < kTickLimit) {
        match.step({});
    }
    MatchSummary out;
    for (u32 p = 0; p < match.players(); ++p) {
        out.scores[p] = match.player(p).score;
    }
    out.order = match.state().order;
    out.rounds = match.state().round;
    out.hash = match.state().hash;
    out.ticks = match.tick;
    out.logs = std::move(match.stage().logs);
    out.awards = ecs::singleton<AwardState>(match.world).count;
    std::array<u16, kMaxContestants> running{};
    for (u32 r = 0; r < out.rounds; ++r) {
        const RoundResult& res = match.state().results[r];
        for (u32 p = 0; p < kMaxContestants; ++p) {
            out.votes += res.votes[p];
            out.placed += res.gains[p];
            running[p] =
                static_cast<u16>(running[p] + res.gains[p] +
                                 static_cast<u16>(static_cast<f32>(res.votes[p]) * tuning.votePoints));
        }
        out.scoreAfter[r] = running;
    }
    return out;
}

} // namespace prosthetic::game
