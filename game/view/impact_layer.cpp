#include "view/impact_layer.hpp"

#include <algorithm>
#include <cmath>

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kSparkSeconds = 0.6f;
constexpr f32 kMergeSeconds = 0.4f; // a star this young takes in nearby hits...
constexpr f32 kMergeRadius = 1.6f;  // ...within this many metres
constexpr f32 kPopSeconds = 0.12f;
constexpr f32 kFadeSeconds = 0.2f;
constexpr f32 kHitRadius = 14.0f; // star size in pixels
constexpr f32 kBreakRadius = 20.0f;
constexpr f32 kRise = 26.0f; // pixels the star floats up over its life
constexpr int kSpeedLines = 4;
constexpr f32 kPi = 3.14159265359f;

// Pops past full size, then settles: 0 -> 1.2 -> 1.
f32 pop(f32 age) {
    if (age >= kPopSeconds) {
        return 1.0f;
    }
    const f32 t = age / kPopSeconds;
    return t < 0.7f ? t / 0.7f * 1.2f : 1.2f - (t - 0.7f) / 0.3f * 0.2f;
}

} // namespace

void ImpactLayer::reset(const EffectFeed& feed) {
    count = 0;
    seen = feed.serial;
}

void ImpactLayer::take(const EffectFeed& feed) {
    while (seen < feed.serial) {
        ++seen;
        const Impact& i = feed.items[seen % feed.items.size()];
        if (i.serial != seen) {
            continue; // overwritten before we saw it
        }
        // A scrum makes a hit every few ticks: one star per spot, so the words do not bury
        // the rigs. A hit joins a young star nearby; a break turns a nearby hit star into a
        // break star. Every break still gets a star of its own.
        Spark* nearStar = nullptr; // any young star close by
        Spark* nearHit = nullptr;  // a young hit star close by
        for (u32 n = 0; n < count; ++n) {
            Spark& s = sparks[n];
            if (s.age < kMergeSeconds && lengthSq(s.at - i.at) < kMergeRadius * kMergeRadius) {
                nearStar = nearStar != nullptr ? nearStar : &s;
                nearHit = nearHit != nullptr || s.broke ? nearHit : &s;
            }
        }
        if (!i.broke && nearStar != nullptr) {
            continue;
        }
        if (i.broke && nearHit != nullptr) {
            *nearHit = Spark{i.at, 0.0f, nearHit->seed, i.player, true};
            continue;
        }
        if (count == sparks.size()) {
            std::move(sparks.begin() + 1, sparks.end(), sparks.begin()); // drop the oldest
            --count;
        }
        sparks[count++] = Spark{i.at, 0.0f, i.serial * 2654435761u, i.player, i.broke};
    }
}

void ImpactLayer::render(SDL_Renderer* r, const ArenaCamera& cam, const Theme& theme, f32 frameSeconds) {
    u32 kept = 0;
    for (u32 n = 0; n < count; ++n) {
        Spark s = sparks[n];
        s.age += frameSeconds;
        if (s.age >= kSparkSeconds) {
            continue;
        }
        sparks[kept++] = s;
        const f32 life = s.age / kSparkSeconds;
        const f32 fade = std::clamp((kSparkSeconds - s.age) / kFadeSeconds, 0.0f, 1.0f);
        const f32 radius = (s.broke ? kBreakRadius : kHitRadius) * pop(s.age);
        const Vec2 at = cameraToScreen(cam, s.at) - Vec2{0.0f, kRise * life};
        const Color ink = withAlpha(theme.text, 0.8f * fade);
        for (int k = 0; k < kSpeedLines; ++k) {
            const f32 a = tilt(s.seed + static_cast<u32>(k), 180.0f) + static_cast<f32>(k) * kPi * 0.5f;
            const Vec2 dir{std::cos(a), std::sin(a)};
            drawLine(r, at + dir * (radius * 1.3f), at + dir * (radius * (1.9f + 0.6f * life)), 2.0f, ink);
        }
        const Color fill = s.broke ? theme.hazard : theme.sticky;
        drawStar(r, at, radius, tilt(s.seed, 25.0f), withAlpha(fill, fade), theme);
        // Upright, edged and clear of the speed lines: turned or bare, small words drown in
        // whatever they land on.
        const f32 px = s.broke ? 30.0f : 24.0f;
        drawOutlinedText(r, at + Vec2{radius * 1.1f, -radius * 2.4f - px}, px, withAlpha(theme.text, fade),
                         withAlpha(theme.outline, fade), s.broke ? "啪！" : "喀！");
    }
    count = kept;
}

} // namespace nuts_bolts::game
