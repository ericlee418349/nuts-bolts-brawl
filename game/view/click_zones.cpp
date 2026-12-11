#include "view/click_zones.hpp"

#include "view/draw2d.hpp"

namespace prosthetic::game {

namespace {

constexpr std::size_t kZoneCapacity = 128; // sockets, the part palette and a few buttons

} // namespace

bool contains(SDL_FRect rect, Vec2 p) {
    return p.x >= rect.x && p.x < rect.x + rect.w && p.y >= rect.y && p.y < rect.y + rect.h;
}

ClickZones::ClickZones() {
    items.reserve(kZoneCapacity);
}

void ClickZones::add(SDL_FRect rect, MatchCommand left, std::optional<MatchCommand> right) {
    items.push_back(ClickZone{rect, left, right});
}

bool ClickZones::hovered(SDL_FRect rect) const {
    return contains(rect, pointer);
}

std::optional<MatchCommand> ClickZones::click(Vec2 p, bool rightButton) const {
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        if (contains(it->rect, p)) {
            return rightButton ? it->right : std::optional<MatchCommand>(it->left);
        }
    }
    return std::nullopt;
}

void drawButton(SDL_Renderer* r, ClickZones& zones, SDL_FRect rect, const char* label, f32 scale,
                const Theme& theme, Color accent, bool on, MatchCommand command) {
    const bool hover = zones.hovered(rect);
    const Color fill = on ? Color{accent.r, accent.g, accent.b, hover ? 0.75f : 0.55f}
                          : Color{1.0f, 1.0f, 1.0f, hover ? 0.18f : 0.08f};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, fill.r, fill.g, fill.b, fill.a);
    SDL_RenderFillRect(r, &rect);
    const Color edge = hover ? accent : scaleColor(theme.text, 0.5f);
    SDL_SetRenderDrawColorFloat(r, edge.r, edge.g, edge.b, edge.a);
    SDL_RenderRect(r, &rect);
    drawText(
        r, Vec2{rect.x + (rect.w - textWidth(label, scale)) * 0.5f, rect.y + (rect.h - 8.0f * scale) * 0.5f},
        scale, on ? theme.background : theme.text, label);
    zones.add(rect, command);
}

} // namespace prosthetic::game
