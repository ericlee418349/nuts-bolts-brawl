#include "event/event_systems.hpp"

#include <algorithm>
#include <array>

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/game_events.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;

constexpr f32 kMinFlightSeconds = 1.2f; // shorter hops are not flights

// A flight counts when the rig lands: falling out of the world is not flying.
void trackFlight(Contestant& c, const Rig& rig, f32 dt) {
    if (rig.isGrounded == 0) {
        c.airborneSeconds += dt;
        return;
    }
    if (c.airborneSeconds >= kMinFlightSeconds) {
        c.longestAirSeconds = std::max(c.longestAirSeconds, c.airborneSeconds);
    }
    c.airborneSeconds = 0.0f;
}

} // namespace

void updateContestantLifeSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = getActiveTuning(w);
    const ContestRules& rules = getContestRules(getContestClock(w).contest);
    // Copied: falls and respawns below are structural changes.
    const bool isLive = isContestLive(getContestClock(w));
    const bool isOver = getContestClock(w).isEnded != 0;
    // Collect first: falls and respawns create and destroy entities.
    std::array<ecs::Entity, kMaxContestants> list{};
    u32 n = 0;
    w.query<Contestant>().each([&](ecs::Entity e, const Contestant&) {
        if (n < list.size()) {
            list[n++] = e;
        }
    });
    const u64 memoryTicks = static_cast<u64>(t.lastHitMemorySeconds * t.physics.tickHz);
    for (u32 i = 0; i < n; ++i) {
        Contestant& c = *w.get<Contestant>(list[i]);
        if (w.isAlive(c.rig)) {
            const Rig& rig = *w.get<Rig>(c.rig);
            if (rig.needsRespawn == 0) {
                if (isLive) {
                    trackFlight(c, rig, ctx.dt);
                }
                continue;
            }
            const u8 attacker = rig.lastHitBy != kNoPlayer && rig.lastHitBy != c.player &&
                                        ctx.tick - rig.lastHitTick <= memoryTicks
                                    ? rig.lastHitBy
                                    : kNoPlayer;
            const Vec2 at = w.get<Pose>(c.rig)->position;
            const u8 hitPart = rig.lastHitPart;
            destroyAssembly(w, c.rig);
            Contestant& fallen = *w.get<Contestant>(list[i]); // re-fetch after the structural change
            fallen.rig = ecs::Entity{};
            fallen.airborneSeconds = 0.0f;
            if (isLive) { // a tumble in the countdown or the outro costs nothing
                ++fallen.falls;
                u8 cause = kNoPart;
                if (Contestant* by = attacker != kNoPlayer ? findContestant(w, attacker) : nullptr) {
                    ++by->knockouts;
                    cause = w.isAlive(by->rig) ? hitPart : kTrapFall; // a ghost's trap, not its rig
                }
                pushGameEvent(w, GameEvent{GameEventType::Fall, fallen.player, at, attacker, cause});
            }
            const bool canRespawn = !isLive || rules.onFall(w, fallen, attacker);
            Contestant& after = *w.get<Contestant>(list[i]);
            if (canRespawn) {
                after.respawnTimer = t.respawnDelay;
            } else {
                after.isEliminated = 1;
                pushGameEvent(w, GameEvent{GameEventType::Eliminated, after.player, at});
            }
            continue;
        }
        if (c.isEliminated != 0 || isOver) {
            continue;
        }
        c.respawnTimer -= ctx.dt;
        if (c.respawnTimer <= 0.0f) {
            const SpawnPoint at = rules.respawnPoint(w, c);
            const ecs::Entity rig = spawnRig(w, c.design, c.player, Vec2{at.x, at.groundY}, at.groundY);
            Contestant& back = *w.get<Contestant>(list[i]);
            back.rig = rig;
            pushGameEvent(w, GameEvent{GameEventType::Respawn, back.player, Vec2{at.x, at.groundY}});
        }
    }
}

} // namespace nuts_bolts::game
