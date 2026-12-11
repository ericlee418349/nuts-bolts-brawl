#include "view/draw2d.hpp"

#include <array>
#include <cmath>

namespace prosthetic::game {

namespace {

constexpr int kMaxPoints = 48;
constexpr f32 kTwoPi = 6.28318530718f;

SDL_FColor toSdl(Color c) {
    return SDL_FColor{c.r, c.g, c.b, c.a};
}

} // namespace

void fillConvex(SDL_Renderer* r, std::span<const Vec2> points, Color color) {
    if (points.size() < 3 || points.size() > kMaxPoints) {
        return;
    }
    std::array<SDL_Vertex, kMaxPoints> verts{};
    std::array<int, (kMaxPoints - 2) * 3> indices{};
    for (std::size_t i = 0; i < points.size(); ++i) {
        verts[i] = SDL_Vertex{SDL_FPoint{points[i].x, points[i].y}, toSdl(color), SDL_FPoint{0.0f, 0.0f}};
    }
    int n = 0;
    for (std::size_t i = 1; i + 1 < points.size(); ++i) { // triangle fan
        indices[static_cast<std::size_t>(n++)] = 0;
        indices[static_cast<std::size_t>(n++)] = static_cast<int>(i);
        indices[static_cast<std::size_t>(n++)] = static_cast<int>(i + 1);
    }
    SDL_RenderGeometry(r, nullptr, verts.data(), static_cast<int>(points.size()), indices.data(), n);
}

void fillDisc(SDL_Renderer* r, Vec2 center, f32 radius, Color color) {
    constexpr int kSegments = 28;
    std::array<Vec2, kSegments> pts{};
    for (int i = 0; i < kSegments; ++i) {
        const f32 a = kTwoPi * static_cast<f32>(i) / static_cast<f32>(kSegments);
        pts[static_cast<std::size_t>(i)] =
            Vec2{center.x + radius * std::cos(a), center.y + radius * std::sin(a)};
    }
    fillConvex(r, pts, color);
}

void strokeConvex(SDL_Renderer* r, std::span<const Vec2> points, Color color) {
    if (points.size() < 2 || points.size() > kMaxPoints) {
        return;
    }
    std::array<SDL_FPoint, kMaxPoints + 1> pts{};
    for (std::size_t i = 0; i < points.size(); ++i) {
        pts[i] = SDL_FPoint{points[i].x, points[i].y};
    }
    pts[points.size()] = pts[0];
    SDL_SetRenderDrawColorFloat(r, color.r, color.g, color.b, color.a);
    SDL_RenderLines(r, pts.data(), static_cast<int>(points.size() + 1));
}

void drawText(SDL_Renderer* r, Vec2 topLeft, f32 scale, Color color, const char* text) {
    f32 sx = 1.0f;
    f32 sy = 1.0f;
    SDL_GetRenderScale(r, &sx, &sy);
    SDL_SetRenderScale(r, scale, scale);
    SDL_SetRenderDrawColorFloat(r, color.r, color.g, color.b, color.a);
    SDL_RenderDebugText(r, topLeft.x / scale, topLeft.y / scale, text);
    SDL_SetRenderScale(r, sx, sy);
}

f32 textWidth(const char* text, f32 scale) {
    return static_cast<f32>(SDL_strlen(text)) * 8.0f * scale;
}

Color scaleColor(Color c, f32 k) {
    return Color{c.r * k, c.g * k, c.b * k, c.a};
}

Color mixColor(Color a, Color b, f32 t) {
    return Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

} // namespace prosthetic::game
