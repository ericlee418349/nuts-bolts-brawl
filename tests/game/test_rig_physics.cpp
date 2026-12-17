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

Blueprint MakeCoreWith(std::initializer_list<PartSpec> parts) {
    Blueprint bp;
    for (const PartSpec& p : parts) {
        i32 index = NO_NODE;
        REQUIRE(AddPart(bp, CORE_PARENT, p.socket, p.type, &index) == EditResult::Ok);
        bp.nodes[static_cast<u32>(index)].bind[0] = p.key0;
        bp.nodes[static_cast<u32>(index)].bind[1] = p.key1;
    }
    return bp;
}

struct Sandbox {
    Arena arena{CreateDefaultTuning(), ArenaOptions{CreateDefaultTuning().gravity}};
    std::array<InputFrame, 4> input{};

    Sandbox() { AddStaticBox(arena, Vec2{0.0f, -0.5f}, Vec2{80.0f, 0.5f}); }

    ecs::Entity SpawnTestRig(const Blueprint& bp, u8 player = 0, f32 x = 0.0f, f32 groundY = 0.0f) {
        return SpawnRig(arena.world, bp, player, Vec2{x, 0.0f}, groundY);
    }
    void RunSeconds(f32 seconds) {
        const int ticks = static_cast<int>(std::lround(seconds * 60.0f));
        for (int i = 0; i < ticks; ++i) {
            arena.Step(input);
        }
    }
    template <class Fn>
    void RunSeconds(f32 seconds, Fn&& each) {
        const int ticks = static_cast<int>(std::lround(seconds * 60.0f));
        for (int i = 0; i < ticks; ++i) {
            arena.Step(input);
            each();
        }
    }
    Rig& GetRig(ecs::Entity r) { return *arena.world.Get<Rig>(r); }
    Vec2 GetCorePosition(ecs::Entity r) { return arena.world.Get<Pose>(r)->position; }
    const Blueprint& GetDesign(ecs::Entity r) { return arena.world.Get<RigDesign>(r)->blueprint; }
    u32 CountClusters() { return arena.world.Query<DebrisCluster>().Count(); }
    // Moves every body of an assembly (a rig or a debris cluster) so its root sits at to, at rest.
    void PlaceAssembly(ecs::Entity owner, Vec2 to) {
        const ecs::Entity root = arena.world.Get<DebrisCluster>(owner)->root;
        const Vec2 shift = to - arena.world.Get<Pose>(root)->position;
        arena.world.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
            if (p.owner == owner) {
                const b2Vec2 at = b2Body_GetPosition(rb.id);
                b2Body_SetTransform(rb.id, b2Vec2{at.x + shift.x, at.y + shift.y}, b2Body_GetRotation(rb.id));
                b2Body_SetLinearVelocity(rb.id, b2Vec2{0.0f, 0.0f});
                b2Body_SetAngularVelocity(rb.id, 0.0f);
            }
        });
    }
    bool IsFinite(ecs::Entity r) {
        bool isOk = true;
        arena.world.Query<RigPart, Pose>().Each([&](ecs::Entity, const RigPart& p, const Pose& pose) {
            if (p.owner == r) {
                isOk = isOk && std::isfinite(pose.position.x) && std::isfinite(pose.position.y) &&
                       std::isfinite(pose.angle);
            }
        });
        return isOk;
    }
    ecs::Entity FindPart(ecs::Entity r, PartType type) {
        ecs::Entity found;
        arena.world.Query<RigPart>().Each([&](ecs::Entity e, const RigPart& p) {
            if (p.owner == r && p.node != CORE_PARENT && p.type == type) {
                found = e;
            }
        });
        return found;
    }
    ecs::Entity FindNode(ecs::Entity r, i32 node) {
        ecs::Entity found;
        arena.world.Query<RigPart>().Each([&](ecs::Entity e, const RigPart& p) {
            if (p.owner == r && p.node == node) {
                found = e;
            }
        });
        return found;
    }
};

InputFrame MakeFrame(u8 buttons, i8 moveX = 0) {
    return InputFrame{moveX, 0, buttons, 0};
}

} // namespace

TEST_CASE("every part rests without breaking and survives being driven", "[rig][L3]") {
    for (u32 type = 0; type < PART_TYPE_COUNT; ++type) {
        CAPTURE(GetPartGeometry(static_cast<PartType>(type)).name);
        Sandbox s;
        const PartType t = static_cast<PartType>(type);
        const ecs::Entity r = s.SpawnTestRig(MakeCoreWith({{0, t, 1}, {4, t, 1}, {6, t, 1}}));
        s.RunSeconds(2.5f);
        CHECK(s.GetRig(r).breakCount == 0);
        s.input[0] = MakeFrame(ButtonAction1);
        s.RunSeconds(1.5f);
        s.input[0] = {};
        s.RunSeconds(1.0f);
        CHECK(s.IsFinite(r));
        CHECK(s.GetRig(r).needsRespawn == 0);
    }
}

TEST_CASE("a bare core can move and jump", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.SpawnTestRig(Blueprint{});
    s.RunSeconds(0.5f);
    s.input[0] = MakeFrame(0, 127);
    s.RunSeconds(1.2f);
    CHECK(s.GetCorePosition(r).x > 4.0f);
    s.input[0] = {};
    s.RunSeconds(1.0f);
    s.input[0] = MakeFrame(ButtonJump);
    f32 maxY = 0.0f;
    s.RunSeconds(0.5f, [&] { maxY = std::max(maxY, s.GetCorePosition(r).y); });
    CHECK(maxY > 1.6f);
}

TEST_CASE("a heavy rig still moves", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r =
        s.SpawnTestRig(MakeCoreWith({{6, PartType::Anchor}, {5, PartType::Anchor}, {7, PartType::Anchor}}));
    s.RunSeconds(0.5f);
    const f32 x0 = s.GetCorePosition(r).x;
    s.input[0] = MakeFrame(0, 127);
    s.RunSeconds(2.0f);
    CHECK(s.GetCorePosition(r).x - x0 > 2.0f);
}

TEST_CASE("a driven wheel rolls the rig to the right", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.SpawnTestRig(MakeCoreWith({{5, PartType::Wheel, 1}, {7, PartType::Wheel, 1}}));
    s.RunSeconds(0.5f);
    const f32 x0 = s.GetCorePosition(r).x;
    s.input[0] = MakeFrame(ButtonAction1);
    s.RunSeconds(1.5f);
    CHECK(s.GetCorePosition(r).x - x0 > 3.0f);
}

TEST_CASE("landing from a height breaks nothing", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.SpawnTestRig(
        MakeCoreWith({{0, PartType::Arm}, {4, PartType::Arm}, {6, PartType::Paddle}}), 0, 0.0f, 3.0f);
    s.RunSeconds(2.0f);
    CHECK(s.GetRig(r).breakCount == 0);
}

TEST_CASE("a fast heavy hit breaks a part off", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}));
    s.RunSeconds(1.0f);
    // A heavy block thrown at the arm, counted like an opponent's part.
    const ecs::Entity block = s.arena.world.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{s.GetCorePosition(r).x + 6.0f, s.GetCorePosition(r).y};
    bd.linearVelocity = b2Vec2{-30.0f, 0.0f};
    bd.gravityScale = 0.0f;
    bd.userData = physics::ToUserData(block);
    const b2BodyId body = b2CreateBody(s.arena.physics.Id(), &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = 20.0f;
    const b2Polygon box = b2MakeBox(0.4f, 0.4f);
    b2CreatePolygonShape(body, &sd, &box);
    s.arena.world.Add<RigidBody>(block, RigidBody{body});
    s.arena.world.Add<Pose>(block, physics::ReadPose(body));
    s.arena.world.Add<HitSource>(block, HitSource{1.0f});
    s.RunSeconds(1.0f);
    CHECK(s.GetRig(r).breakCount == 1);
    CHECK(s.GetDesign(r).count == 0);
    CHECK(s.CountClusters() == 1);
}

TEST_CASE("spinners fighting stay finite", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.SpawnTestRig(
        MakeCoreWith({{0, PartType::Spinner, 1}, {4, PartType::Arm}, {2, PartType::Arm}}), 0, -1.6f);
    const ecs::Entity b = s.SpawnTestRig(
        MakeCoreWith({{4, PartType::Spinner, 1}, {0, PartType::Arm}, {2, PartType::Arm}}), 1, 1.6f);
    s.RunSeconds(0.8f);
    s.input[0] = MakeFrame(ButtonAction1, 127);
    s.input[1] = MakeFrame(ButtonAction1, -127);
    s.RunSeconds(4.0f);
    CHECK(s.IsFinite(a));
    CHECK(s.IsFinite(b));
}

TEST_CASE("a broken part leaves the design and can be picked up", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{0, PartType::Wheel}}), 0, 0.0f);
    const ecs::Entity b = s.SpawnTestRig(Blueprint{}, 1, 2.0f);
    s.RunSeconds(0.5f);
    const ecs::Entity cluster = DetachPart(s.arena.world, s.FindPart(a, PartType::Wheel));
    CHECK(s.GetDesign(a).count == 0);
    CHECK(s.CountClusters() == 1);
    REQUIRE(AttachCluster(s.arena.world, b, cluster));
    REQUIRE(s.GetDesign(b).count == 1);
    CHECK((s.GetDesign(b).nodes[0].flags & NODE_FREE) != 0);
    CHECK(HasBinding(s.GetDesign(b).nodes[0])); // picked-up actuated parts get a key
    CHECK(s.CountClusters() == 0);
    s.RunSeconds(1.0f);
    CHECK(s.IsFinite(b));
}

TEST_CASE("picking up your own broken part does not make it free", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{0, PartType::Wheel}}), 0, 0.0f);
    s.RunSeconds(0.5f);
    const ecs::Entity cluster = DetachPart(s.arena.world, s.FindPart(a, PartType::Wheel));
    REQUIRE(AttachCluster(s.arena.world, a, cluster));
    REQUIRE(s.GetDesign(a).count == 1);
    CHECK((s.GetDesign(a).nodes[0].flags & NODE_FREE) == 0); // it was paid for, and still is
}

TEST_CASE("holding pick reaches past a piece too big to carry", "[rig][L3]") {
    Sandbox s;
    ecs::GetSingleton<ActiveTuning>(s.arena.world).value.maxParts = 1.0f; // room for one more part
    Blueprint chain;
    i32 first = NO_NODE;
    i32 second = NO_NODE;
    REQUIRE(AddPart(chain, CORE_PARENT, 0, PartType::Arm, &first) == EditResult::Ok);
    REQUIRE(AddPart(chain, first, 0, PartType::Arm, &second) == EditResult::Ok);
    const ecs::Entity bigRig = s.SpawnTestRig(chain, 0, -6.0f);
    const ecs::Entity smallRig = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}), 2, 6.0f);
    const ecs::Entity b = s.SpawnTestRig(Blueprint{}, 1, 0.0f);
    s.RunSeconds(0.3f);
    const ecs::Entity bigPiece = DetachPart(s.arena.world, s.FindNode(bigRig, first)); // both arms
    const ecs::Entity smallPiece = DetachPart(s.arena.world, s.FindPart(smallRig, PartType::Arm));
    REQUIRE(s.arena.world.Get<DebrisCluster>(bigPiece)->blueprint.count == 2);
    // The two-part piece lies nearer the picker than the one-part piece; both within reach.
    s.PlaceAssembly(bigPiece, Vec2{-1.6f, 0.4f});
    s.PlaceAssembly(smallPiece, Vec2{2.2f, 0.4f});
    s.GetRig(b).pickHold = CreateDefaultTuning().scavengeHoldSeconds; // the pick completes this tick
    s.input[1] = MakeFrame(ButtonPick);
    s.arena.Step(s.input);
    CHECK(s.GetDesign(b).count == 1);
    CHECK(s.arena.world.IsAlive(bigPiece));
    CHECK_FALSE(s.arena.world.IsAlive(smallPiece));
}

TEST_CASE("holding pick near debris attaches it", "[rig][L3]") {
    Sandbox s;
    ecs::GetSingleton<ActiveTuning>(s.arena.world).value.autoPickupDelay = 1e6f; // a keeps away from it
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}), 0, 0.0f);
    const ecs::Entity b = s.SpawnTestRig(Blueprint{}, 1, 4.0f);
    s.RunSeconds(0.5f);
    DetachPart(s.arena.world, s.FindPart(a, PartType::Arm));
    s.RunSeconds(0.5f);
    s.input[1] = MakeFrame(ButtonPick, -60); // walk towards the piece while holding pick
    s.RunSeconds(2.5f);
    CHECK(s.GetDesign(b).count == 1);
    CHECK(s.CountClusters() == 0);
}

TEST_CASE("a lost part comes back on touch once it has lain loose a moment", "[rig][L3]") {
    Sandbox s;
    const f32 delay = ecs::GetSingleton<ActiveTuning>(s.arena.world).value.autoPickupDelay;
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}), 0, 0.0f);
    const ecs::Entity b = s.SpawnTestRig(Blueprint{}, 1, 8.0f);
    s.RunSeconds(0.5f);
    const ecs::Entity piece = DetachPart(s.arena.world, s.FindPart(a, PartType::Arm));
    s.PlaceAssembly(piece, s.GetCorePosition(a) + Vec2{0.6f, 0.4f}); // touching the core it came off
    s.RunSeconds(delay * 0.5f);
    CHECK(s.GetDesign(a).count == 0); // not straight back: losing it still costs a moment
    s.PlaceAssembly(piece, s.GetCorePosition(a) + Vec2{0.6f, 0.4f});
    s.RunSeconds(delay);
    CHECK(s.GetDesign(a).count == 1);
    CHECK(s.CountClusters() == 0);
    CHECK(s.GetDesign(b).count == 0);
}

TEST_CASE("a rival's lost part is only taken by holding pick", "[rig][L3]") {
    Sandbox s;
    const f32 delay = ecs::GetSingleton<ActiveTuning>(s.arena.world).value.autoPickupDelay;
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}), 0, -8.0f);
    const ecs::Entity b = s.SpawnTestRig(Blueprint{}, 1, 0.0f);
    s.RunSeconds(0.5f);
    const ecs::Entity piece = DetachPart(s.arena.world, s.FindPart(a, PartType::Arm));
    s.PlaceAssembly(piece, s.GetCorePosition(b) + Vec2{0.6f, 0.4f});
    s.RunSeconds(delay + 0.5f);
    CHECK(s.GetDesign(b).count == 0);
    CHECK(s.arena.world.IsAlive(piece));
}

TEST_CASE("a full rig does not pick anything up", "[rig][L3]") {
    Sandbox s;
    Blueprint full;
    i32 parent = CORE_PARENT;
    for (u32 i = 0; i < MAX_PARTS; ++i) {
        AddPart(full, parent, 0, PartType::Arm, &parent);
    }
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{4, PartType::Wheel}}), 0, -3.0f);
    const ecs::Entity b = s.SpawnTestRig(full, 1, 3.0f);
    s.RunSeconds(0.2f);
    const ecs::Entity cluster = DetachPart(s.arena.world, s.FindPart(a, PartType::Wheel));
    CHECK_FALSE(AttachCluster(s.arena.world, b, cluster));
    CHECK(s.arena.world.IsAlive(cluster));
    CHECK(s.GetDesign(b).count == MAX_PARTS);
}

TEST_CASE("after a break the remaining parts keep their own bindings", "[rig][L3]") {
    Sandbox s;
    // Node 0 is the arm (key 1), node 1 the wheel (key 2).
    const ecs::Entity r =
        s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm, 1, 0}, {6, PartType::Wheel, 0, 1}}));
    s.RunSeconds(0.5f);
    DetachPart(s.arena.world, s.FindPart(r, PartType::Arm));
    REQUIRE(s.GetDesign(r).count == 1);
    const ecs::Entity wheel = s.FindPart(r, PartType::Wheel);
    CHECK(s.arena.world.Get<RigPart>(wheel)->node == 0);
    s.input[0] = MakeFrame(ButtonAction2);
    s.RunSeconds(0.1f);
    CHECK(s.arena.world.Get<RigPart>(wheel)->isActive == 1);
}

TEST_CASE("long chains respect the mass ratio and stay stable", "[rig][L3]") {
    Sandbox s;
    Blueprint chain;
    i32 parent = CORE_PARENT;
    for (int i = 0; i < 6; ++i) {
        AddPart(chain, parent, 0, PartType::Anchor, &parent);
    }
    const ecs::Entity r = s.SpawnTestRig(chain);
    const Tuning t = CreateDefaultTuning();
    bool isRatioOk = true;
    s.arena.world.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == r && !p.parent.IsNull()) {
            const f32 parentMass = b2Body_GetMass(s.arena.world.Get<RigidBody>(p.parent)->id);
            isRatioOk = isRatioOk && b2Body_GetMass(rb.id) <= t.massRatioLimit * parentMass + 1e-4f;
        }
    });
    CHECK(isRatioOk);
    s.RunSeconds(2.0f);
    CHECK(s.IsFinite(r));
}

TEST_CASE("a claw lets go of a body that disappears", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity a = s.SpawnTestRig(MakeCoreWith({{4, PartType::Claw, 1}}), 0, 0.0f);
    const ecs::Entity b = s.SpawnTestRig(MakeCoreWith({{0, PartType::Anchor}}), 1, -2.4f);
    s.RunSeconds(0.5f);
    s.input[0] = MakeFrame(ButtonAction1, -127); // close the claw and push left into the other rig
    s.RunSeconds(0.05f);
    s.input[0] = MakeFrame(0, -127);
    ecs::Entity claw = s.FindPart(a, PartType::Claw);
    bool isHeld = false;
    s.RunSeconds(2.0f, [&] { isHeld = isHeld || B2_IS_NON_NULL(s.arena.world.Get<Grip>(claw)->joint); });
    REQUIRE(isHeld);
    DestroyAssembly(s.arena.world, b);
    s.input[0] = {};
    s.RunSeconds(0.1f);
    CHECK(B2_IS_NULL(s.arena.world.Get<Grip>(claw)->joint));
    CHECK(s.IsFinite(a));
}

TEST_CASE("the same blueprint and inputs give the same state hash", "[rig][determinism]") {
    auto runOnce = [] {
        Sandbox s;
        s.SpawnTestRig(
            MakeCoreWith({{0, PartType::Arm, 1}, {6, PartType::Wheel, 0, 1}, {2, PartType::Piston, 1}}), 0,
            -2.0f);
        s.SpawnTestRig(MakeCoreWith({{4, PartType::Spinner, 1}, {7, PartType::Thruster, 0, 1}}), 1, 2.0f);
        for (int tick = 0; tick < 600; ++tick) {
            s.input[0] = MakeFrame(static_cast<u8>((tick / 20) % 2 ? ButtonAction1 : ButtonAction2), 100);
            s.input[1] = MakeFrame(
                static_cast<u8>((tick / 30) % 3 == 0 ? ButtonAction1 | ButtonJump : ButtonAction2), -90);
            s.arena.Step(s.input);
        }
        return s.arena.ComputeStateHash();
    };
    CHECK(runOnce() == runOnce());
}

TEST_CASE("balloons slow a fall and a full set does not float away", "[rig][L3]") {
    auto dropFrom = [](const Blueprint& bp) {
        Sandbox s;
        const ecs::Entity r = s.SpawnTestRig(bp, 0, 0.0f, 8.0f);
        s.RunSeconds(0.6f);
        return s.GetCorePosition(r).y;
    };
    const f32 bare = dropFrom(Blueprint{});
    const f32 lifted = dropFrom(MakeCoreWith({{1, PartType::Balloon}, {3, PartType::Balloon}}));
    CHECK(lifted > bare + 0.3f);

    Sandbox s;
    const ecs::Entity r = s.SpawnTestRig(
        MakeCoreWith({{1, PartType::Balloon}, {2, PartType::Balloon}, {3, PartType::Balloon}}));
    s.RunSeconds(5.0f);
    CHECK(s.GetCorePosition(r).y < 3.0f); // three balloons almost cancel gravity, but not quite
    CHECK(s.GetRig(r).needsRespawn == 0);
}

TEST_CASE("venting a balloon dashes the rig the way the balloon points", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity r = s.SpawnTestRig(MakeCoreWith({{2, PartType::Balloon, 1}})); // on top, pointing up
    s.RunSeconds(1.0f);
    const f32 y0 = s.GetCorePosition(r).y;
    s.input[0] = MakeFrame(ButtonAction1);
    s.RunSeconds(0.6f);
    CHECK(s.GetCorePosition(r).y > y0 + 0.5f);
    const Thruster& air = *s.arena.world.Get<Thruster>(s.FindPart(r, PartType::Balloon));
    CHECK(air.fuel < CreateDefaultTuning().parts[static_cast<u32>(PartType::Balloon)].fuel);
}

TEST_CASE("a thruster stops pushing once the rig goes faster than its top speed", "[rig][L3]") {
    const Tuning& t = CreateDefaultTuning();
    const f32 top = t.core.thrustTopSpeed * t.core.maxMoveSpeed;
    // How much faster the rig goes along the flame's push after a short burst from startSpeed.
    auto gain = [&](f32 startSpeed) {
        Sandbox s;
        const ecs::Entity r = s.SpawnTestRig(MakeCoreWith({{4, PartType::Thruster, 1}}));
        s.RunSeconds(1.0f);
        const f32 a = s.arena.world.Get<Pose>(s.FindPart(r, PartType::Thruster))->angle;
        const Vec2 push{-std::cos(a), -std::sin(a)}; // the flame points along the part's +x
        s.arena.world.Query<RigPart, RigidBody>().Each(
            [&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
                if (p.owner == r) {
                    b2Body_SetLinearVelocity(rb.id, b2Vec2{push.x * startSpeed, push.y * startSpeed});
                }
            });
        const b2BodyId core = s.arena.world.Get<RigidBody>(r)->id;
        auto along = [&] {
            const b2Vec2 v = b2Body_GetLinearVelocity(core);
            return v.x * push.x + v.y * push.y;
        };
        const f32 before = along();
        s.input[0] = MakeFrame(ButtonAction1);
        s.RunSeconds(0.1f);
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
    const ecs::Entity honker = s.SpawnTestRig(MakeCoreWith({{2, PartType::Horn, 1}}), 0, 0.0f);
    const ecs::Entity left = s.SpawnTestRig(Blueprint{}, 1, -2.0f);
    const ecs::Entity right = s.SpawnTestRig(Blueprint{}, 2, 2.0f);
    const ecs::Entity distant = s.SpawnTestRig(Blueprint{}, 3, 12.0f);
    s.RunSeconds(1.0f);
    const f32 me = s.GetCorePosition(honker).x;
    const f32 l0 = s.GetCorePosition(left).x;
    const f32 r0 = s.GetCorePosition(right).x;
    const f32 d0 = s.GetCorePosition(distant).x;
    s.input[0] = MakeFrame(ButtonAction1);
    s.RunSeconds(0.5f); // held: one blast, not one per tick
    s.input[0] = {};
    s.RunSeconds(0.5f);
    CHECK(s.GetCorePosition(left).x < l0 - 0.5f);
    CHECK(s.GetCorePosition(right).x > r0 + 0.5f);
    CHECK(std::fabs(s.GetCorePosition(distant).x - d0) < 0.05f);
    CHECK(std::fabs(s.GetCorePosition(honker).x - me) < 0.3f);
    const ecs::Entity horn = s.FindPart(honker, PartType::Horn);
    CHECK(s.arena.world.Get<Horn>(horn)->cooldown > 0.0f);
    CHECK(s.arena.world.Get<Horn>(horn)->hasFired == 0);
}

TEST_CASE("a horn waits out its cooldown before blasting again", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity honker = s.SpawnTestRig(MakeCoreWith({{2, PartType::Horn, 1}}), 0, 0.0f);
    s.RunSeconds(1.0f);
    const ecs::Entity horn = s.FindPart(honker, PartType::Horn);
    const f32 cooldown = CreateDefaultTuning().parts[static_cast<u32>(PartType::Horn)].honkCooldown;
    // Tap the key five times a second for a little longer than one cooldown: the first tap
    // blasts, the taps during the cooldown do nothing, the first tap after it blasts again.
    u32 blasts = 0;
    f32 last = s.arena.world.Get<Horn>(horn)->cooldown;
    const int ticks = static_cast<int>((cooldown + 0.3f) * 60.0f);
    for (int tick = 0; tick < ticks; ++tick) {
        s.input[0] = tick % 12 == 0 ? MakeFrame(ButtonAction1) : InputFrame{};
        s.arena.Step(s.input);
        const f32 now = s.arena.world.Get<Horn>(horn)->cooldown;
        blasts += now > last ? 1u : 0u;
        last = now;
    }
    CHECK(blasts == 2);
}

TEST_CASE("a glove punch goes out, comes back and shoves the rig it hits", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity puncher = s.SpawnTestRig(MakeCoreWith({{0, PartType::Glove, 1}}), 0, 0.0f);
    const ecs::Entity target = s.SpawnTestRig(Blueprint{}, 1, 2.3f);
    s.RunSeconds(1.0f);
    const f32 before = s.GetCorePosition(target).x;
    const ecs::Entity glove = s.FindPart(puncher, PartType::Glove);
    const b2JointId joint = s.arena.world.Get<PartJoint>(glove)->id;
    s.input[0] = MakeFrame(ButtonAction1);
    f32 reach = 0.0f;
    s.RunSeconds(0.25f, [&] { reach = std::max<f32>(reach, b2PrismaticJoint_GetCurrentTranslation(joint)); });
    s.input[0] = {};
    s.RunSeconds(1.0f);
    CHECK(reach > 0.5f);
    CHECK(b2PrismaticJoint_GetCurrentTranslation(joint) < 0.2f);
    CHECK(s.GetCorePosition(target).x > before + 1.0f);
    CHECK(s.arena.world.Get<Punch>(glove)->hasLanded == 1);
    CHECK(s.GetRig(target).breakCount == 0);
}

namespace {

u32 CountEvents(ecs::World& w, GameEventType type) {
    const auto& events = ecs::GetSingleton<GameEvents>(w).events;
    return static_cast<u32>(
        std::count_if(events.begin(), events.end(), [&](const GameEvent& e) { return e.type == type; }));
}

} // namespace

TEST_CASE("hits: a rival's hard hit is reported once per 0.2 s", "[rig]") {
    Arena arena{CreateDefaultTuning(), ArenaOptions{CreateDefaultTuning().gravity}};
    Rig victim{};
    victim.player = 1;
    victim.lastHitBy = NO_PLAYER;
    ReportHit(arena.world, victim, 2, BODY_PART, Vec2{1.0f, 2.0f}, 100);
    victim.lastHitBy = 2;
    victim.lastHitTick = 100;
    ReportHit(arena.world, victim, 2, BODY_PART, Vec2{}, 100 + HIT_REPEAT_TICKS - 1); // same rival, too soon
    ReportHit(arena.world, victim, 3, BODY_PART, Vec2{}, 105);                        // another rival counts
    ReportHit(arena.world, victim, 2, BODY_PART, Vec2{}, 100 + HIT_REPEAT_TICKS);     // long enough after
    REQUIRE(CountEvents(arena.world, GameEventType::Hit) == 3);
    const GameEvent& first = ecs::GetSingleton<GameEvents>(arena.world).events.front();
    REQUIRE(first.player == 1);
    REQUIRE(first.other == 2);
    REQUIRE(first.position == Vec2{1.0f, 2.0f});
}

TEST_CASE("hits never crowd out rule events", "[rig]") {
    ArenaOptions options{CreateDefaultTuning().gravity};
    options.eventCapacity = 8;
    Arena arena{CreateDefaultTuning(), options};
    Rig victim{};
    victim.lastHitBy = NO_PLAYER;
    for (u8 attacker = 0; attacker < 10; ++attacker) {
        ReportHit(arena.world, victim, attacker, BODY_PART, Vec2{}, 0);
    }
    REQUIRE(CountEvents(arena.world, GameEventType::Hit) == 4);
    for (int i = 0; i < 4; ++i) {
        PushGameEvent(arena.world, GameEvent{GameEventType::Fall, 1, Vec2{}});
    }
    REQUIRE(CountEvents(arena.world, GameEventType::Fall) == 4);
}

TEST_CASE("a held magnet pulls a rival and a loose piece in, not rigs out of reach", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity puller = s.SpawnTestRig(MakeCoreWith({{0, PartType::Magnet, 1}}), 0, 0.0f);
    const ecs::Entity rival = s.SpawnTestRig(Blueprint{}, 1, 3.0f);
    const ecs::Entity distant = s.SpawnTestRig(Blueprint{}, 2, 12.0f);
    const ecs::Entity donor = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}), 3, -20.0f);
    s.RunSeconds(0.5f);
    const ecs::Entity piece = DetachPart(s.arena.world, s.FindPart(donor, PartType::Arm));
    s.PlaceAssembly(piece, Vec2{-2.0f, 0.3f}); // behind the magnet's rig, within reach of the magnet
    s.RunSeconds(0.5f);
    const f32 r0 = s.GetCorePosition(rival).x;
    const f32 d0 = s.GetCorePosition(distant).x;
    const f32 p0 = s.arena.world.Get<Pose>(s.arena.world.Get<DebrisCluster>(piece)->root)->position.x;
    s.input[0] = MakeFrame(ButtonAction1);
    s.RunSeconds(1.0f);
    CHECK(s.GetCorePosition(rival).x < r0 - 0.4f);
    CHECK(std::fabs(s.GetCorePosition(distant).x - d0) < 0.05f);
    CHECK(s.arena.world.Get<Pose>(s.arena.world.Get<DebrisCluster>(piece)->root)->position.x > p0 + 0.2f);
    s.input[0] = {};
    s.RunSeconds(0.1f);
    CHECK(s.arena.world.Get<Magnet>(s.FindPart(puller, PartType::Magnet))->isPulling == 0);
}

TEST_CASE("a suction foot holds the rig to the floor while held, then lets go", "[rig][L3]") {
    Sandbox s;
    const PartStats& stats = CreateDefaultTuning().parts[static_cast<u32>(PartType::Suction)];
    const ecs::Entity rig =
        s.SpawnTestRig(MakeCoreWith({{6, PartType::Suction, 1}}), 0, 0.0f); // socket 6 points down
    s.RunSeconds(1.0f);
    const ecs::Entity foot = s.FindPart(rig, PartType::Suction);
    s.input[0] = MakeFrame(ButtonAction1);
    s.RunSeconds(0.2f);
    REQUIRE(B2_IS_NON_NULL(s.arena.world.Get<Suction>(foot)->joint));
    // Shoved sideways while stuck: it stays put.
    const f32 x0 = s.GetCorePosition(rig).x;
    b2Body_SetLinearVelocity(s.arena.world.Get<RigidBody>(rig)->id, b2Vec2{4.0f, 0.0f});
    s.RunSeconds(0.5f);
    CHECK(std::fabs(s.GetCorePosition(rig).x - x0) < 0.3f);
    // Still held past holdTime: it lets go by itself and rests before sticking again.
    s.RunSeconds(stats.holdTime);
    CHECK(B2_IS_NULL(s.arena.world.Get<Suction>(foot)->joint));
    CHECK(s.arena.world.Get<Suction>(foot)->restSeconds > 0.0f);
    s.RunSeconds(stats.regrabDelay + 0.1f);
    CHECK(B2_IS_NON_NULL(s.arena.world.Get<Suction>(foot)->joint));
    // Releasing the key lets go at once.
    s.input[0] = {};
    s.RunSeconds(1.0f / 60.0f);
    CHECK(B2_IS_NULL(s.arena.world.Get<Suction>(foot)->joint));
}

TEST_CASE("a tape roll picks up loose pieces it touches and drops them when it breaks off", "[rig][L3]") {
    Sandbox s;
    const ecs::Entity roller = s.SpawnTestRig(MakeCoreWith({{0, PartType::Tape}}), 0, 0.0f);
    const ecs::Entity donor = s.SpawnTestRig(MakeCoreWith({{0, PartType::Arm}}), 1, -20.0f);
    s.RunSeconds(0.5f);
    const ecs::Entity tape = s.FindPart(roller, PartType::Tape);
    const ecs::Entity piece = DetachPart(s.arena.world, s.FindPart(donor, PartType::Arm));
    s.PlaceAssembly(piece, s.arena.world.Get<Pose>(tape)->position + Vec2{0.6f, 0.0f});
    s.RunSeconds(0.5f);
    REQUIRE(s.arena.world.Get<Tape>(tape)->count == 1);
    CHECK(s.arena.world.Query<TapedTo>().Count() == 1);
    CHECK(s.GetDesign(roller).count == 1); // stuck on, not part of the design
    // It rides along.
    const Vec2 rel = s.arena.world.Get<Pose>(s.arena.world.Get<DebrisCluster>(piece)->root)->position -
                     s.GetCorePosition(roller);
    s.input[0] = MakeFrame(0, 60);
    s.RunSeconds(1.0f);
    s.input[0] = {};
    const Vec2 relAfter = s.arena.world.Get<Pose>(s.arena.world.Get<DebrisCluster>(piece)->root)->position -
                          s.GetCorePosition(roller);
    CHECK(LengthSq(relAfter - rel) < 0.25f);
    // The roll breaks off: the piece drops.
    DetachPart(s.arena.world, tape);
    s.RunSeconds(0.1f);
    CHECK(s.arena.world.Query<TapedTo>().Count() == 0);
    CHECK(s.IsFinite(roller));
}
