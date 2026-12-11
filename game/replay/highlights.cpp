#include "replay/highlights.hpp"

#include <algorithm>
#include <cstdio>

#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"
#include "ecs/singleton.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/arena.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kChainSeconds = 1.5f; // breaks this close together form a chain
constexpr f32 kMinAirtime = 1.2f;   // seconds off the ground worth showing
constexpr f32 kKnockOutScore = 6.0f;
constexpr f32 kSelfFallScore = 3.0f;
constexpr f32 kGoalScore = 5.0f;
constexpr f32 kFirstFinishScore = 4.0f;
constexpr f32 kAirtimePerSecond = 2.5f;
constexpr u32 kNoItem = ~0u;

void addCandidate(HighlightLog& log, const HighlightCandidate& c) {
    if (log.items.size() < log.items.capacity()) {
        log.items.push_back(c);
        return;
    }
    auto weakest = std::min_element(
        log.items.begin(), log.items.end(),
        [](const HighlightCandidate& a, const HighlightCandidate& b) { return a.score < b.score; });
    if (weakest->score < c.score) {
        *weakest = c;
    }
}

} // namespace

void attachHighlights(Arena& arena, u32 capacity) {
    HighlightLog log;
    log.items.reserve(capacity);
    log.chainItem.fill(kNoItem);
    arena.world.spawnWith(std::move(log));
    arena.scheduler.add(ecs::Phase::Record, "highlights", &highlightSystem);
}

void highlightSystem(ecs::World& w, const ecs::TickContext& ctx) {
    if (!eventLive(eventClock(w))) {
        return; // neither the countdown nor the outro is part of the show
    }
    HighlightLog& log = ecs::singleton<HighlightLog>(w);
    const f32 breakWeight = ecs::singleton<ActiveTuning>(w).value.replay.breakWeight;
    const u64 chainTicks = static_cast<u64>(kChainSeconds / ctx.dt);
    for (const GameEvent& e : ecs::singleton<GameEvents>(w).events) {
        if (e.player >= 4) {
            continue;
        }
        switch (e.type) {
        case GameEventType::Fall:
            if (e.other != kNoPlayer) {
                addCandidate(log, HighlightCandidate{HighlightKind::KnockOut, e.other, e.player, 0, ctx.tick,
                                                     kKnockOutScore, 0.0f});
            } else {
                addCandidate(log, HighlightCandidate{HighlightKind::SelfFall, e.player, kNoPlayer, 0,
                                                     ctx.tick, kSelfFallScore, 0.0f});
            }
            log.airtime[e.player] = 0.0f; // falling out of the world is not flying
            break;
        case GameEventType::Goal:
            addCandidate(log, HighlightCandidate{HighlightKind::Goal, e.player, kNoPlayer, 0, ctx.tick,
                                                 kGoalScore, 0.0f});
            break;
        case GameEventType::Finish:
            if (e.other == 1) {
                addCandidate(log, HighlightCandidate{HighlightKind::Finish, e.player, kNoPlayer, 0, ctx.tick,
                                                     kFirstFinishScore, 0.0f});
            }
            break;
        case GameEventType::Break: {
            const u8 p = e.player;
            if (log.chainCount[p] == 0 || ctx.tick - log.chainStart[p] > chainTicks) {
                log.chainStart[p] = ctx.tick;
                log.chainCount[p] = 0;
                log.chainItem[p] = kNoItem;
            }
            ++log.chainCount[p];
            if (log.chainCount[p] < 2) {
                break;
            }
            const f32 score = 1.0f + static_cast<f32>(log.chainCount[p]) * breakWeight * 0.25f;
            const HighlightCandidate c{
                HighlightKind::PartChain, p, kNoPlayer, log.chainCount[p], ctx.tick, score, 0.0f};
            if (log.chainItem[p] != kNoItem && log.chainItem[p] < log.items.size() &&
                log.items[log.chainItem[p]].kind == HighlightKind::PartChain &&
                log.items[log.chainItem[p]].player == p) {
                log.items[log.chainItem[p]] = c; // the chain grew: same moment, better score
            } else if (log.items.size() < log.items.capacity()) {
                log.chainItem[p] = static_cast<u32>(log.items.size());
                log.items.push_back(c);
            } else {
                addCandidate(log, c);
            }
            break;
        }
        default:
            break;
        }
    }
    // Airtime: scored when the rig lands, centred on the middle of the flight.
    w.query<Rig>().each([&](ecs::Entity, const Rig& rig) {
        if (rig.player >= 4) {
            return;
        }
        f32& air = log.airtime[rig.player];
        if (rig.grounded == 0) {
            air += ctx.dt;
            return;
        }
        if (air >= kMinAirtime) {
            const u64 middle = ctx.tick - static_cast<u64>(air * 0.5f / ctx.dt);
            addCandidate(log, HighlightCandidate{HighlightKind::Airtime, rig.player, kNoPlayer, 0, middle,
                                                 air * kAirtimePerSecond, air});
        }
        air = 0.0f;
    });
}

ClipPick pickClips(const HighlightLog& log, const SnapshotRing& ring, const Tuning& t, u32 maxClips) {
    ClipPick pick;
    if (ring.written == 0) {
        return pick;
    }
    std::array<u32, 256> order{};
    const u32 n = static_cast<u32>(std::min<std::size_t>(log.items.size(), order.size()));
    for (u32 i = 0; i < n; ++i) {
        order[i] = i;
    }
    std::sort(order.begin(), order.begin() + n, [&](u32 a, u32 b) {
        const HighlightCandidate& x = log.items[a];
        const HighlightCandidate& y = log.items[b];
        if (x.score != y.score) {
            return x.score > y.score;
        }
        return x.tick < y.tick;
    });
    const u64 half = static_cast<u64>(t.replay.clipHalfSeconds * t.physics.tickHz);
    const u64 oldestTick = frameAt(ring, oldestFrame(ring))->tick;
    const u64 newestTick = frameAt(ring, ring.written - 1)->tick;
    for (u32 i = 0; i < n && pick.count < std::min(maxClips, kMaxClips); ++i) {
        const HighlightCandidate& c = log.items[order[i]];
        if (c.tick < half || c.tick - half < oldestTick || c.tick > newestTick) {
            continue; // the lead-in was overwritten (or never recorded)
        }
        const u64 from = c.tick - half;
        const u64 to = std::min(c.tick + half, newestTick);
        bool overlaps = false;
        for (u32 k = 0; k < pick.count; ++k) {
            const Clip& o = pick.clips[k];
            overlaps = overlaps || (from <= o.tick + half && o.tick - half <= to);
        }
        if (overlaps) {
            continue;
        }
        pick.clips[pick.count++] = Clip{c.kind,
                                        c.player,
                                        c.other,
                                        c.count,
                                        c.value,
                                        c.score,
                                        c.tick,
                                        frameForTick(ring, from),
                                        frameForTick(ring, to)};
    }
    return pick;
}

Captions defaultCaptions() {
    Captions c;
    c.templates = {"P{a} SENT P{b} FLYING",     "P{a} FELL OFF ALL ALONE", "P{a} LOST {n} PARTS AT ONCE",
                   "P{a} FLEW FOR {t} SECONDS", "P{a} STOLE THE CROWN",    "P{a} TOOK THE FLAG"};
    return c;
}

bool parseCaptions(const std::string& text, Captions& out, std::string& error) {
    nlohmann::json root;
    if (!asset::parseObject(text, root, error)) {
        return false;
    }
    Captions parsed = defaultCaptions();
    for (u32 k = 0; k < kHighlightKindCount; ++k) {
        const auto it = root.find(kCaptionKeys[k]);
        if (it == root.end()) {
            continue;
        }
        if (!it->is_string()) {
            error = std::string(kCaptionKeys[k]) + ": expected a string";
            return false;
        }
        parsed.templates[k] = it->get<std::string>();
    }
    out = std::move(parsed);
    return true;
}

void parseCaptionsSystem(ecs::World& w, const ecs::TickContext&) {
    asset::parseChangedAssets<Captions>(w, &parseCaptions);
}

void formatCaption(const Captions& captions, const Clip& clip, std::span<char> out) {
    if (out.empty()) {
        return;
    }
    const std::string& tpl = captions.templates[static_cast<u32>(clip.kind)];
    std::size_t at = 0;
    const auto put = [&](const char* s) {
        for (; *s != '\0' && at + 1 < out.size(); ++s) {
            out[at++] = *s;
        }
    };
    char value[16];
    for (std::size_t i = 0; i < tpl.size() && at + 1 < out.size(); ++i) {
        if (tpl[i] == '{' && i + 2 < tpl.size() && tpl[i + 2] == '}') {
            switch (tpl[i + 1]) {
            case 'a':
                std::snprintf(value, sizeof value, "%u", clip.player + 1u);
                break;
            case 'b':
                std::snprintf(value, sizeof value, "%u", clip.other + 1u);
                break;
            case 'n':
                std::snprintf(value, sizeof value, "%u", static_cast<unsigned>(clip.count));
                break;
            case 't':
                std::snprintf(value, sizeof value, "%.1f", static_cast<double>(clip.value));
                break;
            default:
                value[0] = '\0';
                break;
            }
            if (value[0] != '\0') {
                put(value);
                i += 2;
                continue;
            }
        }
        out[at++] = tpl[i];
    }
    out[at] = '\0';
}

} // namespace prosthetic::game
