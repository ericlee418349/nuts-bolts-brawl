#pragma once

#include <array>
#include <span>
#include <string>
#include <vector>

#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "replay/snapshot.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

struct Arena;

// Highlights (spec 2.6): a Record-phase system scores moments from the event's GameEvents and
// the rigs' airtime; after the event the best few become clips played back from the snapshot
// ring, each with a caption from assets/captions.json.

enum class HighlightKind : u8 { KnockOut, SelfFall, PartChain, Airtime, Goal, Finish, Count };
inline constexpr u32 kHighlightKindCount = static_cast<u32>(HighlightKind::Count);
inline constexpr u32 kMaxClips = 4;

struct HighlightCandidate {
    HighlightKind kind;
    u8 player; // the protagonist: who scored, who knocked someone out, who flew
    u8 other;  // the victim of a knockout, else kNoPlayer
    u8 count;  // parts lost in a chain
    u64 tick;  // the moment itself; the clip spans clipHalfSeconds either side
    f32 score;
    f32 value; // airtime in seconds
};

// Singleton. Candidates are kept in reserved room; when it is full a new one replaces the
// weakest if it scores higher.
struct HighlightLog {
    std::vector<HighlightCandidate> items;
    std::array<f32, 4> airtime{};    // seconds since each player's rig left the ground
    std::array<u64, 4> chainStart{}; // tick of the first break in the current chain
    std::array<u8, 4> chainCount{};  // breaks in the current chain
    std::array<u32, 4> chainItem{};  // index of the chain's candidate (once it has two breaks)
};

void attachHighlights(Arena& arena, u32 capacity = 256);
void highlightSystem(ecs::World& w, const ecs::TickContext& ctx);

struct Clip {
    HighlightKind kind;
    u8 player;
    u8 other;
    u8 count;
    f32 value;
    f32 score;
    u64 tick;       // the moment
    u64 firstFrame; // snapshot frames to play, inclusive
    u64 lastFrame;
};

struct ClipPick {
    std::array<Clip, kMaxClips> clips{};
    u32 count = 0;
};

// The best clips: by score (earlier first on ties), never overlapping in time, and only
// where the whole lead-in is still in the snapshot ring.
ClipPick pickClips(const HighlightLog& log, const SnapshotRing& ring, const Tuning& tuning,
                   u32 maxClips = kMaxClips);

// Caption templates by HighlightKind. {a}: protagonist, {b}: victim, {n}: parts, {t}: seconds.
struct Captions {
    std::array<std::string, kHighlightKindCount> templates;
};
inline constexpr const char* kCaptionsFile = "captions.json";
inline constexpr std::array<const char*, kHighlightKindCount> kCaptionKeys{
    "knockOut", "selfFall", "partChain", "airtime", "goal", "finish"};
Captions defaultCaptions();
bool parseCaptions(const std::string& text, Captions& out, std::string& error);
void parseCaptionsSystem(ecs::World& w, const ecs::TickContext& ctx);
// Writes the clip's caption into out (always terminated).
void formatCaption(const Captions& captions, const Clip& clip, std::span<char> out);

} // namespace prosthetic::game
