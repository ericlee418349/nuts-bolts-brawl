#include "event/rules/lives.hpp"

#include <cstddef>
#include <cstdio>

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

bool loseLife(ecs::World& w, Contestant& c, u8 attacker) {
    if (c.lives > 0) {
        --c.lives;
    }
    if (attacker != kNoPlayer) {
        if (Contestant* a = findContestant(w, attacker)) {
            ++a->kos;
        }
    }
    if (c.lives > 0) {
        return true;
    }
    c.eliminatedOrder = ++eventClock(w).eliminations;
    return false;
}

bool lastStanding(ecs::World& w) {
    u32 total = 0;
    u32 standing = 0;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        ++total;
        standing += c.eliminated == 0 ? 1u : 0u;
    });
    return total > 1 && standing <= 1;
}

bool survivedLonger(const Contestant& a, const Contestant& b) {
    if (a.eliminated != b.eliminated) {
        return a.eliminated == 0;
    }
    if (a.eliminated != 0) {
        return a.eliminatedOrder > b.eliminatedOrder; // out later = better
    }
    if (a.lives != b.lives) {
        return a.lives > b.lives;
    }
    return a.kos > b.kos;
}

void describeLives(const Contestant& c, char* out, std::size_t size) {
    if (c.eliminated != 0) {
        std::snprintf(out, size, "OUT  KO %u", static_cast<unsigned>(c.kos));
    } else {
        std::snprintf(out, size, "LIVES %u  KO %u", static_cast<unsigned>(c.lives),
                      static_cast<unsigned>(c.kos));
    }
}

} // namespace nuts_bolts::game
