#pragma once

#include "event/events.hpp"

namespace nuts_bolts::game {

// One table of rules per contest, each defined in the file of its contest. A new contest adds its
// file, a line here and a line in events.cpp.
extern const ContestRules kBridgeRules;
extern const ContestRules kRingRules;
extern const ContestRules kHeistRules;
extern const ContestRules kSumoRules;
extern const ContestRules kHillRules;

// ContestRules::onFall for contests where a fall only costs time.
inline bool allowRespawn(ecs::World&, Contestant&, u8) {
    return true;
}

} // namespace nuts_bolts::game
