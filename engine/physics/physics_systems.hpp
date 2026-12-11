#pragma once

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "physics/physics_components.hpp"

namespace prosthetic::physics {

// Owns one Box2D world (RAII, move-only). The ECS World only stores its id in the
// PhysicsWorld singleton, so the World stays plain data and the owner decides lifetime.
class PhysicsWorldOwner {
public:
    // Creates a world with the given gravity. Sleeping is off: bodies of a rig must react to
    // input every tick, and a sleeping island would make driving a part depend on timing.
    // Hit events fire for approach speeds above hitThreshold (m/s).
    static PhysicsWorldOwner create(Vec2 gravity, f32 hitThreshold);

    PhysicsWorldOwner(PhysicsWorldOwner&& o) noexcept;
    PhysicsWorldOwner& operator=(PhysicsWorldOwner&& o) noexcept;
    PhysicsWorldOwner(const PhysicsWorldOwner&) = delete;
    PhysicsWorldOwner& operator=(const PhysicsWorldOwner&) = delete;
    ~PhysicsWorldOwner();

    [[nodiscard]] b2WorldId id() const { return id_; }

private:
    explicit PhysicsWorldOwner(b2WorldId id) : id_(id) {}
    b2WorldId id_;
};

// Spawns the PhysicsWorld and PhysicsEvents singletons.
void spawnPhysicsSingletons(ecs::World& w, b2WorldId world, i32 subSteps, u32 hitCapacity);

// Physics phase: steps Box2D by ctx.dt, then copies this step's hit events into
// PhysicsEvents (dropping events past its reserved capacity rather than allocating).
void physicsStepSystem(ecs::World& w, const ecs::TickContext& ctx);
// Physics phase, after the step: writes every RigidBody's transform into its Pose.
void poseReadbackSystem(ecs::World& w, const ecs::TickContext& ctx);
// Adds both systems to the Physics phase, step first.
void addPhysicsSystems(ecs::Scheduler& s);

// Destroys the entity's Box2D body (and with it its shapes and joints), then the entity.
// Not for use during iteration.
void destroyBodyEntity(ecs::World& w, ecs::Entity e);

// Pose of a body straight from Box2D (for spawning, before the first readback).
Pose readPose(b2BodyId body);

} // namespace prosthetic::physics
