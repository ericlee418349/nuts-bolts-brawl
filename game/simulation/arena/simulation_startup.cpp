#include "arena/simulation_startup.hpp"

#include "event/event_components.hpp"
#include "event/event_systems.hpp"
#include "event/ghosts.hpp"
#include "input/player_input.hpp"
#include "level/level_components.hpp"
#include "physics/physics_systems.hpp"
#include "replay/input_log.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_systems.hpp"

namespace nuts_bolts::game {

void registerSimulationComponents(ecs::World& w) {
    physics::registerPhysicsComponents(w);
    w.registerComponent<input::PlayerInput>("PlayerInput");
    registerRigComponents(w);
    registerLevelComponents(w);
    registerContestComponents(w);
    w.registerComponent<InputLog>("InputLog");
}

// The Scheduler runs the phases in order and, within a phase, the systems in the order they are
// added: read from top to bottom, this is one tick. Changing the order changes every hash.
void addSimulationSystems(ecs::Scheduler& s, const ArenaOptions& options) {
    using ecs::Phase;

    s.add(Phase::Input, "BeginTick", &beginTickSystem);
    s.add(Phase::Input, "ReadPlayerInput", &input::readPlayerInputSystem);

    s.add(Phase::PreSim, "UpdateRigGrounded", &updateRigGroundedSystem);
    s.add(Phase::PreSim, "MoveRig", &moveRigSystem);
    s.add(Phase::PreSim, "DrivePart", &drivePartSystem);
    s.add(Phase::PreSim, "ApplyHornBlast", &applyHornBlastSystem);
    s.add(Phase::PreSim, "ApplyMagnetPull", &applyMagnetPullSystem);
    if (options.hasContest) {
        s.add(Phase::PreSim, "MoveHazard", &moveHazardSystem);
        s.add(Phase::PreSim, "MoveSumoLip", &moveSumoLipSystem);
        if (options.mutator == Mutator::Wind) {
            s.add(Phase::PreSim, "ApplyWind", &applyWindSystem);
        }
    }

    physics::addPhysicsSystems(s); // Physics: physicsStep, poseReadback

    s.add(Phase::PostSim, "AccumulateHit", &accumulateHitSystem);
    s.add(Phase::PostSim, "UpdateGrip", &updateGripSystem);
    s.add(Phase::PostSim, "UpdateSuction", &updateSuctionSystem);
    s.add(Phase::PostSim, "UpdateTape", &updateTapeSystem);
    s.add(Phase::PostSim, "BreakPart", &breakPartSystem);
    s.add(Phase::PostSim, "AttachDebris", &attachDebrisSystem);
    s.add(Phase::PostSim, "EnforceBodyLimits", &enforceBodyLimitsSystem);

    if (options.hasContest) {
        s.add(Phase::Rules, "EvaluateContestRules", &evaluateContestRulesSystem);
        s.add(Phase::Rules, "UpdateContestantLife", &updateContestantLifeSystem);
        s.add(Phase::Rules, "UpdateGhost", &updateGhostSystem);
        s.add(Phase::Rules, "UpdateContestClock", &updateContestClockSystem);
    }
}

void addRecordSystems(ecs::Scheduler& s) {
    s.add(ecs::Phase::Record, "RecordInput", &recordInputSystem);
}

} // namespace nuts_bolts::game
