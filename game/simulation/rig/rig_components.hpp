#pragma once

#include <box2d/box2d.h>

#include <vector>

#include "blueprint/blueprint.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Components of rigs and debris. A rig is a core entity plus one entity per part; every
// body-carrying entity of an assembly has a RigPart naming the assembly's root entity (the
// core for a rig, the DebrisCluster for a broken-off piece), so "all bodies of X" is one query.

// Player index meaning "nobody".
inline constexpr u8 kNoPlayer = 0xFF;

// On the core entity of a rig.
struct Rig {
    f32 totalMass;
    f32 jumpCooldown;
    f32 breakCooldown;
    f32 pickHold;   // seconds the pick button has been held (pick grabs any piece in reach)
    u16 breakCount; // parts lost so far
    u8 player;
    u8 isGrounded;            // any body of the rig touched something that is not its own
    u8 isTouchingHazard;      // touched a kinematic hazard this step (scales joint stress)
    u8 needsRespawn;          // fell out of the world or went non-finite
    u8 lastHitBy = kNoPlayer; // last opponent rig that hit this one hard enough to count
    u8 lastHitPart = 0xff;    // the PartType that hit (kBodyPart: its core), 0xff for a ghost trap
    u64 lastHitTick = 0;
};

// On the core entity: the rig's current design. Broken parts leave it, picked-up parts join
// it, so at the end of a contest it is the damaged rig (spec 1.7).
struct RigDesign {
    Blueprint blueprint;
};

// On every body of a rig or debris cluster, the core included (node == kCoreParent).
struct RigPart {
    ecs::Entity owner;  // rig core or DebrisCluster entity
    ecs::Entity parent; // body this one is jointed to (null for the core and debris roots)
    i8 node;            // index in the owner's blueprint
    PartType type;      // meaningless for the core
    u8 isActive;        // drive engaged this tick (for the view and effects)
    u8 pad = 0;
};

// The joint to the parent body.
struct PartJoint {
    b2JointId id;
};

// Break bookkeeping per part (spec 2.5).
struct PartStress {
    f32 stress;     // shown stress, decays over time; >= 1 breaks
    f32 hitImpulse; // scaled impulse from hits this step
    f32 breakMass;  // heavier side of the joint, for joint stress
    u64 spawnTick;  // breaking is suppressed for breakGraceSeconds after this
};

struct Thruster {
    f32 fuel;
    u8 isLocked; // ran dry; waits for lockoutFuel before firing again
};

// Glove state: seconds left of the current punch (negative while cooling down).
struct Punch {
    f32 timer;
    u8 hasLanded; // this punch already knocked someone back
};

// Horn state: seconds until it can blast again; fired is set by the drive for applyHornBlastSystem.
struct Horn {
    f32 cooldown;
    u8 hasFired;
};

// Magnet state: set by the drive while its key is held, read by applyMagnetPullSystem.
struct Magnet {
    u8 isPulling;
};

// Suction foot: weld to the level surface it is stuck to, or null.
struct Suction {
    b2JointId joint;
    f32 stuckSeconds; // seconds stuck so far
    f32 restSeconds;  // seconds until it can stick again
    u8 wantsStick;    // its key is held: stick to the next surface it touches
};

// Tape roll: loose pieces it holds right now (counted each tick from their TapedTo).
struct Tape {
    u8 count;
};

// On a debris body stuck to a tape roll: the roll and the weld holding it.
struct TapedTo {
    ecs::Entity tape;
    b2JointId joint;
};

struct Grip {
    b2JointId joint; // weld to whatever the claw holds, or null
    f32 cooldown;    // after being torn loose
    u8 isClosed;
};

// Tag: a body of a debris cluster.
struct Debris {};

// A broken-off piece lying in the arena. Its part entities carry RigPart{owner = this}.
struct DebrisCluster {
    Blueprint blueprint; // rooted at node 0
    ecs::Entity root;    // body of node 0
    u64 bornTick;
    i32 group;      // Box2D collision group of its shapes
    u8 formerOwner; // player who lost it
};

// On non-rig bodies that can hit parts (balls, hazards): how much their hits count.
struct HitSource {
    f32 scale;
};

// On a body a player dropped (a ghost's trap): a rig that touches it counts as hit by that
// player, so a fall soon after credits them with the knockout.
struct DroppedBy {
    u8 player;
};

// Gameplay events of the latest tick, for effects, audio and scoring.
// Rig events come from the rig systems; Fall .. OwnGoal from the contest rules.
enum class GameEventType : u8 {
    Jump,
    Break,
    Attach,
    Grab,
    Piston,
    Respawn,
    Fall,       // player fell out; other = who knocked them out (part = what did it), or kNoPlayer
    Eliminated, // player is out of the contest
    Finish,     // player crossed the finish line; other = place (1-based)
    Goal,       // player scored
    OwnGoal,    // the ball went in and nobody gets the point
    GhostDrop,  // a ghost dropped a hazard
    Hit,        // a rival hit this rig hard; other = the rival, part = what hit. Only views read it.
};
inline constexpr u8 kNoPart = 0xff;
inline constexpr u8 kTrapFall = 0xfe; // a Fall's part when the other player's ghost trap did it
inline constexpr u8 kBodyPart = 0xfd; // a Hit's or Fall's part when the rival's core did it

struct GameEvent {
    GameEventType type;
    u8 player;
    Vec2 position;
    u8 other = kNoPlayer;
    u8 part = kNoPart; // the PartType that fired, broke or grabbed (sound picks a voice by it)
};

// Singleton: cleared at the start of every tick. Reserved up front.
struct GameEvents {
    std::vector<GameEvent> events;
};

// Singleton: the numbers the arena plays with.
struct ActiveTuning {
    Tuning value;
};

// Singleton: arena-wide state the rig systems need.
struct ArenaState {
    u64 tick;
    f32 killY; // bodies below this are out of the world
    u32 nextClusterId;
};

void registerRigComponents(ecs::World& w);

inline i32 getRigGroup(u8 player) {
    return -(static_cast<i32>(player) + 1);
}

} // namespace nuts_bolts::game
