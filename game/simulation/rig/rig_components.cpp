#include "rig/rig_components.hpp"

#include "ecs/world.hpp"

namespace nuts_bolts::game {

void RegisterRigComponents(ecs::World& w) {
    w.RegisterComponent<Rig>("Rig");
    w.RegisterComponent<RigDesign>("RigDesign");
    w.RegisterComponent<RigPart>("RigPart");
    w.RegisterComponent<PartJoint>("PartJoint");
    w.RegisterComponent<PartStress>("PartStress");
    w.RegisterComponent<Thruster>("Thruster");
    w.RegisterComponent<Grip>("Grip");
    w.RegisterComponent<Punch>("Punch");
    w.RegisterComponent<Debris>("Debris");
    w.RegisterComponent<DebrisCluster>("DebrisCluster");
    w.RegisterComponent<HitSource>("HitSource");
    w.RegisterComponent<DroppedBy>("DroppedBy");
    w.RegisterComponent<GameEvents>("GameEvents");
    w.RegisterComponent<ActiveTuning>("ActiveTuning");
    w.RegisterComponent<ArenaState>("ArenaState");
    w.RegisterComponent<Horn>("Horn");
    w.RegisterComponent<Magnet>("Magnet");
    w.RegisterComponent<Suction>("Suction");
    w.RegisterComponent<Tape>("Tape");
    w.RegisterComponent<TapedTo>("TapedTo");
}

} // namespace nuts_bolts::game
