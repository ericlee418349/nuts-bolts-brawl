#include "event/event_components.hpp"

#include "ecs/world.hpp"

namespace nuts_bolts::game {

void registerContestComponents(ecs::World& w) {
    w.registerComponent<Contestant>("Contestant");
    w.registerComponent<ContestClock>("EventClock");
    w.registerComponent<KinematicPath>("KinematicPath");
    w.registerComponent<Ball>("Ball");
    w.registerComponent<RingState>("RingState");
    w.registerComponent<SumoState>("SumoState");
    w.registerComponent<HeistState>("HeistState");
    w.registerComponent<HillState>("HillState");
    w.registerComponent<Boulder>("Boulder");
    w.registerComponent<Ghost>("Ghost");
    w.registerComponent<GhostHazard>("GhostHazard");
}

} // namespace nuts_bolts::game
