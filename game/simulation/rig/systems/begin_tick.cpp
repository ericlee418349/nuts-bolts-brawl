#include "rig/rig_systems.hpp"

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

void beginTickSystem(ecs::World& w, const ecs::TickContext& ctx) {
    ecs::singleton<GameEvents>(w).events.clear();
    ecs::singleton<ArenaState>(w).tick = ctx.tick;
}

} // namespace nuts_bolts::game
