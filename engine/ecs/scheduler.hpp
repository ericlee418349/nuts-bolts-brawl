#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "core/input_frame.hpp"
#include "core/types.hpp"

namespace po::ecs {

class World;

enum class Phase : u8 { Input, PreSim, Physics, PostSim, Rules, Record, Count };

struct TickContext {
    u64 tick;
    f32 dt;
    // This tick's input, one frame per player (spec 2.2: the simulation reads only these).
    // Empty for runs without players, e.g. benchmarks.
    std::span<const InputFrame> inputs;

    // Player p's input, or a neutral frame if there is no such player.
    [[nodiscard]] InputFrame input(u32 player) const {
        return player < inputs.size() ? inputs[player] : InputFrame{};
    }
};

// Plain function pointers: no captures, no type erasure, no allocation.
using SystemFn = void (*)(World&, const TickContext&);

// Wall-clock timing for display only; it must never feed back into the simulation.
struct SystemStat {
    const char* name;
    Phase phase;
    f64 lastMs;
    f64 avgMs;
};

class Scheduler {
public:
    // Systems run by phase ascending, and within a phase in the order they were added.
    // name must outlive the Scheduler (string literals are expected). Allocates.
    void add(Phase phase, const char* name, SystemFn fn);

    // Runs every system in order, then flushes the World's command buffer.
    // Does not allocate.
    void tick(World& w, const TickContext& ctx);

    // Parallel to execution order.
    std::span<const SystemStat> stats() const { return stats_; }

private:
    struct Entry {
        SystemFn fn;
        bool sampled;
    };
    // Kept sorted by phase (stable) so tick() is a plain linear walk.
    std::vector<Entry> systems_;
    std::vector<SystemStat> stats_;
};

} // namespace po::ecs
