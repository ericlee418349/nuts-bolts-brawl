#include "Match/HighlightReel.hpp"

#include <algorithm>

#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

u16 ComputeMomentScore(const GameEvent& e, u8 peopleMask) {
    u16 base = 0;
    switch (e.type) {
    case GameEventType::Fall:
        base = e.other != NO_PLAYER ? 8 : 3; // knocked off, or fell by itself
        break;
    case GameEventType::Eliminated:
        base = 6;
        break;
    case GameEventType::Goal:
        base = 8;
        break;
    case GameEventType::OwnGoal:
        base = 10;
        break;
    case GameEventType::Finish:
        base = e.other == 1 ? 6 : 0; // only the winner crossing the line
        break;
    case GameEventType::Break:
        base = 2;
        break;
    default:
        return 0;
    }
    auto plays = [peopleMask](u32 seat) { return seat < 8u && (peopleMask & (1u << seat)) != 0; };
    const bool hasPerson = plays(e.player) || plays(e.other);
    return hasPerson ? static_cast<u16>(base + base / 2u) : base;
}

void RecordHighlightMoment(HighlightReel& reel, const GameEvent& e, u32 tick, u8 peopleMask) {
    const u16 score = ComputeMomentScore(e, peopleMask);
    if (score == 0) {
        return;
    }
    const HighlightMoment m{tick,    score,
                            e.type,  e.player,
                            e.other, e.type == GameEventType::Fall && e.part == TRAP_FALL ? u8{1} : u8{0}};
    if (reel.count < reel.moments.size()) {
        reel.moments[reel.count++] = m;
        return;
    }
    u32 weakest = 0;
    for (u32 i = 1; i < reel.count; ++i) {
        if (reel.moments[i].score < reel.moments[weakest].score) {
            weakest = i;
        }
    }
    if (reel.moments[weakest].score < score) {
        reel.moments[weakest] = m;
    }
}

bool PickHighlight(HighlightReel& reel, u32 recordedTicks) {
    u32 bestTotal = 0;
    u32 bestPeak = 0;
    for (u32 i = 0; i < reel.count; ++i) {
        const HighlightMoment& peak = reel.moments[i];
        if (peak.type == GameEventType::Break) {
            continue; // a lost part is never what the replay is about, only part of the chaos
        }
        u32 total = 0;
        u32 breaks = 0;
        for (u32 j = 0; j < reel.count; ++j) {
            const u32 t = reel.moments[j].tick;
            if (t + HIGHLIGHT_BEFORE >= peak.tick && t <= peak.tick + HIGHLIGHT_AFTER / 2u) {
                (reel.moments[j].type == GameEventType::Break ? breaks : total) += reel.moments[j].score;
            }
        }
        total += std::min(breaks, HIGHLIGHT_BREAK_CAP);
        // The same kind of moment for the same rig as last time counts a third less.
        if (reel.lastMoment.score > 0 && peak.type == reel.lastMoment.type &&
            peak.player == reel.lastMoment.player) {
            total = total * 2u / 3u;
        }
        // Ties go to the stronger single moment, then to the later one (the climax).
        const HighlightMoment& held = reel.moments[bestPeak];
        if (total > bestTotal ||
            (total == bestTotal && total > 0 &&
             (peak.score > held.score || (peak.score == held.score && peak.tick > held.tick)))) {
            bestTotal = total;
            bestPeak = i;
        }
    }
    if (bestTotal < HIGHLIGHT_MIN_SCORE || recordedTicks == 0) {
        reel.score = 0;
        return false;
    }
    reel.bestMoment = reel.moments[bestPeak];
    reel.lastMoment = reel.bestMoment;
    reel.score = static_cast<u16>(std::min<u32>(bestTotal, 0xffffu));
    const u32 peak = std::min(reel.bestMoment.tick, recordedTicks - 1u);
    reel.start = peak > HIGHLIGHT_BEFORE ? peak - HIGHLIGHT_BEFORE : 0u;
    reel.end = std::min(peak + HIGHLIGHT_AFTER, recordedTicks);
    return true;
}

f32 GetHighlightSeconds(const HighlightReel& reel) {
    const f32 window = static_cast<f32>(reel.end - reel.start) / 60.0f;
    return HIGHLIGHT_LEAD + window / HIGHLIGHT_SPEED + HIGHLIGHT_TAIL;
}

} // namespace nuts_bolts::game
