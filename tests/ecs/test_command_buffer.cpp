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
    static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Sparse;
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

void registerAll(World& w) {
    w.registerComponent<Pos>("Pos");
    w.registerComponent<Vel>("Vel");
    w.registerComponent<Big>("Big");
    w.registerComponent<Stunned>("Stunned");
}

} // namespace

TEST_CASE("CommandBuffer applies ops in recorded order", "[ecs][cmd]") {
    constexpr u32 kCount = 100;
    World w;
    registerAll(w);
    for (u32 i = 0; i < kCount; ++i) {
        w.spawnWith(Pos{static_cast<float>(i), 0});
    }

    w.query<Pos>().each([&](Entity e, Pos& p) { w.commands().add<Vel>(e, Vel{p.x, 1}); });
    REQUIRE(w.commands().pending() == kCount);
    REQUIRE(w.query<Vel>().count() == 0);

    w.commands().flush(w);
    REQUIRE(w.commands().pending() == 0);
    REQUIRE(w.query<Vel>().count() == kCount);
    u32 checked = 0;
    w.query<Pos, Vel>().each([&](Entity, Pos& p, Vel& v) {
        REQUIRE(v.x == p.x);
        ++checked;
    });
    REQUIRE(checked == kCount);

    // Later ops see the effects of earlier ones: add, remove, then add again.
    const Entity e = w.spawn();
    w.commands().add<Vel>(e, Vel{1, 1});
    w.commands().remove<Vel>(e);
    w.commands().add<Vel>(e, Vel{2, 2});
    w.commands().flush(w);
    REQUIRE(w.get<Vel>(e)->x == 2.0f);
}

TEST_CASE("CommandBuffer skips ops on entities destroyed earlier in the buffer", "[ecs][cmd]") {
    World w;
    registerAll(w);
    const Entity e = w.spawnWith(Pos{1, 2});

    w.commands().destroy(e);
    w.commands().add<Vel>(e, Vel{});
    REQUIRE_NOTHROW(w.commands().flush(w));
    REQUIRE_FALSE(w.isAlive(e));
    REQUIRE(w.commands().skippedOps() == 1);

    // The index is reused with a new generation and must not inherit the skipped Vel.
    const Entity fresh = w.spawn();
    REQUIRE(fresh.index() == e.index());
    REQUIRE(fresh != e);
    REQUIRE_FALSE(w.has<Vel>(fresh));
    REQUIRE(w.query<Vel>().count() == 0);
}

TEST_CASE("CommandBuffer spawn is immediate and safe during iteration", "[ecs][cmd]") {
    World w;
    registerAll(w);
    w.spawnWith(Pos{0, 0});
    std::vector<Entity> spawned;
    w.query<Pos>().each([&](Entity, Pos&) {
        const Entity s = w.commands().spawn();
        spawned.push_back(s);
        w.commands().add<Vel>(s, Vel{5, 5});
    });
    REQUIRE(spawned.size() == 1);
    REQUIRE(w.isAlive(spawned[0]));
    REQUIRE(w.getArchetypeId(spawned[0]) == 0);
    w.commands().flush(w);
    REQUIRE(w.get<Vel>(spawned[0])->x == 5.0f);
}

TEST_CASE("CommandBuffer handles sparse, over-aligned and buffer growth", "[ecs][cmd]") {
    World w;
    registerAll(w);
    std::vector<Entity> es;
    for (u32 i = 0; i < 200; ++i) {
        es.push_back(w.spawn());
    }
    // Enough payload to force several reallocations of the payload buffer.
    for (u32 i = 0; i < es.size(); ++i) {
        w.commands().add<Stunned>(es[i], Stunned{static_cast<float>(i)});
        Big b{};
        b.v[0] = static_cast<float>(i);
        w.commands().add<Big>(es[i], b);
        w.commands().add<Pos>(es[i], Pos{static_cast<float>(i), 0});
    }
    w.commands().flush(w);
    for (u32 i = 0; i < es.size(); ++i) {
        REQUIRE(w.get<Stunned>(es[i])->t == static_cast<float>(i));
        REQUIRE(w.get<Big>(es[i])->v[0] == static_cast<float>(i));
        REQUIRE(reinterpret_cast<std::uintptr_t>(w.get<Big>(es[i])) % 64 == 0);
        REQUIRE(w.get<Pos>(es[i])->x == static_cast<float>(i));
    }
    for (const Entity e : es) {
        w.commands().remove<Stunned>(e);
    }
    w.commands().flush(w);
    REQUIRE_FALSE(w.has<Stunned>(es[0]));
}

TEST_CASE("CommandBuffer flush during iteration asserts", "[ecs][cmd]") {
    World w;
    registerAll(w);
    w.spawnWith(Pos{0, 0});
    ScopedThrowingAsserts guard;
    bool hasThrown = false;
    w.query<Pos>().each([&](Entity, Pos&) {
        try {
            w.commands().flush(w);
        } catch (const AssertFailure&) {
            hasThrown = true;
        }
    });
    REQUIRE(hasThrown);
}

TEST_CASE("CommandBuffer destroys non-trivial payloads exactly once", "[ecs][cmd][lifetime]") {
    LifetimeTracker::reset();
    {
        World w;
        w.registerComponent<Named>("Named");
        const Entity a = w.spawn();
        const Entity b = w.spawn();

        SECTION("flushed") {
            w.commands().add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            w.commands().add<Named>(b, Named{{}, "b-component-name-longer-than-sso-buffer"});
            w.commands().flush(w);
            REQUIRE(w.get<Named>(a)->name == "a-component-name-longer-than-sso-buffer");
            REQUIRE(w.get<Named>(b)->name == "b-component-name-longer-than-sso-buffer");
            REQUIRE(LifetimeTracker::isAlive() == 2); // only the two stored in the World
        }
        SECTION("discarded by clear") {
            w.commands().add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            REQUIRE(LifetimeTracker::isAlive() == 1);
            w.commands().clear();
            REQUIRE(w.commands().pending() == 0);
            REQUIRE(LifetimeTracker::isAlive() == 0);
            REQUIRE_FALSE(w.has<Named>(a));
        }
        SECTION("discarded by destruction without flush") {
            w.commands().add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            w.commands().add<Named>(b, Named{{}, "b-component-name-longer-than-sso-buffer"});
            REQUIRE(LifetimeTracker::isAlive() == 2);
        }
        SECTION("skipped because the entity died") {
            w.commands().destroy(a);
            w.commands().add<Named>(a, Named{{}, "a-component-name-longer-than-sso-buffer"});
            w.commands().flush(w);
            REQUIRE(LifetimeTracker::isAlive() == 0);
            REQUIRE(w.commands().skippedOps() == 1);
        }
        SECTION("survives payload growth") {
            for (u32 i = 0; i < 100; ++i) {
                w.commands().add<Named>(
                    a, Named{{}, std::to_string(i) + "-component-name-longer-than-sso-buffer"});
            }
            REQUIRE(LifetimeTracker::isAlive() == 100);
            w.commands().flush(w);
            REQUIRE(w.get<Named>(a)->name == "99-component-name-longer-than-sso-buffer");
            REQUIRE(LifetimeTracker::isAlive() == 1);
        }
    }
    REQUIRE(LifetimeTracker::isAlive() == 0);
}

TEST_CASE("Steady-state flush does not allocate", "[ecs][cmd][alloc]") {
    constexpr u32 kCount = 64;
    World w;
    registerAll(w);
    std::vector<Entity> es;
    for (u32 i = 0; i < kCount; ++i) {
        es.push_back(w.spawnWith(Pos{0, 0}));
    }

    auto round = [&] {
        for (const Entity e : es) {
            w.commands().add<Vel>(e, Vel{1, 1});
            w.commands().add<Stunned>(e, Stunned{1});
        }
        w.commands().flush(w);
        for (const Entity e : es) {
            w.commands().remove<Vel>(e);
            w.commands().remove<Stunned>(e);
        }
        w.commands().flush(w);
    };

    round(); // warm-up: creates the archetypes, pools chunks, sizes the buffers
    AllocScope scope;
    round();
    REQUIRE(scope.countSinceStart() == 0);
    REQUIRE(w.entityCount() == kCount);
}

TEST_CASE("CommandBuffer flush is exception safe", "[ecs][cmd][lifetime]") {
    LifetimeTracker::reset();
    {
        World w;
        w.registerComponent<Fragile>("Fragile");
        const Entity a = w.spawn();
        const Entity b = w.spawn();
        const Entity c = w.spawn();
        w.commands().add<Fragile>(b, Fragile{1});
        w.commands().flush(w); // b now holds a Fragile
        REQUIRE(LifetimeTracker::isAlive() == 1);

        // Ops: a ok, b fails (overwrite throws), c is never reached.
        w.commands().add<Fragile>(a, Fragile{2});
        w.commands().add<Fragile>(b, Fragile{3});
        w.commands().add<Fragile>(c, Fragile{4});
        Fragile::shouldThrowOnAssign = true;
        REQUIRE_THROWS_AS(w.commands().flush(w), std::runtime_error);
        Fragile::shouldThrowOnAssign = false;

        REQUIRE(w.commands().pending() == 0);
        // b's original and a's new value live in the world; the failed and unreached payloads are gone.
        REQUIRE(LifetimeTracker::isAlive() == 2);
        REQUIRE(w.get<Fragile>(a)->v == 2);
        REQUIRE(w.get<Fragile>(b)->v == 1);
        REQUIRE_FALSE(w.has<Fragile>(c));

        // A second flush must not re-apply anything, and clear() must not destroy twice.
        w.commands().flush(w);
        w.commands().clear();
        REQUIRE(LifetimeTracker::isAlive() == 2);
    }
    REQUIRE(LifetimeTracker::isAlive() == 0);
}

TEST_CASE("CommandBuffer skips ops whose entity index was reused before flush", "[ecs][cmd]") {
    World w;
    registerAll(w);
    const Entity e = w.spawn();
    w.commands().add<Pos>(e, Pos{1, 1});
    w.commands().destroy(e);

    // Destroy directly and let a new entity take over the same index before the flush.
    w.destroy(e);
    const Entity reused = w.spawn();
    REQUIRE(reused.index() == e.index());
    REQUIRE(reused.generation() != e.generation());

    const u32 skippedBefore = w.commands().skippedOps();
    w.commands().flush(w);
    REQUIRE(w.commands().skippedOps() == skippedBefore + 2);
    REQUIRE(w.isAlive(reused));
    REQUIRE_FALSE(w.has<Pos>(reused));
    REQUIRE(w.entityCount() == 1);
}

TEST_CASE("CommandBuffer flush asserts when given another World", "[ecs][cmd]") {
    World owner;
    World other;
    registerAll(owner);
    registerAll(other);
    const Entity e = owner.spawn();
    owner.commands().add<Pos>(e, Pos{1, 2});
    {
        ScopedThrowingAsserts asserts;
        REQUIRE_THROWS_AS(owner.commands().flush(other), AssertFailure);
    }
    // Nothing was applied or dropped; flushing into the owner still works.
    REQUIRE(owner.commands().pending() == 1);
    owner.commands().flush(owner);
    REQUIRE(owner.get<Pos>(e)->y == 2.0f);
}
