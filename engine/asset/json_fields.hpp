#pragma once

#include <nlohmann/json.hpp>

#include <string>

#include "core/color.hpp"
#include "core/types.hpp"

namespace prosthetic::asset {

// Helpers for typed parse functions. Each reads one optional field: a missing field keeps the
// current value (so data files only list what they change), a field of the wrong type sets
// error and returns false. Paths in messages use dots, e.g. "players.radius".

// Parses "#rrggbb" or "#rrggbbaa". Returns false on any other form.
bool parseHexColor(const std::string& s, Color& out);

bool readNumber(const nlohmann::json& obj, const char* key, f32& value, std::string& error,
                const std::string& where = {});
bool readColor(const nlohmann::json& obj, const char* key, Color& value, std::string& error,
               const std::string& where = {});

// Parses text as a JSON object. Returns false with a message if it is not valid JSON or not an object.
bool parseObject(const std::string& text, nlohmann::json& out, std::string& error);

} // namespace prosthetic::asset
