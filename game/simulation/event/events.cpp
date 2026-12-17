#include "event/events.hpp"

#include <algorithm>
#include <array>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/rules/event_rule_table.hpp"

namespace nuts_bolts::game {

namespace {

// In ContestType order.
constexpr std::array<const ContestRules*, kContestCount> kRules{&kBridgeRules, &kRingRules, &kHeistRules,
                                                                &kSumoRules, &kHillRules};

} // namespace

const ContestRules& getContestRules(ContestType contest) {
    return *kRules[static_cast<u32>(contest) % kContestCount];
}

ContestClock& getContestClock(ecs::World& w) {
    return ecs::getSingleton<ContestClock>(w);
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

f32 getContestTimeLimit(const Tuning& t, const ContestClock& clock) {
    if (clock.firstFinishTime < 0.0f) {
        return t.durations.event;
    }
    return std::min(t.durations.event, clock.firstFinishTime + t.durations.finishRush);
}

} // namespace nuts_bolts::game
