#include "physics/physics_systems.hpp"

#include <cstdint>
#include <mutex>
#include <utility>

#include "core/assert.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"

namespace nuts_bolts::physics {

void RegisterPhysicsComponents(ecs::World& w) {
    w.RegisterComponent<PhysicsWorld>("PhysicsWorld");
    w.RegisterComponent<RigidBody>("RigidBody");
    w.RegisterComponent<Pose>("Pose");
    w.RegisterComponent<PhysicsEvents>("PhysicsEvents");
}

void* ToUserData(ecs::Entity e) {
    // Entity bits are never 0 for a live entity, so nullptr keeps meaning "no entity".
    // Box2D user data is a pointer; the entity bits ride in it and are never dereferenced.
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(e.bits)); // NOLINT(performance-no-int-to-ptr)
}

ecs::Entity GetEntityFromUserData(void* data) {
    return ecs::Entity{static_cast<u32>(reinterpret_cast<std::uintptr_t>(data))};
}

ecs::Entity GetBodyEntity(b2BodyId body) {
    return b2Body_IsValid(body) ? GetEntityFromUserData(b2Body_GetUserData(body)) : ecs::Entity{};
}

namespace {

// Box2D keeps every world in one global table; creating and destroying worlds is not
// thread-safe. Batch simulation runs one World per thread, so those two calls take a lock
// (stepping a world stays lock-free: worlds share nothing else).
std::mutex& GetWorldTableMutex() {
    static std::mutex m;
    return m;
}

void DestroyWorld(b2WorldId id) {
    const std::lock_guard<std::mutex> lock(GetWorldTableMutex());
    if (b2World_IsValid(id)) {
        b2DestroyWorld(id);
    }
}

} // namespace

ecs::Entity GetBodyEntity(b2ShapeId shape) {
    return b2Shape_IsValid(shape) ? GetBodyEntity(b2Shape_GetBody(shape)) : ecs::Entity{};
}

PhysicsWorldOwner PhysicsWorldOwner::Create(Vec2 gravity, f32 hitThreshold) {
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = ToB2(gravity);
    def.enableSleep = false;
    def.hitEventThreshold = hitThreshold;
    def.workerCount = 1; // single-threaded keeps the step order fixed (spec: no MT scheduling)
    const std::lock_guard<std::mutex> lock(GetWorldTableMutex());
    return PhysicsWorldOwner(b2CreateWorld(&def));
}

PhysicsWorldOwner::PhysicsWorldOwner(PhysicsWorldOwner&& o) noexcept
    : _id(std::exchange(o._id, b2_nullWorldId)) {}

PhysicsWorldOwner& PhysicsWorldOwner::operator=(PhysicsWorldOwner&& o) noexcept {
    if (this != &o) {
        DestroyWorld(_id);
        _id = std::exchange(o._id, b2_nullWorldId);
    }
    return *this;
}

PhysicsWorldOwner::~PhysicsWorldOwner() {
    DestroyWorld(_id);
}

void SpawnPhysicsSingletons(ecs::World& w, b2WorldId world, i32 subSteps, u32 hitCapacity) {
    w.SpawnWith(PhysicsWorld{world, subSteps});
    PhysicsEvents events;
    events.hits.reserve(hitCapacity);
    w.SpawnWith(std::move(events));
}

void StepPhysicsSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const PhysicsWorld& pw = ecs::GetSingleton<PhysicsWorld>(w);
    PhysicsEvents& events = ecs::GetSingleton<PhysicsEvents>(w);
    events.hits.clear();
    b2World_Step(pw.id, ctx.dt, pw.subSteps);
    const b2ContactEvents contacts = b2World_GetContactEvents(pw.id);
    for (int i = 0; i < contacts.hitCount; ++i) {
        if (events.hits.size() == events.hits.capacity()) {
            break; // never allocate mid-match; a flood of hits in one step is not worth keeping
        }
        const b2ContactHitEvent& h = contacts.hitEvents[i];
        events.hits.push_back(HitEvent{GetBodyEntity(h.shapeIdA), GetBodyEntity(h.shapeIdB), h.shapeIdA,
                                       h.shapeIdB, Vec2{h.point.x, h.point.y}, ToVec2(h.normal),
                                       h.approachSpeed});
    }
}

Pose ReadPose(b2BodyId body) {
    const b2WorldTransform xf = b2Body_GetTransform(body);
    return Pose{Vec2{static_cast<f32>(xf.p.x), static_cast<f32>(xf.p.y)}, b2Rot_GetAngle(xf.q)};
}

void SyncPoseSystem(ecs::World& w, const ecs::TickContext&) {
    w.Query<RigidBody, Pose>().Each(
        [](ecs::Entity, const RigidBody& rb, Pose& pose) { pose = ReadPose(rb.id); });
}

void AddPhysicsSystems(ecs::Scheduler& s) {
    s.Add(ecs::Phase::Physics, "StepPhysics", &StepPhysicsSystem);
    s.Add(ecs::Phase::Physics, "SyncPose", &SyncPoseSystem);
}

void DestroyBodyEntity(ecs::World& w, ecs::Entity e) {
    if (const RigidBody* rb = w.Get<RigidBody>(e); rb != nullptr && b2Body_IsValid(rb->id)) {
        b2DestroyBody(rb->id);
    }
    w.Destroy(e);
}

} // namespace nuts_bolts::physics
