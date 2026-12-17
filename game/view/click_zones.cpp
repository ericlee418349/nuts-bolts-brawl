#include "view/click_zones.hpp"

#include <algorithm>
#include <cmath>

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

constexpr std::size_t ZONE_CAPACITY = 128; // sockets, the part palette and a few buttons

f32 ComputeLuminance(Color color) {
    const auto linear = [](f32 channel) {
        return channel <= 0.04045f ? channel / 12.92f : std::pow((channel + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126f * linear(color.r) + 0.7152f * linear(color.g) + 0.0722f * linear(color.b);
}

f32 ComputeContrast(f32 a, f32 b) {
    return (std::max(a, b) + 0.05f) / (std::min(a, b) + 0.05f);
}

} // namespace

bool IsInside(SDL_FRect rect, Vec2 p) {
    return p.x >= rect.x && p.x < rect.x + rect.w && p.y >= rect.y && p.y < rect.y + rect.h;
}

ClickZones::ClickZones() {
    items.reserve(ZONE_CAPACITY);
}

void ClickZones::Add(SDL_FRect rect, MatchCommand left, std::optional<MatchCommand> right) {
    items.push_back(ClickZone{rect, left, right});
}

bool ClickZones::IsHovered(SDL_FRect rect) const {
    return IsInside(rect, pointer);
}

std::optional<MatchCommand> ClickZones::FindCommandAt(Vec2 p, bool isRightButton) const {
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        if (IsInside(it->rect, p)) {
            return isRightButton ? it->rightCommand : std::optional<MatchCommand>(it->leftCommand);
        }
    }
    return std::nullopt;
}

void DrawButton(SDL_Renderer* r, ClickZones& zones, SDL_FRect rect, std::string_view label, f32 px,
                const Theme& theme, Color accent, bool isOn, MatchCommand command) {
    const bool isPointedAt = zones.IsHovered(rect);
    const f32 rise = isPointedAt ? 2.0f : 0.0f; // under the pointer the card lifts off its shadow
    const Vec2 center{rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f - rise};
    const f32 angle =
        GetTilt(static_cast<u32>(static_cast<i32>(rect.x) * 31 + static_cast<i32>(rect.y)), 1.2f);
    DrawCard(r, center, Vec2{rect.w, rect.h}, angle, isOn ? accent : theme.paper, theme, 3.0f + rise * 1.5f);
    if (!isOn) {
        const Quad edge = MakeTurnedRect(center, Vec2{rect.w, rect.h}, angle);
        for (std::size_t i = 0; i < edge.size(); ++i) {
            DrawLine(r, edge[i], edge[(i + 1) % edge.size()], isPointedAt ? 3.0f : 2.0f, accent);
        }
    }
    const f32 background = ComputeLuminance(isOn ? accent : theme.paper);
    const Color ink = ComputeContrast(background, ComputeLuminance(theme.text)) >=
                              ComputeContrast(background, ComputeLuminance(theme.paper))
                          ? theme.text
                          : theme.paper;
    DrawUiText(r, Vec2{center.x, center.y - px * 0.62f}, px, ink, label, TextAlign::Center, angle);
    zones.Add(rect, command);
}

} // namespace nuts_bolts::game
