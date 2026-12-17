#include <catch2/catch_test_macros.hpp>

#include <string>

#include "bot/bot.hpp"
#include "ecs/singleton.hpp"
#include "fx/banter.hpp"
#include "fx/fx.hpp"
#include "view/labels.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

struct Said {
    u32 count = 0;
    u8 seat = 0xff;
    Quip quip = Quip::Count;
};

Said collectLines(FxContext& fx) {
    Said s;
    fx.world.query<BanterLine>().each([&](ecs::Entity, const BanterLine& c) {
        ++s.count;
        s.seat = c.seat;
        s.quip = c.quip;
    });
    return s;
}

GameEvent makeKnockout(u8 fallen, u8 by) {
    return GameEvent{GameEventType::Fall, fallen, Vec2{}, by};
}

void advanceBanter(FxContext& fx, f32 seconds) {
    for (f32 t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
        fx.update(nullptr, 1.0f / 60.0f, 0);
    }
}

} // namespace

TEST_CASE("banter: the three computers have characters and the person has none", "[game][fx]") {
    REQUIRE(getSeatPersona(0) == Persona::None);
    REQUIRE(getSeatPersona(1) == Persona::Brute);
    REQUIRE(getSeatPersona(2) == Persona::Coward);
    REQUIRE(getSeatPersona(3) == Persona::Prankster);
    for (u32 p = 1; p < kPersonaCount; ++p) {
        for (u32 q = 0; q < kQuipCount; ++q) {
            for (u32 v = 0; v < kQuipVariants; ++v) {
                INFO("persona " << p << " quip " << q << " line " << v);
                REQUIRE(std::string(getQuipLine(static_cast<Persona>(p), static_cast<Quip>(q), v)).size() >
                        0);
            }
        }
    }
    REQUIRE(std::string(getQuipLine(Persona::None, Quip::Won, 0)).empty());
}

TEST_CASE("banter: knocking the person out gets a gloat, with a babble", "[game][fx]") {
    FxContext fx;
    reactToGameEvent(fx.world, makeKnockout(0, 1));
    const Said s = collectLines(fx);
    REQUIRE(s.count == 1);
    REQUIRE(s.seat == 1);
    REQUIRE(s.quip == Quip::KnockedYou);
    fx.update(nullptr, 1.0f / 60.0f, 800);
    bool hasBabbled = false;
    fx.world.query<Voice>().each(
        [&](ecs::Entity, const Voice& v) { hasBabbled = hasBabbled || v.sound == Sound::Babble; });
    REQUIRE(hasBabbled);
}

TEST_CASE("banter: a computer the person knocked out pays it back", "[game][fx]") {
    FxContext fx;
    reactToGameEvent(fx.world, makeKnockout(3, 0)); // the person knocks 皮蛋 out
    REQUIRE(collectLines(fx).quip == Quip::KnockedOutByYou);
    REQUIRE(ecs::getSingleton<BanterState>(fx.world).grudgeCounts[3] == 1);
    advanceBanter(fx, kChatterSeconds + 0.1f);
    reactToGameEvent(fx.world, makeKnockout(0, 3)); // and 皮蛋 gets the person back
    REQUIRE(collectLines(fx).quip == Quip::Revenge);
    REQUIRE(ecs::getSingleton<BanterState>(fx.world).grudgeCounts[3] == 0);
}

TEST_CASE("banter: nobody talks over themselves, and lines go away", "[game][fx]") {
    FxContext fx;
    reactToGameEvent(fx.world, makeKnockout(0, 2));
    reactToGameEvent(fx.world, makeKnockout(0, 2)); // the same computer straight away: quiet
    REQUIRE(collectLines(fx).count == 1);
    advanceBanter(fx, kChatterSeconds + 0.1f);
    REQUIRE(collectLines(fx).count == 0);
    advanceBanter(fx, kSeatQuiet);
    reactToGameEvent(fx.world, makeKnockout(0, 2));
    REQUIRE(collectLines(fx).count == 1);
}

TEST_CASE("banter: the person's own seat never talks", "[game][fx]") {
    FxContext fx;
    reactToGameEvent(fx.world, GameEvent{GameEventType::Eliminated, 0, Vec2{}});
    reactToGameEvent(fx.world, GameEvent{GameEventType::Goal, 0, Vec2{}});
    REQUIRE(collectLines(fx).count == 0);
}
