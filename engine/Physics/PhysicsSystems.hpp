#pragma once

#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "Ecs/Scheduler.hpp"
#include "Physics/PhysicsComponents.hpp"

namespace nuts_bolts::physics {

// Owns one Box2D world (RAII, move-only). The ECS World only stores its id in the
// PhysicsWorld singleton, so the World stays plain data and the owner decides lifetime.
class PhysicsWorldOwner {
public:
    // Creates a world with the given gravity. Sleeping is off: bodies of a rig must react to
    // input every tick, and a sleeping island would make driving a part depend on timing.
    // Hit events fire for approach speeds above hitThreshold (m/s).
    static PhysicsWorldOwner Create(Vec2 gravity, f32 hitThreshold);

    PhysicsWorldOwner(PhysicsWorldOwner&& o) noexcept;
    PhysicsWorldOwner& operator=(PhysicsWorldOwner&& o) noexcept;
    PhysicsWorldOwner(const PhysicsWorldOwner&) = delete;
    PhysicsWorldOwner& operator=(const PhysicsWorldOwner&) = delete;
    ~PhysicsWorldOwner();

    [[nodiscard]] b2WorldId Id() const { return _id; }

private:
    explicit PhysicsWorldOwner(b2WorldId id) : _id(id) {}
    b2WorldId _id;
};

// Spawns the PhysicsWorld singleton. The World needs an event World (ecs::AttachEventWorld).
void SpawnPhysicsWorld(ecs::World& w, b2WorldId world, i32 subSteps, u32 hitCapacity);

// Physics phase: steps Box2D by ctx.dt, then replaces the last step's HitEvents with this one's
// (dropping those past PhysicsWorld::hitCapacity).
void StepPhysicsSystem(ecs::World& w, const ecs::TickContext& ctx);
// Physics phase, after the step: writes every RigidBody's transform into its Pose.
void SyncPoseSystem(ecs::World& w, const ecs::TickContext& ctx);
// Adds both systems to the Physics phase, step first.
void AddPhysicsSystems(ecs::Scheduler& s);

// Destroys the entity's Box2D body (and with it its shapes and joints), then the entity.
// Not for use during iteration.
void DestroyBodyEntity(ecs::World& w, ecs::Entity e);

// Pose of a body straight from Box2D (for spawning, before the first readback).
Pose ReadPose(b2BodyId body);

} // namespace nuts_bolts::physics
