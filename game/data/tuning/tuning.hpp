#pragma once

#include <array>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

#include "core/types.hpp"

namespace nuts_bolts::game {

// Every number that shapes how the game plays, in one place (the C++ side of the
// prototype's js/tuning.js). Loaded from assets/tuning.json; CreateDefaultTuning() holds the same
// values so headless runs and tests need no files. Units: metres, seconds, radians, m/s.
// Forces and torques are per kilogram of the whole rig (*PerKg), capped by *Max.
//
// Every field is an f32 so one visitor (VisitTuning) can load, override, print and hash
// all of them without a reflection system.

inline constexpr u32 PART_TYPE_COUNT = 14;

struct HitScaleTuning {
    f32 rig = 0, hazard = 0, hazardJoint = 0, ball = 0, debris = 0, ownDebris = 0;
};

struct CoreTuning {
    f32 radius = 0, density = 0, friction = 0, moveAccel = 0, speedMassRef = 0, airAccelRatio = 0;
    f32 maxMoveSpeed = 0, jumpSpeed = 0, jumpCooldown = 0, selfRightAngle = 0, selfRightSpeed = 0;
    // Thrusters and balloons stop pushing a rig that already goes this many times maxMoveSpeed
    // the way they push, so they lift and launch but do not race forever.
    f32 thrustTopSpeed = 0;
};

// Stats of one part type. Each drive reads only its own fields (see parts/part_catalog.hpp).
struct PartStats {
    f32 cost = 0, density = 0, friction = 0;
    f32 limit = 0, swing = 0, speed = 0, gain = 0, torquePerKg = 0, torqueMax = 0, holdRatio = 0;
    f32 idleRatio = 0;
    f32 stroke = 0, extendSpeed = 0, forcePerKg = 0, forceMax = 0, retractSpeed = 0, retractForcePerKg = 0;
    f32 accel = 0, thrustMax = 0, fuel = 0, regen = 0, lockoutFuel = 0;
    f32 grabDv = 0, regrabDelay = 0;
    f32 breakDv = 0, hitDv = 0, damage = 0, lever = 0;
    f32 punchTime = 0, knockback = 0; // glove: seconds out per punch; m/s given to the rig it hits
    f32 lift = 0;                     // balloon: upward m/s^2 given to the whole rig when full
    // horn: reach of a blast in metres (knockback is its strength at the horn); seconds between blasts
    f32 honkRadius = 0, honkCooldown = 0;
    // magnet: reach in metres and the pull in m/s^2 at the magnet (half that at the edge)
    f32 reach = 0, pull = 0;
    // suction foot: seconds it stays stuck before it lets go (then rests regrabDelay seconds)
    f32 holdTime = 0;
    // tape roll: how many loose pieces it holds at once
    f32 slots = 0;
};

struct DurationTuning {
    f32 build = 0, rebuild = 0, event = 0, countdown = 0, outro = 0, finishRush = 0;
};

struct BudgetTuning {
    f32 initial = 0, perRound = 0;
};

struct PhysicsTuning {
    f32 tickHz = 0, subSteps = 0, hitEventThreshold = 0;
};

// Contest hazards and rules (the prototype's levels block). Layouts live in the contest module.
struct PendulumTuning {
    f32 x = 0, pivotY = 0, length = 0, amplitude = 0, period = 0, phase = 0;
};
struct PusherTuning {
    f32 x = 0, y = 0, halfW = 0, halfH = 0, amplitude = 0, period = 0, phase = 0;
};
struct BridgeTuning {
    std::array<PendulumTuning, 3> pendulums{};
    f32 pendulumBobRadius = 0, pendulumFriction = 0;
    std::array<PusherTuning, 2> pushers{};
    f32 conveyorSpeed = 0, finalConveyorSpeed = 0;
};
struct RingTuning {
    f32 lives = 0, maxHalf = 0, minHalf = 0, shrinkDelay = 0, shrinkRate = 0, hubY = 0;
    f32 sweeperHalfLength = 0, sweeperHalfThickness = 0, sweepBaseSpeed = 0, sweepSpeedGain = 0;
};
// Sumo (M5): a flat ring over a pit with a low lip at each edge. After shrinkDelay seconds the
// ring narrows by shrinkRate m/s down to minHalf, so a late two-rig shoving match ends. If it
// has not, suddenDeath seconds later it narrows on at the same rate to finalHalf (0: the floor
// is gone) while the lips sink, so a rig left standing falls.
struct SumoTuning {
    f32 halfWidth = 0, lipHeight = 0, lives = 0, friction = 0;
    f32 minHalf = 0, shrinkDelay = 0, shrinkRate = 0;
    f32 suddenDeath = 0, finalHalf = 0;
};
// Hill climb: a boulder rolls off the summit firstBoulder seconds in, then every boulderInterval
// seconds give or take boulderJitter, pushed downhill at boulderKick m/s. It is gone after
// boulderLife seconds or once it reaches the foot of the hill.
struct HillTuning {
    f32 boulderRadius = 0, boulderDensity = 0, boulderFriction = 0, boulderBounce = 0;
    f32 firstBoulder = 0, boulderInterval = 0, boulderJitter = 0, boulderKick = 0, boulderLife = 0;
};
// Rule mutators (spec 1.6): chance per contest, then what each one changes. Low gravity scales
// gravity; ice caps the friction of the level's ground; wind pushes every body sideways at
// windAccel m/s^2 in gusts that swap sides every half windPeriod seconds.
struct MutatorTuning {
    f32 chance = 0, lowGravity = 0, iceFriction = 0, windAccel = 0, windPeriod = 0;
};
// The market between contests (spec 1.6): seconds per pick and the share of the price taken off.
struct MarketTuning {
    f32 pickSeconds = 0, discount = 0;
};
// Ghost mischief (spec 1.6): how fast ghosts fly, how often they drop, how long drops last.
struct GhostTuning {
    f32 speed = 0, dropCooldown = 0, hazardLife = 0, bananaFriction = 0, springRestitution = 0;
};
struct HeistTuning {
    f32 gravity = 0, goalLine = 0, goalTop = 0, ballSpawnY = 0, ballRadius = 0, ballDensity = 0;
    f32 ballFriction = 0, ballRestitution = 0, ballLinearDamping = 0, ballAngularDamping = 0;
    f32 goalResetSeconds = 0, ballResetKick = 0;
    f32 goalsToWin = 0; // the first rig to score this many ends the contest (0: play the clock out)
};
struct LevelTuning {
    BridgeTuning bridge;
    RingTuning ring;
    HeistTuning heist;
};

struct Tuning {
    f32 gravity = 0, maxLinearSpeed = 0, maxAngularSpeed = 0, maxParts = 0, massRatioLimit = 0;
    f32 breakMultiplier = 0, motorMultiplier = 0, breakGraceSeconds = 0, breakCooldownSeconds = 0;
    f32 stressDecayPerSec = 0, minRestMass = 0, attackImpulseMin = 0;
    HitScaleTuning hitScale;
    f32 hitstopSeconds = 0, respawnDelay = 0, scavengeHoldSeconds = 0, scavengeRadius = 0;
    f32 maxDebrisClusters = 0, lastHitMemorySeconds = 0;
    CoreTuning core;
    DurationTuning durations;
    BudgetTuning budget;
    std::array<f32, 4> placementPoints{};
    PhysicsTuning physics;
    std::array<PartStats, PART_TYPE_COUNT> parts{};
    LevelTuning levels;
    SumoTuning sumo;
    HillTuning hill;
    MutatorTuning mutators;
    MarketTuning market;
    f32 awardPoints = 0; // points per title at the awards
    GhostTuning ghosts;
    // A rig takes back a piece it lost by touching it (core within autoPickupRadius) once the
    // piece has been loose autoPickupDelay seconds; holding pick still grabs any piece in reach.
    f32 autoPickupDelay = 0, autoPickupRadius = 0;
};

// JSON key of each part type, in PartType order.
inline constexpr std::array<const char*, PART_TYPE_COUNT> PART_KEYS{
    "arm",    "wheel", "piston",  "thruster", "paddle", "claw",    "spinner",
    "anchor", "glove", "balloon", "horn",     "magnet", "suction", "tape"};

// Calls v(path, field) for every field, in a fixed order. path is dotted like the JSON,
// e.g. "core.radius", "parts.wheel.speed", "placementPoints.2".
template <class V>
void VisitTuning(Tuning& t, V&& v);

// The values of assets/tuning.json, compiled in.
Tuning CreateDefaultTuning();

// Reads every field present in json (missing fields keep their value in t). Returns false,
// leaving t unchanged, with a message naming the path if a field has the wrong type, if a key
// is no tuning value (a typo would otherwise do nothing), or if ValidateTuning refuses the result.
bool ParseTuning(const nlohmann::json& json, Tuning& t, std::string& error);

// Every value finite, and the ones that size buffers, count ticks or become integers within
// the range the code can take. Checked on every load: the file, overrides and replays.
bool ValidateTuning(const Tuning& t, std::string& error);

// Applies "a.b=1, c.d=2" (the prototype's PO_TUNE format). Fails, leaving t unchanged, on an
// unknown path or a value that is not a number, so a typo never silently does nothing.
bool ApplyOverrides(std::string_view text, Tuning& t, std::string& error);

// Fields whose value differs from base, as "path=value" pairs joined by commas: the same
// format ApplyOverrides reads.
std::string DescribeChanges(const Tuning& t, const Tuning& base);

// FNV-1a over every field in visit order, recorded with replays so a recording is only
// replayed with the numbers it was made with.
u64 HashTuning(const Tuning& t);

} // namespace nuts_bolts::game

#include "tuning/tuning.inl"
