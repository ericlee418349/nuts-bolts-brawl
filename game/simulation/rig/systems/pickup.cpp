#include "rig/rig_systems.hpp"

#include <algorithm>
#include <array>

#include "ecs/world.hpp"
#include "input/player_input.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_assembly.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using input::PlayerInput;
using physics::Pose;

} // namespace

void attachDebrisSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = getActiveTuning(w);
    struct PickedCluster {
        ecs::Entity rig;
        ecs::Entity cluster;
    };
    std::array<PickedCluster, kMaxRigs> picks{};
    u32 pickCount = 0;
    // Loose this many ticks, a piece goes back to the rig that lost it on touch.
    const u64 settleTicks = ctx.dt > 0.0f ? static_cast<u64>(std::max(0.0f, t.autoPickupDelay) / ctx.dt) : 0u;
    w.query<Rig, PlayerInput, Pose>().each([&](ecs::Entity e, Rig& rig, const PlayerInput& in,
                                               const Pose& pose) {
        if (pickCount == kMaxRigs) {
            return;
        }
        // Holding pick grabs the nearest piece in reach, anyone's; without it a rig only takes
        // back its own pieces, by touching them.
        rig.pickHold = isHeld(in.current, kButtonPick) ? rig.pickHold + ctx.dt : 0.0f;
        const bool isReaching = rig.pickHold >= t.scavengeHoldSeconds;
        if (isReaching) {
            rig.pickHold = 0.0f;
        }
        const f32 reach = isReaching ? t.scavengeRadius : t.autoPickupRadius;
        ecs::Entity best;
        f32 bestD = reach * reach;
        // Only pieces that fit the part limit: the nearest one that does not must not hide the rest.
        const u32 limit = std::min(kMaxParts, static_cast<u32>(t.maxParts));
        const u32 count = w.get<RigDesign>(e)->blueprint.count;
        const u32 room = count < limit ? limit - count : 0u;
        w.query<RigPart, Pose, Debris>().each([&](ecs::Entity, const RigPart& p, const Pose& piece, Debris&) {
            const f32 d = lengthSq(piece.position - pose.position);
            const DebrisCluster* dc = w.get<DebrisCluster>(p.owner);
            if (d >= bestD || dc == nullptr || dc->blueprint.count > room) {
                return;
            }
            const bool canTakeBack = dc->formerOwner == rig.player && ctx.tick >= dc->bornTick + settleTicks;
            if (isReaching || canTakeBack) {
                bestD = d;
                best = p.owner;
            }
        });
        if (!best.isNull()) {
            picks[pickCount++] = PickedCluster{e, best};
        }
    });
    for (u32 i = 0; i < pickCount; ++i) {
        if (w.isAlive(picks[i].cluster)) { // two rigs may reach for the same piece
            attachCluster(w, picks[i].rig, picks[i].cluster);
        }
    }
}

} // namespace nuts_bolts::game
