#include "view/body_visual.hpp"

#include <algorithm>

#include "arena/arena.hpp"
#include "event/event_components.hpp"
#include "level/level_components.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

BodyVisual describeBody(ecs::World& sim, ecs::Entity e, b2BodyId body) {
    BodyVisual v{VisualKind::Prop, PartType::Count, 0, 0, 0.0f, 0};
    if (sim.has<StaticBox>(e)) {
        v.kind = VisualKind::Terrain;
        return v;
    }
    if (const GhostHazard* h = sim.get<GhostHazard>(e)) {
        v.kind = VisualKind::Part; // drawn in the colour of the ghost who dropped it
        v.player = h->player;
        v.active = 1;
        return v;
    }
    if (sim.has<Ball>(e)) {
        v.kind = VisualKind::Ball;
        return v;
    }
    if (const Rig* rig = sim.get<Rig>(e)) {
        v.kind = VisualKind::Core;
        v.player = rig->player;
        v.stress = sim.get<PartStress>(e)->stress;
        return v;
    }
    if (const RigPart* part = sim.get<RigPart>(e)) {
        v.type = part->type;
        v.active = part->active;
        if (const PartStress* s = sim.get<PartStress>(e)) {
            v.stress = s->stress;
        }
        if (sim.has<Debris>(e)) {
            v.kind = VisualKind::Debris;
            if (const DebrisCluster* dc = sim.get<DebrisCluster>(part->owner)) {
                v.player = dc->formerOwner;
            }
        } else {
            v.kind = VisualKind::Part;
            if (const Rig* owner = sim.get<Rig>(part->owner)) {
                v.player = owner->player;
            }
        }
        return v;
    }
    v.round = b2Body_GetType(body) == b2_kinematicBody ? 2 : 0;
    return v;
}

u32 captureShapes(b2BodyId body, std::span<ShapeDesc> out) {
    std::array<b2ShapeId, kMaxBodyShapes> ids{};
    const int n = b2Body_GetShapes(body, ids.data(), static_cast<int>(ids.size()));
    u32 count = 0;
    for (int i = 0; i < n && count < out.size(); ++i) {
        const b2ShapeId id = ids[static_cast<std::size_t>(i)];
        ShapeDesc d;
        d.sensor = b2Shape_IsSensor(id) ? 1 : 0;
        switch (b2Shape_GetType(id)) {
        case b2_circleShape: {
            const b2Circle c = b2Shape_GetCircle(id);
            d.center = physics::toVec2(c.center);
            d.radius = c.radius;
            break;
        }
        case b2_polygonShape: {
            const b2Polygon p = b2Shape_GetPolygon(id);
            d.count = static_cast<u8>(std::min<int>(p.count, static_cast<int>(kMaxShapePoints)));
            for (u32 k = 0; k < d.count; ++k) {
                d.points[k] = physics::toVec2(p.vertices[k]);
            }
            break;
        }
        default:
            continue;
        }
        out[count++] = d;
    }
    return count;
}

} // namespace nuts_bolts::game
