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
    static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
    LifetimeTracker tracker;
    u32 value = 0;
};

// Sparse component that tests deliberately never register.
struct UnregisteredSparse {
    static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
    float v;
};

std::string MakeName(u32 i) {
    return "entity-with-a-long-name-" + std::to_string(i);
}

} // namespace

TEST_CASE("World add/remove migrates between archetypes", "[ecs][world]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Vel>("Vel");
    auto e = w.SpawnWith(Pos{1, 2});
    w.Add<Vel>(e, Vel{3, 4});
    REQUIRE(w.Get<Pos>(e)->x == 1.0f);
    REQUIRE(w.Get<Vel>(e)->y == 4.0f);
    w.Remove<Pos>(e);
    REQUIRE_FALSE(w.Has<Pos>(e));
    REQUIRE(w.Get<Vel>(e)->x == 3.0f);
    auto before = w.ArchetypeCount();
    w.Add<Pos>(e, Pos{});
    w.Remove<Pos>(e); // the second trip takes the same edges and creates no archetype
    REQUIRE(w.ArchetypeCount() == before);
}

TEST_CASE("World keeps records valid after swap-remove", "[ecs][world]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    std::vector<Entity> entities;
    for (u32 i = 0; i < 1000; ++i) {
        entities.push_back(w.SpawnWith(Pos{static_cast<float>(i), 0}));
    }

    // Deterministic choice of 500 victims: partial Fisher-Yates with Pcg32(7, 7).
    std::vector<u32> order(1000);
    for (u32 i = 0; i < 1000; ++i) {
        order[i] = i;
    }
    nuts_bolts::Pcg32 rng(7, 7);
    for (u32 i = 0; i < 500; ++i) {
        const u32 j = i + rng.NextBelow(1000 - i);
        std::swap(order[i], order[j]);
    }
    std::vector<bool> destroyed(1000, false);
    for (u32 i = 0; i < 500; ++i) {
        w.Destroy(entities[order[i]]);
        destroyed[order[i]] = true;
    }

    REQUIRE(w.EntityCount() == 500);
    for (u32 i = 0; i < 1000; ++i) {
        if (destroyed[i]) {
            REQUIRE_FALSE(w.IsAlive(entities[i]));
            REQUIRE(w.Get<Pos>(entities[i]) == nullptr);
        } else {
            REQUIRE(w.IsAlive(entities[i]));
            REQUIRE(w.Get<Pos>(entities[i])->x == static_cast<float>(i));
        }
    }
}

TEST_CASE("Destroyed entity handles become stale", "[ecs][world]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    const Entity e = w.SpawnWith(Pos{5, 6});
    w.Destroy(e);
    REQUIRE_FALSE(w.IsAlive(e));
    REQUIRE(w.Get<Pos>(e) == nullptr);
    REQUIRE_FALSE(w.Has<Pos>(e));

    const Entity reused = w.Spawn();
    REQUIRE(reused.Index() == e.Index());
    REQUIRE(reused.Generation() != e.Generation());
    REQUIRE(w.IsAlive(reused));
    REQUIRE_FALSE(w.IsAlive(e));
    REQUIRE(w.Get<Pos>(e) == nullptr);
}

TEST_CASE("Sparse components do not change archetype", "[ecs][world][sparse]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Stunned>("Stunned");
    const Entity e = w.SpawnWith(Pos{1, 1});
    const u32 before = w.GetArchetypeId(e);
    const u32 archetypes = w.ArchetypeCount();

    w.Add<Stunned>(e, Stunned{2.5f});
    REQUIRE(w.GetArchetypeId(e) == before);
    REQUIRE(w.ArchetypeCount() == archetypes);
    REQUIRE(w.Has<Stunned>(e));
    REQUIRE(w.Get<Stunned>(e)->t == 2.5f);

    w.Add<Stunned>(e, Stunned{4.0f}); // overwrite in place
    REQUIRE(w.Get<Stunned>(e)->t == 4.0f);

    w.Remove<Stunned>(e);
    REQUIRE_FALSE(w.Has<Stunned>(e));
    REQUIRE(w.GetArchetypeId(e) == before);

    w.Add<Stunned>(e, Stunned{1.0f});
    w.Destroy(e);
    REQUIRE_FALSE(w.Has<Stunned>(e));
    REQUIRE(w.Get<Stunned>(e) == nullptr);

    // The reused index must find an empty sparse slot: SparseSet::emplace asserts if a stale
    // entry for the same index was left behind by destroy.
    const Entity reused = w.Spawn();
    REQUIRE(reused.Index() == e.Index());
    REQUIRE_FALSE(w.Has<Stunned>(reused));
    REQUIRE_NOTHROW(w.Add<Stunned>(reused, Stunned{3.0f}));
    REQUIRE(w.Get<Stunned>(reused)->t == 3.0f);
}

TEST_CASE("Non-trivial components are constructed and destroyed exactly once", "[ecs][world]") {
    LifetimeTracker::Reset();
    {
        World w;
        w.RegisterComponent<Pos>("Pos");
        w.RegisterComponent<Vel>("Vel");
        w.RegisterComponent<Named>("Named");
        w.RegisterComponent<TrackedFlag>("TrackedFlag");

        std::vector<Entity> entities;
        for (u32 i = 0; i < 300; ++i) {
            entities.push_back(w.SpawnWith(Named{{}, MakeName(i)}));
            w.Add<TrackedFlag>(entities.back(), TrackedFlag{{}, i});
        }
        // Three archetype migrations: {Named} -> {Pos,Named} -> {Pos,Vel,Named} -> {Vel,Named}.
        for (const Entity e : entities) {
            w.Add<Pos>(e, Pos{1, 2});
        }
        for (const Entity e : entities) {
            w.Add<Vel>(e, Vel{3, 4});
        }
        for (const Entity e : entities) {
            w.Remove<Pos>(e);
        }
        REQUIRE(LifetimeTracker::IsAlive() == 600);

        for (u32 i = 0; i < 300; i += 2) {
            w.Destroy(entities[i]);
        }
        REQUIRE(LifetimeTracker::IsAlive() == 300);
        for (u32 i = 1; i < 300; i += 2) {
            REQUIRE(w.Get<Named>(entities[i])->name == MakeName(i));
            REQUIRE(w.Get<TrackedFlag>(entities[i])->value == i);
            REQUIRE(w.Get<Vel>(entities[i])->x == 3.0f);
            REQUIRE_FALSE(w.Has<Pos>(entities[i]));
        }
    }
    REQUIRE(LifetimeTracker::IsAlive() == 0);
    REQUIRE(LifetimeTracker::CopyCount() == 0);
}

TEST_CASE("World spawnWith places entities directly in the target archetype", "[ecs][world]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Vel>("Vel");
    w.RegisterComponent<Stunned>("Stunned");

    const Entity empty = w.Spawn();
    REQUIRE(w.GetArchetypeId(empty) == 0); // the empty archetype always has id 0
    REQUIRE(w.GetArchetype(0).ComponentIds().empty());

    const Entity e = w.SpawnWith(Vel{3, 4}, Stunned{1.0f}, Pos{1, 2});
    REQUIRE(w.ArchetypeCount() == 2); // only {Pos, Vel}; no intermediate archetypes
    REQUIRE(w.GetArchetype(w.GetArchetypeId(e)).ComponentIds().size() == 2);
    REQUIRE(w.Get<Pos>(e)->y == 2.0f);
    REQUIRE(w.Get<Vel>(e)->x == 3.0f);
    REQUIRE(w.Get<Stunned>(e)->t == 1.0f);

    // A Table add with a value for an existing component overwrites without migrating.
    const u32 arch = w.GetArchetypeId(e);
    w.Add<Pos>(e, Pos{9, 9});
    REQUIRE(w.GetArchetypeId(e) == arch);
    REQUIRE(w.Get<Pos>(e)->x == 9.0f);

    // Removing an absent component is a no-op.
    w.Remove<Pos>(empty);
    w.Remove<Stunned>(empty);
    REQUIRE(w.GetArchetypeId(empty) == 0);
    REQUIRE(w.EntityCount() == 2);
}

TEST_CASE("World reuses freed indices in FIFO order", "[ecs][world]") {
    World w;
    const Entity a = w.Spawn();
    const Entity b = w.Spawn();
    const Entity c = w.Spawn();
    REQUIRE(a.Generation() == 1);
    w.Destroy(b);
    w.Destroy(a);
    w.Destroy(c);
    REQUIRE(w.Spawn().Index() == b.Index());
    REQUIRE(w.Spawn().Index() == a.Index());
    const Entity c2 = w.Spawn();
    REQUIRE(c2.Index() == c.Index());
    REQUIRE(c2.Generation() == 2);
    REQUIRE(w.Spawn().Index() == 3); // free list exhausted: fresh index
}

TEST_CASE("World asserts on structural changes to dead entities", "[ecs][world]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Stunned>("Stunned");
    const Entity e = w.Spawn();
    w.Destroy(e);
    REQUIRE_THROWS_AS(w.Destroy(e), AssertFailure);
    REQUIRE_THROWS_AS(w.Add<Pos>(e, Pos{}), AssertFailure);
    REQUIRE_THROWS_AS(w.Add<Stunned>(e, Stunned{}), AssertFailure);
    REQUIRE_THROWS_AS(w.Remove<Pos>(e), AssertFailure);
    REQUIRE_FALSE(w.IsAlive(Entity{}));
    REQUIRE(w.Get<Pos>(Entity{}) == nullptr);
}

TEST_CASE("SparseSet stores values densely and swap-and-pops", "[ecs][sparse]") {
    SparseSet<Stunned> s;
    const Entity a = Entity::Make(3, 1);
    const Entity b = Entity::Make(SparseSet<Stunned>::ENTITIES_PER_PAGE * 2 + 5, 1); // lands on a later page
    const Entity c = Entity::Make(7, 1);
    s.Emplace(a, Stunned{1});
    s.Emplace(b, Stunned{2});
    s.Emplace(c, Stunned{3});
    REQUIRE(s.size() == 3);
    REQUIRE(s.Contains(b));
    REQUIRE_FALSE(s.Contains(Entity::Make(3, 2))); // stale generation of a
    REQUIRE_FALSE(s.Contains(Entity::Make(SparseSet<Stunned>::ENTITIES_PER_PAGE + 1, 1))); // unallocated page
    REQUIRE(s.Get(Entity::Make(3, 2)) == nullptr);

    s.Emplace(a, Stunned{10}); // overwrite keeps size
    REQUIRE(s.size() == 3);
    REQUIRE(s.Get(a)->t == 10.0f);

    s.Remove(a); // c moves into a's dense slot
    REQUIRE(s.size() == 2);
    REQUIRE_FALSE(s.Contains(a));
    REQUIRE(s.Entities()[0] == c);
    REQUIRE(s.Values()[0].t == 3.0f);
    REQUIRE(s.Get(c)->t == 3.0f);
    REQUIRE(s.Get(b)->t == 2.0f);

    s.Remove(a); // removing an absent entity is a no-op
    REQUIRE(s.size() == 2);
}

TEST_CASE("World fixes up records when rows move across chunks", "[ecs][world]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Vel>("Vel");
    const Entity probe = w.SpawnWith(Pos{}, Vel{});
    const u32 arch = w.GetArchetypeId(probe);
    const u32 cap = w.GetArchetype(arch).CapacityPerChunk();
    w.Destroy(probe);

    // Four chunks: three full, the last one half full.
    const u32 n = cap * 3 + cap / 2;
    std::vector<Entity> es;
    for (u32 i = 0; i < n; ++i) {
        es.push_back(w.SpawnWith(Pos{static_cast<float>(i), 0}, Vel{0, static_cast<float>(i)}));
    }
    REQUIRE(w.GetArchetype(arch).ChunkCount() == 4);
    REQUIRE(w.Chunks().PooledChunks() == 0);

    // Destroy cap/2 entities spread over chunks 0 and 1. Every hole is filled from the last
    // chunk, which therefore empties and goes back to the pool.
    std::vector<bool> destroyed(n, false);
    for (u32 k = 0; k < cap / 2; ++k) {
        const u32 i = k * 3;
        w.Destroy(es[i]);
        destroyed[i] = true;
    }
    REQUIRE(w.GetArchetype(arch).ChunkCount() == 3);
    REQUIRE(w.Chunks().PooledChunks() == 1);
    REQUIRE(w.EntityCount() == n - cap / 2);

    // Migration variant: removing Vel from cap entities in the early chunks moves them to {Pos}
    // and refills their rows from the (current) last chunk, which empties as well.
    std::vector<bool> migrated(n, false);
    for (u32 k = 0; k < cap; ++k) {
        const u32 i = k * 3 + 1;
        w.Remove<Vel>(es[i]);
        migrated[i] = true;
    }
    REQUIRE(w.GetArchetype(arch).ChunkCount() == 2);
    REQUIRE(w.GetArchetype(arch).size() == n - cap / 2 - cap);

    for (u32 i = 0; i < n; ++i) {
        if (destroyed[i]) {
            REQUIRE_FALSE(w.IsAlive(es[i]));
            continue;
        }
        REQUIRE(w.IsAlive(es[i]));
        REQUIRE(w.Get<Pos>(es[i])->x == static_cast<float>(i));
        if (migrated[i]) {
            REQUIRE_FALSE(w.Has<Vel>(es[i]));
        } else {
            REQUIRE(w.GetArchetypeId(es[i]) == arch);
            REQUIRE(w.Get<Vel>(es[i])->y == static_cast<float>(i));
        }
    }
    u32 visited = 0;
    w.Query<Pos, Vel>().Each([&](Entity e, Pos& p, Vel& v) {
        REQUIRE(p.x == v.y);
        REQUIRE(es[static_cast<u32>(p.x)] == e);
        ++visited;
    });
    REQUIRE(visited == n - cap / 2 - cap);
}

TEST_CASE("World steady-state spawn/destroy and migration allocate nothing", "[ecs][world][alloc]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Vel>("Vel");
    w.RegisterComponent<Stunned>("Stunned");
    constexpr u32 LIVE_PLAYBACK = 256;
    std::vector<Entity> live;
    for (u32 i = 0; i < LIVE_PLAYBACK; ++i) {
        live.push_back(w.SpawnWith(Pos{}, Vel{}, Stunned{}));
    }

    // Each step recycles the oldest entity through the FIFO free list and migrates another one
    // {Pos, Vel} -> {Pos} -> {Pos, Vel} between archetypes that already exist.
    const auto step = [&](u32 i) {
        const u32 slot = i % LIVE_PLAYBACK;
        w.Destroy(live[slot]);
        live[slot] = w.SpawnWith(Pos{static_cast<float>(i), 0}, Vel{1, 1}, Stunned{0.5f});
        const Entity m = live[(i * 7 + 3) % LIVE_PLAYBACK];
        w.Remove<Vel>(m);
        w.Add<Vel>(m, Vel{2, 2});
    };
    for (u32 i = 0; i < LIVE_PLAYBACK; ++i) {
        step(i); // warm-up: every archetype, chunk and sparse page now exists
    }

    AllocScope scope;
    for (u32 i = LIVE_PLAYBACK; i < LIVE_PLAYBACK + 1000; ++i) {
        step(i);
    }
    REQUIRE(scope.CountSinceStart() == 0);
    REQUIRE(w.EntityCount() == LIVE_PLAYBACK);
}

TEST_CASE("spawn never loses an entity index when allocation fails", "[ecs][world][lifetime]") {
    World w;
    // Enough entities that some new chunks are needed while _records still has spare capacity,
    // so the injected failure hits Place() after an index was already taken.
    constexpr u32 TARGET = 20000;
    u32 failures = 0;
    while (w.EntityCount() < TARGET) {
        try {
            FailAllocationsScope fail;
            (void)w.Spawn();
        } catch (const std::bad_alloc&) {
            ++failures;
            (void)w.Spawn(); // retry with allocation allowed
        }
    }
    REQUIRE(failures > 0);

    // Indices are handed out densely, so a lost index would leave one of 0..TARGET-1 unused
    // and push a later spawn to index TARGET or beyond.
    const Entity next = w.Spawn();
    REQUIRE(next.Index() < TARGET + failures);
    std::vector<bool> seen(TARGET + failures + 1, false);
    u32 alive = 0;
    for (u32 index = 0; index < seen.size(); ++index) {
        for (u32 gen = 1; gen < 8; ++gen) {
            if (w.IsAlive(Entity::Make(index, gen))) {
                seen[index] = true;
                ++alive;
            }
        }
    }
    REQUIRE(alive == TARGET + 1);
    for (u32 index = 0; index <= TARGET; ++index) {
        REQUIRE(seen[index]);
    }
}

TEST_CASE("spawnWith leaves the World unchanged when copying a component throws", "[ecs][world][lifetime]") {
    LifetimeTracker::Reset();
    {
        World w;
        w.RegisterComponent<Pos>("Pos");
        w.RegisterComponent<Named>("Named");
        w.RegisterComponent<ThrowOnCopy>("ThrowOnCopy");
        const Entity keep = w.SpawnWith(Pos{1, 2}, Named{{}, MakeName(1)}, ThrowOnCopy{7});
        const u32 arch = w.GetArchetypeId(keep);
        const u32 count = w.EntityCount();
        const u32 rows = w.GetArchetype(arch).size();

        const Named named{{}, MakeName(2)};
        const ThrowOnCopy bad{8};
        const int alive = LifetimeTracker::IsAlive();
        ThrowOnCopy::copiesBeforeThrow = 0;
        REQUIRE_THROWS_AS(w.SpawnWith(Pos{3, 4}, named, bad), std::runtime_error);
        ThrowOnCopy::copiesBeforeThrow = -1;

        REQUIRE(w.EntityCount() == count);
        REQUIRE(w.GetArchetype(arch).size() == rows);
        REQUIRE(LifetimeTracker::IsAlive() == alive);
        REQUIRE(w.Get<ThrowOnCopy>(keep)->value == 7);

        // The World stays usable.
        const Entity next = w.SpawnWith(Pos{5, 6}, named, bad);
        REQUIRE(w.Get<Named>(next)->name == MakeName(2));
        REQUIRE(w.Get<ThrowOnCopy>(next)->value == 8);
        REQUIRE(w.EntityCount() == count + 1);
    }
    REQUIRE(LifetimeTracker::IsAlive() == 0);
}

TEST_CASE("spawnWith with an unregistered Sparse component leaves no half-built entity",
          "[ecs][world][sparse]") {
    ScopedThrowingAsserts asserts;
    World w;
    w.RegisterComponent<Pos>("Pos");
    const u32 archetypes = w.ArchetypeCount();

    REQUIRE_THROWS_AS(w.SpawnWith(Pos{1, 2}, UnregisteredSparse{1}), AssertFailure);
    REQUIRE(w.EntityCount() == 0);
    REQUIRE(w.ArchetypeCount() == archetypes);

    // No index was consumed.
    const Entity e = w.SpawnWith(Pos{3, 4});
    REQUIRE(e.Index() == 0);
    REQUIRE(e.Generation() == 1);
    REQUIRE(w.EntityCount() == 1);
}

TEST_CASE("In-type STORAGE trait stores a component sparsely", "[ecs][world][sparse]") {
    World w;
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Poisoned>("Poisoned");
    const Entity e = w.SpawnWith(Pos{1, 1}, Poisoned{2.0f});
    const u32 arch = w.GetArchetypeId(e);
    REQUIRE(w.GetArchetype(arch).ComponentIds().size() == 1); // Poisoned is not a column
    REQUIRE(w.Get<Poisoned>(e)->dps == 2.0f);

    w.Remove<Poisoned>(e);
    REQUIRE(w.GetArchetypeId(e) == arch);
    REQUIRE_FALSE(w.Has<Poisoned>(e));
    w.Add<Poisoned>(e, Poisoned{3.0f});
    REQUIRE(w.GetArchetypeId(e) == arch);

    u32 visited = 0;
    w.Query<Pos, Poisoned>().Each([&](Entity, Pos&, Poisoned& p) {
        REQUIRE(p.dps == 3.0f);
        ++visited;
    });
    REQUIRE(visited == 1);
}
