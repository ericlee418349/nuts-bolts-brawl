#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

#include "assert_capture.hpp"
#include "core/rng.hpp"
#include "ecs/sparse_set.hpp"
#include "ecs/world.hpp"
#include "lifetime_tracker.hpp"
#include "test_components.hpp"

using po::u32;
using po::ecs::Entity;
using po::ecs::SparseSet;
using po::ecs::World;
using po::test::AssertFailure;
using po::test::LifetimeTracker;
using po::test::Pos;
using po::test::ScopedThrowingAsserts;
using po::test::Stunned;
using po::test::Vel;

namespace {

// Non-trivial Table component: tracks lifetimes and owns heap memory (string beyond SSO).
struct Named {
    LifetimeTracker tracker;
    std::string name;
};

// Non-trivial Sparse component.
struct TrackedFlag {
    LifetimeTracker tracker;
    u32 value = 0;
};

std::string nameFor(u32 i) {
    return "entity-with-a-long-name-" + std::to_string(i);
}

} // namespace

template <>
inline constexpr po::ecs::Storage po::ecs::kStorageOf<TrackedFlag> = po::ecs::Storage::Sparse;

TEST_CASE("World add/remove migrates between archetypes", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    auto e = w.spawnWith(Pos{1, 2});
    w.add<Vel>(e, Vel{3, 4});
    REQUIRE(w.get<Pos>(e)->x == 1);
    REQUIRE(w.get<Vel>(e)->y == 4);
    w.remove<Pos>(e);
    REQUIRE_FALSE(w.has<Pos>(e));
    REQUIRE(w.get<Vel>(e)->x == 3);
    auto before = w.archetypeCount();
    w.add<Pos>(e, Pos{});
    w.remove<Pos>(e); // the second trip takes the same edges and creates no archetype
    REQUIRE(w.archetypeCount() == before);
}

TEST_CASE("World keeps records valid after swap-remove", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    std::vector<Entity> entities;
    for (u32 i = 0; i < 1000; ++i) {
        entities.push_back(w.spawnWith(Pos{static_cast<float>(i), 0}));
    }

    // Deterministic choice of 500 victims: partial Fisher-Yates with Pcg32(7, 7).
    std::vector<u32> order(1000);
    for (u32 i = 0; i < 1000; ++i) {
        order[i] = i;
    }
    po::Pcg32 rng(7, 7);
    for (u32 i = 0; i < 500; ++i) {
        const u32 j = i + rng.nextBelow(1000 - i);
        std::swap(order[i], order[j]);
    }
    std::vector<bool> destroyed(1000, false);
    for (u32 i = 0; i < 500; ++i) {
        w.destroy(entities[order[i]]);
        destroyed[order[i]] = true;
    }

    REQUIRE(w.entityCount() == 500);
    for (u32 i = 0; i < 1000; ++i) {
        if (destroyed[i]) {
            REQUIRE_FALSE(w.alive(entities[i]));
            REQUIRE(w.get<Pos>(entities[i]) == nullptr);
        } else {
            REQUIRE(w.alive(entities[i]));
            REQUIRE(w.get<Pos>(entities[i])->x == static_cast<float>(i));
        }
    }
}

TEST_CASE("Destroyed entity handles become stale", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    const Entity e = w.spawnWith(Pos{5, 6});
    w.destroy(e);
    REQUIRE_FALSE(w.alive(e));
    REQUIRE(w.get<Pos>(e) == nullptr);
    REQUIRE_FALSE(w.has<Pos>(e));

    const Entity reused = w.spawn();
    REQUIRE(reused.index() == e.index());
    REQUIRE(reused.generation() != e.generation());
    REQUIRE(w.alive(reused));
    REQUIRE_FALSE(w.alive(e));
    REQUIRE(w.get<Pos>(e) == nullptr);
}

TEST_CASE("Sparse components do not change archetype", "[ecs][world][sparse]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Stunned>("Stunned");
    const Entity e = w.spawnWith(Pos{1, 1});
    const u32 before = w.archetypeOf(e);
    const u32 archetypes = w.archetypeCount();

    w.add<Stunned>(e, Stunned{2.5f});
    REQUIRE(w.archetypeOf(e) == before);
    REQUIRE(w.archetypeCount() == archetypes);
    REQUIRE(w.has<Stunned>(e));
    REQUIRE(w.get<Stunned>(e)->t == 2.5f);

    w.add<Stunned>(e, Stunned{4.0f}); // overwrite in place
    REQUIRE(w.get<Stunned>(e)->t == 4.0f);

    w.remove<Stunned>(e);
    REQUIRE_FALSE(w.has<Stunned>(e));
    REQUIRE(w.archetypeOf(e) == before);

    w.add<Stunned>(e, Stunned{1.0f});
    w.destroy(e);
    REQUIRE_FALSE(w.has<Stunned>(e));
    REQUIRE(w.get<Stunned>(e) == nullptr);

    // The reused index must find an empty sparse slot: SparseSet::emplace asserts if a stale
    // entry for the same index was left behind by destroy.
    const Entity reused = w.spawn();
    REQUIRE(reused.index() == e.index());
    REQUIRE_FALSE(w.has<Stunned>(reused));
    REQUIRE_NOTHROW(w.add<Stunned>(reused, Stunned{3.0f}));
    REQUIRE(w.get<Stunned>(reused)->t == 3.0f);
}

TEST_CASE("Non-trivial components are constructed and destroyed exactly once", "[ecs][world]") {
    LifetimeTracker::reset();
    {
        World w;
        w.registerComponent<Pos>("Pos");
        w.registerComponent<Vel>("Vel");
        w.registerComponent<Named>("Named");
        w.registerComponent<TrackedFlag>("TrackedFlag");

        std::vector<Entity> entities;
        for (u32 i = 0; i < 300; ++i) {
            entities.push_back(w.spawnWith(Named{{}, nameFor(i)}));
            w.add<TrackedFlag>(entities.back(), TrackedFlag{{}, i});
        }
        // Three archetype migrations: {Named} -> {Pos,Named} -> {Pos,Vel,Named} -> {Vel,Named}.
        for (const Entity e : entities) {
            w.add<Pos>(e, Pos{1, 2});
        }
        for (const Entity e : entities) {
            w.add<Vel>(e, Vel{3, 4});
        }
        for (const Entity e : entities) {
            w.remove<Pos>(e);
        }
        REQUIRE(LifetimeTracker::alive() == 600);

        for (u32 i = 0; i < 300; i += 2) {
            w.destroy(entities[i]);
        }
        REQUIRE(LifetimeTracker::alive() == 300);
        for (u32 i = 1; i < 300; i += 2) {
            REQUIRE(w.get<Named>(entities[i])->name == nameFor(i));
            REQUIRE(w.get<TrackedFlag>(entities[i])->value == i);
            REQUIRE(w.get<Vel>(entities[i])->x == 3);
            REQUIRE_FALSE(w.has<Pos>(entities[i]));
        }
    }
    REQUIRE(LifetimeTracker::alive() == 0);
    REQUIRE(LifetimeTracker::copyCount() == 0);
}

TEST_CASE("World spawnWith places entities directly in the target archetype", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    w.registerComponent<Stunned>("Stunned");

    const Entity empty = w.spawn();
    REQUIRE(w.archetypeOf(empty) == 0); // the empty archetype always has id 0
    REQUIRE(w.archetype(0).componentIds().empty());

    const Entity e = w.spawnWith(Vel{3, 4}, Stunned{1.0f}, Pos{1, 2});
    REQUIRE(w.archetypeCount() == 2); // only {Pos, Vel}; no intermediate archetypes
    REQUIRE(w.archetype(w.archetypeOf(e)).componentIds().size() == 2);
    REQUIRE(w.get<Pos>(e)->y == 2);
    REQUIRE(w.get<Vel>(e)->x == 3);
    REQUIRE(w.get<Stunned>(e)->t == 1.0f);

    // A Table add with a value for an existing component overwrites without migrating.
    const u32 arch = w.archetypeOf(e);
    w.add<Pos>(e, Pos{9, 9});
    REQUIRE(w.archetypeOf(e) == arch);
    REQUIRE(w.get<Pos>(e)->x == 9);

    // Removing an absent component is a no-op.
    w.remove<Pos>(empty);
    w.remove<Stunned>(empty);
    REQUIRE(w.archetypeOf(empty) == 0);
    REQUIRE(w.entityCount() == 2);
}

TEST_CASE("World reuses freed indices in FIFO order", "[ecs][world]") {
    World w;
    const Entity a = w.spawn();
    const Entity b = w.spawn();
    const Entity c = w.spawn();
    REQUIRE(a.generation() == 1);
    w.destroy(b);
    w.destroy(a);
    w.destroy(c);
    REQUIRE(w.spawn().index() == b.index());
    REQUIRE(w.spawn().index() == a.index());
    const Entity c2 = w.spawn();
    REQUIRE(c2.index() == c.index());
    REQUIRE(c2.generation() == 2);
    REQUIRE(w.spawn().index() == 3); // free list exhausted: fresh index
}

TEST_CASE("World asserts on structural changes to dead entities", "[ecs][world]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Stunned>("Stunned");
    const Entity e = w.spawn();
    w.destroy(e);
    REQUIRE_THROWS_AS(w.destroy(e), AssertFailure);
    REQUIRE_THROWS_AS(w.add<Pos>(e, Pos{}), AssertFailure);
    REQUIRE_THROWS_AS(w.add<Stunned>(e, Stunned{}), AssertFailure);
    REQUIRE_THROWS_AS(w.remove<Pos>(e), AssertFailure);
    REQUIRE_FALSE(w.alive(Entity{}));
    REQUIRE(w.get<Pos>(Entity{}) == nullptr);
}

TEST_CASE("SparseSet stores values densely and swap-and-pops", "[ecs][sparse]") {
    SparseSet<Stunned> s;
    const Entity a = Entity::make(3, 1);
    const Entity b = Entity::make(SparseSet<Stunned>::kPageSize * 2 + 5, 1); // lands on a later page
    const Entity c = Entity::make(7, 1);
    s.emplace(a, Stunned{1});
    s.emplace(b, Stunned{2});
    s.emplace(c, Stunned{3});
    REQUIRE(s.size() == 3);
    REQUIRE(s.contains(b));
    REQUIRE_FALSE(s.contains(Entity::make(3, 2)));                                 // stale generation of a
    REQUIRE_FALSE(s.contains(Entity::make(SparseSet<Stunned>::kPageSize + 1, 1))); // unallocated page
    REQUIRE(s.get(Entity::make(3, 2)) == nullptr);

    s.emplace(a, Stunned{10}); // overwrite keeps size
    REQUIRE(s.size() == 3);
    REQUIRE(s.get(a)->t == 10);

    s.remove(a); // c moves into a's dense slot
    REQUIRE(s.size() == 2);
    REQUIRE_FALSE(s.contains(a));
    REQUIRE(s.entities()[0] == c);
    REQUIRE(s.values()[0].t == 3);
    REQUIRE(s.get(c)->t == 3);
    REQUIRE(s.get(b)->t == 2);

    s.remove(a); // removing an absent entity is a no-op
    REQUIRE(s.size() == 2);
}
