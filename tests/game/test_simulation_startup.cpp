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

Names systemsOf(Arena& arena) {
    arena.step({}); // the scheduler reports the systems it ran
    Names names;
    for (const ecs::SystemStat& s : arena.scheduler.stats()) {
        names.emplace_back(s.name);
    }
    return names;
}

std::unique_ptr<Arena> eventWith(Mutator mutator) {
    EventSetup setup;
    setup.mutator = mutator;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        setup.designs[p] = starterBlueprint(p);
    }
    return createEventArena(defaultTuning(), setup);
}

} // namespace

// Recorded hashes depend on this order; a change here needs a new kInputLogVersion.
TEST_CASE("simulation: a tick runs its systems in one fixed order", "[game][arena]") {
    Arena bench(defaultTuning(), ArenaOptions{10.0f});
    REQUIRE(systemsOf(bench) == Names{"beginTick", "readPlayerInput", "rigGround", "rigMove", "partDrive",
                                      "hornBlast", "magnetPull", "physicsStep", "poseReadback",
                                      "hitAccumulate", "grip", "suction", "tape", "break", "pickup",
                                      "cleanup"});

    const Names event{"beginTick",    "readPlayerInput", "rigGround",    "rigMove",    "partDrive",
                      "hornBlast",    "magnetPull",      "hazardMotion", "sumoLips",   "physicsStep",
                      "poseReadback", "hitAccumulate",   "grip",         "suction",    "tape",
                      "break",        "pickup",          "cleanup",      "eventRules", "eventLife",
                      "ghosts",       "eventClock"};
    REQUIRE(systemsOf(*eventWith(Mutator::None)) == event);

    Names windy = event;
    windy.insert(windy.begin() + 9, "wind");
    REQUIRE(systemsOf(*eventWith(Mutator::Wind)) == windy);
}

TEST_CASE("simulation: an arena that records does so after everything else", "[game][arena][replay]") {
    EventSetup setup;
    auto arena = eventWith(Mutator::None);
    attachInputLog(*arena, setup, defaultTuning(), 10);
    REQUIRE(systemsOf(*arena).back() == "recordInput");
}
