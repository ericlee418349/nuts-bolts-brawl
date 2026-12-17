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

constexpr std::array<Layer, 9> LAYERS{{
    {"engine", "engine", "engine", "", false},
    {"platform", "engine/Platform", "engine", "engine", true},
    {"data", "game/Data", "game/Data", "engine", false},
    {"simulation", "game/Simulation", "game/Simulation", "engine data", false},
    {"flow", "game/Flow", "game/Flow", "engine data simulation", false},
    {"batch", "game/Batch", "game", "engine data simulation flow", false},
    {"fx", "game/Fx", "game", "engine data simulation flow", false},
    {"view", "game/View", "game", "engine data simulation flow fx", true},
    {"app", "game", "game", "engine platform data simulation flow fx view", true}, // main.cpp too
}};

// The simulation's modules, each built on the ones before it. Arena puts them together, so the
// modules before it know the World but no Arena.
constexpr std::array<std::string_view, 7> SIMULATION_ORDER{"Level", "Rig",   "Contest", "Replay",
                                                           "Bot",   "Arena", "Sandbox"};

struct Include {
    std::string from; // file, relative to the repository
    std::size_t line;
    std::string target; // as written between the quotes or brackets
    bool isSystem;      // <...>
};

bool IsUnder(std::string_view path, std::string_view folder) {
    return path.size() > folder.size() && path.starts_with(folder) && path[folder.size()] == '/';
}

const Layer* FindLayer(std::string_view path) {
    const Layer* best = nullptr;
    for (const Layer& l : LAYERS) {
        if (IsUnder(path, l.folder) && (best == nullptr || l.folder.size() > best->folder.size())) {
            best = &l;
        }
    }
    return best;
}

// The folder under the layer's include root ("Rig", "Match"), or the layer for a file right in it.
std::string GetModule(std::string_view path) {
    const Layer& layer = *FindLayer(path);
    const std::string_view inside = path.substr(layer.includeRoot.size() + 1);
    const std::size_t slash = inside.find('/');
    return std::string(slash == std::string_view::npos ? layer.name : inside.substr(0, slash));
}

bool CanUse(const Layer& from, const Layer& to) {
    if (from.name == to.name) {
        return true;
    }
    const std::string list = " " + std::string(from.uses) + " ";
    return list.find(" " + std::string(to.name) + " ") != std::string::npos;
}

// The file an include names, or nothing when no layer's root has it.
std::optional<std::string> ResolveInclude(const fs::path& root, const std::string& target) {
    for (const Layer& l : LAYERS) {
        const std::string path = std::string(l.includeRoot) + "/" + target;
        const Layer* owner = FindLayer(path);
        if (owner != nullptr && owner->includeRoot == l.includeRoot && fs::exists(root / path)) {
            return path;
        }
    }
    return std::nullopt;
}

std::vector<Include> ReadIncludes(const fs::path& root) {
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
            constexpr std::string_view INCLUDE_DIRECTIVE = "#include ";
            if (!line.starts_with(INCLUDE_DIRECTIVE) || line.size() < INCLUDE_DIRECTIVE.size() + 2) {
                continue;
            }
            const bool isSystem = line[INCLUDE_DIRECTIVE.size()] == '<';
            const std::size_t end = line.find(isSystem ? '>' : '"', INCLUDE_DIRECTIVE.size() + 1);
            if (end != std::string::npos) {
                const std::size_t start = INCLUDE_DIRECTIVE.size() + 1;
                out.push_back(Include{file, n, line.substr(start, end - start), isSystem});
            }
        }
    }
    return out;
}

std::string FormatInclude(const Include& i) {
    return i.from + ":" + std::to_string(i.line) + " includes " + i.target;
}

std::string JoinLines(const std::vector<std::string>& lines) {
    std::string all;
    for (const std::string& l : lines) {
        all += "\n  " + l;
    }
    return all;
}

// Every edge of the module graph, with one include that makes it.
using ModuleGraph = std::map<std::string, std::map<std::string, std::string>>;

// Depth-first search; adds the include behind every edge that closes a cycle.
void FindCycles(const ModuleGraph& graph, const std::string& at, std::vector<std::string>& path,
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
                FindCycles(graph, to, path, done, found);
            }
        }
    }
    path.pop_back();
    done.insert(at);
}

const std::vector<Include>& GetAllIncludes() {
    static const std::vector<Include> ALL_ENTRIES = ReadIncludes(NUTS_BOLTS_TEST_SOURCE_DIR);
    return ALL_ENTRIES;
}

} // namespace

TEST_CASE("architecture: includes only go down the layers", "[architecture]") {
    const fs::path root = NUTS_BOLTS_TEST_SOURCE_DIR;
    REQUIRE(GetAllIncludes().size() > 500); // the scan found the sources
    std::vector<std::string> wrong;
    for (const Include& i : GetAllIncludes()) {
        if (i.isSystem) {
            continue;
        }
        const std::optional<std::string> to = ResolveInclude(root, i.target);
        if (!to.has_value()) {
            wrong.push_back(FormatInclude(i) + ": not a path from a layer's include root");
            continue;
        }
        const Layer& from = *FindLayer(i.from);
        const Layer& used = *FindLayer(*to);
        if (!CanUse(from, used)) {
            wrong.push_back(FormatInclude(i) + ": " + std::string(from.name) + " must not use " +
                            std::string(used.name));
        }
    }
    INFO(JoinLines(wrong));
    REQUIRE(wrong.empty());
}

TEST_CASE("architecture: modules have no cycles", "[architecture]") {
    const fs::path root = NUTS_BOLTS_TEST_SOURCE_DIR;
    ModuleGraph graph;
    for (const Include& i : GetAllIncludes()) {
        const std::optional<std::string> to = i.isSystem ? std::nullopt : ResolveInclude(root, i.target);
        if (to.has_value() && GetModule(i.from) != GetModule(*to)) {
            graph[GetModule(i.from)].try_emplace(GetModule(*to), FormatInclude(i));
        }
    }
    std::vector<std::string> cycles;
    std::vector<std::string> path;
    std::set<std::string> done;
    for (const auto& [name, edges] : graph) {
        if (!done.contains(name)) {
            FindCycles(graph, name, path, done, cycles);
        }
    }
    INFO(JoinLines(cycles));
    REQUIRE(cycles.empty());
}

TEST_CASE("architecture: simulation modules only use the ones before them", "[architecture]") {
    const fs::path root = NUTS_BOLTS_TEST_SOURCE_DIR;
    const auto rankOf = [](const std::string& module) {
        return std::find(SIMULATION_ORDER.begin(), SIMULATION_ORDER.end(), module) - SIMULATION_ORDER.begin();
    };
    std::vector<std::string> wrong;
    for (const Include& i : GetAllIncludes()) {
        if (FindLayer(i.from)->name != "simulation") {
            continue;
        }
        INFO(GetModule(i.from) << " belongs in SIMULATION_ORDER");
        REQUIRE(rankOf(GetModule(i.from)) < static_cast<std::ptrdiff_t>(SIMULATION_ORDER.size()));
        const std::optional<std::string> to = i.isSystem ? std::nullopt : ResolveInclude(root, i.target);
        if (to.has_value() && FindLayer(*to)->name == "simulation" &&
            rankOf(GetModule(*to)) > rankOf(GetModule(i.from))) {
            wrong.push_back(FormatInclude(i));
        }
    }
    INFO(JoinLines(wrong));
    REQUIRE(wrong.empty());
}

TEST_CASE("architecture: only the platform, the view and the program know SDL", "[architecture]") {
    std::vector<std::string> wrong;
    for (const Include& i : GetAllIncludes()) {
        if (i.isSystem && i.target.starts_with("SDL3/") && !FindLayer(i.from)->canUseSdl) {
            wrong.push_back(FormatInclude(i));
        }
    }
    INFO(JoinLines(wrong));
    REQUIRE(wrong.empty());
}
