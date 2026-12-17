#pragma once

#include <array>

#include "match/match_components.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Highlight replay. While a contest plays the match notes its big moments by recorded tick;
// when it ends it picks the busiest few seconds, and the view re-simulates them from the
// contest's input log at half speed (ADR 0013). Nothing here feeds the simulation or a hash.
inline constexpr u32 HIGHLIGHT_BEFORE = 150;  // recorded ticks shown before the peak moment
inline constexpr u32 HIGHLIGHT_AFTER = 45;    // and after it
inline constexpr f32 HIGHLIGHT_SPEED = 0.5f;  // replay speed
inline constexpr f32 HIGHLIGHT_LEAD = 1.2f;   // seconds for the title sheet and catching up
inline constexpr f32 HIGHLIGHT_TAIL = 0.8f;   // seconds holding the last frame
inline constexpr u16 HIGHLIGHT_MIN_SCORE = 8; // a round with less than this shows none
inline constexpr u32 HIGHLIGHT_MOMENTS = 64;  // moments kept per contest
inline constexpr u32 HIGHLIGHT_BREAK_CAP = 4; // broken parts add at most this much to a window

struct HighlightMoment {
    u32 tick = 0; // recorded tick index in the contest's input log
    u16 score = 0;
    GameEventType type = GameEventType::Hit;
    u8 player = 0;
    u8 other = 0;
    u8 isTrapFall = 0; // a fall a ghost's trap caused
};

// Singleton: the current contest's moments, and the window picked from them.
struct HighlightReel {
    std::array<HighlightMoment, HIGHLIGHT_MOMENTS> moments{};
    u32 count = 0;
    u32 start = 0; // recorded ticks [start, end) to replay
    u32 end = 0;
    HighlightMoment bestMoment{}; // the moment the window is built around (caption and camera)
    u16 score = 0;                // the window's total
    u32 serial = 0;               // bumped for every highlight picked, so the view knows a new one
    HighlightMoment lastMoment{}; // the previous highlight's moment (score 0: none yet this match)
};

// How much a moment is worth (0: not a highlight); a moment involving the person counts half
// again. Knockouts and goals score highest, broken parts a little.
// peopleMask: a bit per seat a person plays.
u16 ComputeMomentScore(const GameEvent& e, u8 peopleMask = 1u << HUMAN_SEAT);

// Keeps e as a moment at recorded tick, dropping the weakest one when full.
void RecordHighlightMoment(HighlightReel& reel, const GameEvent& e, u32 tick,
                           u8 peopleMask = 1u << HUMAN_SEAT);

// Picks the window with the highest total around one of the moments, clamped to the recorded
// ticks; false when no window reaches HIGHLIGHT_MIN_SCORE.
bool PickHighlight(HighlightReel& reel, u32 recordedTicks);

// Seconds the Highlight phase lasts for the picked window.
f32 GetHighlightSeconds(const HighlightReel& reel);

} // namespace nuts_bolts::game
