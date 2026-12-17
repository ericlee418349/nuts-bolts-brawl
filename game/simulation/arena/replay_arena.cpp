#include "arena/replay_arena.hpp"

#include <algorithm>
#include <span>
#include <utility>

#include "arena/event_arena.hpp"
#include "arena/simulation_startup.hpp"

namespace nuts_bolts::game {

void AttachInputLog(Arena& arena, const ContestSetup& setup, const Tuning& tuning, u32 reserveTicks) {
    InputLog log;
    log.setup = setup;
    log.tuning = tuning;
    log.ticks.reserve(reserveTicks);
    arena.world.SpawnWith(std::move(log));
    AddRecordSystems(arena.scheduler);
}

std::unique_ptr<Arena> CreateReplayArena(const InputLog& log) {
    return CreateContestArena(log.tuning, log.setup);
}

u64 ReplayTick(Arena& arena, const InputLog& log, u32 i) {
    if (i == log.playStart) {
        StartContest(arena);
    }
    const u32 players = std::min(log.setup.playerCount, MAX_CONTESTANTS);
    arena.Step(std::span<const InputFrame>(log.ticks[i].frames.data(), players));
    return arena.ComputeStateHash();
}

ReplayCheck VerifyInputLog(const InputLog& log) {
    ReplayCheck check;
    const std::unique_ptr<Arena> arena = CreateReplayArena(log);
    for (u32 i = 0; i < log.ticks.size(); ++i) {
        const u64 h = ReplayTick(*arena, log, i);
        if (h != log.ticks[i].hash && check.firstMismatch == NO_MISMATCH) {
            check.firstMismatch = i;
        }
        check.finalHash = h;
        ++check.ticks;
    }
    return check;
}

} // namespace nuts_bolts::game
