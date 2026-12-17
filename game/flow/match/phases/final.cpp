#include "match/phases/phases.hpp"

#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/commands.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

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
