#include "asset/asset_systems.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>

#include "core/assert.hpp"

namespace nuts_bolts::asset {

void registerAssetComponents(ecs::World& w) {
    w.registerComponent<AssetFile>("AssetFile");
    w.registerComponent<AssetText>("AssetText");
    w.registerComponent<AssetParsed>("AssetParsed");
    w.registerComponent<AssetError>("AssetError");
    w.registerComponent<AssetWatch>("AssetWatch");
}

void spawnAssetWatch(ecs::World& w, u32 framesBetweenPolls) {
    NUTS_BOLTS_ASSERT(framesBetweenPolls > 0, "framesBetweenPolls must be positive");
    w.spawnWith(AssetWatch{framesBetweenPolls, 0});
}

void reportAsset(const std::filesystem::path& path, const std::string& message) {
    std::fprintf(stderr, "asset %s: %s\n", path.string().c_str(), message.c_str());
}

void reportAsset(ecs::World& w, ecs::Entity e, const std::string& message) {
    const AssetFile* file = w.get<AssetFile>(e);
    reportAsset(file != nullptr ? file->path : std::filesystem::path("<unknown>"), message);
}

bool readTextFile(const std::filesystem::path& path, std::string& out, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open " + path.string();
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (in.bad()) {
        error = "cannot read " + path.string();
        return false;
    }
    return true;
}

void pollAssetFilesSystem(ecs::World& w, const ecs::TickContext&) {
    bool shouldPoll = false;
    w.query<AssetWatch>().each([&](ecs::Entity, AssetWatch& watch) {
        if (watch.framesUntilPoll == 0) {
            shouldPoll = true;
            watch.framesUntilPoll = watch.framesBetweenPolls;
        }
        --watch.framesUntilPoll;
    });
    if (!shouldPoll) {
        return;
    }

    w.query<AssetFile, AssetText>().each([&](ecs::Entity e, AssetFile& file, AssetText& text) {
        std::error_code ec;
        const auto modified = std::filesystem::last_write_time(file.path, ec);
        if (ec) {
            if (!file.hasReportedMissing) {
                reportAsset(file.path, text.version == 0 ? "not found, using built-in defaults"
                                                         : "not found, keeping the last loaded values");
                file.hasReportedMissing = true;
            }
            file.isFound = false; // missing: keep the last text and whatever was parsed from it
            file.modified = {};
            return;
        }
        if (file.isFound && modified == file.modified) {
            return;
        }
        std::string contents;
        std::string error;
        if (!readTextFile(file.path, contents, error)) {
            reportAsset(file.path, error);
            w.commands().add<AssetError>(e, AssetError{std::move(error)});
            return;
        }
        file.isFound = true;
        file.hasReportedMissing = false;
        file.modified = modified;
        text.text = std::move(contents);
        ++text.version;
    });
}

} // namespace nuts_bolts::asset
