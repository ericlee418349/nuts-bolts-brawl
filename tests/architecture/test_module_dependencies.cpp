#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// Reads the #include lines of engine/ and game/ and checks them against the layers of ADR 0016.
// The CMake targets already hide a higher layer's headers from a lower one; this test also finds
// cycles between the modules of one layer, which compile fine and only hurt later.

namespace {

namespace fs = std::filesystem;

struct Layer {
    std::string_view name;
    std::string_view folder;      // files under it belong to the layer (the longest match wins)
    std::string_view includeRoot; // its headers are included relative to this folder
    std::string_view uses;        // the layers it may include, besides itself
    bool canUseSdl;               // may include SDL
};

constexpr std::array<Layer, 9> kLayers{{
    {"engine", "engine", "engine", "", false},
    {"platform", "engine/platform", "engine", "engine", true},
    {"data", "game/data", "game/data", "engine", false},
    {"simulation", "game/simulation", "game/simulation", "engine data", false},
    {"flow", "game/flow", "game/flow", "engine data simulation", false},
    {"batch", "game/batch", "game", "engine data simulation flow", false},
    {"fx", "game/fx", "game", "engine data simulation flow", false},
    {"view", "game/view", "game", "engine data simulation flow fx", true},
    {"app", "game", "game", "engine platform data simulation flow fx view", true}, // main.cpp too
}};

// The simulation's modules, each built on the ones before it. arena puts them together, so the
// modules before it know the World but no Arena.
constexpr std::array<std::string_view, 7> kSimulationOrder{"level", "rig",   "event",  "replay",
                                                           "bot",   "arena", "sandbox"};

struct Include {
    std::string from; // file, relative to the repository
    std::size_t line;
    std::string target; // as written between the quotes or brackets
    bool isSystem;      // <...>
};

bool isUnder(std::string_view path, std::string_view folder) {
    return path.size() > folder.size() && path.starts_with(folder) && path[folder.size()] == '/';
}

const Layer* findLayer(std::string_view path) {
    const Layer* best = nullptr;
    for (const Layer& l : kLayers) {
        if (isUnder(path, l.folder) && (best == nullptr || l.folder.size() > best->folder.size())) {
            best = &l;
        }
    }
    return best;
}

// The folder under the layer's include root ("rig", "match"), or the layer for a file right in it.
std::string getModule(std::string_view path) {
    const Layer& layer = *findLayer(path);
    const std::string_view inside = path.substr(layer.includeRoot.size() + 1);
    const std::size_t slash = inside.find('/');
    return std::string(slash == std::string_view::npos ? layer.name : inside.substr(0, slash));
}

bool canUse(const Layer& from, const Layer& to) {
    if (from.name == to.name) {
        return true;
    }
    const std::string list = " " + std::string(from.uses) + " ";
    return list.find(" " + std::string(to.name) + " ") != std::string::npos;
}

// The file an include names, or nothing when no layer's root has it.
std::optional<std::string> resolveInclude(const fs::path& root, const std::string& target) {
    for (const Layer& l : kLayers) {
        const std::string path = std::string(l.includeRoot) + "/" + target;
        const Layer* owner = findLayer(path);
        if (owner != nullptr && owner->includeRoot == l.includeRoot && fs::exists(root / path)) {
            return path;
        }
    }
    return std::nullopt;
}

std::vector<Include> readIncludes(const fs::path& root) {
    std::vector<std::string> files;
    for (const char* top : {"engine", "game"}) {
        for (const fs::directory_entry& e : fs::recursive_directory_iterator(root / top)) {
            const std::string ext = e.path().extension().string();
            if (e.is_regular_file() && (ext == ".hpp" || ext == ".cpp" || ext == ".inl")) {
                files.push_back(fs::relative(e.path(), root).generic_string());
            }
        }
    }
    std::sort(files.begin(), files.end());
    std::vector<Include> out;
    for (const std::string& file : files) {
        std::ifstream in(root / file);
        std::string line;
        for (std::size_t n = 1; std::getline(in, line); ++n) {
            constexpr std::string_view kIncludeDirective = "#include ";
            if (!line.starts_with(kIncludeDirective) || line.size() < kIncludeDirective.size() + 2) {
                continue;
            }
            const bool isSystem = line[kIncludeDirective.size()] == '<';
            const std::size_t end = line.find(isSystem ? '>' : '"', kIncludeDirective.size() + 1);
            if (end != std::string::npos) {
                const std::size_t start = kIncludeDirective.size() + 1;
                out.push_back(Include{file, n, line.substr(start, end - start), isSystem});
            }
        }
    }
    return out;
}

std::string formatInclude(const Include& i) {
    return i.from + ":" + std::to_string(i.line) + " includes " + i.target;
}

std::string joinLines(const std::vector<std::string>& lines) {
    std::string all;
    for (const std::string& l : lines) {
        all += "\n  " + l;
    }
    return all;
}

// Every edge of the module graph, with one include that makes it.
using ModuleGraph = std::map<std::string, std::map<std::string, std::string>>;

// Depth-first search; adds the include behind every edge that closes a cycle.
void findCycles(const ModuleGraph& graph, const std::string& at, std::vector<std::string>& path,
                std::set<std::string>& done, std::vector<std::string>& found) {
    path.push_back(at);
    if (const auto edges = graph.find(at); edges != graph.end()) {
        for (const auto& [to, example] : edges->second) {
            const auto start = std::find(path.begin(), path.end(), to);
            if (start != path.end()) {
                std::string cycle;
                for (auto m = start; m != path.end(); ++m) {
                    cycle += *m + " -> ";
                }
                found.push_back(cycle + to + " (" + example + ")");
            } else if (!done.contains(to)) {
                findCycles(graph, to, path, done, found);
            }
        }
    }
    path.pop_back();
    done.insert(at);
}

const std::vector<Include>& getAllIncludes() {
    static const std::vector<Include> kAllEntries = readIncludes(NUTS_BOLTS_TEST_SOURCE_DIR);
    return kAllEntries;
}

} // namespace

TEST_CASE("architecture: includes only go down the layers", "[architecture]") {
    const fs::path root = NUTS_BOLTS_TEST_SOURCE_DIR;
    REQUIRE(getAllIncludes().size() > 500); // the scan found the sources
    std::vector<std::string> wrong;
    for (const Include& i : getAllIncludes()) {
        if (i.isSystem) {
            continue;
        }
        const std::optional<std::string> to = resolveInclude(root, i.target);
        if (!to.has_value()) {
            wrong.push_back(formatInclude(i) + ": not a path from a layer's include root");
            continue;
        }
        const Layer& from = *findLayer(i.from);
        const Layer& used = *findLayer(*to);
        if (!canUse(from, used)) {
            wrong.push_back(formatInclude(i) + ": " + std::string(from.name) + " must not use " +
                            std::string(used.name));
        }
    }
    INFO(joinLines(wrong));
    REQUIRE(wrong.empty());
}

TEST_CASE("architecture: modules have no cycles", "[architecture]") {
    const fs::path root = NUTS_BOLTS_TEST_SOURCE_DIR;
    ModuleGraph graph;
    for (const Include& i : getAllIncludes()) {
        const std::optional<std::string> to = i.isSystem ? std::nullopt : resolveInclude(root, i.target);
        if (to.has_value() && getModule(i.from) != getModule(*to)) {
            graph[getModule(i.from)].try_emplace(getModule(*to), formatInclude(i));
        }
    }
    std::vector<std::string> cycles;
    std::vector<std::string> path;
    std::set<std::string> done;
    for (const auto& [name, edges] : graph) {
        if (!done.contains(name)) {
            findCycles(graph, name, path, done, cycles);
        }
    }
    INFO(joinLines(cycles));
    REQUIRE(cycles.empty());
}

TEST_CASE("architecture: simulation modules only use the ones before them", "[architecture]") {
    const fs::path root = NUTS_BOLTS_TEST_SOURCE_DIR;
    const auto rankOf = [](const std::string& module) {
        return std::find(kSimulationOrder.begin(), kSimulationOrder.end(), module) - kSimulationOrder.begin();
    };
    std::vector<std::string> wrong;
    for (const Include& i : getAllIncludes()) {
        if (findLayer(i.from)->name != "simulation") {
            continue;
        }
        INFO(getModule(i.from) << " belongs in kSimulationOrder");
        REQUIRE(rankOf(getModule(i.from)) < static_cast<std::ptrdiff_t>(kSimulationOrder.size()));
        const std::optional<std::string> to = i.isSystem ? std::nullopt : resolveInclude(root, i.target);
        if (to.has_value() && findLayer(*to)->name == "simulation" &&
            rankOf(getModule(*to)) > rankOf(getModule(i.from))) {
            wrong.push_back(formatInclude(i));
        }
    }
    INFO(joinLines(wrong));
    REQUIRE(wrong.empty());
}

TEST_CASE("architecture: only the platform, the view and the program know SDL", "[architecture]") {
    std::vector<std::string> wrong;
    for (const Include& i : getAllIncludes()) {
        if (i.isSystem && i.target.starts_with("SDL3/") && !findLayer(i.from)->canUseSdl) {
            wrong.push_back(formatInclude(i));
        }
    }
    INFO(joinLines(wrong));
    REQUIRE(wrong.empty());
}
