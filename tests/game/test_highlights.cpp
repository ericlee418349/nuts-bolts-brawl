#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstring>
#include <string>

#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "replay/highlights.hpp"
#include "replay/snapshot.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

struct Fixture {
    Tuning tuning = defaultTuning();
    std::unique_ptr<Arena> arena;

    explicit Fixture(EventId id = EventId::Ring) {
        EventSetup setup;
        setup.id = id;
        for (u32 p = 0; p < kMaxContestants; ++p) {
            setup.designs[p] = starterBlueprint(p);
        }
        arena = createEventArena(tuning, setup);
        attachSnapshots(*arena, tuning);
        attachHighlights(*arena);
        startEvent(*arena);
    }
    // Steps n ticks; on the first, the given events are reported as if the rules pushed them.
    void step(u32 n, std::initializer_list<GameEvent> events = {}) {
        for (u32 i = 0; i < n; ++i) {
            if (i == 0 && events.size() > 0) {
                // Run the tick, then replay the events through the highlight system alone.
                arena->step(std::array<InputFrame, kMaxContestants>{});
                GameEvents& ge = ecs::singleton<GameEvents>(arena->world);
                ge.events.assign(events.begin(), events.end());
                highlightSystem(arena->world, ecs::TickContext{arena->tick - 1, 1.0f / 60.0f, {}});
                ge.events.clear();
                continue;
            }
            arena->step(std::array<InputFrame, kMaxContestants>{});
        }
    }
    HighlightLog& log() { return ecs::singleton<HighlightLog>(arena->world); }
    const SnapshotRing& ring() { return ecs::singleton<SnapshotRing>(arena->world); }
};

GameEvent ev(GameEventType type, u8 player, u8 other = kNoPlayer) {
    return GameEvent{type, player, Vec2{}, other};
}

u32 countKind(const HighlightLog& log, HighlightKind kind) {
    u32 n = 0;
    for (const HighlightCandidate& c : log.items) {
        n += c.kind == kind ? 1u : 0u;
    }
    return n;
}

} // namespace

TEST_CASE("highlights: a knockout outscores falling off alone", "[game][highlights]") {
    Fixture f;
    f.step(200);
    f.step(1, {ev(GameEventType::Fall, 1, kNoPlayer)});
    f.step(400);
    f.step(1, {ev(GameEventType::Fall, 2, 0)});
    f.step(200);
    REQUIRE(countKind(f.log(), HighlightKind::SelfFall) >= 1);
    REQUIRE(countKind(f.log(), HighlightKind::KnockOut) >= 1);
    const ClipPick pick = pickClips(f.log(), f.ring(), f.tuning, 1);
    REQUIRE(pick.count == 1);
    REQUIRE(pick.clips[0].kind == HighlightKind::KnockOut);
    REQUIRE(pick.clips[0].player == 0); // the attacker is the protagonist
    REQUIRE(pick.clips[0].other == 2);
}

TEST_CASE("highlights: breaks close together become one growing chain", "[game][highlights]") {
    Fixture f;
    f.step(200);
    f.step(1, {ev(GameEventType::Break, 3)});
    f.step(10);
    f.step(1, {ev(GameEventType::Break, 3)});
    f.step(10);
    f.step(1, {ev(GameEventType::Break, 3)});
    REQUIRE(countKind(f.log(), HighlightKind::PartChain) == 1);
    const auto it = std::find_if(f.log().items.begin(), f.log().items.end(), [](const HighlightCandidate& c) {
        return c.kind == HighlightKind::PartChain;
    });
    REQUIRE(it->count == 3);
    REQUIRE(it->player == 3);
    f.step(200);
    f.step(1, {ev(GameEventType::Break, 3)}); // too late: a new chain of one, not a highlight
    REQUIRE(countKind(f.log(), HighlightKind::PartChain) == 1);
}

TEST_CASE("highlights: overlapping clips keep only the better one", "[game][highlights]") {
    Fixture f;
    f.step(300);
    f.step(1, {ev(GameEventType::Goal, 1)});
    f.step(30);
    f.step(1, {ev(GameEventType::Fall, 2, 0)}); // half a second later: overlaps the goal
    f.step(600);
    f.step(1, {ev(GameEventType::Fall, 3, kNoPlayer)}); // ten seconds later: its own clip
    f.step(200);
    const ClipPick pick = pickClips(f.log(), f.ring(), f.tuning);
    REQUIRE(pick.count == 2);
    REQUIRE(pick.clips[0].kind == HighlightKind::KnockOut);
    REQUIRE(pick.clips[1].kind == HighlightKind::SelfFall);
    // Each clip spans clipHalfSeconds either side of its moment.
    const Clip& c = pick.clips[0];
    REQUIRE(frameAt(f.ring(), c.firstFrame) != nullptr);
    REQUIRE(frameAt(f.ring(), c.firstFrame)->tick + 90 <= c.tick + 3);
    REQUIRE(frameAt(f.ring(), c.lastFrame)->tick >= c.tick + 87);
}

TEST_CASE("highlights: snapshots keep the ghosts, who have no body", "[game][highlights]") {
    Fixture f(EventId::Bridge);
    f.step(30);
    const Contestant* c = findContestant(f.arena->world, 0);
    REQUIRE(f.arena->world.alive(c->rig));
    b2Body_SetTransform(f.arena->world.get<physics::RigidBody>(c->rig)->id, b2Vec2{0.0f, -30.0f},
                        b2Rot_identity);
    f.step(12);
    REQUIRE(findGhost(f.arena->world, 0) != nullptr);
    const SnapshotRing& ring = f.ring();
    REQUIRE(ring.written > 0);
    const std::span<const GhostSample> ghosts = ghostsAt(ring, ring.written - 1);
    REQUIRE(ghosts.size() == 1);
    CHECK(ghosts[0].player == 0);
    CHECK(ghostsAt(ring, 0).empty()); // nobody was haunting at the start
}

TEST_CASE("highlights: moments whose lead-in left the ring are dropped", "[game][highlights]") {
    Fixture f;
    f.tuning.replay.bufferSeconds = 2.0f;
    // Rebuild with a 2-second ring.
    EventSetup setup;
    setup.id = EventId::Ring;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        setup.designs[p] = starterBlueprint(p);
    }
    f.arena = createEventArena(f.tuning, setup);
    attachSnapshots(*f.arena, f.tuning);
    attachHighlights(*f.arena);
    startEvent(*f.arena);
    f.step(200);
    f.step(1, {ev(GameEventType::Goal, 1)});
    f.step(300); // five seconds later the goal's lead-in is gone
    f.step(1, {ev(GameEventType::Goal, 2)});
    f.step(30);
    const ClipPick pick = pickClips(f.log(), f.ring(), f.tuning);
    REQUIRE(pick.count == 1);
    REQUIRE(pick.clips[0].player == 2);
}

TEST_CASE("highlights: nothing happens, nothing is picked", "[game][highlights]") {
    Fixture f;
    f.step(10);
    REQUIRE(pickClips(f.log(), f.ring(), f.tuning).count == 0);
}

TEST_CASE("highlights: the countdown is not recorded", "[game][highlights]") {
    EventSetup setup;
    setup.id = EventId::Ring;
    const Tuning t = defaultTuning();
    auto arena = createEventArena(t, setup);
    attachHighlights(*arena);
    arena->step(std::array<InputFrame, kMaxContestants>{});
    GameEvents& ge = ecs::singleton<GameEvents>(arena->world);
    ge.events.push_back(ev(GameEventType::Goal, 0));
    highlightSystem(arena->world, ecs::TickContext{1, 1.0f / 60.0f, {}});
    REQUIRE(ecs::singleton<HighlightLog>(arena->world).items.empty());
}

TEST_CASE("captions: templates fill in players, counts and seconds", "[game][highlights]") {
    const Captions c = defaultCaptions();
    std::array<char, 48> out{};
    Clip clip{HighlightKind::KnockOut, 0, 2, 0, 0.0f, 0.0f, 0, 0, 0};
    formatCaption(c, clip, out);
    REQUIRE(std::string(out.data()) == "P1 SENT P3 FLYING");
    clip.kind = HighlightKind::PartChain;
    clip.player = 3;
    clip.count = 4;
    formatCaption(c, clip, out);
    REQUIRE(std::string(out.data()) == "P4 LOST 4 PARTS AT ONCE");
    clip.kind = HighlightKind::Airtime;
    clip.value = 2.04f;
    formatCaption(c, clip, out);
    REQUIRE(std::string(out.data()) == "P4 FLEW FOR 2.0 SECONDS");
    std::array<char, 6> small{};
    formatCaption(c, clip, small);
    REQUIRE(std::string(small.data()) == "P4 FL"); // cut, still terminated
}

TEST_CASE("captions: the data file overrides templates and rejects bad types", "[game][highlights]") {
    Captions c = defaultCaptions();
    std::string error;
    REQUIRE(parseCaptions(R"({"goal": "CROWN FOR P{a}!"})", c, error));
    REQUIRE(c.templates[static_cast<u32>(HighlightKind::Goal)] == "CROWN FOR P{a}!");
    REQUIRE(c.templates[0] == defaultCaptions().templates[0]); // missing keys keep their default
    const Captions before = c;
    REQUIRE_FALSE(parseCaptions(R"({"goal": 3})", c, error));
    REQUIRE(error.find("goal") != std::string::npos);
    REQUIRE(c.templates == before.templates);
}
