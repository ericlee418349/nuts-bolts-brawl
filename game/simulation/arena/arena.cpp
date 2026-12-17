#include "arena/arena.hpp"

#include <atomic>
#include <utility>

#include "arena/simulation_startup.hpp"
#include "ecs/singleton.hpp"
#include "level/level_components.hpp"
#include "replay/state_hash.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

std::atomic<u64> gArenaSerial{0};

} // namespace

Arena::Arena(const Tuning& tuning, const ArenaOptions& options)
    : physics(physics::PhysicsWorldOwner::Create(Vec2{0.0f, -options.gravity},
                                                 tuning.physics.hitEventThreshold)) {
    RegisterSimulationComponents(world);
    physics::SpawnPhysicsSingletons(world, physics.Id(), static_cast<i32>(tuning.physics.subSteps), 256);
    world.SpawnWith(ActiveTuning{tuning});
    world.SpawnWith(ArenaState{0, options.killY, 1});
    GameEvents events;
    events.events.reserve(options.eventCapacity);
    world.SpawnWith(std::move(events));
    AddSimulationSystems(scheduler, options);
    serial = gArenaSerial.fetch_add(1, std::memory_order_relaxed) + 1;
}

void Arena::Step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / ecs::GetSingleton<ActiveTuning>(world).value.physics.tickHz;
    scheduler.Tick(world, ecs::TickContext{tick, dt, inputs});
    ++tick;
}

u64 Arena::ComputeStateHash() {
    return ComputeSimulationHash(world);
}

ecs::Entity AddStaticBox(Arena& arena, Vec2 center, Vec2 halfSize, f32 friction, f32 angle) {
    return SpawnStaticBox(arena.world, StaticBoxDef{center, halfSize, friction, 0.0f, angle});
}

} // namespace nuts_bolts::game
