#include <catch2/catch_test_macros.hpp>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/world.hpp"
#include "test_components.hpp"

using nuts_bolts::u32;
using nuts_bolts::u64;
using nuts_bolts::ecs::Entity;
using nuts_bolts::ecs::Without;
using nuts_bolts::ecs::World;
using nuts_bolts::test::AllocScope;
using nuts_bolts::test::AssertFailure;
using nuts_bolts::test::Big;
using nuts_bolts::test::Pos;
using nuts_bolts::test::ScopedThrowingAsserts;
using nuts_bolts::test::Stunned;
using nuts_bolts::test::Vel;

namespace {

void registerAll(World& w) {
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    w.registerComponent<Big>("Big");
    w.registerComponent<Stunned>("Stunned");
}

} // namespace

TEST_CASE("Query visits matching archetypes only", "[ecs][query]") {
    World w;
    registerAll(w);
    for (int i = 0; i < 3; ++i) {
        w.spawnWith(Pos{});
    }
    for (int i = 0; i < 2; ++i) {
        w.spawnWith(Pos{}, Vel{});
    }
    w.spawnWith(Vel{});

    REQUIRE(w.query<Pos>().count() == 5);
    REQUIRE(w.query<Pos, Vel>().count() == 2);
    REQUIRE(w.query<Pos>(Without<Vel>{}).count() == 3);

    u32 visited = 0;
    w.query<Pos, Vel>().each([&](Entity e, Pos&, Vel&) {
        REQUIRE(w.has<Pos>(e));
        REQUIRE(w.has<Vel>(e));
        ++visited;
    });
    REQUIRE(visited == 2);
}

TEST_CASE("Query cache picks up archetypes created later", "[ecs][query]") {
    World w;
    registerAll(w);
    for (int i = 0; i < 3; ++i) {
        w.spawnWith(Pos{});
    }
    REQUIRE(w.query<Pos>().count() == 3);
    const u64 scannedBefore = w.queryCacheStats().archetypesScanned;
    const u32 archetypesBefore = w.archetypeCount();

    const Entity late = w.spawnWith(Pos{}, Big{});
    const u32 created = w.archetypeCount() - archetypesBefore;
    REQUIRE(created == 1);

    REQUIRE(w.query<Pos>().count() == 4);
    REQUIRE(w.queryCacheStats().archetypesScanned - scannedBefore == created);

    bool hasSeenLate = false;
    w.query<Pos>().each([&](Entity e, Pos&) { hasSeenLate = hasSeenLate || e == late; });
    REQUIRE(hasSeenLate);
    // No new archetype since the last scan: nothing is rescanned.
    REQUIRE(w.queryCacheStats().archetypesScanned - scannedBefore == created);
}

TEST_CASE("eachChunk yields contiguous spans", "[ecs][query]") {
    World w;
    registerAll(w);
    constexpr u32 kCount = 10000;
    Entity first;
    for (u32 i = 0; i < kCount; ++i) {
        const Entity e = w.spawnWith(Pos{0.0f, 0.0f}, Vel{static_cast<float>(i), 1.0f});
        if (i == 0) {
            first = e;
        }
    }

    u32 chunks = 0;
    u32 total = 0;
    w.query<Pos, Vel>().eachChunk([&](std::span<const Entity> ents, std::span<Pos> pos, std::span<Vel> vel) {
        REQUIRE(ents.size() == pos.size());
        REQUIRE(pos.size() == vel.size());
        for (std::size_t i = 0; i < pos.size(); ++i) {
            pos[i].x += vel[i].x;
        }
        total += static_cast<u32>(pos.size());
        ++chunks;
    });

    const u32 capacity = w.getArchetype(w.getArchetypeId(first)).capacityPerChunk();
    REQUIRE(total == kCount);
    REQUIRE(chunks == (kCount + capacity - 1) / capacity);

    u32 checked = 0;
    w.query<Pos, Vel>().each([&](Entity, Pos& p, Vel& v) {
        if (p.x == v.x) {
            ++checked;
        }
    });
    REQUIRE(checked == kCount);
}

TEST_CASE("Structural change during iteration asserts", "[ecs][query]") {
    World w;
    registerAll(w);
    const Entity e = w.spawnWith(Pos{});
    {
        ScopedThrowingAsserts g;
        REQUIRE_THROWS_AS(w.query<Pos>().each([&](Entity, Pos&) { w.add<Vel>(e, Vel{}); }), AssertFailure);
        REQUIRE_THROWS_AS(w.query<Pos>().each([&](Entity, Pos&) { w.remove<Pos>(e); }), AssertFailure);
        REQUIRE_THROWS_AS(w.query<Pos>().each([&](Entity, Pos&) { w.spawn(); }), AssertFailure);
        REQUIRE_THROWS_AS(w.query<Pos>().each([&](Entity, Pos&) { w.destroy(e); }), AssertFailure);
        REQUIRE_THROWS_AS(w.query<Pos>().eachChunk(
                              [&](std::span<const Entity>, std::span<Pos>) { w.add<Stunned>(e, Stunned{}); }),
                          AssertFailure);
    }

    // The guard unwound with the exception: the World is unchanged and accepts structural changes again.
    REQUIRE(w.isAlive(e));
    REQUIRE_FALSE(w.has<Vel>(e));
    REQUIRE_FALSE(w.has<Stunned>(e));
    REQUIRE(w.entityCount() == 1);
    w.add<Vel>(e, Vel{1.0f, 2.0f});
    REQUIRE(w.query<Pos, Vel>().count() == 1);
}

TEST_CASE("Mixed sparse/table query filters by sparse membership", "[ecs][query][sparse]") {
    World w;
    registerAll(w);
    Entity es[5];
    for (Entity& e : es) {
        e = w.spawnWith(Pos{});
    }
    w.add<Stunned>(es[1], Stunned{1.0f});
    w.add<Stunned>(es[3], Stunned{3.0f});

    REQUIRE(w.query<Pos, Stunned>().count() == 2);
    REQUIRE(w.query<Stunned>().count() == 2);
    REQUIRE(w.query<Pos>(Without<Stunned>{}).count() == 3);

    float sum = 0.0f;
    w.query<Pos, Stunned>().each([&](Entity, Pos&, Stunned& s) { sum += s.t; });
    REQUIRE(sum == 4.0f);
}

TEST_CASE("Iteration over existing archetypes does not allocate", "[ecs][query][alloc]") {
    World w;
    registerAll(w);
    for (int i = 0; i < 100; ++i) {
        w.spawnWith(Pos{}, Vel{1.0f, 1.0f});
        w.spawnWith(Pos{});
    }
    auto step = [](Entity, Pos& p, Vel& v) { p.x += v.x; };
    w.query<Pos, Vel>().each(step); // warm-up: creates the cache entry

    AllocScope scope;
    w.query<Pos, Vel>().each(step);
    REQUIRE(scope.countSinceStart() == 0);
}
