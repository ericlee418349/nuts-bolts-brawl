#include "event/rules/race.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/game_events.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;

} // namespace

SpawnPoint getRaceRespawnPoint(ecs::World& w, const Contestant& c) {
    const RaceCourse course = getRaceCourse(getContestClock(w).contest);
    const Vec2 cp = course.checkpoints[std::min<u32>(c.checkpoint, course.checkpointCount - 1u)];
    return SpawnPoint{cp.x + (static_cast<f32>(c.startSlotIndex) - 1.5f) * 0.9f, cp.y};
}

void tickRace(ecs::World& w, const ecs::TickContext&) {
    ContestClock& clock = getContestClock(w);
    if (!isContestLive(clock)) {
        return;
    }
    const RaceCourse course = getRaceCourse(clock.contest);
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        const Pose* pose = w.isAlive(c.rig) ? w.get<Pose>(c.rig) : nullptr;
        if (pose == nullptr) {
            return;
        }
        const Vec2 p = pose->position;
        c.progress = std::max(c.progress, p.x);
        for (u32 i = c.checkpoint + 1u; i < course.checkpointCount; ++i) {
            if (p.x >= course.checkpoints[i].x - 2.0f && p.y > course.checkpoints[i].y - 1.0f) {
                c.checkpoint = static_cast<u8>(i);
            }
        }
        if (c.isFinished == 0 && p.x >= course.finishX) {
            c.isFinished = 1;
            c.finishTime = clock.time;
            c.finishPlace = ++clock.finishCount;
            if (clock.firstFinishTime < 0.0f) {
                clock.firstFinishTime = clock.time;
            }
            pushGameEvent(w, GameEvent{GameEventType::Finish, c.player, p, c.finishPlace});
        }
    });
}

bool isRaceOver(ecs::World& w) {
    bool isEveryoneFinished = true;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        isEveryoneFinished = isEveryoneFinished && c.isFinished != 0;
    });
    return isEveryoneFinished;
}

bool isAheadInRace(const Contestant& a, const Contestant& b) {
    if (a.isFinished != b.isFinished) {
        return a.isFinished != 0;
    }
    if (a.isFinished != 0) {
        return a.finishTime < b.finishTime;
    }
    return a.progress > b.progress;
}

void describeRace(const RaceCourse& course, const Contestant& c, char* out, std::size_t size) {
    if (c.isFinished != 0) {
        std::snprintf(out, size, "FINISHED #%u", static_cast<unsigned>(c.finishPlace));
        return;
    }
    const f32 start = course.checkpoints[0].x;
    const f32 pct = std::clamp((c.progress - start) / (course.finishX - start), 0.0f, 1.0f);
    std::snprintf(out, size, "%3.0f%%", static_cast<double>(pct * 100.0f));
}

} // namespace nuts_bolts::game
