#pragma once

#include <optional>

#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

// What the contest rules report each tick, for the announcements, the sound and the highlights.
// No rule reads them back. Sent with ecs::SendEvent; player is always who it happened to.

// Who knocked a rig off, and what with.
struct Knockout {
    u8 by;
    HitWeapon weapon;
};

struct FallEvent {
    u8 player;
    Vec2 position;
    std::optional<Knockout> knockout; // none: the rig fell by itself
};

// Out of the contest for good.
struct EliminatedEvent {
    u8 player;
    Vec2 position;
};

struct RespawnEvent {
    u8 player;
    Vec2 position;
};

struct FinishEvent {
    u8 player;
    u8 place; // 1-based
    Vec2 position;
};

struct GoalEvent {
    u8 player;
    Vec2 position;
};

// The ball went in and nobody gets the point.
struct OwnGoalEvent {
    Vec2 position;
};

// A ghost dropped a hazard.
struct GhostDropEvent {
    u8 player;
    Vec2 position;
};

void RegisterContestEvents(ecs::World& events);

} // namespace nuts_bolts::game
