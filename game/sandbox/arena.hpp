#pragma once

#include <span>

#include "blueprint/blueprint.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// One place where rigs play: an ECS World, its Scheduler and the Box2D world it simulates.
// The build bench gives every player one (a test-drive sandbox); a match event uses one.
// Stepping only reads InputFrames, so a recorded input sequence replays it exactly.

// Tag: static level geometry; StaticBox gives its drawn shape.
struct Terrain {};
struct StaticBox {
    Vec2 halfSize;
    f32 angle;
};

struct ArenaOptions {
    f32 gravity;        // m/s^2, downwards
    f32 killY = -30.0f; // bodies below this left the world
    u32 eventCapacity = 256;
};

struct Arena {
    // Member order: the Box2D world outlives the ECS World that refers to it.
    physics::PhysicsWorldOwner physics;
    ecs::World world;
    ecs::Scheduler scheduler;
    u64 tick = 0;
    // Different for every Arena the process makes (not part of the simulation): a view tells a
    // new arena from a freed one that happened to sit at the same address.
    u64 serial = 0;

    Arena(const Tuning& tuning, const ArenaOptions& options);

    // Runs one tick with one InputFrame per player.
    void step(std::span<const InputFrame> inputs);
    // Hash of every Pose in query order, Box2D's own state hash and the event's rules state
    // (clock, contestants, ghosts, ring and heist).
    u64 stateHash();
};

// Arena::stateHash for code that has only the World (Record phase systems).
u64 simulationHash(ecs::World& w);

// Adds a static box (centre, half size) to the level.
ecs::Entity addStaticBox(Arena& arena, Vec2 center, Vec2 halfSize, f32 friction = 0.9f, f32 angle = 0.0f);

// Registers every simulation component in a fixed order (ids must not depend on which
// translation unit runs first).
void registerSimulationComponents(ecs::World& w);

} // namespace prosthetic::game
