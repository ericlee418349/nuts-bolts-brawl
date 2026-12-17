#include "Contest/ContestSystems.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestEvents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigSpawn.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;

constexpr f32 MIN_FLIGHT_SECONDS = 1.2f; // shorter hops are not flights

// A flight counts when the rig lands: falling out of the world is not flying.
void TrackFlight(Contestant& c, const Rig& rig, f32 dt) {
    if (rig.isGrounded == 0) {
        c.airborneSeconds += dt;
        return;
    }
    if (c.airborneSeconds >= MIN_FLIGHT_SECONDS) {
        c.longestAirSeconds = std::max(c.longestAirSeconds, c.airborneSeconds);
    }
    c.airborneSeconds = 0.0f;
}

} // namespace

void UpdateContestantLifeSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    const ContestRules& rules = GetContestRules(GetContestClock(w).contest);
    // Copied: falls and respawns below are structural changes.
    const bool isLive = IsContestLive(GetContestClock(w));
    const bool isOver = GetContestClock(w).isEnded != 0;
    // Collect first: falls and respawns create and destroy entities.
    std::array<ecs::Entity, MAX_CONTESTANTS> list{};
    u32 n = 0;
    w.Query<Contestant>().Each([&](ecs::Entity e, const Contestant&) {
        if (n < list.size()) {
            list[n++] = e;
        }
    });
    const u64 memoryTicks = static_cast<u64>(t.lastHitMemorySeconds * t.physics.tickHz);
    for (u32 i = 0; i < n; ++i) {
        Contestant& c = *w.Get<Contestant>(list[i]);
        if (w.IsAlive(c.rig)) {
            const Rig& rig = *w.Get<Rig>(c.rig);
            if (rig.needsRespawn == 0) {
                if (isLive) {
                    TrackFlight(c, rig, ctx.dt);
                }
                continue;
            }
            const u8 attacker = rig.lastHitBy != NO_PLAYER && rig.lastHitBy != c.player &&
                                        ctx.tick - rig.lastHitTick <= memoryTicks
                                    ? rig.lastHitBy
                                    : NO_PLAYER;
            const Vec2 at = w.Get<Pose>(c.rig)->position;
            const HitWeapon hitWeapon = rig.lastHitWeapon;
            DestroyAssembly(w, c.rig);
            Contestant& fallen = *w.Get<Contestant>(list[i]); // re-fetch after the structural change
            fallen.rig = ecs::Entity{};
            fallen.airborneSeconds = 0.0f;
            if (isLive) { // a tumble in the countdown or the outro costs nothing
                ++fallen.falls;
                std::optional<Knockout> knockout;
                if (attacker != NO_PLAYER) {
                    knockout = Knockout{attacker, HitWeapon{}};
                    if (Contestant* by = FindContestant(w, attacker)) {
                        ++by->knockouts;
                        // Without a rig it was a ghost, so its trap did it.
                        knockout->weapon = w.IsAlive(by->rig) ? hitWeapon : HitWeapon{HitWeaponType::Trap};
                    }
                }
                ecs::SendEvent(w, FallEvent{fallen.player, at, knockout});
            }
            const bool canRespawn = !isLive || rules.onFall(w, fallen, attacker);
            Contestant& after = *w.Get<Contestant>(list[i]);
            if (canRespawn) {
                after.respawnTimer = t.respawnDelay;
            } else {
                after.isEliminated = 1;
                ecs::SendEvent(w, EliminatedEvent{after.player, at});
            }
            continue;
        }
        if (c.isEliminated != 0 || isOver) {
            continue;
        }
        c.respawnTimer -= ctx.dt;
        if (c.respawnTimer <= 0.0f) {
            const SpawnPoint at = rules.respawnPoint(w, c);
            const ecs::Entity rig = SpawnRig(w, c.design, c.player, Vec2{at.x, at.groundY}, at.groundY);
            Contestant& back = *w.Get<Contestant>(list[i]);
            back.rig = rig;
            ecs::SendEvent(w, RespawnEvent{back.player, Vec2{at.x, at.groundY}});
        }
    }
}

} // namespace nuts_bolts::game
