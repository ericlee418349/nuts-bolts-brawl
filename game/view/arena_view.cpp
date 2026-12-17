#include "view/arena_view.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "arena/arena.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "level/level_components.hpp"
#include "rig/rig_components.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

enum class ArenaViewPhase : u8 { Sync, Count };

constexpr f32 kPi = 3.14159265359f;
constexpr Vec2 kShadowOffset{3.0f, 4.0f}; // pixels a sticker's shadow falls down and right
constexpr f32 kShadowAlpha = 0.28f;
constexpr f32 kStickerEdge = 2.5f;   // white border around stickers, pixels
constexpr f32 kStripeSpacing = 9.0f; // cardboard corrugation, pixels
constexpr f32 kBackgroundParallax = 0.5f;

Vec2 rotateVec(Vec2 v, f32 c, f32 s) {
    return Vec2{v.x * c - v.y * s, v.x * s + v.y * c};
}

void syncArenaViewSystem(ecs::World& w, const ecs::TickContext&) {
    ArenaViewSource& src = ecs::getSingleton<ArenaViewSource>(w);
    Arena& arena = *src.arena;
    const bool hasStepped = arena.tick != src.syncedTick;
    src.syncedTick = arena.tick;

    // Every mirrored body is unseen until the simulation query below finds it again.
    w.query<MirrorOf, PoseSnapshot>().each([&](ecs::Entity, MirrorOf& m, PoseSnapshot& snap) {
        if (hasStepped) {
            snap.previous = snap.current;
        }
        m.isSeen = 0;
    });

    ecs::World& sim = arena.world;
    sim.query<RigidBody, Pose>().each([&](ecs::Entity e, const RigidBody& rb, const Pose& pose) {
        const u32 index = e.index();
        if (index >= src.byIndex.size()) {
            src.byIndex.resize(index + 1);
        }
        ecs::Entity view = src.byIndex[index];
        MirrorOf* mirror = w.isAlive(view) ? w.get<MirrorOf>(view) : nullptr;
        if (mirror == nullptr || mirror->id != e) {
            // New body, or a recycled index: (re)create its view entity. Only the simulation
            // World is being iterated here, so changing the view World is safe.
            if (mirror != nullptr) {
                w.destroy(view);
            }
            view = w.spawnWith(MirrorOf{e, 1}, PoseSnapshot{pose, pose}, describeBody(sim, e, rb.id));
            src.byIndex[index] = view;
            return;
        }
        mirror->isSeen = 1;
        w.get<PoseSnapshot>(view)->current = pose;
        *w.get<BodyVisual>(view) = describeBody(sim, e, rb.id);
    });

    // Drop view entities whose body is gone.
    src.deadVisuals.clear();
    w.query<MirrorOf>().each([&](ecs::Entity v, const MirrorOf& m) {
        if (m.isSeen == 0) {
            src.deadVisuals.push_back(v);
        }
    });
    for (const ecs::Entity v : src.deadVisuals) {
        w.destroy(v);
    }
}

Color getPartColor(const BodyVisual& v, const Theme& theme) {
    Color base =
        v.visualType == VisualType::Debris ? theme.debris : theme.players[v.player % theme.players.size()];
    if (v.visualType == VisualType::Part) {
        base = scaleColor(base, v.isActive != 0 ? 1.0f : 0.78f);
    }
    const f32 stress = v.stress > 1.0f ? 1.0f : (v.stress < 0.0f ? 0.0f : v.stress);
    return mixColor(base, theme.hazard, stress * 0.7f);
}

} // namespace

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

Vec2 worldToScreen(const ArenaCamera& cam, Vec2 p) {
    return Vec2{cam.pane.x + cam.pane.w * 0.5f + (p.x - cam.center.x) * cam.pixelsPerUnit,
                cam.pane.y + cam.pane.h * 0.5f - (p.y - cam.center.y) * cam.pixelsPerUnit};
}

void drawGhostSheet(SDL_Renderer* r, Vec2 at, f32 pixelsPerUnit, Color color, const Theme& theme) {
    const f32 ppu = pixelsPerUnit;
    const Color sheet{color.r, color.g, color.b, 0.45f};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    fillDisc(r, at, 0.55f * ppu, sheet);
    SDL_SetRenderDrawColorFloat(r, sheet.r, sheet.g, sheet.b, sheet.a);
    const SDL_FRect skirt{at.x - 0.55f * ppu, at.y, 1.1f * ppu, 0.5f * ppu};
    SDL_RenderFillRect(r, &skirt);
    for (const f32 side : {-1.0f, 1.0f}) {
        fillDisc(r, Vec2{at.x + side * 0.2f * ppu, at.y - 0.08f * ppu}, 0.1f * ppu, theme.outline);
        fillDisc(r, Vec2{at.x + side * 0.2f * ppu, at.y - 0.06f * ppu}, 0.05f * ppu, theme.text);
    }
}

namespace {

// A convex outline pushed out by grow pixels (from its centroid), for sticker edges and shadows.
std::array<Vec2, kMaxShapePoints> growPolygon(std::span<const Vec2> pts, f32 grow) {
    Vec2 c{};
    for (const Vec2 p : pts) {
        c = c + p;
    }
    c = c * (1.0f / static_cast<f32>(pts.size()));
    std::array<Vec2, kMaxShapePoints> out{};
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Vec2 d = pts[i] - c;
        const f32 len = std::sqrt(d.x * d.x + d.y * d.y);
        out[i] = len > 0.0f ? pts[i] + d * (grow / len) : pts[i];
    }
    return out;
}

// Corrugation across the long side of a four-sided piece of cardboard.
void drawCorrugation(SDL_Renderer* r, std::span<const Vec2> q, Color color) {
    const Vec2 e0 = q[1] - q[0];
    const Vec2 e1 = q[2] - q[1];
    const bool isFirstSideLong = e0.x * e0.x + e0.y * e0.y >= e1.x * e1.x + e1.y * e1.y;
    const Vec2 a0 = isFirstSideLong ? q[0] : q[1];
    const Vec2 a1 = isFirstSideLong ? q[1] : q[2];
    const Vec2 b0 = isFirstSideLong ? q[3] : q[0];
    const Vec2 b1 = isFirstSideLong ? q[2] : q[3];
    const Vec2 along = a1 - a0;
    const f32 len = std::sqrt(along.x * along.x + along.y * along.y);
    const int stripes = static_cast<int>(len / kStripeSpacing);
    for (int i = 1; i < stripes; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(stripes);
        drawLine(r, a0 + (a1 - a0) * t, b0 + (b1 - b0) * t, 1.5f, color);
    }
}

} // namespace

void drawBody(SDL_Renderer* r, const ArenaCamera& cam, const Pose& pose, const BodyVisual& v,
              std::span<const ShapeDesc> shapes, const Theme& theme) {
    const f32 c = std::cos(pose.angle);
    const f32 s = std::sin(pose.angle);
    Color fill = theme.terrain;
    switch (v.visualType) {
    case VisualType::Terrain:
        break;
    case VisualType::Prop:
        fill = v.round == 2 ? theme.hazard : mixColor(theme.terrain, theme.cursor, 0.35f);
        break;
    case VisualType::Ball:
        fill = theme.cursor;
        break;
    default:
        fill = getPartColor(v, theme);
        break;
    }
    // Stickers (rigs, debris, the crown) get a white edge; everything solid casts a shadow.
    const bool isSticker = v.visualType != VisualType::Terrain && v.visualType != VisualType::Prop;
    const Color shadow = withAlpha(theme.shadow, kShadowAlpha);
    for (const ShapeDesc& shape : shapes) {
        // Sensors (a pendulum's rod) never collide: drawn faint so they read as decoration.
        const bool isSolid = shape.sensor == 0;
        const Color shapeFill = isSolid ? fill : Color{fill.r, fill.g, fill.b, 0.45f};
        if (shape.radius > 0.0f) {
            const Vec2 center = pose.position + rotateVec(shape.center, c, s);
            const Vec2 screen = worldToScreen(cam, center);
            const f32 radius = shape.radius * cam.pixelsPerUnit;
            if (isSolid) {
                fillDisc(r, screen + kShadowOffset, radius + (isSticker ? kStickerEdge : 0.0f), shadow);
                if (isSticker) {
                    fillDisc(r, screen, radius + kStickerEdge, theme.outline);
                }
            }
            const bool isBalloon = v.partType == PartType::Balloon;
            fillDisc(r, screen, radius, isBalloon ? mixColor(shapeFill, theme.paper, 0.24f) : shapeFill);
            if (v.visualType == VisualType::Ball) {
                drawCrownMark(r, screen, radius, 0.0f, theme);
            } else if (isBalloon) {
                drawBalloonMark(r, screen, radius, -pose.angle, theme);
            } else {
                // A spoke shows the wheel turning.
                const Vec2 rim =
                    worldToScreen(cam, center + rotateVec(Vec2{shape.radius * 0.8f, 0.0f}, c, s));
                drawLine(r, screen, rim, 2.0f, withAlpha(theme.text, 0.35f));
            }
            continue;
        }
        std::array<Vec2, kMaxShapePoints> pts{};
        for (u32 k = 0; k < shape.count; ++k) {
            pts[k] = worldToScreen(cam, pose.position + rotateVec(shape.points[k], c, s));
        }
        const std::span<const Vec2> outline(pts.data(), shape.count);
        if (isSolid) {
            std::array<Vec2, kMaxShapePoints> under = growPolygon(outline, isSticker ? kStickerEdge : 0.0f);
            const std::span<const Vec2> edge(under.data(), shape.count);
            std::array<Vec2, kMaxShapePoints> cast = under;
            for (u32 k = 0; k < shape.count; ++k) {
                cast[k] = cast[k] + kShadowOffset;
            }
            fillConvex(r, std::span<const Vec2>(cast.data(), shape.count), shadow);
            if (isSticker) {
                fillConvex(r, edge, theme.outline);
            }
        }
        fillConvex(r, outline, shapeFill);
        if (v.visualType == VisualType::Terrain && shape.count == 4) {
            drawCorrugation(r, outline, withAlpha(theme.terrainDark, 0.45f));
        }
        if (!isSticker) {
            for (u32 k = 0; k < shape.count; ++k) {
                drawLine(r, pts[k], pts[(k + 1) % shape.count], 2.0f, scaleColor(shapeFill, 0.75f));
            }
        }
    }
    if ((v.visualType == VisualType::Part || v.visualType == VisualType::Debris) &&
        v.partType < PartType::Count) {
        Vec2 lo{1e9f, 1e9f};
        Vec2 hi{-1e9f, -1e9f};
        for (const ShapeDesc& shape : shapes) {
            if (shape.radius > 0.0f) {
                const Vec2 p = worldToScreen(cam, pose.position + rotateVec(shape.center, c, s));
                const f32 radius = shape.radius * cam.pixelsPerUnit;
                lo = Vec2{std::min(lo.x, p.x - radius), std::min(lo.y, p.y - radius)};
                hi = Vec2{std::max(hi.x, p.x + radius), std::max(hi.y, p.y + radius)};
            } else {
                for (u32 k = 0; k < shape.count; ++k) {
                    const Vec2 p = worldToScreen(cam, pose.position + rotateVec(shape.points[k], c, s));
                    lo = Vec2{std::min(lo.x, p.x), std::min(lo.y, p.y)};
                    hi = Vec2{std::max(hi.x, p.x), std::max(hi.y, p.y)};
                }
            }
        }
        if (lo.x < hi.x && lo.y < hi.y) {
            drawPartMark(r, v.partType, (lo + hi) * 0.5f, hi - lo, -pose.angle, fill, v.isActive != 0, theme);
        }
    }
    if (v.visualType == VisualType::Core) {
        // Eyes look along the core's local +x so the player can see which way it is tipped.
        const f32 radius = 0.6f;
        for (const f32 side : {-1.0f, 1.0f}) {
            const Vec2 eye = pose.position + rotateVec(Vec2{radius * 0.25f, radius * 0.3f * side}, c, s);
            fillDisc(r, worldToScreen(cam, eye), radius * 0.22f * cam.pixelsPerUnit, theme.outline);
            const Vec2 pupil = eye + rotateVec(Vec2{radius * 0.08f, 0.0f}, c, s);
            fillDisc(r, worldToScreen(cam, pupil), radius * 0.1f * cam.pixelsPerUnit, theme.text);
        }
    }
}

ArenaView::ArenaView(SDL_Renderer* r, Arena& arena, SDL_FRect pane, f32 pixelsPerUnit) : renderer(r) {
    world.registerComponent<MirrorOf>("MirrorOf");
    world.registerComponent<PoseSnapshot>("PoseSnapshot");
    world.registerComponent<BodyVisual>("BodyVisual");
    world.registerComponent<ArenaViewSource>("ArenaViewSource");
    world.registerComponent<ArenaCamera>("ArenaCamera");
    ArenaViewSource src{&arena, ~u64{0}, {}, {}};
    src.byIndex.reserve(256);
    src.deadVisuals.reserve(64);
    world.spawnWith(std::move(src));
    world.spawnWith(ArenaCamera{pane, Vec2{0.0f, 4.0f}, pixelsPerUnit, ecs::Entity{}, Vec2{}, 1.0f});
    scheduler.add(ArenaViewPhase::Sync, "SyncArenaView", &syncArenaViewSystem);
}

void ArenaView::setArena(Arena& arena) {
    ArenaViewSource& src = ecs::getSingleton<ArenaViewSource>(world);
    src.deadVisuals.clear();
    world.query<MirrorOf>().each([&](ecs::Entity v, const MirrorOf&) { src.deadVisuals.push_back(v); });
    for (const ecs::Entity v : src.deadVisuals) {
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

f32 computeEaseShare(f32 perFrameAt60, f32 seconds) {
    return 1.0f - std::pow(1.0f - perFrameAt60, std::max(seconds, 0.0f) * 60.0f);
}

void ArenaView::frameArea(Vec2 lo, Vec2 hi, f32 minPpu, f32 maxPpu, bool shouldSnap) {
    ArenaCamera& cam = camera();
    cam.follow = ecs::Entity{};
    const f32 w = std::max(hi.x - lo.x, 1.0f);
    const f32 h = std::max(hi.y - lo.y, 1.0f);
    const f32 ppu = std::clamp(std::min(cam.pane.w / w, cam.pane.h / h), minPpu, maxPpu);
    const Vec2 center = (lo + hi) * 0.5f;
    const f32 k = shouldSnap ? 1.0f : computeEaseShare(0.08f, cam.frameSeconds);
    cam.center = cam.center + (center - cam.center) * k;
    cam.pixelsPerUnit += (ppu - cam.pixelsPerUnit) * k;
}

ArenaCamera& ArenaView::camera() {
    return ecs::getSingleton<ArenaCamera>(world);
}

Vec2 ArenaView::toScreen(Vec2 p) {
    return worldToScreen(camera(), p);
}

void ArenaView::sync(f32 alpha, f32 frameSeconds) {
    scheduler.tick(world, ecs::TickContext{0, 0.0f, {}});
    ArenaCamera& cam = camera();
    cam.alpha = alpha;
    cam.frameSeconds = frameSeconds;
}

std::optional<Vec2> ArenaView::getSmoothPosition(ecs::Entity simulationEntity) {
    const ArenaViewSource& src = ecs::getSingleton<ArenaViewSource>(world);
    if (simulationEntity.isNull() || simulationEntity.index() >= src.byIndex.size()) {
        return std::nullopt;
    }
    const ecs::Entity v = src.byIndex[simulationEntity.index()];
    const MirrorOf* mirror = world.isAlive(v) ? world.get<MirrorOf>(v) : nullptr;
    if (mirror == nullptr || mirror->id != simulationEntity) {
        return std::nullopt;
    }
    const PoseSnapshot& snap = *world.get<PoseSnapshot>(v);
    return lerpPose(snap.previous, snap.current, camera().alpha).position;
}

void ArenaView::render(f32 alpha, const Theme& theme) {
    sync(alpha, camera().frameSeconds);
    ArenaCamera& cam = camera();
    ArenaViewSource& src = ecs::getSingleton<ArenaViewSource>(world);
    ecs::World& sim = src.arena->world;

    // Follow the tracked body, easing so the camera does not jitter with the rig.
    if (!cam.follow.isNull() && cam.follow.index() < src.byIndex.size()) {
        const ecs::Entity v = src.byIndex[cam.follow.index()];
        if (const PoseSnapshot* snap = world.isAlive(v) ? world.get<PoseSnapshot>(v) : nullptr) {
            const Vec2 target = lerpPose(snap->previous, snap->current, alpha).position + cam.followOffset;
            cam.center = cam.center + (target - cam.center) * computeEaseShare(0.15f, cam.frameSeconds);
        }
    }

    SDL_Renderer* r = renderer;
    const SDL_Rect clip{static_cast<int>(cam.pane.x), static_cast<int>(cam.pane.y),
                        static_cast<int>(cam.pane.w), static_cast<int>(cam.pane.h)};
    SDL_SetRenderClipRect(r, &clip);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    // The paper's dots drift at half the camera's speed, so a moving camera reads as moving.
    const f32 drift = cam.pixelsPerUnit * kBackgroundParallax;
    if (hasPaper) {
        drawKraft(r, cam.pane, theme, Vec2{-cam.center.x * drift, cam.center.y * drift});
    }

    // Back to front; each body's shapes are read from Box2D (read only).
    for (const VisualType pass : kDrawOrder) {
        world.query<MirrorOf, PoseSnapshot, BodyVisual>().each(
            [&](ecs::Entity, const MirrorOf& m, const PoseSnapshot& snap, const BodyVisual& v) {
                const RigidBody* rb = v.visualType == pass ? sim.get<RigidBody>(m.id) : nullptr;
                if (rb == nullptr) {
                    return;
                }
                std::array<ShapeDesc, kMaxBodyShapes> shapes{};
                const u32 n = captureShapes(rb->id, shapes);
                drawBody(r, cam, lerpPose(snap.previous, snap.current, alpha), v,
                         std::span<const ShapeDesc>(shapes.data(), n), theme);
            });
    }
    SDL_SetRenderClipRect(r, nullptr);
}

} // namespace nuts_bolts::game
