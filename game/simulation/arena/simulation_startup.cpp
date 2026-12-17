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

void RegisterSimulationComponents(ecs::World& w) {
    physics::RegisterPhysicsComponents(w);
    w.RegisterComponent<input::PlayerInput>("PlayerInput");
    RegisterRigComponents(w);
    RegisterLevelComponents(w);
    RegisterContestComponents(w);
    w.RegisterComponent<InputLog>("InputLog");
}

// The Scheduler runs the phases in order and, within a phase, the systems in the order they are
// added: read from top to bottom, this is one tick. Changing the order changes every hash.
void AddSimulationSystems(ecs::Scheduler& s, const ArenaOptions& options) {
    using ecs::Phase;

    s.Add(Phase::Input, "BeginTick", &BeginTickSystem);
    s.Add(Phase::Input, "ReadPlayerInput", &input::ReadPlayerInputSystem);

    s.Add(Phase::PreSim, "UpdateRigGrounded", &UpdateRigGroundedSystem);
    s.Add(Phase::PreSim, "MoveRig", &MoveRigSystem);
    s.Add(Phase::PreSim, "DrivePart", &DrivePartSystem);
    s.Add(Phase::PreSim, "ApplyHornBlast", &ApplyHornBlastSystem);
    s.Add(Phase::PreSim, "ApplyMagnetPull", &ApplyMagnetPullSystem);
    if (options.hasContest) {
        s.Add(Phase::PreSim, "MoveHazard", &MoveHazardSystem);
        s.Add(Phase::PreSim, "MoveSumoLip", &MoveSumoLipSystem);
        if (options.mutator == Mutator::Wind) {
            s.Add(Phase::PreSim, "ApplyWind", &ApplyWindSystem);
        }
    }

    physics::AddPhysicsSystems(s); // Physics: physicsStep, poseReadback

    s.Add(Phase::PostSim, "AccumulateHit", &AccumulateHitSystem);
    s.Add(Phase::PostSim, "UpdateGrip", &UpdateGripSystem);
    s.Add(Phase::PostSim, "UpdateSuction", &UpdateSuctionSystem);
    s.Add(Phase::PostSim, "UpdateTape", &UpdateTapeSystem);
    s.Add(Phase::PostSim, "BreakPart", &BreakPartSystem);
    s.Add(Phase::PostSim, "AttachDebris", &AttachDebrisSystem);
    s.Add(Phase::PostSim, "EnforceBodyLimits", &EnforceBodyLimitsSystem);

    if (options.hasContest) {
        s.Add(Phase::Rules, "EvaluateContestRules", &EvaluateContestRulesSystem);
        s.Add(Phase::Rules, "UpdateContestantLife", &UpdateContestantLifeSystem);
        s.Add(Phase::Rules, "UpdateGhost", &UpdateGhostSystem);
        s.Add(Phase::Rules, "UpdateContestClock", &UpdateContestClockSystem);
    }
}

void AddRecordSystems(ecs::Scheduler& s) {
    s.Add(ecs::Phase::Record, "RecordInput", &RecordInputSystem);
}

} // namespace nuts_bolts::game
