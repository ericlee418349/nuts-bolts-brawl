#pragma once

#include <variant>

#include "Contest/ContestEvents.hpp"
#include "Core/Types.hpp"
#include "Rig/RigEvents.hpp"

namespace nuts_bolts::game {

// Every event an arena sends, for code that keeps events past their tick or must handle each of
// them. Code that only reads some asks for those: ecs::ForEachEvent<FallEvent, BreakEvent>(...).
using GameEvent =
    std::variant<JumpEvent, PartFiredEvent, GrabEvent, BreakEvent, AttachEvent, RigHitEvent, FallEvent,
                 EliminatedEvent, RespawnEvent, FinishEvent, GoalEvent, OwnGoalEvent, GhostDropEvent>;

// The seat an event happened to, or NO_PLAYER when it is nobody's (an own goal).
template <class... Events>
u8 GetEventPlayer(const std::variant<Events...>& event) {
    return std::visit(
        [](const auto& e) {
            if constexpr (requires { e.player; }) {
                return e.player;
            } else {
                return NO_PLAYER;
            }
        },
        event);
}

// The seat that knocked the player off, or NO_PLAYER when nobody did or it is no fall.
template <class... Events>
u8 GetEventKnocker(const std::variant<Events...>& event) {
    const FallEvent* fall = std::get_if<FallEvent>(&event);
    return fall != nullptr && fall->knockout ? fall->knockout->by : NO_PLAYER;
}

} // namespace nuts_bolts::game
