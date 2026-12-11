#pragma once

#include <filesystem>

#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"

namespace prosthetic::game {

// The asset World of the game: one entity per data file under the asset directory, polled
// for changes and parsed into typed components (see engine/asset). Other Worlds keep the
// entity handles below and read the typed components.
struct GameAssets {
    ecs::World world;
    ecs::Scheduler scheduler;
    ecs::Entity theme; // DemoTheme

    explicit GameAssets(const std::filesystem::path& directory);
    GameAssets(const GameAssets&) = delete;
    GameAssets& operator=(const GameAssets&) = delete;

    // Runs the watch and parse systems; call once per rendered frame.
    void update();

private:
    u64 frame_ = 0;
};

// Where data files are read from: the override if given; otherwise, in development builds,
// the source tree's assets/ folder (so saving a file there reloads it live); otherwise the
// assets/ folder next to the executable (inside the bundle on iOS).
std::filesystem::path findAssetDirectory(const char* overrideDir);

} // namespace prosthetic::game
