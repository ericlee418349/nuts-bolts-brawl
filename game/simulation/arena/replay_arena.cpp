#include "arena/replay_arena.hpp"

#include <algorithm>
#include <span>
#include <utility>

#include "arena/event_arena.hpp"
#include "arena/simulation_startup.hpp"

namespace nuts_bolts::game {

void attachInputLog(Arena& arena, const ContestSetup& setup, const Tuning& tuning, u32 reserveTicks) {
    InputLog log;
    log.setup = setup;
    log.tuning = tuning;
    log.ticks.reserve(reserveTicks);
    arena.world.spawnWith(std::move(log));
    addRecordSystems(arena.scheduler);
}

std::unique_ptr<Arena> createReplayArena(const InputLog& log) {
    return createContestArena(log.tuning, log.setup);
}

u64 replayTick(Arena& arena, const InputLog& log, u32 i) {
    if (i == log.playStart) {
        startContest(arena);
    }
    const u32 players = std::min(log.setup.playerCount, kMaxContestants);
    arena.step(std::span<const InputFrame>(log.ticks[i].frames.data(), players));
    return arena.computeStateHash();
}

ReplayCheck verifyInputLog(const InputLog& log) {
    ReplayCheck check;
    const std::unique_ptr<Arena> arena = createReplayArena(log);
    for (u32 i = 0; i < log.ticks.size(); ++i) {
        const u64 h = replayTick(*arena, log, i);
        if (h != log.ticks[i].hash && check.firstMismatch == kNoMismatch) {
            check.firstMismatch = i;
        }
        check.finalHash = h;
        ++check.ticks;
    }
    return check;
}

} // namespace nuts_bolts::game
