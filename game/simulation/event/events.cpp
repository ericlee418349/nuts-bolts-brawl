#include "event/events.hpp"

#include <algorithm>
#include <array>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/rules/event_rule_table.hpp"

namespace nuts_bolts::game {

namespace {

// In EventId order.
constexpr std::array<const EventRules*, kEventCount> kRules{&kBridgeRules, &kRingRules, &kHeistRules,
                                                            &kSumoRules, &kHillRules};

} // namespace

const EventRules& eventRules(EventId id) {
    return *kRules[static_cast<u32>(id) % kEventCount];
}

EventClock& eventClock(ecs::World& w) {
    return ecs::singleton<EventClock>(w);
}

Contestant* findContestant(ecs::World& w, u8 player) {
    Contestant* found = nullptr;
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        if (c.player == player) {
            found = &c;
        }
    });
    return found;
}

f32 eventTimeLimit(const Tuning& t, const EventClock& clock) {
    if (clock.firstFinishTime < 0.0f) {
        return t.durations.event;
    }
    return std::min(t.durations.event, clock.firstFinishTime + t.durations.finishRush);
}

} // namespace nuts_bolts::game
