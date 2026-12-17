#include "input/player_input.hpp"

#include "ecs/world.hpp"

namespace nuts_bolts::input {

void ReadPlayerInputSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.Query<PlayerInput>().Each([&](ecs::Entity, PlayerInput& in) {
        in.previous = in.current;
        in.current = ctx.GetInput(in.player);
    });
}

} // namespace nuts_bolts::input
