#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <vector>

#include "ecs/singleton.hpp"
#include "fx/banter.hpp"
#include "fx/fx.hpp"
#include "fx/synth.hpp"
#include "tuning/tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

u32 countVoices(FxContext& fx) {
    u32 n = 0;
    fx.world.query<Voice>().each([&](ecs::Entity, const Voice&) { ++n; });
    return n;
}

f32 computeEnergy(std::span<const f32> block) {
    f32 sum = 0.0f;
    for (const f32 s : block) {
        sum += s * s;
    }
    return sum;
}

constexpr u32 kFrame = kSampleRate / 60; // one 60 Hz frame of audio

} // namespace

TEST_CASE("synth: every sound plays, stays bounded and ends on time", "[game][fx]") {
    for (u32 k = 0; k < kSoundCount; ++k) {
        const Sound s = static_cast<Sound>(k);
        // The music sounds take a note in Hz; the rest a pitch multiplier.
        const f32 pitch = s == Sound::Bass ? 110.0f : (s == Sound::Pluck ? 262.0f : 1.0f);
        Voice v = makeVoice(s, pitch, 1.0f, 0.0f, kSampleRate, 7);
        std::vector<f32> out(static_cast<std::size_t>(v.length) * 2 + 64, 0.0f);
        REQUIRE_FALSE(renderVoice(v, out, kSampleRate)); // the buffer holds all of it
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
    Voice whole = makeVoice(Sound::Snap, 1.0f, 1.0f, 0.3f, kSampleRate, 99);
    Voice parts = whole;
    std::vector<f32> a(static_cast<std::size_t>(whole.length) * 2, 0.0f);
    std::vector<f32> b(a.size(), 0.0f);
    renderVoice(whole, a, kSampleRate);
    for (std::size_t at = 0; at < b.size(); at += 2 * 333) {
        const std::size_t n = std::min<std::size_t>(2 * 333, b.size() - at);
        renderVoice(parts, std::span<f32>(b).subspan(at, n), kSampleRate);
    }
    REQUIRE(a == b);
}

TEST_CASE("fx: a cue becomes a voice and is heard; muted is silent", "[game][fx]") {
    FxContext fx;
    cueSound(fx.world, Sound::Honk, 1.0f);
    REQUIRE(computeEnergy(fx.update(nullptr, 1.0f / 60.0f, kFrame)) > 0.0f);
    REQUIRE(countVoices(fx) == 1);

    FxContext quiet;
    quiet.setMuted(true);
    cueSound(quiet.world, Sound::Honk, 1.0f);
    REQUIRE(computeEnergy(quiet.update(nullptr, 1.0f / 60.0f, kFrame)) == 0.0f);
}

TEST_CASE("fx: a pile of the same hit in one moment plays once", "[game][fx]") {
    FxContext fx;
    for (int i = 0; i < 6; ++i) {
        cueSound(fx.world, Sound::Thud, 1.0f);
    }
    cueSound(fx.world, Sound::Snap, 1.0f); // a different sound still gets through
    fx.update(nullptr, 1.0f / 60.0f, kFrame);
    REQUIRE(countVoices(fx) == 2);
    // Once the gap has passed the same sound may start again.
    for (int f = 0; f < 6; ++f) {
        fx.update(nullptr, 1.0f / 60.0f, kFrame);
    }
    cueSound(fx.world, Sound::Thud, 1.0f);
    fx.update(nullptr, 1.0f / 60.0f, kFrame);
    u32 thuds = 0;
    fx.world.query<Voice>().each(
        [&](ecs::Entity, const Voice& v) { thuds += v.sound == Sound::Thud ? 1u : 0u; });
    REQUIRE(thuds == 2);
}

TEST_CASE("fx: a hitstop holds, then cools down before the next one", "[game][fx]") {
    FxContext fx;
    addHitFeel(fx.world, 0.5f, 0.05f);
    REQUIRE(fx.isFrozen());
    fx.update(nullptr, 1.0f / 60.0f, 0);
    REQUIRE(fx.isFrozen()); // 0.05 s is three 60 Hz frames
    for (int f = 0; f < 3; ++f) {
        fx.update(nullptr, 1.0f / 60.0f, 0);
    }
    REQUIRE_FALSE(fx.isFrozen());
    addHitFeel(fx.world, 0.5f, 0.05f); // too soon after the last
    REQUIRE_FALSE(fx.isFrozen());
    for (int f = 0; f < 30; ++f) {
        fx.update(nullptr, 1.0f / 60.0f, 0);
    }
    addHitFeel(fx.world, 0.5f, 0.05f);
    REQUIRE(fx.isFrozen());
}

TEST_CASE("fx: shake grows with trauma and fades out", "[game][fx]") {
    FxContext fx;
    REQUIRE(fx.shakeOffset().x == 0.0f);
    addHitFeel(fx.world, 1.0f, 0.0f);
    f32 most = 0.0f;
    for (int f = 0; f < 10; ++f) {
        fx.update(nullptr, 1.0f / 60.0f, 0);
        const Vec2 s = fx.shakeOffset();
        most = std::max(most, std::max(std::abs(s.x), std::abs(s.y)));
    }
    REQUIRE(most > 0.3f * kShakePixels);
    for (int f = 0; f < 120; ++f) {
        fx.update(nullptr, 1.0f / 60.0f, 0);
    }
    REQUIRE(fx.shakeOffset().x == 0.0f);
    REQUIRE(fx.shakeOffset().y == 0.0f);
}

TEST_CASE("fx: a match sounds out its countdown and events without changing it", "[game][fx]") {
    MatchOptions opt;
    opt.isBotsOnly = true;
    opt.rounds = 1;
    MatchFlow heard(createDefaultTuning(), opt);
    MatchFlow quiet(createDefaultTuning(), opt);
    FxContext fx;
    const std::array<InputFrame, 4> none{};
    bool hasBeeped = false;
    bool hasGone = false;
    f32 playEnergy = 0.0f;
    for (int t = 0; t < 60 * 60 && heard.state().phase != MatchPhase::Results; ++t) {
        heard.step(none);
        quiet.step(none);
        fx.update(&heard, 1.0f / 60.0f, kFrame);
        fx.world.query<Voice>().each([&](ecs::Entity, const Voice& v) {
            hasBeeped = hasBeeped || v.sound == Sound::Beep;
            hasGone = hasGone || v.sound == Sound::Go;
        });
        if (heard.state().phase == MatchPhase::Play) {
            playEnergy += computeEnergy(fx.mix);
        }
    }
    REQUIRE(hasBeeped);
    REQUIRE(hasGone);
    REQUIRE(playEnergy > 0.0f);
    // Listening reads the match and never writes it: both matches are still the same.
    REQUIRE(heard.tick == quiet.tick);
    REQUIRE(heard.state().phase == quiet.state().phase);
    for (u32 s = 0; s < heard.playerCount(); ++s) {
        REQUIRE(heard.getPlayer(s).score == quiet.getPlayer(s).score);
        REQUIRE(heard.getPlayer(s).breaks == quiet.getPlayer(s).breaks);
    }
}

TEST_CASE("fx: a highlight's events sound in slow motion, without trash talk or a freeze", "[game][fx]") {
    FxContext fx;
    SoundFeed feed;
    const auto push = [&](GameEvent e) {
        ++feed.serial;
        feed.items[feed.serial % feed.items.size()] = SoundEvent{e, feed.serial};
    };
    push(GameEvent{GameEventType::Fall, 0, Vec2{}, 1}); // left over from an earlier highlight
    listenToReplay(fx.world, feed);                     // a highlight starts: stale events skipped
    u32 cues = 0;
    fx.world.query<SoundCue>().each([&](ecs::Entity, const SoundCue&) { ++cues; });
    REQUIRE(cues == 0);

    push(GameEvent{GameEventType::Fall, 0, Vec2{}, 1}); // 大鐵牛 knocks the person off, replayed
    listenToReplay(fx.world, feed);
    f32 pitch = 0.0f;
    fx.world.query<SoundCue>().each([&](ecs::Entity, const SoundCue& c) {
        if (c.sound == Sound::Whistle) {
            pitch = c.pitch;
        }
    });
    REQUIRE(pitch > 0.0f);
    REQUIRE(pitch < 1.0f); // the person's whistle is at 1.0 live
    u32 lines = 0;
    fx.world.query<BanterLine>().each([&](ecs::Entity, const BanterLine&) { ++lines; });
    REQUIRE(lines == 0);
    REQUIRE_FALSE(fx.isFrozen());
}
