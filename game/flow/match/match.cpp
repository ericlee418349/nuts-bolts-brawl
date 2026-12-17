#include "match/match.hpp"

#include <algorithm>

#include "arena/event_arena.hpp"
#include "arena/replay_arena.hpp"
#include "blueprint/archetypes.hpp"
#include "bot/bot_design.hpp"
#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "replay/input_log.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/sandbox_level.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kBotPickSeconds = 0.3f; // a bot picks after this long, up to twice it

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

MatchPlayer* seat(ecs::World& w, u8 player) {
    MatchPlayer* found = nullptr;
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.player == player) {
            found = &mp;
        }
    });
    return found;
}

// The commands queued for this tick, from the person's screen.
std::span<const MatchCommand> commandsOf(ecs::World& w) {
    const MatchCommands& c = ecs::singleton<MatchCommands>(w);
    return std::span<const MatchCommand>(c.items.data(), c.count);
}

// The person whose turn it is at the screen (brief, build), or nullptr in a bots-only match.
MatchPlayer* humanSeat(ecs::World& w) {
    MatchPlayer* mp = seat(w, stateOf(w).screen);
    return mp != nullptr && mp->human != 0 ? mp : nullptr;
}

// A bit per seat a person plays.
u8 peopleMask(ecs::World& w) {
    u8 mask = 0;
    forSeats(w,
             [&](MatchPlayer& mp) { mask = static_cast<u8>(mask | (mp.human != 0 ? 1u << mp.player : 0u)); });
    return mask;
}

// The next person's seat after `after` (wrapping) that is not ready, or kNoPlayer.
u8 nextPerson(ecs::World& w, u8 after, bool skipReady) {
    const u32 n = ecs::singleton<MatchSettings>(w).players;
    for (u32 k = 1; k <= n; ++k) {
        const MatchPlayer* mp = seat(w, static_cast<u8>((after + k) % n));
        if (mp != nullptr && mp->human != 0 && !(skipReady && mp->ready != 0)) {
            return mp->player;
        }
    }
    return kNoPlayer;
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

// ---- Lobby: resets the match; the player takes seat 0 and bots the others ----

void lobbyEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    const Tuning& t = tuningOf(w);
    s.round = 0;
    s.hash = 0;
    s.results = {};
    // A fresh event order every match.
    Pcg32 rng(s.seed, 0x6f72646572ull);
    std::array<EventId, kEventCount> pool{EventId::Bridge, EventId::Ring, EventId::Heist, EventId::Sumo,
                                          EventId::Hill};
    for (u32 i = kEventCount - 1; i > 0; --i) {
        std::swap(pool[i], pool[rng.nextBelow(i + 1)]);
    }
    std::copy(pool.begin(), pool.begin() + s.rounds, s.order.begin());
    forSeats(w, [&](MatchPlayer& mp) {
        mp.design = Blueprint{};
        mp.budget = t.budget.initial;
        mp.poolUse = {};
        mp.score = 0;
        mp.ready = 0;
        mp.coupon = PartType::Count;
        mp.breaks = 0;
        mp.falls = 0;
        mp.kos = 0;
        mp.ghostDrops = 0;
        mp.longestAir = 0.0f;
        mp.human = s.botsOnly == 0 && mp.player < s.people ? 1 : 0;
    });
    s.screen = kHumanSeat;
    s.next = MatchPhase::Brief; // nothing to wait for: the lobby only resets
}

void lobbyTick(ecs::World&, const ecs::TickContext&) {}

void lobbyExit(ecs::World& w) {
    ecs::singleton<HighlightReel>(w).last = HighlightMoment{}; // a new match repeats nothing
    const MatchState& s = stateOf(w);
    std::array<ecs::Entity, kMaxContestants> seats{};
    u32 n = 0;
    w.query<MatchPlayer>().each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        const MatchPlayer& mp = *w.get<MatchPlayer>(seats[i]);
        const bool bot = mp.human == 0;
        if (bot && !w.has<BotBrain>(seats[i])) {
            BotBrain brain = makeBot(s.botKind, mp.player, s.seed);
            brain.persona = seatPersona(mp.player); // the match's computers have characters
            w.add<BotBrain>(seats[i], brain);
        } else if (!bot && w.has<BotBrain>(seats[i])) {
            w.remove<BotBrain>(seats[i]);
        }
    }
}

// ---- Brief: the event card; the person picks what to start building from ----

// The templates on offer, by event: rigs that suit how the event is won.
constexpr std::array<std::array<const char*, kBriefOptions>, kEventCount> kEventTemplates{{
    {"speedster", "rocket", "pogo"},     // Bridge
    {"bruiser", "blender", "prankster"}, // Ring
    {"rocket", "grabber", "speedster"},  // Heist
    {"bruiser", "crawler", "blender"},   // Sumo
    {"magneto", "crawler", "rocket"},    // Hill
}};

const std::vector<Archetype>& templates() {
    static const std::vector<Archetype> kAll = builtinArchetypes();
    return kAll;
}

void briefEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    if (MatchSettings& settings = ecs::singleton<MatchSettings>(w); settings.pending.has_value()) {
        settings.tuning = *settings.pending;
        settings.pending.reset();
    }
    const Tuning& t = tuningOf(w);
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

// Join: the lowest bot seat becomes a person's, on the first event card only (the bots have
// built nothing yet, so nobody takes over a half-played design).
void join(ecs::World& w) {
    MatchState& s = stateOf(w);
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

void briefTick(ecs::World& w, const ecs::TickContext&) {
    MatchState& s = stateOf(w);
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

// ---- Build: every seat edits its design on the bench until the people say ready ----

// The build's time limit in seconds; 0 waits for the people however long they take.
f32 buildLimit(const MatchState& s, const Tuning& t) {
    return s.round == 0 ? t.durations.build : t.durations.rebuild;
}

// Which hand a bot seat was dealt: its starter design and its design pool (botDesign). Dealt
// from a shuffle of the match seed, so no seat always gets the same (weakest) designs.
u32 botDeal(const MatchState& s, u8 player) {
    std::array<u8, kMaxContestants> deal{0, 1, 2, 3};
    Pcg32 rng(s.seed, 0x626f7473ull); // "bots"
    for (u32 i = kMaxContestants - 1; i > 0; --i) {
        std::swap(deal[i], deal[rng.nextBelow(i + 1)]);
    }
    return deal[player % kMaxContestants];
}

// What a bot builds for round `round` on its budget and coupon.
BotDesign botBuild(const MatchState& s, const MatchPlayer& mp, u32 round, f32 budget, const Coupon& coupon,
                   const Tuning& t) {
    const u32 deal = botDeal(s, mp.player);
    return botDesign(deal, deal + round, s.order[std::min<u32>(round, kMaxRounds - 1u)], budget, coupon, t,
                     mp.poolUse);
}

void buildEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    const Tuning& t = tuningOf(w);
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
    stageOf(w).bench = std::move(bench);
}

void buildTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    BuildBench& bench = *stageOf(w).bench;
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
    if (buildLimit(s, tuningOf(w)) > 0.0f) {
        s.timer -= ctx.dt;
        timeUp = s.timer <= 0.0f;
    }
    if (timeUp || allReady) {
        s.next = MatchPhase::Countdown;
    }
}

void buildExit(ecs::World& w) {
    BuildBench& bench = *stageOf(w).bench;
    const Tuning& t = tuningOf(w);
    forSeats(w, [&](MatchPlayer& mp) {
        const BenchPlayer& bp = *bench.world.get<BenchPlayer>(bench.playerEntity(mp.player));
        mp.design = bp.design;
        RoundResult& round = stateOf(w).results[stateOf(w).round];
        round.budget[mp.player] = mp.budget;
        round.spent[mp.player] = costWithCoupon(mp.design, t, bp.coupon);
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
    setup.mutator = roundMutator(s.seed, s.round, tuningOf(w));
    forSeats(w, [&](MatchPlayer& mp) { setup.designs[mp.player] = mp.design; });
    stageOf(w).arena = createEventArena(tuningOf(w), setup);
    attachInputLog(*stageOf(w).arena, setup, tuningOf(w), eventTickBudget(tuningOf(w)));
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
    HighlightReel& reel = ecs::singleton<HighlightReel>(w);
    reel.count = 0;
    forSeats(w, [](MatchPlayer& mp) { mp.tally = PartTally{}; });
    startEvent(*stageOf(w).arena);
    stateOf(w).timer = tuningOf(w).durations.event;
}

// Counts what each seat's parts did, for the design note.
void tallyEvent(ecs::World& w, const GameEvent& e, u32 tick) {
    auto bump = [](u8& n) { n = n < 255u ? static_cast<u8>(n + 1u) : n; };
    const u32 gap = static_cast<u32>(kNoteHitGap * tuningOf(w).physics.tickHz);
    forSeats(w, [&](MatchPlayer& mp) {
        PartTally& t = mp.tally;
        if (e.type == GameEventType::Attach && e.player == mp.player) {
            bump(t.picks);
        } else if (e.type == GameEventType::Break && e.player == mp.player) {
            bump(t.breaks);
        } else if ((e.type == GameEventType::Hit || e.type == GameEventType::Fall) && e.other == mp.player) {
            const u32 slot = tallySlot(e.part);
            if (slot >= kPartSlots) {
                return;
            }
            if (e.type == GameEventType::Fall) {
                bump(t.kos[slot]);
                return;
            }
            if (e.player >= kMaxContestants) {
                return;
            }
            u32& last = t.lastHit[e.player];
            if (last == 0 || tick + 1u - last > gap) {
                bump(t.hits[slot]);
            }
            last = tick + 1u;
        }
    });
}

// Races: credits each rig's forward progress this tick to the driving parts that were on.
void tallyCarry(ecs::World& w, ecs::World& arena) {
    if (!isRace(eventClock(arena).id) || !eventLive(eventClock(arena))) {
        return;
    }
    // Driving part types on per rig this tick, as a bit per PartType.
    struct On {
        ecs::Entity rig;
        u32 types;
    };
    std::array<On, kMaxContestants> on{};
    arena.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player < kMaxContestants) {
            on[c.player] = On{c.rig, 0u};
        }
    });
    arena.query<RigPart>().each([&](ecs::Entity, const RigPart& p) {
        if (p.active == 0 || p.node == kCoreParent) {
            return;
        }
        switch (partGeometry(p.type).drive) {
        case DriveKind::Spin:
        case DriveKind::Thrust:
        case DriveKind::Buoyant:
        case DriveKind::Piston:
        case DriveKind::Servo:
            break;
        default:
            return; // grabbing, punching or honking does not move you down the bridge
        }
        for (On& o : on) {
            if (!o.rig.isNull() && o.rig == p.owner) {
                o.types |= 1u << static_cast<u32>(p.type);
            }
        }
    });
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.player >= kMaxContestants) {
            return;
        }
        PartTally& t = mp.tally;
        const On& o = on[mp.player];
        const physics::Pose* pose =
            o.rig.isNull() || !arena.alive(o.rig) ? nullptr : arena.get<physics::Pose>(o.rig);
        if (pose == nullptr) {
            t.lastRig = ecs::Entity{};
            return;
        }
        const f32 step = pose->position.x - t.lastX;
        const bool same = t.lastRig == o.rig;
        t.lastRig = o.rig;
        t.lastX = pose->position.x;
        if (!same || step <= 0.0f || step > kNoteMaxCarryStep) {
            return;
        }
        u32 types = o.types;
        if ((types & (1u << static_cast<u32>(PartType::Wheel))) != 0) {
            types &= ~(1u << static_cast<u32>(
                           PartType::Arm)); // rolling: an arm swinging along is a weapon, not a leg
        }
        if (types == 0) {
            t.carried[kCoreSlot] += step;
            return;
        }
        for (u32 type = 0; type < kPartTypeCount; ++type) {
            if ((types & (1u << type)) != 0) {
                t.carried[type] += step;
            }
        }
    });
}

// Copies this tick's announceable arena events into the feed.
void announce(ecs::World& w, ecs::World& arena) {
    MatchFeed& feed = ecs::singleton<MatchFeed>(w);
    const EventId id = eventClock(arena).id;
    const bool ring = id == EventId::Ring || id == EventId::Sumo;
    SoundFeed& sounds = ecs::singleton<SoundFeed>(w);
    HighlightReel& reel = ecs::singleton<HighlightReel>(w);
    const u32 recorded = static_cast<u32>(ecs::singleton<InputLog>(arena).ticks.size());
    for (const GameEvent& e : ecs::singleton<GameEvents>(arena).events) {
        if (recorded > 0) {
            noteMoment(reel, e, recorded - 1u, peopleMask(w)); // the tick that just ran is the last recorded
        }
        ++sounds.serial;
        sounds.items[sounds.serial % sounds.items.size()] = SoundEvent{e, sounds.serial};
        if (eventLive(eventClock(arena)) && recorded > 0) {
            tallyEvent(w, e, recorded - 1u);
        }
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
                Announcement{e.type, e.player, e.other, feed.serial, e.part == kTrapFall ? u8{1} : u8{0}};
        }
        if (e.type == GameEventType::Hit || e.type == GameEventType::Break) {
            EffectFeed& fx = ecs::singleton<EffectFeed>(w);
            ++fx.serial;
            fx.items[fx.serial % fx.items.size()] =
                Impact{e.position, e.player, e.type == GameEventType::Break, fx.serial};
        }
    }
}

void playTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    Arena& arena = *stageOf(w).arena;
    arena.step(seatsOf(w, playFrames(w, ctx)));
    announce(w, arena.world);
    tallyCarry(w, arena.world);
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
        s.next = MatchPhase::Highlight;
    }
}

// ---- Highlight: the round's best moment again (the view replays it) ----

void highlightEnter(ecs::World& w) {
    MatchState& s = stateOf(w);
    HighlightReel& reel = ecs::singleton<HighlightReel>(w);
    const InputLog& log = ecs::singleton<InputLog>(stageOf(w).arena->world);
    // Only for a person watching; bots-only matches (the balance tools) go straight on.
    if (peopleMask(w) == 0 || !pickHighlight(reel, static_cast<u32>(log.ticks.size()))) {
        s.next = MatchPhase::Results;
        return;
    }
    ++reel.serial;
    s.timer = highlightSeconds(reel);
}

void highlightTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = stateOf(w);
    s.timer -= ctx.dt;
    for (const MatchCommand& c : commandsOf(w)) {
        if (c.kind == MatchCommandKind::Continue) {
            s.timer = 0.0f;
        }
    }
    if (s.timer <= 0.0f) {
        s.next = MatchPhase::Results;
    }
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
            mp.kos = static_cast<u16>(mp.kos + c->knockouts);
            mp.longestAir = std::max(mp.longestAir, c->longestAir);
            mp.design = c->design; // what is left of the rig is what the next build starts from
            rules.describe(*c, r.detail[mp.player].data(), r.detail[mp.player].size());
            r.notes[mp.player] = designNote(mp.tally, *c);
        }
    });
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

// ---- Market: four discounted parts, trailing players pick first ----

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
    m.timer = tuningOf(w).market.pickSeconds;
    m.botDelay = kBotPickSeconds + kBotPickSeconds * rng.nextFloat01();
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
    m.order = marketOrder(scores, ecs::singleton<MatchSettings>(w).players, stateOf(w).round);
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

// ---- Awards: titles revealed one by one, points added when they have all been seen ----

void awardsEnter(ecs::World& w) {
    const MatchState& s = stateOf(w);
    std::array<AwardStats, kMaxContestants> stats{};
    std::array<u16, kMaxContestants> scores{};
    forSeats(w, [&](MatchPlayer& mp) {
        AwardStats& a = stats[mp.player];
        a.breaks = mp.breaks;
        a.falls = mp.falls;
        a.kos = mp.kos;
        a.ghostDrops = mp.ghostDrops;
        a.longestAir = mp.longestAir;
        scores[mp.player] = mp.score;
    });
    // Awards come after the last event, so every round has been played (the round counter
    // stays on the last one).
    for (u32 r = 0; r < s.rounds && r < kMaxRounds; ++r) {
        const RoundResult& res = s.results[r];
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
    // Continue shows every title at once; again, once they are all up, moves on.
    for (const MatchCommand& c : commandsOf(w)) {
        if (c.kind != MatchCommandKind::Continue || peopleMask(w) == 0) {
            continue;
        }
        const f32 allShown = static_cast<f32>(a.count) * kAwardRevealSeconds;
        if (a.time < allShown) {
            a.time = allShown;
            a.timer = std::min(a.timer, kAwardHoldSeconds);
        } else {
            a.timer = 0.0f;
        }
    }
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
    for (const MatchCommand& c : commandsOf(w)) {
        leave = leave || (c.kind == MatchCommandKind::Continue && peopleMask(w) != 0);
    }
    s.timer -= ctx.dt;
    const bool anyHuman = s.botsOnly == 0;
    if (leave || (s.timer <= 0.0f && (anyHuman || s.loop != 0))) {
        s.next = MatchPhase::Lobby;
        if (s.botsOnly != 0) {
            ++s.seed; // a different match next time round
        }
    }
}

} // namespace

u16 momentScore(const GameEvent& e, u8 people) {
    u16 base = 0;
    switch (e.type) {
    case GameEventType::Fall:
        base = e.other != kNoPlayer ? 8 : 3; // knocked off, or fell by itself
        break;
    case GameEventType::Eliminated:
        base = 6;
        break;
    case GameEventType::Goal:
        base = 8;
        break;
    case GameEventType::OwnGoal:
        base = 10;
        break;
    case GameEventType::Finish:
        base = e.other == 1 ? 6 : 0; // only the winner crossing the line
        break;
    case GameEventType::Break:
        base = 2;
        break;
    default:
        return 0;
    }
    auto plays = [people](u32 seat) { return seat < 8u && (people & (1u << seat)) != 0; };
    const bool person = plays(e.player) || plays(e.other);
    return person ? static_cast<u16>(base + base / 2u) : base;
}

u32 tallySlot(u8 part) {
    if (part == kBodyPart) {
        return kCoreSlot;
    }
    return part < kPartTypeCount ? part : kPartSlots;
}

DesignNote designNote(const PartTally& tally, const Contestant& c) {
    // The busiest slot; a part wins a tie with the core (every rig has a core).
    auto busiest = [](const std::array<u8, kPartSlots>& counts) {
        u8 best = 0;
        for (u8 s = 1; s < kCoreSlot; ++s) {
            if (counts[s] > counts[best]) {
                best = s;
            }
        }
        return counts[kCoreSlot] > counts[best] ? kCoreSlot : best;
    };
    if (const u8 s = busiest(tally.kos); tally.kos[s] > 0) {
        return DesignNote{NoteKind::Knockouts, s, tally.kos[s]};
    }
    if (c.longestAir >= kNoteMinFlight) {
        for (const PartType flier : {PartType::Thruster, PartType::Balloon}) {
            for (u32 i = 0; i < c.design.count; ++i) {
                if (c.design.nodes[i].type == flier) {
                    return DesignNote{NoteKind::Flight, static_cast<u8>(flier), 0, c.longestAir};
                }
            }
        }
    }
    // Hits only tell of a part built to strike: wheels and the core touch rivals all the time.
    u8 striker = 0;
    u8 strikes = 0;
    for (const PartType p : {PartType::Glove, PartType::Paddle, PartType::Spinner, PartType::Piston}) {
        if (tally.hits[static_cast<u32>(p)] > strikes) {
            striker = static_cast<u8>(p);
            strikes = tally.hits[static_cast<u32>(p)];
        }
    }
    if (strikes >= kNoteMinHits) {
        return DesignNote{NoteKind::Hits, striker, strikes};
    }
    // What carried the rig: nearly every rig rolls on wheels, so the part that sets a design
    // apart (thruster, balloon, piston, legs) is named when it did enough; then wheels, then
    // the bare core. A part wins a tie with the core.
    u8 carrier = kCoreSlot;
    for (u8 s = 0; s < kCoreSlot; ++s) {
        if (s != static_cast<u8>(PartType::Wheel) && tally.carried[s] > 0.0f &&
            tally.carried[s] >= tally.carried[carrier]) {
            carrier = s;
        }
    }
    if (carrier == kCoreSlot || tally.carried[carrier] < kNoteMinCarry) {
        const u8 wheel = static_cast<u8>(PartType::Wheel);
        carrier = tally.carried[wheel] > 0.0f && tally.carried[wheel] >= tally.carried[kCoreSlot] ? wheel
                                                                                                  : kCoreSlot;
    }
    if (tally.carried[carrier] >= kNoteMinCarry) {
        return DesignNote{NoteKind::Carried, carrier, 0, 0.0f, tally.carried[carrier]};
    }
    if (tally.picks > 0) {
        return DesignNote{NoteKind::Picks, 0, tally.picks};
    }
    if (tally.breaks >= kNoteMinBreaks && c.eliminated == 0) {
        return DesignNote{NoteKind::Battered, 0, tally.breaks};
    }
    return {};
}

void noteMoment(HighlightReel& reel, const GameEvent& e, u32 tick, u8 people) {
    const u16 score = momentScore(e, people);
    if (score == 0) {
        return;
    }
    const HighlightMoment m{tick,    score,
                            e.type,  e.player,
                            e.other, e.type == GameEventType::Fall && e.part == kTrapFall ? u8{1} : u8{0}};
    if (reel.count < reel.moments.size()) {
        reel.moments[reel.count++] = m;
        return;
    }
    u32 weakest = 0;
    for (u32 i = 1; i < reel.count; ++i) {
        if (reel.moments[i].score < reel.moments[weakest].score) {
            weakest = i;
        }
    }
    if (reel.moments[weakest].score < score) {
        reel.moments[weakest] = m;
    }
}

bool pickHighlight(HighlightReel& reel, u32 recordedTicks) {
    u32 bestTotal = 0;
    u32 bestPeak = 0;
    for (u32 i = 0; i < reel.count; ++i) {
        const HighlightMoment& peak = reel.moments[i];
        if (peak.type == GameEventType::Break) {
            continue; // a lost part is never what the replay is about, only part of the chaos
        }
        u32 total = 0;
        u32 breaks = 0;
        for (u32 j = 0; j < reel.count; ++j) {
            const u32 t = reel.moments[j].tick;
            if (t + kHighlightBefore >= peak.tick && t <= peak.tick + kHighlightAfter / 2u) {
                (reel.moments[j].type == GameEventType::Break ? breaks : total) += reel.moments[j].score;
            }
        }
        total += std::min(breaks, kHighlightBreakCap);
        // The same kind of moment for the same rig as last time counts a third less.
        if (reel.last.score > 0 && peak.type == reel.last.type && peak.player == reel.last.player) {
            total = total * 2u / 3u;
        }
        // Ties go to the stronger single moment, then to the later one (the climax).
        const HighlightMoment& held = reel.moments[bestPeak];
        if (total > bestTotal ||
            (total == bestTotal && total > 0 &&
             (peak.score > held.score || (peak.score == held.score && peak.tick > held.tick)))) {
            bestTotal = total;
            bestPeak = i;
        }
    }
    if (bestTotal < kHighlightMinScore || recordedTicks == 0) {
        reel.score = 0;
        return false;
    }
    reel.best = reel.moments[bestPeak];
    reel.last = reel.best;
    reel.score = static_cast<u16>(std::min<u32>(bestTotal, 0xffffu));
    const u32 peak = std::min(reel.best.tick, recordedTicks - 1u);
    reel.start = peak > kHighlightBefore ? peak - kHighlightBefore : 0u;
    reel.end = std::min(peak + kHighlightAfter, recordedTicks);
    return true;
}

f32 highlightSeconds(const HighlightReel& reel) {
    const f32 window = static_cast<f32>(reel.end - reel.start) / 60.0f;
    return kHighlightLead + window / kHighlightSpeed + kHighlightTail;
}

namespace {

void noExit(ecs::World&) {}

struct PhaseRow {
    const char* name;
    void (*enter)(ecs::World&);
    void (*tick)(ecs::World&, const ecs::TickContext&);
    void (*exit)(ecs::World&);
};

constexpr std::array<PhaseRow, static_cast<u32>(MatchPhase::Count)> kPhases{{
    {"LOBBY", &lobbyEnter, &lobbyTick, &lobbyExit},
    {"BRIEF", &briefEnter, &briefTick, &noExit},
    {"BUILD", &buildEnter, &buildTick, &buildExit},
    {"COUNTDOWN", &countdownEnter, &countdownTick, &noExit},
    {"PLAY", &playEnter, &playTick, &noExit},
    {"OUTRO", &outroEnter, &outroTick, &noExit},
    {"HIGHLIGHT", &highlightEnter, &highlightTick, &noExit},
    {"RESULTS", &resultsEnter, &resultsTick, &resultsExit},
    {"MARKET", &marketEnter, &marketTick, &noExit},
    {"AWARDS", &awardsEnter, &awardsTick, &awardsExit},
    {"FINAL", &finalEnter, &finalTick, &noExit},
}};

const PhaseRow& rowOf(MatchPhase p) {
    return kPhases[static_cast<u32>(p)];
}

// Runs the phase changes asked for; an enter may ask for another at once (the lobby goes
// straight on, a bots-only brief too).
void changePhases(ecs::World& w) {
    MatchState& s = stateOf(w);
    for (u32 guard = 0; s.next != s.phase && guard < static_cast<u32>(MatchPhase::Count); ++guard) {
        rowOf(s.phase).exit(w);
        s.phase = s.next;
        rowOf(s.phase).enter(w);
    }
}

} // namespace

std::array<u8, kMaxContestants> marketOrder(const std::array<u16, kMaxContestants>& scores, u32 players,
                                            u32 firstSeat) {
    std::array<u8, kMaxContestants> order{0, 1, 2, 3};
    const u32 n = std::min(players, kMaxContestants);
    if (n == 0) {
        return order;
    }
    const auto turn = [&](u8 p) { return (p + n - firstSeat % n) % n; };
    std::sort(order.begin(), order.begin() + n,
              [&](u8 a, u8 b) { return scores[a] != scores[b] ? scores[a] < scores[b] : turn(a) < turn(b); });
    return order;
}

Mutator roundMutator(u64 matchSeed, u32 round, const Tuning& t) {
    Pcg32 roll(matchSeed * 1000u + round, 0x6d7574ull);
    if (round >= kFirstMutatorRound && roll.nextFloat01() < t.mutators.chance) {
        return static_cast<Mutator>(1u + roll.nextBelow(kMutatorCount - 1u)); // any but None
    }
    return Mutator::None;
}

Ranking finalRanking(const std::array<u16, kMaxContestants>& scores,
                     const std::array<u16, kMaxContestants>& eventPoints, u32 players,
                     const std::array<u8, kMaxContestants>& eventWins,
                     const std::array<u8, kMaxContestants>& lastPlace) {
    Ranking r;
    r.count = std::min(players, kMaxContestants);
    r.order = {0, 1, 2, 3};
    const auto ahead = [&](u8 a, u8 b) {
        if (scores[a] != scores[b]) {
            return scores[a] > scores[b];
        }
        if (eventPoints[a] != eventPoints[b]) {
            return eventPoints[a] > eventPoints[b];
        }
        if (eventWins[a] != eventWins[b]) {
            return eventWins[a] > eventWins[b];
        }
        return lastPlace[a] < lastPlace[b]; // the better finish in the last event
    };
    std::stable_sort(r.order.begin(), r.order.begin() + r.count, ahead);
    for (u32 i = 0; i < r.count; ++i) {
        const bool level = i > 0 && !ahead(r.order[i - 1], r.order[i]);
        r.place[i] = level ? r.place[i - 1] : static_cast<u8>(i);
    }
    return r;
}

namespace {

// The least that wins each kind, in the order of AwardKind: below it a title would be for
// nothing much (half the bot matches had a "frequent flyer" for 1.8 s in the air).
constexpr std::array<f32, kAwardKinds> kAwardMinimum{
    5.0f, // MostBroken: parts lost
    2.5f, // FrequentFlyer: seconds in the air
    2.0f, // BestSupporting: knockouts without an event win
    2.0f, // Poltergeist: ghost drops
    3.0f, // Daredevil: falls
};

// How much player p earned award kind k, before the minimum.
f32 rawAwardValue(const AwardStats& a, AwardKind kind) {
    switch (kind) {
    case AwardKind::MostBroken:
        return a.breaks;
    case AwardKind::FrequentFlyer:
        return a.longestAir;
    case AwardKind::BestSupporting:
        return a.wins == 0 ? static_cast<f32>(a.kos) : 0.0f;
    case AwardKind::Poltergeist:
        return a.ghostDrops;
    case AwardKind::Daredevil:
        return a.falls;
    case AwardKind::Count:
        break;
    }
    return 0.0f;
}

// What player p earned award kind k with, or 0 when it is under that kind's minimum.
f32 awardValue(const AwardStats& a, AwardKind kind) {
    const f32 v = rawAwardValue(a, kind);
    return v >= kAwardMinimum[static_cast<u32>(kind) % kAwardKinds] ? v : 0.0f;
}

// Hands out titles kind by kind in the given order, one title per player at most: each goes to
// the best value, then the lower total.
AwardState awardInOrder(const std::array<AwardStats, kMaxContestants>& stats,
                        const std::array<u16, kMaxContestants>& scores, u32 n,
                        const std::array<u8, kAwardKinds>& order) {
    AwardState out;
    std::array<u8, kMaxContestants> titled{};
    for (const u8 k : order) {
        const AwardKind kind = static_cast<AwardKind>(k);
        u8 best = kNoPlayer;
        f32 bestValue = 0.0f;
        for (u32 p = 0; p < n; ++p) {
            const f32 v = awardValue(stats[p], kind);
            const bool better =
                best == kNoPlayer || v > bestValue || (v == bestValue && scores[p] < scores[best]);
            if (v > 0.0f && titled[p] == 0 && better) {
                best = static_cast<u8>(p);
                bestValue = v;
            }
        }
        if (best != kNoPlayer) {
            out.awards[out.count++] = Award{kind, best, bestValue};
            titled[best] = 1;
        }
    }
    return out;
}

} // namespace

// One title each at most: awards are a laugh worth a point, never a way from last to second.
// Kind by kind in the listed order, unless another order hands out more titles (a player who
// tops an early list may be the only one eligible for a later one); there are 5! orders, so
// all are tried, and the first with the most titles wins. Shown in the listed order.
AwardState computeAwards(const std::array<AwardStats, kMaxContestants>& stats,
                         const std::array<u16, kMaxContestants>& scores, u32 players) {
    const u32 n = std::min(players, kMaxContestants);
    std::array<u8, kAwardKinds> order{};
    for (u32 k = 0; k < kAwardKinds; ++k) {
        order[k] = static_cast<u8>(k);
    }
    AwardState best = awardInOrder(stats, scores, n, order);
    while (std::next_permutation(order.begin(), order.end())) {
        AwardState tryIt = awardInOrder(stats, scores, n, order);
        if (tryIt.count > best.count) {
            best = tryIt;
        }
    }
    std::sort(best.awards.begin(), best.awards.begin() + best.count,
              [](const Award& x, const Award& y) { return x.kind < y.kind; });
    return best;
}

BriefOptions briefOptions(ecs::World& w, u8 player) {
    BriefOptions out;
    const MatchPlayer* mp = seat(w, player);
    if (mp == nullptr) {
        return out;
    }
    const MatchState& s = stateOf(w);
    const Tuning& t = tuningOf(w);
    if (s.round > 0) {
        out.items[out.count++] = BriefOption{mp->design, "", true};
    }
    const auto add = [&](const Archetype& a) {
        const bool taken = std::any_of(out.items.begin(), out.items.begin() + out.count,
                                       [&](const BriefOption& o) { return o.name == a.name.c_str(); });
        if (out.count < kBriefOptions && !taken && totalCost(a.blueprint, t) <= mp->budget + 1e-4f) {
            out.items[out.count++] = BriefOption{a.blueprint, a.name.c_str(), false};
        }
    };
    const u32 event = static_cast<u32>(s.order[std::min<u32>(s.round, kMaxRounds - 1)]) % kEventCount;
    for (const char* name : kEventTemplates[event]) {
        for (const Archetype& a : templates()) {
            if (a.name == name) {
                add(a);
            }
        }
    }
    for (const Archetype& a : templates()) {
        if (a.kind != "baseline") {
            add(a);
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
    changePhases(w);
    // Edges (a press, a stick flick) are against the input of the tick before, whatever the
    // phase: a button held through a phase change is not a press in the next phase.
    forSeats(w, [&](MatchPlayer& mp) { mp.last = ctx.input(mp.player); });
    ecs::singleton<MatchCommands>(w).count = 0; // a command is for one tick, whatever the phase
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
    world.registerComponent<EffectFeed>("EffectFeed");
    world.registerComponent<SoundFeed>("SoundFeed");
    world.registerComponent<MatchCommands>("MatchCommands");
    world.registerComponent<MarketState>("MarketState");
    world.registerComponent<AwardState>("AwardState");
    world.registerComponent<HighlightReel>("HighlightReel");
    world.spawnWith(MarketState{});
    world.spawnWith(AwardState{});
    world.spawnWith(HighlightReel{});
    world.spawnWith(MatchFeed{});
    world.spawnWith(EffectFeed{});
    world.spawnWith(SoundFeed{});
    world.spawnWith(MatchCommands{});
    world.spawnWith(MatchSettings{tuning, players_, std::nullopt});
    world.spawnWith(MatchFrames{});
    world.spawnWith(MatchStage{});
    MatchState s{};
    s.phase = MatchPhase::Lobby;
    s.next = MatchPhase::Lobby;
    s.rounds = static_cast<u8>(std::clamp(options.rounds, 1u, kMaxRounds));
    s.loop = options.loop ? 1 : 0;
    s.botsOnly = options.botsOnly ? 1 : 0;
    s.people = options.botsOnly ? u8{0} : static_cast<u8>(std::clamp(options.people, 1u, players_));
    s.botKind = options.bots;
    s.seed = options.seed;
    world.spawnWith(s);
    for (u32 p = 0; p < players_; ++p) {
        MatchPlayer mp{};
        mp.player = static_cast<u8>(p);
        seats_[p] = world.spawnWith(mp);
    }
    scheduler.add(MatchFlowPhase::Think, "botFrames", &botFramesSystem);
    scheduler.add(MatchFlowPhase::Flow, "matchFlow", &matchFlowSystem);
    lobbyEnter(world);
    changePhases(world); // the lobby only resets: on to the first brief (or build, bots only)
}

void MatchFlow::step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / tuningOf(world).physics.tickHz;
    scheduler.tick(world, ecs::TickContext{tick++, dt, inputs});
}

void MatchFlow::retune(const Tuning& tuning) {
    ecs::singleton<MatchSettings>(world).pending = tuning;
}

void MatchFlow::command(const MatchCommand& c) {
    MatchCommands& queue = ecs::singleton<MatchCommands>(world);
    if (queue.count < queue.items.size()) {
        queue.items[queue.count++] = c;
    }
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

u32 MatchFlow::people() {
    return stateOf(world).people;
}

u8 MatchFlow::screenSeat() {
    return stateOf(world).screen;
}

Ranking MatchFlow::standings() {
    const MatchState& s = state();
    std::array<u16, kMaxContestants> scores{};
    std::array<u16, kMaxContestants> eventPoints{};
    for (u32 p = 0; p < players_; ++p) {
        scores[p] = player(p).score;
    }
    const u32 played = std::min<u32>(s.round + 1u, s.rounds);
    for (u32 round = 0; round < played; ++round) {
        for (u32 p = 0; p < players_; ++p) {
            eventPoints[p] = static_cast<u16>(eventPoints[p] + s.results[round].gains[p]);
        }
    }
    std::array<u8, kMaxContestants> eventWins{};
    std::array<u8, kMaxContestants> lastPlace{};
    for (u32 round = 0; round < played; ++round) {
        const Ranking& rank = s.results[round].ranking;
        for (u32 i = 0; i < rank.count; ++i) {
            const u8 p = rank.order[i];
            eventWins[p] = static_cast<u8>(eventWins[p] + (rank.count > 1 && rank.place[i] == 0 ? 1 : 0));
            if (round + 1u == played) {
                lastPlace[p] = rank.place[i];
            }
        }
    }
    return finalRanking(scores, eventPoints, players_, eventWins, lastPlace);
}

MatchSummary runHeadlessMatch(const Tuning& tuning, u64 seed, BotKind bots) {
    MatchOptions options;
    options.seed = seed;
    options.botsOnly = true;
    options.bots = bots;
    MatchFlow match(tuning, options);
    constexpr f64 kStuckSeconds = 30.0 * 60.0; // a match that runs 30 minutes is stuck
    const u64 tickLimit = static_cast<u64>(kStuckSeconds * static_cast<f64>(tuning.physics.tickHz));
    while (match.state().phase != MatchPhase::Final && match.tick < tickLimit) {
        match.step({});
    }
    MatchSummary out;
    out.timedOut = match.state().phase != MatchPhase::Final;
    for (u32 p = 0; p < match.players(); ++p) {
        out.scores[p] = match.player(p).score;
    }
    out.order = match.state().order;
    out.rounds = match.state().round;
    out.hash = match.state().hash;
    out.ticks = match.tick;
    out.logs = std::move(match.stage().logs);
    const AwardState& given = ecs::singleton<AwardState>(match.world);
    out.awards = given.count;
    std::copy(given.awards.begin(), given.awards.begin() + given.count, out.titles.begin());
    std::array<u16, kMaxContestants> running{};
    for (u32 r = 0; r < out.rounds; ++r) {
        const RoundResult& res = match.state().results[r];
        for (u32 p = 0; p < kMaxContestants; ++p) {
            out.placed += res.gains[p];
            running[p] = static_cast<u16>(running[p] + res.gains[p]);
        }
        out.scoreAfter[r] = running;
        out.budget[r] = res.budget;
        out.spent[r] = res.spent;
    }
    for (u32 p = 0; p < kMaxContestants; ++p) {
        out.pool[p] = static_cast<u8>(botDeal(match.state(), static_cast<u8>(p)));
    }
    return out;
}

} // namespace nuts_bolts::game
