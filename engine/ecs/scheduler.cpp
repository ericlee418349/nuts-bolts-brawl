#include "ecs/scheduler.hpp"

#include <chrono>
#include <cstddef>

#include "core/assert.hpp"
#include "core/vector_growth.hpp"
#include "ecs/world.hpp"

namespace nuts_bolts::ecs {

namespace {
constexpr f64 EMA_ALPHA = 0.1;
}

void Scheduler::AddAt(u8 phase, u8 phaseCount, const char* name, SystemFn fn) {
    NUTS_BOLTS_ASSERT(phase < phaseCount, "invalid phase");
    NUTS_BOLTS_ASSERT(name != nullptr, "system name must not be null");
    NUTS_BOLTS_ASSERT(fn != nullptr, "system function must not be null");

    // Insert after the last system whose phase is <= phase: ascending by phase, stable.
    size_t pos = _stats.size();
    while (pos > 0 && _stats[pos - 1].phase > phase) {
        --pos;
    }
    ReserveOneMore(_systems);
    ReserveOneMore(_stats);
    const auto idx = static_cast<std::ptrdiff_t>(pos);
    _systems.insert(_systems.begin() + idx, SystemEntry{fn, false});
    _stats.insert(_stats.begin() + idx, SystemStat{name, phase, 0.0, 0.0});
}

void Scheduler::Tick(World& w, const TickContext& ctx) {
    using Clock = std::chrono::steady_clock;
    // One clock read per system: each system's end is the next one's start.
    auto t0 = Clock::now();
    for (size_t i = 0; i < _systems.size(); ++i) {
        _systems[i].fn(w, ctx);
        const auto t1 = Clock::now();
        const f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
        t0 = t1;
        SystemStat& st = _stats[i];
        // The first sample seeds the average.
        st.avgMs = _systems[i].hasSample ? st.avgMs + EMA_ALPHA * (ms - st.avgMs) : ms;
        _systems[i].hasSample = true;
        st.lastMs = ms;
    }
    w.Commands().Flush(w);
}

} // namespace nuts_bolts::ecs
