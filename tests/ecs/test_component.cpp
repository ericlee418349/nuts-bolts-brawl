#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

#include "assert_capture.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"
#include "test_components.hpp"

using nuts_bolts::test::Poisoned;
using nuts_bolts::test::Pos;
using nuts_bolts::test::Stunned;
using nuts_bolts::test::Tag;

TEST_CASE("Component ids follow registration order", "[ecs][component]") {
    nuts_bolts::ecs::ComponentTypes types;
    REQUIRE(types.RegisterType<Pos>("Pos") == 0);
    REQUIRE(types.RegisterType<Stunned>("Stunned") == 1);
    REQUIRE(types.GetId<Pos>() == 0);
    REQUIRE(types.GetId<Stunned>() == 1);
    REQUIRE(types.Count() == 2);
    REQUIRE(types.GetInfo(0).size == sizeof(Pos));
    REQUIRE(types.GetInfo(0).align == alignof(Pos));
    REQUIRE(types.GetInfo(1).storage == nuts_bolts::ecs::Storage::Sparse);
    REQUIRE(types.GetInfo(0).storage == nuts_bolts::ecs::Storage::Table);
    REQUIRE(types.GetInfo(0).isTrivial);
}

namespace {

// The in-type trait wins over a STORAGE_OF specialization.
struct TraitBeatsSpecialization {
    static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Table;
    int v;
};
// A member named STORAGE of another type is not a storage trait.
struct UnrelatedMember {
    static constexpr int STORAGE = 1;
};

} // namespace

template <>
inline constexpr nuts_bolts::ecs::Storage nuts_bolts::ecs::STORAGE_OF<TraitBeatsSpecialization> =
    nuts_bolts::ecs::Storage::Sparse;

TEST_CASE("Component storage comes from the in-type trait, then STORAGE_OF", "[ecs][component]") {
    using nuts_bolts::ecs::COMPONENT_STORAGE;
    using nuts_bolts::ecs::Storage;
    STATIC_REQUIRE(COMPONENT_STORAGE<Pos> == Storage::Table);       // default
    STATIC_REQUIRE(COMPONENT_STORAGE<Stunned> == Storage::Sparse);  // STORAGE_OF fallback
    STATIC_REQUIRE(COMPONENT_STORAGE<Poisoned> == Storage::Sparse); // in-type trait
    STATIC_REQUIRE(COMPONENT_STORAGE<TraitBeatsSpecialization> == Storage::Table);
    // The specialization exists and says Sparse; the in-type trait above still wins.
    STATIC_REQUIRE(nuts_bolts::ecs::STORAGE_OF<TraitBeatsSpecialization> == Storage::Sparse);
    STATIC_REQUIRE(COMPONENT_STORAGE<UnrelatedMember> == Storage::Table);

    nuts_bolts::ecs::ComponentTypes types;
    const auto id = types.RegisterType<Poisoned>("Poisoned");
    REQUIRE(types.GetInfo(id).storage == Storage::Sparse);
    REQUIRE(types.GetId<Poisoned>() == id);
}

TEST_CASE("Unregistered component asserts", "[ecs][component]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ComponentTypes types;
    REQUIRE_THROWS(types.GetId<Tag>());
}

TEST_CASE("Registering a component twice asserts", "[ecs][component]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ComponentTypes types;
    types.RegisterType<Pos>("Pos");
    REQUIRE_THROWS(types.RegisterType<Pos>("Pos"));
    REQUIRE(types.Count() == 1);
}

namespace {
template <int N>
struct Filler {
    int v;
};
template <int... Is>
void RegisterAll(nuts_bolts::ecs::ComponentTypes& t, std::integer_sequence<int, Is...>) {
    ((void)t.RegisterType<Filler<Is>>("Filler"), ...);
}
} // namespace

TEST_CASE("Registering more than MAX_COMPONENTS asserts", "[ecs][component]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ComponentTypes types;
    RegisterAll(types, std::make_integer_sequence<int, nuts_bolts::ecs::MAX_COMPONENTS>{});
    REQUIRE(types.Count() == nuts_bolts::ecs::MAX_COMPONENTS);
    REQUIRE_THROWS(types.RegisterType<Pos>("Pos"));
    REQUIRE(types.Count() == nuts_bolts::ecs::MAX_COMPONENTS);
}

namespace {
struct Named {
    std::string s;
    explicit Named(std::string v) : s(std::move(v)) {}
    Named(Named&&) noexcept = default;
};
} // namespace

TEST_CASE("Component move-construct and destroy function pointers", "[ecs][component]") {
    nuts_bolts::ecs::ComponentTypes types;
    const auto pid = types.RegisterType<Pos>("Pos");
    const auto nid = types.RegisterType<Named>("Named");
    REQUIRE_FALSE(types.GetInfo(nid).isTrivial);
    for (auto id : {pid, nid}) {
        REQUIRE(types.GetInfo(id).moveConstruct != nullptr);
        REQUIRE(types.GetInfo(id).destroy != nullptr);
    }

    alignas(Pos) unsigned char a[sizeof(Pos)];
    alignas(Pos) unsigned char b[sizeof(Pos)];
    new (a) Pos{1.f, 2.f};
    types.GetInfo(pid).moveConstruct(b, a);
    REQUIRE(reinterpret_cast<Pos*>(b)->y == 2.f);
    types.GetInfo(pid).destroy(b);

    alignas(Named) unsigned char c[sizeof(Named)];
    alignas(Named) unsigned char d[sizeof(Named)];
    new (c) Named("a string long enough to avoid small-string optimisation");
    types.GetInfo(nid).moveConstruct(d, c);
    REQUIRE(reinterpret_cast<Named*>(d)->s.size() > 20);
    types.GetInfo(nid).destroy(d);
}

TEST_CASE("ComponentMask containment", "[ecs][component]") {
    nuts_bolts::ecs::ComponentMask a, b;
    a.Set(1);
    a.Set(3);
    b.Set(3);
    REQUIRE(a.ContainsAll(b));
    REQUIRE_FALSE(b.ContainsAll(a));
    REQUIRE(a.Intersects(b));
    REQUIRE(a.Test(1));
    a.Reset(1);
    REQUIRE_FALSE(a.Test(1));
    REQUIRE(a == b);
}

TEST_CASE("Entity alias is a null-default handle", "[ecs][component]") {
    nuts_bolts::ecs::Entity e;
    REQUIRE(e.IsNull());
    REQUIRE(nuts_bolts::ecs::Entity::Make(5, 1).Index() == 5);
}
