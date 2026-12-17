// Measurements behind ADR 0015 (rollback netcode). Hidden from the normal run: the timing
// numbers depend on the machine. Run with: nuts_bolts_tests "[spike]"
#include <box2d/box2d.h>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <chrono>
#include <cstdio>
#include <vector>

#include "arena/arena.hpp"
#include "arena/event_arena.hpp"
#include "blueprint/archetypes.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "physics/physics_components.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

using Clock = std::chrono::steady_clock;

f64 getMicrosSince(Clock::time_point start) {
    return std::chrono::duration<f64, std::micro>(Clock::now() - start).count();
}

std::array<InputFrame, 4> makeFrames(u64 tick, u64 salt) {
    std::array<InputFrame, 4> frames{};
    for (u32 p = 0; p < 4; ++p) {
        frames[p] = createScriptedDriveInput(tick + salt * 37u, p);
    }
    return frames;
}

// Steps only Box2D (no game systems), as a rollback's physics half would.
u64 stepPhysics(b2WorldId id, const Tuning& t, u32 ticks) {
    for (u32 i = 0; i < ticks; ++i) {
        b2World_Step(id, 1.0f / t.physics.tickHz, static_cast<int>(t.physics.subSteps));
    }
    return b2World_GetStateHash(id);
}

// Bytes a plain copy of every archetype table would take, and how many registered component
// types are not trivially copyable (those need their own serializer).
struct EcsSize {
    u64 tableBytes = 0;
    u32 entities = 0;
    u32 nonTrivialTypes = 0;
};

EcsSize measureEcsSize(ecs::World& w) {
    EcsSize s;
    s.entities = w.entityCount();
    for (u32 a = 0; a < w.archetypeCount(); ++a) {
        const ecs::Archetype& arch = w.getArchetype(a);
        u64 row = 0;
        for (const ecs::ComponentId id : arch.componentIds()) {
            row += w.types().getInfo(id).size;
        }
        s.tableBytes += row * arch.size();
    }
    for (u32 id = 0; id < w.types().count(); ++id) {
        if (!w.types().getInfo(static_cast<ecs::ComponentId>(id)).isTrivial) {
            ++s.nonTrivialTypes;
            std::printf("  non-trivial: %s\n", w.types().getInfo(static_cast<ecs::ComponentId>(id)).name);
        }
    }
    return s;
}

} // namespace

TEST_CASE("rollback spike: Box2D snapshots restore exactly, and cost", "[.][spike]") {
    const Tuning t = createDefaultTuning();
    constexpr u32 kWarmup = 900; // 15 s in: rigs mixed up, parts broken off
    constexpr u32 kWindow = 8;   // frames a rollback re-simulates
    for (u32 id = 0; id < kContestCount; ++id) {
        ContestSetup setup;
        setup.contest = static_cast<ContestType>(id);
        setup.playerCount = 4;
        for (u32 p = 0; p < 4; ++p) {
            setup.designs[p] = createStarterBlueprint(p);
        }
        setup.seed = 7;
        auto arena = createContestArena(t, setup);
        startContest(*arena);

        auto start = Clock::now();
        for (u64 tick = 0; tick < kWarmup; ++tick) {
            arena->step(makeFrames(tick, 0));
        }
        const f64 tickMicros = getMicrosSince(start) / kWarmup;

        const b2WorldId world = ecs::getSingleton<physics::PhysicsWorld>(arena->world).id;
        const int bytes = b2World_GetSnapshot(world, nullptr, 0);
        REQUIRE(bytes > 0);
        std::vector<u8> image(static_cast<size_t>(bytes));

        constexpr int kRepeats = 200;
        start = Clock::now();
        for (int i = 0; i < kRepeats; ++i) {
            REQUIRE(b2World_GetSnapshot(world, image.data(), bytes) == bytes);
        }
        const f64 saveMicros = getMicrosSince(start) / kRepeats;

        // The reference: the next kWindow physics steps from here.
        const u64 reference = stepPhysics(world, t, kWindow);
        // Mispredict (different motors would do the same: the bodies move differently), then
        // restore in place and run the same window again.
        b2Body_ApplyLinearImpulseToCenter(
            arena->world.get<physics::RigidBody>(findContestant(arena->world, 0)->rig)->id,
            b2Vec2{50.0f, 50.0f}, true);
        stepPhysics(world, t, kWindow);
        start = Clock::now();
        REQUIRE(b2World_RestoreFromSnapshot(world, image.data(), bytes));
        const f64 restoreMicros = getMicrosSince(start);
        const u64 again = stepPhysics(world, t, kWindow);
        CHECK(again == reference);

        // A fresh world built from the same image must agree too.
        const b2WorldId copy = b2CreateWorldFromSnapshot(image.data(), bytes, 0);
        REQUIRE(B2_IS_NON_NULL(copy));
        CHECK(stepPhysics(copy, t, kWindow) == reference);
        b2DestroyWorld(copy);

        const EcsSize ecs = measureEcsSize(arena->world);
        std::printf("event %u: tick %.1f us | box2d snapshot %d B, save %.1f us, restore %.1f us | "
                    "ecs %u entities, ~%llu B in tables, %u non-trivial component types\n",
                    id, tickMicros, bytes, saveMicros, restoreMicros, ecs.entities,
                    static_cast<unsigned long long>(ecs.tableBytes), ecs.nonTrivialTypes);
    }
}
