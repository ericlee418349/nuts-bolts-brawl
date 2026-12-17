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

const char* getPartName(PartType type);
// One short line on what the part does and how its key works.
const char* getPartBlurb(PartType type);

struct ContestText {
    const char* title;
    const char* goal;  // how to win
    const char* tip;   // what to watch out for
    const char* parts; // parts that help
};
const ContestText& getContestText(ContestType contest);

// Empty for Mutator::None.
const char* getMutatorName(Mutator m);
// One line on what the mutator changes, for the contest card.
const char* getMutatorBlurb(Mutator m);

// The results card's design note, without a subject (the row already names the seat), e.g.
// "拳套擊落 2 次" or "靠噴射飛了 2.3 秒"; "" for NoteType::None.
std::string formatDesignNote(const DesignNote& note);

const char* getAwardTitle(AwardType type);
// What earned the award, e.g. "在空中 3.2 秒".
void formatAwardDetail(AwardType type, f32 value, char* out, std::size_t size);

// The person is "你"; the computers go by their personas' names (大鐵牛, 小慌張, 皮蛋; seat 0 is
// 阿呆 when a computer has it).
// A person's seat is 你 when one person plays, 1P-4P when several do.
const char* getSeatLabel(bool isHuman, u32 seat, u32 peopleCount = 1);
// What a computer with this persona says about a moment (variant 0 .. kQuipVariants - 1), or
// "" for a persona that does not talk.
const char* getQuipLine(Persona persona, Quip quip, u32 variant);
// The highlight replay's caption for its main moment, e.g. "大鐵牛 把 你 撞飛了！": player is
// who it happened to, other whoever caused it ("" when nobody).
// isTrapFall: other's ghost trap did it.
std::string formatHighlightCaption(GameEventType type, const char* player, const char* other,
                                   bool isTrapFall = false);

// The keyboard key of action key k (0-3): J, K, L or ;.
const char* getKeyName(u32 k);
// A part's binding on key k as a sticker: "J", "J反" (reversed) or "" (off).
std::string formatKeySticker(u32 k, i8 bind);

// A template from archetypes.json by its name ("speedster"): a title and a one-line pitch.
const char* getTemplateTitle(const char* name);
const char* getTemplateBlurb(const char* name);

// What the last bench edit did, e.g. "先點一個圓圈選位置".
const char* getBenchMessageText(BenchMessage m);

// The test drive's keys for a design: "A D 移動　空白鍵 跳　J 輪子　K 噴射　碰到自己掉的零件會接回".
// Each used action key appears once, with the names of the parts on it.
std::string formatDriveLegend(const Blueprint& design);

// The HUD status of a contestant in a contest, e.g. "2 條命　撞下 1".
void formatStatusLine(ContestType contest, const Contestant& c, char* out, std::size_t size);

// An announcement about who (and other: the knocker of a fall, or empty). place is a finish
// place (1-based) for GameEventType::Finish.
void formatAnnouncementLine(GameEventType type, const char* who, const char* other, u32 place, char* out,
                            std::size_t size, bool isTrapFall = false);

} // namespace nuts_bolts::game
