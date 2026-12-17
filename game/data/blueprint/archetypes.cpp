#include "blueprint/archetypes.hpp"

#include <nlohmann/json.hpp>

#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

namespace {

bool FindPartType(const std::string& key, PartType& out) {
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        if (key == PART_KEYS[i]) {
            out = static_cast<PartType>(i);
            return true;
        }
    }
    return false;
}

bool ParseRig(const nlohmann::json& j, Archetype& a, std::string& error) {
    if (!j.is_object() || !j.contains("name") || !j["name"].is_string()) {
        error = "every archetype needs a string \"name\"";
        return false;
    }
    a.name = j["name"].get<std::string>();
    a.kind = j.value("kind", std::string("unknown"));
    const auto parts = j.find("parts");
    if (parts == j.end() || !parts->is_array()) {
        error = a.name + ": \"parts\" must be an array";
        return false;
    }
    a.blueprint = Blueprint{};
    u32 index = 0;
    for (const nlohmann::json& p : *parts) {
        const std::string where = a.name + " part " + std::to_string(index);
        PartType type{};
        if (!p.is_object() || !p.contains("type") || !p["type"].is_string() ||
            !FindPartType(p["type"].get<std::string>(), type)) {
            error = where + ": unknown or missing \"type\"";
            return false;
        }
        const int parent = p.value("parent", -1);
        const int socket = p.value("socket", -1);
        if (parent < -1 || parent >= static_cast<int>(index) || socket < 0) {
            error = where + ": \"parent\" must be -1 or an earlier part, \"socket\" must be set";
            return false;
        }
        i32 node = NO_NODE;
        const EditResult r = AddPart(a.blueprint, parent, static_cast<u32>(socket), type, &node);
        if (r != EditResult::Ok) {
            error = where + (r == EditResult::Full ? ": too many parts" : ": socket missing or taken");
            return false;
        }
        if (const auto bind = p.find("bind"); bind != p.end()) {
            if (!bind->is_array() || bind->size() != ACTION_BUTTON_COUNT) {
                error = where + ": \"bind\" must list " + std::to_string(ACTION_BUTTON_COUNT) + " values";
                return false;
            }
            for (u32 k = 0; k < ACTION_BUTTON_COUNT; ++k) {
                const int v = (*bind)[k].is_number_integer() ? (*bind)[k].get<int>() : 9;
                if (v < -1 || v > 1) {
                    error = where + ": bindings are -1, 0 or 1";
                    return false;
                }
                a.blueprint.nodes[static_cast<u32>(node)].bind[k] = static_cast<i8>(v);
            }
        }
        ++index;
    }
    return true;
}

} // namespace

bool ParseArchetypes(const std::string& text, std::vector<Archetype>& out, std::string& error) {
    const nlohmann::json root = nlohmann::json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "not a JSON object";
        return false;
    }
    const auto list = root.find("archetypes");
    if (list == root.end() || !list->is_array()) {
        error = "\"archetypes\" must be an array";
        return false;
    }
    std::vector<Archetype> parsed;
    for (const nlohmann::json& j : *list) {
        Archetype a;
        if (!ParseRig(j, a, error)) {
            return false;
        }
        parsed.push_back(std::move(a));
    }
    out = std::move(parsed);
    return true;
}

std::vector<Archetype> CreateBuiltinArchetypes() {
    static constexpr const char* ARCHETYPES_JSON = R"({"archetypes":[
{"name":"speedster","kind":"speed","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":6,"bind":[1,0,0,0]},
 {"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},{"type":"thruster","parent":-1,"socket":4,"bind":[0,1,0,0]}]},
{"name":"bruiser","kind":"heavy","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"anchor","parent":-1,"socket":2,"bind":[0,0,0,0]},{"type":"arm","parent":-1,"socket":0,"bind":[0,1,-1,0]},
 {"type":"paddle","parent":3,"socket":0,"bind":[0,0,0,1]}]},
{"name":"rocket","kind":"flying","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"thruster","parent":-1,"socket":4,"bind":[0,1,0,0]},{"type":"thruster","parent":-1,"socket":6,"bind":[0,0,1,0]},
 {"type":"balloon","parent":-1,"socket":2,"bind":[0,0,0,1]}]},
{"name":"pogo","kind":"bouncy","parts":[
 {"type":"piston","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"piston","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"wheel","parent":0,"socket":0,"bind":[1,0,0,0]},{"type":"wheel","parent":1,"socket":0,"bind":[1,0,0,0]}]},
{"name":"grabber","kind":"grab","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"arm","parent":-1,"socket":0,"bind":[0,1,-1,0]},{"type":"claw","parent":2,"socket":0,"bind":[0,0,0,1]},
 {"type":"arm","parent":-1,"socket":4,"bind":[0,-1,1,0]},{"type":"claw","parent":4,"socket":0,"bind":[0,0,0,1]}]},
{"name":"blender","kind":"spin","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"spinner","parent":-1,"socket":0,"bind":[0,1,0,0]},{"type":"spinner","parent":-1,"socket":4,"bind":[0,1,0,0]}]},
{"name":"crawler","kind":"crawl","parts":[
 {"type":"arm","parent":-1,"socket":5,"bind":[1,-1,0,0]},{"type":"arm","parent":-1,"socket":7,"bind":[-1,1,0,0]},
 {"type":"arm","parent":-1,"socket":6,"bind":[0,0,1,0]},{"type":"anchor","parent":2,"socket":0,"bind":[0,0,0,0]}]},
{"name":"prankster","kind":"troll","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"glove","parent":-1,"socket":0,"bind":[0,1,0,0]},{"type":"paddle","parent":-1,"socket":4,"bind":[0,0,1,0]},
 {"type":"horn","parent":-1,"socket":2,"bind":[0,0,0,1]}]},
{"name":"magneto","kind":"magnet","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"magnet","parent":-1,"socket":0,"bind":[0,1,0,0]},{"type":"glove","parent":-1,"socket":4,"bind":[0,0,1,0]},
 {"type":"suction","parent":-1,"socket":6,"bind":[0,0,0,1]},{"type":"tape","parent":-1,"socket":2,"bind":[0,0,0,0]}]},
{"name":"core-only","kind":"baseline","parts":[]},
{"name":"one-key","kind":"baseline","parts":[
 {"type":"wheel","parent":-1,"socket":5,"bind":[1,0,0,0]},{"type":"wheel","parent":-1,"socket":7,"bind":[1,0,0,0]},
 {"type":"spinner","parent":-1,"socket":0,"bind":[1,0,0,0]},{"type":"arm","parent":-1,"socket":2,"bind":[1,0,0,0]},
 {"type":"paddle","parent":3,"socket":0,"bind":[1,0,0,0]}]}
]})";
    std::vector<Archetype> out;
    std::string error;
    ParseArchetypes(ARCHETYPES_JSON, out, error);
    return out;
}

} // namespace nuts_bolts::game
