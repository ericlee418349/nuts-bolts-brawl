#pragma once

#include <cstddef>
#include <span>
#include <type_traits>
#include <vector>

#include "core/input_frame.hpp"
#include "core/types.hpp"

namespace nuts_bolts::ecs {

class World;

// Phases of the simulation World. Other Worlds (input, view) define their own phase enum;
// any enum class with a u8 underlying type and a trailing Count works with Scheduler::add.
enum class Phase : u8 { Input, PreSim, Physics, PostSim, Rules, Record, Count };

template <class P>
concept PhaseEnum =
    std::is_enum_v<P> && std::is_same_v<std::underlying_type_t<P>, u8> && requires { P::Count; };

struct TickContext {
    u64 tick;
    f32 dt;
    // This tick's input, one frame per player (spec 2.2: the simulation reads only these).
    // Empty for runs without players, e.g. benchmarks.
    std::span<const InputFrame> inputs;

    // Player p's input, or a neutral frame if there is no such player.
    [[nodiscard]] InputFrame GetInput(u32 player) const {
        return player < inputs.size() ? inputs[player] : InputFrame{};
    }
};

// Plain function pointers: no captures, no type erasure, no allocation.
using SystemFn = void (*)(World&, const TickContext&);

// Wall-clock timing for display only; it must never feed back into the simulation.
struct SystemStat {
    const char* name;
    u8 phase; // the phase enum's value; one Scheduler uses one phase enum
    f64 lastMs;
    f64 avgMs;
};

class Scheduler {
public:
    // Systems run by phase ascending, and within a phase in the order they were added.
    // name must outlive the Scheduler (string literals are expected). Allocates.
    template <PhaseEnum P>
    void Add(P phase, const char* name, SystemFn fn) {
        AddAt(static_cast<u8>(phase), static_cast<u8>(P::Count), name, fn);
    }

    // Runs every system in order, then flushes the World's command buffer.
    // Does not allocate.
    void Tick(World& w, const TickContext& ctx);

    // Parallel to execution order.
    std::span<const SystemStat> SystemStats() const { return _stats; }

private:
    void AddAt(u8 phase, u8 phaseCount, const char* name, SystemFn fn);

    struct SystemEntry {
        SystemFn fn;
        bool hasSample;
    };
    // Kept sorted by phase (stable) so Tick() is a plain linear walk.
    std::vector<SystemEntry> _systems;
    std::vector<SystemStat> _stats;
};

} // namespace nuts_bolts::ecs
