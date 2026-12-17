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
void tallyEvent(ecs::World& w, const GameEvent& e, u32 tick) {
    auto bump = [](u8& n) { n = n < 255u ? static_cast<u8>(n + 1u) : n; };
    const u32 gap = static_cast<u32>(kNoteHitGap * matchTuning(w).physics.tickHz);
    forSeats(w, [&](MatchPlayer& mp) {
        PartTally& t = mp.tally;
        if (e.type == GameEventType::Attach && e.player == mp.player) {
            bump(t.picks);
        } else if (e.type == GameEventType::Break && e.player == mp.player) {
            bump(t.breaks);
        } else if ((e.type == GameEventType::Hit || e.type == GameEventType::Fall) && e.other == mp.player) {
            const u32 slot = tallySlot(e.part);
            if (slot >= kPartSlots) {
                return;
            }
            if (e.type == GameEventType::Fall) {
                bump(t.kos[slot]);
                return;
            }
            if (e.player >= kMaxContestants) {
                return;
            }
            u32& last = t.lastHit[e.player];
            if (last == 0 || tick + 1u - last > gap) {
                bump(t.hits[slot]);
            }
            last = tick + 1u;
        }
    });
}

// Races: credits each rig's forward progress this tick to the driving parts that were on.
void tallyCarry(ecs::World& w, ecs::World& arena) {
    if (!isRace(eventClock(arena).id) || !eventLive(eventClock(arena))) {
        return;
    }
    // Driving part types on per rig this tick, as a bit per PartType.
    struct On {
        ecs::Entity rig;
        u32 types;
    };
    std::array<On, kMaxContestants> on{};
    arena.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player < kMaxContestants) {
            on[c.player] = On{c.rig, 0u};
        }
    });
    arena.query<RigPart>().each([&](ecs::Entity, const RigPart& p) {
        if (p.active == 0 || p.node == kCoreParent) {
            return;
        }
        switch (partGeometry(p.type).drive) {
        case DriveKind::Spin:
        case DriveKind::Thrust:
        case DriveKind::Buoyant:
        case DriveKind::Piston:
        case DriveKind::Servo:
            break;
        default:
            return; // grabbing, punching or honking does not move you down the bridge
        }
        for (On& o : on) {
            if (!o.rig.isNull() && o.rig == p.owner) {
                o.types |= 1u << static_cast<u32>(p.type);
            }
        }
    });
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.player >= kMaxContestants) {
            return;
        }
        PartTally& t = mp.tally;
        const On& o = on[mp.player];
        const physics::Pose* pose =
            o.rig.isNull() || !arena.alive(o.rig) ? nullptr : arena.get<physics::Pose>(o.rig);
        if (pose == nullptr) {
            t.lastRig = ecs::Entity{};
            return;
        }
        const f32 step = pose->position.x - t.lastX;
        const bool same = t.lastRig == o.rig;
        t.lastRig = o.rig;
        t.lastX = pose->position.x;
        if (!same || step <= 0.0f || step > kNoteMaxCarryStep) {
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
const std::vector<GameEvent>& eventsOf(ecs::World& arena) {
    return ecs::singleton<GameEvents>(arena).events;
}

// Ticks the arena has recorded so far; the last of them is the one that just ran.
u32 recordedTicks(ecs::World& arena) {
    return static_cast<u32>(ecs::singleton<InputLog>(arena).ticks.size());
}

// The big moments, for the highlight replay.
void readMoments(ecs::World& w, ecs::World& arena) {
    const u32 recorded = recordedTicks(arena);
    if (recorded == 0) {
        return;
    }
    HighlightReel& reel = ecs::singleton<HighlightReel>(w);
    const u8 people = peopleMask(w);
    for (const GameEvent& e : eventsOf(arena)) {
        noteMoment(reel, e, recorded - 1u, people);
    }
}

// Everything, for the sound and the hit feel.
void readSounds(ecs::World& w, ecs::World& arena) {
    SoundFeed& sounds = ecs::singleton<SoundFeed>(w);
    for (const GameEvent& e : eventsOf(arena)) {
        ++sounds.serial;
        sounds.items[sounds.serial % sounds.items.size()] = SoundEvent{e, sounds.serial};
    }
}

// Hits, knockouts and parts, for the design note.
void readPartTallies(ecs::World& w, ecs::World& arena) {
    const u32 recorded = recordedTicks(arena);
    if (recorded == 0 || !eventLive(eventClock(arena))) {
        return;
    }
    for (const GameEvent& e : eventsOf(arena)) {
        tallyEvent(w, e, recorded - 1u);
    }
}

// Parts lost and ghost drops, for the awards.
void readAwardCounts(ecs::World& w, ecs::World& arena) {
    if (!eventLive(eventClock(arena))) {
        return;
    }
    for (const GameEvent& e : eventsOf(arena)) {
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
bool announced(const GameEvent& e, EventId event) {
    switch (e.type) {
    case GameEventType::Finish:
    case GameEventType::Eliminated:
    case GameEventType::Goal:
    case GameEventType::OwnGoal:
        return true;
    case GameEventType::Fall:
        return event == EventId::Ring || event == EventId::Sumo || e.other != kNoPlayer;
    default:
        return false;
    }
}

void readAnnouncements(ecs::World& w, ecs::World& arena) {
    MatchFeed& feed = ecs::singleton<MatchFeed>(w);
    const EventId id = eventClock(arena).id;
    for (const GameEvent& e : eventsOf(arena)) {
        if (announced(e, id)) {
            ++feed.serial;
            feed.items[feed.serial % feed.items.size()] =
                Announcement{e.type, e.player, e.other, feed.serial, e.part == kTrapFall ? u8{1} : u8{0}};
        }
    }
}

// Hard hits and broken parts, for the view's impact stars.
void readImpacts(ecs::World& w, ecs::World& arena) {
    EffectFeed& fx = ecs::singleton<EffectFeed>(w);
    for (const GameEvent& e : eventsOf(arena)) {
        if (e.type == GameEventType::Hit || e.type == GameEventType::Break) {
            ++fx.serial;
            fx.items[fx.serial % fx.items.size()] =
                Impact{e.position, e.player, e.type == GameEventType::Break, fx.serial};
        }
    }
}

// Each reader writes its own part of the match World and none reads another's, so a new use of
// the events is a new function and a line here.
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
