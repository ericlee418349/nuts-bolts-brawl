#include "rig/rig_systems.hpp"

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

void BeginTickSystem(ecs::World& w, const ecs::TickContext& ctx) {
    ecs::GetSingleton<GameEvents>(w).events.clear();
    ecs::GetSingleton<ArenaState>(w).tick = ctx.tick;
}

} // namespace nuts_bolts::game
