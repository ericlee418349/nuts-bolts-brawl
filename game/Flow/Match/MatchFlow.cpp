#include "Match/MatchFlow.hpp"

#include <algorithm>
#include <array>
#include <span>

#include "Arena/ContestArena.hpp"
#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Match/Awards.hpp"
#include "Match/BotSeats.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/Market.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchCommands.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchFeeds.hpp"
#include "Match/MatchSystems.hpp"
#include "Match/Phases/MatchPhases.hpp"
#include "Match/Standings.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

MatchFlow::MatchFlow(const Tuning& tuning, const MatchOptions& options)
    : _players(std::min(options.playerCount, MAX_CONTESTANTS)) {
    world.RegisterComponent<MatchPlayer>("MatchPlayer");
    world.RegisterComponent<BotBrain>("BotBrain");
    world.RegisterComponent<MatchState>("MatchState");
    world.RegisterComponent<MatchStage>("MatchStage");
    world.RegisterComponent<MatchSettings>("MatchSettings");
    world.RegisterComponent<MatchFrames>("MatchFrames");
    world.RegisterComponent<MatchFeed>("MatchFeed");
    world.RegisterComponent<EffectFeed>("EffectFeed");
    world.RegisterComponent<SoundFeed>("SoundFeed");
    world.RegisterComponent<MatchCommands>("MatchCommands");
    world.RegisterComponent<MarketState>("MarketState");
    world.RegisterComponent<AwardState>("AwardState");
    world.RegisterComponent<HighlightReel>("HighlightReel");
    world.SpawnWith(MarketState{});
    world.SpawnWith(AwardState{});
    world.SpawnWith(HighlightReel{});
    world.SpawnWith(MatchFeed{});
    world.SpawnWith(EffectFeed{});
    world.SpawnWith(SoundFeed{});
    world.SpawnWith(MatchCommands{});
    world.SpawnWith(MatchSettings{tuning, _players, std::nullopt});
    world.SpawnWith(MatchFrames{});
    world.SpawnWith(MatchStage{});
    MatchState s{};
    s.phase = MatchPhase::Lobby;
    s.nextPhase = MatchPhase::Lobby;
    s.rounds = static_cast<u8>(std::clamp(options.rounds, 1u, MAX_ROUNDS));
    s.isLooping = options.isLooping ? 1 : 0;
    s.isBotsOnly = options.isBotsOnly ? 1 : 0;
    s.peopleCount =
        options.isBotsOnly ? u8{0} : static_cast<u8>(std::clamp(options.peopleCount, 1u, _players));
    s.botType = options.bots;
    s.seed = options.seed;
    world.SpawnWith(s);
    for (u32 p = 0; p < _players; ++p) {
        MatchPlayer mp{};
        mp.player = static_cast<u8>(p);
        _seats[p] = world.SpawnWith(mp);
    }
    scheduler.Add(MatchFlowPhase::Think, "WriteBotFrames", &WriteBotFramesSystem);
    scheduler.Add(MatchFlowPhase::Flow, "UpdateMatchPhase", &UpdateMatchPhaseSystem);
    EnterLobby(world);
    ChangePhases(world); // the lobby only resets: on to the first brief (or build, bots only)
}

void MatchFlow::Step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / GetMatchTuning(world).physics.tickHz;
    scheduler.Tick(world, ecs::TickContext{tick++, dt, inputs});
}

void MatchFlow::Retune(const Tuning& tuning) {
    ecs::GetSingleton<MatchSettings>(world).pendingTuning = tuning;
}

void MatchFlow::PushCommand(const MatchCommand& c) {
    MatchCommands& queue = ecs::GetSingleton<MatchCommands>(world);
    if (queue.count < queue.items.size()) {
        queue.items[queue.count++] = c;
    }
}

MatchState& MatchFlow::State() {
    return GetMatchState(world);
}

MatchStage& MatchFlow::Stage() {
    return GetMatchStage(world);
}

MatchPlayer& MatchFlow::GetPlayer(u32 seat) {
    return *world.Get<MatchPlayer>(_seats[seat % MAX_CONTESTANTS]);
}

u32 MatchFlow::PeopleCount() {
    return GetMatchState(world).peopleCount;
}

u8 MatchFlow::ScreenSeat() {
    return GetMatchState(world).screenSeat;
}

Ranking MatchFlow::ComputeStandings() {
    const MatchState& s = State();
    std::array<u16, MAX_CONTESTANTS> scores{};
    std::array<u16, MAX_CONTESTANTS> contestPoints{};
    for (u32 p = 0; p < _players; ++p) {
        scores[p] = GetPlayer(p).score;
    }
    const u32 played = std::min<u32>(s.round + 1u, s.rounds);
    for (u32 round = 0; round < played; ++round) {
        for (u32 p = 0; p < _players; ++p) {
            contestPoints[p] = static_cast<u16>(contestPoints[p] + s.results[round].gains[p]);
        }
    }
    std::array<u8, MAX_CONTESTANTS> contestWins{};
    std::array<u8, MAX_CONTESTANTS> lastPlace{};
    for (u32 round = 0; round < played; ++round) {
        const Ranking& rank = s.results[round].ranking;
        for (u32 i = 0; i < rank.count; ++i) {
            const u8 p = rank.order[i];
            contestWins[p] = static_cast<u8>(contestWins[p] + (rank.count > 1 && rank.place[i] == 0 ? 1 : 0));
            if (round + 1u == played) {
                lastPlace[p] = rank.place[i];
            }
        }
    }
    return ComputeFinalRanking(scores, contestPoints, _players, contestWins, lastPlace);
}

} // namespace nuts_bolts::game
