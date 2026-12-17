#include "arena/event_arena.hpp"

#include <algorithm>

#include "core/fixed_vector.hpp"
#include "core/rng.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"

namespace nuts_bolts::game {

namespace {

// Pushes overlapping rigs apart, keeping each inside room where it fits: every rig keeps its
// spawn order, and a pair closer than kSpawnGap moves apart by half the shortfall each.
void spreadRigs(ecs::World& w, SpawnRoom room) {
    constexpr f32 kSpawnGap = 0.3f;
    constexpr u32 kPasses = 32;
    struct RigSpan {
        ecs::Entity rig;
        f32 left, right, shift;
        u8 startSlotIndex;
    };
    FixedVector<RigSpan, kMaxContestants> items;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (!items.isFull()) {
            items.push_back(RigSpan{c.rig, 1e9f, -1e9f, 0.0f, c.startSlotIndex});
        }
    });
    w.query<RigPart, physics::RigidBody>().each(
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
    for (u32 pass = 0; pass < kPasses; ++pass) {
        for (u32 i = 1; i < items.size(); ++i) {
            const f32 lack =
                kSpawnGap - (items[i].left + items[i].shift - items[i - 1].right - items[i - 1].shift);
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
        w.query<RigPart, physics::RigidBody, physics::Pose>().each(
            [&](ecs::Entity, const RigPart& part, const physics::RigidBody& rb, physics::Pose& pose) {
                if (part.owner != it.rig) {
                    return;
                }
                const Vec2 at{pose.position.x + it.shift, pose.position.y};
                b2Body_SetTransform(rb.id, physics::toB2(at), b2Body_GetRotation(rb.id));
                pose = physics::readPose(rb.id);
            });
    }
}

} // namespace

std::array<u8, kMaxContestants> createStartSlots(u64 seed) {
    std::array<u8, kMaxContestants> slots{0, 1, 2, 3};
    Pcg32 rng(seed, 0x736c6f74ull); // "slot"
    for (u32 i = kMaxContestants - 1; i > 0; --i) {
        std::swap(slots[i], slots[rng.nextBelow(i + 1)]);
    }
    return slots;
}

std::unique_ptr<Arena> createContestArena(const Tuning& tuning, const ContestSetup& setup) {
    f32 gravity = setup.contest == ContestType::Heist ? tuning.levels.heist.gravity : tuning.gravity;
    if (setup.mutator == Mutator::LowGravity) {
        gravity *= tuning.mutators.lowGravity;
    }
    ArenaOptions options{gravity};
    options.hasContest = true;
    options.mutator = setup.mutator;
    auto arena = std::make_unique<Arena>(tuning, options);
    ecs::World& w = arena->world;
    w.spawnWith(ContestClock{setup.contest, 0, 0, 0, 0.0f, -1.0f, -10.0f, 0, setup.mutator});

    const ContestRules& rules = getContestRules(setup.contest);
    rules.build(w, tuning, setup.seed);
    ecs::getSingleton<ArenaState>(w).killY = getContestClock(w).killY;

    const u32 players = std::min(setup.playerCount, kMaxContestants);
    const std::array<u8, kMaxContestants> slots = createStartSlots(setup.seed);
    for (u32 p = 0; p < players; ++p) {
        Contestant c{};
        c.design = setup.designs[p];
        c.player = static_cast<u8>(p);
        c.lives = static_cast<u8>(setup.contest == ContestType::Sumo ? tuning.sumo.lives
                                                                     : tuning.levels.ring.lives);
        c.startSlotIndex = slots[p];
        const SpawnPoint at = rules.spawnPoint(w, c.startSlotIndex);
        const ecs::Entity rig = spawnRig(w, c.design, c.player, Vec2{at.x, at.groundY}, at.groundY);
        c.rig = rig;
        w.spawnWith(c);
    }
    spreadRigs(w, rules.spawnRoom(w));

    return arena;
}

void startContest(Arena& arena) {
    getContestClock(arena.world).isStarted = 1;
}

bool isContestOver(Arena& arena) {
    return getContestRules(getContestClock(arena.world).contest).isOver(arena.world);
}

bool hasContestEnded(Arena& arena) {
    return getContestClock(arena.world).isEnded != 0;
}

Ranking rankContest(Arena& arena) {
    std::array<Contestant, kMaxContestants> all{};
    u32 n = 0;
    arena.world.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (n < all.size()) {
            all[n++] = c;
        }
    });
    std::sort(all.begin(), all.begin() + n,
              [](const Contestant& a, const Contestant& b) { return a.player < b.player; });
    const ContestRules& rules = getContestRules(getContestClock(arena.world).contest);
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
