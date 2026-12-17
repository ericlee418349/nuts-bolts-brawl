#include <catch2/catch_test_macros.hpp>

#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "core/rng.hpp"
#include "ecs/sparse_set.hpp"
#include "ecs/world.hpp"
#include "lifetime_tracker.hpp"
#include "test_components.hpp"

using nuts_bolts::u32;
using nuts_bolts::ecs::Entity;
using nuts_bolts::ecs::SparseSet;
using nuts_bolts::ecs::World;
using nuts_bolts::test::AllocScope;
using nuts_bolts::test::AssertFailure;
using nuts_bolts::test::FailAllocationsScope;
using nuts_bolts::test::LifetimeTracker;
using nuts_bolts::test::Poisoned;
using nuts_bolts::test::Pos;
using nuts_bolts::test::ScopedThrowingAsserts;
using nuts_bolts::test::Stunned;
using nuts_bolts::test::ThrowOnCopy;
using nuts_bolts::test::Vel;

namespace {

// Non-trivial Table component: tracks lifetimes and owns heap memory (string beyond SSO).
struct Named {
    LifetimeTracker tracker;
    std::string name;
};

// Non-trivial Sparse component (in-type storage trait).
struct TrackedFlag {
    static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Sparse;
    LifetimeTracker tracker;
    u32 value = 0;
};

// Sparse component that tests deliberately never register.
struct UnregisteredSparse {
    static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Sparse;
    float v;
};

std::string makeName(u32 i) {
    return "entity-with-a-long-name-" + std::to_string(i);
}

} // namespace

TEST_CASE("World add/remove migrates between archetypes", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    auto e = w.spawnWith(Pos{1, 2});
    w.add<Vel>(e, Vel{3, 4});
    REQUIRE(w.get<Pos>(e)->x == 1.0f);
    REQUIRE(w.get<Vel>(e)->y == 4.0f);
    w.remove<Pos>(e);
    REQUIRE_FALSE(w.has<Pos>(e));
    REQUIRE(w.get<Vel>(e)->x == 3.0f);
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
    nuts_bolts::Pcg32 rng(7, 7);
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
            REQUIRE_FALSE(w.isAlive(entities[i]));
            REQUIRE(w.get<Pos>(entities[i]) == nullptr);
        } else {
            REQUIRE(w.isAlive(entities[i]));
            REQUIRE(w.get<Pos>(entities[i])->x == static_cast<float>(i));
        }
    }
}

TEST_CASE("Destroyed entity handles become stale", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    const Entity e = w.spawnWith(Pos{5, 6});
    w.destroy(e);
    REQUIRE_FALSE(w.isAlive(e));
    REQUIRE(w.get<Pos>(e) == nullptr);
    REQUIRE_FALSE(w.has<Pos>(e));

    const Entity reused = w.spawn();
    REQUIRE(reused.index() == e.index());
    REQUIRE(reused.generation() != e.generation());
    REQUIRE(w.isAlive(reused));
    REQUIRE_FALSE(w.isAlive(e));
    REQUIRE(w.get<Pos>(e) == nullptr);
}

TEST_CASE("Sparse components do not change archetype", "[ecs][world][sparse]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Stunned>("Stunned");
    const Entity e = w.spawnWith(Pos{1, 1});
    const u32 before = w.getArchetypeId(e);
    const u32 archetypes = w.archetypeCount();

    w.add<Stunned>(e, Stunned{2.5f});
    REQUIRE(w.getArchetypeId(e) == before);
    REQUIRE(w.archetypeCount() == archetypes);
    REQUIRE(w.has<Stunned>(e));
    REQUIRE(w.get<Stunned>(e)->t == 2.5f);

    w.add<Stunned>(e, Stunned{4.0f}); // overwrite in place
    REQUIRE(w.get<Stunned>(e)->t == 4.0f);

    w.remove<Stunned>(e);
    REQUIRE_FALSE(w.has<Stunned>(e));
    REQUIRE(w.getArchetypeId(e) == before);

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
            entities.push_back(w.spawnWith(Named{{}, makeName(i)}));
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
        REQUIRE(LifetimeTracker::isAlive() == 600);

        for (u32 i = 0; i < 300; i += 2) {
            w.destroy(entities[i]);
        }
        REQUIRE(LifetimeTracker::isAlive() == 300);
        for (u32 i = 1; i < 300; i += 2) {
            REQUIRE(w.get<Named>(entities[i])->name == makeName(i));
            REQUIRE(w.get<TrackedFlag>(entities[i])->value == i);
            REQUIRE(w.get<Vel>(entities[i])->x == 3.0f);
            REQUIRE_FALSE(w.has<Pos>(entities[i]));
        }
    }
    REQUIRE(LifetimeTracker::isAlive() == 0);
    REQUIRE(LifetimeTracker::copyCount() == 0);
}

TEST_CASE("World spawnWith places entities directly in the target archetype", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    w.registerComponent<Stunned>("Stunned");

    const Entity empty = w.spawn();
    REQUIRE(w.getArchetypeId(empty) == 0); // the empty archetype always has id 0
    REQUIRE(w.getArchetype(0).componentIds().empty());

    const Entity e = w.spawnWith(Vel{3, 4}, Stunned{1.0f}, Pos{1, 2});
    REQUIRE(w.archetypeCount() == 2); // only {Pos, Vel}; no intermediate archetypes
    REQUIRE(w.getArchetype(w.getArchetypeId(e)).componentIds().size() == 2);
    REQUIRE(w.get<Pos>(e)->y == 2.0f);
    REQUIRE(w.get<Vel>(e)->x == 3.0f);
    REQUIRE(w.get<Stunned>(e)->t == 1.0f);

    // A Table add with a value for an existing component overwrites without migrating.
    const u32 arch = w.getArchetypeId(e);
    w.add<Pos>(e, Pos{9, 9});
    REQUIRE(w.getArchetypeId(e) == arch);
    REQUIRE(w.get<Pos>(e)->x == 9.0f);

    // Removing an absent component is a no-op.
    w.remove<Pos>(empty);
    w.remove<Stunned>(empty);
    REQUIRE(w.getArchetypeId(empty) == 0);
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
    REQUIRE_FALSE(w.isAlive(Entity{}));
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
    REQUIRE(s.get(a)->t == 10.0f);

    s.remove(a); // c moves into a's dense slot
    REQUIRE(s.size() == 2);
    REQUIRE_FALSE(s.contains(a));
    REQUIRE(s.entities()[0] == c);
    REQUIRE(s.values()[0].t == 3.0f);
    REQUIRE(s.get(c)->t == 3.0f);
    REQUIRE(s.get(b)->t == 2.0f);

    s.remove(a); // removing an absent entity is a no-op
    REQUIRE(s.size() == 2);
}

TEST_CASE("World fixes up records when rows move across chunks", "[ecs][world]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    const Entity probe = w.spawnWith(Pos{}, Vel{});
    const u32 arch = w.getArchetypeId(probe);
    const u32 cap = w.getArchetype(arch).capacityPerChunk();
    w.destroy(probe);

    // Four chunks: three full, the last one half full.
    const u32 n = cap * 3 + cap / 2;
    std::vector<Entity> es;
    for (u32 i = 0; i < n; ++i) {
        es.push_back(w.spawnWith(Pos{static_cast<float>(i), 0}, Vel{0, static_cast<float>(i)}));
    }
    REQUIRE(w.getArchetype(arch).chunkCount() == 4);
    REQUIRE(w.chunks().pooledChunks() == 0);

    // Destroy cap/2 entities spread over chunks 0 and 1. Every hole is filled from the last
    // chunk, which therefore empties and goes back to the pool.
    std::vector<bool> destroyed(n, false);
    for (u32 k = 0; k < cap / 2; ++k) {
        const u32 i = k * 3;
        w.destroy(es[i]);
        destroyed[i] = true;
    }
    REQUIRE(w.getArchetype(arch).chunkCount() == 3);
    REQUIRE(w.chunks().pooledChunks() == 1);
    REQUIRE(w.entityCount() == n - cap / 2);

    // Migration variant: removing Vel from cap entities in the early chunks moves them to {Pos}
    // and refills their rows from the (current) last chunk, which empties as well.
    std::vector<bool> migrated(n, false);
    for (u32 k = 0; k < cap; ++k) {
        const u32 i = k * 3 + 1;
        w.remove<Vel>(es[i]);
        migrated[i] = true;
    }
    REQUIRE(w.getArchetype(arch).chunkCount() == 2);
    REQUIRE(w.getArchetype(arch).size() == n - cap / 2 - cap);

    for (u32 i = 0; i < n; ++i) {
        if (destroyed[i]) {
            REQUIRE_FALSE(w.isAlive(es[i]));
            continue;
        }
        REQUIRE(w.isAlive(es[i]));
        REQUIRE(w.get<Pos>(es[i])->x == static_cast<float>(i));
        if (migrated[i]) {
            REQUIRE_FALSE(w.has<Vel>(es[i]));
        } else {
            REQUIRE(w.getArchetypeId(es[i]) == arch);
            REQUIRE(w.get<Vel>(es[i])->y == static_cast<float>(i));
        }
    }
    u32 visited = 0;
    w.query<Pos, Vel>().each([&](Entity e, Pos& p, Vel& v) {
        REQUIRE(p.x == v.y);
        REQUIRE(es[static_cast<u32>(p.x)] == e);
        ++visited;
    });
    REQUIRE(visited == n - cap / 2 - cap);
}

TEST_CASE("World steady-state spawn/destroy and migration allocate nothing", "[ecs][world][alloc]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    w.registerComponent<Stunned>("Stunned");
    constexpr u32 kLive = 256;
    std::vector<Entity> live;
    for (u32 i = 0; i < kLive; ++i) {
        live.push_back(w.spawnWith(Pos{}, Vel{}, Stunned{}));
    }

    // Each step recycles the oldest entity through the FIFO free list and migrates another one
    // {Pos, Vel} -> {Pos} -> {Pos, Vel} between archetypes that already exist.
    const auto step = [&](u32 i) {
        const u32 slot = i % kLive;
        w.destroy(live[slot]);
        live[slot] = w.spawnWith(Pos{static_cast<float>(i), 0}, Vel{1, 1}, Stunned{0.5f});
        const Entity m = live[(i * 7 + 3) % kLive];
        w.remove<Vel>(m);
        w.add<Vel>(m, Vel{2, 2});
    };
    for (u32 i = 0; i < kLive; ++i) {
        step(i); // warm-up: every archetype, chunk and sparse page now exists
    }

    AllocScope scope;
    for (u32 i = kLive; i < kLive + 1000; ++i) {
        step(i);
    }
    REQUIRE(scope.countSinceStart() == 0);
    REQUIRE(w.entityCount() == kLive);
}

TEST_CASE("spawn never loses an entity index when allocation fails", "[ecs][world][lifetime]") {
    World w;
    // Enough entities that some new chunks are needed while records_ still has spare capacity,
    // so the injected failure hits place() after an index was already taken.
    constexpr u32 kTarget = 20000;
    u32 failures = 0;
    while (w.entityCount() < kTarget) {
        try {
            FailAllocationsScope fail;
            (void)w.spawn();
        } catch (const std::bad_alloc&) {
            ++failures;
            (void)w.spawn(); // retry with allocation allowed
        }
    }
    REQUIRE(failures > 0);

    // Indices are handed out densely, so a lost index would leave one of 0..kTarget-1 unused
    // and push a later spawn to index kTarget or beyond.
    const Entity next = w.spawn();
    REQUIRE(next.index() < kTarget + failures);
    std::vector<bool> seen(kTarget + failures + 1, false);
    u32 alive = 0;
    for (u32 index = 0; index < seen.size(); ++index) {
        for (u32 gen = 1; gen < 8; ++gen) {
            if (w.isAlive(Entity::make(index, gen))) {
                seen[index] = true;
                ++alive;
            }
        }
    }
    REQUIRE(alive == kTarget + 1);
    for (u32 index = 0; index <= kTarget; ++index) {
        REQUIRE(seen[index]);
    }
}

TEST_CASE("spawnWith leaves the World unchanged when copying a component throws", "[ecs][world][lifetime]") {
    LifetimeTracker::reset();
    {
        World w;
        w.registerComponent<Pos>("Pos");
        w.registerComponent<Named>("Named");
        w.registerComponent<ThrowOnCopy>("ThrowOnCopy");
        const Entity keep = w.spawnWith(Pos{1, 2}, Named{{}, makeName(1)}, ThrowOnCopy{7});
        const u32 arch = w.getArchetypeId(keep);
        const u32 count = w.entityCount();
        const u32 rows = w.getArchetype(arch).size();

        const Named named{{}, makeName(2)};
        const ThrowOnCopy bad{8};
        const int alive = LifetimeTracker::isAlive();
        ThrowOnCopy::copiesBeforeThrow = 0;
        REQUIRE_THROWS_AS(w.spawnWith(Pos{3, 4}, named, bad), std::runtime_error);
        ThrowOnCopy::copiesBeforeThrow = -1;

        REQUIRE(w.entityCount() == count);
        REQUIRE(w.getArchetype(arch).size() == rows);
        REQUIRE(LifetimeTracker::isAlive() == alive);
        REQUIRE(w.get<ThrowOnCopy>(keep)->value == 7);

        // The World stays usable.
        const Entity next = w.spawnWith(Pos{5, 6}, named, bad);
        REQUIRE(w.get<Named>(next)->name == makeName(2));
        REQUIRE(w.get<ThrowOnCopy>(next)->value == 8);
        REQUIRE(w.entityCount() == count + 1);
    }
    REQUIRE(LifetimeTracker::isAlive() == 0);
}

TEST_CASE("spawnWith with an unregistered Sparse component leaves no half-built entity",
          "[ecs][world][sparse]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.registerComponent<Pos>("Pos");
    const u32 archetypes = w.archetypeCount();

    REQUIRE_THROWS_AS(w.spawnWith(Pos{1, 2}, UnregisteredSparse{1}), AssertFailure);
    REQUIRE(w.entityCount() == 0);
    REQUIRE(w.archetypeCount() == archetypes);

    // No index was consumed.
    const Entity e = w.spawnWith(Pos{3, 4});
    REQUIRE(e.index() == 0);
    REQUIRE(e.generation() == 1);
    REQUIRE(w.entityCount() == 1);
}

TEST_CASE("In-type kStorage trait stores a component sparsely", "[ecs][world][sparse]") {
    World w;
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Poisoned>("Poisoned");
    const Entity e = w.spawnWith(Pos{1, 1}, Poisoned{2.0f});
    const u32 arch = w.getArchetypeId(e);
    REQUIRE(w.getArchetype(arch).componentIds().size() == 1); // Poisoned is not a column
    REQUIRE(w.get<Poisoned>(e)->dps == 2.0f);

    w.remove<Poisoned>(e);
    REQUIRE(w.getArchetypeId(e) == arch);
    REQUIRE_FALSE(w.has<Poisoned>(e));
    w.add<Poisoned>(e, Poisoned{3.0f});
    REQUIRE(w.getArchetypeId(e) == arch);

    u32 visited = 0;
    w.query<Pos, Poisoned>().each([&](Entity, Pos&, Poisoned& p) {
        REQUIRE(p.dps == 3.0f);
        ++visited;
    });
    REQUIRE(visited == 1);
}
