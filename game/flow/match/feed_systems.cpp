#include "match/feed_systems.hpp"

#include <array>
#include <vector>

#include "blueprint/blueprint.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "match/design_note.hpp"
#include "match/feeds.hpp"
#include "match/highlight.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_systems.hpp"
#include "replay/replay_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

// Counts what each seat's parts did, for the design note.
void tallyGameEvent(ecs::World& w, const GameEvent& e, u32 tick) {
    auto bump = [](u8& n) { n = n < 255u ? static_cast<u8>(n + 1u) : n; };
    const u32 gap = static_cast<u32>(kNoteHitGap * getMatchTuning(w).physics.tickHz);
    forEachSeat(w, [&](MatchPlayer& mp) {
        PartTally& t = mp.tally;
        if (e.type == GameEventType::Attach && e.player == mp.player) {
            bump(t.picks);
        } else if (e.type == GameEventType::Break && e.player == mp.player) {
            bump(t.breaks);
        } else if ((e.type == GameEventType::Hit || e.type == GameEventType::Fall) && e.other == mp.player) {
            const u32 slot = getTallySlot(e.part);
            if (slot >= kPartSlots) {
                return;
            }
            if (e.type == GameEventType::Fall) {
                bump(t.knockouts[slot]);
                return;
            }
            if (e.player >= kMaxContestants) {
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
void tallyCarry(ecs::World& w, ecs::World& arena) {
    if (!isRace(getContestClock(arena).contest) || !isContestLive(getContestClock(arena))) {
        return;
    }
    // Driving part types on per rig this tick, as a bit per PartType.
    struct ActiveDrive {
        ecs::Entity rig;
        u32 types;
    };
    std::array<ActiveDrive, kMaxContestants> on{};
    arena.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player < kMaxContestants) {
            on[c.player] = ActiveDrive{c.rig, 0u};
        }
    });
    arena.query<RigPart>().each([&](ecs::Entity, const RigPart& p) {
        if (p.isActive == 0 || p.node == kCoreParent) {
            return;
        }
        switch (getPartGeometry(p.type).drive) {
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
            if (!o.rig.isNull() && o.rig == p.owner) {
                o.types |= 1u << static_cast<u32>(p.type);
            }
        }
    });
    forEachSeat(w, [&](MatchPlayer& mp) {
        if (mp.player >= kMaxContestants) {
            return;
        }
        PartTally& t = mp.tally;
        const ActiveDrive& o = on[mp.player];
        const physics::Pose* pose =
            o.rig.isNull() || !arena.isAlive(o.rig) ? nullptr : arena.get<physics::Pose>(o.rig);
        if (pose == nullptr) {
            t.lastRig = ecs::Entity{};
            return;
        }
        const f32 step = pose->position.x - t.lastX;
        const bool isSame = t.lastRig == o.rig;
        t.lastRig = o.rig;
        t.lastX = pose->position.x;
        if (!isSame || step <= 0.0f || step > kNoteMaxCarryStep) {
            return;
        }
        u32 types = o.types;
        if ((types & (1u << static_cast<u32>(PartType::Wheel))) != 0) {
            types &= ~(1u << static_cast<u32>(
                           PartType::Arm)); // rolling: an arm swinging along is a weapon, not a leg
        }
        if (types == 0) {
            t.carried[kCoreSlot] += step;
            return;
        }
        for (u32 type = 0; type < kPartTypeCount; ++type) {
            if ((types & (1u << type)) != 0) {
                t.carried[type] += step;
            }
        }
    });
}

// Every event of this tick, in the order it happened.
const std::vector<GameEvent>& getGameEvents(ecs::World& arena) {
    return ecs::getSingleton<GameEvents>(arena).events;
}

// Ticks the arena has recorded so far; the last of them is the one that just ran.
u32 getRecordedTicks(ecs::World& arena) {
    return static_cast<u32>(ecs::getSingleton<InputLog>(arena).ticks.size());
}

// The big moments, for the highlight replay.
void readMoments(ecs::World& w, ecs::World& arena) {
    const u32 recorded = getRecordedTicks(arena);
    if (recorded == 0) {
        return;
    }
    HighlightReel& reel = ecs::getSingleton<HighlightReel>(w);
    const u8 people = getPeopleMask(w);
    for (const GameEvent& e : getGameEvents(arena)) {
        recordHighlightMoment(reel, e, recorded - 1u, people);
    }
}

// Everything, for the sound and the hit feel.
void readSounds(ecs::World& w, ecs::World& arena) {
    SoundFeed& sounds = ecs::getSingleton<SoundFeed>(w);
    for (const GameEvent& e : getGameEvents(arena)) {
        ++sounds.serial;
        sounds.items[sounds.serial % sounds.items.size()] = SoundEvent{e, sounds.serial};
    }
}

// Hits, knockouts and parts, for the design note.
void readPartTallies(ecs::World& w, ecs::World& arena) {
    const u32 recorded = getRecordedTicks(arena);
    if (recorded == 0 || !isContestLive(getContestClock(arena))) {
        return;
    }
    for (const GameEvent& e : getGameEvents(arena)) {
        tallyGameEvent(w, e, recorded - 1u);
    }
}

// Parts lost and ghost drops, for the awards.
void readAwardCounts(ecs::World& w, ecs::World& arena) {
    if (!isContestLive(getContestClock(arena))) {
        return;
    }
    for (const GameEvent& e : getGameEvents(arena)) {
        if (e.type != GameEventType::Break && e.type != GameEventType::GhostDrop) {
            continue;
        }
        if (MatchPlayer* mp = findPlayer(w, e.player)) {
            u16& count = e.type == GameEventType::Break ? mp->breaks : mp->ghostDrops;
            ++count;
        }
    }
}

// Whether the match says it out loud. A plain fall only matters where lives count.
bool isAnnounced(const GameEvent& e, ContestType contest) {
    switch (e.type) {
    case GameEventType::Finish:
    case GameEventType::Eliminated:
    case GameEventType::Goal:
    case GameEventType::OwnGoal:
        return true;
    case GameEventType::Fall:
        return contest == ContestType::Ring || contest == ContestType::Sumo || e.other != kNoPlayer;
    default:
        return false;
    }
}

void readAnnouncements(ecs::World& w, ecs::World& arena) {
    MatchFeed& feed = ecs::getSingleton<MatchFeed>(w);
    const ContestType contest = getContestClock(arena).contest;
    for (const GameEvent& e : getGameEvents(arena)) {
        if (isAnnounced(e, contest)) {
            ++feed.serial;
            feed.items[feed.serial % feed.items.size()] =
                Announcement{e.type, e.player, e.other, feed.serial, e.part == kTrapFall ? u8{1} : u8{0}};
        }
    }
}

// Hard hits and broken parts, for the view's impact stars.
void readImpacts(ecs::World& w, ecs::World& arena) {
    EffectFeed& fx = ecs::getSingleton<EffectFeed>(w);
    for (const GameEvent& e : getGameEvents(arena)) {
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
constexpr std::array<ArenaReader, 7> kArenaReaders{&readMoments,     &readSounds,        &readPartTallies,
                                                   &readAwardCounts, &readAnnouncements, &readImpacts,
                                                   &tallyCarry};

} // namespace

void readArenaEvents(ecs::World& match, ecs::World& arena) {
    for (const ArenaReader read : kArenaReaders) {
        read(match, arena);
    }
}

} // namespace nuts_bolts::game
