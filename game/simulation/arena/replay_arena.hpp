#pragma once

#include <memory>

#include "arena/arena.hpp"
#include "replay/input_log.hpp"

namespace nuts_bolts::game {

// Recording a contest arena and running it again from its input log.

inline constexpr u32 NO_MISMATCH = ~0u;

// Makes the arena record its inputs and state hashes (Record phase) into an InputLog
// singleton, reserving room for reserveTicks ticks up front.
void AttachInputLog(Arena& arena, const ContestSetup& setup, const Tuning& tuning, u32 reserveTicks);

// The arena a log was recorded in, before its first tick.
std::unique_ptr<Arena> CreateReplayArena(const InputLog& log);
// Runs recorded tick i on arena (starting the contest first when i is the play start).
// Returns the state hash after the tick.
u64 ReplayTick(Arena& arena, const InputLog& log, u32 i);

struct ReplayCheck {
    u32 ticks = 0;
    u32 firstMismatch = NO_MISMATCH; // first tick whose hash differs from the recording
    u64 finalHash = 0;
};
// Re-simulates the whole log and compares every tick's hash with the recorded one.
ReplayCheck VerifyInputLog(const InputLog& log);

} // namespace nuts_bolts::game
