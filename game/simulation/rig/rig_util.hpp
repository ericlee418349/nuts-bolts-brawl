#pragma once

#include <array>

#include "core/math.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// What several rig systems share. Other modules only need getActiveTuning.

// The numbers this arena plays with (the ActiveTuning singleton).
const Tuning& getActiveTuning(ecs::World& w);

inline constexpr u32 kMaxRigs = 8;
inline constexpr f32 kPunchLift = 0.35f; // share of a punch's knockback that also lifts the target
inline constexpr int kContactCapacity = 16;

// A rig event without another player in it.
void pushRigEvent(ecs::World& w, GameEventType type, u8 player, Vec2 at, u8 part = kNoPart);

// Welds body b to body a where they touch, keeping their current poses.
b2JointId createWeldAt(b2WorldId world, b2BodyId a, b2BodyId b, Vec2 at);
// Pulled hard enough on this step (as a change of the rig's speed) to tear loose.
bool isTornLoose(b2JointId joint, f32 rigMass, f32 limitDv, f32 dt);
void releaseGrip(Grip& g);
// Puts every shape of body in a Box2D collision group.
void setGroup(b2BodyId body, i32 group);

// Calls fn(otherShape, contactPoint, manifold) for every touching contact of body.
template <class Fn>
void forEachTouching(b2BodyId body, Fn&& fn) {
    // Filled by Box2D up to n; zeroing the whole array every call would be wasted work.
    std::array<b2ContactData, kContactCapacity> contacts; // NOLINT(cppcoreguidelines-pro-type-member-init)
    const int n = b2Body_GetContactData(body, contacts.data(), kContactCapacity);
    for (int i = 0; i < n; ++i) {
        const b2ContactData& c = contacts[static_cast<u32>(i)];
        if (c.manifold.pointCount == 0) {
            continue;
        }
        const b2BodyId bodyA = b2Shape_GetBody(c.shapeIdA);
        const bool isShapeAMine = B2_ID_EQUALS(bodyA, body);
        // Manifold anchors are relative to body A's centre of mass.
        const b2Vec2 centreA = b2Body_GetWorldCenter(bodyA);
        const b2Vec2 anchor = c.manifold.points[0].anchorA;
        fn(isShapeAMine ? c.shapeIdB : c.shapeIdA, Vec2{centreA.x + anchor.x, centreA.y + anchor.y},
           c.manifold);
    }
}

} // namespace nuts_bolts::game
