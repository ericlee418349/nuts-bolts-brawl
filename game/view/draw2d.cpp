#include "view/draw2d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "view/utf8.hpp"

namespace nuts_bolts::game {

namespace {

constexpr int kMaxPoints = 48;
constexpr f32 kDebugGlyph = 8.0f; // SDL's debug font is 8x8 pixels at scale 1

Font* uiFont = nullptr;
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
    std::array<int, static_cast<std::size_t>(kMaxPoints - 2) * 3> indices{};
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

void setUiFont(Font* font) {
    uiFont = font;
}

void drawText(SDL_Renderer* r, Vec2 anchor, f32 px, Color color, std::string_view text, TextAlign align,
              f32 angle) {
    if (uiFont != nullptr) {
        uiFont->draw(r, anchor, px, color, text, align, angle);
        return;
    }
    const f32 scale = px / kDebugGlyph;
    const f32 width = measureTextWidth(text, px);
    const f32 x = align == TextAlign::Left
                      ? anchor.x
                      : (align == TextAlign::Center ? anchor.x - 0.5f * width : anchor.x - width);
    const std::string copy(text); // SDL_RenderDebugText wants a terminated string
    f32 sx = 1.0f;
    f32 sy = 1.0f;
    SDL_GetRenderScale(r, &sx, &sy);
    SDL_SetRenderScale(r, scale, scale);
    SDL_SetRenderDrawColorFloat(r, color.r, color.g, color.b, color.a);
    SDL_RenderDebugText(r, x / scale, anchor.y / scale, copy.c_str());
    SDL_SetRenderScale(r, sx, sy);
}

std::string wrapText(std::string_view text, f32 px, f32 width) {
    std::string out;
    std::size_t lineStart = 0;
    while (!text.empty()) {
        const std::string_view before = text;
        const char32_t cp = readNextCodepoint(text);
        const std::string_view glyph = before.substr(0, before.size() - text.size());
        if (cp == U'\n') {
            out += '\n';
            lineStart = out.size();
            continue;
        }
        const std::string_view line(out.data() + lineStart, out.size() - lineStart);
        if (!line.empty() && measureTextWidth(std::string(line).append(glyph), px) > width) {
            out += '\n';
            lineStart = out.size();
        }
        out.append(glyph);
    }
    return out;
}

void drawOutlinedText(SDL_Renderer* r, Vec2 anchor, f32 px, Color fill, Color edge, std::string_view text,
                      TextAlign align, f32 angle) {
    const f32 e = std::max(1.5f, px * 0.06f);
    const f32 d = e * 0.7071f;
    for (const Vec2 step : {Vec2{-e, 0.0f}, Vec2{e, 0.0f}, Vec2{0.0f, -e}, Vec2{0.0f, e}, Vec2{-d, -d},
                            Vec2{d, -d}, Vec2{-d, d}, Vec2{d, d}}) {
        drawText(r, anchor + step, px, edge, text, align, angle);
    }
    drawText(r, anchor, px, fill, text, align, angle);
}

f32 measureTextWidth(std::string_view text, f32 px) {
    if (uiFont != nullptr) {
        return uiFont->measureWidth(text, px);
    }
    return static_cast<f32>(text.size()) * px;
}

Color scaleColor(Color c, f32 k) {
    return Color{c.r * k, c.g * k, c.b * k, c.a};
}

Color mixColor(Color a, Color b, f32 t) {
    return Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

} // namespace nuts_bolts::game
