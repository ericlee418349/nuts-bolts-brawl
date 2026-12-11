#include "platform/render_systems.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

#include "core/assert.hpp"
#include "ecs/world.hpp"
#include "view/view_systems.hpp"

namespace prosthetic::platform {

namespace {

constexpr int kCircleSegments = 40;
constexpr f32 kTwoPi = 6.28318530718f;

// Points on the circle, the first repeated at the end so a line strip closes.
std::array<SDL_FPoint, kCircleSegments + 1> circlePoints(Vec2 c, f32 radius) {
    std::array<SDL_FPoint, kCircleSegments + 1> pts{};
    for (int i = 0; i <= kCircleSegments; ++i) {
        const f32 a = kTwoPi * static_cast<f32>(i) / static_cast<f32>(kCircleSegments);
        pts[static_cast<std::size_t>(i)] = SDL_FPoint{c.x + radius * std::cos(a), c.y + radius * std::sin(a)};
    }
    return pts;
}

bool sameColor(view::Color a, view::Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

void flushRects(SDL_Renderer* r, std::vector<SDL_FRect>& rects, view::Color color) {
    if (rects.empty()) {
        return;
    }
    SDL_SetRenderDrawColorFloat(r, color.r, color.g, color.b, color.a);
    SDL_RenderFillRects(r, rects.data(), static_cast<int>(rects.size()));
    rects.clear();
}

u8 layerOf(ecs::World& w, ecs::Entity e) {
    const view::DrawLayer* l = w.get<view::DrawLayer>(e);
    return l != nullptr ? l->value : u8{0};
}

} // namespace

void registerRenderComponents(ecs::World& w) {
    w.registerComponent<RenderTarget>("RenderTarget");
    w.registerComponent<RectBatch>("RectBatch");
}

void spawnRenderSingletons(ecs::World& w, SDL_Renderer* renderer, view::Color clearColor, u32 rectCapacity) {
    RectBatch batch;
    batch.rects.reserve(rectCapacity);
    w.spawnWith(RenderTarget{renderer, clearColor});
    w.spawnWith(std::move(batch));
}

RenderTarget& renderTarget(ecs::World& w) {
    RenderTarget* found = nullptr;
    w.query<RenderTarget>().each([&](ecs::Entity, RenderTarget& t) { found = &t; });
    PROSTHETIC_ASSERT(found != nullptr, "view World has no RenderTarget");
    return *found;
}

const view::Camera& camera(ecs::World& w) {
    const view::Camera* found = nullptr;
    w.query<view::Camera>().each([&](ecs::Entity, const view::Camera& c) { found = &c; });
    PROSTHETIC_ASSERT(found != nullptr, "view World has no Camera");
    return *found;
}

void clearSystem(ecs::World& w, const ecs::TickContext&) {
    const RenderTarget& t = renderTarget(w);
    SDL_SetRenderDrawBlendMode(t.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(t.renderer, t.clearColor.r, t.clearColor.g, t.clearColor.b, t.clearColor.a);
    SDL_RenderClear(t.renderer);
}

void drawSpritesSystem(ecs::World& w, const ecs::TickContext&) {
    SDL_Renderer* r = renderTarget(w).renderer;
    const view::Camera cam = camera(w);
    std::vector<SDL_FRect>* batch = nullptr;
    w.query<RectBatch>().each([&](ecs::Entity, RectBatch& b) { batch = &b.rects; });
    PROSTHETIC_ASSERT(batch != nullptr, "view World has no RectBatch");

    for (u8 layer = 0; layer < view::kDrawLayerCount; ++layer) {
        view::Color batchColor{};
        w.query<view::RectSprite, view::RenderTransform>().each(
            [&](ecs::Entity e, const view::RectSprite& s, const view::RenderTransform& t) {
                if (layerOf(w, e) != layer) {
                    return;
                }
                const Vec2 c = view::worldToScreen(cam, t.position);
                const Vec2 half = s.size * (0.5f * cam.pixelsPerUnit);
                const SDL_FRect rect{c.x - half.x, c.y - half.y, half.x * 2.0f, half.y * 2.0f};
                if (!s.filled) {
                    SDL_SetRenderDrawColorFloat(r, s.color.r, s.color.g, s.color.b, s.color.a);
                    SDL_RenderRect(r, &rect);
                    return;
                }
                if (!batch->empty() && !sameColor(batchColor, s.color)) {
                    flushRects(r, *batch, batchColor);
                }
                batchColor = s.color;
                batch->push_back(rect);
            });
        flushRects(r, *batch, batchColor);

        w.query<view::CircleSprite, view::RenderTransform>().each(
            [&](ecs::Entity e, const view::CircleSprite& s, const view::RenderTransform& t) {
                if (layerOf(w, e) != layer) {
                    return;
                }
                const Vec2 c = view::worldToScreen(cam, t.position);
                const f32 radius = s.radius * cam.pixelsPerUnit;
                if (s.filled) {
                    fillCircle(r, c, radius, toSdl(s.color));
                } else {
                    drawCircle(r, c, radius, toSdl(s.color));
                }
            });
    }
}

void addRenderSystems(ecs::Scheduler& s) {
    s.add(view::ViewPhase::Animate, "interpolate", &view::interpolateSystem);
    s.add(view::ViewPhase::Draw, "clear", &clearSystem);
    s.add(view::ViewPhase::Draw, "drawSprites", &drawSpritesSystem);
}

void drawCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color) {
    const auto pts = circlePoints(center, radius);
    SDL_SetRenderDrawColorFloat(r, color.r, color.g, color.b, color.a);
    SDL_RenderLines(r, pts.data(), static_cast<int>(pts.size()));
}

void fillCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color) {
    // Triangle fan as an indexed list: vertex 0 is the center.
    const auto pts = circlePoints(center, radius);
    std::array<SDL_Vertex, kCircleSegments + 2> verts{};
    verts[0] = SDL_Vertex{SDL_FPoint{center.x, center.y}, color, SDL_FPoint{0.0f, 0.0f}};
    for (std::size_t i = 0; i < pts.size(); ++i) {
        verts[i + 1] = SDL_Vertex{pts[i], color, SDL_FPoint{0.0f, 0.0f}};
    }
    std::array<int, kCircleSegments * 3> indices{};
    for (int i = 0; i < kCircleSegments; ++i) {
        const auto k = static_cast<std::size_t>(i) * 3;
        indices[k] = 0;
        indices[k + 1] = i + 1;
        indices[k + 2] = i + 2;
    }
    SDL_RenderGeometry(r, nullptr, verts.data(), static_cast<int>(verts.size()), indices.data(),
                       static_cast<int>(indices.size()));
}

} // namespace prosthetic::platform
