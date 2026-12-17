#include "bot/bot_think.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "bot/bot.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// A claw toggles shut on each fresh press of its key and welds to the first thing it touches
// that is not its own rig (the floor too). The bot only works keys that drive claws and
// nothing else, so working them never fires anything by surprise.

namespace {

constexpr f32 kClawReach = 1.6f;  // closes when a target is this near the claw
constexpr f32 kClawEmpty = 0.3f;  // shut on nothing this long: open again
constexpr f32 kClawCarry = 1.5f;  // carrying a rival this long: let go wherever it is
constexpr f32 kCrownLetGo = 3.0f; // lets the crown go this far short of the goal line
constexpr f32 kThrowSpeed = 5.0f; // lets a held rival go when it moves outwards this fast (m/s)

enum class HeldType : u8 { Nothing, Rival, Crown, Other };

struct ClawView {
    u8 key = 0xff;   // claw-only action key, or 0xff
    Vec2 position{}; // where the first claw on it is
    bool isClosed = false;
    HeldType heldType = HeldType::Nothing;
    Vec2 heldPosition{};     // where what it holds is
    Vec2 heldVelocity{};     // and how fast it is moving
    bool isAnchored = false; // a claw holds the floor or debris: the rig is pinned in place
};

HeldType findHeldType(ecs::World& w, const Grip& g, u8 me, Vec2& position, Vec2& vel) {
    if (B2_IS_NULL(g.joint) || !b2Joint_IsValid(g.joint)) {
        return HeldType::Nothing;
    }
    const ecs::Entity e = physics::getBodyEntity(b2Joint_GetBodyB(g.joint));
    if (!w.isAlive(e)) {
        return HeldType::Other;
    }
    if (const physics::Pose* pose = w.get<physics::Pose>(e)) {
        position = pose->position;
    }
    vel = physics::toVec2(b2Body_GetLinearVelocity(b2Joint_GetBodyB(g.joint)));
    if (w.has<Ball>(e)) {
        return HeldType::Crown;
    }
    ecs::Entity owner = e;
    if (const RigPart* part = w.get<RigPart>(e)) {
        owner = part->owner;
    }
    const Rig* rig = w.isAlive(owner) ? w.get<Rig>(owner) : nullptr;
    return rig != nullptr && rig->player != me && !w.has<Debris>(e) ? HeldType::Rival : HeldType::Other;
}

ClawView lookAtClaws(ecs::World& w, ecs::Entity rig, u8 me) {
    ClawView view;
    const RigDesign* design = w.get<RigDesign>(rig);
    if (design == nullptr) {
        return view;
    }
    // Which keys drive a claw, and which drive anything else.
    std::array<u8, kActionButtonCount> claws{};
    std::array<u8, kActionButtonCount> others{};
    w.query<RigPart>().each([&](ecs::Entity, const RigPart& p) {
        if (p.owner != rig || p.node < 0) {
            return;
        }
        const PartNode& node = design->blueprint.nodes[static_cast<u32>(p.node)];
        for (u32 k = 0; k < kActionButtonCount; ++k) {
            if (node.bind[k] != 0) {
                ++(p.type == PartType::Claw ? claws[k] : others[k]);
            }
        }
    });
    for (u32 k = 0; k < kActionButtonCount && view.key == 0xff; ++k) {
        if (claws[k] != 0 && others[k] == 0) {
            view.key = static_cast<u8>(k);
        }
    }
    if (view.key == 0xff) {
        return view;
    }
    bool isFirst = true;
    w.query<RigPart, Grip, physics::Pose>().each(
        [&](ecs::Entity, const RigPart& p, const Grip& g, const physics::Pose& pose) {
            if (p.owner != rig || p.node < 0 ||
                design->blueprint.nodes[static_cast<u32>(p.node)].bind[view.key] == 0) {
                return;
            }
            if (isFirst) {
                isFirst = false;
                view.position = pose.position;
                view.isClosed = g.isClosed != 0;
            }
            Vec2 position{};
            Vec2 vel{};
            const HeldType h = findHeldType(w, g, me, position, vel);
            view.isAnchored = view.isAnchored || h == HeldType::Other;
            if (h != HeldType::Nothing && (view.heldType == HeldType::Nothing || h != HeldType::Other)) {
                view.heldType = h;
                view.heldPosition = position;
                view.heldVelocity = vel;
            }
        });
    return view;
}

} // namespace

void useClaws(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
              f32 dt) {
    const ClawView claw = lookAtClaws(w, rig, bot.player);
    if (claw.key == 0xff) {
        return;
    }
    const ContestType contest = getContestClock(w).contest;
    const bool isFight = contest == ContestType::Ring || contest == ContestType::Sumo;
    const bool isHeist = contest == ContestType::Heist;
    bot.clawSeconds += dt;
    bool isToggle = false;
    if (!claw.isClosed) {
        // Open: close on a rival within reach (fights) or the crown (heist).
        Vec2 target{1e9f, 1e9f};
        if (isFight) {
            w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
                if (c.player != bot.player && w.isAlive(c.rig)) {
                    const Vec2 p = w.get<physics::Pose>(c.rig)->position;
                    if (lengthSq(p - claw.position) < lengthSq(target - claw.position)) {
                        target = p;
                    }
                }
            });
        }
        isToggle = lengthSq(target - claw.position) < kClawReach * kClawReach;
    } else if (claw.isAnchored) {
        // One claw on the rival and the other on the floor pins the rig where it stands: let go.
        isToggle = true;
    } else if (claw.heldType == HeldType::Rival && isFight) {
        // Drag them to the edge on their side, and let go mid-swing when the arms are flinging
        // them outwards (a throw), or at the edge.
        const f32 side = claw.heldPosition.x >= me.position.x ? 1.0f : -1.0f;
        f.moveX = steerToward(side * halfWidth - me.position.x);
        const f32 outwards = claw.heldVelocity.x * (claw.heldPosition.x >= 0.0f ? 1.0f : -1.0f);
        if (outwards > kThrowSpeed && bot.clawSeconds > 0.25f) {
            isToggle = true;
        }
        isToggle = isToggle ||
                   std::fabs(claw.heldPosition.x) >
                       halfWidth - 0.5f * std::min(kEdgeMargin, kEdgeShare * halfWidth) ||
                   bot.clawSeconds > kClawCarry;
    } else if (claw.heldType == HeldType::Crown && isHeist) {
        const f32 line = ecs::getSingleton<ActiveTuning>(w).value.levels.heist.goalLine;
        const f32 side = claw.heldPosition.x >= 0.0f ? 1.0f : -1.0f;
        f.moveX = steerToward(side * line - me.position.x);
        isToggle = std::fabs(claw.heldPosition.x) > line - kCrownLetGo || bot.clawSeconds > 2.0f * kClawCarry;
    } else {
        // Shut on nothing for a moment, or on the floor, debris or the wrong thing: open.
        isToggle = claw.heldType != HeldType::Nothing || bot.clawSeconds > kClawEmpty;
    }
    if (isToggle && bot.isClawKeyDown == 0) {
        f.buttons |= getActionButton(static_cast<int>(claw.key));
        bot.isClawKeyDown = 1;
        bot.clawSeconds = 0.0f;
    } else {
        f.buttons = static_cast<u8>(f.buttons & ~getActionButton(static_cast<int>(claw.key)));
        bot.isClawKeyDown = 0;
    }
}

} // namespace nuts_bolts::game
