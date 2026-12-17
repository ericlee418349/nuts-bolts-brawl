#include "match/match.hpp"

#include <algorithm>
#include <array>
#include <span>

#include "arena/event_arena.hpp"
#include "bot/bot.hpp"
#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "event/event_components.hpp"
#include "match/awards.hpp"
#include "match/bot_seats.hpp"
#include "match/commands.hpp"
#include "match/feeds.hpp"
#include "match/highlight.hpp"
#include "match/market.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "match/match_systems.hpp"
#include "match/phases/phases.hpp"
#include "match/standings.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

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
    const f32 dt = 1.0f / matchTuning(world).physics.tickHz;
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
    return matchState(world);
}

MatchStage& MatchFlow::stage() {
    return matchStage(world);
}

MatchPlayer& MatchFlow::player(u32 seat) {
    return *world.get<MatchPlayer>(seats_[seat % kMaxContestants]);
}

u32 MatchFlow::people() {
    return matchState(world).people;
}

u8 MatchFlow::screenSeat() {
    return matchState(world).screen;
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

} // namespace nuts_bolts::game
