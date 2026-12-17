#include "View/ArenaView.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "Arena/Arena.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Level/LevelComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "View/Craft.hpp"
#include "View/Draw2d.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

enum class ArenaViewPhase : u8 { Sync, Count };

constexpr f32 PI = 3.14159265359f;
constexpr Vec2 SHADOW_OFFSET{3.0f, 4.0f}; // pixels a sticker's shadow falls down and right
constexpr f32 SHADOW_ALPHA = 0.28f;
constexpr f32 STICKER_EDGE = 2.5f;   // white border around stickers, pixels
constexpr f32 STRIPE_SPACING = 9.0f; // cardboard corrugation, pixels
constexpr f32 BACKGROUND_PARALLAX = 0.5f;

Vec2 RotateVec(Vec2 v, f32 c, f32 s) {
    return Vec2{v.x * c - v.y * s, v.x * s + v.y * c};
}

void SyncArenaViewSystem(ecs::World& w, const ecs::TickContext&) {
    ArenaViewSource& src = ecs::GetSingleton<ArenaViewSource>(w);
    Arena& arena = *src.arena;
    const bool hasStepped = arena.tick != src.syncedTick;
    src.syncedTick = arena.tick;

    // Every mirrored body is unseen until the simulation query below finds it again.
    w.Query<MirrorOf, PoseSnapshot>().Each([&](ecs::Entity, MirrorOf& m, PoseSnapshot& snap) {
        if (hasStepped) {
            snap.previous = snap.current;
        }
        m.isSeen = 0;
    });

    ecs::World& sim = arena.world;
    sim.Query<RigidBody, Pose>().Each([&](ecs::Entity e, const RigidBody& rb, const Pose& pose) {
        const u32 index = e.Index();
        if (index >= src.byIndex.size()) {
            src.byIndex.resize(index + 1);
        }
        ecs::Entity view = src.byIndex[index];
        MirrorOf* mirror = w.IsAlive(view) ? w.Get<MirrorOf>(view) : nullptr;
        if (mirror == nullptr || mirror->id != e) {
            // New body, or a recycled index: (re)create its view entity. Only the simulation
            // World is being iterated here, so changing the view World is safe.
            if (mirror != nullptr) {
                w.Destroy(view);
            }
            view = w.SpawnWith(MirrorOf{e, 1}, PoseSnapshot{pose, pose}, DescribeBody(sim, e, rb.id));
            src.byIndex[index] = view;
            return;
        }
        mirror->isSeen = 1;
        w.Get<PoseSnapshot>(view)->current = pose;
        *w.Get<BodyVisual>(view) = DescribeBody(sim, e, rb.id);
    });

    // Drop view entities whose body is gone.
    src.deadVisuals.clear();
    w.Query<MirrorOf>().Each([&](ecs::Entity v, const MirrorOf& m) {
        if (m.isSeen == 0) {
            src.deadVisuals.push_back(v);
        }
    });
    for (const ecs::Entity v : src.deadVisuals) {
        w.Destroy(v);
    }
}

Color GetPartColor(const BodyVisual& v, const Theme& theme) {
    Color base =
        v.visualType == VisualType::Debris ? theme.debris : theme.players[v.player % theme.players.size()];
    if (v.visualType == VisualType::Part) {
        base = ScaleColor(base, v.isActive != 0 ? 1.0f : 0.78f);
    }
    const f32 stress = v.stress > 1.0f ? 1.0f : (v.stress < 0.0f ? 0.0f : v.stress);
    return MixColor(base, theme.hazard, stress * 0.7f);
}

} // namespace

Pose LerpPose(const Pose& a, const Pose& b, f32 t) {
    f32 da = b.angle - a.angle;
    while (da > PI) {
        da -= 2.0f * PI;
    }
    while (da < -PI) {
        da += 2.0f * PI;
    }
    return Pose{a.position + (b.position - a.position) * t, a.angle + da * t};
}

Vec2 WorldToScreen(const ArenaCamera& cam, Vec2 p) {
    return Vec2{cam.pane.x + cam.pane.w * 0.5f + (p.x - cam.center.x) * cam.pixelsPerUnit,
                cam.pane.y + cam.pane.h * 0.5f - (p.y - cam.center.y) * cam.pixelsPerUnit};
}

void DrawGhostSheet(SDL_Renderer* r, Vec2 at, f32 pixelsPerUnit, Color color, const Theme& theme) {
    const f32 ppu = pixelsPerUnit;
    const Color sheet{color.r, color.g, color.b, 0.45f};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    FillDisc(r, at, 0.55f * ppu, sheet);
    SDL_SetRenderDrawColorFloat(r, sheet.r, sheet.g, sheet.b, sheet.a);
    const SDL_FRect skirt{at.x - 0.55f * ppu, at.y, 1.1f * ppu, 0.5f * ppu};
    SDL_RenderFillRect(r, &skirt);
    for (const f32 side : {-1.0f, 1.0f}) {
        FillDisc(r, Vec2{at.x + side * 0.2f * ppu, at.y - 0.08f * ppu}, 0.1f * ppu, theme.outline);
        FillDisc(r, Vec2{at.x + side * 0.2f * ppu, at.y - 0.06f * ppu}, 0.05f * ppu, theme.text);
    }
}

namespace {

// A convex outline pushed out by grow pixels (from its centroid), for sticker edges and shadows.
std::array<Vec2, MAX_SHAPE_POINTS> GrowPolygon(std::span<const Vec2> pts, f32 grow) {
    Vec2 c{};
    for (const Vec2 p : pts) {
        c = c + p;
    }
    c = c * (1.0f / static_cast<f32>(pts.size()));
    std::array<Vec2, MAX_SHAPE_POINTS> out{};
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Vec2 d = pts[i] - c;
        const f32 len = std::sqrt(d.x * d.x + d.y * d.y);
        out[i] = len > 0.0f ? pts[i] + d * (grow / len) : pts[i];
    }
    return out;
}

// Corrugation across the long side of a four-sided piece of cardboard.
void DrawCorrugation(SDL_Renderer* r, std::span<const Vec2> q, Color color) {
    const Vec2 e0 = q[1] - q[0];
    const Vec2 e1 = q[2] - q[1];
    const bool isFirstSideLong = e0.x * e0.x + e0.y * e0.y >= e1.x * e1.x + e1.y * e1.y;
    const Vec2 a0 = isFirstSideLong ? q[0] : q[1];
    const Vec2 a1 = isFirstSideLong ? q[1] : q[2];
    const Vec2 b0 = isFirstSideLong ? q[3] : q[0];
    const Vec2 b1 = isFirstSideLong ? q[2] : q[3];
    const Vec2 along = a1 - a0;
    const f32 len = std::sqrt(along.x * along.x + along.y * along.y);
    const int stripes = static_cast<int>(len / STRIPE_SPACING);
    for (int i = 1; i < stripes; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(stripes);
        DrawLine(r, a0 + (a1 - a0) * t, b0 + (b1 - b0) * t, 1.5f, color);
    }
}

} // namespace

void DrawBody(SDL_Renderer* r, const ArenaCamera& cam, const Pose& pose, const BodyVisual& v,
              std::span<const ShapeDesc> shapes, const Theme& theme) {
    const f32 c = std::cos(pose.angle);
    const f32 s = std::sin(pose.angle);
    Color fill = theme.terrain;
    switch (v.visualType) {
    case VisualType::Terrain:
        break;
    case VisualType::Prop:
        fill = v.round == 2 ? theme.hazard : MixColor(theme.terrain, theme.cursor, 0.35f);
        break;
    case VisualType::Ball:
        fill = theme.cursor;
        break;
    default:
        fill = GetPartColor(v, theme);
        break;
    }
    // Stickers (rigs, debris, the crown) get a white edge; everything solid casts a shadow.
    const bool isSticker = v.visualType != VisualType::Terrain && v.visualType != VisualType::Prop;
    const Color shadow = WithAlpha(theme.shadow, SHADOW_ALPHA);
    for (const ShapeDesc& shape : shapes) {
        // Sensors (a pendulum's rod) never collide: drawn faint so they read as decoration.
        const bool isSolid = shape.sensor == 0;
        const Color shapeFill = isSolid ? fill : Color{fill.r, fill.g, fill.b, 0.45f};
        if (shape.radius > 0.0f) {
            const Vec2 center = pose.position + RotateVec(shape.center, c, s);
            const Vec2 screen = WorldToScreen(cam, center);
            const f32 radius = shape.radius * cam.pixelsPerUnit;
            if (isSolid) {
                FillDisc(r, screen + SHADOW_OFFSET, radius + (isSticker ? STICKER_EDGE : 0.0f), shadow);
                if (isSticker) {
                    FillDisc(r, screen, radius + STICKER_EDGE, theme.outline);
                }
            }
            const bool isBalloon = v.partType == PartType::Balloon;
            FillDisc(r, screen, radius, isBalloon ? MixColor(shapeFill, theme.paper, 0.24f) : shapeFill);
            if (v.visualType == VisualType::Ball) {
                DrawCrownMark(r, screen, radius, 0.0f, theme);
            } else if (isBalloon) {
                DrawBalloonMark(r, screen, radius, -pose.angle, theme);
            } else {
                // A spoke shows the wheel turning.
                const Vec2 rim =
                    WorldToScreen(cam, center + RotateVec(Vec2{shape.radius * 0.8f, 0.0f}, c, s));
                DrawLine(r, screen, rim, 2.0f, WithAlpha(theme.text, 0.35f));
            }
            continue;
        }
        std::array<Vec2, MAX_SHAPE_POINTS> pts{};
        for (u32 k = 0; k < shape.count; ++k) {
            pts[k] = WorldToScreen(cam, pose.position + RotateVec(shape.points[k], c, s));
        }
        const std::span<const Vec2> outline(pts.data(), shape.count);
        if (isSolid) {
            std::array<Vec2, MAX_SHAPE_POINTS> under = GrowPolygon(outline, isSticker ? STICKER_EDGE : 0.0f);
            const std::span<const Vec2> edge(under.data(), shape.count);
            std::array<Vec2, MAX_SHAPE_POINTS> cast = under;
            for (u32 k = 0; k < shape.count; ++k) {
                cast[k] = cast[k] + SHADOW_OFFSET;
            }
            FillConvex(r, std::span<const Vec2>(cast.data(), shape.count), shadow);
            if (isSticker) {
                FillConvex(r, edge, theme.outline);
            }
        }
        FillConvex(r, outline, shapeFill);
        if (v.visualType == VisualType::Terrain && shape.count == 4) {
            DrawCorrugation(r, outline, WithAlpha(theme.terrainDark, 0.45f));
        }
        if (!isSticker) {
            for (u32 k = 0; k < shape.count; ++k) {
                DrawLine(r, pts[k], pts[(k + 1) % shape.count], 2.0f, ScaleColor(shapeFill, 0.75f));
            }
        }
    }
    if ((v.visualType == VisualType::Part || v.visualType == VisualType::Debris) &&
        v.partType < PartType::Count) {
        Vec2 lo{1e9f, 1e9f};
        Vec2 hi{-1e9f, -1e9f};
        for (const ShapeDesc& shape : shapes) {
            if (shape.radius > 0.0f) {
                const Vec2 p = WorldToScreen(cam, pose.position + RotateVec(shape.center, c, s));
                const f32 radius = shape.radius * cam.pixelsPerUnit;
                lo = Vec2{std::min(lo.x, p.x - radius), std::min(lo.y, p.y - radius)};
                hi = Vec2{std::max(hi.x, p.x + radius), std::max(hi.y, p.y + radius)};
            } else {
                for (u32 k = 0; k < shape.count; ++k) {
                    const Vec2 p = WorldToScreen(cam, pose.position + RotateVec(shape.points[k], c, s));
                    lo = Vec2{std::min(lo.x, p.x), std::min(lo.y, p.y)};
                    hi = Vec2{std::max(hi.x, p.x), std::max(hi.y, p.y)};
                }
            }
        }
        if (lo.x < hi.x && lo.y < hi.y) {
            DrawPartMark(r, v.partType, (lo + hi) * 0.5f, hi - lo, -pose.angle, fill, v.isActive != 0, theme);
        }
    }
    if (v.visualType == VisualType::Core) {
        // Eyes look along the core's local +x so the player can see which way it is tipped.
        const f32 radius = 0.6f;
        for (const f32 side : {-1.0f, 1.0f}) {
            const Vec2 eye = pose.position + RotateVec(Vec2{radius * 0.25f, radius * 0.3f * side}, c, s);
            FillDisc(r, WorldToScreen(cam, eye), radius * 0.22f * cam.pixelsPerUnit, theme.outline);
            const Vec2 pupil = eye + RotateVec(Vec2{radius * 0.08f, 0.0f}, c, s);
            FillDisc(r, WorldToScreen(cam, pupil), radius * 0.1f * cam.pixelsPerUnit, theme.text);
        }
    }
}

ArenaView::ArenaView(SDL_Renderer* r, Arena& arena, SDL_FRect pane, f32 pixelsPerUnit) : renderer(r) {
    world.RegisterComponent<MirrorOf>("MirrorOf");
    world.RegisterComponent<PoseSnapshot>("PoseSnapshot");
    world.RegisterComponent<BodyVisual>("BodyVisual");
    world.RegisterComponent<ArenaViewSource>("ArenaViewSource");
    world.RegisterComponent<ArenaCamera>("ArenaCamera");
    ArenaViewSource src{&arena, ~u64{0}, {}, {}};
    src.byIndex.reserve(256);
    src.deadVisuals.reserve(64);
    world.SpawnWith(std::move(src));
    world.SpawnWith(ArenaCamera{pane, Vec2{0.0f, 4.0f}, pixelsPerUnit, ecs::Entity{}, Vec2{}, 1.0f});
    scheduler.Add(ArenaViewPhase::Sync, "SyncArenaView", &SyncArenaViewSystem);
}

void ArenaView::SetArena(Arena& arena) {
    ArenaViewSource& src = ecs::GetSingleton<ArenaViewSource>(world);
    src.deadVisuals.clear();
    world.Query<MirrorOf>().Each([&](ecs::Entity v, const MirrorOf&) { src.deadVisuals.push_back(v); });
    for (const ecs::Entity v : src.deadVisuals) {
        world.Destroy(v);
    }
    src.byIndex.clear();
    src.arena = &arena;
    src.syncedTick = ~u64{0};
    Camera().follow = ecs::Entity{};
}

void ArenaView::SetPane(SDL_FRect pane, f32 pixelsPerUnit) {
    Camera().pane = pane;
    Camera().pixelsPerUnit = pixelsPerUnit;
}

void ArenaView::Follow(ecs::Entity simulationEntity, Vec2 offset) {
    Camera().follow = simulationEntity;
    Camera().followOffset = offset;
}

f32 ComputeEaseShare(f32 perFrameAt60, f32 seconds) {
    return 1.0f - std::pow(1.0f - perFrameAt60, std::max(seconds, 0.0f) * 60.0f);
}

void ArenaView::FrameArea(Vec2 lo, Vec2 hi, f32 minPpu, f32 maxPpu, bool shouldSnap) {
    ArenaCamera& cam = Camera();
    cam.follow = ecs::Entity{};
    const f32 w = std::max(hi.x - lo.x, 1.0f);
    const f32 h = std::max(hi.y - lo.y, 1.0f);
    const f32 ppu = std::clamp(std::min(cam.pane.w / w, cam.pane.h / h), minPpu, maxPpu);
    const Vec2 center = (lo + hi) * 0.5f;
    const f32 k = shouldSnap ? 1.0f : ComputeEaseShare(0.08f, cam.frameSeconds);
    cam.center = cam.center + (center - cam.center) * k;
    cam.pixelsPerUnit += (ppu - cam.pixelsPerUnit) * k;
}

ArenaCamera& ArenaView::Camera() {
    return ecs::GetSingleton<ArenaCamera>(world);
}

Vec2 ArenaView::ToScreen(Vec2 p) {
    return WorldToScreen(Camera(), p);
}

void ArenaView::Sync(f32 alpha, f32 frameSeconds) {
    scheduler.Tick(world, ecs::TickContext{0, 0.0f, {}});
    ArenaCamera& cam = Camera();
    cam.alpha = alpha;
    cam.frameSeconds = frameSeconds;
}

std::optional<Vec2> ArenaView::GetSmoothPosition(ecs::Entity simulationEntity) {
    const ArenaViewSource& src = ecs::GetSingleton<ArenaViewSource>(world);
    if (simulationEntity.IsNull() || simulationEntity.Index() >= src.byIndex.size()) {
        return std::nullopt;
    }
    const ecs::Entity v = src.byIndex[simulationEntity.Index()];
    const MirrorOf* mirror = world.IsAlive(v) ? world.Get<MirrorOf>(v) : nullptr;
    if (mirror == nullptr || mirror->id != simulationEntity) {
        return std::nullopt;
    }
    const PoseSnapshot& snap = *world.Get<PoseSnapshot>(v);
    return LerpPose(snap.previous, snap.current, Camera().alpha).position;
}

void ArenaView::Render(f32 alpha, const Theme& theme) {
    Sync(alpha, Camera().frameSeconds);
    ArenaCamera& cam = Camera();
    ArenaViewSource& src = ecs::GetSingleton<ArenaViewSource>(world);
    ecs::World& sim = src.arena->world;

    // Follow the tracked body, easing so the camera does not jitter with the rig.
    if (!cam.follow.IsNull() && cam.follow.Index() < src.byIndex.size()) {
        const ecs::Entity v = src.byIndex[cam.follow.Index()];
        if (const PoseSnapshot* snap = world.IsAlive(v) ? world.Get<PoseSnapshot>(v) : nullptr) {
            const Vec2 target = LerpPose(snap->previous, snap->current, alpha).position + cam.followOffset;
            cam.center = cam.center + (target - cam.center) * ComputeEaseShare(0.15f, cam.frameSeconds);
        }
    }

    SDL_Renderer* r = renderer;
    const SDL_Rect clip{static_cast<int>(cam.pane.x), static_cast<int>(cam.pane.y),
                        static_cast<int>(cam.pane.w), static_cast<int>(cam.pane.h)};
    SDL_SetRenderClipRect(r, &clip);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    // The paper's dots drift at half the camera's speed, so a moving camera reads as moving.
    const f32 drift = cam.pixelsPerUnit * BACKGROUND_PARALLAX;
    if (hasPaper) {
        DrawKraft(r, cam.pane, theme, Vec2{-cam.center.x * drift, cam.center.y * drift});
    }

    // Back to front; each body's shapes are read from Box2D (read only).
    for (const VisualType pass : DRAW_ORDER) {
        world.Query<MirrorOf, PoseSnapshot, BodyVisual>().Each(
            [&](ecs::Entity, const MirrorOf& m, const PoseSnapshot& snap, const BodyVisual& v) {
                const RigidBody* rb = v.visualType == pass ? sim.Get<RigidBody>(m.id) : nullptr;
                if (rb == nullptr) {
                    return;
                }
                std::array<ShapeDesc, MAX_BODY_SHAPES> shapes{};
                const u32 n = CaptureShapes(rb->id, shapes);
                DrawBody(r, cam, LerpPose(snap.previous, snap.current, alpha), v,
                         std::span<const ShapeDesc>(shapes.data(), n), theme);
            });
    }
    SDL_SetRenderClipRect(r, nullptr);
}

} // namespace nuts_bolts::game
