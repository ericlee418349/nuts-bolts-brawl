#include "Match/Phases/MatchPhases.hpp"

#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchCommands.hpp"
#include "Match/MatchComponents.hpp"
#include "Replay/ReplayComponents.hpp"

namespace nuts_bolts::game {

void EnterHighlight(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    HighlightReel& reel = ecs::GetSingleton<HighlightReel>(w);
    const InputLog& log = ecs::GetSingleton<InputLog>(GetMatchStage(w).arena->world);
    // Only for a person watching; bots-only matches (the balance tools) go straight on.
    if (GetPeopleMask(w) == 0 || !PickHighlight(reel, static_cast<u32>(log.ticks.size()))) {
        s.nextPhase = MatchPhase::Results;
        return;
    }
    ++reel.serial;
    s.timer = GetHighlightSeconds(reel);
}

void TickHighlight(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    s.timer -= ctx.dt;
    for (const MatchCommand& c : GetCommands(w)) {
        if (c.type == MatchCommandType::Continue) {
            s.timer = 0.0f;
        }
    }
    if (s.timer <= 0.0f) {
        s.nextPhase = MatchPhase::Results;
    }
}

} // namespace nuts_bolts::game
