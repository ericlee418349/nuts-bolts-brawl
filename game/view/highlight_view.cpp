#include "view/highlight_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "ecs/singleton.hpp"
#include "rig/rig_components.hpp"
#include "view/arena_view.hpp"
#include "view/draw2d.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kHoldSeconds = 0.7f; // pause on the last frame before looping
constexpr std::array<const char*, kVoteCategories> kCategoryNames{"FUNNIEST", "COOLEST", "SADDEST"};
constexpr std::array<const char*, kVoteCategories> kCategoryShort{"FUN", "COOL", "SAD"};

void fillRect(SDL_Renderer* r, SDL_FRect rect, Color c) {
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &rect);
}

void strokeRect(SDL_Renderer* r, SDL_FRect rect, f32 width, Color c) {
    fillRect(r, SDL_FRect{rect.x, rect.y, rect.w, width}, c);
    fillRect(r, SDL_FRect{rect.x, rect.y + rect.h - width, rect.w, width}, c);
    fillRect(r, SDL_FRect{rect.x, rect.y, width, rect.h}, c);
    fillRect(r, SDL_FRect{rect.x + rect.w - width, rect.y, width, rect.h}, c);
}

BodyVisual lookOf(const BodySample& s) {
    return BodyVisual{s.kind, s.type, s.player, s.active, s.stress, s.round};
}

// Camera that shows where the protagonist's core went during the clip (or the whole
// moment when it never appears).
ArenaCamera clipCamera(const SnapshotRing& ring, const Clip& clip, SDL_FRect pane) {
    Vec2 lo{1e9f, 1e9f};
    Vec2 hi{-1e9f, -1e9f};
    const auto grow = [&](Vec2 p) {
        lo = Vec2{std::min(lo.x, p.x), std::min(lo.y, p.y)};
        hi = Vec2{std::max(hi.x, p.x), std::max(hi.y, p.y)};
    };
    for (u64 k = clip.firstFrame; k <= clip.lastFrame; ++k) {
        for (const BodySample& s : samplesAt(ring, k)) {
            if (s.kind == VisualKind::Core && (s.player == clip.player || s.player == clip.other)) {
                grow(s.pose.position);
            }
        }
    }
    if (lo.x > hi.x) {
        for (const BodySample& s : samplesAt(ring, (clip.firstFrame + clip.lastFrame) / 2)) {
            if (s.kind == VisualKind::Core) {
                grow(s.pose.position);
            }
        }
    }
    if (lo.x > hi.x) {
        lo = Vec2{-10.0f, -2.0f};
        hi = Vec2{10.0f, 8.0f};
    }
    lo = lo - Vec2{4.0f, 3.0f};
    hi = hi + Vec2{4.0f, 4.0f};
    const f32 ppu = std::clamp(std::min(pane.w / (hi.x - lo.x), pane.h / (hi.y - lo.y)), 9.0f, 34.0f);
    return ArenaCamera{pane, (lo + hi) * 0.5f, ppu, ecs::Entity{}, Vec2{}, 1.0f};
}

// The same body in the next frame: usually at the same index, else found by its shape set.
const BodySample* matchIn(std::span<const BodySample> next, std::size_t index, const BodySample& s) {
    if (index < next.size() && next[index].set == s.set && next[index].kind == s.kind) {
        return &next[index];
    }
    for (const BodySample& n : next) {
        if (n.set == s.set && n.kind == s.kind) {
            return &n;
        }
    }
    return nullptr;
}

void drawChip(SDL_Renderer* r, Vec2 at, u32 voter, bool cast, const Theme& theme) {
    const Color c = theme.players[voter % theme.players.size()];
    const SDL_FRect box{at.x, at.y, 34.0f, 20.0f};
    fillRect(r, box, cast ? c : Color{0.0f, 0.0f, 0.0f, 0.7f});
    strokeRect(r, box, 2.0f, c);
    char label[4];
    std::snprintf(label, sizeof label, "P%u", voter + 1u);
    drawText(r, Vec2{at.x + 9.0f, at.y + 6.0f}, 1.0f, cast ? theme.background : c, label);
}

} // namespace

void drawClip(SDL_Renderer* r, SDL_FRect pane, const SnapshotRing& ring, const Clip& clip, f32 seconds,
              const Tuning& t, const Theme& theme) {
    const SDL_Rect clipRect{static_cast<int>(pane.x), static_cast<int>(pane.y), static_cast<int>(pane.w),
                            static_cast<int>(pane.h)};
    SDL_SetRenderClipRect(r, &clipRect);
    fillRect(r, pane, Color{theme.background.r, theme.background.g, theme.background.b, 1.0f});
    if (frameAt(ring, clip.firstFrame) == nullptr) {
        SDL_SetRenderClipRect(r, nullptr);
        return;
    }
    const u64 span = clip.lastFrame - clip.firstFrame;
    const f32 framesPerSecond = t.replay.hz * t.replay.slowmo;
    const f32 loop = static_cast<f32>(span) + kHoldSeconds * framesPerSecond;
    const f32 at = std::min(std::fmod(seconds * framesPerSecond, loop), static_cast<f32>(span));
    const u64 k = clip.firstFrame + static_cast<u64>(at);
    const f32 alpha = k < clip.lastFrame ? at - std::floor(at) : 0.0f;
    const std::span<const BodySample> now = samplesAt(ring, k);
    const std::span<const BodySample> next = k < clip.lastFrame ? samplesAt(ring, k + 1) : now;
    const ArenaCamera cam = clipCamera(ring, clip, pane);
    for (const VisualKind pass : kDrawOrder) {
        for (std::size_t i = 0; i < now.size(); ++i) {
            const BodySample& s = now[i];
            if (s.kind != pass || s.set == kNoShapeSet) {
                continue;
            }
            const BodySample* n = matchIn(next, i, s);
            const physics::Pose pose = n != nullptr ? lerpPose(s.pose, n->pose, alpha) : s.pose;
            drawBody(r, cam, pose, lookOf(s), shapesOf(ring, s.set), theme);
        }
    }
    const std::span<const GhostSample> ghostsNext =
        k < clip.lastFrame ? ghostsAt(ring, k + 1) : ghostsAt(ring, k);
    for (const GhostSample& g : ghostsAt(ring, k)) {
        Vec2 pos = g.pos;
        for (const GhostSample& n : ghostsNext) {
            if (n.player == g.player) {
                pos = g.pos + (n.pos - g.pos) * alpha;
            }
        }
        drawGhostSheet(r, cameraToScreen(cam, pos), cam.pixelsPerUnit,
                       theme.players[g.player % theme.players.size()], theme);
    }
    SDL_SetRenderClipRect(r, nullptr);
}

void drawHighlights(SDL_Renderer* r, SDL_FRect screen, MatchFlow& m, const Theme& theme,
                    const Captions& captions) {
    Arena* arena = m.stage().arena.get();
    if (arena == nullptr) {
        return;
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const VoteState& v = ecs::singleton<VoteState>(m.world);
    const SnapshotRing& ring = ecs::singleton<SnapshotRing>(arena->world);
    const Tuning& tuning = ecs::singleton<ActiveTuning>(arena->world).value;
    fillRect(r, screen, Color{0.0f, 0.0f, 0.0f, 1.0f});
    const f32 top = 48.0f;
    const f32 gap = 4.0f;
    const f32 w = (screen.w - gap) * 0.5f;
    const f32 h = (screen.h - top - gap) * 0.5f;
    const bool reveal = v.category >= kVoteCategories;
    for (u32 c = 0; c < v.pick.count; ++c) {
        const Clip& clip = v.pick.clips[c];
        const SDL_FRect pane{screen.x + static_cast<f32>(c % 2) * (w + gap),
                             screen.y + top + static_cast<f32>(c / 2) * (h + gap), w, h};
        drawClip(r, pane, ring, clip, v.time, tuning, theme);
        const Color who = theme.players[clip.player % theme.players.size()];
        strokeRect(r, pane, 3.0f, who);
        char line[64];
        formatCaption(captions, clip, line);
        fillRect(r, SDL_FRect{pane.x, pane.y + pane.h - 30.0f, pane.w, 30.0f},
                 Color{0.0f, 0.0f, 0.0f, 0.65f});
        drawText(r, Vec2{pane.x + 12.0f, pane.y + pane.h - 22.0f}, 2.0f, who, line);
        if (reveal) {
            // Tallies by category, and the points this clip earned its protagonist.
            u32 total = 0;
            f32 x = pane.x + 12.0f;
            for (u32 k = 0; k < kVoteCategories; ++k) {
                std::snprintf(line, sizeof line, "%s %u", kCategoryShort[k],
                              static_cast<unsigned>(v.tally[c][k]));
                drawText(r, Vec2{x, pane.y + 12.0f}, 2.0f, theme.text, line);
                x += textWidth(line, 2.0f) + 24.0f;
                total += v.tally[c][k];
            }
            std::snprintf(line, sizeof line, "+%u",
                          static_cast<unsigned>(static_cast<f32>(total) * tuning.votePoints));
            drawText(r, Vec2{pane.x + pane.w - textWidth(line, 5.0f) - 16.0f, pane.y + 12.0f}, 5.0f,
                     theme.cursor, line);
            continue;
        }
        // Each voter's chip on the clip they point at (filled once cast).
        f32 x = pane.x + 10.0f;
        for (u32 p = 0; p < m.players(); ++p) {
            const u8 vote = v.cast[p][v.category];
            const u8 at = vote < kMaxClips ? vote : v.cursor[p];
            if (at == c && vote != kAbstain) {
                drawChip(r, Vec2{x, pane.y + 10.0f}, p, vote < kMaxClips, theme);
                x += 40.0f;
            }
        }
    }
    char banner[64];
    if (reveal) {
        std::snprintf(banner, sizeof banner, "THE VOTES ARE IN");
    } else {
        std::snprintf(banner, sizeof banner, "VOTE: %s  %d", kCategoryNames[v.category],
                      static_cast<int>(std::ceil(v.timer)));
    }
    drawText(r, Vec2{screen.x + (screen.w - textWidth(banner, 3.0f)) * 0.5f, screen.y + 12.0f}, 3.0f,
             theme.cursor, banner);
    if (!reveal) {
        const char* hint = "LEFT/RIGHT CHOOSE  ACTION 1 VOTE  (NOT YOUR OWN)";
        drawText(r, Vec2{screen.x + screen.w - textWidth(hint, 1.0f) - 12.0f, screen.y + 20.0f}, 1.0f,
                 scaleColor(theme.text, 0.7f), hint);
    }
}

} // namespace prosthetic::game
