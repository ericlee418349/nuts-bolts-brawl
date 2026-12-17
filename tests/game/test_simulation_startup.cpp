#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

#include "arena/arena.hpp"
#include "arena/event_arena.hpp"
#include "arena/replay_arena.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "tuning/tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

using Names = std::vector<std::string>;

Names listSystems(Arena& arena) {
    arena.step({}); // the scheduler reports the systems it ran
    Names names;
    for (const ecs::SystemStat& s : arena.scheduler.systemStats()) {
        names.emplace_back(s.name);
    }
    return names;
}

std::unique_ptr<Arena> createMutatorArena(Mutator mutator) {
    ContestSetup setup;
    setup.mutator = mutator;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        setup.designs[p] = createStarterBlueprint(p);
    }
    return createContestArena(createDefaultTuning(), setup);
}

} // namespace

// Recorded hashes depend on this order; a change here needs a new kInputLogVersion.
TEST_CASE("simulation: a tick runs its systems in one fixed order", "[game][arena]") {
    Arena bench(createDefaultTuning(), ArenaOptions{10.0f});
    REQUIRE(listSystems(bench) == Names{"BeginTick", "ReadPlayerInput", "UpdateRigGrounded", "MoveRig",
                                        "DrivePart", "ApplyHornBlast", "ApplyMagnetPull", "StepPhysics",
                                        "SyncPose", "AccumulateHit", "UpdateGrip", "UpdateSuction",
                                        "UpdateTape", "BreakPart", "AttachDebris", "EnforceBodyLimits"});

    const Names event{"BeginTick",
                      "ReadPlayerInput",
                      "UpdateRigGrounded",
                      "MoveRig",
                      "DrivePart",
                      "ApplyHornBlast",
                      "ApplyMagnetPull",
                      "MoveHazard",
                      "MoveSumoLip",
                      "StepPhysics",
                      "SyncPose",
                      "AccumulateHit",
                      "UpdateGrip",
                      "UpdateSuction",
                      "UpdateTape",
                      "BreakPart",
                      "AttachDebris",
                      "EnforceBodyLimits",
                      "EvaluateContestRules",
                      "UpdateContestantLife",
                      "UpdateGhost",
                      "UpdateContestClock"};
    REQUIRE(listSystems(*createMutatorArena(Mutator::None)) == event);

    Names windy = event;
    windy.insert(windy.begin() + 9, "ApplyWind");
    REQUIRE(listSystems(*createMutatorArena(Mutator::Wind)) == windy);
}

TEST_CASE("simulation: an arena that records does so after everything else", "[game][arena][replay]") {
    ContestSetup setup;
    auto arena = createMutatorArena(Mutator::None);
    attachInputLog(*arena, setup, createDefaultTuning(), 10);
    REQUIRE(listSystems(*arena).back() == "RecordInput");
}
