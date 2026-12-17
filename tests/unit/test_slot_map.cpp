#include "core/handle.hpp"
#include "core/slot_map.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("Handle packs index and generation", "[core][handle]") {
    auto h = nuts_bolts::Handle<struct T>::make(5, 7);
    REQUIRE(h.index() == 5);
    REQUIRE(h.generation() == 7);
    REQUIRE_FALSE(h.isNull());
    REQUIRE(nuts_bolts::Handle<struct T>{}.isNull());
    REQUIRE(nuts_bolts::getNextGeneration(4095) == 1);
}

TEST_CASE("SlotMap detects stale handles after reuse", "[core][slotmap]") {
    nuts_bolts::SlotMap<int> m;
    auto a = m.insert(10);
    m.remove(a);
    auto b = m.insert(20);
    REQUIRE(a.index() == b.index());
    REQUIRE(m.get(a) == nullptr);
    REQUIRE(*m.get(b) == 20);
}

TEST_CASE("SlotMap remove keeps dense array packed", "[core][slotmap]") {
    nuts_bolts::SlotMap<int> m;
    auto a = m.insert(1);
    auto b = m.insert(2);
    auto c = m.insert(3);
    REQUIRE(m.remove(a));
    REQUIRE_FALSE(m.remove(a));
    REQUIRE(m.size() == 2);
    REQUIRE(*m.get(b) == 2);
    REQUIRE(*m.get(c) == 3);
    REQUIRE(m.values().size() == 2);
    REQUIRE(m.getHandleAt(0) == c);
    REQUIRE(m.getHandleAt(1) == b);
}

TEST_CASE("SlotMap generation wraps without producing null", "[core][slotmap]") {
    nuts_bolts::SlotMap<int> m;
    auto first = m.insert(0);
    auto h = first;
    for (int i = 0; i < 5000; ++i) {
        m.remove(h);
        h = m.insert(i);
        REQUIRE_FALSE(h.isNull());
        REQUIRE(h.generation() != 0);
    }
    REQUIRE(m.get(h) != nullptr);
}
