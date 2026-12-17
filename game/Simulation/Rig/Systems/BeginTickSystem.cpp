#include "Rig/RigSystems.hpp"

#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

void BeginTickSystem(ecs::World& w, const ecs::TickContext& ctx) {
    ecs::GetSingleton<GameEvents>(w).events.clear();
    ecs::GetSingleton<ArenaState>(w).tick = ctx.tick;
}

} // namespace nuts_bolts::game
