#include "Match/ArenaEventReaders.hpp"

#include <array>
#include <optional>
#include <variant>

#include "Arena/GameEvents.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Core/Overloaded.hpp"
#include "Ecs/EventWorld.hpp"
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

void Bump(u8& n) {
    n = n < 255u ? static_cast<u8>(n + 1u) : n;
}

// gap: ticks without a hit on the same rival before the next one counts.
void TallyHit(PartTally& t, const RigHitEvent& e, u32 tick, u32 gap) {
    const std::optional<u8> slot = GetTallySlot(e.weapon);
    if (!slot || e.player >= MAX_CONTESTANTS) {
        return;
    }
    u32& last = t.lastHitTicks[e.player];
    if (last == 0 || tick + 1u - last > gap) {
        Bump(t.hits[*slot]);
    }
    last = tick + 1u;
}

void TallyKnockout(PartTally& t, const HitWeapon& weapon) {
    if (const std::optional<u8> slot = GetTallySlot(weapon)) {
        Bump(t.knockouts[*slot]);
    }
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
    ecs::ForEachEvent<HighlightEvent>(
        arena, [&](const auto& e) { RecordHighlightMoment(reel, e, recorded - 1u, people); });
}

// Everything, for the sound and the hit feel.
void ReadSounds(ecs::World& w, ecs::World& arena) {
    FeedSounds(ecs::GetSingleton<SoundFeed>(w), arena);
}

// Hits, knockouts and parts, for the design note.
void ReadPartTallies(ecs::World& w, ecs::World& arena) {
    const u32 recorded = GetRecordedTicks(arena);
    if (recorded == 0 || !IsContestLive(GetContestClock(arena))) {
        return;
    }
    const u32 gap = static_cast<u32>(NOTE_HIT_GAP * GetMatchTuning(w).physics.tickHz);
    const auto updateTally = [&](u8 seat, const auto& update) {
        if (MatchPlayer* mp = FindPlayer(w, seat)) {
            update(mp->tally);
        }
    };
    ecs::ForEachEvent<AttachEvent, BreakEvent, RigHitEvent, FallEvent>(
        arena,
        Overloaded{[&](const AttachEvent& e) { updateTally(e.player, [](PartTally& t) { Bump(t.picks); }); },
                   [&](const BreakEvent& e) { updateTally(e.player, [](PartTally& t) { Bump(t.breaks); }); },
                   [&](const RigHitEvent& e) {
                       updateTally(e.attacker, [&](PartTally& t) { TallyHit(t, e, recorded - 1u, gap); });
                   },
                   [&](const FallEvent& e) {
                       if (e.knockout) {
                           updateTally(e.knockout->by,
                                       [&](PartTally& t) { TallyKnockout(t, e.knockout->weapon); });
                       }
                   }});
}

// Parts lost and ghost drops, for the awards.
void ReadAwardCounts(ecs::World& w, ecs::World& arena) {
    if (!IsContestLive(GetContestClock(arena))) {
        return;
    }
    ecs::ForEachEvent<BreakEvent>(arena, [&](const BreakEvent& e) {
        if (MatchPlayer* mp = FindPlayer(w, e.player)) {
            ++mp->breaks;
        }
    });
    ecs::ForEachEvent<GhostDropEvent>(arena, [&](const GhostDropEvent& e) {
        if (MatchPlayer* mp = FindPlayer(w, e.player)) {
            ++mp->ghostDrops;
        }
    });
}

// Whether the match says it out loud. A plain fall only matters where lives count.
bool IsAnnounced(const AnnouncedEvent& event, ContestType contest) {
    const FallEvent* fall = std::get_if<FallEvent>(&event);
    return fall == nullptr || fall->knockout || contest == ContestType::Ring || contest == ContestType::Sumo;
}

void ReadAnnouncements(ecs::World& w, ecs::World& arena) {
    MatchFeed& feed = ecs::GetSingleton<MatchFeed>(w);
    const ContestType contest = GetContestClock(arena).contest;
    ecs::ForEachEvent<AnnouncedEvent>(arena, [&](const AnnouncedEvent& e) {
        if (IsAnnounced(e, contest)) {
            ++feed.serial;
            feed.items[feed.serial % feed.items.size()] = Announcement{e, feed.serial};
        }
    });
}

// Hard hits and broken parts, for the view's impact stars.
void ReadImpacts(ecs::World& w, ecs::World& arena) {
    EffectFeed& fx = ecs::GetSingleton<EffectFeed>(w);
    const auto push = [&](Vec2 at, u8 player, bool isBreak) {
        ++fx.serial;
        fx.items[fx.serial % fx.items.size()] = Impact{at, player, isBreak, fx.serial};
    };
    ecs::ForEachEvent<RigHitEvent, BreakEvent>(
        arena, Overloaded{[&](const RigHitEvent& e) { push(e.position, e.player, false); },
                          [&](const BreakEvent& e) { push(e.position, e.player, true); }});
}

// Each reader writes its own part of the match World and none reads another's, so a new use of
// the contests is a new function and a line here.
using ArenaReader = void (*)(ecs::World& match, ecs::World& arena);
constexpr std::array<ArenaReader, 7> ARENA_READERS{&ReadMoments,     &ReadSounds,        &ReadPartTallies,
                                                   &ReadAwardCounts, &ReadAnnouncements, &ReadImpacts,
                                                   &TallyCarry};

} // namespace

void FeedSounds(SoundFeed& feed, ecs::World& arena) {
    ecs::ForEachEvent<GameEvent>(arena, [&](const auto& e) {
        ++feed.serial;
        feed.items[feed.serial % feed.items.size()] = SoundEvent{e, feed.serial};
    });
}

void ReadArenaEvents(ecs::World& match, ecs::World& arena) {
    for (const ArenaReader read : ARENA_READERS) {
        read(match, arena);
    }
}

} // namespace nuts_bolts::game
