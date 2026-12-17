#include "view/craft.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kPi = 3.14159265359f;
constexpr f32 kDotSpacing = 22.0f;
constexpr f32 kDotSize = 2.0f;
constexpr f32 kMatSpacing = 32.0f;
constexpr f32 kShadowAlpha = 0.3f;
constexpr f32 kTapeAlpha = 0.85f;
constexpr f32 kMarginInset = 26.0f; // notebook margin line from the left edge
constexpr int kRingSegments = 32;

u32 mixBits(u32 x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

Vec2 rotateVec(Vec2 v, f32 angle) {
    const f32 c = std::cos(angle);
    const f32 s = std::sin(angle);
    return Vec2{v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace

f32 getTilt(u32 seed, f32 maxDegrees) {
    const f32 unit = static_cast<f32>(mixBits(seed + 0x9e3779b9u) & 0xffffu) / 65535.0f; // [0, 1]
    return (unit * 2.0f - 1.0f) * maxDegrees * kPi / 180.0f;
}

Color withAlpha(Color c, f32 alpha) {
    return Color{c.r, c.g, c.b, alpha};
}

Vec2 getCardPoint(Vec2 center, f32 angle, Vec2 local) {
    return center + rotateVec(local, angle);
}

Quad makeTurnedRect(Vec2 center, Vec2 size, f32 angle) {
    const f32 hx = size.x * 0.5f;
    const f32 hy = size.y * 0.5f;
    return Quad{getCardPoint(center, angle, Vec2{-hx, -hy}), getCardPoint(center, angle, Vec2{hx, -hy}),
                getCardPoint(center, angle, Vec2{hx, hy}), getCardPoint(center, angle, Vec2{-hx, hy})};
}

void fillQuad(SDL_Renderer* r, const Quad& corners, Color color) {
    fillConvex(r, corners, color);
}

void drawLine(SDL_Renderer* r, Vec2 a, Vec2 b, f32 width, Color color) {
    const Vec2 d = b - a;
    const f32 len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len <= 0.0f) {
        return;
    }
    const Vec2 n = Vec2{-d.y / len, d.x / len} * (width * 0.5f);
    fillQuad(r, Quad{a + n, b + n, b - n, a - n}, color);
}

void drawRing(SDL_Renderer* r, Vec2 center, f32 radius, f32 width, Color color, bool isDashed) {
    for (int i = 0; i < kRingSegments; ++i) {
        if (isDashed && i % 2 == 1) {
            continue;
        }
        const f32 a0 = 2.0f * kPi * static_cast<f32>(i) / static_cast<f32>(kRingSegments);
        const f32 a1 = 2.0f * kPi * static_cast<f32>(i + 1) / static_cast<f32>(kRingSegments);
        drawLine(r, center + Vec2{std::cos(a0), std::sin(a0)} * radius,
                 center + Vec2{std::cos(a1), std::sin(a1)} * radius, width, color);
    }
}

void drawKraft(SDL_Renderer* r, SDL_FRect area, const Theme& theme, Vec2 offset) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, theme.background.r, theme.background.g, theme.background.b, 1.0f);
    SDL_RenderFillRect(r, &area);
    static std::vector<SDL_FRect> dots;
    dots.clear();
    const f32 startX = area.x + std::fmod(std::fmod(offset.x, kDotSpacing) + kDotSpacing, kDotSpacing);
    const f32 startY = area.y + std::fmod(std::fmod(offset.y, kDotSpacing) + kDotSpacing, kDotSpacing);
    for (f32 y = startY; y < area.y + area.h; y += kDotSpacing) {
        for (f32 x = startX; x < area.x + area.w; x += kDotSpacing) {
            dots.push_back(SDL_FRect{x, y, kDotSize, kDotSize});
        }
    }
    const Color dot = theme.backgroundDot;
    SDL_SetRenderDrawColorFloat(r, dot.r, dot.g, dot.b, 1.0f);
    SDL_RenderFillRects(r, dots.data(), static_cast<int>(dots.size()));
}

void drawMat(SDL_Renderer* r, SDL_FRect area, const Theme& theme) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, theme.mat.r, theme.mat.g, theme.mat.b, 1.0f);
    SDL_RenderFillRect(r, &area);
    const Color line = withAlpha(theme.matLine, 0.55f);
    SDL_SetRenderDrawColorFloat(r, line.r, line.g, line.b, line.a);
    for (f32 x = area.x + kMatSpacing; x < area.x + area.w; x += kMatSpacing) {
        SDL_RenderLine(r, x, area.y, x, area.y + area.h);
    }
    for (f32 y = area.y + kMatSpacing; y < area.y + area.h; y += kMatSpacing) {
        SDL_RenderLine(r, area.x, y, area.x + area.w, y);
    }
}

void drawCard(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, Color fill, const Theme& theme, f32 lift) {
    if (lift > 0.0f) {
        fillQuad(r, makeTurnedRect(center + Vec2{lift * 0.7f, lift}, size, angle),
                 withAlpha(theme.shadow, kShadowAlpha));
    }
    fillQuad(r, makeTurnedRect(center, size, angle), fill);
}

void drawTape(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, const Theme& theme) {
    fillQuad(r, makeTurnedRect(center, size, angle), withAlpha(theme.tape, kTapeAlpha));
}

void drawNotebook(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, f32 header, f32 ruling,
                  const Theme& theme) {
    drawCard(r, center, size, angle, theme.paper, theme, 4.0f);
    const f32 left = -size.x * 0.5f;
    const f32 right = size.x * 0.5f;
    const f32 top = -size.y * 0.5f;
    const f32 bottom = size.y * 0.5f;
    for (f32 y = top + header; y < bottom - 4.0f; y += ruling) {
        drawLine(r, getCardPoint(center, angle, Vec2{left, y}), getCardPoint(center, angle, Vec2{right, y}), 1.2f,
                 theme.paperLine);
    }
    drawLine(r, getCardPoint(center, angle, Vec2{left + kMarginInset, top}),
             getCardPoint(center, angle, Vec2{left + kMarginInset, bottom}), 1.2f, withAlpha(theme.hazard, 0.7f));
}

void drawPin(SDL_Renderer* r, Vec2 at, const Theme& theme) {
    fillDisc(r, at + Vec2{2.0f, 3.0f}, 7.0f, withAlpha(theme.shadow, kShadowAlpha));
    fillDisc(r, at, 7.0f, theme.hazard);
    fillDisc(r, at + Vec2{-2.0f, -2.0f}, 2.5f, withAlpha(theme.outline, 0.7f));
}

void drawStar(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, Color fill, const Theme& theme) {
    const auto point = [&](int i, f32 rad) {
        const f32 a = angle - kPi * 0.5f + static_cast<f32>(i) * kPi / 5.0f;
        return center + Vec2{std::cos(a), std::sin(a)} * rad;
    };
    // Drawn as five convex kites around the centre (the star itself is not convex).
    for (const auto& [rad, color] :
         {std::pair{radius + 3.0f, withAlpha(theme.outline, fill.a)}, std::pair{radius, fill}}) {
        for (int i = 0; i < 10; i += 2) {
            const std::array<Vec2, 4> kite{center, point(i - 1, rad * 0.45f), point(i, rad),
                                           point(i + 1, rad * 0.45f)};
            fillConvex(r, kite, color);
        }
    }
}

void drawCrownMark(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, const Theme& theme) {
    const auto at = [&](f32 x, f32 y) { return getCardPoint(center, angle, Vec2{x, y} * radius); };
    const Quad base{at(-0.69f, -0.17f), at(0.69f, -0.17f), at(0.49f, 0.42f), at(-0.49f, 0.42f)};
    fillQuad(r, base, theme.textSoft);
    const std::array<Vec2, 3> left{at(-0.72f, -0.53f), at(-0.20f, -0.17f), at(-0.61f, 0.08f)};
    const std::array<Vec2, 3> middle{at(0.0f, -0.69f), at(0.37f, -0.10f), at(-0.37f, -0.10f)};
    const std::array<Vec2, 3> right{at(0.72f, -0.53f), at(0.61f, 0.08f), at(0.20f, -0.17f)};
    fillConvex(r, left, theme.textSoft);
    fillConvex(r, middle, theme.textSoft);
    fillConvex(r, right, theme.textSoft);
    drawLine(r, at(-0.36f, 0.22f), at(0.36f, 0.22f), radius * 0.1f, theme.cursor);
}

void drawBalloonMark(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, const Theme& theme) {
    const auto at = [&](Vec2 p) { return getCardPoint(center, angle, p * radius); };
    const std::array<Vec2, 3> knot{at(Vec2{-0.78f, 0.0f}), at(Vec2{-1.08f, -0.22f}), at(Vec2{-1.08f, 0.22f})};
    fillConvex(r, knot, theme.textSoft);
    fillDisc(r, center + Vec2{-0.28f, -0.36f} * radius, 0.24f * radius, withAlpha(theme.outline, 0.87f));
    fillDisc(r, center + Vec2{-0.54f, -0.12f} * radius, 0.10f * radius, withAlpha(theme.outline, 0.70f));
}

void drawPartMark(SDL_Renderer* r, PartType type, Vec2 center, Vec2 extent, f32 angle, Color fill,
                  bool isActive, const Theme& theme) {
    const f32 unit = std::clamp(std::min(extent.x, extent.y) * 0.42f, 3.0f, 18.0f);
    const auto at = [&](f32 x, f32 y) { return getCardPoint(center, angle, Vec2{x * unit, y * unit}); };
    const Color ink = withAlpha(theme.text, fill.a);
    const Color light = withAlpha(theme.paper, std::min(1.0f, fill.a));
    const f32 stroke = std::clamp(unit * 0.25f, 3.0f, 4.0f);
    auto line = [&](f32 x0, f32 y0, f32 x1, f32 y1, f32 width, Color c) {
        drawLine(r, at(x0, y0), at(x1, y1), width, c);
    };
    switch (type) {
    case PartType::Arm:
        line(-0.85f, 0.0f, 0.85f, 0.0f, stroke, light);
        fillDisc(r, at(-0.42f, 0.0f), unit * 0.18f, ink);
        fillDisc(r, at(0.42f, 0.0f), unit * 0.18f, ink);
        break;
    case PartType::Wheel:
        for (int i = 0; i < 4; ++i) {
            const f32 a = static_cast<f32>(i) * kPi * 0.5f;
            line(0.0f, 0.0f, std::cos(a) * 0.72f, std::sin(a) * 0.72f, stroke, ink);
        }
        fillDisc(r, center, unit * 0.13f, light);
        break;
    case PartType::Piston:
        line(-0.75f, 0.0f, 0.75f, 0.0f, stroke, light);
        line(-0.15f, -0.48f, -0.15f, 0.48f, stroke * 1.4f, ink);
        break;
    case PartType::Thruster:
        fillConvex(r, std::array<Vec2, 4>{at(-0.55f, -0.48f), at(0.25f, -0.30f), at(0.25f, 0.30f),
                                          at(-0.55f, 0.48f)}, ink);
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
        fillDisc(r, center, unit * 0.22f, ink);
        break;
    case PartType::Anchor:
        fillConvex(r, std::array<Vec2, 4>{at(-0.58f, 0.0f), at(0.58f, 0.0f), at(0.38f, 0.62f),
                                          at(-0.38f, 0.62f)}, ink);
        line(0.0f, -0.72f, 0.0f, 0.05f, stroke, light);
        line(-0.62f, 0.0f, 0.62f, 0.0f, stroke * 1.2f, theme.hazard);
        break;
    case PartType::Glove:
        fillDisc(r, at(0.0f, 0.08f), unit * 0.48f, ink);
        for (int i = -1; i <= 1; ++i) {
            line(-0.25f + i * 0.23f, -0.28f, -0.25f + i * 0.23f, -0.62f, stroke, light);
        }
        break;
    case PartType::Balloon:
        line(-0.35f, 0.25f, -0.65f, 0.48f, stroke, ink);
        fillDisc(r, at(-0.35f, -0.25f), unit * 0.12f, light);
        break;
    case PartType::Horn:
        line(-0.72f, 0.0f, -0.18f, 0.0f, stroke, light);
        fillConvex(r, std::array<Vec2, 4>{at(-0.18f, -0.28f), at(0.28f, -0.62f), at(0.28f, 0.62f),
                                          at(-0.18f, 0.28f)}, ink);
        line(0.42f, -0.38f, 0.78f, -0.58f, stroke * 0.75f, ink);
        line(0.48f, 0.0f, 0.9f, 0.0f, stroke * 0.75f, ink);
        line(0.42f, 0.38f, 0.78f, 0.58f, stroke * 0.75f, ink);
        break;
    case PartType::Magnet:
        fillConvex(r, std::array<Vec2, 4>{at(-0.68f, -0.5f), at(-0.28f, -0.5f), at(-0.28f, 0.38f),
                                          at(-0.68f, 0.38f)}, ink);
        fillConvex(r, std::array<Vec2, 4>{at(-0.28f, 0.12f), at(0.28f, 0.12f), at(0.28f, 0.5f),
                                          at(-0.28f, 0.5f)}, ink);
        fillConvex(r, std::array<Vec2, 4>{at(0.28f, -0.5f), at(0.68f, -0.5f), at(0.68f, 0.38f),
                                          at(0.28f, 0.38f)}, ink);
        fillDisc(r, at(-0.48f, -0.5f), unit * 0.19f, theme.hazard);
        fillDisc(r, at(0.48f, -0.5f), unit * 0.19f, light);
        if (isActive) {
            line(-0.9f, 0.7f, -0.7f, 0.82f, stroke * 0.7f, theme.cursor);
            line(0.9f, 0.7f, 0.7f, 0.82f, stroke * 0.7f, theme.cursor);
        }
        break;
    case PartType::Suction:
        fillConvex(r, std::array<Vec2, 4>{at(-0.78f, -0.2f), at(0.78f, -0.2f), at(0.5f, 0.58f),
                                          at(-0.5f, 0.58f)}, ink);
        line(-0.82f, -0.2f, 0.82f, -0.2f, stroke * 1.2f, light);
        line(-0.42f, 0.58f, 0.42f, 0.58f, stroke * 0.8f, theme.textSoft);
        if (isActive) {
            line(-0.35f, 0.76f, 0.35f, 0.76f, stroke * 0.7f, theme.cursor);
        }
        break;
    case PartType::Tape:
        drawRing(r, center, unit * 0.58f, stroke * 1.2f, ink, false);
        fillDisc(r, center, unit * 0.27f, light);
        line(0.42f, 0.46f, 0.72f, 0.78f, stroke, theme.cursor);
        line(0.72f, 0.78f, 0.95f, 0.64f, stroke, theme.cursor);
        break;
    default:
        break;
    }
}

PointerSpot findPointerSpot(SDL_FRect area, Vec2 target, f32 margin) {
    const f32 x0 = area.x + margin;
    const f32 x1 = area.x + area.w - margin;
    const f32 y0 = area.y + margin;
    const f32 y1 = area.y + area.h - margin;
    const Vec2 at{std::clamp(target.x, x0, std::max(x0, x1)), std::clamp(target.y, y0, std::max(y0, y1))};
    const Vec2 d = target - at;
    const f32 len = std::sqrt(lengthSq(d));
    if (len < 0.5f) {
        return PointerSpot{target, Vec2{0.0f, 1.0f}, true};
    }
    return PointerSpot{at, d * (1.0f / len), false};
}

void drawPlayerPointer(SDL_Renderer* r, const PointerSpot& spot, Color color, const Theme& theme,
                       const char* label) {
    constexpr f32 kArrow = 14.0f;
    if (spot.isInside) {
        // A tag floating over the rig: "你" above a small arrow pointing down at it.
        const Vec2 tip = spot.position;
        const std::array<Vec2, 3> arrow{tip, tip + Vec2{-kArrow * 0.7f, -kArrow}, tip + Vec2{kArrow * 0.7f, -kArrow}};
        const std::array<Vec2, 3> edge{tip + Vec2{0.0f, 3.0f}, tip + Vec2{-kArrow * 0.7f - 4.0f, -kArrow - 2.0f},
                                       tip + Vec2{kArrow * 0.7f + 4.0f, -kArrow - 2.0f}};
        fillConvex(r, edge, theme.outline);
        fillConvex(r, arrow, color);
        drawOutlinedText(r, tip + Vec2{0.0f, -kArrow - 30.0f}, 24.0f, color, theme.outline, label,
                         TextAlign::Center);
        return;
    }
    // Off screen: a disc on the edge with an arrow out towards the rig.
    const Vec2 side{-spot.direction.y, spot.direction.x};
    const Vec2 tip = spot.position + spot.direction * 26.0f;
    const std::array<Vec2, 3> arrow{tip, spot.position + spot.direction * 10.0f + side * 10.0f,
                                    spot.position + spot.direction * 10.0f - side * 10.0f};
    fillConvex(r, arrow, color);
    fillDisc(r, spot.position, 18.0f, theme.outline);
    fillDisc(r, spot.position, 15.0f, color);
    drawText(r, spot.position + Vec2{0.0f, -11.0f}, 18.0f, theme.paper, label, TextAlign::Center);
}

} // namespace nuts_bolts::game
