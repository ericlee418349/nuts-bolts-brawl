#include "event/event_components.hpp"

#include "ecs/world.hpp"

namespace nuts_bolts::game {

void RegisterContestComponents(ecs::World& w) {
    w.RegisterComponent<Contestant>("Contestant");
    w.RegisterComponent<ContestClock>("EventClock");
    w.RegisterComponent<KinematicPath>("KinematicPath");
    w.RegisterComponent<Ball>("Ball");
    w.RegisterComponent<RingState>("RingState");
    w.RegisterComponent<SumoState>("SumoState");
    w.RegisterComponent<HeistState>("HeistState");
    w.RegisterComponent<HillState>("HillState");
    w.RegisterComponent<Boulder>("Boulder");
    w.RegisterComponent<Ghost>("Ghost");
    w.RegisterComponent<GhostHazard>("GhostHazard");
}

} // namespace nuts_bolts::game
