#pragma once

#include <string>
#include <vector>

#include "Blueprint/Blueprint.hpp"

namespace nuts_bolts::game {

// Hand-made representative rigs for the batch simulator (spec 3.3): one per play style
// plus two baselines (no parts at all; everything on one key).
struct Archetype {
    std::string name;
    std::string kind;
    Blueprint blueprint;
};

inline constexpr const char* ARCHETYPES_FILE = "archetypes.json";

// Reads {"archetypes":[{"name","kind","parts":[{"type","parent","socket","bind"}]}]}. parent
// is the index of an earlier part of the same rig, or -1 for the core. Errors name the rig
// and the part.
bool ParseArchetypes(const std::string& text, std::vector<Archetype>& out, std::string& error);

// The contents of assets/archetypes.json, compiled in (used when the file cannot be read).
std::vector<Archetype> CreateBuiltinArchetypes();

} // namespace nuts_bolts::game
