#pragma once

#include <cstddef>
#include <string>

#include "Bench/BuildBench.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/Types.hpp"
#include "Fx/Banter.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/MatchFeeds.hpp"
#include "Match/MatchFlow.hpp"
#include "Parts/PartCatalog.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

// Every word the player reads, in Traditional Chinese. The simulation keeps its English names
// for the tools and tests; only the view asks for these.

const char* GetPartName(PartType type);
// One short line on what the part does and how its key works.
const char* GetPartBlurb(PartType type);

struct ContestText {
    const char* title;
    const char* goal;  // how to win
    const char* tip;   // what to watch out for
    const char* parts; // parts that help
};
const ContestText& GetContestText(ContestType contest);

// Empty for Mutator::None.
const char* GetMutatorName(Mutator m);
// One line on what the mutator changes, for the contest card.
const char* GetMutatorBlurb(Mutator m);

// The results card's design note, without a subject (the row already names the seat), e.g.
// "拳套擊落 2 次" or "靠噴射飛了 2.3 秒"; "" for NoteType::None.
std::string FormatDesignNote(const DesignNote& note);

const char* GetAwardTitle(AwardType type);
// What earned the award, e.g. "在空中 3.2 秒".
void FormatAwardDetail(AwardType type, f32 value, char* out, std::size_t size);

// The person is "你"; the computers go by their personas' names (大鐵牛, 小慌張, 皮蛋; seat 0 is
// 阿呆 when a computer has it).
// A person's seat is 你 when one person plays, 1P-4P when several do.
const char* GetSeatLabel(bool isHuman, u32 seat, u32 peopleCount = 1);
// What a computer with this persona says about a moment (variant 0 .. QUIP_VARIANTS - 1), or
// "" for a persona that does not talk.
const char* GetQuipLine(Persona persona, Quip quip, u32 variant);
// The highlight replay's caption for its main moment, e.g. "大鐵牛 把 你 撞飛了！": player is
// the name of who it happened to, knocker of who knocked them off (read only for a knockout).
std::string FormatHighlightCaption(const HighlightEvent& event, const char* player, const char* knocker);

// The keyboard key of action key k (0-3): J, K, L or ;.
const char* GetKeyName(u32 k);
// A part's binding on key k as a sticker: "J", "J反" (reversed) or "" (off).
std::string FormatKeySticker(u32 k, i8 bind);

// A template from archetypes.json by its name ("speedster"): a title and a one-line pitch.
const char* GetTemplateTitle(const char* name);
const char* GetTemplateBlurb(const char* name);

// What the last bench edit did, e.g. "先點一個圓圈選位置".
const char* GetBenchMessageText(BenchMessage m);

// The test drive's keys for a design: "A D 移動　空白鍵 跳　J 輪子　K 噴射　碰到自己掉的零件會接回".
// Each used action key appears once, with the names of the parts on it.
std::string FormatDriveLegend(const Blueprint& design);

// The HUD status of a contestant in a contest, e.g. "2 條命　撞下 1".
void FormatStatusLine(ContestType contest, const Contestant& c, char* out, std::size_t size);

// An announcement about player; knocker is who knocked them off (read only for a knockout).
void FormatAnnouncementLine(const AnnouncedEvent& event, const char* player, const char* knocker, char* out,
                            std::size_t size);

} // namespace nuts_bolts::game
