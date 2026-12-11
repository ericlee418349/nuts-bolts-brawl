#include "draw.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace po::game {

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

const char* buttonLabel(u8 mask) {
    switch (mask) {
    case kButtonJump:
        return "JUMP";
    case kButtonPick:
        return "PICK";
    case kButtonAction1:
        return "1";
    case kButtonAction2:
        return "2";
    case kButtonAction3:
        return "3";
    case kButtonAction4:
        return "4";
    default:
        return "";
    }
}

} // namespace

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

void drawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld) {
    const SDL_FColor outline{1.0f, 1.0f, 1.0f, 0.55f};
    const SDL_FColor pressedFill{1.0f, 0.62f, 0.26f, 0.75f};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    inputWorld.query<input::TouchStick>().each([&](ecs::Entity, input::TouchStick& s) {
        if (s.active) {
            drawCircle(r, s.base, s.radius, outline);
            fillCircle(r, s.knob, s.radius * 0.45f, pressedFill);
        } else {
            drawCircle(r, s.rest, s.radius, SDL_FColor{1.0f, 1.0f, 1.0f, 0.2f}); // idle hint
        }
    });

    inputWorld.query<input::TouchButton>().each([&](ecs::Entity, input::TouchButton& b) {
        if (b.held) {
            fillCircle(r, b.center, b.radius, pressedFill);
        }
        drawCircle(r, b.center, b.radius, outline);
        const char* label = buttonLabel(b.mask);
        // SDL's debug font is 8x8 pixels per character.
        const f32 textW = 8.0f * static_cast<f32>(SDL_strlen(label));
        SDL_SetRenderDrawColor(r, 0xff, 0xff, 0xff, 0xff);
        SDL_RenderDebugText(r, b.center.x - textW * 0.5f, b.center.y - 4.0f, label);
    });
}

} // namespace po::game
