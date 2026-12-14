#pragma once

#include <cstddef>
#include <string>

#include "bench/bench.hpp"
#include "core/types.hpp"
#include "event/event_components.hpp"
#include "fx/banter.hpp"
#include "match/match.hpp"
#include "parts/part_catalog.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Every word the player reads, in Traditional Chinese. The simulation keeps its English names
// for the tools and tests; only the view asks for these.

const char* partName(PartType type);
// One short line on what the part does and how its key works.
const char* partBlurb(PartType type);

struct EventText {
    const char* title;
    const char* goal;  // how to win
    const char* tip;   // what to watch out for
    const char* parts; // parts that help
};
const EventText& eventText(EventId id);

// Empty for Mutator::None.
const char* mutatorName(Mutator m);
// One line on what the mutator changes, for the event card.
const char* mutatorBlurb(Mutator m);

// The results card's design note, without a subject (the row already names the seat), e.g.
// "拳套擊落 2 次" or "靠噴射飛了 2.3 秒"; "" for NoteKind::None.
std::string designNoteText(const DesignNote& note);

const char* awardTitle(AwardKind kind);
// What earned the award, e.g. "在空中 3.2 秒".
void awardDetail(AwardKind kind, f32 value, char* out, std::size_t size);

// The person is "你"; the computers go by their personas' names (大鐵牛, 小慌張, 皮蛋; seat 0 is
// 阿呆 when a computer has it).
// A person's seat is 你 when one person plays, 1P-4P when several do.
const char* seatLabel(bool human, u32 seat, u32 people = 1);
// What a computer with this persona says about a moment (variant 0 .. kQuipVariants - 1), or
// "" for a persona that does not talk.
const char* quipLine(Persona persona, Quip quip, u32 variant);
// The highlight replay's caption for its main moment, e.g. "大鐵牛 把 你 撞飛了！": player is
// who it happened to, other whoever caused it ("" when nobody).
// trap: other's ghost trap did it.
std::string highlightCaption(GameEventType type, const char* player, const char* other, bool trap = false);

// The keyboard key of action key k (0-3): J, K, L or ;.
const char* keyName(u32 k);
// A part's binding on key k as a sticker: "J", "J反" (reversed) or "" (off).
std::string keySticker(u32 k, i8 bind);

// A template from archetypes.json by its name ("speedster"): a title and a one-line pitch.
const char* templateTitle(const char* name);
const char* templateBlurb(const char* name);

// What the last bench edit did, e.g. "先點一個圓圈選位置".
const char* benchMessage(BenchMessage m);

// The test drive's keys for a design: "A D 移動　空白鍵 跳　J 輪子　K 噴射　碰到自己掉的零件會接回".
// Each used action key appears once, with the names of the parts on it.
std::string driveLegend(const Blueprint& design);

// The HUD status of a contestant in an event, e.g. "2 條命　撞下 1".
void statusLine(EventId id, const Contestant& c, char* out, std::size_t size);

// An announcement about who (and other: the knocker of a fall, or empty). place is a finish
// place (1-based) for GameEventType::Finish.
void announcementLine(GameEventType type, const char* who, const char* other, u32 place, char* out,
                      std::size_t size, bool trap = false);

} // namespace nuts_bolts::game
