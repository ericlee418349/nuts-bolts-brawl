#include "Contest/Ghosts.hpp"

#include <algorithm>
#include <array>

#include "Contest/ContestEvents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/Singleton.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 DROP_BELOW = 0.6f;     // hazards appear this far under the ghost
constexpr f32 OUT_DROP_SHARE = 0.5f; // an eliminated player's ghost waits this share of the cooldown

struct HazardDrop {
    Vec2 position;
    u8 player = 0;
    HazardType type{};
};

void SpawnHazard(ecs::World& w, const GhostTuning& g, const HazardDrop& d) {
    const ecs::Entity e = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = physics::ToB2(d.position);
    bd.userData = physics::ToUserData(e);
    const b2BodyId body = b2CreateBody(ecs::GetSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = 1.0f;
    const bool isBanana = d.type == HazardType::Banana;
    sd.material.friction = isBanana ? g.bananaFriction : 0.6f;
    sd.material.restitution = isBanana ? 0.0f : g.springRestitution;
    const b2Polygon box = isBanana ? b2MakeBox(0.35f, 0.08f) : b2MakeBox(0.45f, 0.14f);
    b2CreatePolygonShape(body, &sd, &box);
    w.Add<RigidBody>(e, RigidBody{body});
    w.Add<Pose>(e, physics::ReadPose(body));
    w.Add<GhostHazard>(e, GhostHazard{g.hazardLife, d.player, d.type});
    w.Add<DroppedBy>(e, DroppedBy{d.player});
}

} // namespace

GhostArea GetGhostArea(ContestType contest) {
    switch (contest) {
    case ContestType::Bridge:
        return GhostArea{Vec2{-6.0f, 2.0f}, Vec2{BRIDGE_FINISH_X, 13.0f}};
    case ContestType::Ring:
        return GhostArea{Vec2{-12.0f, 2.0f}, Vec2{12.0f, 9.0f}};
    case ContestType::Heist:
        return GhostArea{Vec2{-19.0f, 3.0f}, Vec2{19.0f, 13.0f}};
    case ContestType::Hill:
        return GhostArea{Vec2{-18.0f, 4.0f}, Vec2{HILL_FINISH_X, HILL_SLOPES.back().y + 6.0f}};
    case ContestType::Sumo:
    case ContestType::Count:
        break;
    }
    return GhostArea{Vec2{-9.0f, 2.0f}, Vec2{9.0f, 7.5f}};
}

const Ghost* FindGhost(ecs::World& w, u8 player) {
    const Ghost* found = nullptr;
    w.Query<Ghost>().Each([&](ecs::Entity, const Ghost& g) {
        if (g.player == player) {
            found = &g;
        }
    });
    return found;
}

void UpdateGhostSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const ContestClock& clock = GetContestClock(w);
    if (!IsContestLive(clock)) {
        return;
    }
    const GhostTuning& g = ecs::GetSingleton<ActiveTuning>(w).value.ghosts;
    const GhostArea area = GetGhostArea(clock.contest);

    // Who haunts: every contestant without a rig. Collected first, the changes come after.
    std::array<u8, MAX_CONTESTANTS> haunting{};
    std::array<u8, MAX_CONTESTANTS> out{};
    std::array<f32, MAX_CONTESTANTS> startX{};
    w.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (c.player < MAX_CONTESTANTS) {
            haunting[c.player] = w.IsAlive(c.rig) ? 0 : 1;
            out[c.player] = c.isEliminated;
            startX[c.player] = IsRace(clock.contest) ? c.progress : 0.0f;
        }
    });
    std::array<ecs::Entity, MAX_CONTESTANTS> ghosts{};
    w.Query<Ghost>().Each([&](ecs::Entity e, const Ghost& gh) { ghosts[gh.player % MAX_CONTESTANTS] = e; });
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        const bool hasGhost = w.IsAlive(ghosts[p]);
        if (haunting[p] != 0 && !hasGhost) {
            const Vec2 position{std::clamp(startX[p], area.lower.x, area.upper.x), area.upper.y};
            // Half a cooldown first, so a ghost cannot drop the moment it appears.
            w.SpawnWith(Ghost{position, g.dropCooldown * 0.5f, 0, static_cast<u8>(p),
                              p % 2 == 0 ? HazardType::Banana : HazardType::Spring});
        } else if (haunting[p] == 0 && hasGhost) {
            w.Destroy(ghosts[p]);
        }
    }

    std::array<HazardDrop, MAX_CONTESTANTS> drops{};
    u32 dropCount = 0;
    w.Query<Ghost>().Each([&](ecs::Entity, Ghost& gh) {
        const InputFrame in = ctx.GetInput(gh.player);
        gh.position.x =
            std::clamp(gh.position.x + AxisToFloat(in.moveX) * g.speed * ctx.dt, area.lower.x, area.upper.x);
        gh.position.y =
            std::clamp(gh.position.y + AxisToFloat(in.moveY) * g.speed * ctx.dt, area.lower.y, area.upper.y);
        gh.cooldown -= ctx.dt;
        if (gh.cooldown <= 0.0f && (in.buttons & GetActionButton(0)) != 0 && dropCount < drops.size()) {
            // Out for good: haunting is all that is left to do, so traps come twice as often.
            gh.cooldown = g.dropCooldown * (out[gh.player % MAX_CONTESTANTS] != 0 ? OUT_DROP_SHARE : 1.0f);
            ++gh.drops;
            drops[dropCount++] = HazardDrop{gh.position - Vec2{0.0f, DROP_BELOW}, gh.player, gh.nextHazard};
            gh.nextHazard = static_cast<HazardType>((static_cast<u32>(gh.nextHazard) + 1) %
                                                    static_cast<u32>(HazardType::Count));
        }
    });

    // Age the hazards; the expired ones go, and the oldest go when a drop would pass the cap.
    std::array<ecs::Entity, MAX_HAZARDS + MAX_CONTESTANTS> hazards{};
    std::array<f32, MAX_HAZARDS + MAX_CONTESTANTS> lives{};
    u32 count = 0;
    w.Query<GhostHazard>().Each([&](ecs::Entity e, GhostHazard& h) {
        h.remainingSeconds -= ctx.dt;
        if (count < hazards.size()) {
            hazards[count] = e;
            lives[count] = h.remainingSeconds;
            ++count;
        }
    });
    u32 alive = count;
    for (u32 i = 0; i < count; ++i) {
        if (lives[i] <= 0.0f) {
            physics::DestroyBodyEntity(w, hazards[i]);
            hazards[i] = ecs::Entity{};
            --alive;
        }
    }
    for (u32 d = 0; d < dropCount; ++d) {
        if (alive >= MAX_HAZARDS) {
            u32 oldest = count;
            for (u32 i = 0; i < count; ++i) {
                if (w.IsAlive(hazards[i]) && (oldest == count || lives[i] < lives[oldest])) {
                    oldest = i;
                }
            }
            if (oldest < count) {
                physics::DestroyBodyEntity(w, hazards[oldest]);
                hazards[oldest] = ecs::Entity{};
                --alive;
            }
        }
        SpawnHazard(w, g, drops[d]);
        ++alive;
        ecs::SendEvent(w, GhostDropEvent{drops[d].player, drops[d].position});
    }
}

} // namespace nuts_bolts::game
