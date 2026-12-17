#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>

#include "arena/event_arena.hpp"
#include "bench/bench.hpp"
#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "bot/bot_design.hpp"
#include "core/input_frame.hpp"
#include "core/rng.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "event/events.hpp"
#include "replay/replay_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// The match (spec 1.2, 2.6 MatchFlow): a state machine over phases, each a row of
// {enter, tick, exit} function pointers. All match state is components of the match World:
// one MatchPlayer (+ BotBrain for bots) per seat and the MatchState / MatchStage singletons.
//
//   Lobby -> Brief -> Build -> [Countdown -> Play -> Outro -> Results -> Market -> Brief -> Build]
//         x rounds (the last Results goes to Awards) -> Awards -> Final
//
// The brief shows the coming event and lets the person start from a template (or keep last
// round's rig); the build then waits for them to say ready, however long it takes.
//
// One person plays seat kHumanSeat against bots in the others (every seat is a bot in a
// bots-only match). Build phases hold a BuildBench, event phases an event Arena (MatchStage).
// Between events the market sells four parts at a discount, trailing players first; titles
// are handed out last.

enum class MatchPhase : u8 {
    Lobby,
    Brief,
    Build,
    Countdown,
    Play,
    Outro,
    Highlight, // the round's best moment again, in slow motion (skipped in bots-only matches)
    Results,
    Market,
    Awards,
    Final,
    Count
};

inline constexpr u32 kMaxRounds = kEventCount;
inline constexpr u32 kDefaultRounds = 3; // events per match; the order draws them from all kEventCount
inline constexpr f32 kResultsSeconds = 6.0f;

// Highlight replay. While an event plays the match notes its big moments by recorded tick;
// when it ends it picks the busiest few seconds, and the view re-simulates them from the
// event's input log at half speed (ADR 0013). Nothing here feeds the simulation or a hash.
inline constexpr u32 kHighlightBefore = 150; // recorded ticks shown before the peak moment
inline constexpr u32 kHighlightAfter = 45;   // and after it
inline constexpr f32 kHighlightSpeed = 0.5f; // replay speed
inline constexpr f32 kHighlightLead = 1.2f;  // seconds for the title sheet and catching up
inline constexpr f32 kHighlightTail = 0.8f;  // seconds holding the last frame
inline constexpr u16 kHighlightMinScore = 8; // a round with less than this shows none
inline constexpr u32 kHighlightMoments = 64; // moments kept per event
inline constexpr u32 kHighlightBreakCap = 4; // broken parts add at most this much to a window

inline constexpr u8 kHumanSeat = 0; // 1P's seat: the keyboard and mouse drive it; 2P-4P use gamepads

struct HighlightMoment {
    u32 tick = 0; // recorded tick index in the event's input log
    u16 score = 0;
    GameEventType type = GameEventType::Hit;
    u8 player = 0;
    u8 other = 0;
    u8 trap = 0; // a fall a ghost's trap caused
};
// Singleton: the current event's moments, and the window picked from them.
struct HighlightReel {
    std::array<HighlightMoment, kHighlightMoments> moments{};
    u32 count = 0;
    u32 start = 0; // recorded ticks [start, end) to replay
    u32 end = 0;
    HighlightMoment best{}; // the moment the window is built around (caption and camera)
    u16 score = 0;          // the window's total
    u32 serial = 0;         // bumped for every highlight picked, so the view knows a new one
    HighlightMoment last{}; // the previous highlight's moment (score 0: none yet this match)
};
// How much a moment is worth (0: not a highlight); a moment involving the person counts half
// again. Knockouts and goals score highest, broken parts a little.
// people: a bit per seat a person plays.
u16 momentScore(const GameEvent& e, u8 people = 1u << kHumanSeat);
// Keeps e as a moment at recorded tick, dropping the weakest one when full.
void noteMoment(HighlightReel& reel, const GameEvent& e, u32 tick, u8 people = 1u << kHumanSeat);
// Picks the window with the highest total around one of the moments, clamped to the recorded
// ticks; false when no window reaches kHighlightMinScore.
bool pickHighlight(HighlightReel& reel, u32 recordedTicks);
// Seconds the Highlight phase lasts for the picked window.
f32 highlightSeconds(const HighlightReel& reel);
inline constexpr f32 kFinalSeconds = 12.0f;

// What a seat's parts did in the current event, for the design note on the results card.
// Slots are PartType values; the last slot is the core (a body slam).
inline constexpr u32 kPartSlots = kPartTypeCount + 1;
inline constexpr u8 kCoreSlot = static_cast<u8>(kPartSlots - 1);
struct PartTally {
    std::array<u8, kPartSlots> hits{};          // separate hard hits landed on rivals (see kNoteHitGap)
    std::array<u8, kPartSlots> kos{};           // rivals that fell after this part hit them
    u8 picks = 0;                               // loose parts picked up and attached
    u8 breaks = 0;                              // own parts lost
    std::array<u32, kMaxContestants> lastHit{}; // by victim: recorded tick + 1 of the last Hit, 0 = none
    // Races: metres of forward progress made while each driving part was working (the core
    // slot: while none was). Every driving part that was on that tick gets the metres.
    std::array<f32, kPartSlots> carried{};
    f32 lastX = 0.0f;      // the core's x last tick
    ecs::Entity lastRig{}; // the rig lastX belongs to (a respawn starts a new one)
};
// A step longer than this in one tick is a respawn or a teleport, not driving.
inline constexpr f32 kNoteMaxCarryStep = 1.0f;
// Contact keeps sending Hit events (every kHitRepeatTicks), so a hit only counts after this
// long without one on the same rival: a paddle leaning on someone is one hit, not fifty.
inline constexpr f32 kNoteHitGap = 0.5f;

// One line of design feedback (spec 1.7: building should visibly pay off). Picked from the
// tally in order: knockouts, a long flight on a flying part, hits with a striking part (glove,
// paddle, spinner, piston), what carried the rig in a race (a part other than wheels first),
// pick-ups, parts lost.
enum class NoteKind : u8 { None, Knockouts, Hits, Flight, Carried, Picks, Battered };
struct DesignNote {
    NoteKind kind = NoteKind::None;
    u8 slot = 0; // PartType value, or kCoreSlot
    u8 count = 0;
    f32 seconds = 0.0f; // Flight: the longest flight
    f32 metres = 0.0f;  // Carried: forward progress made with that part working
};
inline constexpr u8 kNoteMinHits = 3;
inline constexpr f32 kNoteMinFlight = 2.0f;
inline constexpr u8 kNoteMinBreaks = 3;
inline constexpr f32 kNoteMinCarry = 15.0f;
DesignNote designNote(const PartTally& tally, const Contestant& c);
// Tally slot of a Hit's or Fall's part, or kPartSlots when it is not a part (a ghost trap).
u32 tallySlot(u8 part);

struct MatchPlayer {
    Blueprint design; // carries damage and pick-ups between events (spec 1.7)
    InputFrame last;  // previous frame, for presses
    f32 budget;
    u16 score;
    u8 player;
    u8 human;                          // a person plays this seat; otherwise it has a BotBrain
    u8 ready;                          // build: done building
    u8 choice = 0;                     // brief: the option the person points at
    PartType coupon = PartType::Count; // market pick for the next build (couponDiscount)
    PoolUse poolUse{};                 // bots: times each design-pool option was built (botDesign)
    // Running counts for the awards.
    u16 breaks = 0;
    u16 falls = 0;
    u16 kos = 0;
    u16 ghostDrops = 0;
    f32 longestAir = 0.0f;
    PartTally tally{}; // this event only
};

// Market (spec 1.6): one part type on offer per seat, at a discount; players pick one each, lowest
// total score first, until the offers run out.
inline constexpr u32 kMarketOffers = 4;          // one per seat: the leader still gets a pick
inline constexpr f32 kMarketCloseSeconds = 2.0f; // the picks stay on screen this long
struct MarketState {
    std::array<PartType, kMarketOffers> offers{};
    std::array<u8, kMarketOffers> takenBy{}; // kNoPlayer while still on offer
    std::array<u8, kMaxContestants> order{}; // seats in picking order
    u8 turn = 0;                             // index into order; >= players when done
    u8 cursor = 0;                           // offer the picking player points at
    f32 timer = 0.0f;                        // this pick, then the closing look
    f32 botDelay = 0.0f;
};
// Seats by total score, lowest first. Ties go round the table from firstSeat (the round number),
// so no seat always picks first.
std::array<u8, kMaxContestants> marketOrder(const std::array<u16, kMaxContestants>& scores, u32 players,
                                            u32 firstSeat);

// Final standings: total score, then points won in events (awards count less than winning);
// seats still level share the better place, so the seat number never decides the match.
// The mutator of a round: rolled from the match seed, so the event card can show it before
// the event is built. Never one in the first round (kFirstMutatorRound).
Mutator roundMutator(u64 matchSeed, u32 round, const Tuning& t);

// Total score, then points won in events, then events won, then the better place in the last
// event; still level after all that is a shared place.
Ranking finalRanking(const std::array<u16, kMaxContestants>& scores,
                     const std::array<u16, kMaxContestants>& eventPoints, u32 players,
                     const std::array<u8, kMaxContestants>& eventWins = {},
                     const std::array<u8, kMaxContestants>& lastPlace = {});

// Awards (spec 1.6): titles that favour the colourful losers, each worth awardPoints.
enum class AwardKind : u8 { MostBroken, FrequentFlyer, BestSupporting, Poltergeist, Daredevil, Count };
inline constexpr u32 kAwardKinds = static_cast<u32>(AwardKind::Count);
inline constexpr std::array<const char*, kAwardKinds> kAwardNames{
    "MOST BROKEN", "FREQUENT FLYER", "BEST SUPPORTING", "POLTERGEIST", "DAREDEVIL"};
inline constexpr f32 kAwardRevealSeconds = 1.8f; // per title
inline constexpr f32 kAwardHoldSeconds = 3.0f;   // after the last one
struct AwardStats {
    u16 breaks = 0, falls = 0, ghostDrops = 0, kos = 0, wins = 0;
    f32 longestAir = 0.0f;
};
struct Award {
    AwardKind kind;
    u8 player;
    f32 value; // what won it: parts, seconds, knockouts, drops or falls
};
struct AwardState {
    std::array<Award, kAwardKinds> awards{};
    u8 count = 0;
    f32 time = 0.0f;
    f32 timer = 0.0f;
};
// One award per kind whose best value is above 0 (best supporting: the most knockouts among
// players who never won an event). Ties go to the lower total score, then the lower seat.
AwardState computeAwards(const std::array<AwardStats, kMaxContestants>& stats,
                         const std::array<u16, kMaxContestants>& scores, u32 players);

// Brief: what the person can start the build from. Round one offers three templates suited to
// the event; later rounds offer the current rig first, then two templates. Only designs the
// seat can afford are listed; other templates fill any gap.
inline constexpr u32 kBriefOptions = 3;
// The first round (index 0) never has a mutator: a new player meets one new thing at a time.
inline constexpr u32 kFirstMutatorRound = 1;
struct BriefOption {
    Blueprint design;
    const char* name; // the template's name in archetypes.json; "" when keep
    bool keep;        // the seat's own rig from last round
};
struct BriefOptions {
    std::array<BriefOption, kBriefOptions> items{};
    u32 count = 0;
};
BriefOptions briefOptions(ecs::World& matchWorld, u8 seat);

struct RoundResult {
    EventId id;
    Ranking ranking;
    std::array<u16, kMaxContestants> gains{};                   // points by player
    std::array<std::array<char, 24>, kMaxContestants> detail{}; // HUD line by player
    std::array<f32, kMaxContestants> budget{};                  // build: each seat's budget
    std::array<f32, kMaxContestants> spent{};                   // build: what its design cost
    std::array<DesignNote, kMaxContestants> notes{};            // what each seat's design did
};

struct MatchState {
    MatchPhase phase;
    MatchPhase next; // set by a tick to change phase
    u8 round;        // index of the current (or last finished) event
    u8 rounds;
    u8 loop;     // bots-only attract mode: start over after the final standings
    u8 botsOnly; // every seat is a bot
    u8 people;   // seats 0 .. people-1 are played by people (0 in a bots-only match)
    u8 screen;   // brief and build: the seat whose turn it is at the shared screen
    BotKind botKind;
    f32 timer;
    u64 seed;
    std::array<EventId, kMaxRounds> order;
    std::array<RoundResult, kMaxRounds> results;
    u64 hash; // mixed from every event's final state, for determinism checks
};

// Moments worth announcing (knockouts, finishes, goals), copied out of the arena's per-tick
// GameEvents so the view sees every one even when a frame runs several ticks.
struct Announcement {
    GameEventType type;
    u8 player;
    u8 other;
    u32 serial;  // 1, 2, 3, ... in the order they happened
    u8 trap = 0; // a fall a ghost's trap caused
};
struct MatchFeed {
    std::array<Announcement, 16> items{}; // ring buffer indexed by serial
    u32 serial = 0;                       // serial of the newest item
};

// Hard hits and broken parts, where they happened, for the view's impact stars. Copied out of
// the arena's GameEvents like MatchFeed; nothing in the match reads it back.
struct Impact {
    Vec2 at;    // world position
    u8 player;  // the rig that was hit or lost a part
    bool broke; // a part came off (otherwise just a hard hit)
    u32 serial;
};
struct EffectFeed {
    std::array<Impact, 32> items{}; // ring buffer indexed by serial
    u32 serial = 0;
};

// Every arena GameEvent, for the sound and the hit feel (game/fx). Copied out like EffectFeed;
// nothing in the match reads it back, so it is not part of any hash.
struct SoundEvent {
    GameEvent event;
    u32 serial;
};
struct SoundFeed {
    std::array<SoundEvent, 64> items{}; // ring buffer indexed by serial
    u32 serial = 0;
};

// Owns whichever world the current phase plays in.
struct MatchStage {
    std::unique_ptr<BuildBench> bench;
    std::unique_ptr<Arena> arena;
    std::array<std::unique_ptr<InputLog>, kMaxRounds> logs; // each finished event's input log
};

struct MatchSettings {
    Tuning tuning;
    u32 players;
    // Numbers saved during a match: they take over when the next round's build starts, so no
    // round mixes two tunings (its event, its scoring and its replay share one).
    std::optional<Tuning> pending;
};

struct MatchOptions {
    u32 players = 4;
    u64 seed = 1;
    bool botsOnly = false; // every seat a bot (else people play seats 0 .. people-1)
    u32 people = 1;        // 1 to players: how many play on this machine (the rest are bots)
    bool loop = false;     // with botsOnly: play match after match
    u32 rounds = kDefaultRounds;
    BotKind bots = BotKind::Utility;
};

// A click (or a shortcut key) on the person's screen. MatchFlow::command queues it and the
// phase handles it on the next tick, between ticks like the device input.
enum class MatchCommandKind : u8 {
    Bench,    // an edit on the person's bench (Build)
    Choose,   // arg: the brief option to point at (Brief)
    Ready,    // start from the chosen option (Brief); done building, or not after all (Build)
    Buy,      // arg: the market offer to take (Market, on the person's turn)
    Pass,     // let the market turn go (Market, on the person's turn)
    Continue, // show every award at once, then move on (Awards); leave the final standings (Final);
              // skip the highlight (Highlight)
    Join,     // the next bot seat becomes a person's (Brief of the first round only)
};
struct MatchCommand {
    MatchCommandKind kind;
    u8 arg = 0;
    BenchCommand bench{};
};
// Singleton: the commands for this tick.
struct MatchCommands {
    std::array<MatchCommand, 8> items{};
    u32 count = 0;
};

enum class MatchFlowPhase : u8 { Think, Flow, Count };

// Think: bots' frames for this tick (written into MatchFrames).
void botFramesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Flow: runs the current phase's tick and any phase change it asks for.
void matchFlowSystem(ecs::World& w, const ecs::TickContext& ctx);

// Singleton: this tick's frame per seat: people's from the devices, bots' from botFramesSystem.
struct MatchFrames {
    std::array<InputFrame, kMaxContestants> frames{};
};

struct MatchFlow {
    ecs::World world;
    ecs::Scheduler scheduler;
    u64 tick = 0;

    MatchFlow(const Tuning& tuning, const MatchOptions& options);
    MatchFlow(const MatchFlow&) = delete;
    MatchFlow& operator=(const MatchFlow&) = delete;

    // One tick with the devices' frames (seats without a person ignore theirs).
    void step(std::span<const InputFrame> inputs);
    // New numbers from a saved tuning.json, used from the next round's build on.
    void retune(const Tuning& tuning);
    // Queues a command from the person's screen for the next step (dropped when 8 are waiting).
    void command(const MatchCommand& command);

    MatchState& state();
    MatchStage& stage();
    MatchPlayer& player(u32 seat);
    u32 players() const { return players_; }
    // How many seats people play, and the seat whose turn it is at the screen (brief, build).
    u32 people();
    u8 screenSeat();
    // Final standings (finalRanking of the scores so far).
    Ranking standings();

private:
    u32 players_ = 0;
    std::array<ecs::Entity, kMaxContestants> seats_{};
};

struct MatchSummary {
    std::array<u16, kMaxContestants> scores{};
    std::array<EventId, kMaxRounds> order{};
    u32 rounds = 0;
    u64 hash = 0;
    u64 ticks = 0;
    bool timedOut = false; // stopped at the tick limit before reaching the final
    std::array<std::unique_ptr<InputLog>, kMaxRounds> logs;                // one per event played
    u32 placed = 0;                                                        // placement points handed out
    u32 awards = 0;                                                        // titles handed out
    std::array<Award, kAwardKinds> titles{};                               // the first `awards` of them
    std::array<std::array<u16, kMaxContestants>, kMaxRounds> scoreAfter{}; // standings after each round
    std::array<std::array<f32, kMaxContestants>, kMaxRounds> budget{};     // each round's build budget
    std::array<std::array<f32, kMaxContestants>, kMaxRounds> spent{};      // and what the design cost
    std::array<u8, kMaxContestants> pool{};                                // each bot's dealt design pool
};

// Plays a whole bots-only match on the given tuning and seed, without a window.
MatchSummary runHeadlessMatch(const Tuning& tuning, u64 seed, BotKind bots = BotKind::Utility);

const char* phaseName(MatchPhase phase);

} // namespace nuts_bolts::game
