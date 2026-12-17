#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Core/Color.hpp"
#include "Core/Math.hpp"
#include "Core/Types.hpp"

namespace nuts_bolts::game {

enum class TextAlign : u8 { Left, Center, Right };
inline constexpr f32 TEXT_LINE_SPACING = 1.25f; // line advance as a multiple of the font size

// A TrueType font drawn through one glyph atlas texture. Glyphs are rasterised the first
// time a code point is drawn at a size; sizes are rounded to a few steps so the atlas does
// not fill with near-duplicates, and when it does fill it starts over.
class Font {
public:
    // Reads a .ttf file; nullptr (with an SDL_Log line) if it cannot be used.
    static std::unique_ptr<Font> Load(SDL_Renderer* renderer, const char* path);

    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    // Width in pixels of the widest line of text at a line height of px.
    f32 MeasureWidth(std::string_view text, f32 px);
    // Draws text whose first line's top sits at anchor; align places the lines left of,
    // around or right of anchor.x. The block is turned by angle radians about anchor.
    void Draw(SDL_Renderer* r, Vec2 anchor, f32 px, Color color, std::string_view text, TextAlign align,
              f32 angle);

    // Running totals, for the window loop's slow-frame log: a new glyph is rasterized and
    // uploaded to the atlas texture; a reset throws the whole atlas away.
    struct FontStats {
        u64 glyphsMade = 0;
        u64 atlasResets = 0;
    };
    const FontStats& Stats() const { return _stats; }

private:
    struct Glyph {
        f32 u0, v0, u1, v1;  // atlas texture coordinates
        f32 left, top, w, h; // bitmap box relative to the pen on the baseline, in atlas pixels
        f32 advance;         // in atlas pixels
    };
    struct Impl;

    explicit Font(std::unique_ptr<Impl> impl);
    const Glyph& GetGlyph(char32_t cp, u32 size);
    f32 MeasureLineWidth(std::string_view line, u32 size);

    std::unique_ptr<Impl> _impl;
    std::unordered_map<u64, Glyph> _glyphs;
    FontStats _stats;
    std::vector<SDL_Vertex> _vertices;
    std::vector<int> _indices;
};

// Font size actually rasterised for a requested line height in pixels.
u32 GetFontSizeStep(f32 px);

} // namespace nuts_bolts::game
