#pragma once

#include <filesystem>

#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "replay/highlights.hpp"
#include "theme.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// Asset component holding the tuning file's values. Arenas copy it when they are created,
// so editing the file changes the next sandbox respawn or event, never a running one
// (a running match must keep the numbers its replay was recorded with).
struct TuningAsset {
    Tuning value = defaultTuning();
};

inline constexpr const char* kTuningFile = "tuning.json";

bool parseTuningAsset(const std::string& text, TuningAsset& out, std::string& error);
void parseTuningSystem(ecs::World& w, const ecs::TickContext& ctx);

// The asset World of the game: theme.json, tuning.json and captions.json, watched and reloaded on save.
struct GameAssets {
    ecs::World world;
    ecs::Scheduler scheduler;
    ecs::Entity theme;    // Theme
    ecs::Entity tuning;   // TuningAsset
    ecs::Entity captions; // Captions

    explicit GameAssets(const std::filesystem::path& directory);
    GameAssets(const GameAssets&) = delete;
    GameAssets& operator=(const GameAssets&) = delete;

    // Runs the watch and parse systems; call once per rendered frame.
    void update();
    const Theme& currentTheme() { return *world.get<Theme>(theme); }
    const Tuning& currentTuning() { return world.get<TuningAsset>(tuning)->value; }
    // Goes up whenever tuning.json was read again (parsed or refused): cheaper to compare than
    // the numbers.
    u32 tuningVersion();
    const Captions& currentCaptions() { return *world.get<Captions>(captions); }

private:
    u64 frame_ = 0;
};

// Where the data files are: overrideDir if given, else the source tree's assets/ in
// development builds, else assets/ next to the executable.
std::filesystem::path findAssetDirectory(const char* overrideDir);

} // namespace prosthetic::game
