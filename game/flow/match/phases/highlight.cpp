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

void highlightEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    HighlightReel& reel = ecs::singleton<HighlightReel>(w);
    const InputLog& log = ecs::singleton<InputLog>(matchStage(w).arena->world);
    // Only for a person watching; bots-only matches (the balance tools) go straight on.
    if (peopleMask(w) == 0 || !pickHighlight(reel, static_cast<u32>(log.ticks.size()))) {
        s.next = MatchPhase::Results;
        return;
    }
    ++reel.serial;
    s.timer = highlightSeconds(reel);
}

void highlightTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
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

} // namespace nuts_bolts::game
