#include "match/phases/phases.hpp"

#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/commands.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

void enterFinal(ecs::World& w) {
    getMatchState(w).timer = kFinalSeconds;
}

void tickFinal(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    bool shouldLeave = false;
    forEachSeat(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.getInput(mp.player);
        shouldLeave =
            shouldLeave || (mp.isHuman != 0 && isJustPressed(now, mp.lastFrame, getActionButton(0)));
    });
    for (const MatchCommand& c : getCommands(w)) {
        shouldLeave = shouldLeave || (c.type == MatchCommandType::Continue && getPeopleMask(w) != 0);
    }
    s.timer -= ctx.dt;
    const bool hasHuman = s.isBotsOnly == 0;
    if (shouldLeave || (s.timer <= 0.0f && (hasHuman || s.isLooping != 0))) {
        s.nextPhase = MatchPhase::Lobby;
        if (s.isBotsOnly != 0) {
            ++s.seed; // a different match next time round
        }
    }
}

} // namespace nuts_bolts::game
