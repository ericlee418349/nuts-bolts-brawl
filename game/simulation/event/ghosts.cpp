#include "event/ghosts.hpp"

#include <algorithm>
#include <array>

#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/game_events.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 kDropBelow = 0.6f;    // hazards appear this far under the ghost
constexpr f32 kOutDropShare = 0.5f; // an eliminated player's ghost waits this share of the cooldown

struct HazardDrop {
    Vec2 position;
    u8 player = 0;
    HazardType type{};
};

void spawnHazard(ecs::World& w, const GhostTuning& g, const HazardDrop& d) {
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = physics::toB2(d.position);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(ecs::getSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = 1.0f;
    const bool isBanana = d.type == HazardType::Banana;
    sd.material.friction = isBanana ? g.bananaFriction : 0.6f;
    sd.material.restitution = isBanana ? 0.0f : g.springRestitution;
    const b2Polygon box = isBanana ? b2MakeBox(0.35f, 0.08f) : b2MakeBox(0.45f, 0.14f);
    b2CreatePolygonShape(body, &sd, &box);
    w.add<RigidBody>(e, RigidBody{body});
    w.add<Pose>(e, physics::readPose(body));
    w.add<GhostHazard>(e, GhostHazard{g.hazardLife, d.player, d.type});
    w.add<DroppedBy>(e, DroppedBy{d.player});
}

} // namespace

GhostArea getGhostArea(ContestType contest) {
    switch (contest) {
    case ContestType::Bridge:
        return GhostArea{Vec2{-6.0f, 2.0f}, Vec2{kBridgeFinishX, 13.0f}};
    case ContestType::Ring:
        return GhostArea{Vec2{-12.0f, 2.0f}, Vec2{12.0f, 9.0f}};
    case ContestType::Heist:
        return GhostArea{Vec2{-19.0f, 3.0f}, Vec2{19.0f, 13.0f}};
    case ContestType::Hill:
        return GhostArea{Vec2{-18.0f, 4.0f}, Vec2{kHillFinishX, kHillSlopes.back().y + 6.0f}};
    case ContestType::Sumo:
    case ContestType::Count:
        break;
    }
    return GhostArea{Vec2{-9.0f, 2.0f}, Vec2{9.0f, 7.5f}};
}

const Ghost* findGhost(ecs::World& w, u8 player) {
    const Ghost* found = nullptr;
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) {
        if (g.player == player) {
            found = &g;
        }
    });
    return found;
}

void updateGhostSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const ContestClock& clock = getContestClock(w);
    if (!isContestLive(clock)) {
        return;
    }
    const GhostTuning& g = ecs::getSingleton<ActiveTuning>(w).value.ghosts;
    const GhostArea area = getGhostArea(clock.contest);

    // Who haunts: every contestant without a rig. Collected first, the changes come after.
    std::array<u8, kMaxContestants> haunting{};
    std::array<u8, kMaxContestants> out{};
    std::array<f32, kMaxContestants> startX{};
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player < kMaxContestants) {
            haunting[c.player] = w.isAlive(c.rig) ? 0 : 1;
            out[c.player] = c.isEliminated;
            startX[c.player] = isRace(clock.contest) ? c.progress : 0.0f;
        }
    });
    std::array<ecs::Entity, kMaxContestants> ghosts{};
    w.query<Ghost>().each([&](ecs::Entity e, const Ghost& gh) { ghosts[gh.player % kMaxContestants] = e; });
    for (u32 p = 0; p < kMaxContestants; ++p) {
        const bool hasGhost = w.isAlive(ghosts[p]);
        if (haunting[p] != 0 && !hasGhost) {
            const Vec2 position{std::clamp(startX[p], area.lower.x, area.upper.x), area.upper.y};
            // Half a cooldown first, so a ghost cannot drop the moment it appears.
            w.spawnWith(Ghost{position, g.dropCooldown * 0.5f, 0, static_cast<u8>(p),
                              p % 2 == 0 ? HazardType::Banana : HazardType::Spring});
        } else if (haunting[p] == 0 && hasGhost) {
            w.destroy(ghosts[p]);
        }
    }

    std::array<HazardDrop, kMaxContestants> drops{};
    u32 dropCount = 0;
    w.query<Ghost>().each([&](ecs::Entity, Ghost& gh) {
        const InputFrame in = ctx.getInput(gh.player);
        gh.position.x =
            std::clamp(gh.position.x + axisToFloat(in.moveX) * g.speed * ctx.dt, area.lower.x, area.upper.x);
        gh.position.y =
            std::clamp(gh.position.y + axisToFloat(in.moveY) * g.speed * ctx.dt, area.lower.y, area.upper.y);
        gh.cooldown -= ctx.dt;
        if (gh.cooldown <= 0.0f && (in.buttons & getActionButton(0)) != 0 && dropCount < drops.size()) {
            // Out for good: haunting is all that is left to do, so traps come twice as often.
            gh.cooldown = g.dropCooldown * (out[gh.player % kMaxContestants] != 0 ? kOutDropShare : 1.0f);
            ++gh.drops;
            drops[dropCount++] = HazardDrop{gh.position - Vec2{0.0f, kDropBelow}, gh.player, gh.nextHazard};
            gh.nextHazard = static_cast<HazardType>((static_cast<u32>(gh.nextHazard) + 1) %
                                                    static_cast<u32>(HazardType::Count));
        }
    });

    // Age the hazards; the expired ones go, and the oldest go when a drop would pass the cap.
    std::array<ecs::Entity, kMaxHazards + kMaxContestants> hazards{};
    std::array<f32, kMaxHazards + kMaxContestants> lives{};
    u32 count = 0;
    w.query<GhostHazard>().each([&](ecs::Entity e, GhostHazard& h) {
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
            physics::destroyBodyEntity(w, hazards[i]);
            hazards[i] = ecs::Entity{};
            --alive;
        }
    }
    for (u32 d = 0; d < dropCount; ++d) {
        if (alive >= kMaxHazards) {
            u32 oldest = count;
            for (u32 i = 0; i < count; ++i) {
                if (w.isAlive(hazards[i]) && (oldest == count || lives[i] < lives[oldest])) {
                    oldest = i;
                }
            }
            if (oldest < count) {
                physics::destroyBodyEntity(w, hazards[oldest]);
                hazards[oldest] = ecs::Entity{};
                --alive;
            }
        }
        spawnHazard(w, g, drops[d]);
        ++alive;
        pushGameEvent(w, GameEvent{GameEventType::GhostDrop, drops[d].player, drops[d].position});
    }
}

} // namespace nuts_bolts::game
