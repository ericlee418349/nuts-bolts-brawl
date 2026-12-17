#pragma once

#include <span>

#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// One place where rigs play: an ECS World, the World of its events, its Scheduler and the Box2D
// world it simulates.
// The build bench gives every player one (a test-drive sandbox); a match contest uses one.
// Stepping only reads InputFrames, so a recorded input sequence replays it exactly.

struct ArenaOptions {
    f32 gravity;                         // m/s^2, downwards
    f32 killY = -30.0f;                  // bodies below this left the world
    u32 eventCapacity = ecs::MAX_EVENTS; // per tick
    // Runs the contest systems as well as the rig's (CreateContestArena sets it); mutator is the
    // contest's, for the systems only one mutator needs.
    bool hasContest = false;
    Mutator mutator = Mutator::None;
};

struct Arena {
    // Member order: the Box2D world outlives the ECS World that refers to it.
    physics::PhysicsWorldOwner physics;
    ecs::World world;
    // What happened this tick (Arena/GameEvents.hpp): readable after Step, until the next one.
    ecs::World events;
    ecs::Scheduler scheduler;
    u64 tick = 0;
    // Different for every Arena the process makes (not part of the simulation): a view tells a
    // new arena from a freed one that happened to sit at the same address.
    u64 serial = 0;

    Arena(const Tuning& tuning, const ArenaOptions& options);

    // Runs one tick with one InputFrame per player.
    void Step(std::span<const InputFrame> inputs);
    // ComputeSimulationHash of the World (Replay/StateHash.hpp).
    u64 ComputeStateHash();
};

// Adds a static box (centre, half size) to the level.
ecs::Entity AddStaticBox(Arena& arena, Vec2 center, Vec2 halfSize, f32 friction = 0.9f, f32 angle = 0.0f);

} // namespace nuts_bolts::game
