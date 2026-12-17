#pragma once

#include <string>

#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "replay/replay_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

inline constexpr u16 INPUT_LOG_VERSION = 15; // 2: mutator; 3: rules state in the hash; 4: no replay tuning;
                                             // 5: shuffled start slots; 6: sumo edge room, heist crown time;
                                             // 7: thrust top speed; 8: rig timers in the hash;
                                             // 9: shrinking sumo ring; 10: it snaps to minHalf;
                                             // 11: sumo lips slide in before physics;
                                             // 12: heist ends at goalsToWin, tighter sumo shrink;
                                             // 13: bridge ramp, gentler hazards, thrust cap 0.7;
                                             // 14: ghost traps credit falls, faster drops when out;
                                             // 15: sumo sudden death

// Ticks a contest can last with this tuning (countdown, contest, outro) plus a margin: the
// size to reserve so recording never allocates.
u32 GetContestTickBudget(const Tuning& tuning);

// Record: appends this tick's inputs and state hash. Stops (and marks the log truncated)
// when the reserved room runs out rather than allocating mid-contest.
void RecordInputSystem(ecs::World& w, const ecs::TickContext& ctx);

// Binary file: "NBREC", version, setup, tuning (every field in visit order and its hash),
// play start, ticks. Loading checks every length, the blueprints and the tuning hash.
bool SaveInputLog(const char* path, const InputLog& log, std::string& error);
bool LoadInputLog(const char* path, InputLog& log, std::string& error);

} // namespace nuts_bolts::game
