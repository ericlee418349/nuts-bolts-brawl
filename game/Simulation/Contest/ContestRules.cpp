#include "Contest/ContestRules.hpp"

#include <algorithm>
#include <array>

#include "Contest/ContestComponents.hpp"
#include "Contest/Rules/ContestRuleTable.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

namespace {

// In ContestType order.
constexpr std::array<const ContestRules*, CONTEST_COUNT> RULES{&BRIDGE_RULES, &RING_RULES, &HEIST_RULES,
                                                               &SUMO_RULES, &HILL_RULES};

} // namespace

const ContestRules& GetContestRules(ContestType contest) {
    return *RULES[static_cast<u32>(contest) % CONTEST_COUNT];
}

ContestClock& GetContestClock(ecs::World& w) {
    return ecs::GetSingleton<ContestClock>(w);
}

Contestant* FindContestant(ecs::World& w, u8 player) {
    Contestant* found = nullptr;
    w.Query<Contestant>().Each([&](ecs::Entity, Contestant& c) {
        if (c.player == player) {
            found = &c;
        }
    });
    return found;
}

f32 GetContestTimeLimit(const Tuning& t, const ContestClock& clock) {
    if (clock.firstFinishTime < 0.0f) {
        return t.durations.event;
    }
    return std::min(t.durations.event, clock.firstFinishTime + t.durations.finishRush);
}

} // namespace nuts_bolts::game
