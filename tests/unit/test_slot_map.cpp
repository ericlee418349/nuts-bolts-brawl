#include "core/handle.hpp"
#include "core/slot_map.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Handle packs index and generation", "[core][handle]") {
    auto h = nuts_bolts::Handle<struct T>::Make(5, 7);
    REQUIRE(h.Index() == 5);
    REQUIRE(h.Generation() == 7);
    REQUIRE_FALSE(h.IsNull());
    REQUIRE(nuts_bolts::Handle<struct T>{}.IsNull());
    REQUIRE(nuts_bolts::GetNextGeneration(4095) == 1);
}

TEST_CASE("SlotMap detects stale handles after reuse", "[core][slotmap]") {
    nuts_bolts::SlotMap<int> m;
    auto a = m.Insert(10);
    m.Remove(a);
    auto b = m.Insert(20);
    REQUIRE(a.Index() == b.Index());
    REQUIRE(m.Get(a) == nullptr);
    REQUIRE(*m.Get(b) == 20);
}

TEST_CASE("SlotMap remove keeps dense array packed", "[core][slotmap]") {
    nuts_bolts::SlotMap<int> m;
    auto a = m.Insert(1);
    auto b = m.Insert(2);
    auto c = m.Insert(3);
    REQUIRE(m.Remove(a));
    REQUIRE_FALSE(m.Remove(a));
    REQUIRE(m.size() == 2);
    REQUIRE(*m.Get(b) == 2);
    REQUIRE(*m.Get(c) == 3);
    REQUIRE(m.Values().size() == 2);
    REQUIRE(m.GetHandleAt(0) == c);
    REQUIRE(m.GetHandleAt(1) == b);
}

TEST_CASE("SlotMap generation wraps without producing null", "[core][slotmap]") {
    nuts_bolts::SlotMap<int> m;
    auto first = m.Insert(0);
    auto h = first;
    for (int i = 0; i < 5000; ++i) {
        m.Remove(h);
        h = m.Insert(i);
        REQUIRE_FALSE(h.IsNull());
        REQUIRE(h.Generation() != 0);
    }
    REQUIRE(m.Get(h) != nullptr);
}
