#pragma once

#include "event/events.hpp"

namespace nuts_bolts::game {

// One table of rules per event, each defined in the file of its event. A new event adds its
// file, a line here and a line in events.cpp.
extern const EventRules kBridgeRules;
extern const EventRules kRingRules;
extern const EventRules kHeistRules;
extern const EventRules kSumoRules;
extern const EventRules kHillRules;

// EventRules::onFall for events where a fall only costs time.
inline bool alwaysRespawn(ecs::World&, Contestant&, u8) {
    return true;
}

} // namespace nuts_bolts::game
