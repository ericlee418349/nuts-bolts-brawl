#include "input/player_input.hpp"

#include "ecs/world.hpp"

namespace nuts_bolts::input {

void readPlayerInputSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<PlayerInput>().each([&](ecs::Entity, PlayerInput& in) {
        in.prev = in.now;
        in.now = ctx.input(in.player);
    });
}

} // namespace nuts_bolts::input
