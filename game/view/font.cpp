#include "view/font.hpp"

#include <stb_truetype.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "view/utf8.hpp"

namespace nuts_bolts::game {

namespace {

constexpr int ATLAS_SIZE = 2048;
constexpr int PADDING = 1; // transparent pixels between glyphs, so linear filtering stays clean
constexpr int BYTES_PER_PIXEL = 4;
constexpr u32 MIN_SIZE = 8;
constexpr u32 MAX_SIZE = 192;
constexpr u32 FINE_STEP_LIMIT = 32; // sizes up to here step by 2 px, larger ones by 8 px

u64 MakeGlyphKey(char32_t cp, u32 size) {
    return (static_cast<u64>(size) << 32u) | static_cast<u64>(cp);
}

Vec2 RotateVec(Vec2 v, f32 c, f32 s) {
    return Vec2{v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace

u32 GetFontSizeStep(f32 px) {
    const f32 clamped = std::clamp(px, static_cast<f32>(MIN_SIZE), static_cast<f32>(MAX_SIZE));
    const u32 wanted = static_cast<u32>(std::lround(clamped));
    if (wanted <= FINE_STEP_LIMIT) {
        return (wanted + 1u) / 2u * 2u;
    }
    return (wanted + 7u) / 8u * 8u;
}

struct Font::Impl {
    std::vector<unsigned char> data; // the .ttf file; stbtt reads it in place
    stbtt_fontinfo info{};
    SDL_Texture* atlas = nullptr;
    f32 ascent = 0.0f; // font units above the baseline
    int penX = PADDING;
    int penY = PADDING;
    int rowHeight = 0;
    std::vector<unsigned char> coverage; // scratch: one glyph's 8-bit bitmap
    std::vector<unsigned char> rgba;     // scratch: the same as white pixels with that alpha
};

namespace {

void ClearAtlas(SDL_Texture* atlas) {
    const std::vector<unsigned char> zeros(
        static_cast<std::size_t>(ATLAS_SIZE) * ATLAS_SIZE * BYTES_PER_PIXEL, 0);
    SDL_UpdateTexture(atlas, nullptr, zeros.data(), ATLAS_SIZE * BYTES_PER_PIXEL);
}

} // namespace

std::unique_ptr<Font> Font::Load(SDL_Renderer* renderer, const char* path) {
    std::size_t size = 0;
    void* bytes = SDL_LoadFile(path, &size);
    if (bytes == nullptr) {
        SDL_Log("Font: cannot read %s: %s", path, SDL_GetError());
        return nullptr;
    }
    auto impl = std::make_unique<Impl>();
    const auto* first = static_cast<const unsigned char*>(bytes);
    impl->data.assign(first, first + size);
    SDL_free(bytes);
    const int offset = stbtt_GetFontOffsetForIndex(impl->data.data(), 0);
    if (offset < 0 || stbtt_InitFont(&impl->info, impl->data.data(), offset) == 0) {
        SDL_Log("Font: %s is not a TrueType font", path);
        return nullptr;
    }
    impl->atlas =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, ATLAS_SIZE, ATLAS_SIZE);
    if (impl->atlas == nullptr) {
        SDL_Log("Font: cannot create the glyph atlas: %s", SDL_GetError());
        return nullptr;
    }
    SDL_SetTextureBlendMode(impl->atlas, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(impl->atlas, SDL_SCALEMODE_LINEAR);
    ClearAtlas(impl->atlas);
    int ascent = 0;
    int descent = 0;
    int lineGap = 0;
    stbtt_GetFontVMetrics(&impl->info, &ascent, &descent, &lineGap);
    impl->ascent = static_cast<f32>(ascent);
    return std::unique_ptr<Font>(new Font(std::move(impl)));
}

Font::Font(std::unique_ptr<Impl> impl) : _impl(std::move(impl)) {
    _vertices.reserve(1024);
    _indices.reserve(1536);
}

Font::~Font() {
    if (_impl != nullptr && _impl->atlas != nullptr) {
        SDL_DestroyTexture(_impl->atlas);
    }
}

const Font::Glyph& Font::GetGlyph(char32_t cp, u32 size) {
    const u64 key = MakeGlyphKey(cp, size);
    if (const auto found = _glyphs.find(key); found != _glyphs.end()) {
        return found->second;
    }
    Impl& f = *_impl;
    const f32 scale = stbtt_ScaleForPixelHeight(&f.info, static_cast<f32>(size));
    const int codepoint = static_cast<int>(cp);
    int advance = 0;
    int bearing = 0;
    stbtt_GetCodepointHMetrics(&f.info, codepoint, &advance, &bearing);
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    stbtt_GetCodepointBitmapBox(&f.info, codepoint, scale, scale, &x0, &y0, &x1, &y1);
    const int w = x1 - x0;
    const int h = y1 - y0;
    Glyph g{0.0f,
            0.0f,
            0.0f,
            0.0f,
            static_cast<f32>(x0),
            static_cast<f32>(y0),
            static_cast<f32>(w),
            static_cast<f32>(h),
            static_cast<f32>(advance) * scale};
    if (w > 0 && h > 0) {
        if (f.penX + w + PADDING > ATLAS_SIZE) {
            f.penX = PADDING;
            f.penY += f.rowHeight + PADDING;
            f.rowHeight = 0;
        }
        if (f.penY + h + PADDING > ATLAS_SIZE) {
            // Full: start over. Glyphs already queued this frame may show the wrong pixels once.
            _glyphs.clear();
            ClearAtlas(f.atlas);
            ++_stats.atlasResets;
            f.penX = PADDING;
            f.penY = PADDING;
            f.rowHeight = 0;
        }
        const std::size_t pixels = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
        f.coverage.resize(pixels);
        stbtt_MakeCodepointBitmap(&f.info, f.coverage.data(), w, h, w, scale, scale, codepoint);
        f.rgba.resize(pixels * BYTES_PER_PIXEL);
        for (std::size_t i = 0; i < pixels; ++i) {
            f.rgba[i * BYTES_PER_PIXEL + 0] = 255;
            f.rgba[i * BYTES_PER_PIXEL + 1] = 255;
            f.rgba[i * BYTES_PER_PIXEL + 2] = 255;
            f.rgba[i * BYTES_PER_PIXEL + 3] = f.coverage[i];
        }
        const SDL_Rect rect{f.penX, f.penY, w, h};
        SDL_UpdateTexture(f.atlas, &rect, f.rgba.data(), w * BYTES_PER_PIXEL);
        ++_stats.glyphsMade;
        constexpr f32 INVERSE_ATLAS_SIZE = 1.0f / static_cast<f32>(ATLAS_SIZE);
        g.u0 = static_cast<f32>(f.penX) * INVERSE_ATLAS_SIZE;
        g.v0 = static_cast<f32>(f.penY) * INVERSE_ATLAS_SIZE;
        g.u1 = static_cast<f32>(f.penX + w) * INVERSE_ATLAS_SIZE;
        g.v1 = static_cast<f32>(f.penY + h) * INVERSE_ATLAS_SIZE;
        f.penX += w + PADDING;
        f.rowHeight = std::max(f.rowHeight, h);
    }
    return _glyphs.emplace(key, g).first->second;
}

f32 Font::MeasureLineWidth(std::string_view line, u32 size) {
    f32 width = 0.0f;
    while (!line.empty()) {
        width += GetGlyph(ReadNextCodepoint(line), size).advance;
    }
    return width;
}

f32 Font::MeasureWidth(std::string_view text, f32 px) {
    const u32 size = GetFontSizeStep(px);
    const f32 k = px / static_cast<f32>(size);
    f32 widest = 0.0f;
    while (true) {
        const std::size_t end = text.find('\n');
        widest = std::max(widest, MeasureLineWidth(text.substr(0, end), size) * k);
        if (end == std::string_view::npos) {
            return widest;
        }
        text.remove_prefix(end + 1);
    }
}

void Font::Draw(SDL_Renderer* r, Vec2 anchor, f32 px, Color color, std::string_view text, TextAlign align,
                f32 angle) {
    if (text.empty() || px <= 0.0f) {
        return;
    }
    const u32 size = GetFontSizeStep(px);
    const f32 k = px / static_cast<f32>(size);
    const f32 baseline = _impl->ascent * stbtt_ScaleForPixelHeight(&_impl->info, static_cast<f32>(size));
    const f32 c = std::cos(angle);
    const f32 s = std::sin(angle);
    const SDL_FColor tint{color.r, color.g, color.b, color.a};
    _vertices.clear();
    _indices.clear();
    f32 lineTop = 0.0f;
    while (true) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        const f32 w = MeasureLineWidth(line, size) * k;
        f32 pen = align == TextAlign::Left ? 0.0f : (align == TextAlign::Center ? -0.5f * w : -w);
        while (!line.empty()) {
            const Glyph g = GetGlyph(ReadNextCodepoint(line), size);
            if (g.w > 0.0f) {
                const f32 x0 = pen + g.left * k;
                const f32 y0 = lineTop + (baseline + g.top) * k;
                const f32 x1 = x0 + g.w * k;
                const f32 y1 = y0 + g.h * k;
                const int base = static_cast<int>(_vertices.size());
                const std::array<Vec2, 4> corners{Vec2{x0, y0}, Vec2{x1, y0}, Vec2{x1, y1}, Vec2{x0, y1}};
                const std::array<SDL_FPoint, 4> uvs{SDL_FPoint{g.u0, g.v0}, SDL_FPoint{g.u1, g.v0},
                                                    SDL_FPoint{g.u1, g.v1}, SDL_FPoint{g.u0, g.v1}};
                for (std::size_t i = 0; i < corners.size(); ++i) {
                    const Vec2 p = anchor + RotateVec(corners[i], c, s);
                    _vertices.push_back(SDL_Vertex{SDL_FPoint{p.x, p.y}, tint, uvs[i]});
                }
                for (const int i : {0, 1, 2, 0, 2, 3}) {
                    _indices.push_back(base + i);
                }
            }
            pen += g.advance * k;
        }
        if (end == std::string_view::npos) {
            break;
        }
        text.remove_prefix(end + 1);
        lineTop += px * TEXT_LINE_SPACING;
    }
    if (!_indices.empty()) {
        SDL_RenderGeometry(r, _impl->atlas, _vertices.data(), static_cast<int>(_vertices.size()),
                           _indices.data(), static_cast<int>(_indices.size()));
    }
}

} // namespace nuts_bolts::game
