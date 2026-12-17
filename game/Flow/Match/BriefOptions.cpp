#include "Match/BriefOptions.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "Blueprint/Archetypes.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/Rng.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

// The templates on offer, by contest: rigs that suit how the contest is won.
constexpr std::array<std::array<const char*, BRIEF_OPTIONS>, CONTEST_COUNT> CONTEST_TEMPLATES{{
    {"speedster", "rocket", "pogo"},     // Bridge
    {"bruiser", "blender", "prankster"}, // Ring
    {"rocket", "grabber", "speedster"},  // Heist
    {"bruiser", "crawler", "blender"},   // Sumo
    {"magneto", "crawler", "rocket"},    // Hill
}};

const std::vector<Archetype>& GetTemplates() {
    static const std::vector<Archetype> ALL_ENTRIES = CreateBuiltinArchetypes();
    return ALL_ENTRIES;
}

} // namespace

Mutator GetRoundMutator(u64 matchSeed, u32 round, const Tuning& t) {
    Pcg32 roll(matchSeed * 1000u + round, 0x6d7574ull);
    if (round >= FIRST_MUTATOR_ROUND && roll.NextFloat01() < t.mutators.chance) {
        return static_cast<Mutator>(1u + roll.NextBelow(MUTATOR_COUNT - 1u)); // any but None
    }
    return Mutator::None;
}

BriefOptions CreateBriefOptions(ecs::World& w, u8 player) {
    BriefOptions out;
    const MatchPlayer* mp = FindPlayer(w, player);
    if (mp == nullptr) {
        return out;
    }
    const MatchState& s = GetMatchState(w);
    const Tuning& t = GetMatchTuning(w);
    if (s.round > 0) {
        out.items[out.count++] = BriefOption{mp->design, "", true};
    }
    const auto add = [&](const Archetype& a) {
        const bool isTaken = std::any_of(out.items.begin(), out.items.begin() + out.count,
                                         [&](const BriefOption& o) { return o.name == a.name.c_str(); });
        if (out.count < BRIEF_OPTIONS && !isTaken && ComputeTotalCost(a.blueprint, t) <= mp->budget + 1e-4f) {
            out.items[out.count++] = BriefOption{a.blueprint, a.name.c_str(), false};
        }
    };
    const u32 contest = static_cast<u32>(s.order[std::min<u32>(s.round, MAX_ROUNDS - 1)]) % CONTEST_COUNT;
    for (const char* name : CONTEST_TEMPLATES[contest]) {
        for (const Archetype& a : GetTemplates()) {
            if (a.name == name) {
                add(a);
            }
        }
    }
    for (const Archetype& a : GetTemplates()) {
        if (a.kind != "baseline") {
            add(a);
        }
    }
    return out;
}

} // namespace nuts_bolts::game
