#include "match/phases/phases.hpp"

#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "match/commands.hpp"
#include "match/highlight.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "replay/replay_components.hpp"

namespace nuts_bolts::game {

void enterHighlight(ecs::World& w) {
    MatchState& s = getMatchState(w);
    HighlightReel& reel = ecs::getSingleton<HighlightReel>(w);
    const InputLog& log = ecs::getSingleton<InputLog>(getMatchStage(w).arena->world);
    // Only for a person watching; bots-only matches (the balance tools) go straight on.
    if (getPeopleMask(w) == 0 || !pickHighlight(reel, static_cast<u32>(log.ticks.size()))) {
        s.nextPhase = MatchPhase::Results;
        return;
    }
    ++reel.serial;
    s.timer = getHighlightSeconds(reel);
}

void tickHighlight(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    s.timer -= ctx.dt;
    for (const MatchCommand& c : getCommands(w)) {
        if (c.type == MatchCommandType::Continue) {
            s.timer = 0.0f;
        }
    }
    if (s.timer <= 0.0f) {
        s.nextPhase = MatchPhase::Results;
    }
}

} // namespace nuts_bolts::game
