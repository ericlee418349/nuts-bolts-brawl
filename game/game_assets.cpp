#include "game_assets.hpp"

#include <SDL3/SDL.h>

#include <system_error>

#include "asset/asset_components.hpp"
#include "asset/asset_systems.hpp"
#include "demo_theme.hpp"

namespace prosthetic::game {

namespace {
constexpr u32 kFramesBetweenPolls = 30; // about twice a second at 60 fps
}

GameAssets::GameAssets(const std::filesystem::path& directory) {
    asset::registerAssetComponents(world);
    world.registerComponent<DemoTheme>("DemoTheme");
    asset::spawnAssetWatch(world, kFramesBetweenPolls);
    theme = asset::spawnAsset<DemoTheme>(world, directory / kDemoThemeFile);
    scheduler.add(asset::AssetPhase::Watch, "pollAssetFiles", &asset::pollAssetFilesSystem);
    scheduler.add(asset::AssetPhase::Parse, "parseDemoTheme", &parseDemoThemeSystem);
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
