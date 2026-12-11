#include "theme.hpp"

#include <cstddef>

#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"

namespace prosthetic::game {

bool parseTheme(const std::string& text, Theme& theme, std::string& error) {
    nlohmann::json root;
    if (!asset::parseObject(text, root, error)) {
        return false;
    }
    Theme t; // a key taken out of the file goes back to its default, not to its last value
    if (!asset::readColor(root, "background", t.background, error) ||
        !asset::readColor(root, "terrain", t.terrain, error) ||
        !asset::readColor(root, "hazard", t.hazard, error) ||
        !asset::readColor(root, "debris", t.debris, error) ||
        !asset::readColor(root, "text", t.text, error) ||
        !asset::readColor(root, "cursor", t.cursor, error)) {
        return false;
    }
    if (const auto colors = root.find("players"); colors != root.end()) {
        if (!colors->is_array() || colors->size() > t.players.size()) {
            error = "players must be an array of at most 4 colours";
            return false;
        }
        for (std::size_t i = 0; i < colors->size(); ++i) {
            const nlohmann::json& c = (*colors)[i];
            if (!c.is_string() || !asset::parseHexColor(c.get<std::string>(), t.players[i])) {
                error = "players[" + std::to_string(i) + "] must be a colour like \"#ff8c42\"";
                return false;
            }
        }
    }
    theme = t;
    return true;
}

void parseThemeSystem(ecs::World& w, const ecs::TickContext&) {
    asset::parseChangedAssets<Theme>(w, &parseTheme);
}

} // namespace prosthetic::game
