#pragma once

#include <filesystem>
#include <string>

#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "theme.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// Asset component holding the tuning file's values. Arenas copy it when they are created,
// so editing the file changes the next sandbox respawn or contest, never a running one
// (a running match must keep the numbers its replay was recorded with).
struct TuningAsset {
    Tuning value = CreateDefaultTuning();
};

inline constexpr const char* TUNING_FILE = "tuning.json";

bool ParseTuningAsset(const std::string& text, TuningAsset& out, std::string& error);
void ParseTuningSystem(ecs::World& w, const ecs::TickContext& ctx);

// The asset World of the game: theme.json and tuning.json, watched and reloaded on save.
struct GameAssets {
    ecs::World world;
    ecs::Scheduler scheduler;
    ecs::Entity theme;  // Theme
    ecs::Entity tuning; // TuningAsset

    explicit GameAssets(const std::filesystem::path& directory);
    GameAssets(const GameAssets&) = delete;
    GameAssets& operator=(const GameAssets&) = delete;

    // Runs the watch and parse systems; call once per rendered frame.
    void Update();
    const Theme& CurrentTheme() { return *world.Get<Theme>(theme); }
    const Tuning& CurrentTuning() { return world.Get<TuningAsset>(tuning)->value; }
    // Goes up whenever tuning.json was read again (parsed or refused): cheaper to compare than
    // the numbers.
    u32 TuningVersion();

private:
    u64 _frame = 0;
};

// Where the data files are: overrideDir if given, else the source tree's assets/ in
// development builds, else assets/ next to the executable.
std::filesystem::path FindAssetDirectory(const char* overrideDir);

} // namespace nuts_bolts::game
