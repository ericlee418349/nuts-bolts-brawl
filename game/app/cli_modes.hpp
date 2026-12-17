#pragma once

#include "core/types.hpp"

// The command-line modes without a window. None of them reads data files: they must print the
// same hashes on every machine.
namespace nuts_bolts::app {

// Runs the test-drive sandbox with every player's starter rig and a fixed input script on the
// built-in tuning, and prints the final state hash. Two runs must print the same line.
int RunHeadless(u64 ticks);

// Plays a whole bots-only match on the built-in tuning and prints the scores and state hash.
// With a record directory, also saves every contest's input log there (one .nbrec per contest),
// creating the directory if needed.
int RunHeadlessMatch(u64 seed, const char* recordDir);

// Plays a bots-only match and reports how long the simulation takes: every tick of the
// contests timed (mean, p99, worst) and each arena system's share. Run it on a Release build.
int RunProfileMatch(u64 seed);

// Re-simulates a saved input log and checks every tick's hash against the recording.
int VerifyReplay(const char* path);

// Prints the blueprint code of every built-in design, one "name code" line each.
int PrintBlueprintCodes();

} // namespace nuts_bolts::app
