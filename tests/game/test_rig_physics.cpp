// L3 physics stability tests (spec 3.1): the C++ port of prototype/tools/smoke-test.js.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

#include "arena/arena.hpp"
#include "ecs/singleton.hpp"
#include "rig/game_events.hpp"
#include "rig/rig_assembly.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;
using physics::Pose;
using physics::RigidBody;

namespace {

struct PartSpec {
    u32 socket = 0;
    PartType type{};
    i8 key0 = 0; // binding of action key 1
    i8 key1 = 0;
};

Blueprint makeCoreWith(std::initializer_list<PartSpec> parts) {
    Blueprint bp;
    for (const PartSpec& p : parts) {
        i32 index = kNoNode;
        REQUIRE(addPart(bp, kCoreParent, p.socket, p.type, &index) == EditResult::Ok);
        bp.nodes[static_cast<u32>(index)].bind[0] = p.key0;
        bp.nodes[static_cast<u32>(index)].bind[1] = p.key1;
    }
    return bp;
}

struct Sandbox {
    Arena arena{createDefaultTuning(), ArenaOptions{createDefaultTuning().gravity}};
    std::array<InputFrame, 4> input{};

    Sandbox() { addStaticBox(arena, Vec2{0.0f, -0.5f}, Vec2{80.0f, 0.5f}); }

    ecs::Entity spawnTestRig(const Blueprint& bp, u8 player = 0, f32 x = 0.0f, f32 groundY = 0.0f) {
        return spawnRig(arena.world, bp, player, Vec2{x, 0.0f}, groundY);
    }
    void runSeconds(f32 seconds) {
        const int ticks = static_cast<int>(std::lround(seconds * 60.0f));
        for (int i = 0; i < ticks; ++i) {
            arena.step(input);
        }
    }
    template <class Fn>
    void runSeconds(f32 seconds, Fn&& each) {
        const int ticks = static_cast<int>(std::lround(seconds * 60.0f));
        for (int i = 0; i < ticks; ++i) {
            arena.step(input);
            each();
        }
    }
    Rig& getRig(ecs::Entity r) { return *arena.world.get<Rig>(r); }
    Vec2 getCorePosition(ecs::Entity r) { return arena.world.get<Pose>(r)->position; }
    const Blueprint& getDesign(ecs::Entity r) { return arena.world.get<RigDesign>(r)->blueprint; }
    u32 countClusters() { return arena.world.query<DebrisCluster>().count(); }
    // Moves every body of an assembly (a rig or a debris cluster) so its root sits at to, at rest.
    void placeAssembly(ecs::Entity owner, Vec2 to) {
        const ecs::Entity root = arena.world.get<DebrisCluster>(owner)->root;
        const Vec2 shift = to - arena.world.get<Pose>(root)->position;
        arena.world.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
            if (p.owner == owner) {
                const b2Vec2 at = b2Body_GetPosition(rb.id);
                b2Body_SetTransform(rb.id, b2Vec2{at.x + shift.x, at.y + shift.y}, b2Body_GetRotation(rb.id));
                b2Body_SetLinearVelocity(rb.id, b2Vec2{0.0f, 0.0f});
                b2Body_SetAngularVelocity(rb.id, 0.0f);
            }
        });
    }
    bool isFinite(ecs::Entity r) {
        bool isOk = true;
        arena.world.query<RigPart, Pose>().each([&](ecs::Entity, const RigPart& p, const Pose& pose) {
            if (p.owner == r) {
                isOk = isOk && std::isfinite(pose.position.x) && std::isfinite(pose.position.y) &&
                       std::isfinite(pose.angle);
            }
        });
        return isOk;
    }
    ecs::Entity findPart(ecs::Entity r, PartType type) {
        ecs::Entity found;
        arena.world.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
            if (p.owner == r && p.node != kCoreParent && p.type == type) {
                found = e;
            }
        });
        return found;
    }
    ecs::Entity findNode(ecs::Entity r, i32 node) {
        ecs::Entity found;
        arena.world.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
            if (p.owner == r && p.node == node) {
                found = e;
            }
        });
        return found;
    }
};

InputFrame makeFrame(u8 buttons, i8 moveX = 0) {
    return InputFrame{moveX, 0, buttons, 0};
}

} // namespace

TEST_CASE("every part rests without breaking and survives being driven", "[rig][L3]") {
    for (u32 type = 0; type < kPartTypeCount; ++type) {
        CAPTURE(getPartGeometry(static_cast<PartType>(type)).name);
        Sandbox s;
        const PartType t = static_cast<PartType>(type);
        const ecs::Entity r = s.spawnTestRig(makeCoreWith({{0, t, 1}, {4, t, 1}, {6, t, 1}}));
        s.runSeconds(2.5f);
        CHECK(s.getRig(r).breakCount == 0);
        s.input[0] = makeFrame(kButtonAction1);
        s.runSeconds(1.5f);
        s.input[0] = {};
        s.runSeconds(1.0f);
        CHECK(s.isFinite(r));
        CHECK(s.getRig(r).needsRespawn == 0);
    }
}

TEST_CASE("a bare core can move and jump", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.spawnTestRig(Blueprint{});
    s.runSeconds(0.5f);
    s.input[0] = makeFrame(0, 127);
    s.runSeconds(1.2f);
    CHECK(s.getCorePosition(r).x > 4.0f);
    s.input[0] = {};
    s.runSeconds(1.0f);
    s.input[0] = makeFrame(kButtonJump);
    f32 maxY = 0.0f;
    s.runSeconds(0.5f, [&] { maxY = std::max(maxY, s.getCorePosition(r).y); });
    CHECK(maxY > 1.6f);
}

TEST_CASE("a heavy rig still moves", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r =
        s.spawnTestRig(makeCoreWith({{6, PartType::Anchor}, {5, PartType::Anchor}, {7, PartType::Anchor}}));
    s.runSeconds(0.5f);
    const f32 x0 = s.getCorePosition(r).x;
    s.input[0] = makeFrame(0, 127);
    s.runSeconds(2.0f);
    CHECK(s.getCorePosition(r).x - x0 > 2.0f);
}

TEST_CASE("a driven wheel rolls the rig to the right", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.spawnTestRig(makeCoreWith({{5, PartType::Wheel, 1}, {7, PartType::Wheel, 1}}));
    s.runSeconds(0.5f);
    const f32 x0 = s.getCorePosition(r).x;
    s.input[0] = makeFrame(kButtonAction1);
    s.runSeconds(1.5f);
    CHECK(s.getCorePosition(r).x - x0 > 3.0f);
}

TEST_CASE("landing from a height breaks nothing", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.spawnTestRig(
        makeCoreWith({{0, PartType::Arm}, {4, PartType::Arm}, {6, PartType::Paddle}}), 0, 0.0f, 3.0f);
    s.runSeconds(2.0f);
    CHECK(s.getRig(r).breakCount == 0);
}

TEST_CASE("a fast heavy hit breaks a part off", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}));
    s.runSeconds(1.0f);
    // A heavy block thrown at the arm, counted like an opponent's part.
    const ecs::Entity block = s.arena.world.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{s.getCorePosition(r).x + 6.0f, s.getCorePosition(r).y};
    bd.linearVelocity = b2Vec2{-30.0f, 0.0f};
    bd.gravityScale = 0.0f;
    bd.userData = physics::toUserData(block);
    const b2BodyId body = b2CreateBody(s.arena.physics.id(), &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = 20.0f;
    const b2Polygon box = b2MakeBox(0.4f, 0.4f);
    b2CreatePolygonShape(body, &sd, &box);
    s.arena.world.add<RigidBody>(block, RigidBody{body});
    s.arena.world.add<Pose>(block, physics::readPose(body));
    s.arena.world.add<HitSource>(block, HitSource{1.0f});
    s.runSeconds(1.0f);
    CHECK(s.getRig(r).breakCount == 1);
    CHECK(s.getDesign(r).count == 0);
    CHECK(s.countClusters() == 1);
}

TEST_CASE("spinners fighting stay finite", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.spawnTestRig(
        makeCoreWith({{0, PartType::Spinner, 1}, {4, PartType::Arm}, {2, PartType::Arm}}), 0, -1.6f);
    const ecs::Entity b = s.spawnTestRig(
        makeCoreWith({{4, PartType::Spinner, 1}, {0, PartType::Arm}, {2, PartType::Arm}}), 1, 1.6f);
    s.runSeconds(0.8f);
    s.input[0] = makeFrame(kButtonAction1, 127);
    s.input[1] = makeFrame(kButtonAction1, -127);
    s.runSeconds(4.0f);
    CHECK(s.isFinite(a));
    CHECK(s.isFinite(b));
}

TEST_CASE("a broken part leaves the design and can be picked up", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{0, PartType::Wheel}}), 0, 0.0f);
    const ecs::Entity b = s.spawnTestRig(Blueprint{}, 1, 2.0f);
    s.runSeconds(0.5f);
    const ecs::Entity cluster = detachPart(s.arena.world, s.findPart(a, PartType::Wheel));
    CHECK(s.getDesign(a).count == 0);
    CHECK(s.countClusters() == 1);
    REQUIRE(attachCluster(s.arena.world, b, cluster));
    REQUIRE(s.getDesign(b).count == 1);
    CHECK((s.getDesign(b).nodes[0].flags & kNodeFree) != 0);
    CHECK(hasBinding(s.getDesign(b).nodes[0])); // picked-up actuated parts get a key
    CHECK(s.countClusters() == 0);
    s.runSeconds(1.0f);
    CHECK(s.isFinite(b));
}

TEST_CASE("picking up your own broken part does not make it free", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{0, PartType::Wheel}}), 0, 0.0f);
    s.runSeconds(0.5f);
    const ecs::Entity cluster = detachPart(s.arena.world, s.findPart(a, PartType::Wheel));
    REQUIRE(attachCluster(s.arena.world, a, cluster));
    REQUIRE(s.getDesign(a).count == 1);
    CHECK((s.getDesign(a).nodes[0].flags & kNodeFree) == 0); // it was paid for, and still is
}

TEST_CASE("holding pick reaches past a piece too big to carry", "[rig][L3]") {
    Sandbox s;
    ecs::getSingleton<ActiveTuning>(s.arena.world).value.maxParts = 1.0f; // room for one more part
    Blueprint chain;
    i32 first = kNoNode;
    i32 second = kNoNode;
    REQUIRE(addPart(chain, kCoreParent, 0, PartType::Arm, &first) == EditResult::Ok);
    REQUIRE(addPart(chain, first, 0, PartType::Arm, &second) == EditResult::Ok);
    const ecs::Entity bigRig = s.spawnTestRig(chain, 0, -6.0f);
    const ecs::Entity smallRig = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}), 2, 6.0f);
    const ecs::Entity b = s.spawnTestRig(Blueprint{}, 1, 0.0f);
    s.runSeconds(0.3f);
    const ecs::Entity bigPiece = detachPart(s.arena.world, s.findNode(bigRig, first)); // both arms
    const ecs::Entity smallPiece = detachPart(s.arena.world, s.findPart(smallRig, PartType::Arm));
    REQUIRE(s.arena.world.get<DebrisCluster>(bigPiece)->blueprint.count == 2);
    // The two-part piece lies nearer the picker than the one-part piece; both within reach.
    s.placeAssembly(bigPiece, Vec2{-1.6f, 0.4f});
    s.placeAssembly(smallPiece, Vec2{2.2f, 0.4f});
    s.getRig(b).pickHold = createDefaultTuning().scavengeHoldSeconds; // the pick completes this tick
    s.input[1] = makeFrame(kButtonPick);
    s.arena.step(s.input);
    CHECK(s.getDesign(b).count == 1);
    CHECK(s.arena.world.isAlive(bigPiece));
    CHECK_FALSE(s.arena.world.isAlive(smallPiece));
}

TEST_CASE("holding pick near debris attaches it", "[rig][L3]") {
    Sandbox s;
    ecs::getSingleton<ActiveTuning>(s.arena.world).value.autoPickupDelay = 1e6f; // a keeps away from it
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}), 0, 0.0f);
    const ecs::Entity b = s.spawnTestRig(Blueprint{}, 1, 4.0f);
    s.runSeconds(0.5f);
    detachPart(s.arena.world, s.findPart(a, PartType::Arm));
    s.runSeconds(0.5f);
    s.input[1] = makeFrame(kButtonPick, -60); // walk towards the piece while holding pick
    s.runSeconds(2.5f);
    CHECK(s.getDesign(b).count == 1);
    CHECK(s.countClusters() == 0);
}

TEST_CASE("a lost part comes back on touch once it has lain loose a moment", "[rig][L3]") {
    Sandbox s;
    const f32 delay = ecs::getSingleton<ActiveTuning>(s.arena.world).value.autoPickupDelay;
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}), 0, 0.0f);
    const ecs::Entity b = s.spawnTestRig(Blueprint{}, 1, 8.0f);
    s.runSeconds(0.5f);
    const ecs::Entity piece = detachPart(s.arena.world, s.findPart(a, PartType::Arm));
    s.placeAssembly(piece, s.getCorePosition(a) + Vec2{0.6f, 0.4f}); // touching the core it came off
    s.runSeconds(delay * 0.5f);
    CHECK(s.getDesign(a).count == 0); // not straight back: losing it still costs a moment
    s.placeAssembly(piece, s.getCorePosition(a) + Vec2{0.6f, 0.4f});
    s.runSeconds(delay);
    CHECK(s.getDesign(a).count == 1);
    CHECK(s.countClusters() == 0);
    CHECK(s.getDesign(b).count == 0);
}

TEST_CASE("a rival's lost part is only taken by holding pick", "[rig][L3]") {
    Sandbox s;
    const f32 delay = ecs::getSingleton<ActiveTuning>(s.arena.world).value.autoPickupDelay;
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}), 0, -8.0f);
    const ecs::Entity b = s.spawnTestRig(Blueprint{}, 1, 0.0f);
    s.runSeconds(0.5f);
    const ecs::Entity piece = detachPart(s.arena.world, s.findPart(a, PartType::Arm));
    s.placeAssembly(piece, s.getCorePosition(b) + Vec2{0.6f, 0.4f});
    s.runSeconds(delay + 0.5f);
    CHECK(s.getDesign(b).count == 0);
    CHECK(s.arena.world.isAlive(piece));
}

TEST_CASE("a full rig does not pick anything up", "[rig][L3]") {
    Sandbox s;
    Blueprint full;
    i32 parent = kCoreParent;
    for (u32 i = 0; i < kMaxParts; ++i) {
        addPart(full, parent, 0, PartType::Arm, &parent);
    }
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{4, PartType::Wheel}}), 0, -3.0f);
    const ecs::Entity b = s.spawnTestRig(full, 1, 3.0f);
    s.runSeconds(0.2f);
    const ecs::Entity cluster = detachPart(s.arena.world, s.findPart(a, PartType::Wheel));
    CHECK_FALSE(attachCluster(s.arena.world, b, cluster));
    CHECK(s.arena.world.isAlive(cluster));
    CHECK(s.getDesign(b).count == kMaxParts);
}

TEST_CASE("after a break the remaining parts keep their own bindings", "[rig][L3]") {
    Sandbox s;
    // Node 0 is the arm (key 1), node 1 the wheel (key 2).
    const ecs::Entity r =
        s.spawnTestRig(makeCoreWith({{0, PartType::Arm, 1, 0}, {6, PartType::Wheel, 0, 1}}));
    s.runSeconds(0.5f);
    detachPart(s.arena.world, s.findPart(r, PartType::Arm));
    REQUIRE(s.getDesign(r).count == 1);
    const ecs::Entity wheel = s.findPart(r, PartType::Wheel);
    CHECK(s.arena.world.get<RigPart>(wheel)->node == 0);
    s.input[0] = makeFrame(kButtonAction2);
    s.runSeconds(0.1f);
    CHECK(s.arena.world.get<RigPart>(wheel)->isActive == 1);
}

TEST_CASE("long chains respect the mass ratio and stay stable", "[rig][L3]") {
    Sandbox s;
    Blueprint chain;
    i32 parent = kCoreParent;
    for (int i = 0; i < 6; ++i) {
        addPart(chain, parent, 0, PartType::Anchor, &parent);
    }
    const ecs::Entity r = s.spawnTestRig(chain);
    const Tuning t = createDefaultTuning();
    bool isRatioOk = true;
    s.arena.world.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == r && !p.parent.isNull()) {
            const f32 parentMass = b2Body_GetMass(s.arena.world.get<RigidBody>(p.parent)->id);
            isRatioOk = isRatioOk && b2Body_GetMass(rb.id) <= t.massRatioLimit * parentMass + 1e-4f;
        }
    });
    CHECK(isRatioOk);
    s.runSeconds(2.0f);
    CHECK(s.isFinite(r));
}

TEST_CASE("a claw lets go of a body that disappears", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.spawnTestRig(makeCoreWith({{4, PartType::Claw, 1}}), 0, 0.0f);
    const ecs::Entity b = s.spawnTestRig(makeCoreWith({{0, PartType::Anchor}}), 1, -2.4f);
    s.runSeconds(0.5f);
    s.input[0] = makeFrame(kButtonAction1, -127); // close the claw and push left into the other rig
    s.runSeconds(0.05f);
    s.input[0] = makeFrame(0, -127);
    ecs::Entity claw = s.findPart(a, PartType::Claw);
    bool isHeld = false;
    s.runSeconds(2.0f, [&] { isHeld = isHeld || B2_IS_NON_NULL(s.arena.world.get<Grip>(claw)->joint); });
    REQUIRE(isHeld);
    destroyAssembly(s.arena.world, b);
    s.input[0] = {};
    s.runSeconds(0.1f);
    CHECK(B2_IS_NULL(s.arena.world.get<Grip>(claw)->joint));
    CHECK(s.isFinite(a));
}

TEST_CASE("the same blueprint and inputs give the same state hash", "[rig][determinism]") {
    auto runOnce = [] {
        Sandbox s;
        s.spawnTestRig(
            makeCoreWith({{0, PartType::Arm, 1}, {6, PartType::Wheel, 0, 1}, {2, PartType::Piston, 1}}), 0,
            -2.0f);
        s.spawnTestRig(makeCoreWith({{4, PartType::Spinner, 1}, {7, PartType::Thruster, 0, 1}}), 1, 2.0f);
        for (int tick = 0; tick < 600; ++tick) {
            s.input[0] = makeFrame(static_cast<u8>((tick / 20) % 2 ? kButtonAction1 : kButtonAction2), 100);
            s.input[1] = makeFrame(
                static_cast<u8>((tick / 30) % 3 == 0 ? kButtonAction1 | kButtonJump : kButtonAction2), -90);
            s.arena.step(s.input);
        }
        return s.arena.computeStateHash();
    };
    CHECK(runOnce() == runOnce());
}

TEST_CASE("balloons slow a fall and a full set does not float away", "[rig][L3]") {
    auto dropFrom = [](const Blueprint& bp) {
        Sandbox s;
        const ecs::Entity r = s.spawnTestRig(bp, 0, 0.0f, 8.0f);
        s.runSeconds(0.6f);
        return s.getCorePosition(r).y;
    };
    const f32 bare = dropFrom(Blueprint{});
    const f32 lifted = dropFrom(makeCoreWith({{1, PartType::Balloon}, {3, PartType::Balloon}}));
    CHECK(lifted > bare + 0.3f);

    Sandbox s;
    const ecs::Entity r = s.spawnTestRig(
        makeCoreWith({{1, PartType::Balloon}, {2, PartType::Balloon}, {3, PartType::Balloon}}));
    s.runSeconds(5.0f);
    CHECK(s.getCorePosition(r).y < 3.0f); // three balloons almost cancel gravity, but not quite
    CHECK(s.getRig(r).needsRespawn == 0);
}

TEST_CASE("venting a balloon dashes the rig the way the balloon points", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.spawnTestRig(makeCoreWith({{2, PartType::Balloon, 1}})); // on top, pointing up
    s.runSeconds(1.0f);
    const f32 y0 = s.getCorePosition(r).y;
    s.input[0] = makeFrame(kButtonAction1);
    s.runSeconds(0.6f);
    CHECK(s.getCorePosition(r).y > y0 + 0.5f);
    const Thruster& air = *s.arena.world.get<Thruster>(s.findPart(r, PartType::Balloon));
    CHECK(air.fuel < createDefaultTuning().parts[static_cast<u32>(PartType::Balloon)].fuel);
}

TEST_CASE("a thruster stops pushing once the rig goes faster than its top speed", "[rig][L3]") {
    const Tuning& t = createDefaultTuning();
    const f32 top = t.core.thrustTopSpeed * t.core.maxMoveSpeed;
    // How much faster the rig goes along the flame's push after a short burst from startSpeed.
    auto gain = [&](f32 startSpeed) {
        Sandbox s;
        const ecs::Entity r = s.spawnTestRig(makeCoreWith({{4, PartType::Thruster, 1}}));
        s.runSeconds(1.0f);
        const f32 a = s.arena.world.get<Pose>(s.findPart(r, PartType::Thruster))->angle;
        const Vec2 push{-std::cos(a), -std::sin(a)}; // the flame points along the part's +x
        s.arena.world.query<RigPart, RigidBody>().each(
            [&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
                if (p.owner == r) {
                    b2Body_SetLinearVelocity(rb.id, b2Vec2{push.x * startSpeed, push.y * startSpeed});
                }
            });
        const b2BodyId core = s.arena.world.get<RigidBody>(r)->id;
        auto along = [&] {
            const b2Vec2 v = b2Body_GetLinearVelocity(core);
            return v.x * push.x + v.y * push.y;
        };
        const f32 before = along();
        s.input[0] = makeFrame(kButtonAction1);
        s.runSeconds(0.1f);
        return along() - before;
    };
    const f32 slow = gain(0.0f);
    const f32 fast = gain(top * 1.5f);
    INFO("slow " << slow << " fast " << fast);
    CHECK(slow > 0.5f);
    CHECK(fast < 0.0f); // only friction and drag left
}

TEST_CASE("a horn blast shoves the rigs around it, not its own rig or rigs out of reach", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity honker = s.spawnTestRig(makeCoreWith({{2, PartType::Horn, 1}}), 0, 0.0f);
    const ecs::Entity left = s.spawnTestRig(Blueprint{}, 1, -2.0f);
    const ecs::Entity right = s.spawnTestRig(Blueprint{}, 2, 2.0f);
    const ecs::Entity distant = s.spawnTestRig(Blueprint{}, 3, 12.0f);
    s.runSeconds(1.0f);
    const f32 me = s.getCorePosition(honker).x;
    const f32 l0 = s.getCorePosition(left).x;
    const f32 r0 = s.getCorePosition(right).x;
    const f32 d0 = s.getCorePosition(distant).x;
    s.input[0] = makeFrame(kButtonAction1);
    s.runSeconds(0.5f); // held: one blast, not one per tick
    s.input[0] = {};
    s.runSeconds(0.5f);
    CHECK(s.getCorePosition(left).x < l0 - 0.5f);
    CHECK(s.getCorePosition(right).x > r0 + 0.5f);
    CHECK(std::fabs(s.getCorePosition(distant).x - d0) < 0.05f);
    CHECK(std::fabs(s.getCorePosition(honker).x - me) < 0.3f);
    const ecs::Entity horn = s.findPart(honker, PartType::Horn);
    CHECK(s.arena.world.get<Horn>(horn)->cooldown > 0.0f);
    CHECK(s.arena.world.get<Horn>(horn)->hasFired == 0);
}

TEST_CASE("a horn waits out its cooldown before blasting again", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity honker = s.spawnTestRig(makeCoreWith({{2, PartType::Horn, 1}}), 0, 0.0f);
    s.runSeconds(1.0f);
    const ecs::Entity horn = s.findPart(honker, PartType::Horn);
    const f32 cooldown = createDefaultTuning().parts[static_cast<u32>(PartType::Horn)].honkCooldown;
    // Tap the key five times a second for a little longer than one cooldown: the first tap
    // blasts, the taps during the cooldown do nothing, the first tap after it blasts again.
    u32 blasts = 0;
    f32 last = s.arena.world.get<Horn>(horn)->cooldown;
    const int ticks = static_cast<int>((cooldown + 0.3f) * 60.0f);
    for (int tick = 0; tick < ticks; ++tick) {
        s.input[0] = tick % 12 == 0 ? makeFrame(kButtonAction1) : InputFrame{};
        s.arena.step(s.input);
        const f32 now = s.arena.world.get<Horn>(horn)->cooldown;
        blasts += now > last ? 1u : 0u;
        last = now;
    }
    CHECK(blasts == 2);
}

TEST_CASE("a glove punch goes out, comes back and shoves the rig it hits", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity puncher = s.spawnTestRig(makeCoreWith({{0, PartType::Glove, 1}}), 0, 0.0f);
    const ecs::Entity target = s.spawnTestRig(Blueprint{}, 1, 2.3f);
    s.runSeconds(1.0f);
    const f32 before = s.getCorePosition(target).x;
    const ecs::Entity glove = s.findPart(puncher, PartType::Glove);
    const b2JointId joint = s.arena.world.get<PartJoint>(glove)->id;
    s.input[0] = makeFrame(kButtonAction1);
    f32 reach = 0.0f;
    s.runSeconds(0.25f, [&] { reach = std::max<f32>(reach, b2PrismaticJoint_GetCurrentTranslation(joint)); });
    s.input[0] = {};
    s.runSeconds(1.0f);
    CHECK(reach > 0.5f);
    CHECK(b2PrismaticJoint_GetCurrentTranslation(joint) < 0.2f);
    CHECK(s.getCorePosition(target).x > before + 1.0f);
    CHECK(s.arena.world.get<Punch>(glove)->hasLanded == 1);
    CHECK(s.getRig(target).breakCount == 0);
}

namespace {

u32 countEvents(ecs::World& w, GameEventType type) {
    const auto& events = ecs::getSingleton<GameEvents>(w).events;
    return static_cast<u32>(
        std::count_if(events.begin(), events.end(), [&](const GameEvent& e) { return e.type == type; }));
}

} // namespace

TEST_CASE("hits: a rival's hard hit is reported once per 0.2 s", "[rig]") {
    Arena arena{createDefaultTuning(), ArenaOptions{createDefaultTuning().gravity}};
    Rig victim{};
    victim.player = 1;
    victim.lastHitBy = kNoPlayer;
    reportHit(arena.world, victim, 2, kBodyPart, Vec2{1.0f, 2.0f}, 100);
    victim.lastHitBy = 2;
    victim.lastHitTick = 100;
    reportHit(arena.world, victim, 2, kBodyPart, Vec2{}, 100 + kHitRepeatTicks - 1); // same rival, too soon
    reportHit(arena.world, victim, 3, kBodyPart, Vec2{}, 105);                       // another rival counts
    reportHit(arena.world, victim, 2, kBodyPart, Vec2{}, 100 + kHitRepeatTicks);     // long enough after
    REQUIRE(countEvents(arena.world, GameEventType::Hit) == 3);
    const GameEvent& first = ecs::getSingleton<GameEvents>(arena.world).events.front();
    REQUIRE(first.player == 1);
    REQUIRE(first.other == 2);
    REQUIRE(first.position == Vec2{1.0f, 2.0f});
}

TEST_CASE("hits never crowd out rule events", "[rig]") {
    ArenaOptions options{createDefaultTuning().gravity};
    options.eventCapacity = 8;
    Arena arena{createDefaultTuning(), options};
    Rig victim{};
    victim.lastHitBy = kNoPlayer;
    for (u8 attacker = 0; attacker < 10; ++attacker) {
        reportHit(arena.world, victim, attacker, kBodyPart, Vec2{}, 0);
    }
    REQUIRE(countEvents(arena.world, GameEventType::Hit) == 4);
    for (int i = 0; i < 4; ++i) {
        pushGameEvent(arena.world, GameEvent{GameEventType::Fall, 1, Vec2{}});
    }
    REQUIRE(countEvents(arena.world, GameEventType::Fall) == 4);
}

TEST_CASE("a held magnet pulls a rival and a loose piece in, not rigs out of reach", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity puller = s.spawnTestRig(makeCoreWith({{0, PartType::Magnet, 1}}), 0, 0.0f);
    const ecs::Entity rival = s.spawnTestRig(Blueprint{}, 1, 3.0f);
    const ecs::Entity distant = s.spawnTestRig(Blueprint{}, 2, 12.0f);
    const ecs::Entity donor = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}), 3, -20.0f);
    s.runSeconds(0.5f);
    const ecs::Entity piece = detachPart(s.arena.world, s.findPart(donor, PartType::Arm));
    s.placeAssembly(piece, Vec2{-2.0f, 0.3f}); // behind the magnet's rig, within reach of the magnet
    s.runSeconds(0.5f);
    const f32 r0 = s.getCorePosition(rival).x;
    const f32 d0 = s.getCorePosition(distant).x;
    const f32 p0 = s.arena.world.get<Pose>(s.arena.world.get<DebrisCluster>(piece)->root)->position.x;
    s.input[0] = makeFrame(kButtonAction1);
    s.runSeconds(1.0f);
    CHECK(s.getCorePosition(rival).x < r0 - 0.4f);
    CHECK(std::fabs(s.getCorePosition(distant).x - d0) < 0.05f);
    CHECK(s.arena.world.get<Pose>(s.arena.world.get<DebrisCluster>(piece)->root)->position.x > p0 + 0.2f);
    s.input[0] = {};
    s.runSeconds(0.1f);
    CHECK(s.arena.world.get<Magnet>(s.findPart(puller, PartType::Magnet))->isPulling == 0);
}

TEST_CASE("a suction foot holds the rig to the floor while held, then lets go", "[rig][L3]") {
    Sandbox s;
    const PartStats& stats = createDefaultTuning().parts[static_cast<u32>(PartType::Suction)];
    const ecs::Entity rig =
        s.spawnTestRig(makeCoreWith({{6, PartType::Suction, 1}}), 0, 0.0f); // socket 6 points down
    s.runSeconds(1.0f);
    const ecs::Entity foot = s.findPart(rig, PartType::Suction);
    s.input[0] = makeFrame(kButtonAction1);
    s.runSeconds(0.2f);
    REQUIRE(B2_IS_NON_NULL(s.arena.world.get<Suction>(foot)->joint));
    // Shoved sideways while stuck: it stays put.
    const f32 x0 = s.getCorePosition(rig).x;
    b2Body_SetLinearVelocity(s.arena.world.get<RigidBody>(rig)->id, b2Vec2{4.0f, 0.0f});
    s.runSeconds(0.5f);
    CHECK(std::fabs(s.getCorePosition(rig).x - x0) < 0.3f);
    // Still held past holdTime: it lets go by itself and rests before sticking again.
    s.runSeconds(stats.holdTime);
    CHECK(B2_IS_NULL(s.arena.world.get<Suction>(foot)->joint));
    CHECK(s.arena.world.get<Suction>(foot)->restSeconds > 0.0f);
    s.runSeconds(stats.regrabDelay + 0.1f);
    CHECK(B2_IS_NON_NULL(s.arena.world.get<Suction>(foot)->joint));
    // Releasing the key lets go at once.
    s.input[0] = {};
    s.runSeconds(1.0f / 60.0f);
    CHECK(B2_IS_NULL(s.arena.world.get<Suction>(foot)->joint));
}

TEST_CASE("a tape roll picks up loose pieces it touches and drops them when it breaks off", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity roller = s.spawnTestRig(makeCoreWith({{0, PartType::Tape}}), 0, 0.0f);
    const ecs::Entity donor = s.spawnTestRig(makeCoreWith({{0, PartType::Arm}}), 1, -20.0f);
    s.runSeconds(0.5f);
    const ecs::Entity tape = s.findPart(roller, PartType::Tape);
    const ecs::Entity piece = detachPart(s.arena.world, s.findPart(donor, PartType::Arm));
    s.placeAssembly(piece, s.arena.world.get<Pose>(tape)->position + Vec2{0.6f, 0.0f});
    s.runSeconds(0.5f);
    REQUIRE(s.arena.world.get<Tape>(tape)->count == 1);
    CHECK(s.arena.world.query<TapedTo>().count() == 1);
    CHECK(s.getDesign(roller).count == 1); // stuck on, not part of the design
    // It rides along.
    const Vec2 rel = s.arena.world.get<Pose>(s.arena.world.get<DebrisCluster>(piece)->root)->position -
                     s.getCorePosition(roller);
    s.input[0] = makeFrame(0, 60);
    s.runSeconds(1.0f);
    s.input[0] = {};
    const Vec2 relAfter = s.arena.world.get<Pose>(s.arena.world.get<DebrisCluster>(piece)->root)->position -
                          s.getCorePosition(roller);
    CHECK(lengthSq(relAfter - rel) < 0.25f);
    // The roll breaks off: the piece drops.
    detachPart(s.arena.world, tape);
    s.runSeconds(0.1f);
    CHECK(s.arena.world.query<TapedTo>().count() == 0);
    CHECK(s.isFinite(roller));
}
