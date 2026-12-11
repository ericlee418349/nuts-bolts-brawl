#pragma once

#include <array>
#include <span>
#include <vector>

#include <box2d/box2d.h>

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

struct Arena;

// Layer 2 of the replay (spec 2.6): every few ticks the snapshot system stores the pose and
// look of every body in a ring of frames, so highlights play back (four at once) without
// re-simulating. A body's shapes go into a library once, when it first appears or changes.

enum class VisualKind : u8 { Core, Part, Terrain, Debris, Prop, Ball };

// What a body looks like (a part turns into debris when it breaks).
struct BodyVisual {
    VisualKind kind;
    PartType type;
    u8 player;
    u8 active;
    f32 stress;
    u8 round; // 2: a kinematic hazard
};

// One collision shape in body space, as drawn.
inline constexpr u32 kMaxShapePoints = 8;
inline constexpr u32 kMaxBodyShapes = 8;
struct ShapeDesc {
    std::array<Vec2, kMaxShapePoints> points{}; // polygon outline
    Vec2 center{};                              // circle
    f32 radius = 0.0f;                          // circle (0: polygon)
    u8 count = 0;                               // polygon points
    u8 sensor = 0;
};

// Classifies a simulated body for drawing.
BodyVisual describeBody(ecs::World& sim, ecs::Entity e, b2BodyId body);
// Copies the body's shapes into out (at most out.size()); returns how many.
u32 captureShapes(b2BodyId body, std::span<ShapeDesc> out);

inline constexpr u16 kNoShapeSet = 0xFFFF;

struct ShapeSet {
    u32 first; // index into ShapeLibrary::shapes
    u16 count;
};

// Which shape set a body currently has; a new set is captured when its shapes change.
struct BodyShapeKey {
    ecs::Entity body;
    b2ShapeId first = b2_nullShapeId;
    u16 count = 0;
    u16 set = kNoShapeSet;
};

struct SnapshotLimits {
    u32 maxShapes = 8192;
    u32 maxSets = 4096;
    u32 bodiesPerFrame = 192;
};

struct BodySample {
    physics::Pose pose;
    f32 stress;
    u16 set; // kNoShapeSet: the library was full when the body appeared
    VisualKind kind;
    PartType type;
    u8 player;
    u8 active;
    u8 round;
};

// A ghost in a frame: ghosts have no body, so they are kept apart from the BodySamples.
struct GhostSample {
    Vec2 pos;
    u8 player;
};
inline constexpr u32 kMaxGhostSamples = 4; // one per contestant

struct SnapshotFrame {
    u64 tick = 0;
    u32 count = 0;
    std::array<GhostSample, kMaxGhostSamples> ghosts{};
    u32 ghostCount = 0;
};

// Singleton: the ring and the shape library. Sized once when attached; never grows mid-event
// (a full library or frame drops bodies from the recording instead).
struct SnapshotRing {
    u32 interval = 3; // ticks between frames (tickHz / replay.hz)
    u32 capacity = 0; // frames kept
    u32 perFrame = 0; // bodies per frame
    u64 written = 0;  // frames recorded so far; frame k is in slot k % capacity
    std::vector<SnapshotFrame> frames;
    std::vector<BodySample> samples; // capacity * perFrame
    std::vector<ShapeDesc> shapes;
    std::vector<ShapeSet> sets;
    std::vector<BodyShapeKey> byIndex; // simulation entity index -> its current set
    u8 libraryFull = 0;
};

// Makes the arena record snapshots (Record phase) at tuning.replay.hz, keeping
// replay.bufferSeconds of frames.
void attachSnapshots(Arena& arena, const Tuning& tuning, const SnapshotLimits& limits = {});
void snapshotSystem(ecs::World& w, const ecs::TickContext& ctx);

// Oldest and one-past-newest frame numbers still in the ring.
u64 oldestFrame(const SnapshotRing& ring);
inline u64 endFrame(const SnapshotRing& ring) {
    return ring.written;
}
// Frame k, or nullptr when it was overwritten or not recorded yet.
const SnapshotFrame* frameAt(const SnapshotRing& ring, u64 k);
std::span<const BodySample> samplesAt(const SnapshotRing& ring, u64 k);
std::span<const GhostSample> ghostsAt(const SnapshotRing& ring, u64 k);
// Frame number holding the given tick (the latest frame at or before it); clamped to the ring.
u64 frameForTick(const SnapshotRing& ring, u64 tick);
std::span<const ShapeDesc> shapesOf(const SnapshotRing& ring, u16 set);

} // namespace prosthetic::game
