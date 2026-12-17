#include "Contest/Rules/LivesRules.hpp"

#include <cstddef>
#include <cstdio>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/World.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

bool LoseLife(ecs::World& w, Contestant& c, u8 attacker) {
    if (c.lives > 0) {
        --c.lives;
    }
    if (attacker != NO_PLAYER) {
        if (Contestant* a = FindContestant(w, attacker)) {
            ++a->ringKnockouts;
        }
    }
    if (c.lives > 0) {
        return true;
    }
    c.eliminatedOrder = ++GetContestClock(w).eliminations;
    return false;
}

bool IsLastStanding(ecs::World& w) {
    u32 total = 0;
    u32 standing = 0;
    w.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        ++total;
        standing += c.isEliminated == 0 ? 1u : 0u;
    });
    return total > 1 && standing <= 1;
}

bool HasSurvivedLonger(const Contestant& a, const Contestant& b) {
    if (a.isEliminated != b.isEliminated) {
        return a.isEliminated == 0;
    }
    if (a.isEliminated != 0) {
        return a.eliminatedOrder > b.eliminatedOrder; // out later = better
    }
    if (a.lives != b.lives) {
        return a.lives > b.lives;
    }
    return a.ringKnockouts > b.ringKnockouts;
}

void DescribeLives(const Contestant& c, char* out, std::size_t size) {
    if (c.isEliminated != 0) {
        std::snprintf(out, size, "OUT  KO %u", static_cast<unsigned>(c.ringKnockouts));
    } else {
        std::snprintf(out, size, "LIVES %u  KO %u", static_cast<unsigned>(c.lives),
                      static_cast<unsigned>(c.ringKnockouts));
    }
}

} // namespace nuts_bolts::game
