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

Said lines(FxContext& fx) {
    Said s;
    fx.world.query<Chatter>().each([&](ecs::Entity, const Chatter& c) {
        ++s.count;
        s.seat = c.seat;
        s.quip = c.quip;
    });
    return s;
}

GameEvent knockout(u8 fallen, u8 by) {
    return GameEvent{GameEventType::Fall, fallen, Vec2{}, by};
}

void wait(FxContext& fx, f32 seconds) {
    for (f32 t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
        fx.update(nullptr, 1.0f / 60.0f, 0);
    }
}

} // namespace

TEST_CASE("banter: the three computers have characters and the person has none", "[game][fx]") {
    REQUIRE(seatPersona(0) == Persona::None);
    REQUIRE(seatPersona(1) == Persona::Brute);
    REQUIRE(seatPersona(2) == Persona::Coward);
    REQUIRE(seatPersona(3) == Persona::Prankster);
    for (u32 p = 1; p < kPersonaCount; ++p) {
        for (u32 q = 0; q < kQuipCount; ++q) {
            for (u32 v = 0; v < kQuipVariants; ++v) {
                INFO("persona " << p << " quip " << q << " line " << v);
                REQUIRE(std::string(quipLine(static_cast<Persona>(p), static_cast<Quip>(q), v)).size() > 0);
            }
        }
    }
    REQUIRE(std::string(quipLine(Persona::None, Quip::Won, 0)).empty());
}

TEST_CASE("banter: knocking the person out gets a gloat, with a babble", "[game][fx]") {
    FxContext fx;
    banterHear(fx.world, knockout(0, 1));
    const Said s = lines(fx);
    REQUIRE(s.count == 1);
    REQUIRE(s.seat == 1);
    REQUIRE(s.quip == Quip::KnockedYou);
    fx.update(nullptr, 1.0f / 60.0f, 800);
    bool babbled = false;
    fx.world.query<Voice>().each(
        [&](ecs::Entity, const Voice& v) { babbled = babbled || v.sound == Sound::Babble; });
    REQUIRE(babbled);
}

TEST_CASE("banter: a computer the person knocked out pays it back", "[game][fx]") {
    FxContext fx;
    banterHear(fx.world, knockout(3, 0)); // the person knocks 皮蛋 out
    REQUIRE(lines(fx).quip == Quip::KnockedOutByYou);
    REQUIRE(ecs::singleton<BanterState>(fx.world).grudge[3] == 1);
    wait(fx, kChatterSeconds + 0.1f);
    banterHear(fx.world, knockout(0, 3)); // and 皮蛋 gets the person back
    REQUIRE(lines(fx).quip == Quip::Revenge);
    REQUIRE(ecs::singleton<BanterState>(fx.world).grudge[3] == 0);
}

TEST_CASE("banter: nobody talks over themselves, and lines go away", "[game][fx]") {
    FxContext fx;
    banterHear(fx.world, knockout(0, 2));
    banterHear(fx.world, knockout(0, 2)); // the same computer straight away: quiet
    REQUIRE(lines(fx).count == 1);
    wait(fx, kChatterSeconds + 0.1f);
    REQUIRE(lines(fx).count == 0);
    wait(fx, kSeatQuiet);
    banterHear(fx.world, knockout(0, 2));
    REQUIRE(lines(fx).count == 1);
}

TEST_CASE("banter: the person's own seat never talks", "[game][fx]") {
    FxContext fx;
    banterHear(fx.world, GameEvent{GameEventType::Eliminated, 0, Vec2{}});
    banterHear(fx.world, GameEvent{GameEventType::Goal, 0, Vec2{}});
    REQUIRE(lines(fx).count == 0);
}
