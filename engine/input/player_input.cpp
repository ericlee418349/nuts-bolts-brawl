#include "input/player_input.hpp"

#include "ecs/world.hpp"

namespace prosthetic::input {

void readPlayerInputSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<PlayerInput>().each([&](ecs::Entity, PlayerInput& in) {
        in.prev = in.now;
        in.now = ctx.input(in.player);
    });
}

} // namespace prosthetic::input
