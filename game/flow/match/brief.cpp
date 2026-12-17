#include "match/brief.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "blueprint/archetypes.hpp"
#include "blueprint/blueprint.hpp"
#include "core/rng.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

// The templates on offer, by contest: rigs that suit how the contest is won.
constexpr std::array<std::array<const char*, kBriefOptions>, kContestCount> kContestTemplates{{
    {"speedster", "rocket", "pogo"},     // Bridge
    {"bruiser", "blender", "prankster"}, // Ring
    {"rocket", "grabber", "speedster"},  // Heist
    {"bruiser", "crawler", "blender"},   // Sumo
    {"magneto", "crawler", "rocket"},    // Hill
}};

const std::vector<Archetype>& getTemplates() {
    static const std::vector<Archetype> kAllEntries = createBuiltinArchetypes();
    return kAllEntries;
}

} // namespace

Mutator getRoundMutator(u64 matchSeed, u32 round, const Tuning& t) {
    Pcg32 roll(matchSeed * 1000u + round, 0x6d7574ull);
    if (round >= kFirstMutatorRound && roll.nextFloat01() < t.mutators.chance) {
        return static_cast<Mutator>(1u + roll.nextBelow(kMutatorCount - 1u)); // any but None
    }
    return Mutator::None;
}

BriefOptions createBriefOptions(ecs::World& w, u8 player) {
    BriefOptions out;
    const MatchPlayer* mp = findPlayer(w, player);
    if (mp == nullptr) {
        return out;
    }
    const MatchState& s = getMatchState(w);
    const Tuning& t = getMatchTuning(w);
    if (s.round > 0) {
        out.items[out.count++] = BriefOption{mp->design, "", true};
    }
    const auto add = [&](const Archetype& a) {
        const bool isTaken = std::any_of(out.items.begin(), out.items.begin() + out.count,
                                         [&](const BriefOption& o) { return o.name == a.name.c_str(); });
        if (out.count < kBriefOptions && !isTaken && computeTotalCost(a.blueprint, t) <= mp->budget + 1e-4f) {
            out.items[out.count++] = BriefOption{a.blueprint, a.name.c_str(), false};
        }
    };
    const u32 contest = static_cast<u32>(s.order[std::min<u32>(s.round, kMaxRounds - 1)]) % kContestCount;
    for (const char* name : kContestTemplates[contest]) {
        for (const Archetype& a : getTemplates()) {
            if (a.name == name) {
                add(a);
            }
        }
    }
    for (const Archetype& a : getTemplates()) {
        if (a.kind != "baseline") {
            add(a);
        }
    }
    return out;
}

} // namespace nuts_bolts::game
