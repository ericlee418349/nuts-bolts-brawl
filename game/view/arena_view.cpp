#include "view/arena_view.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/arena.hpp"
#include "view/draw2d.hpp"

namespace prosthetic::game {

namespace {

using physics::Pose;
using physics::RigidBody;

enum class ArenaViewPhase : u8 { Sync, Count };

constexpr f32 kPi = 3.14159265359f;
constexpr int kMaxBodyShapes = 8;

Vec2 rotateVec(Vec2 v, f32 c, f32 s) {
    return Vec2{v.x * c - v.y * s, v.x * s + v.y * c};
}

Pose lerpPose(const Pose& a, const Pose& b, f32 t) {
    f32 da = b.angle - a.angle;
    while (da > kPi) {
        da -= 2.0f * kPi;
    }
    while (da < -kPi) {
        da += 2.0f * kPi;
    }
    return Pose{a.position + (b.position - a.position) * t, a.angle + da * t};
}

BodyVisual describe(ecs::World& sim, ecs::Entity e, b2BodyId body) {
    BodyVisual v{VisualKind::Prop, PartType::Count, 0, 0, 0.0f, Vec2{0.5f, 0.5f}, 0};
    if (const StaticBox* box = sim.get<StaticBox>(e)) {
        v.kind = VisualKind::Terrain;
        v.halfSize = box->halfSize;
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
    v.round = b2Body_GetType(body) == b2_kinematicBody ? 2 : 0; // 2 marks a hazard prop
    return v;
}

void syncArenaViewSystem(ecs::World& w, const ecs::TickContext&) {
    ArenaViewSource& src = ecs::singleton<ArenaViewSource>(w);
    Arena& arena = *src.arena;
    const bool stepped = arena.tick != src.syncedTick;
    src.syncedTick = arena.tick;

    // Every mirrored body is unseen until the simulation query below finds it again.
    w.query<MirrorOf, PoseSnapshot>().each([&](ecs::Entity, MirrorOf& m, PoseSnapshot& snap) {
        if (stepped) {
            snap.previous = snap.current;
        }
        m.seen = 0;
    });

    ecs::World& sim = arena.world;
    sim.query<RigidBody, Pose>().each([&](ecs::Entity e, const RigidBody& rb, const Pose& pose) {
        const u32 index = e.index();
        if (index >= src.byIndex.size()) {
            src.byIndex.resize(index + 1);
        }
        ecs::Entity view = src.byIndex[index];
        MirrorOf* mirror = w.alive(view) ? w.get<MirrorOf>(view) : nullptr;
        if (mirror == nullptr || mirror->id != e) {
            // New body, or a recycled index: (re)create its view entity. Only the simulation
            // World is being iterated here, so changing the view World is safe.
            if (mirror != nullptr) {
                w.destroy(view);
            }
            view = w.spawnWith(MirrorOf{e, 1}, PoseSnapshot{pose, pose}, describe(sim, e, rb.id));
            src.byIndex[index] = view;
            return;
        }
        mirror->seen = 1;
        w.get<PoseSnapshot>(view)->current = pose;
        *w.get<BodyVisual>(view) = describe(sim, e, rb.id);
    });

    // Drop view entities whose body is gone.
    src.dead.clear();
    w.query<MirrorOf>().each([&](ecs::Entity v, const MirrorOf& m) {
        if (m.seen == 0) {
            src.dead.push_back(v);
        }
    });
    for (const ecs::Entity v : src.dead) {
        w.destroy(v);
    }
}

Color partColor(const BodyVisual& v, const Theme& theme) {
    Color base = v.kind == VisualKind::Debris ? theme.debris : theme.players[v.player % theme.players.size()];
    if (v.kind == VisualKind::Part) {
        base = scaleColor(base, v.active != 0 ? 1.0f : 0.78f);
    }
    const f32 stress = v.stress > 1.0f ? 1.0f : (v.stress < 0.0f ? 0.0f : v.stress);
    return mixColor(base, theme.hazard, stress * 0.7f);
}

} // namespace

ArenaView::ArenaView(SDL_Renderer* r, Arena& arena, SDL_FRect pane, f32 pixelsPerUnit) : renderer(r) {
    world.registerComponent<MirrorOf>("MirrorOf");
    world.registerComponent<PoseSnapshot>("PoseSnapshot");
    world.registerComponent<BodyVisual>("BodyVisual");
    world.registerComponent<ArenaViewSource>("ArenaViewSource");
    world.registerComponent<ArenaCamera>("ArenaCamera");
    ArenaViewSource src{&arena, ~u64{0}, {}, {}};
    src.byIndex.reserve(256);
    src.dead.reserve(64);
    world.spawnWith(std::move(src));
    world.spawnWith(ArenaCamera{pane, Vec2{0.0f, 4.0f}, pixelsPerUnit, ecs::Entity{}, Vec2{}, 1.0f});
    scheduler.add(ArenaViewPhase::Sync, "syncArenaView", &syncArenaViewSystem);
}

void ArenaView::setArena(Arena& arena) {
    ArenaViewSource& src = ecs::singleton<ArenaViewSource>(world);
    src.dead.clear();
    world.query<MirrorOf>().each([&](ecs::Entity v, const MirrorOf&) { src.dead.push_back(v); });
    for (const ecs::Entity v : src.dead) {
        world.destroy(v);
    }
    src.byIndex.clear();
    src.arena = &arena;
    src.syncedTick = ~u64{0};
    camera().follow = ecs::Entity{};
}

void ArenaView::setPane(SDL_FRect pane, f32 pixelsPerUnit) {
    camera().pane = pane;
    camera().pixelsPerUnit = pixelsPerUnit;
}

void ArenaView::follow(ecs::Entity simulationEntity, Vec2 offset) {
    camera().follow = simulationEntity;
    camera().followOffset = offset;
}

void ArenaView::frame(Vec2 lo, Vec2 hi, f32 minPpu, f32 maxPpu, bool snap) {
    ArenaCamera& cam = camera();
    cam.follow = ecs::Entity{};
    const f32 w = std::max(hi.x - lo.x, 1.0f);
    const f32 h = std::max(hi.y - lo.y, 1.0f);
    const f32 ppu = std::clamp(std::min(cam.pane.w / w, cam.pane.h / h), minPpu, maxPpu);
    const Vec2 center = (lo + hi) * 0.5f;
    const f32 k = snap ? 1.0f : 0.08f;
    cam.center = cam.center + (center - cam.center) * k;
    cam.pixelsPerUnit += (ppu - cam.pixelsPerUnit) * k;
}

ArenaCamera& ArenaView::camera() {
    return ecs::singleton<ArenaCamera>(world);
}

Vec2 ArenaView::toScreen(Vec2 p) {
    const ArenaCamera& cam = camera();
    return Vec2{cam.pane.x + cam.pane.w * 0.5f + (p.x - cam.center.x) * cam.pixelsPerUnit,
                cam.pane.y + cam.pane.h * 0.5f - (p.y - cam.center.y) * cam.pixelsPerUnit};
}

void ArenaView::render(f32 alpha, const Theme& theme) {
    scheduler.tick(world, ecs::TickContext{0, 0.0f, {}});
    ArenaCamera& cam = camera();
    cam.alpha = alpha;
    ArenaViewSource& src = ecs::singleton<ArenaViewSource>(world);
    ecs::World& sim = src.arena->world;

    // Follow the tracked body, easing so the camera does not jitter with the rig.
    if (!cam.follow.isNull() && cam.follow.index() < src.byIndex.size()) {
        const ecs::Entity v = src.byIndex[cam.follow.index()];
        if (const PoseSnapshot* snap = world.alive(v) ? world.get<PoseSnapshot>(v) : nullptr) {
            const Vec2 target = lerpPose(snap->previous, snap->current, alpha).position + cam.followOffset;
            cam.center = cam.center + (target - cam.center) * 0.15f;
        }
    }

    SDL_Renderer* r = renderer;
    const SDL_Rect clip{static_cast<int>(cam.pane.x), static_cast<int>(cam.pane.y),
                        static_cast<int>(cam.pane.w), static_cast<int>(cam.pane.h)};
    SDL_SetRenderClipRect(r, &clip);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, theme.background.r, theme.background.g, theme.background.b, 1.0f);
    SDL_RenderFillRect(r, &cam.pane);

    const auto drawBody = [&](const MirrorOf& m, const PoseSnapshot& snap, const BodyVisual& v) {
        const RigidBody* rb = sim.get<RigidBody>(m.id);
        if (rb == nullptr) {
            return;
        }
        const Pose pose = lerpPose(snap.previous, snap.current, alpha);
        const f32 c = std::cos(pose.angle);
        const f32 s = std::sin(pose.angle);
        Color fill = theme.terrain;
        switch (v.kind) {
        case VisualKind::Terrain:
            break;
        case VisualKind::Prop:
            fill = v.round == 2 ? theme.hazard : mixColor(theme.terrain, theme.cursor, 0.35f);
            break;
        case VisualKind::Ball:
            fill = theme.cursor;
            break;
        default:
            fill = partColor(v, theme);
            break;
        }
        std::array<b2ShapeId, kMaxBodyShapes> shapes{};
        const int count = b2Body_GetShapes(rb->id, shapes.data(), kMaxBodyShapes);
        for (int i = 0; i < count; ++i) {
            const b2ShapeId shape = shapes[static_cast<std::size_t>(i)];
            // Sensors (a pendulum's rod) never collide: drawn faint so they read as decoration.
            const Color shapeFill = b2Shape_IsSensor(shape) ? Color{fill.r, fill.g, fill.b, 0.45f} : fill;
            switch (b2Shape_GetType(shape)) {
            case b2_circleShape: {
                const b2Circle circle = b2Shape_GetCircle(shape);
                const Vec2 center = pose.position + rotateVec(physics::toVec2(circle.center), c, s);
                const Vec2 screen = toScreen(center);
                const f32 radius = circle.radius * cam.pixelsPerUnit;
                fillDisc(r, screen, radius, shapeFill);
                // A spoke shows the wheel turning.
                const Vec2 rim = toScreen(center + rotateVec(Vec2{circle.radius * 0.8f, 0.0f}, c, s));
                SDL_SetRenderDrawColorFloat(r, 0.0f, 0.0f, 0.0f, 0.35f);
                SDL_RenderLine(r, screen.x, screen.y, rim.x, rim.y);
                break;
            }
            case b2_polygonShape: {
                const b2Polygon poly = b2Shape_GetPolygon(shape);
                std::array<Vec2, B2_MAX_POLYGON_VERTICES> pts{};
                for (int k = 0; k < poly.count; ++k) {
                    const Vec2 local = physics::toVec2(poly.vertices[k]);
                    pts[static_cast<std::size_t>(k)] = toScreen(pose.position + rotateVec(local, c, s));
                }
                const std::span<const Vec2> outline(pts.data(), static_cast<std::size_t>(poly.count));
                fillConvex(r, outline, shapeFill);
                strokeConvex(r, outline, scaleColor(shapeFill, 0.6f));
                break;
            }
            default:
                break;
            }
        }
        if (v.kind == VisualKind::Core) {
            // Eyes look along the core's local +x so the player can see which way it is tipped.
            const f32 radius = 0.6f;
            for (const f32 side : {-1.0f, 1.0f}) {
                const Vec2 eye = pose.position + rotateVec(Vec2{radius * 0.25f, radius * 0.3f * side}, c, s);
                fillDisc(r, toScreen(eye), radius * 0.22f * cam.pixelsPerUnit, theme.text);
                const Vec2 pupil = eye + rotateVec(Vec2{radius * 0.08f, 0.0f}, c, s);
                fillDisc(r, toScreen(pupil), radius * 0.1f * cam.pixelsPerUnit, theme.background);
            }
        }
    };

    // Back to front: terrain, props, debris, parts, cores.
    for (const VisualKind pass : {VisualKind::Terrain, VisualKind::Prop, VisualKind::Debris, VisualKind::Part,
                                  VisualKind::Core, VisualKind::Ball}) {
        world.query<MirrorOf, PoseSnapshot, BodyVisual>().each(
            [&](ecs::Entity, const MirrorOf& m, const PoseSnapshot& snap, const BodyVisual& v) {
                if (v.kind == pass) {
                    drawBody(m, snap, v);
                }
            });
    }
    SDL_SetRenderClipRect(r, nullptr);
}

} // namespace prosthetic::game
