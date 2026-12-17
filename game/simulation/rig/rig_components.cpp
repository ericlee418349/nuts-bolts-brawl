#include "rig/rig_components.hpp"

#include "ecs/world.hpp"

namespace nuts_bolts::game {

void registerRigComponents(ecs::World& w) {
    w.registerComponent<Rig>("Rig");
    w.registerComponent<RigDesign>("RigDesign");
    w.registerComponent<RigPart>("RigPart");
    w.registerComponent<PartJoint>("PartJoint");
    w.registerComponent<PartStress>("PartStress");
    w.registerComponent<Thruster>("Thruster");
    w.registerComponent<Grip>("Grip");
    w.registerComponent<Punch>("Punch");
    w.registerComponent<Debris>("Debris");
    w.registerComponent<DebrisCluster>("DebrisCluster");
    w.registerComponent<HitSource>("HitSource");
    w.registerComponent<DroppedBy>("DroppedBy");
    w.registerComponent<GameEvents>("GameEvents");
    w.registerComponent<ActiveTuning>("ActiveTuning");
    w.registerComponent<ArenaState>("ArenaState");
    w.registerComponent<Horn>("Horn");
    w.registerComponent<Magnet>("Magnet");
    w.registerComponent<Suction>("Suction");
    w.registerComponent<Tape>("Tape");
    w.registerComponent<TapedTo>("TapedTo");
}

} // namespace nuts_bolts::game
