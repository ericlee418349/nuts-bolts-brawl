#include "app/game_assets.hpp"

#include <SDL3/SDL.h>

#include <system_error>

#include "asset/asset_components.hpp"
#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"

namespace nuts_bolts::game {

namespace {
constexpr u32 kFramesBetweenPolls = 30; // about twice a second at 60 fps
}

bool parseTuningAsset(const std::string& text, TuningAsset& out, std::string& error) {
    nlohmann::json root;
    if (!asset::parseObject(text, root, error)) {
        return false;
    }
    TuningAsset parsed;
    if (!parseTuning(root, parsed.value, error)) {
        return false;
    }
    out = parsed;
    return true;
}

void parseTuningSystem(ecs::World& w, const ecs::TickContext&) {
    asset::parseChangedAssets<TuningAsset>(w, &parseTuningAsset);
}

GameAssets::GameAssets(const std::filesystem::path& directory) {
    asset::registerAssetComponents(world);
    world.registerComponent<Theme>("Theme");
    world.registerComponent<TuningAsset>("TuningAsset");
    asset::spawnAssetWatch(world, kFramesBetweenPolls);
    theme = asset::spawnAsset<Theme>(world, directory / kThemeFile);
    tuning = asset::spawnAsset<TuningAsset>(world, directory / kTuningFile);
    scheduler.add(asset::AssetPhase::Watch, "PollAssetFiles", &asset::pollAssetFilesSystem);
    scheduler.add(asset::AssetPhase::Parse, "ParseTheme", &parseThemeSystem);
    scheduler.add(asset::AssetPhase::Parse, "ParseTuning", &parseTuningSystem);
}

u32 GameAssets::tuningVersion() {
    return world.get<asset::AssetParsed>(tuning)->version;
}

void GameAssets::update() {
    scheduler.tick(world, ecs::TickContext{frame_++, 0.0f, {}});
}

std::filesystem::path findAssetDirectory(const char* overrideDir) {
    if (overrideDir != nullptr) {
        return overrideDir;
    }
    std::error_code ec;
#ifdef NUTS_BOLTS_SOURCE_ASSET_DIR
    if (std::filesystem::is_directory(NUTS_BOLTS_SOURCE_ASSET_DIR, ec)) {
        return NUTS_BOLTS_SOURCE_ASSET_DIR;
    }
#endif
    const char* base = SDL_GetBasePath();
    return std::filesystem::path(base != nullptr ? base : "") / "assets";
}

} // namespace nuts_bolts::game
