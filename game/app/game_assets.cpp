#include "app/game_assets.hpp"

#include <SDL3/SDL.h>

#include <system_error>

#include "asset/asset_components.hpp"
#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"

namespace nuts_bolts::game {

namespace {
constexpr u32 FRAMES_BETWEEN_POLLS = 30; // about twice a second at 60 fps
}

bool ParseTuningAsset(const std::string& text, TuningAsset& out, std::string& error) {
    nlohmann::json root;
    if (!asset::ParseObject(text, root, error)) {
        return false;
    }
    TuningAsset parsed;
    if (!ParseTuning(root, parsed.value, error)) {
        return false;
    }
    out = parsed;
    return true;
}

void ParseTuningSystem(ecs::World& w, const ecs::TickContext&) {
    asset::ParseChangedAssets<TuningAsset>(w, &ParseTuningAsset);
}

GameAssets::GameAssets(const std::filesystem::path& directory) {
    asset::RegisterAssetComponents(world);
    world.RegisterComponent<Theme>("Theme");
    world.RegisterComponent<TuningAsset>("TuningAsset");
    asset::SpawnAssetWatch(world, FRAMES_BETWEEN_POLLS);
    theme = asset::SpawnAsset<Theme>(world, directory / THEME_FILE);
    tuning = asset::SpawnAsset<TuningAsset>(world, directory / TUNING_FILE);
    scheduler.Add(asset::AssetPhase::Watch, "PollAssetFiles", &asset::PollAssetFilesSystem);
    scheduler.Add(asset::AssetPhase::Parse, "ParseTheme", &ParseThemeSystem);
    scheduler.Add(asset::AssetPhase::Parse, "ParseTuning", &ParseTuningSystem);
}

u32 GameAssets::TuningVersion() {
    return world.Get<asset::AssetParsed>(tuning)->version;
}

void GameAssets::Update() {
    scheduler.Tick(world, ecs::TickContext{_frame++, 0.0f, {}});
}

std::filesystem::path FindAssetDirectory(const char* overrideDir) {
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
