#pragma once

#include "Contest/ContestRules.hpp"

namespace nuts_bolts::game {

// One table of rules per contest, each defined in the file of its contest. A new contest adds its
// file, a line here and a line in ContestRules.cpp.
extern const ContestRules BRIDGE_RULES;
extern const ContestRules RING_RULES;
extern const ContestRules HEIST_RULES;
extern const ContestRules SUMO_RULES;
extern const ContestRules HILL_RULES;

// ContestRules::onFall for contests where a fall only costs time.
inline bool AllowRespawn(ecs::World&, Contestant&, u8) {
    return true;
}

} // namespace nuts_bolts::game
