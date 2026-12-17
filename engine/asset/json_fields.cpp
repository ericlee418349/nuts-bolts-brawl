#include "asset/json_fields.hpp"

namespace nuts_bolts::asset {

namespace {

int ParseHexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

std::string FormatFieldName(const std::string& where, const char* key) {
    return where.empty() ? std::string(key) : where + "." + key;
}

} // namespace

bool ParseHexColor(const std::string& s, Color& out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') {
        return false;
    }
    f32 channels[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    for (std::size_t i = 0; i * 2 + 1 < s.size(); ++i) {
        const int hi = ParseHexDigit(s[1 + i * 2]);
        const int lo = ParseHexDigit(s[2 + i * 2]);
        if (hi < 0 || lo < 0) {
            return false;
        }
        channels[i] = static_cast<f32>(hi * 16 + lo) / 255.0f;
    }
    out = Color{channels[0], channels[1], channels[2], channels[3]};
    return true;
}

bool ReadNumber(const nlohmann::json& obj, const char* key, f32& value, std::string& error,
                const std::string& where) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return true;
    }
    if (!it->is_number()) {
        error = FormatFieldName(where, key) + " must be a number";
        return false;
    }
    value = it->get<f32>();
    return true;
}

bool ReadColor(const nlohmann::json& obj, const char* key, Color& value, std::string& error,
               const std::string& where) {
    const auto it = obj.find(key);
    if (it == obj.end()) {
        return true;
    }
    if (!it->is_string() || !ParseHexColor(it->get<std::string>(), value)) {
        error = FormatFieldName(where, key) + " must be a colour like \"#ff8c42\"";
        return false;
    }
    return true;
}

bool ParseObject(const std::string& text, nlohmann::json& out, std::string& error) {
    out = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false, /*ignore_comments=*/true);
    if (out.is_discarded()) {
        error = "not valid JSON";
        return false;
    }
    if (!out.is_object()) {
        error = "the top level must be an object";
        return false;
    }
    return true;
}

} // namespace nuts_bolts::asset
