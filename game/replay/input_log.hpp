#pragma once

#include <memory>
#include <string>

#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "replay/replay_components.hpp"
#include "sandbox/arena.hpp"

namespace nuts_bolts::game {

inline constexpr u32 kNoMismatch = ~0u;
inline constexpr u16 kInputLogVersion = 15; // 2: mutator; 3: rules state in the hash; 4: no replay tuning;
                                            // 5: shuffled start slots; 6: sumo edge room, heist crown time;
                                            // 7: thrust top speed; 8: rig timers in the hash;
                                            // 9: shrinking sumo ring; 10: it snaps to minHalf;
                                            // 11: sumo lips slide in before physics;
                                            // 12: heist ends at goalsToWin, tighter sumo shrink;
                                            // 13: bridge ramp, gentler hazards, thrust cap 0.7;
                                            // 14: ghost traps credit falls, faster drops when out;
                                            // 15: sumo sudden death

// Ticks an event can last with this tuning (countdown, event, outro) plus a margin: the
// size to reserve so recording never allocates.
u32 eventTickBudget(const Tuning& tuning);

// Makes the arena record its inputs and state hashes (Record phase) into an InputLog
// singleton, reserving room for reserveTicks ticks up front.
void attachInputLog(Arena& arena, const EventSetup& setup, const Tuning& tuning, u32 reserveTicks);

// Record: appends this tick's inputs and state hash. Stops (and marks the log truncated)
// when the reserved room runs out rather than allocating mid-event.
void recordInputSystem(ecs::World& w, const ecs::TickContext& ctx);

// The arena a log was recorded in, before its first tick.
std::unique_ptr<Arena> replayArena(const InputLog& log);
// Runs recorded tick i on arena (starting the event first when i is the play start).
// Returns the state hash after the tick.
u64 replayTick(Arena& arena, const InputLog& log, u32 i);

struct ReplayCheck {
    u32 ticks = 0;
    u32 firstMismatch = kNoMismatch; // first tick whose hash differs from the recording
    u64 finalHash = 0;
};
// Re-simulates the whole log and compares every tick's hash with the recorded one.
ReplayCheck verifyInputLog(const InputLog& log);

// Binary file: "NBREC", version, setup, tuning (every field in visit order and its hash),
// play start, ticks. Loading checks every length, the blueprints and the tuning hash.
bool saveInputLog(const char* path, const InputLog& log, std::string& error);
bool loadInputLog(const char* path, InputLog& log, std::string& error);

} // namespace nuts_bolts::game
