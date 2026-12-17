#include "Arena/Arena.hpp"

#include <atomic>

#include "Arena/SimulationStartup.hpp"
#include "Ecs/Singleton.hpp"
#include "Level/LevelComponents.hpp"
#include "Replay/StateHash.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

namespace {

std::atomic<u64> gArenaSerial{0};

} // namespace

Arena::Arena(const Tuning& tuning, const ArenaOptions& options)
    : physics(physics::PhysicsWorldOwner::Create(Vec2{0.0f, -options.gravity},
                                                 tuning.physics.hitEventThreshold)) {
    RegisterSimulationComponents(world);
    RegisterSimulationEvents(events);
    ecs::AttachEventWorld(world, events, options.eventCapacity);
    physics::SpawnPhysicsWorld(world, physics.Id(), static_cast<i32>(tuning.physics.subSteps), 256);
    world.SpawnWith(ActiveTuning{tuning});
    world.SpawnWith(ArenaState{0, options.killY, 1});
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
