#include "view/impact_layer.hpp"

#include <algorithm>
#include <cmath>

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 SPARK_SECONDS = 0.6f;
constexpr f32 MERGE_SECONDS = 0.4f; // a star this young takes in nearby hits...
constexpr f32 MERGE_RADIUS = 1.6f;  // ...within this many metres
constexpr f32 POP_SECONDS = 0.12f;
constexpr f32 FADE_SECONDS = 0.2f;
constexpr f32 HIT_RADIUS = 14.0f; // star size in pixels
constexpr f32 BREAK_RADIUS = 20.0f;
constexpr f32 STAR_RISE = 26.0f; // pixels the star floats up over its life
constexpr int SPEED_LINES = 4;
constexpr f32 PI = 3.14159265359f;

// Pops past full size, then settles: 0 -> 1.2 -> 1.
f32 ComputePopScale(f32 ageSeconds) {
    if (ageSeconds >= POP_SECONDS) {
        return 1.0f;
    }
    const f32 t = ageSeconds / POP_SECONDS;
    return t < 0.7f ? t / 0.7f * 1.2f : 1.2f - (t - 0.7f) / 0.3f * 0.2f;
}

} // namespace

void ImpactLayer::Reset(const EffectFeed& feed) {
    count = 0;
    seenSerial = feed.serial;
}

void ImpactLayer::TakeImpacts(const EffectFeed& feed) {
    while (seenSerial < feed.serial) {
        ++seenSerial;
        const Impact& i = feed.items[seenSerial % feed.items.size()];
        if (i.serial != seenSerial) {
            continue; // overwritten before we saw it
        }
        // A scrum makes a hit every few ticks: one star per spot, so the words do not bury
        // the rigs. A hit joins a young star nearby; a break turns a nearby hit star into a
        // break star. Every break still gets a star of its own.
        ImpactSpark* nearStar = nullptr; // any young star close by
        ImpactSpark* nearHit = nullptr;  // a young hit star close by
        for (u32 n = 0; n < count; ++n) {
            ImpactSpark& s = sparks[n];
            if (s.ageSeconds < MERGE_SECONDS &&
                LengthSq(s.position - i.position) < MERGE_RADIUS * MERGE_RADIUS) {
                nearStar = nearStar != nullptr ? nearStar : &s;
                nearHit = nearHit != nullptr || s.isBreak ? nearHit : &s;
            }
        }
        if (!i.isBreak && nearStar != nullptr) {
            continue;
        }
        if (i.isBreak && nearHit != nullptr) {
            *nearHit = ImpactSpark{i.position, 0.0f, nearHit->seed, i.player, true};
            continue;
        }
        if (count == sparks.size()) {
            std::move(sparks.begin() + 1, sparks.end(), sparks.begin()); // drop the oldest
            --count;
        }
        sparks[count++] = ImpactSpark{i.position, 0.0f, i.serial * 2654435761u, i.player, i.isBreak};
    }
}

void ImpactLayer::Render(SDL_Renderer* r, const ArenaCamera& cam, const Theme& theme, f32 frameSeconds) {
    u32 kept = 0;
    for (u32 n = 0; n < count; ++n) {
        ImpactSpark s = sparks[n];
        s.ageSeconds += frameSeconds;
        if (s.ageSeconds >= SPARK_SECONDS) {
            continue;
        }
        sparks[kept++] = s;
        const f32 life = s.ageSeconds / SPARK_SECONDS;
        const f32 fade = std::clamp((SPARK_SECONDS - s.ageSeconds) / FADE_SECONDS, 0.0f, 1.0f);
        const f32 radius = (s.isBreak ? BREAK_RADIUS : HIT_RADIUS) * ComputePopScale(s.ageSeconds);
        const Vec2 position = WorldToScreen(cam, s.position) - Vec2{0.0f, STAR_RISE * life};
        const Color ink = WithAlpha(theme.text, 0.8f * fade);
        for (int k = 0; k < SPEED_LINES; ++k) {
            const f32 a = GetTilt(s.seed + static_cast<u32>(k), 180.0f) + static_cast<f32>(k) * PI * 0.5f;
            const Vec2 dir{std::cos(a), std::sin(a)};
            DrawLine(r, position + dir * (radius * 1.3f), position + dir * (radius * (1.9f + 0.6f * life)),
                     2.0f, ink);
        }
        const Color fill = s.isBreak ? theme.hazard : theme.sticky;
        DrawStar(r, position, radius, GetTilt(s.seed, 25.0f), WithAlpha(fill, fade), theme);
        // Upright, edged and clear of the speed lines: turned or bare, small words drown in
        // whatever they land on.
        const f32 px = s.isBreak ? 30.0f : 24.0f;
        DrawOutlinedText(r, position + Vec2{radius * 1.1f, -radius * 2.4f - px}, px,
                         WithAlpha(theme.text, fade), WithAlpha(theme.outline, fade),
                         s.isBreak ? "啪！" : "喀！");
    }
    count = kept;
}

} // namespace nuts_bolts::game
