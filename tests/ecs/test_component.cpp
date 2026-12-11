#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>

#include "assert_capture.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"
#include "test_components.hpp"

using prosthetic::test::Poisoned;
using prosthetic::test::Pos;
using prosthetic::test::Stunned;
using prosthetic::test::Tag;

TEST_CASE("Component ids follow registration order", "[ecs][component]") {
    prosthetic::ecs::ComponentTypes types;
    REQUIRE(types.registerType<Pos>("Pos") == 0);
    REQUIRE(types.registerType<Stunned>("Stunned") == 1);
    REQUIRE(types.id<Pos>() == 0);
    REQUIRE(types.id<Stunned>() == 1);
    REQUIRE(types.count() == 2);
    REQUIRE(types.info(0).size == sizeof(Pos));
    REQUIRE(types.info(0).align == alignof(Pos));
    REQUIRE(types.info(1).storage == prosthetic::ecs::Storage::Sparse);
    REQUIRE(types.info(0).storage == prosthetic::ecs::Storage::Table);
    REQUIRE(types.info(0).trivial);
}

namespace {

// The in-type trait wins over a kStorageOf specialization.
struct TraitBeatsSpecialization {
    static constexpr prosthetic::ecs::Storage kStorage = prosthetic::ecs::Storage::Table;
    int v;
};
// A member named kStorage of another type is not a storage trait.
struct UnrelatedMember {
    static constexpr int kStorage = 1;
};

} // namespace

template <>
inline constexpr prosthetic::ecs::Storage prosthetic::ecs::kStorageOf<TraitBeatsSpecialization> =
    prosthetic::ecs::Storage::Sparse;

TEST_CASE("Component storage comes from the in-type trait, then kStorageOf", "[ecs][component]") {
    using prosthetic::ecs::kComponentStorage;
    using prosthetic::ecs::Storage;
    STATIC_REQUIRE(kComponentStorage<Pos> == Storage::Table);       // default
    STATIC_REQUIRE(kComponentStorage<Stunned> == Storage::Sparse);  // kStorageOf fallback
    STATIC_REQUIRE(kComponentStorage<Poisoned> == Storage::Sparse); // in-type trait
    STATIC_REQUIRE(kComponentStorage<TraitBeatsSpecialization> == Storage::Table);
    // The specialization exists and says Sparse; the in-type trait above still wins.
    STATIC_REQUIRE(prosthetic::ecs::kStorageOf<TraitBeatsSpecialization> == Storage::Sparse);
    STATIC_REQUIRE(kComponentStorage<UnrelatedMember> == Storage::Table);

    prosthetic::ecs::ComponentTypes types;
    const auto id = types.registerType<Poisoned>("Poisoned");
    REQUIRE(types.info(id).storage == Storage::Sparse);
    REQUIRE(types.id<Poisoned>() == id);
}

TEST_CASE("Unregistered component asserts", "[ecs][component]") {
    prosthetic::test::ScopedThrowingAsserts g;
    prosthetic::ecs::ComponentTypes types;
    REQUIRE_THROWS(types.id<Tag>());
}

TEST_CASE("Registering a component twice asserts", "[ecs][component]") {
    prosthetic::test::ScopedThrowingAsserts g;
    prosthetic::ecs::ComponentTypes types;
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
void registerAll(prosthetic::ecs::ComponentTypes& t, std::integer_sequence<int, Is...>) {
    ((void)t.registerType<Filler<Is>>("Filler"), ...);
}
} // namespace

TEST_CASE("Registering more than kMaxComponents asserts", "[ecs][component]") {
    prosthetic::test::ScopedThrowingAsserts g;
    prosthetic::ecs::ComponentTypes types;
    registerAll(types, std::make_integer_sequence<int, prosthetic::ecs::kMaxComponents>{});
    REQUIRE(types.count() == prosthetic::ecs::kMaxComponents);
    REQUIRE_THROWS(types.registerType<Pos>("Pos"));
    REQUIRE(types.count() == prosthetic::ecs::kMaxComponents);
}

namespace {
struct Named {
    std::string s;
    explicit Named(std::string v) : s(std::move(v)) {}
    Named(Named&&) noexcept = default;
};
} // namespace

TEST_CASE("Component move-construct and destroy function pointers", "[ecs][component]") {
    prosthetic::ecs::ComponentTypes types;
    const auto pid = types.registerType<Pos>("Pos");
    const auto nid = types.registerType<Named>("Named");
    REQUIRE_FALSE(types.info(nid).trivial);
    for (auto id : {pid, nid}) {
        REQUIRE(types.info(id).moveConstruct != nullptr);
        REQUIRE(types.info(id).destroy != nullptr);
    }

    alignas(Pos) unsigned char a[sizeof(Pos)];
    alignas(Pos) unsigned char b[sizeof(Pos)];
    new (a) Pos{1.f, 2.f};
    types.info(pid).moveConstruct(b, a);
    REQUIRE(reinterpret_cast<Pos*>(b)->y == 2.f);
    types.info(pid).destroy(b);

    alignas(Named) unsigned char c[sizeof(Named)];
    alignas(Named) unsigned char d[sizeof(Named)];
    new (c) Named("a string long enough to avoid small-string optimisation");
    types.info(nid).moveConstruct(d, c);
    REQUIRE(reinterpret_cast<Named*>(d)->s.size() > 20);
    types.info(nid).destroy(d);
}

TEST_CASE("ComponentMask containment", "[ecs][component]") {
    prosthetic::ecs::ComponentMask a, b;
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
    prosthetic::ecs::Entity e;
    REQUIRE(e.isNull());
    REQUIRE(prosthetic::ecs::Entity::make(5, 1).index() == 5);
}
