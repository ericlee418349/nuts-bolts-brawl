#include <catch2/catch_test_macros.hpp>

#include <stdexcept>
#include <string>
#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/world.hpp"
#include "lifetime_tracker.hpp"
#include "test_components.hpp"

using nuts_bolts::u32;
using nuts_bolts::ecs::Entity;
using nuts_bolts::ecs::World;
using nuts_bolts::test::AllocScope;
using nuts_bolts::test::AssertFailure;
using nuts_bolts::test::Big;
using nuts_bolts::test::LifetimeTracker;
using nuts_bolts::test::Pos;
using nuts_bolts::test::ScopedThrowingAsserts;
using nuts_bolts::test::Stunned;
using nuts_bolts::test::Vel;

namespace {

// Non-trivial component with heap state (string longer than SSO) and lifetime counting.
struct Named {
    LifetimeTracker tracker;
    std::string name;
};

// Sparse component whose move assignment can be made to throw; overwriting an existing
// value through the buffer then fails in the middle of a flush.
struct Fragile {
    static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
    static inline bool shouldThrowOnAssign = false;
    LifetimeTracker tracker;
    int v = 0;
    Fragile() = default;
    explicit Fragile(int value) : v(value) {}
    Fragile(Fragile&& o) noexcept : tracker(std::move(o.tracker)), v(o.v) {}
    Fragile& operator=(Fragile&& o) {
        if (shouldThrowOnAssign) {
            throw std::runtime_error("Fragile move assignment");
        }
        v = o.v;
        return *this;
    }
};

void RegisterAll(World& w) {
    w.RegisterComponent<Pos>("Pos");
    w.RegisterComponent<Vel>("Vel");
    w.RegisterComponent<Big>("Big");
    w.RegisterComponent<Stunned>("Stunned");
}

} // namespace

TEST_CASE("CommandBuffer applies ops in recorded order", "[ecs][cmd]") {
    constexpr u32 COUNT = 100;
    World w;
    RegisterAll(w);
    for (u32 i = 0; i < COUNT; ++i) {
        w.SpawnWith(Pos{static_cast<float>(i), 0});
    }

    w.Query<Pos>().Each([&](Entity e, Pos& p) { w.Commands().Add<Vel>(e, Vel{p.x, 1}); });
    REQUIRE(w.Commands().Pending() == COUNT);
    REQUIRE(w.Query<Vel>().Count() == 0);

    w.Commands().Flush(w);
    REQUIRE(w.Commands().Pending() == 0);
    REQUIRE(w.Query<Vel>().Count() == COUNT);
    u32 checked = 0;
    w.Query<Pos, Vel>().Each([&](Entity, Pos& p, Vel& v) {
        REQUIRE(v.x == p.x);
        ++checked;
    });
    REQUIRE(checked == COUNT);

    // Later ops see the effects of earlier ones: add, remove, then add again.
    const Entity e = w.Spawn();
    w.Commands().Add<Vel>(e, Vel{1, 1});
    w.Commands().Remove<Vel>(e);
    w.Commands().Add<Vel>(e, Vel{2, 2});
    w.Commands().Flush(w);
    REQUIRE(w.Get<Vel>(e)->x == 2.0f);
}

TEST_CASE("CommandBuffer skips ops on entities destroyed earlier in the buffer", "[ecs][cmd]") {
    World w;
    RegisterAll(w);
    const Entity e = w.SpawnWith(Pos{1, 2});

    w.Commands().Destroy(e);
    w.Commands().Add<Vel>(e, Vel{});
    REQUIRE_NOTHROW(w.Commands().Flush(w));
    REQUIRE_FALSE(w.IsAlive(e));
    REQUIRE(w.Commands().SkippedOps() == 1);

    // The index is reused with a new generation and must not inherit the skipped Vel.
    const Entity fresh = w.Spawn();
    REQUIRE(fresh.Index() == e.Index());
    REQUIRE(fresh != e);
    REQUIRE_FALSE(w.Has<Vel>(fresh));
    REQUIRE(w.Query<Vel>().Count() == 0);
}

TEST_CASE("CommandBuffer spawn is immediate and safe during iteration", "[ecs][cmd]") {
    World w;
    RegisterAll(w);
    w.SpawnWith(Pos{0, 0});
    std::vector<Entity> spawned;
    w.Query<Pos>().Each([&](Entity, Pos&) {
        const Entity s = w.Commands().Spawn();
        spawned.push_back(s);
        w.Commands().Add<Vel>(s, Vel{5, 5});
    });
    REQUIRE(spawned.size() == 1);
    REQUIRE(w.IsAlive(spawned[0]));
    REQUIRE(w.GetArchetypeId(spawned[0]) == 0);
    w.Commands().Flush(w);
    REQUIRE(w.Get<Vel>(spawned[0])->x == 5.0f);
}

TEST_CASE("CommandBuffer handles sparse, over-aligned and buffer growth", "[ecs][cmd]") {
    World w;
    RegisterAll(w);
    std::vector<Entity> es;
    for (u32 i = 0; i < 200; ++i) {
        es.push_back(w.Spawn());
    }
    // Enough payload to force several reallocations of the payload buffer.
    for (u32 i = 0; i < es.size(); ++i) {
        w.Commands().Add<Stunned>(es[i], Stunned{static_cast<float>(i)});
        Big b{};
        b.v[0] = static_cast<float>(i);
        w.Commands().Add<Big>(es[i], b);
        w.Commands().Add<Pos>(es[i], Pos{static_cast<float>(i), 0});
    }
    w.Commands().Flush(w);
    for (u32 i = 0; i < es.size(); ++i) {
        REQUIRE(w.Get<Stunned>(es[i])->t == static_cast<float>(i));
        REQUIRE(w.Get<Big>(es[i])->v[0] == static_cast<float>(i));
        REQUIRE(reinterpret_cast<std::uintptr_t>(w.Get<Big>(es[i])) % 64 == 0);
        REQUIRE(w.Get<Pos>(es[i])->x == static_cast<float>(i));
    }
    for (const Entity e : es) {
        w.Commands().Remove<Stunned>(e);
    }
    w.Commands().Flush(w);
    REQUIRE_FALSE(w.Has<Stunned>(es[0]));
}

TEST_CASE("CommandBuffer flush during iteration asserts", "[ecs][cmd]") {
    World w;
    RegisterAll(w);
    w.SpawnWith(Pos{0, 0});
    ScopedThrowingAsserts guard;
    bool hasThrown = false;
    w.Query<Pos>().Each([&](Entity, Pos&) {
        try {
            w.Commands().Flush(w);
        } catch (const AssertFailure&) {
            hasThrown = true;
        }
    });
    REQUIRE(hasThrown);
}

TEST_CASE("CommandBuffer destroys non-trivial payloads exactly once", "[ecs][cmd][lifetime]") {
    LifetimeTracker::Reset();
    {
        World w;
        w.RegisterComponent<Named>("Named");
        const Entity a = w.Spawn();
        const Entity b = w.Spawn();

        SECTION("flushed") {
            w.Commands().Add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            w.Commands().Add<Named>(b, Named{{}, "b-component-name-longer-than-sso-buffer"});
            w.Commands().Flush(w);
            REQUIRE(w.Get<Named>(a)->name == "a-component-name-longer-than-sso-buffer");
            REQUIRE(w.Get<Named>(b)->name == "b-component-name-longer-than-sso-buffer");
            REQUIRE(LifetimeTracker::IsAlive() == 2); // only the two stored in the World
        }
        SECTION("discarded by clear") {
            w.Commands().Add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            REQUIRE(LifetimeTracker::IsAlive() == 1);
            w.Commands().Clear();
            REQUIRE(w.Commands().Pending() == 0);
            REQUIRE(LifetimeTracker::IsAlive() == 0);
            REQUIRE_FALSE(w.Has<Named>(a));
        }
        SECTION("discarded by destruction without flush") {
            w.Commands().Add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            w.Commands().Add<Named>(b, Named{{}, "b-component-name-longer-than-sso-buffer"});
            REQUIRE(LifetimeTracker::IsAlive() == 2);
        }
        SECTION("skipped because the entity died") {
            w.Commands().Destroy(a);
            w.Commands().Add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            w.Commands().Flush(w);
            REQUIRE(LifetimeTracker::IsAlive() == 0);
            REQUIRE(w.Commands().SkippedOps() == 1);
        }
        SECTION("survives payload growth") {
            for (u32 i = 0; i < 100; ++i) {
                w.Commands().Add<Named>(
                    a, Named{{}, std::to_string(i) + "-component-name-longer-than-sso-buffer"});
            }
            REQUIRE(LifetimeTracker::IsAlive() == 100);
            w.Commands().Flush(w);
            REQUIRE(w.Get<Named>(a)->name == "99-component-name-longer-than-sso-buffer");
            REQUIRE(LifetimeTracker::IsAlive() == 1);
        }
    }
    REQUIRE(LifetimeTracker::IsAlive() == 0);
}

TEST_CASE("Steady-state flush does not allocate", "[ecs][cmd][alloc]") {
    constexpr u32 COUNT = 64;
    World w;
    RegisterAll(w);
    std::vector<Entity> es;
    for (u32 i = 0; i < COUNT; ++i) {
        es.push_back(w.SpawnWith(Pos{0, 0}));
    }

    auto round = [&] {
        for (const Entity e : es) {
            w.Commands().Add<Vel>(e, Vel{1, 1});
            w.Commands().Add<Stunned>(e, Stunned{1});
        }
        w.Commands().Flush(w);
        for (const Entity e : es) {
            w.Commands().Remove<Vel>(e);
            w.Commands().Remove<Stunned>(e);
        }
        w.Commands().Flush(w);
    };

    round(); // warm-up: creates the archetypes, pools chunks, sizes the buffers
    AllocScope scope;
    round();
    REQUIRE(scope.CountSinceStart() == 0);
    REQUIRE(w.EntityCount() == COUNT);
}

TEST_CASE("CommandBuffer flush is exception safe", "[ecs][cmd][lifetime]") {
    LifetimeTracker::Reset();
    {
        World w;
        w.RegisterComponent<Fragile>("Fragile");
        const Entity a = w.Spawn();
        const Entity b = w.Spawn();
        const Entity c = w.Spawn();
        w.Commands().Add<Fragile>(b, Fragile{1});
        w.Commands().Flush(w); // b now holds a Fragile
        REQUIRE(LifetimeTracker::IsAlive() == 1);

        // Ops: a ok, b fails (overwrite throws), c is never reached.
        w.Commands().Add<Fragile>(a, Fragile{2});
        w.Commands().Add<Fragile>(b, Fragile{3});
        w.Commands().Add<Fragile>(c, Fragile{4});
        Fragile::shouldThrowOnAssign = true;
        REQUIRE_THROWS_AS(w.Commands().Flush(w), std::runtime_error);
        Fragile::shouldThrowOnAssign = false;

        REQUIRE(w.Commands().Pending() == 0);
        // b's original and a's new value live in the world; the failed and unreached payloads are gone.
        REQUIRE(LifetimeTracker::IsAlive() == 2);
        REQUIRE(w.Get<Fragile>(a)->v == 2);
        REQUIRE(w.Get<Fragile>(b)->v == 1);
        REQUIRE_FALSE(w.Has<Fragile>(c));

        // A second flush must not re-apply anything, and Clear() must not destroy twice.
        w.Commands().Flush(w);
        w.Commands().Clear();
        REQUIRE(LifetimeTracker::IsAlive() == 2);
    }
    REQUIRE(LifetimeTracker::IsAlive() == 0);
}

TEST_CASE("CommandBuffer skips ops whose entity index was reused before flush", "[ecs][cmd]") {
    World w;
    RegisterAll(w);
    const Entity e = w.Spawn();
    w.Commands().Add<Pos>(e, Pos{1, 1});
    w.Commands().Destroy(e);

    // Destroy directly and let a new entity take over the same index before the flush.
    w.Destroy(e);
    const Entity reused = w.Spawn();
    REQUIRE(reused.Index() == e.Index());
    REQUIRE(reused.Generation() != e.Generation());

    const u32 skippedBefore = w.Commands().SkippedOps();
    w.Commands().Flush(w);
    REQUIRE(w.Commands().SkippedOps() == skippedBefore + 2);
    REQUIRE(w.IsAlive(reused));
    REQUIRE_FALSE(w.Has<Pos>(reused));
    REQUIRE(w.EntityCount() == 1);
}

TEST_CASE("CommandBuffer flush asserts when given another World", "[ecs][cmd]") {
    World owner;
    World other;
    RegisterAll(owner);
    RegisterAll(other);
    const Entity e = owner.Spawn();
    owner.Commands().Add<Pos>(e, Pos{1, 2});
    {
        ScopedThrowingAsserts asserts;
        REQUIRE_THROWS_AS(owner.Commands().Flush(other), AssertFailure);
    }
    // Nothing was applied or dropped; flushing into the owner still works.
    REQUIRE(owner.Commands().Pending() == 1);
    owner.Commands().Flush(owner);
    REQUIRE(owner.Get<Pos>(e)->y == 2.0f);
}
