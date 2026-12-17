#include "Match/Phases/MatchPhases.hpp"

#include "Core/InputFrame.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchCommands.hpp"
#include "Match/MatchComponents.hpp"

namespace nuts_bolts::game {

void EnterFinal(ecs::World& w) {
    GetMatchState(w).timer = FINAL_SECONDS;
}

void TickFinal(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    bool shouldLeave = false;
    ForEachSeat(w, [&](MatchPlayer& mp) {
        const InputFrame now = ctx.GetInput(mp.player);
        shouldLeave =
            shouldLeave || (mp.isHuman != 0 && IsJustPressed(now, mp.lastFrame, GetActionButton(0)));
    });
    for (const MatchCommand& c : GetCommands(w)) {
        shouldLeave = shouldLeave || (c.type == MatchCommandType::Continue && GetPeopleMask(w) != 0);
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
