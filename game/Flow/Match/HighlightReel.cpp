#include "Match/HighlightReel.hpp"

#include <algorithm>

#include "Core/Overloaded.hpp"

namespace nuts_bolts::game {

namespace {

u16 GetBaseScore(const HighlightEvent& event) {
    return std::visit(
        Overloaded{[](const FallEvent& e) -> u16 { return e.knockout ? 8 : 3; },
                   [](const EliminatedEvent&) -> u16 { return 6; }, [](const GoalEvent&) -> u16 { return 8; },
                   [](const OwnGoalEvent&) -> u16 { return 10; },
                   [](const FinishEvent& e) -> u16 { return e.place == 1 ? 6 : 0; }, // only the winner
                   [](const BreakEvent&) -> u16 { return 2; }},
        event);
}

bool IsBreak(const HighlightMoment& m) {
    return std::holds_alternative<BreakEvent>(m.event);
}

// The same kind of moment for the same rig.
bool IsRepeat(const HighlightMoment& a, const HighlightMoment& b) {
    return a.event.index() == b.event.index() && GetEventPlayer(a.event) == GetEventPlayer(b.event);
}

} // namespace

u16 ComputeMomentScore(const HighlightEvent& event, u8 peopleMask) {
    const u16 base = GetBaseScore(event);
    auto plays = [peopleMask](u32 seat) { return seat < 8u && (peopleMask & (1u << seat)) != 0; };
    const bool hasPerson = plays(GetEventPlayer(event)) || plays(GetEventKnocker(event));
    return hasPerson ? static_cast<u16>(base + base / 2u) : base;
}

void RecordHighlightMoment(HighlightReel& reel, const HighlightEvent& event, u32 tick, u8 peopleMask) {
    const u16 score = ComputeMomentScore(event, peopleMask);
    if (score == 0) {
        return;
    }
    const HighlightMoment m{tick, score, event};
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
        if (IsBreak(peak)) {
            continue; // a lost part is never what the replay is about, only part of the chaos
        }
        u32 total = 0;
        u32 breaks = 0;
        for (u32 j = 0; j < reel.count; ++j) {
            const u32 t = reel.moments[j].tick;
            if (t + HIGHLIGHT_BEFORE >= peak.tick && t <= peak.tick + HIGHLIGHT_AFTER / 2u) {
                (IsBreak(reel.moments[j]) ? breaks : total) += reel.moments[j].score;
            }
        }
        total += std::min(breaks, HIGHLIGHT_BREAK_CAP);
        // The same kind of moment for the same rig as last time counts a third less.
        if (reel.lastMoment.score > 0 && IsRepeat(peak, reel.lastMoment)) {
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
