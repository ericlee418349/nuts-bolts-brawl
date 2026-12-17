#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <vector>

#include "Arena/GameEvents.hpp"
#include "Ecs/Singleton.hpp"
#include "Fx/Banter.hpp"
#include "Fx/FxContext.hpp"
#include "Fx/Synth.hpp"
#include "Tuning/Tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

u32 CountVoices(FxContext& fx) {
    u32 n = 0;
    fx.world.Query<Voice>().Each([&](ecs::Entity, const Voice&) { ++n; });
    return n;
}

f32 ComputeEnergy(std::span<const f32> block) {
    f32 sum = 0.0f;
    for (const f32 s : block) {
        sum += s * s;
    }
    return sum;
}

constexpr u32 FRAME = SAMPLE_RATE / 60; // one 60 Hz frame of audio

} // namespace

TEST_CASE("synth: every sound plays, stays bounded and ends on time", "[game][fx]") {
    for (u32 k = 0; k < SOUND_COUNT; ++k) {
        const Sound s = static_cast<Sound>(k);
        // The music sounds take a note in Hz; the rest a pitch multiplier.
        const f32 pitch = s == Sound::Bass ? 110.0f : (s == Sound::Pluck ? 262.0f : 1.0f);
        Voice v = MakeVoice(s, pitch, 1.0f, 0.0f, SAMPLE_RATE, 7);
        std::vector<f32> out(static_cast<std::size_t>(v.length) * 2 + 64, 0.0f);
        REQUIRE_FALSE(RenderVoice(v, out, SAMPLE_RATE)); // the buffer holds all of it
        f32 peak = 0.0f;
        f32 sum = 0.0f;
        for (const f32 x : out) {
            REQUIRE(std::isfinite(x));
            peak = std::max(peak, std::abs(x));
            sum += x * x;
        }
        INFO("sound " << k);
        REQUIRE(sum > 1e-3f);
        REQUIRE(peak < 2.0f);
    }
}

TEST_CASE("synth: a voice sounds the same however the mix chunks it", "[game][fx]") {
    Voice whole = MakeVoice(Sound::Snap, 1.0f, 1.0f, 0.3f, SAMPLE_RATE, 99);
    Voice parts = whole;
    std::vector<f32> a(static_cast<std::size_t>(whole.length) * 2, 0.0f);
    std::vector<f32> b(a.size(), 0.0f);
    RenderVoice(whole, a, SAMPLE_RATE);
    for (std::size_t at = 0; at < b.size(); at += 2 * 333) {
        const std::size_t n = std::min<std::size_t>(2 * 333, b.size() - at);
        RenderVoice(parts, std::span<f32>(b).subspan(at, n), SAMPLE_RATE);
    }
    REQUIRE(a == b);
}

TEST_CASE("fx: a cue becomes a voice and is heard; muted is silent", "[game][fx]") {
    FxContext fx;
    CueSound(fx.world, Sound::Honk, 1.0f);
    REQUIRE(ComputeEnergy(fx.Update(nullptr, 1.0f / 60.0f, FRAME)) > 0.0f);
    REQUIRE(CountVoices(fx) == 1);

    FxContext quiet;
    quiet.SetMuted(true);
    CueSound(quiet.world, Sound::Honk, 1.0f);
    REQUIRE(ComputeEnergy(quiet.Update(nullptr, 1.0f / 60.0f, FRAME)) == 0.0f);
}

TEST_CASE("fx: a pile of the same hit in one moment plays once", "[game][fx]") {
    FxContext fx;
    for (int i = 0; i < 6; ++i) {
        CueSound(fx.world, Sound::Thud, 1.0f);
    }
    CueSound(fx.world, Sound::Snap, 1.0f); // a different sound still gets through
    fx.Update(nullptr, 1.0f / 60.0f, FRAME);
    REQUIRE(CountVoices(fx) == 2);
    // Once the gap has passed the same sound may start again.
    for (int f = 0; f < 6; ++f) {
        fx.Update(nullptr, 1.0f / 60.0f, FRAME);
    }
    CueSound(fx.world, Sound::Thud, 1.0f);
    fx.Update(nullptr, 1.0f / 60.0f, FRAME);
    u32 thuds = 0;
    fx.world.Query<Voice>().Each(
        [&](ecs::Entity, const Voice& v) { thuds += v.sound == Sound::Thud ? 1u : 0u; });
    REQUIRE(thuds == 2);
}

TEST_CASE("fx: a hitstop holds, then cools down before the next one", "[game][fx]") {
    FxContext fx;
    AddHitFeel(fx.world, 0.5f, 0.05f);
    REQUIRE(fx.IsFrozen());
    fx.Update(nullptr, 1.0f / 60.0f, 0);
    REQUIRE(fx.IsFrozen()); // 0.05 s is three 60 Hz frames
    for (int f = 0; f < 3; ++f) {
        fx.Update(nullptr, 1.0f / 60.0f, 0);
    }
    REQUIRE_FALSE(fx.IsFrozen());
    AddHitFeel(fx.world, 0.5f, 0.05f); // too soon after the last
    REQUIRE_FALSE(fx.IsFrozen());
    for (int f = 0; f < 30; ++f) {
        fx.Update(nullptr, 1.0f / 60.0f, 0);
    }
    AddHitFeel(fx.world, 0.5f, 0.05f);
    REQUIRE(fx.IsFrozen());
}

TEST_CASE("fx: shake grows with trauma and fades out", "[game][fx]") {
    FxContext fx;
    REQUIRE(fx.ShakeOffset().x == 0.0f);
    AddHitFeel(fx.world, 1.0f, 0.0f);
    f32 most = 0.0f;
    for (int f = 0; f < 10; ++f) {
        fx.Update(nullptr, 1.0f / 60.0f, 0);
        const Vec2 s = fx.ShakeOffset();
        most = std::max(most, std::max(std::abs(s.x), std::abs(s.y)));
    }
    REQUIRE(most > 0.3f * SHAKE_PIXELS);
    for (int f = 0; f < 120; ++f) {
        fx.Update(nullptr, 1.0f / 60.0f, 0);
    }
    REQUIRE(fx.ShakeOffset().x == 0.0f);
    REQUIRE(fx.ShakeOffset().y == 0.0f);
}

TEST_CASE("fx: a match sounds out its countdown and events without changing it", "[game][fx]") {
    MatchOptions opt;
    opt.isBotsOnly = true;
    opt.rounds = 1;
    MatchFlow heard(CreateDefaultTuning(), opt);
    MatchFlow quiet(CreateDefaultTuning(), opt);
    FxContext fx;
    const std::array<InputFrame, 4> none{};
    bool hasBeeped = false;
    bool hasGone = false;
    f32 playEnergy = 0.0f;
    for (int t = 0; t < 60 * 60 && heard.State().phase != MatchPhase::Results; ++t) {
        heard.Step(none);
        quiet.Step(none);
        fx.Update(&heard, 1.0f / 60.0f, FRAME);
        fx.world.Query<Voice>().Each([&](ecs::Entity, const Voice& v) {
            hasBeeped = hasBeeped || v.sound == Sound::Beep;
            hasGone = hasGone || v.sound == Sound::Go;
        });
        if (heard.State().phase == MatchPhase::Play) {
            playEnergy += ComputeEnergy(fx.mix);
        }
    }
    REQUIRE(hasBeeped);
    REQUIRE(hasGone);
    REQUIRE(playEnergy > 0.0f);
    // Listening reads the match and never writes it: both matches are still the same.
    REQUIRE(heard.tick == quiet.tick);
    REQUIRE(heard.State().phase == quiet.State().phase);
    for (u32 s = 0; s < heard.PlayerCount(); ++s) {
        REQUIRE(heard.GetPlayer(s).score == quiet.GetPlayer(s).score);
        REQUIRE(heard.GetPlayer(s).breaks == quiet.GetPlayer(s).breaks);
    }
}

TEST_CASE("fx: a highlight's events sound in slow motion, without trash talk or a freeze", "[game][fx]") {
    FxContext fx;
    SoundFeed feed;
    const auto push = [&](const GameEvent& e) {
        ++feed.serial;
        feed.items[feed.serial % feed.items.size()] = SoundEvent{e, feed.serial};
    };
    push(FallEvent{0, Vec2{}, Knockout{1, HitWeapon{}}}); // left over from an earlier highlight
    ListenToReplay(fx.world, feed);                       // a highlight starts: stale events skipped
    u32 cues = 0;
    fx.world.Query<SoundCue>().Each([&](ecs::Entity, const SoundCue&) { ++cues; });
    REQUIRE(cues == 0);

    push(FallEvent{0, Vec2{}, Knockout{1, HitWeapon{}}}); // 大鐵牛 knocks the person off, replayed
    ListenToReplay(fx.world, feed);
    f32 pitch = 0.0f;
    fx.world.Query<SoundCue>().Each([&](ecs::Entity, const SoundCue& c) {
        if (c.sound == Sound::Whistle) {
            pitch = c.pitch;
        }
    });
    REQUIRE(pitch > 0.0f);
    REQUIRE(pitch < 1.0f); // the person's whistle is at 1.0 live
    u32 lines = 0;
    fx.world.Query<BanterLine>().Each([&](ecs::Entity, const BanterLine&) { ++lines; });
    REQUIRE(lines == 0);
    REQUIRE_FALSE(fx.IsFrozen());
}
