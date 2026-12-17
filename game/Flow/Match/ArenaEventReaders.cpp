#include "Match/ArenaEventReaders.hpp"

#include <array>
#include <vector>

#include "Blueprint/Blueprint.hpp"
#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/DesignNote.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchFeeds.hpp"
#include "Parts/PartCatalog.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Replay/ReplayComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

// Counts what each seat's parts did, for the design note.
void TallyGameEvent(ecs::World& w, const GameEvent& e, u32 tick) {
    auto bump = [](u8& n) { n = n < 255u ? static_cast<u8>(n + 1u) : n; };
    const u32 gap = static_cast<u32>(NOTE_HIT_GAP * GetMatchTuning(w).physics.tickHz);
    ForEachSeat(w, [&](MatchPlayer& mp) {
        PartTally& t = mp.tally;
        if (e.type == GameEventType::Attach && e.player == mp.player) {
            bump(t.picks);
        } else if (e.type == GameEventType::Break && e.player == mp.player) {
            bump(t.breaks);
        } else if ((e.type == GameEventType::Hit || e.type == GameEventType::Fall) && e.other == mp.player) {
            const u32 slot = GetTallySlot(e.part);
            if (slot >= PART_SLOTS) {
                return;
            }
            if (e.type == GameEventType::Fall) {
                bump(t.knockouts[slot]);
                return;
            }
            if (e.player >= MAX_CONTESTANTS) {
                return;
            }
            u32& last = t.lastHitTicks[e.player];
            if (last == 0 || tick + 1u - last > gap) {
                bump(t.hits[slot]);
            }
            last = tick + 1u;
        }
    });
}

// Races: credits each rig's forward progress this tick to the driving parts that were on.
void TallyCarry(ecs::World& w, ecs::World& arena) {
    if (!IsRace(GetContestClock(arena).contest) || !IsContestLive(GetContestClock(arena))) {
        return;
    }
    // Driving part types on per rig this tick, as a bit per PartType.
    struct ActiveDrive {
        ecs::Entity rig;
        u32 types;
    };
    std::array<ActiveDrive, MAX_CONTESTANTS> on{};
    arena.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (c.player < MAX_CONTESTANTS) {
            on[c.player] = ActiveDrive{c.rig, 0u};
        }
    });
    arena.Query<RigPart>().Each([&](ecs::Entity, const RigPart& p) {
        if (p.isActive == 0 || p.node == CORE_PARENT) {
            return;
        }
        switch (GetPartGeometry(p.type).drive) {
        case DriveType::Spin:
        case DriveType::Thrust:
        case DriveType::Buoyant:
        case DriveType::Piston:
        case DriveType::Servo:
            break;
        default:
            return; // grabbing, punching or honking does not move you down the bridge
        }
        for (ActiveDrive& o : on) {
            if (!o.rig.IsNull() && o.rig == p.owner) {
                o.types |= 1u << static_cast<u32>(p.type);
            }
        }
    });
    ForEachSeat(w, [&](MatchPlayer& mp) {
        if (mp.player >= MAX_CONTESTANTS) {
            return;
        }
        PartTally& t = mp.tally;
        const ActiveDrive& o = on[mp.player];
        const physics::Pose* pose =
            o.rig.IsNull() || !arena.IsAlive(o.rig) ? nullptr : arena.Get<physics::Pose>(o.rig);
        if (pose == nullptr) {
            t.lastRig = ecs::Entity{};
            return;
        }
        const f32 step = pose->position.x - t.lastX;
        const bool isSame = t.lastRig == o.rig;
        t.lastRig = o.rig;
        t.lastX = pose->position.x;
        if (!isSame || step <= 0.0f || step > NOTE_MAX_CARRY_STEP) {
            return;
        }
        u32 types = o.types;
        if ((types & (1u << static_cast<u32>(PartType::Wheel))) != 0) {
            types &= ~(1u << static_cast<u32>(
                           PartType::Arm)); // rolling: an arm swinging along is a weapon, not a leg
        }
        if (types == 0) {
            t.carried[CORE_SLOT] += step;
            return;
        }
        for (u32 type = 0; type < PART_TYPE_COUNT; ++type) {
            if ((types & (1u << type)) != 0) {
                t.carried[type] += step;
            }
        }
    });
}

// Every event of this tick, in the order it happened.
const std::vector<GameEvent>& GetGameEvents(ecs::World& arena) {
    return ecs::GetSingleton<GameEvents>(arena).events;
}

// Ticks the arena has recorded so far; the last of them is the one that just ran.
u32 GetRecordedTicks(ecs::World& arena) {
    return static_cast<u32>(ecs::GetSingleton<InputLog>(arena).ticks.size());
}

// The big moments, for the highlight replay.
void ReadMoments(ecs::World& w, ecs::World& arena) {
    const u32 recorded = GetRecordedTicks(arena);
    if (recorded == 0) {
        return;
    }
    HighlightReel& reel = ecs::GetSingleton<HighlightReel>(w);
    const u8 people = GetPeopleMask(w);
    for (const GameEvent& e : GetGameEvents(arena)) {
        RecordHighlightMoment(reel, e, recorded - 1u, people);
    }
}

// Everything, for the sound and the hit feel.
void ReadSounds(ecs::World& w, ecs::World& arena) {
    SoundFeed& sounds = ecs::GetSingleton<SoundFeed>(w);
    for (const GameEvent& e : GetGameEvents(arena)) {
        ++sounds.serial;
        sounds.items[sounds.serial % sounds.items.size()] = SoundEvent{e, sounds.serial};
    }
}

// Hits, knockouts and parts, for the design note.
void ReadPartTallies(ecs::World& w, ecs::World& arena) {
    const u32 recorded = GetRecordedTicks(arena);
    if (recorded == 0 || !IsContestLive(GetContestClock(arena))) {
        return;
    }
    for (const GameEvent& e : GetGameEvents(arena)) {
        TallyGameEvent(w, e, recorded - 1u);
    }
}

// Parts lost and ghost drops, for the awards.
void ReadAwardCounts(ecs::World& w, ecs::World& arena) {
    if (!IsContestLive(GetContestClock(arena))) {
        return;
    }
    for (const GameEvent& e : GetGameEvents(arena)) {
        if (e.type != GameEventType::Break && e.type != GameEventType::GhostDrop) {
            continue;
        }
        if (MatchPlayer* mp = FindPlayer(w, e.player)) {
            u16& count = e.type == GameEventType::Break ? mp->breaks : mp->ghostDrops;
            ++count;
        }
    }
}

// Whether the match says it out loud. A plain fall only matters where lives count.
bool IsAnnounced(const GameEvent& e, ContestType contest) {
    switch (e.type) {
    case GameEventType::Finish:
    case GameEventType::Eliminated:
    case GameEventType::Goal:
    case GameEventType::OwnGoal:
        return true;
    case GameEventType::Fall:
        return contest == ContestType::Ring || contest == ContestType::Sumo || e.other != NO_PLAYER;
    default:
        return false;
    }
}

void ReadAnnouncements(ecs::World& w, ecs::World& arena) {
    MatchFeed& feed = ecs::GetSingleton<MatchFeed>(w);
    const ContestType contest = GetContestClock(arena).contest;
    for (const GameEvent& e : GetGameEvents(arena)) {
        if (IsAnnounced(e, contest)) {
            ++feed.serial;
            feed.items[feed.serial % feed.items.size()] =
                Announcement{e.type, e.player, e.other, feed.serial, e.part == TRAP_FALL ? u8{1} : u8{0}};
        }
    }
}

// Hard hits and broken parts, for the view's impact stars.
void ReadImpacts(ecs::World& w, ecs::World& arena) {
    EffectFeed& fx = ecs::GetSingleton<EffectFeed>(w);
    for (const GameEvent& e : GetGameEvents(arena)) {
        if (e.type == GameEventType::Hit || e.type == GameEventType::Break) {
            ++fx.serial;
            fx.items[fx.serial % fx.items.size()] =
                Impact{e.position, e.player, e.type == GameEventType::Break, fx.serial};
        }
    }
}

// Each reader writes its own part of the match World and none reads another's, so a new use of
// the contests is a new function and a line here.
using ArenaReader = void (*)(ecs::World& match, ecs::World& arena);
constexpr std::array<ArenaReader, 7> ARENA_READERS{&ReadMoments,     &ReadSounds,        &ReadPartTallies,
                                                   &ReadAwardCounts, &ReadAnnouncements, &ReadImpacts,
                                                   &TallyCarry};

} // namespace

void ReadArenaEvents(ecs::World& match, ecs::World& arena) {
    for (const ArenaReader read : ARENA_READERS) {
        read(match, arena);
    }
}

} // namespace nuts_bolts::game
