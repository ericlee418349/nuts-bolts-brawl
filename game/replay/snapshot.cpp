#include "replay/snapshot.hpp"

#include <algorithm>

#include "ecs/singleton.hpp"
#include "event/event_components.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/arena.hpp"

namespace prosthetic::game {

using physics::Pose;
using physics::RigidBody;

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

namespace {

bool sameShape(b2ShapeId a, b2ShapeId b) {
    return a.index1 == b.index1 && a.world0 == b.world0 && a.generation == b.generation;
}

// The body's current shape set, capturing it if the body is new or its shapes changed.
u16 shapeSetOf(SnapshotRing& ring, ecs::Entity e, b2BodyId body) {
    std::array<b2ShapeId, kMaxBodyShapes> ids{};
    const int n = b2Body_GetShapes(body, ids.data(), static_cast<int>(ids.size()));
    const u32 index = e.index();
    if (index >= ring.byIndex.size()) {
        ring.byIndex.resize(index + 1); // only past the World's entity high-water mark
    }
    BodyShapeKey& key = ring.byIndex[index];
    if (key.body == e && key.count == n && (n == 0 || sameShape(key.first, ids[0]))) {
        return key.set;
    }
    std::array<ShapeDesc, kMaxBodyShapes> captured{};
    const u32 count = captureShapes(body, captured);
    if (ring.sets.size() == ring.sets.capacity() || ring.shapes.size() + count > ring.shapes.capacity()) {
        ring.libraryFull = 1;
        key = BodyShapeKey{e, n > 0 ? ids[0] : b2_nullShapeId, static_cast<u16>(n), kNoShapeSet};
        return kNoShapeSet;
    }
    const u32 first = static_cast<u32>(ring.shapes.size());
    ring.shapes.insert(ring.shapes.end(), captured.begin(), captured.begin() + count);
    const u16 set = static_cast<u16>(ring.sets.size());
    ring.sets.push_back(ShapeSet{first, static_cast<u16>(count)});
    key = BodyShapeKey{e, n > 0 ? ids[0] : b2_nullShapeId, static_cast<u16>(n), set};
    return set;
}

} // namespace

void attachSnapshots(Arena& arena, const Tuning& t, const SnapshotLimits& limits) {
    SnapshotRing ring;
    ring.interval = std::max(1u, static_cast<u32>(t.physics.tickHz / std::max(t.replay.hz, 1.0f) + 0.5f));
    ring.capacity = std::max(
        2u,
        static_cast<u32>(t.replay.bufferSeconds * t.physics.tickHz / static_cast<f32>(ring.interval)) + 1u);
    ring.perFrame = limits.bodiesPerFrame;
    ring.frames.resize(ring.capacity);
    ring.samples.resize(static_cast<std::size_t>(ring.capacity) * ring.perFrame);
    ring.shapes.reserve(limits.maxShapes);
    ring.sets.reserve(std::min<u32>(limits.maxSets, kNoShapeSet));
    ring.byIndex.resize(1024);
    arena.world.spawnWith(std::move(ring));
    arena.scheduler.add(ecs::Phase::Record, "snapshot", &snapshotSystem);
}

void snapshotSystem(ecs::World& w, const ecs::TickContext& ctx) {
    SnapshotRing& ring = ecs::singleton<SnapshotRing>(w);
    if (ctx.tick % ring.interval != 0) {
        return;
    }
    const u32 slot = static_cast<u32>(ring.written % ring.capacity);
    SnapshotFrame& frame = ring.frames[slot];
    frame.tick = ctx.tick;
    frame.count = 0;
    BodySample* out = ring.samples.data() + static_cast<std::size_t>(slot) * ring.perFrame;
    w.query<RigidBody, Pose>().each([&](ecs::Entity e, const RigidBody& rb, const Pose& pose) {
        if (frame.count == ring.perFrame) {
            return;
        }
        const BodyVisual look = describeBody(w, e, rb.id);
        out[frame.count++] = BodySample{pose,        look.stress, shapeSetOf(ring, e, rb.id),
                                        look.kind,   look.type,   look.player,
                                        look.active, look.round};
    });
    frame.ghostCount = 0;
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) {
        if (frame.ghostCount < frame.ghosts.size()) {
            frame.ghosts[frame.ghostCount++] = GhostSample{g.pos, g.player};
        }
    });
    ++ring.written;
}

u64 oldestFrame(const SnapshotRing& ring) {
    return ring.written > ring.capacity ? ring.written - ring.capacity : 0;
}

const SnapshotFrame* frameAt(const SnapshotRing& ring, u64 k) {
    if (k >= ring.written || k < oldestFrame(ring)) {
        return nullptr;
    }
    return &ring.frames[static_cast<std::size_t>(k % ring.capacity)];
}

std::span<const BodySample> samplesAt(const SnapshotRing& ring, u64 k) {
    const SnapshotFrame* f = frameAt(ring, k);
    if (f == nullptr) {
        return {};
    }
    return {ring.samples.data() + static_cast<std::size_t>(k % ring.capacity) * ring.perFrame, f->count};
}

std::span<const GhostSample> ghostsAt(const SnapshotRing& ring, u64 k) {
    const SnapshotFrame* f = frameAt(ring, k);
    if (f == nullptr) {
        return {};
    }
    return {f->ghosts.data(), f->ghostCount};
}

u64 frameForTick(const SnapshotRing& ring, u64 tick) {
    if (ring.written == 0) {
        return 0;
    }
    const u64 lo = oldestFrame(ring);
    const u64 hi = ring.written - 1;
    // Frames are evenly spaced: estimate from the newest, then clamp.
    const u64 newestTick = frameAt(ring, hi)->tick;
    if (tick >= newestTick) {
        return hi;
    }
    const u64 back = (newestTick - tick + ring.interval - 1) / ring.interval;
    return back > hi - lo ? lo : hi - back;
}

std::span<const ShapeDesc> shapesOf(const SnapshotRing& ring, u16 set) {
    if (set == kNoShapeSet || set >= ring.sets.size()) {
        return {};
    }
    const ShapeSet& s = ring.sets[set];
    return {ring.shapes.data() + s.first, s.count};
}

} // namespace prosthetic::game
