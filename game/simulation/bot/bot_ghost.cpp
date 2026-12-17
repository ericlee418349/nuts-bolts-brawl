#include "bot/bot_think.hpp"

#include <algorithm>
#include <cmath>

#include "bot/bot.hpp"
#include "core/fixed_vector.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "physics/physics_systems.hpp"

namespace nuts_bolts::game {

// A bot ghost floats over a rival and drops whenever it is above them. Rivals are ranked by
// lead (furthest on the bridge, else nearest the middle); each ghost takes a different rank (by
// its order among the ghosts), so three ghosts do not all chase the leader.
InputFrame thinkGhost(ecs::World& w, BotBrain& bot) {
    InputFrame f{};
    const Ghost* ghost = findGhost(w, bot.player);
    if (ghost == nullptr) {
        return f;
    }
    const bool isInRace = isRace(getContestClock(w).contest);
    struct Rival {
        f32 lead;
        Vec2 position;
    };
    FixedVector<Rival, kMaxContestants> rivals;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player == bot.player || !w.isAlive(c.rig) || rivals.isFull()) {
            return;
        }
        const Vec2 p = w.get<physics::Pose>(c.rig)->position;
        rivals.push_back(Rival{isInRace ? p.x : -std::fabs(p.x), p});
    });
    if (rivals.empty()) {
        return f;
    }
    std::sort(rivals.begin(), rivals.end(), [](const Rival& a, const Rival& b) { return a.lead > b.lead; });
    // Rank among the ghosts, not the seat: with two rivals left, seats 1 and 3 would both take
    // rank 1 by seat, while ghost ranks 0 and 1 split them.
    u32 rank = 0;
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) { rank += g.player < bot.player ? 1u : 0u; });
    Vec2 target = rivals[rank % rivals.size()].position;
    if (bot.persona == Persona::Prankster) {
        if (const Contestant* person = findContestant(w, kPersonSeat);
            person != nullptr && w.isAlive(person->rig)) {
            target = w.get<physics::Pose>(person->rig)->position; // haunts the person, whoever leads
        }
    }
    const f32 lead = isInRace ? 1.5f : 0.0f; // drop just ahead of a runner
    f.moveX = steerToward(target.x + lead - ghost->position.x);
    f.moveY = steerToward(target.y + 4.0f - ghost->position.y);
    if (std::fabs(target.x + lead - ghost->position.x) < 0.8f) {
        f.buttons |= getActionButton(0);
    }
    return f;
}

} // namespace nuts_bolts::game
