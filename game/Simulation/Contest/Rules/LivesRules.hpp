#pragma once

#include <cstddef>

#include "Contest/ContestRules.hpp"

namespace nuts_bolts::game {

// What the last-one-standing contests (ring, sumo) share: a fall costs a life, and no lives is out.

// ContestRules::onFall: credits the attacker with a knockout; false once the last life is gone.
bool LoseLife(ecs::World& w, Contestant& c, u8 attacker);
// One contestant (or none) is left standing.
bool IsLastStanding(ecs::World& w);
bool HasSurvivedLonger(const Contestant& a, const Contestant& b);
void DescribeLives(const Contestant& c, char* out, std::size_t size);

} // namespace nuts_bolts::game
