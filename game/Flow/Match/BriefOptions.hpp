#pragma once

#include <array>

#include "Blueprint/Blueprint.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/Types.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// The first round (index 0) never has a mutator: a new player meets one new thing at a time.
inline constexpr u32 FIRST_MUTATOR_ROUND = 1;
// The mutator of a round: rolled from the match seed, so the contest card can show it before
// the contest is built. Never one in the first round (FIRST_MUTATOR_ROUND).
Mutator GetRoundMutator(u64 matchSeed, u32 round, const Tuning& t);

// Brief: what the person can start the build from. Round one offers three templates suited to
// the contest; later rounds offer the current rig first, then two templates. Only designs the
// seat can afford are listed; other templates fill any gap.
inline constexpr u32 BRIEF_OPTIONS = 3;

struct BriefOption {
    Blueprint design;
    const char* name;    // the template's name in archetypes.json; "" when isLastRoundRig
    bool isLastRoundRig; // the seat's own rig from last round
};

struct BriefOptions {
    std::array<BriefOption, BRIEF_OPTIONS> items{};
    u32 count = 0;
};

BriefOptions CreateBriefOptions(ecs::World& matchWorld, u8 seat);

} // namespace nuts_bolts::game
