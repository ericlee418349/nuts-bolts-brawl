#include "core/fixed_step_clock.hpp"

#include <cmath>

#include "core/assert.hpp"

namespace nuts_bolts {

FixedStepClock::FixedStepClock(f64 tickSeconds, int maxStepsPerFrame)
    : _tickSeconds(tickSeconds), _maxSteps(maxStepsPerFrame) {
    NUTS_BOLTS_ASSERT(tickSeconds > 0.0, "tickSeconds must be positive");
    NUTS_BOLTS_ASSERT(maxStepsPerFrame >= 1, "maxStepsPerFrame must be at least 1");
}

int FixedStepClock::Advance(f64 frameSeconds) {
    // NaN or infinity would poison the accumulator (and static_cast<int>(NaN) is UB).
    // With asserts disabled such a frame counts as zero time.
    NUTS_BOLTS_ASSERT(std::isfinite(frameSeconds), "FixedStepClock::advance: frame time must be finite");
    if (std::isfinite(frameSeconds) && frameSeconds > 0.0) {
        _accumulator += frameSeconds;
    }
    const f64 whole = std::floor(_accumulator / _tickSeconds);
    int steps;
    if (whole > static_cast<f64>(_maxSteps)) {
        steps = _maxSteps;
        // Drop all whole ticks (including the excess); keep only the fractional remainder.
        _accumulator = std::fmod(_accumulator, _tickSeconds);
    } else {
        steps = static_cast<int>(whole);
        _accumulator -= static_cast<f64>(steps) * _tickSeconds;
    }
    // Guard against rounding leaving a tiny negative remainder.
    if (_accumulator < 0.0) {
        _accumulator = 0.0;
    }
    _tickCount += static_cast<u64>(steps);
    return steps;
}

} // namespace nuts_bolts
