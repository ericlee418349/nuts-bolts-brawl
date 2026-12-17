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

void RegisterAll(World& w) {
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Vel>("Vel");
    w.RegisterComponent<Big>("Big");
    w.RegisterComponent<Stunned>("Stunned");
}

} // namespace

TEST_CASE("Query visits matching archetypes only", "[ecs][query]") {
    World w;
    RegisterAll(w);
    for (int i = 0; i < 3; ++i) {
        w.SpawnWith(Pos{});
    }
    for (int i = 0; i < 2; ++i) {
        w.SpawnWith(Pos{}, Vel{});
    }
    w.SpawnWith(Vel{});

    REQUIRE(w.Query<Pos>().Count() == 5);
    REQUIRE(w.Query<Pos, Vel>().Count() == 2);
    REQUIRE(w.Query<Pos>(Without<Vel>{}).Count() == 3);

    u32 visited = 0;
    w.Query<Pos, Vel>().Each([&](Entity e, Pos&, Vel&) {
        REQUIRE(w.Has<Pos>(e));
        REQUIRE(w.Has<Vel>(e));
        ++visited;
    });
    REQUIRE(visited == 2);
}

TEST_CASE("Query cache picks up archetypes created later", "[ecs][query]") {
    World w;
    RegisterAll(w);
    for (int i = 0; i < 3; ++i) {
        w.SpawnWith(Pos{});
    }
    REQUIRE(w.Query<Pos>().Count() == 3);
    const u64 scannedBefore = w.GetQueryCacheStats().archetypesScanned;
    const u32 archetypesBefore = w.ArchetypeCount();

    const Entity late = w.SpawnWith(Pos{}, Big{});
    const u32 created = w.ArchetypeCount() - archetypesBefore;
    REQUIRE(created == 1);

    REQUIRE(w.Query<Pos>().Count() == 4);
    REQUIRE(w.GetQueryCacheStats().archetypesScanned - scannedBefore == created);

    bool hasSeenLate = false;
    w.Query<Pos>().Each([&](Entity e, Pos&) { hasSeenLate = hasSeenLate || e == late; });
    REQUIRE(hasSeenLate);
    // No new archetype since the last scan: nothing is rescanned.
    REQUIRE(w.GetQueryCacheStats().archetypesScanned - scannedBefore == created);
}

TEST_CASE("eachChunk yields contiguous spans", "[ecs][query]") {
    World w;
    RegisterAll(w);
    constexpr u32 COUNT = 10000;
    Entity first;
    for (u32 i = 0; i < COUNT; ++i) {
        const Entity e = w.SpawnWith(Pos{0.0f, 0.0f}, Vel{static_cast<float>(i), 1.0f});
        if (i == 0) {
            first = e;
        }
    }

    u32 chunks = 0;
    u32 total = 0;
    w.Query<Pos, Vel>().EachChunk([&](std::span<const Entity> ents, std::span<Pos> pos, std::span<Vel> vel) {
        REQUIRE(ents.size() == pos.size());
        REQUIRE(pos.size() == vel.size());
        for (std::size_t i = 0; i < pos.size(); ++i) {
            pos[i].x += vel[i].x;
        }
        total += static_cast<u32>(pos.size());
        ++chunks;
    });

    const u32 capacity = w.GetArchetype(w.GetArchetypeId(first)).CapacityPerChunk();
    REQUIRE(total == COUNT);
    REQUIRE(chunks == (COUNT + capacity - 1) / capacity);

    u32 checked = 0;
    w.Query<Pos, Vel>().Each([&](Entity, Pos& p, Vel& v) {
        if (p.x == v.x) {
            ++checked;
        }
    });
    REQUIRE(checked == COUNT);
}

TEST_CASE("Structural change during iteration asserts", "[ecs][query]") {
    World w;
    RegisterAll(w);
    const Entity e = w.SpawnWith(Pos{});
    {
        ScopedThrowingAsserts g;
        REQUIRE_THROWS_AS(w.Query<Pos>().Each([&](Entity, Pos&) { w.Add<Vel>(e, Vel{}); }), AssertFailure);
        REQUIRE_THROWS_AS(w.Query<Pos>().Each([&](Entity, Pos&) { w.Remove<Pos>(e); }), AssertFailure);
        REQUIRE_THROWS_AS(w.Query<Pos>().Each([&](Entity, Pos&) { w.Spawn(); }), AssertFailure);
        REQUIRE_THROWS_AS(w.Query<Pos>().Each([&](Entity, Pos&) { w.Destroy(e); }), AssertFailure);
        REQUIRE_THROWS_AS(w.Query<Pos>().EachChunk(
                              [&](std::span<const Entity>, std::span<Pos>) { w.Add<Stunned>(e, Stunned{}); }),
                          AssertFailure);
    }

    // The guard unwound with the exception: the World is unchanged and accepts structural changes again.
    REQUIRE(w.IsAlive(e));
    REQUIRE_FALSE(w.Has<Vel>(e));
    REQUIRE_FALSE(w.Has<Stunned>(e));
    REQUIRE(w.EntityCount() == 1);
    w.Add<Vel>(e, Vel{1.0f, 2.0f});
    REQUIRE(w.Query<Pos, Vel>().Count() == 1);
}

TEST_CASE("Mixed sparse/table query filters by sparse membership", "[ecs][query][sparse]") {
    World w;
    RegisterAll(w);
    Entity es[5];
    for (Entity& e : es) {
        e = w.SpawnWith(Pos{});
    }
    w.Add<Stunned>(es[1], Stunned{1.0f});
    w.Add<Stunned>(es[3], Stunned{3.0f});

    REQUIRE(w.Query<Pos, Stunned>().Count() == 2);
    REQUIRE(w.Query<Stunned>().Count() == 2);
    REQUIRE(w.Query<Pos>(Without<Stunned>{}).Count() == 3);

    float sum = 0.0f;
    w.Query<Pos, Stunned>().Each([&](Entity, Pos&, Stunned& s) { sum += s.t; });
    REQUIRE(sum == 4.0f);
}

TEST_CASE("Iteration over existing archetypes does not allocate", "[ecs][query][alloc]") {
    World w;
    RegisterAll(w);
    for (int i = 0; i < 100; ++i) {
        w.SpawnWith(Pos{}, Vel{1.0f, 1.0f});
        w.SpawnWith(Pos{});
    }
    auto step = [](Entity, Pos& p, Vel& v) { p.x += v.x; };
    w.Query<Pos, Vel>().Each(step); // warm-up: creates the cache entry

    AllocScope scope;
    w.Query<Pos, Vel>().Each(step);
    REQUIRE(scope.CountSinceStart() == 0);
}
