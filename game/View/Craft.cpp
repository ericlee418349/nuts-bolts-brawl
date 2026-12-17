#include "View/Craft.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "View/Draw2d.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 PI = 3.14159265359f;
constexpr f32 DOT_SPACING = 22.0f;
constexpr f32 DOT_SIZE = 2.0f;
constexpr f32 MAT_SPACING = 32.0f;
constexpr f32 SHADOW_ALPHA = 0.3f;
constexpr f32 TAPE_ALPHA = 0.85f;
constexpr f32 MARGIN_INSET = 26.0f; // notebook margin line from the left edge
constexpr int RING_SEGMENTS = 32;

u32 MixBits(u32 x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

Vec2 RotateVec(Vec2 v, f32 angle) {
    const f32 c = std::cos(angle);
    const f32 s = std::sin(angle);
    return Vec2{v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace

f32 GetTilt(u32 seed, f32 maxDegrees) {
    const f32 unit = static_cast<f32>(MixBits(seed + 0x9e3779b9u) & 0xffffu) / 65535.0f; // [0, 1]
    return (unit * 2.0f - 1.0f) * maxDegrees * PI / 180.0f;
}

Color WithAlpha(Color c, f32 alpha) {
    return Color{c.r, c.g, c.b, alpha};
}

Vec2 GetCardPoint(Vec2 center, f32 angle, Vec2 local) {
    return center + RotateVec(local, angle);
}

Quad MakeTurnedRect(Vec2 center, Vec2 size, f32 angle) {
    const f32 hx = size.x * 0.5f;
    const f32 hy = size.y * 0.5f;
    return Quad{GetCardPoint(center, angle, Vec2{-hx, -hy}), GetCardPoint(center, angle, Vec2{hx, -hy}),
                GetCardPoint(center, angle, Vec2{hx, hy}), GetCardPoint(center, angle, Vec2{-hx, hy})};
}

void FillQuad(SDL_Renderer* r, const Quad& corners, Color color) {
    FillConvex(r, corners, color);
}

void DrawLine(SDL_Renderer* r, Vec2 a, Vec2 b, f32 width, Color color) {
    const Vec2 d = b - a;
    const f32 len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len <= 0.0f) {
        return;
    }
    const Vec2 n = Vec2{-d.y / len, d.x / len} * (width * 0.5f);
    FillQuad(r, Quad{a + n, b + n, b - n, a - n}, color);
}

void DrawRing(SDL_Renderer* r, Vec2 center, f32 radius, f32 width, Color color, bool isDashed) {
    for (int i = 0; i < RING_SEGMENTS; ++i) {
        if (isDashed && i % 2 == 1) {
            continue;
        }
        const f32 a0 = 2.0f * PI * static_cast<f32>(i) / static_cast<f32>(RING_SEGMENTS);
        const f32 a1 = 2.0f * PI * static_cast<f32>(i + 1) / static_cast<f32>(RING_SEGMENTS);
        DrawLine(r, center + Vec2{std::cos(a0), std::sin(a0)} * radius,
                 center + Vec2{std::cos(a1), std::sin(a1)} * radius, width, color);
    }
}

void DrawKraft(SDL_Renderer* r, SDL_FRect area, const Theme& theme, Vec2 offset) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, theme.background.r, theme.background.g, theme.background.b, 1.0f);
    SDL_RenderFillRect(r, &area);
    static std::vector<SDL_FRect> dots;
    dots.clear();
    const f32 startX = area.x + std::fmod(std::fmod(offset.x, DOT_SPACING) + DOT_SPACING, DOT_SPACING);
    const f32 startY = area.y + std::fmod(std::fmod(offset.y, DOT_SPACING) + DOT_SPACING, DOT_SPACING);
    for (f32 y = startY; y < area.y + area.h; y += DOT_SPACING) {
        for (f32 x = startX; x < area.x + area.w; x += DOT_SPACING) {
            dots.push_back(SDL_FRect{x, y, DOT_SIZE, DOT_SIZE});
        }
    }
    const Color dot = theme.backgroundDot;
    SDL_SetRenderDrawColorFloat(r, dot.r, dot.g, dot.b, 1.0f);
    SDL_RenderFillRects(r, dots.data(), static_cast<int>(dots.size()));
}

void DrawMat(SDL_Renderer* r, SDL_FRect area, const Theme& theme) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, theme.mat.r, theme.mat.g, theme.mat.b, 1.0f);
    SDL_RenderFillRect(r, &area);
    const Color line = WithAlpha(theme.matLine, 0.55f);
    SDL_SetRenderDrawColorFloat(r, line.r, line.g, line.b, line.a);
    for (f32 x = area.x + MAT_SPACING; x < area.x + area.w; x += MAT_SPACING) {
        SDL_RenderLine(r, x, area.y, x, area.y + area.h);
    }
    for (f32 y = area.y + MAT_SPACING; y < area.y + area.h; y += MAT_SPACING) {
        SDL_RenderLine(r, area.x, y, area.x + area.w, y);
    }
}

void DrawCard(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, Color fill, const Theme& theme, f32 lift) {
    if (lift > 0.0f) {
        FillQuad(r, MakeTurnedRect(center + Vec2{lift * 0.7f, lift}, size, angle),
                 WithAlpha(theme.shadow, SHADOW_ALPHA));
    }
    FillQuad(r, MakeTurnedRect(center, size, angle), fill);
}

void DrawTape(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, const Theme& theme) {
    FillQuad(r, MakeTurnedRect(center, size, angle), WithAlpha(theme.tape, TAPE_ALPHA));
}

void DrawNotebook(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, f32 header, f32 ruling,
                  const Theme& theme) {
    DrawCard(r, center, size, angle, theme.paper, theme, 4.0f);
    const f32 left = -size.x * 0.5f;
    const f32 right = size.x * 0.5f;
    const f32 top = -size.y * 0.5f;
    const f32 bottom = size.y * 0.5f;
    for (f32 y = top + header; y < bottom - 4.0f; y += ruling) {
        DrawLine(r, GetCardPoint(center, angle, Vec2{left, y}), GetCardPoint(center, angle, Vec2{right, y}),
                 1.2f, theme.paperLine);
    }
    DrawLine(r, GetCardPoint(center, angle, Vec2{left + MARGIN_INSET, top}),
             GetCardPoint(center, angle, Vec2{left + MARGIN_INSET, bottom}), 1.2f,
             WithAlpha(theme.hazard, 0.7f));
}

void DrawPin(SDL_Renderer* r, Vec2 at, const Theme& theme) {
    FillDisc(r, at + Vec2{2.0f, 3.0f}, 7.0f, WithAlpha(theme.shadow, SHADOW_ALPHA));
    FillDisc(r, at, 7.0f, theme.hazard);
    FillDisc(r, at + Vec2{-2.0f, -2.0f}, 2.5f, WithAlpha(theme.outline, 0.7f));
}

void DrawStar(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, Color fill, const Theme& theme) {
    const auto point = [&](int i, f32 rad) {
        const f32 a = angle - PI * 0.5f + static_cast<f32>(i) * PI / 5.0f;
        return center + Vec2{std::cos(a), std::sin(a)} * rad;
    };
    // Drawn as five convex kites around the centre (the star itself is not convex).
    for (const auto& [rad, color] :
         {std::pair{radius + 3.0f, WithAlpha(theme.outline, fill.a)}, std::pair{radius, fill}}) {
        for (int i = 0; i < 10; i += 2) {
            const std::array<Vec2, 4> kite{center, point(i - 1, rad * 0.45f), point(i, rad),
                                           point(i + 1, rad * 0.45f)};
            FillConvex(r, kite, color);
        }
    }
}

void DrawCrownMark(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, const Theme& theme) {
    const auto at = [&](f32 x, f32 y) { return GetCardPoint(center, angle, Vec2{x, y} * radius); };
    const Quad base{at(-0.69f, -0.17f), at(0.69f, -0.17f), at(0.49f, 0.42f), at(-0.49f, 0.42f)};
    FillQuad(r, base, theme.textSoft);
    const std::array<Vec2, 3> left{at(-0.72f, -0.53f), at(-0.20f, -0.17f), at(-0.61f, 0.08f)};
    const std::array<Vec2, 3> middle{at(0.0f, -0.69f), at(0.37f, -0.10f), at(-0.37f, -0.10f)};
    const std::array<Vec2, 3> right{at(0.72f, -0.53f), at(0.61f, 0.08f), at(0.20f, -0.17f)};
    FillConvex(r, left, theme.textSoft);
    FillConvex(r, middle, theme.textSoft);
    FillConvex(r, right, theme.textSoft);
    DrawLine(r, at(-0.36f, 0.22f), at(0.36f, 0.22f), radius * 0.1f, theme.cursor);
}

void DrawBalloonMark(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, const Theme& theme) {
    const auto at = [&](Vec2 p) { return GetCardPoint(center, angle, p * radius); };
    const std::array<Vec2, 3> knot{at(Vec2{-0.78f, 0.0f}), at(Vec2{-1.08f, -0.22f}), at(Vec2{-1.08f, 0.22f})};
    FillConvex(r, knot, theme.textSoft);
    FillDisc(r, center + Vec2{-0.28f, -0.36f} * radius, 0.24f * radius, WithAlpha(theme.outline, 0.87f));
    FillDisc(r, center + Vec2{-0.54f, -0.12f} * radius, 0.10f * radius, WithAlpha(theme.outline, 0.70f));
}

void DrawPartMark(SDL_Renderer* r, PartType type, Vec2 center, Vec2 extent, f32 angle, Color fill,
                  bool isActive, const Theme& theme) {
    const f32 unit = std::clamp(std::min(extent.x, extent.y) * 0.42f, 3.0f, 18.0f);
    const auto at = [&](f32 x, f32 y) { return GetCardPoint(center, angle, Vec2{x * unit, y * unit}); };
    const Color ink = WithAlpha(theme.text, fill.a);
    const Color light = WithAlpha(theme.paper, std::min(1.0f, fill.a));
    const f32 stroke = std::clamp(unit * 0.25f, 3.0f, 4.0f);
    auto line = [&](f32 x0, f32 y0, f32 x1, f32 y1, f32 width, Color c) {
        DrawLine(r, at(x0, y0), at(x1, y1), width, c);
    };
    switch (type) {
    case PartType::Arm:
        line(-0.85f, 0.0f, 0.85f, 0.0f, stroke, light);
        FillDisc(r, at(-0.42f, 0.0f), unit * 0.18f, ink);
        FillDisc(r, at(0.42f, 0.0f), unit * 0.18f, ink);
        break;
    case PartType::Wheel:
        for (int i = 0; i < 4; ++i) {
            const f32 a = static_cast<f32>(i) * PI * 0.5f;
            line(0.0f, 0.0f, std::cos(a) * 0.72f, std::sin(a) * 0.72f, stroke, ink);
        }
        FillDisc(r, center, unit * 0.13f, light);
        break;
    case PartType::Piston:
        line(-0.75f, 0.0f, 0.75f, 0.0f, stroke, light);
        line(-0.15f, -0.48f, -0.15f, 0.48f, stroke * 1.4f, ink);
        break;
    case PartType::Thruster:
        FillConvex(
            r,
            std::array<Vec2, 4>{at(-0.55f, -0.48f), at(0.25f, -0.30f), at(0.25f, 0.30f), at(-0.55f, 0.48f)},
            ink);
        line(-0.35f, -0.28f, 0.15f, -0.18f, stroke * 0.7f, light);
        line(-0.35f, 0.0f, 0.15f, 0.0f, stroke * 0.7f, light);
        line(-0.35f, 0.28f, 0.15f, 0.18f, stroke * 0.7f, light);
        line(0.28f, -0.2f, 0.72f, 0.0f, stroke, theme.hazard);
        line(0.28f, 0.2f, 0.72f, 0.0f, stroke, theme.hazard);
        break;
    case PartType::Paddle:
        line(-0.7f, 0.0f, 0.2f, 0.0f, stroke, light);
        line(0.2f, -0.55f, 0.2f, 0.55f, stroke * 1.4f, ink);
        break;
    case PartType::Claw:
        line(-0.1f, 0.0f, 0.62f, -0.55f, stroke, light);
        line(-0.1f, 0.0f, 0.62f, 0.55f, stroke, light);
        line(0.58f, -0.55f, 0.82f, -0.35f, stroke, ink);
        line(0.58f, 0.55f, 0.82f, 0.35f, stroke, ink);
        break;
    case PartType::Spinner:
        line(-0.9f, 0.0f, 0.9f, 0.0f, stroke * 1.3f, light);
        line(0.0f, -0.5f, 0.0f, 0.5f, stroke * 0.8f, light);
        FillDisc(r, center, unit * 0.22f, ink);
        break;
    case PartType::Anchor:
        FillConvex(
            r, std::array<Vec2, 4>{at(-0.58f, 0.0f), at(0.58f, 0.0f), at(0.38f, 0.62f), at(-0.38f, 0.62f)},
            ink);
        line(0.0f, -0.72f, 0.0f, 0.05f, stroke, light);
        line(-0.62f, 0.0f, 0.62f, 0.0f, stroke * 1.2f, theme.hazard);
        break;
    case PartType::Glove:
        FillDisc(r, at(0.0f, 0.08f), unit * 0.48f, ink);
        for (int i = -1; i <= 1; ++i) {
            line(-0.25f + i * 0.23f, -0.28f, -0.25f + i * 0.23f, -0.62f, stroke, light);
        }
        break;
    case PartType::Balloon:
        line(-0.35f, 0.25f, -0.65f, 0.48f, stroke, ink);
        FillDisc(r, at(-0.35f, -0.25f), unit * 0.12f, light);
        break;
    case PartType::Horn:
        line(-0.72f, 0.0f, -0.18f, 0.0f, stroke, light);
        FillConvex(
            r,
            std::array<Vec2, 4>{at(-0.18f, -0.28f), at(0.28f, -0.62f), at(0.28f, 0.62f), at(-0.18f, 0.28f)},
            ink);
        line(0.42f, -0.38f, 0.78f, -0.58f, stroke * 0.75f, ink);
        line(0.48f, 0.0f, 0.9f, 0.0f, stroke * 0.75f, ink);
        line(0.42f, 0.38f, 0.78f, 0.58f, stroke * 0.75f, ink);
        break;
    case PartType::Magnet:
        FillConvex(
            r,
            std::array<Vec2, 4>{at(-0.68f, -0.5f), at(-0.28f, -0.5f), at(-0.28f, 0.38f), at(-0.68f, 0.38f)},
            ink);
        FillConvex(
            r, std::array<Vec2, 4>{at(-0.28f, 0.12f), at(0.28f, 0.12f), at(0.28f, 0.5f), at(-0.28f, 0.5f)},
            ink);
        FillConvex(
            r, std::array<Vec2, 4>{at(0.28f, -0.5f), at(0.68f, -0.5f), at(0.68f, 0.38f), at(0.28f, 0.38f)},
            ink);
        FillDisc(r, at(-0.48f, -0.5f), unit * 0.19f, theme.hazard);
        FillDisc(r, at(0.48f, -0.5f), unit * 0.19f, light);
        if (isActive) {
            line(-0.9f, 0.7f, -0.7f, 0.82f, stroke * 0.7f, theme.cursor);
            line(0.9f, 0.7f, 0.7f, 0.82f, stroke * 0.7f, theme.cursor);
        }
        break;
    case PartType::Suction:
        FillConvex(
            r, std::array<Vec2, 4>{at(-0.78f, -0.2f), at(0.78f, -0.2f), at(0.5f, 0.58f), at(-0.5f, 0.58f)},
            ink);
        line(-0.82f, -0.2f, 0.82f, -0.2f, stroke * 1.2f, light);
        line(-0.42f, 0.58f, 0.42f, 0.58f, stroke * 0.8f, theme.textSoft);
        if (isActive) {
            line(-0.35f, 0.76f, 0.35f, 0.76f, stroke * 0.7f, theme.cursor);
        }
        break;
    case PartType::Tape:
        DrawRing(r, center, unit * 0.58f, stroke * 1.2f, ink, false);
        FillDisc(r, center, unit * 0.27f, light);
        line(0.42f, 0.46f, 0.72f, 0.78f, stroke, theme.cursor);
        line(0.72f, 0.78f, 0.95f, 0.64f, stroke, theme.cursor);
        break;
    default:
        break;
    }
}

PointerSpot FindPointerSpot(SDL_FRect area, Vec2 target, f32 margin) {
    const f32 x0 = area.x + margin;
    const f32 x1 = area.x + area.w - margin;
    const f32 y0 = area.y + margin;
    const f32 y1 = area.y + area.h - margin;
    const Vec2 at{std::clamp(target.x, x0, std::max(x0, x1)), std::clamp(target.y, y0, std::max(y0, y1))};
    const Vec2 d = target - at;
    const f32 len = std::sqrt(LengthSq(d));
    if (len < 0.5f) {
        return PointerSpot{target, Vec2{0.0f, 1.0f}, true};
    }
    return PointerSpot{at, d * (1.0f / len), false};
}

void DrawPlayerPointer(SDL_Renderer* r, const PointerSpot& spot, Color color, const Theme& theme,
                       const char* label) {
    constexpr f32 ARROW = 14.0f;
    if (spot.isInside) {
        // A tag floating over the rig: "你" above a small arrow pointing down at it.
        const Vec2 tip = spot.position;
        const std::array<Vec2, 3> arrow{tip, tip + Vec2{-ARROW * 0.7f, -ARROW},
                                        tip + Vec2{ARROW * 0.7f, -ARROW}};
        const std::array<Vec2, 3> edge{tip + Vec2{0.0f, 3.0f},
                                       tip + Vec2{-ARROW * 0.7f - 4.0f, -ARROW - 2.0f},
                                       tip + Vec2{ARROW * 0.7f + 4.0f, -ARROW - 2.0f}};
        FillConvex(r, edge, theme.outline);
        FillConvex(r, arrow, color);
        DrawOutlinedText(r, tip + Vec2{0.0f, -ARROW - 30.0f}, 24.0f, color, theme.outline, label,
                         TextAlign::Center);
        return;
    }
    // Off screen: a disc on the edge with an arrow out towards the rig.
    const Vec2 side{-spot.direction.y, spot.direction.x};
    const Vec2 tip = spot.position + spot.direction * 26.0f;
    const std::array<Vec2, 3> arrow{tip, spot.position + spot.direction * 10.0f + side * 10.0f,
                                    spot.position + spot.direction * 10.0f - side * 10.0f};
    FillConvex(r, arrow, color);
    FillDisc(r, spot.position, 18.0f, theme.outline);
    FillDisc(r, spot.position, 15.0f, color);
    DrawUiText(r, spot.position + Vec2{0.0f, -11.0f}, 18.0f, theme.paper, label, TextAlign::Center);
}

} // namespace nuts_bolts::game
