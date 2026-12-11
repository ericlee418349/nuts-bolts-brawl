#pragma once

// Field list for visitTuning. The order is part of the replay format (hashTuning), so new
// fields go at the end of their group.

#include <string>

namespace prosthetic::game {

template <class V>
void visitTuning(Tuning& t, V&& v) {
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
    v("durations.build", t.durations.build);
    v("durations.rebuild", t.durations.rebuild);
    v("durations.event", t.durations.event);
    v("durations.countdown", t.durations.countdown);
    v("durations.outro", t.durations.outro);
    v("durations.vote", t.durations.vote);
    v("durations.voteReveal", t.durations.voteReveal);
    v("durations.finishRush", t.durations.finishRush);
    v("budget.initial", t.budget.initial);
    v("budget.perRound", t.budget.perRound);
    v("replay.hz", t.replay.hz);
    v("replay.bufferSeconds", t.replay.bufferSeconds);
    v("replay.clipHalfSeconds", t.replay.clipHalfSeconds);
    v("replay.slowmo", t.replay.slowmo);
    v("replay.angularWeight", t.replay.angularWeight);
    v("replay.breakWeight", t.replay.breakWeight);
    v("placementPoints.0", t.placementPoints[0]);
    v("placementPoints.1", t.placementPoints[1]);
    v("placementPoints.2", t.placementPoints[2]);
    v("placementPoints.3", t.placementPoints[3]);
    v("physics.tickHz", t.physics.tickHz);
    v("physics.subSteps", t.physics.subSteps);
    v("physics.hitEventThreshold", t.physics.hitEventThreshold);
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        PartStats& p = t.parts[i];
        const std::string base = std::string("parts.") + kPartKeys[i] + ".";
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
    }
}

} // namespace prosthetic::game
