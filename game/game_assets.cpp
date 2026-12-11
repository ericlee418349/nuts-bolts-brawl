#include "game_assets.hpp"

#include <SDL3/SDL.h>

#include <system_error>

#include "asset/asset_components.hpp"
#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"

namespace prosthetic::game {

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
    world.registerComponent<Captions>("Captions");
    asset::spawnAssetWatch(world, kFramesBetweenPolls);
    theme = asset::spawnAsset<Theme>(world, directory / kThemeFile);
    tuning = asset::spawnAsset<TuningAsset>(world, directory / kTuningFile);
    captions = asset::spawnAsset<Captions>(world, directory / kCaptionsFile, defaultCaptions());
    scheduler.add(asset::AssetPhase::Watch, "pollAssetFiles", &asset::pollAssetFilesSystem);
    scheduler.add(asset::AssetPhase::Parse, "parseTheme", &parseThemeSystem);
    scheduler.add(asset::AssetPhase::Parse, "parseTuning", &parseTuningSystem);
    scheduler.add(asset::AssetPhase::Parse, "parseCaptions", &parseCaptionsSystem);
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
#ifdef PROSTHETIC_SOURCE_ASSET_DIR
    if (std::filesystem::is_directory(PROSTHETIC_SOURCE_ASSET_DIR, ec)) {
        return PROSTHETIC_SOURCE_ASSET_DIR;
    }
#endif
    const char* base = SDL_GetBasePath();
    return std::filesystem::path(base != nullptr ? base : "") / "assets";
}

} // namespace prosthetic::game
