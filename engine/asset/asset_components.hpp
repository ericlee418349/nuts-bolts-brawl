#pragma once

#include <filesystem>
#include <string>

#include "core/types.hpp"

namespace prosthetic::ecs {
class World;
}

namespace prosthetic::asset {

// Components of the asset World. Every data file the game reads is an entity: AssetFile says
// where it lives, the watch system reads it into AssetText whenever the file changes, and a
// typed parse system per asset kind turns the text into a component the game uses (a theme,
// a part table). Other Worlds hold the asset entity and compare versions to see changes.
//
// Hot reload rule: assets that only change what is drawn may reload at any time. Assets that
// change the simulation are read when a match starts and copied into the simulation World,
// so replays and the determinism hash never see a mid-match edit.

enum class AssetPhase : u8 {
    Watch, // poll files, read changed ones into AssetText
    Parse, // typed parse systems turn AssetText into typed components
    Count
};

struct AssetFile {
    std::filesystem::path path;
    std::filesystem::file_time_type modified{}; // last write time that was read
    bool found = false;                         // the file existed at the last poll
    bool reportedMissing = false;               // "not found" was already printed
};

// Raw contents of the last successful read. version starts at 0 (never read) and increases
// by one for every read, so consumers can tell when to re-parse.
struct AssetText {
    std::string text;
    u32 version = 0;
};

// The AssetText version the entity's typed component was last parsed from (or attempted).
struct AssetParsed {
    u32 version = 0;
};

// Present while the last read or parse failed; the typed component keeps its last good value.
struct AssetError {
    std::string message;
};

// Singleton: how often files are polled. Polling stats each file, so it is not done every frame.
struct AssetWatch {
    u32 framesBetweenPolls;
    u32 framesUntilPoll;
};

void registerAssetComponents(ecs::World& w);

// Spawns the AssetWatch singleton. The first poll happens on the first tick.
void spawnAssetWatch(ecs::World& w, u32 framesBetweenPolls);

} // namespace prosthetic::asset
