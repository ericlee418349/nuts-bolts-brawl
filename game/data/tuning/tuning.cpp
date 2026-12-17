#include "tuning/tuning.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <nlohmann/json.hpp>
#include <vector>

#include "core/hash.hpp"

namespace nuts_bolts::game {

namespace {

// Follows a dotted path through nested objects; numeric segments index arrays.
// Returns nullptr if any segment is missing.
const nlohmann::json* find(const nlohmann::json& root, const char* path) {
    const nlohmann::json* node = &root;
    const char* seg = path;
    while (*seg != '\0') {
        const char* dot = std::strchr(seg, '.');
        const std::string key = dot != nullptr ? std::string(seg, dot) : std::string(seg);
        if (node->is_object()) {
            const auto it = node->find(key);
            if (it == node->end()) {
                return nullptr;
            }
            node = &*it;
        } else if (node->is_array() && !key.empty() && key[0] >= '0' && key[0] <= '9') {
            const std::size_t index = std::strtoul(key.c_str(), nullptr, 10);
            if (index >= node->size()) {
                return nullptr;
            }
            node = &(*node)[index];
        } else {
            return nullptr;
        }
        seg = dot != nullptr ? dot + 1 : seg + key.size();
    }
    return node;
}

// Dotted paths (array elements by index) of every value under node that is not an object or
// an array, in document order.
void collectLeaves(const nlohmann::json& node, const std::string& path, std::vector<std::string>& out) {
    if (node.is_object()) {
        for (const auto& [key, child] : node.items()) {
            std::string childPath = path;
            if (!childPath.empty()) {
                childPath += '.';
            }
            childPath += key;
            collectLeaves(child, childPath, out);
        }
    } else if (node.is_array()) {
        for (std::size_t i = 0; i < node.size(); ++i) {
            collectLeaves(node[i], path + "." + std::to_string(i), out);
        }
    } else {
        out.push_back(path);
    }
}

struct Range {
    const char* path;
    f32 value;
    f32 min;
    f32 max;
};

std::string trimSpaces(std::string_view s) {
    std::size_t a = 0;
    std::size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    return std::string(s.substr(a, b - a));
}

} // namespace

Tuning createDefaultTuning() {
    Tuning t;
    t.gravity = 18.0f;
    t.maxLinearSpeed = 32.0f;
    t.maxAngularSpeed = 45.0f;
    t.maxParts = 16.0f;
    t.massRatioLimit = 1.5f;
    t.breakMultiplier = 1.6f; // sturdy enough that a rig does not come apart at a touch
    t.motorMultiplier = 1.0f;
    t.breakGraceSeconds = 0.6f;
    t.breakCooldownSeconds = 1.0f;
    t.stressDecayPerSec = 2.0f;
    t.minRestMass = 0.1f;
    t.attackImpulseMin = 0.3f;
    t.hitScale.rig = 0.3f;
    t.hitScale.hazard = 0.12f;
    t.hitScale.hazardJoint = 0.6f;
    t.hitScale.ball = 0.3f;
    t.hitScale.debris = 0.3f;
    t.hitScale.ownDebris = 0.0f;
    t.hitstopSeconds = 0.04f;
    t.respawnDelay = 1.5f;
    t.scavengeHoldSeconds = 1.0f;
    t.scavengeRadius = 2.4f;
    t.maxDebrisClusters = 24.0f;
    t.lastHitMemorySeconds = 4.0f;
    t.core.radius = 0.5f;
    t.core.density = 2.0f;
    t.core.friction = 0.9f;
    t.core.moveAccel = 16.0f;
    t.core.speedMassRef = 6.0f;
    t.core.airAccelRatio = 0.45f;
    t.core.maxMoveSpeed = 7.0f;
    t.core.jumpSpeed = 8.0f;
    t.core.jumpCooldown = 1.5f;
    t.core.selfRightAngle = 1.2f;
    t.core.selfRightSpeed = 4.0f;
    t.core.thrustTopSpeed = 0.7f;
    t.durations.build = 0.0f; // 0: no limit, the build waits for ready
    t.durations.rebuild = 0.0f;
    t.durations.event = 60.0f;
    t.durations.countdown = 3.0f;
    t.durations.outro = 2.5f;
    t.durations.finishRush = 10.0f;
    t.budget.initial = 12.0f;
    t.budget.perRound = 6.0f;
    t.placementPoints[0] = 5.0f;
    t.placementPoints[1] = 3.0f;
    t.placementPoints[2] = 2.0f;
    t.placementPoints[3] = 0.0f;
    t.sumo = SumoTuning{10.0f, 0.1f, 2.0f, 0.9f, 1.8f, 10.0f, 0.4f, 10.0f, 0.0f};
    t.hill = HillTuning{0.9f, 1.5f, 0.6f, 0.4f, 2.0f, 4.0f, 1.0f, 3.0f, 14.0f};
    t.mutators = MutatorTuning{0.3f, 0.6f, 0.02f, 4.0f, 6.0f};
    t.market = MarketTuning{6.0f, 1.0f}; // the first part of the coupon's type is free
    t.awardPoints = 1.0f;
    t.ghosts = GhostTuning{9.0f, 8.0f, 10.0f, 0.02f, 1.1f};
    t.autoPickupDelay = 1.5f;
    t.autoPickupRadius = 1.6f;
    t.physics.tickHz = 60.0f;
    t.physics.subSteps = 4.0f;
    t.physics.hitEventThreshold = 1.0f;
    t.parts[0].cost = 1.0f;               // arm
    t.parts[0].density = 2.5f;            // arm
    t.parts[0].friction = 0.8f;           // arm
    t.parts[0].limit = 1.75f;             // arm
    t.parts[0].swing = 1.4f;              // arm
    t.parts[0].speed = 9.0f;              // arm
    t.parts[0].gain = 10.0f;              // arm
    t.parts[0].torquePerKg = 14.0f;       // arm
    t.parts[0].torqueMax = 320.0f;        // arm
    t.parts[0].holdRatio = 1.0f;          // arm
    t.parts[0].breakDv = 16.0f;           // arm
    t.parts[0].hitDv = 12.0f;             // arm
    t.parts[0].damage = 1.4f;             // arm
    t.parts[0].lever = 1.0f;              // arm
    t.parts[1].cost = 1.0f;               // wheel
    t.parts[1].density = 1.2f;            // wheel
    t.parts[1].friction = 1.4f;           // wheel
    t.parts[1].speed = 18.0f;             // wheel
    t.parts[1].torquePerKg = 4.0f;        // wheel
    t.parts[1].torqueMax = 140.0f;        // wheel
    t.parts[1].idleRatio = 0.02f;         // wheel
    t.parts[1].breakDv = 16.0f;           // wheel
    t.parts[1].hitDv = 17.0f;             // wheel
    t.parts[1].damage = 1.0f;             // wheel
    t.parts[1].lever = 0.5f;              // wheel
    t.parts[2].cost = 1.0f;               // piston
    t.parts[2].density = 3.0f;            // piston
    t.parts[2].friction = 0.8f;           // piston
    t.parts[2].stroke = 0.9f;             // piston
    t.parts[2].extendSpeed = 14.0f;       // piston
    t.parts[2].forcePerKg = 70.0f;        // piston
    t.parts[2].forceMax = 1600.0f;        // piston
    t.parts[2].retractSpeed = 3.0f;       // piston
    t.parts[2].retractForcePerKg = 20.0f; // piston
    t.parts[2].breakDv = 16.0f;           // piston
    t.parts[2].hitDv = 18.0f;             // piston
    t.parts[2].damage = 2.2f;             // piston
    t.parts[2].lever = 0.8f;              // piston
    t.parts[3].cost = 2.0f;               // thruster
    t.parts[3].density = 3.0f;            // thruster
    t.parts[3].friction = 0.5f;           // thruster
    t.parts[3].accel = 18.0f;             // thruster
    t.parts[3].thrustMax = 700.0f;        // thruster
    t.parts[3].fuel = 1.6f;               // thruster
    t.parts[3].regen = 0.7f;              // thruster
    t.parts[3].lockoutFuel = 0.3f;        // thruster
    t.parts[3].breakDv = 15.0f;           // thruster
    t.parts[3].hitDv = 10.0f;             // thruster
    t.parts[3].damage = 1.0f;             // thruster
    t.parts[3].lever = 0.5f;              // thruster
    t.parts[4].cost = 2.0f;               // paddle
    t.parts[4].density = 2.6f;            // paddle
    t.parts[4].friction = 0.6f;           // paddle
    t.parts[4].limit = 2.3f;              // paddle
    t.parts[4].swing = 2.1f;              // paddle
    t.parts[4].speed = 16.0f;             // paddle
    t.parts[4].gain = 14.0f;              // paddle
    t.parts[4].torquePerKg = 26.0f;       // paddle
    t.parts[4].torqueMax = 700.0f;        // paddle
    t.parts[4].holdRatio = 0.35f;         // paddle
    t.parts[4].breakDv = 18.0f;           // paddle
    t.parts[4].hitDv = 22.0f;             // paddle
    t.parts[4].damage = 2.5f;             // paddle
    t.parts[4].lever = 1.4f;              // paddle
    t.parts[5].cost = 2.0f;               // claw
    t.parts[5].density = 3.0f;            // claw
    t.parts[5].friction = 1.2f;           // claw
    t.parts[5].grabDv = 16.0f;            // claw
    t.parts[5].regrabDelay = 0.5f;        // claw
    t.parts[5].breakDv = 15.0f;           // claw
    t.parts[5].hitDv = 12.0f;             // claw
    t.parts[5].damage = 1.0f;             // claw
    t.parts[5].lever = 0.6f;              // claw
    t.parts[6].cost = 2.0f;               // spinner
    t.parts[6].density = 4.0f;            // spinner
    t.parts[6].friction = 0.4f;           // spinner
    t.parts[6].speed = 26.0f;             // spinner
    t.parts[6].torquePerKg = 12.0f;       // spinner
    t.parts[6].torqueMax = 300.0f;        // spinner
    t.parts[6].idleRatio = 0.05f;         // spinner
    t.parts[6].breakDv = 18.0f;           // spinner
    t.parts[6].hitDv = 22.0f;             // spinner
    t.parts[6].damage = 2.5f;             // spinner
    t.parts[6].lever = 0.6f;              // spinner
    t.parts[7].cost = 1.0f;               // anchor
    t.parts[7].density = 5.0f;            // anchor
    t.parts[7].friction = 0.8f;           // anchor
    t.parts[7].breakDv = 22.0f;           // anchor
    t.parts[7].hitDv = 28.0f;             // anchor
    t.parts[7].damage = 1.2f;             // anchor
    t.parts[7].lever = 0.6f;              // anchor
    t.parts[8].cost = 2.0f;               // glove
    t.parts[8].density = 2.0f;            // glove
    t.parts[8].friction = 0.6f;           // glove
    t.parts[8].stroke = 1.0f;             // glove
    t.parts[8].extendSpeed = 20.0f;       // glove
    t.parts[8].forcePerKg = 120.0f;       // glove
    t.parts[8].forceMax = 2500.0f;        // glove
    t.parts[8].retractSpeed = 6.0f;       // glove
    t.parts[8].retractForcePerKg = 30.0f; // glove
    t.parts[8].breakDv = 18.0f;           // glove
    t.parts[8].hitDv = 20.0f;             // glove
    t.parts[8].damage = 0.4f;             // glove
    t.parts[8].lever = 0.6f;              // glove
    t.parts[8].punchTime = 0.25f;         // glove
    t.parts[8].knockback = 9.0f;          // glove
    t.parts[9].cost = 1.0f;               // balloon
    t.parts[9].density = 0.15f;           // balloon
    t.parts[9].friction = 0.3f;           // balloon
    t.parts[9].accel = 25.0f;             // balloon
    t.parts[9].thrustMax = 800.0f;        // balloon
    t.parts[9].fuel = 1.0f;               // balloon
    t.parts[9].regen = 0.4f;              // balloon
    t.parts[9].lockoutFuel = 0.2f;        // balloon
    t.parts[9].breakDv = 6.0f;            // balloon
    t.parts[9].hitDv = 6.0f;              // balloon
    t.parts[9].damage = 0.2f;             // balloon
    t.parts[9].lever = 0.3f;              // balloon
    t.parts[9].lift = 3.0f;               // balloon
    t.parts[10].cost = 1.0f;              // horn
    t.parts[10].density = 1.0f;           // horn
    t.parts[10].friction = 0.5f;          // horn
    t.parts[10].breakDv = 14.0f;          // horn
    t.parts[10].hitDv = 16.0f;            // horn
    t.parts[10].damage = 0.3f;            // horn
    t.parts[10].lever = 0.4f;             // horn
    t.parts[10].knockback = 7.0f;         // horn
    t.parts[10].honkRadius = 3.0f;        // horn
    t.parts[10].honkCooldown = 1.5f;      // horn
    t.parts[11].cost = 2.0f;              // magnet
    t.parts[11].density = 3.0f;           // magnet
    t.parts[11].friction = 0.5f;          // magnet
    t.parts[11].breakDv = 16.0f;          // magnet
    t.parts[11].hitDv = 14.0f;            // magnet
    t.parts[11].damage = 0.6f;            // magnet
    t.parts[11].lever = 0.5f;             // magnet
    t.parts[11].reach = 3.5f;             // magnet
    t.parts[11].pull = 22.0f;             // magnet
    t.parts[12].cost = 1.0f;              // suction
    t.parts[12].density = 1.5f;           // suction
    t.parts[12].friction = 1.0f;          // suction
    t.parts[12].grabDv = 16.0f;           // suction
    t.parts[12].regrabDelay = 1.2f;       // suction
    t.parts[12].holdTime = 3.0f;          // suction
    t.parts[12].breakDv = 16.0f;          // suction
    t.parts[12].hitDv = 14.0f;            // suction
    t.parts[12].damage = 0.5f;            // suction
    t.parts[12].lever = 0.5f;             // suction
    t.parts[13].cost = 1.0f;              // tape
    t.parts[13].density = 1.0f;           // tape
    t.parts[13].friction = 0.8f;          // tape
    t.parts[13].slots = 3.0f;             // tape
    t.parts[13].breakDv = 16.0f;          // tape
    t.parts[13].hitDv = 16.0f;            // tape
    t.parts[13].damage = 0.4f;            // tape
    t.parts[13].lever = 0.4f;             // tape
    LevelTuning& lv = t.levels;
    lv.bridge.pendulums = {{{12.0f, 7.2f, 5.0f, 1.0f, 4.5f, 0.0f},
                            {67.0f, 8.5f, 5.0f, 1.0f, 4.2f, 0.0f},
                            {74.0f, 8.5f, 5.0f, 1.0f, 4.2f, 1.5707963f}}};
    lv.bridge.pendulumBobRadius = 0.75f;
    lv.bridge.pendulumFriction = 0.1f;
    lv.bridge.pushers = {{{50.0f, 0.455f, 0.5f, 0.385f, 2.0f, 3.6f, 0.0f},
                          {57.0f, 0.455f, 0.5f, 0.385f, 1.5f, 3.2f, 3.1415927f}}};
    lv.bridge.conveyorSpeed = -3.0f;
    lv.bridge.finalConveyorSpeed = -3.5f;
    lv.ring = RingTuning{3.0f, 11.0f, 4.5f, 12.0f, 0.16f, 4.6f, 4.4f, 0.22f, 0.9f, 0.035f};
    lv.heist = HeistTuning{8.0f, 16.6f, 3.6f, 8.0f, 0.8f, 0.25f, 0.5f, 0.55f, 0.1f, 0.3f, 1.2f, 4.0f, 3.0f};
    return t;
}

bool parseTuning(const nlohmann::json& json, Tuning& t, std::string& error) {
    Tuning parsed = t;
    bool isOk = true;
    visitTuning(parsed, [&](const char* path, f32& field) {
        if (!isOk) {
            return;
        }
        const nlohmann::json* node = find(json, path);
        if (node == nullptr) {
            return; // missing fields keep their value
        }
        if (!node->is_number()) {
            error = std::string(path) + " must be a number";
            isOk = false;
            return;
        }
        const double value = node->get<double>();
        if (!std::isfinite(value) ||
            std::fabs(value) > static_cast<double>(std::numeric_limits<f32>::max())) {
            error = std::string(path) + " must be a finite number";
            isOk = false;
            return;
        }
        field = static_cast<f32>(value);
    });
    if (!isOk) {
        return false;
    }
    std::vector<std::string> known;
    visitTuning(parsed, [&](const char* path, f32&) { known.emplace_back(path); });
    std::vector<std::string> leaves;
    collectLeaves(json, "", leaves);
    for (const std::string& leaf : leaves) {
        if (std::find(known.begin(), known.end(), leaf) == known.end()) {
            error = "unknown tuning value " + leaf;
            return false;
        }
    }
    if (!validateTuning(parsed, error)) {
        return false;
    }
    t = parsed;
    return true;
}

bool validateTuning(const Tuning& t, std::string& error) {
    Tuning copy = t;
    bool isOk = true;
    visitTuning(copy, [&](const char* path, f32& field) {
        if (isOk && !std::isfinite(field)) {
            error = std::string(path) + " must be a finite number";
            isOk = false;
        }
    });
    if (!isOk) {
        return false;
    }
    constexpr f32 kLongest = 3600.0f; // seconds: an hour is longer than any phase should be
    const DurationTuning& d = t.durations;
    const std::array<Range, 22> ranges{{
        {"physics.tickHz", t.physics.tickHz, 10.0f, 480.0f},
        {"physics.subSteps", t.physics.subSteps, 1.0f, 16.0f},
        {"maxParts", t.maxParts, 0.0f, 255.0f},
        {"maxDebrisClusters", t.maxDebrisClusters, 0.0f, 4096.0f},
        {"lastHitMemorySeconds", t.lastHitMemorySeconds, 0.0f, kLongest},
        {"durations.build", d.build, 0.0f, kLongest},
        {"durations.rebuild", d.rebuild, 0.0f, kLongest},
        {"durations.event", d.event, 1.0f, kLongest},
        {"durations.countdown", d.countdown, 0.0f, kLongest},
        {"durations.outro", d.outro, 0.0f, kLongest},
        {"durations.finishRush", d.finishRush, 0.0f, kLongest},
        {"awardPoints", t.awardPoints, 0.0f, 1000.0f},
        {"mutators.chance", t.mutators.chance, 0.0f, 1.0f},
        {"market.discount", t.market.discount, 0.0f, 1.0f},
        {"autoPickupDelay", t.autoPickupDelay, 0.0f, kLongest},
        {"autoPickupRadius", t.autoPickupRadius, 0.0f, 20.0f},
        {"core.thrustTopSpeed", t.core.thrustTopSpeed, 0.0f, 100.0f},
        {"sumo.minHalf", t.sumo.minHalf, 1.0f, t.sumo.halfWidth},
        {"sumo.shrinkDelay", t.sumo.shrinkDelay, 0.0f, kLongest},
        {"sumo.shrinkRate", t.sumo.shrinkRate, 0.0f, 10.0f},
        {"sumo.suddenDeath", t.sumo.suddenDeath, 0.0f, kLongest},
        {"sumo.finalHalf", t.sumo.finalHalf, 0.0f, t.sumo.minHalf},
    }};
    for (const Range& r : ranges) {
        if (r.value < r.min || r.value > r.max) {
            char line[160];
            std::snprintf(line, sizeof line, "%s must be within [%g, %g], got %g", r.path,
                          static_cast<double>(r.min), static_cast<double>(r.max),
                          static_cast<double>(r.value));
            error = line;
            return false;
        }
    }
    for (std::size_t i = 0; i < t.placementPoints.size(); ++i) {
        if (t.placementPoints[i] < 0.0f || t.placementPoints[i] > 1000.0f) {
            error = "placementPoints." + std::to_string(i) + " must be within [0, 1000]";
            return false;
        }
    }
    return true;
}

bool applyOverrides(std::string_view text, Tuning& t, std::string& error) {
    Tuning changed = t;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t comma = text.find(',', start);
        const std::string item = trimSpaces(
            text.substr(start, comma == std::string_view::npos ? text.size() - start : comma - start));
        start = comma == std::string_view::npos ? text.size() + 1 : comma + 1;
        if (item.empty()) {
            continue;
        }
        const std::size_t eq = item.find('=');
        if (eq == std::string::npos) {
            error = "expected path=value, got \"" + item + "\"";
            return false;
        }
        const std::string path = trimSpaces(std::string_view(item).substr(0, eq));
        const std::string value = trimSpaces(std::string_view(item).substr(eq + 1));
        char* end = nullptr;
        errno = 0;
        const f32 number = std::strtof(value.c_str(), &end);
        if (value.empty() || errno != 0 || *end != '\0') {
            error = path;
            error += ": \"";
            error += value;
            error += "\" is not a number";
            return false;
        }
        bool isFound = false;
        visitTuning(changed, [&](const char* p, f32& field) {
            if (!isFound && path == p) {
                field = number;
                isFound = true;
            }
        });
        if (!isFound) {
            error = "no tuning value named " + path;
            return false;
        }
    }
    if (!validateTuning(changed, error)) {
        return false;
    }
    t = changed;
    return true;
}

std::string describeChanges(const Tuning& t, const Tuning& base) {
    std::vector<f32> baseValues;
    Tuning copy = base;
    visitTuning(copy, [&](const char*, f32& v) { baseValues.push_back(v); });
    std::string out;
    std::size_t i = 0;
    Tuning current = t;
    visitTuning(current, [&](const char* path, f32& v) {
        if (v != baseValues[i]) {
            char number[32];
            std::snprintf(number, sizeof number, "%g", static_cast<double>(v));
            out += (out.empty() ? "" : ",") + std::string(path) + "=" + number;
        }
        ++i;
    });
    return out;
}

u64 hashTuning(const Tuning& t) {
    Fnv1a64 h;
    Tuning copy = t;
    visitTuning(copy, [&](const char*, f32& v) { h.addValue(v); });
    return h.digest();
}

} // namespace nuts_bolts::game
