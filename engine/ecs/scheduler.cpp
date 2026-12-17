#include "ecs/scheduler.hpp"

#include <chrono>
#include <cstddef>

#include "core/assert.hpp"
#include "core/vector_growth.hpp"
#include "ecs/world.hpp"

namespace nuts_bolts::ecs {

namespace {
constexpr f64 kEmaAlpha = 0.1;
}

void Scheduler::addAt(u8 phase, u8 phaseCount, const char* name, SystemFn fn) {
    NUTS_BOLTS_ASSERT(phase < phaseCount, "invalid phase");
    NUTS_BOLTS_ASSERT(name != nullptr, "system name must not be null");
    NUTS_BOLTS_ASSERT(fn != nullptr, "system function must not be null");

    // Insert after the last system whose phase is <= phase: ascending by phase, stable.
    size_t pos = stats_.size();
    while (pos > 0 && stats_[pos - 1].phase > phase) {
        --pos;
    }
    reserveOneMore(systems_);
    reserveOneMore(stats_);
    const auto idx = static_cast<std::ptrdiff_t>(pos);
    systems_.insert(systems_.begin() + idx, SystemEntry{fn, false});
    stats_.insert(stats_.begin() + idx, SystemStat{name, phase, 0.0, 0.0});
}

void Scheduler::tick(World& w, const TickContext& ctx) {
    using Clock = std::chrono::steady_clock;
    // One clock read per system: each system's end is the next one's start.
    auto t0 = Clock::now();
    for (size_t i = 0; i < systems_.size(); ++i) {
        systems_[i].fn(w, ctx);
        const auto t1 = Clock::now();
        const f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
        t0 = t1;
        SystemStat& st = stats_[i];
        // The first sample seeds the average.
        st.avgMs = systems_[i].hasSample ? st.avgMs + kEmaAlpha * (ms - st.avgMs) : ms;
        systems_[i].hasSample = true;
        st.lastMs = ms;
    }
    w.commands().flush(w);
}

} // namespace nuts_bolts::ecs
