#include "match/phases/phases.hpp"

#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/commands.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

void finalEnter(ecs::World& w) {
    matchState(w).timer = kFinalSeconds;
}

void finalTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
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

} // namespace nuts_bolts::game
