#pragma once

#include <filesystem>
#include <string>
#include <utility>

#include "asset/asset_components.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"

namespace prosthetic::asset {

// Spawns an asset entity for path with a default-constructed T; the file is read on the next
// poll. T keeps its default value until the file parses, so a missing file is not an error
// for the game: it just runs on the built-in defaults.
template <class T>
ecs::Entity spawnAsset(ecs::World& w, std::filesystem::path path, T defaults = T{}) {
    return w.spawnWith(AssetFile{std::move(path), {}, false, false}, AssetText{}, AssetParsed{},
                       std::move(defaults));
}

// AssetPhase::Watch: every AssetWatch.framesBetweenPolls frames, stats each AssetFile and reads
// the ones whose write time changed into AssetText (version + 1). A file that disappears keeps
// its last text. Read failures add AssetError.
void pollAssetFilesSystem(ecs::World& w, const ecs::TickContext& ctx);

// Prints "asset <path>: <message>" to stderr. Loading problems are reported, never fatal.
void reportAsset(ecs::World& w, ecs::Entity e, const std::string& message);
void reportAsset(const std::filesystem::path& path, const std::string& message);

// Reads a whole file. Returns false (and sets error) if it cannot be opened.
bool readTextFile(const std::filesystem::path& path, std::string& out, std::string& error);

// Body of a typed parse system: for each entity whose AssetText is newer than its AssetParsed,
// calls parse(text, value, error). On success the parsed value replaces T and AssetError is
// removed; on failure T keeps its last good value and AssetError holds the message. Either
// way AssetParsed catches up, so a broken file is reported once, not every frame.
template <class T, class ParseFn>
void parseChangedAssets(ecs::World& w, ParseFn&& parse) {
    w.query<AssetText, AssetParsed, T>().each(
        [&](ecs::Entity e, const AssetText& text, AssetParsed& parsed, T& value) {
            if (parsed.version == text.version) {
                return;
            }
            parsed.version = text.version;
            T next = value;
            std::string error;
            if (parse(text.text, next, error)) {
                value = std::move(next);
                w.commands().remove<AssetError>(e); // no-op when there was no error
                reportAsset(w, e, text.version == 1 ? "loaded" : "reloaded");
            } else {
                reportAsset(w, e, error + " (keeping the last good values)");
                w.commands().add<AssetError>(e, AssetError{std::move(error)});
            }
        });
}

} // namespace prosthetic::asset
