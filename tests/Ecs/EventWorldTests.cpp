#include <catch2/catch_test_macros.hpp>

#include <string>
#include <variant>
#include <vector>

#include "AllocCounter.hpp"
#include "Core/Overloaded.hpp"
#include "Ecs/DestroyAll.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/World.hpp"

using namespace nuts_bolts;

namespace {

struct Walker {
    u32 steps;
};

struct StepEvent {
    u32 walker;
};
struct TripEvent {
    u32 walker;
    f32 speed;
};
struct RestEvent {};

struct Fixture {
    ecs::World world;
    ecs::World events;

    explicit Fixture(u32 capacity = ecs::MAX_EVENTS) {
        world.RegisterComponent<Walker>("Walker");
        events.RegisterComponent<StepEvent>("StepEvent");
        events.RegisterComponent<TripEvent>("TripEvent");
        events.RegisterComponent<RestEvent>("RestEvent");
        ecs::AttachEventWorld(world, events, capacity);
    }

    // The order the events arrive in: s1 for a step of walker 1, t for a trip, r for a rest.
    std::string ListAll() {
        std::string out;
        ecs::ForEachEvent<StepEvent, TripEvent, RestEvent>(
            world, Overloaded{[&](const StepEvent& e) { out += "s" + std::to_string(e.walker) + " "; },
                              [&](const TripEvent& e) { out += "t" + std::to_string(e.walker) + " "; },
                              [&](const RestEvent&) { out += "r "; }});
        return out;
    }
};

} // namespace

TEST_CASE("events of several types arrive in the order they were sent", "[ecs][event]") {
    Fixture f;
    ecs::SendEvent(f.world, TripEvent{1, 2.0f});
    ecs::SendEvent(f.world, StepEvent{1});
    ecs::SendEvent(f.world, RestEvent{});
    ecs::SendEvent(f.world, StepEvent{2});
    ecs::SendEvent(f.world, TripEvent{2, 3.0f});
    REQUIRE(f.ListAll() == "t1 s1 r s2 t2 ");
}

TEST_CASE("a reader gets only the events it asks for, by type or as a variant", "[ecs][event]") {
    Fixture f;
    ecs::SendEvent(f.world, StepEvent{1});
    ecs::SendEvent(f.world, TripEvent{7, 2.0f});
    ecs::SendEvent(f.world, StepEvent{3});
    u32 sum = 0;
    ecs::ForEachEvent<StepEvent>(f.world, [&](const StepEvent& e) { sum += e.walker; });
    REQUIRE(sum == 4);

    using Kept = std::variant<TripEvent, StepEvent>;
    std::vector<Kept> kept;
    ecs::ForEachEvent<Kept>(f.world, [&](const auto& e) { kept.emplace_back(e); });
    REQUIRE(kept.size() == 3);
    REQUIRE(std::holds_alternative<StepEvent>(kept[0]));
    REQUIRE(std::get<TripEvent>(kept[1]).walker == 7);
}

TEST_CASE("events live until they are cleared, then the order starts over", "[ecs][event]") {
    Fixture f;
    for (u32 i = 0; i < 200; ++i) { // more than DestroyAll takes at a time
        ecs::SendEvent(f.world, StepEvent{i});
    }
    REQUIRE(ecs::GetEventQueue(f.world).count == 200);
    ecs::ClearEvents(f.world);
    REQUIRE(ecs::GetEventQueue(f.world).count == 0);
    REQUIRE(f.ListAll().empty());
    ecs::SendEvent(f.world, RestEvent{});
    ecs::SendEvent(f.world, StepEvent{5});
    REQUIRE(f.ListAll() == "r s5 ");
}

TEST_CASE("a full queue drops the newest events", "[ecs][event]") {
    Fixture f{3};
    for (u32 i = 0; i < 5; ++i) {
        ecs::SendEvent(f.world, StepEvent{i});
    }
    REQUIRE(f.ListAll() == "s0 s1 s2 ");
}

TEST_CASE("sending during iteration leaves the main World's entities alone", "[ecs][event]") {
    Fixture f;
    for (u32 i = 0; i < 3; ++i) {
        f.world.SpawnWith(Walker{i});
    }
    const u32 entities = f.world.EntityCount();
    const u32 slots = f.world.EntitySlotCount();
    const u32 archetypes = f.world.ArchetypeCount();
    f.world.Query<Walker>().Each(
        [&](ecs::Entity, const Walker& walker) { ecs::SendEvent(f.world, StepEvent{walker.steps}); });
    REQUIRE(f.ListAll() == "s0 s1 s2 ");
    REQUIRE(f.world.EntityCount() == entities);
    REQUIRE(f.world.EntitySlotCount() == slots);
    REQUIRE(f.world.ArchetypeCount() == archetypes);
}

TEST_CASE("sending, reading and clearing events allocates nothing once warm", "[ecs][event][alloc]") {
    Fixture f;
    u32 sum = 0;
    const auto tick = [&] {
        ecs::ClearEvents(f.world);
        for (u32 i = 0; i < 100; ++i) {
            ecs::SendEvent(f.world, StepEvent{i});
            ecs::SendEvent(f.world, TripEvent{i, 1.0f});
        }
        ecs::ForEachEvent<StepEvent, TripEvent>(f.world, [&](const auto& e) { sum += e.walker; });
    };
    tick();
    tick();
    const test::AllocScope scope;
    tick();
    REQUIRE(scope.CountSinceStart() == 0);
    REQUIRE(sum == 3 * 2 * 4950);
}
