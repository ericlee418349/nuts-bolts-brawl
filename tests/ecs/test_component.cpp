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
    REQUIRE(types.registerType<Pos>("Pos") == 0);
    REQUIRE(types.registerType<Stunned>("Stunned") == 1);
    REQUIRE(types.getId<Pos>() == 0);
    REQUIRE(types.getId<Stunned>() == 1);
    REQUIRE(types.count() == 2);
    REQUIRE(types.getInfo(0).size == sizeof(Pos));
    REQUIRE(types.getInfo(0).align == alignof(Pos));
    REQUIRE(types.getInfo(1).storage == nuts_bolts::ecs::Storage::Sparse);
    REQUIRE(types.getInfo(0).storage == nuts_bolts::ecs::Storage::Table);
    REQUIRE(types.getInfo(0).isTrivial);
}

namespace {

// The in-type trait wins over a kStorageOf specialization.
struct TraitBeatsSpecialization {
    static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Table;
    int v;
};
// A member named kStorage of another type is not a storage trait.
struct UnrelatedMember {
    static constexpr int kStorage = 1;
};

} // namespace

template <>
inline constexpr nuts_bolts::ecs::Storage nuts_bolts::ecs::kStorageOf<TraitBeatsSpecialization> =
    nuts_bolts::ecs::Storage::Sparse;

TEST_CASE("Component storage comes from the in-type trait, then kStorageOf", "[ecs][component]") {
    using nuts_bolts::ecs::kComponentStorage;
    using nuts_bolts::ecs::Storage;
    STATIC_REQUIRE(kComponentStorage<Pos> == Storage::Table);       // default
    STATIC_REQUIRE(kComponentStorage<Stunned> == Storage::Sparse);  // kStorageOf fallback
    STATIC_REQUIRE(kComponentStorage<Poisoned> == Storage::Sparse); // in-type trait
    STATIC_REQUIRE(kComponentStorage<TraitBeatsSpecialization> == Storage::Table);
    // The specialization exists and says Sparse; the in-type trait above still wins.
    STATIC_REQUIRE(nuts_bolts::ecs::kStorageOf<TraitBeatsSpecialization> == Storage::Sparse);
    STATIC_REQUIRE(kComponentStorage<UnrelatedMember> == Storage::Table);

    nuts_bolts::ecs::ComponentTypes types;
    const auto id = types.registerType<Poisoned>("Poisoned");
    REQUIRE(types.getInfo(id).storage == Storage::Sparse);
    REQUIRE(types.getId<Poisoned>() == id);
}

TEST_CASE("Unregistered component asserts", "[ecs][component]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ComponentTypes types;
    REQUIRE_THROWS(types.getId<Tag>());
}

TEST_CASE("Registering a component twice asserts", "[ecs][component]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ComponentTypes types;
    types.registerType<Pos>("Pos");
    REQUIRE_THROWS(types.registerType<Pos>("Pos"));
    REQUIRE(types.count() == 1);
}

namespace {
template <int N>
struct Filler {
    int v;
};
template <int... Is>
void registerAll(nuts_bolts::ecs::ComponentTypes& t, std::integer_sequence<int, Is...>) {
    ((void)t.registerType<Filler<Is>>("Filler"), ...);
}
} // namespace

TEST_CASE("Registering more than kMaxComponents asserts", "[ecs][component]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ComponentTypes types;
    registerAll(types, std::make_integer_sequence<int, nuts_bolts::ecs::kMaxComponents>{});
    REQUIRE(types.count() == nuts_bolts::ecs::kMaxComponents);
    REQUIRE_THROWS(types.registerType<Pos>("Pos"));
    REQUIRE(types.count() == nuts_bolts::ecs::kMaxComponents);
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
    const auto pid = types.registerType<Pos>("Pos");
    const auto nid = types.registerType<Named>("Named");
    REQUIRE_FALSE(types.getInfo(nid).isTrivial);
    for (auto id : {pid, nid}) {
        REQUIRE(types.getInfo(id).moveConstruct != nullptr);
        REQUIRE(types.getInfo(id).destroy != nullptr);
    }

    alignas(Pos) unsigned char a[sizeof(Pos)];
    alignas(Pos) unsigned char b[sizeof(Pos)];
    new (a) Pos{1.f, 2.f};
    types.getInfo(pid).moveConstruct(b, a);
    REQUIRE(reinterpret_cast<Pos*>(b)->y == 2.f);
    types.getInfo(pid).destroy(b);

    alignas(Named) unsigned char c[sizeof(Named)];
    alignas(Named) unsigned char d[sizeof(Named)];
    new (c) Named("a string long enough to avoid small-string optimisation");
    types.getInfo(nid).moveConstruct(d, c);
    REQUIRE(reinterpret_cast<Named*>(d)->s.size() > 20);
    types.getInfo(nid).destroy(d);
}

TEST_CASE("ComponentMask containment", "[ecs][component]") {
    nuts_bolts::ecs::ComponentMask a, b;
    a.set(1);
    a.set(3);
    b.set(3);
    REQUIRE(a.containsAll(b));
    REQUIRE_FALSE(b.containsAll(a));
    REQUIRE(a.intersects(b));
    REQUIRE(a.test(1));
    a.reset(1);
    REQUIRE_FALSE(a.test(1));
    REQUIRE(a == b);
}

TEST_CASE("Entity alias is a null-default handle", "[ecs][component]") {
    nuts_bolts::ecs::Entity e;
    REQUIRE(e.isNull());
    REQUIRE(nuts_bolts::ecs::Entity::make(5, 1).index() == 5);
}
