#pragma once

// Field list for VisitTuning. The order is part of the replay format (HashTuning), so new
// fields go at the end of their group.

#include <string>

namespace nuts_bolts::game {

template <class V>
void VisitTuning(Tuning& t, V&& v) {
    v("gravity", t.gravity);
    v("maxLinearSpeed", t.maxLinearSpeed);
    v("maxAngularSpeed", t.maxAngularSpeed);
    v("maxParts", t.maxParts);
    v("massRatioLimit", t.massRatioLimit);
    v("breakMultiplier", t.breakMultiplier);
    v("motorMultiplier", t.motorMultiplier);
    v("breakGraceSeconds", t.breakGraceSeconds);
    v("breakCooldownSeconds", t.breakCooldownSeconds);
    v("stressDecayPerSec", t.stressDecayPerSec);
    v("minRestMass", t.minRestMass);
    v("attackImpulseMin", t.attackImpulseMin);
    v("hitScale.rig", t.hitScale.rig);
    v("hitScale.hazard", t.hitScale.hazard);
    v("hitScale.hazardJoint", t.hitScale.hazardJoint);
    v("hitScale.ball", t.hitScale.ball);
    v("hitScale.debris", t.hitScale.debris);
    v("hitScale.ownDebris", t.hitScale.ownDebris);
    v("hitstopSeconds", t.hitstopSeconds);
    v("respawnDelay", t.respawnDelay);
    v("scavengeHoldSeconds", t.scavengeHoldSeconds);
    v("scavengeRadius", t.scavengeRadius);
    v("maxDebrisClusters", t.maxDebrisClusters);
    v("lastHitMemorySeconds", t.lastHitMemorySeconds);
    v("core.radius", t.core.radius);
    v("core.density", t.core.density);
    v("core.friction", t.core.friction);
    v("core.moveAccel", t.core.moveAccel);
    v("core.speedMassRef", t.core.speedMassRef);
    v("core.airAccelRatio", t.core.airAccelRatio);
    v("core.maxMoveSpeed", t.core.maxMoveSpeed);
    v("core.jumpSpeed", t.core.jumpSpeed);
    v("core.jumpCooldown", t.core.jumpCooldown);
    v("core.selfRightAngle", t.core.selfRightAngle);
    v("core.selfRightSpeed", t.core.selfRightSpeed);
    v("core.thrustTopSpeed", t.core.thrustTopSpeed);
    v("durations.build", t.durations.build);
    v("durations.rebuild", t.durations.rebuild);
    v("durations.event", t.durations.event);
    v("durations.countdown", t.durations.countdown);
    v("durations.outro", t.durations.outro);
    v("durations.finishRush", t.durations.finishRush);
    v("budget.initial", t.budget.initial);
    v("budget.perRound", t.budget.perRound);
    v("placementPoints.0", t.placementPoints[0]);
    v("placementPoints.1", t.placementPoints[1]);
    v("placementPoints.2", t.placementPoints[2]);
    v("placementPoints.3", t.placementPoints[3]);
    v("physics.tickHz", t.physics.tickHz);
    v("physics.subSteps", t.physics.subSteps);
    v("physics.hitEventThreshold", t.physics.hitEventThreshold);
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        PartStats& p = t.parts[i];
        const std::string base = std::string("parts.") + PART_KEYS[i] + ".";
        v((base + "cost").c_str(), p.cost);
        v((base + "density").c_str(), p.density);
        v((base + "friction").c_str(), p.friction);
        v((base + "limit").c_str(), p.limit);
        v((base + "swing").c_str(), p.swing);
        v((base + "speed").c_str(), p.speed);
        v((base + "gain").c_str(), p.gain);
        v((base + "torquePerKg").c_str(), p.torquePerKg);
        v((base + "torqueMax").c_str(), p.torqueMax);
        v((base + "holdRatio").c_str(), p.holdRatio);
        v((base + "idleRatio").c_str(), p.idleRatio);
        v((base + "stroke").c_str(), p.stroke);
        v((base + "extendSpeed").c_str(), p.extendSpeed);
        v((base + "forcePerKg").c_str(), p.forcePerKg);
        v((base + "forceMax").c_str(), p.forceMax);
        v((base + "retractSpeed").c_str(), p.retractSpeed);
        v((base + "retractForcePerKg").c_str(), p.retractForcePerKg);
        v((base + "accel").c_str(), p.accel);
        v((base + "thrustMax").c_str(), p.thrustMax);
        v((base + "fuel").c_str(), p.fuel);
        v((base + "regen").c_str(), p.regen);
        v((base + "lockoutFuel").c_str(), p.lockoutFuel);
        v((base + "grabDv").c_str(), p.grabDv);
        v((base + "regrabDelay").c_str(), p.regrabDelay);
        v((base + "breakDv").c_str(), p.breakDv);
        v((base + "hitDv").c_str(), p.hitDv);
        v((base + "damage").c_str(), p.damage);
        v((base + "lever").c_str(), p.lever);
        v((base + "punchTime").c_str(), p.punchTime);
        v((base + "knockback").c_str(), p.knockback);
        v((base + "lift").c_str(), p.lift);
        v((base + "honkRadius").c_str(), p.honkRadius);
        v((base + "honkCooldown").c_str(), p.honkCooldown);
        v((base + "reach").c_str(), p.reach);
        v((base + "pull").c_str(), p.pull);
        v((base + "holdTime").c_str(), p.holdTime);
        v((base + "slots").c_str(), p.slots);
    }

    for (std::size_t i = 0; i < t.levels.bridge.pendulums.size(); ++i) {
        const std::string base = "levels.bridge.pendulums." + std::to_string(i) + ".";
        PendulumTuning& h = t.levels.bridge.pendulums[i];
        v((base + "x").c_str(), h.x);
        v((base + "pivotY").c_str(), h.pivotY);
        v((base + "length").c_str(), h.length);
        v((base + "amplitude").c_str(), h.amplitude);
        v((base + "period").c_str(), h.period);
        v((base + "phase").c_str(), h.phase);
    }
    v("levels.bridge.pendulumBobRadius", t.levels.bridge.pendulumBobRadius);
    v("levels.bridge.pendulumFriction", t.levels.bridge.pendulumFriction);
    for (std::size_t i = 0; i < t.levels.bridge.pushers.size(); ++i) {
        const std::string base = "levels.bridge.pushers." + std::to_string(i) + ".";
        PusherTuning& h = t.levels.bridge.pushers[i];
        v((base + "x").c_str(), h.x);
        v((base + "y").c_str(), h.y);
        v((base + "halfW").c_str(), h.halfW);
        v((base + "halfH").c_str(), h.halfH);
        v((base + "amplitude").c_str(), h.amplitude);
        v((base + "period").c_str(), h.period);
        v((base + "phase").c_str(), h.phase);
    }
    v("levels.bridge.conveyorSpeed", t.levels.bridge.conveyorSpeed);
    v("levels.bridge.finalConveyorSpeed", t.levels.bridge.finalConveyorSpeed);
    v("levels.ring.lives", t.levels.ring.lives);
    v("levels.ring.maxHalf", t.levels.ring.maxHalf);
    v("levels.ring.minHalf", t.levels.ring.minHalf);
    v("levels.ring.shrinkDelay", t.levels.ring.shrinkDelay);
    v("levels.ring.shrinkRate", t.levels.ring.shrinkRate);
    v("levels.ring.hubY", t.levels.ring.hubY);
    v("levels.ring.sweeperHalfLength", t.levels.ring.sweeperHalfLength);
    v("levels.ring.sweeperHalfThickness", t.levels.ring.sweeperHalfThickness);
    v("levels.ring.sweepBaseSpeed", t.levels.ring.sweepBaseSpeed);
    v("levels.ring.sweepSpeedGain", t.levels.ring.sweepSpeedGain);
    v("levels.heist.gravity", t.levels.heist.gravity);
    v("levels.heist.goalLine", t.levels.heist.goalLine);
    v("levels.heist.goalTop", t.levels.heist.goalTop);
    v("levels.heist.ballSpawnY", t.levels.heist.ballSpawnY);
    v("levels.heist.ballRadius", t.levels.heist.ballRadius);
    v("levels.heist.ballDensity", t.levels.heist.ballDensity);
    v("levels.heist.ballFriction", t.levels.heist.ballFriction);
    v("levels.heist.ballRestitution", t.levels.heist.ballRestitution);
    v("levels.heist.ballLinearDamping", t.levels.heist.ballLinearDamping);
    v("levels.heist.ballAngularDamping", t.levels.heist.ballAngularDamping);
    v("levels.heist.goalResetSeconds", t.levels.heist.goalResetSeconds);
    v("levels.heist.ballResetKick", t.levels.heist.ballResetKick);
    v("levels.heist.goalsToWin", t.levels.heist.goalsToWin);
    v("sumo.halfWidth", t.sumo.halfWidth);
    v("sumo.lipHeight", t.sumo.lipHeight);
    v("sumo.lives", t.sumo.lives);
    v("sumo.friction", t.sumo.friction);
    v("sumo.minHalf", t.sumo.minHalf);
    v("sumo.shrinkDelay", t.sumo.shrinkDelay);
    v("sumo.shrinkRate", t.sumo.shrinkRate);
    v("sumo.suddenDeath", t.sumo.suddenDeath);
    v("sumo.finalHalf", t.sumo.finalHalf);
    v("hill.boulderRadius", t.hill.boulderRadius);
    v("hill.boulderDensity", t.hill.boulderDensity);
    v("hill.boulderFriction", t.hill.boulderFriction);
    v("hill.boulderBounce", t.hill.boulderBounce);
    v("hill.firstBoulder", t.hill.firstBoulder);
    v("hill.boulderInterval", t.hill.boulderInterval);
    v("hill.boulderJitter", t.hill.boulderJitter);
    v("hill.boulderKick", t.hill.boulderKick);
    v("hill.boulderLife", t.hill.boulderLife);
    v("mutators.chance", t.mutators.chance);
    v("mutators.lowGravity", t.mutators.lowGravity);
    v("mutators.iceFriction", t.mutators.iceFriction);
    v("mutators.windAccel", t.mutators.windAccel);
    v("mutators.windPeriod", t.mutators.windPeriod);
    v("market.pickSeconds", t.market.pickSeconds);
    v("market.discount", t.market.discount);
    v("awardPoints", t.awardPoints);
    v("ghosts.speed", t.ghosts.speed);
    v("ghosts.dropCooldown", t.ghosts.dropCooldown);
    v("ghosts.hazardLife", t.ghosts.hazardLife);
    v("ghosts.bananaFriction", t.ghosts.bananaFriction);
    v("ghosts.springRestitution", t.ghosts.springRestitution);
    v("autoPickupDelay", t.autoPickupDelay);
    v("autoPickupRadius", t.autoPickupRadius);
}

} // namespace nuts_bolts::game
