#pragma once

#include <cstddef>

#include "event/events.hpp"

namespace nuts_bolts::game {

// What the last-one-standing contests (ring, sumo) share: a fall costs a life, and no lives is out.

// ContestRules::onFall: credits the attacker with a knockout; false once the last life is gone.
bool loseLife(ecs::World& w, Contestant& c, u8 attacker);
// One contestant (or none) is left standing.
bool isLastStanding(ecs::World& w);
bool hasSurvivedLonger(const Contestant& a, const Contestant& b);
void describeLives(const Contestant& c, char* out, std::size_t size);

} // namespace nuts_bolts::game
