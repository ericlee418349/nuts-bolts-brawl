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
    registerEventComponents(w);
    w.registerComponent<InputLog>("InputLog");
}

// The Scheduler runs the phases in order and, within a phase, the systems in the order they are
// added: read from top to bottom, this is one tick. Changing the order changes every hash.
void addSimulationSystems(ecs::Scheduler& s, const ArenaOptions& options) {
    using ecs::Phase;

    s.add(Phase::Input, "beginTick", &beginTickSystem);
    s.add(Phase::Input, "readPlayerInput", &input::readPlayerInputSystem);

    s.add(Phase::PreSim, "rigGround", &rigGroundSystem);
    s.add(Phase::PreSim, "rigMove", &rigMoveSystem);
    s.add(Phase::PreSim, "partDrive", &partDriveSystem);
    s.add(Phase::PreSim, "hornBlast", &hornBlastSystem);
    s.add(Phase::PreSim, "magnetPull", &magnetPullSystem);
    if (options.event) {
        s.add(Phase::PreSim, "hazardMotion", &hazardMotionSystem);
        s.add(Phase::PreSim, "sumoLips", &sumoLipSystem);
        if (options.mutator == Mutator::Wind) {
            s.add(Phase::PreSim, "wind", &windSystem);
        }
    }

    physics::addPhysicsSystems(s); // Physics: physicsStep, poseReadback

    s.add(Phase::PostSim, "hitAccumulate", &hitAccumulateSystem);
    s.add(Phase::PostSim, "grip", &gripSystem);
    s.add(Phase::PostSim, "suction", &suctionSystem);
    s.add(Phase::PostSim, "tape", &tapeSystem);
    s.add(Phase::PostSim, "break", &breakSystem);
    s.add(Phase::PostSim, "pickup", &pickupSystem);
    s.add(Phase::PostSim, "cleanup", &cleanupSystem);

    if (options.event) {
        s.add(Phase::Rules, "eventRules", &eventRulesSystem);
        s.add(Phase::Rules, "eventLife", &eventLifeSystem);
        s.add(Phase::Rules, "ghosts", &ghostSystem);
        s.add(Phase::Rules, "eventClock", &eventClockSystem);
    }
}

void addRecordSystems(ecs::Scheduler& s) {
    s.add(ecs::Phase::Record, "recordInput", &recordInputSystem);
}

} // namespace nuts_bolts::game
