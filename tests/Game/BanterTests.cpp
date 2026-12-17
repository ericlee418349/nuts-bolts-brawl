#include <catch2/catch_test_macros.hpp>

#include <string>

#include "Bot/BotBrain.hpp"
#include "Ecs/Singleton.hpp"
#include "Fx/Banter.hpp"
#include "Fx/FxContext.hpp"
#include "View/Labels.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

struct Said {
    u32 count = 0;
    u8 seat = 0xff;
    Quip quip = Quip::Count;
};

Said CollectLines(FxContext& fx) {
    Said s;
    fx.world.Query<BanterLine>().Each([&](ecs::Entity, const BanterLine& c) {
        ++s.count;
        s.seat = c.seat;
        s.quip = c.quip;
    });
    return s;
}

GameEvent MakeKnockout(u8 fallen, u8 by) {
    return GameEvent{GameEventType::Fall, fallen, Vec2{}, by};
}

void AdvanceBanter(FxContext& fx, f32 seconds) {
    for (f32 t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
        fx.Update(nullptr, 1.0f / 60.0f, 0);
    }
}

} // namespace

TEST_CASE("banter: the three computers have characters and the person has none", "[game][fx]") {
    REQUIRE(GetSeatPersona(0) == Persona::None);
    REQUIRE(GetSeatPersona(1) == Persona::Brute);
    REQUIRE(GetSeatPersona(2) == Persona::Coward);
    REQUIRE(GetSeatPersona(3) == Persona::Prankster);
    for (u32 p = 1; p < PERSONA_COUNT; ++p) {
        for (u32 q = 0; q < QUIP_COUNT; ++q) {
            for (u32 v = 0; v < QUIP_VARIANTS; ++v) {
                INFO("persona " << p << " quip " << q << " line " << v);
                REQUIRE(std::string(GetQuipLine(static_cast<Persona>(p), static_cast<Quip>(q), v)).size() >
                        0);
            }
        }
    }
    REQUIRE(std::string(GetQuipLine(Persona::None, Quip::Won, 0)).empty());
}

TEST_CASE("banter: knocking the person out gets a gloat, with a babble", "[game][fx]") {
    FxContext fx;
    ReactToGameEvent(fx.world, MakeKnockout(0, 1));
    const Said s = CollectLines(fx);
    REQUIRE(s.count == 1);
    REQUIRE(s.seat == 1);
    REQUIRE(s.quip == Quip::KnockedYou);
    fx.Update(nullptr, 1.0f / 60.0f, 800);
    bool hasBabbled = false;
    fx.world.Query<Voice>().Each(
        [&](ecs::Entity, const Voice& v) { hasBabbled = hasBabbled || v.sound == Sound::Babble; });
    REQUIRE(hasBabbled);
}

TEST_CASE("banter: a computer the person knocked out pays it back", "[game][fx]") {
    FxContext fx;
    ReactToGameEvent(fx.world, MakeKnockout(3, 0)); // the person knocks 皮蛋 out
    REQUIRE(CollectLines(fx).quip == Quip::KnockedOutByYou);
    REQUIRE(ecs::GetSingleton<BanterState>(fx.world).grudgeCounts[3] == 1);
    AdvanceBanter(fx, CHATTER_SECONDS + 0.1f);
    ReactToGameEvent(fx.world, MakeKnockout(0, 3)); // and 皮蛋 gets the person back
    REQUIRE(CollectLines(fx).quip == Quip::Revenge);
    REQUIRE(ecs::GetSingleton<BanterState>(fx.world).grudgeCounts[3] == 0);
}

TEST_CASE("banter: nobody talks over themselves, and lines go away", "[game][fx]") {
    FxContext fx;
    ReactToGameEvent(fx.world, MakeKnockout(0, 2));
    ReactToGameEvent(fx.world, MakeKnockout(0, 2)); // the same computer straight away: quiet
    REQUIRE(CollectLines(fx).count == 1);
    AdvanceBanter(fx, CHATTER_SECONDS + 0.1f);
    REQUIRE(CollectLines(fx).count == 0);
    AdvanceBanter(fx, SEAT_QUIET);
    ReactToGameEvent(fx.world, MakeKnockout(0, 2));
    REQUIRE(CollectLines(fx).count == 1);
}

TEST_CASE("banter: the person's own seat never talks", "[game][fx]") {
    FxContext fx;
    ReactToGameEvent(fx.world, GameEvent{GameEventType::Eliminated, 0, Vec2{}});
    ReactToGameEvent(fx.world, GameEvent{GameEventType::Goal, 0, Vec2{}});
    REQUIRE(CollectLines(fx).count == 0);
}
