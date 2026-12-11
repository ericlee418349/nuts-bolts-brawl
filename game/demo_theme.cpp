#include "demo_theme.hpp"

#include <cstddef>

#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"

namespace prosthetic::game {

namespace {

bool requirePositive(f32 v, const char* field, std::string& error) {
    if (v > 0.0f) {
        return true;
    }
    error = std::string(field) + " must be greater than 0";
    return false;
}

} // namespace

bool parseDemoTheme(const std::string& text, DemoTheme& theme, std::string& error) {
    nlohmann::json root;
    if (!asset::parseObject(text, root, error)) {
        return false;
    }
    DemoTheme t = theme;
    if (!asset::readColor(root, "background", t.background, error) ||
        !asset::readColor(root, "arena", t.arena, error)) {
        return false;
    }
    if (const auto drift = root.find("drift"); drift != root.end()) {
        if (!drift->is_object()) {
            error = "drift must be an object";
            return false;
        }
        if (!asset::readColor(*drift, "color", t.drift, error, "drift") ||
            !asset::readNumber(*drift, "size", t.driftSize, error, "drift")) {
            return false;
        }
    }
    if (const auto players = root.find("players"); players != root.end()) {
        if (!players->is_object()) {
            error = "players must be an object";
            return false;
        }
        if (!asset::readNumber(*players, "radius", t.playerRadius, error, "players") ||
            !asset::readNumber(*players, "jumpRadius", t.playerJumpRadius, error, "players")) {
            return false;
        }
        if (const auto colors = players->find("colors"); colors != players->end()) {
            if (!colors->is_array() || colors->size() > t.players.size()) {
                error = "players.colors must be an array of at most 4 colours";
                return false;
            }
            for (std::size_t i = 0; i < colors->size(); ++i) {
                const nlohmann::json& c = (*colors)[i];
                if (!c.is_string() || !asset::parseHexColor(c.get<std::string>(), t.players[i])) {
                    error = "players.colors[" + std::to_string(i) + "] must be a colour like \"#ff8c42\"";
                    return false;
                }
            }
        }
    }
    if (!requirePositive(t.driftSize, "drift.size", error) ||
        !requirePositive(t.playerRadius, "players.radius", error) ||
        !requirePositive(t.playerJumpRadius, "players.jumpRadius", error)) {
        return false;
    }
    theme = t;
    return true;
}

void parseDemoThemeSystem(ecs::World& w, const ecs::TickContext&) {
    asset::parseChangedAssets<DemoTheme>(w, &parseDemoTheme);
}

} // namespace prosthetic::game
