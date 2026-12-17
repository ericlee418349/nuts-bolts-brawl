#include "asset/asset_systems.hpp"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <system_error>

#include "core/assert.hpp"

namespace nuts_bolts::asset {

void RegisterAssetComponents(ecs::World& w) {
    w.RegisterComponent<AssetFile>("AssetFile");
    w.RegisterComponent<AssetText>("AssetText");
    w.RegisterComponent<AssetParsed>("AssetParsed");
    w.RegisterComponent<AssetError>("AssetError");
    w.RegisterComponent<AssetWatch>("AssetWatch");
}

void SpawnAssetWatch(ecs::World& w, u32 framesBetweenPolls) {
    NUTS_BOLTS_ASSERT(framesBetweenPolls > 0, "framesBetweenPolls must be positive");
    w.SpawnWith(AssetWatch{framesBetweenPolls, 0});
}

void ReportAsset(const std::filesystem::path& path, const std::string& message) {
    std::fprintf(stderr, "asset %s: %s\n", path.string().c_str(), message.c_str());
}

void ReportAsset(ecs::World& w, ecs::Entity e, const std::string& message) {
    const AssetFile* file = w.Get<AssetFile>(e);
    ReportAsset(file != nullptr ? file->path : std::filesystem::path("<unknown>"), message);
}

bool ReadTextFile(const std::filesystem::path& path, std::string& out, std::string& error) {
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

void PollAssetFilesSystem(ecs::World& w, const ecs::TickContext&) {
    bool shouldPoll = false;
    w.Query<AssetWatch>().Each([&](ecs::Entity, AssetWatch& watch) {
        if (watch.framesUntilPoll == 0) {
            shouldPoll = true;
            watch.framesUntilPoll = watch.framesBetweenPolls;
        }
        --watch.framesUntilPoll;
    });
    if (!shouldPoll) {
        return;
    }

    w.Query<AssetFile, AssetText>().Each([&](ecs::Entity e, AssetFile& file, AssetText& text) {
        std::error_code ec;
        const auto modified = std::filesystem::last_write_time(file.path, ec);
        if (ec) {
            if (!file.hasReportedMissing) {
                ReportAsset(file.path, text.version == 0 ? "not found, using built-in defaults"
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
        if (!ReadTextFile(file.path, contents, error)) {
            ReportAsset(file.path, error);
            w.Commands().Add<AssetError>(e, AssetError{std::move(error)});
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
