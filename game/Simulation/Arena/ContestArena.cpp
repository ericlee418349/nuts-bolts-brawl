#include "Arena/ContestArena.hpp"

#include <algorithm>

#include "Contest/ContestRules.hpp"
#include "Core/FixedVector.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Singleton.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigSpawn.hpp"

namespace nuts_bolts::game {

namespace {

// Pushes overlapping rigs apart, keeping each inside room where it fits: every rig keeps its
// spawn order, and a pair closer than SPAWN_GAP moves apart by half the shortfall each.
void SpreadRigs(ecs::World& w, SpawnRoom room) {
    constexpr f32 SPAWN_GAP = 0.3f;
    constexpr u32 PASSES = 32;
    struct RigSpan {
        ecs::Entity rig;
        f32 left, right, shift;
        u8 startSlotIndex;
    };
    FixedVector<RigSpan, MAX_CONTESTANTS> items;
    w.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (!items.IsFull()) {
            items.push_back(RigSpan{c.rig, 1e9f, -1e9f, 0.0f, c.startSlotIndex});
        }
    });
    w.Query<RigPart, physics::RigidBody>().Each(
        [&](ecs::Entity, const RigPart& part, const physics::RigidBody& rb) {
            for (RigSpan& it : items) {
                if (it.rig == part.owner) {
                    const b2AABB box = b2Body_ComputeBounds(rb.id);
                    it.left = std::min(it.left, box.lowerBound.x);
                    it.right = std::max(it.right, box.upperBound.x);
                }
            }
        });
    std::sort(items.begin(), items.end(), [](const RigSpan& a, const RigSpan& b) {
        const f32 ca = a.left + a.right;
        const f32 cb = b.left + b.right;
        return ca != cb ? ca < cb : a.startSlotIndex < b.startSlotIndex;
    });
    for (u32 pass = 0; pass < PASSES; ++pass) {
        for (u32 i = 1; i < items.size(); ++i) {
            const f32 lack =
                SPAWN_GAP - (items[i].left + items[i].shift - items[i - 1].right - items[i - 1].shift);
            if (lack > 0.0f) {
                items[i - 1].shift -= lack * 0.5f;
                items[i].shift += lack * 0.5f;
            }
        }
        for (RigSpan& it : items) {
            it.shift += std::max(0.0f, room.leftWall - (it.left + it.shift));
            it.shift -= std::max(0.0f, it.right + it.shift - room.rightWall);
        }
    }
    for (const RigSpan& it : items) {
        if (it.shift == 0.0f) {
            continue;
        }
        w.Query<RigPart, physics::RigidBody, physics::Pose>().Each(
            [&](ecs::Entity, const RigPart& part, const physics::RigidBody& rb, physics::Pose& pose) {
                if (part.owner != it.rig) {
                    return;
                }
                const Vec2 at{pose.position.x + it.shift, pose.position.y};
                b2Body_SetTransform(rb.id, physics::ToB2(at), b2Body_GetRotation(rb.id));
                pose = physics::ReadPose(rb.id);
            });
    }
}

} // namespace

std::array<u8, MAX_CONTESTANTS> CreateStartSlots(u64 seed) {
    std::array<u8, MAX_CONTESTANTS> slots{0, 1, 2, 3};
    Pcg32 rng(seed, 0x736c6f74ull); // "slot"
    for (u32 i = MAX_CONTESTANTS - 1; i > 0; --i) {
        std::swap(slots[i], slots[rng.NextBelow(i + 1)]);
    }
    return slots;
}

std::unique_ptr<Arena> CreateContestArena(const Tuning& tuning, const ContestSetup& setup) {
    f32 gravity = setup.contest == ContestType::Heist ? tuning.levels.heist.gravity : tuning.gravity;
    if (setup.mutator == Mutator::LowGravity) {
        gravity *= tuning.mutators.lowGravity;
    }
    ArenaOptions options{gravity};
    options.hasContest = true;
    options.mutator = setup.mutator;
    auto arena = std::make_unique<Arena>(tuning, options);
    ecs::World& w = arena->world;
    w.SpawnWith(ContestClock{setup.contest, 0, 0, 0, 0.0f, -1.0f, -10.0f, 0, setup.mutator});

    const ContestRules& rules = GetContestRules(setup.contest);
    rules.build(w, tuning, setup.seed);
    ecs::GetSingleton<ArenaState>(w).killY = GetContestClock(w).killY;

    const u32 players = std::min(setup.playerCount, MAX_CONTESTANTS);
    const std::array<u8, MAX_CONTESTANTS> slots = CreateStartSlots(setup.seed);
    for (u32 p = 0; p < players; ++p) {
        Contestant c{};
        c.design = setup.designs[p];
        c.player = static_cast<u8>(p);
        c.lives = static_cast<u8>(setup.contest == ContestType::Sumo ? tuning.sumo.lives
                                                                     : tuning.levels.ring.lives);
        c.startSlotIndex = slots[p];
        const SpawnPoint at = rules.spawnPoint(w, c.startSlotIndex);
        const ecs::Entity rig = SpawnRig(w, c.design, c.player, Vec2{at.x, at.groundY}, at.groundY);
        c.rig = rig;
        w.SpawnWith(c);
    }
    SpreadRigs(w, rules.spawnRoom(w));

    return arena;
}

void StartContest(Arena& arena) {
    GetContestClock(arena.world).isStarted = 1;
}

bool IsContestOver(Arena& arena) {
    return GetContestRules(GetContestClock(arena.world).contest).isOver(arena.world);
}

bool HasContestEnded(Arena& arena) {
    return GetContestClock(arena.world).isEnded != 0;
}

Ranking RankContest(Arena& arena) {
    std::array<Contestant, MAX_CONTESTANTS> all{};
    u32 n = 0;
    arena.world.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (n < all.size()) {
            all[n++] = c;
        }
    });
    std::sort(all.begin(), all.begin() + n,
              [](const Contestant& a, const Contestant& b) { return a.player < b.player; });
    const ContestRules& rules = GetContestRules(GetContestClock(arena.world).contest);
    std::stable_sort(all.begin(), all.begin() + n, rules.isAhead);
    Ranking r;
    r.count = n;
    for (u32 i = 0; i < n; ++i) {
        r.order[i] = all[i].player;
        const bool isTied = i > 0 && !rules.isAhead(all[i - 1], all[i]);
        r.place[i] = isTied ? r.place[i - 1] : static_cast<u8>(i);
    }
    return r;
}

} // namespace nuts_bolts::game
