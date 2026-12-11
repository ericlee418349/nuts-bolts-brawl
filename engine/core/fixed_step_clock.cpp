#include "core/fixed_step_clock.hpp"

#include <cmath>

#include "core/assert.hpp"

namespace prosthetic {

FixedStepClock::FixedStepClock(f64 tickSeconds, int maxStepsPerFrame)
    : tickSeconds_(tickSeconds), maxSteps_(maxStepsPerFrame) {
    PROSTHETIC_ASSERT(tickSeconds > 0.0, "tickSeconds must be positive");
    PROSTHETIC_ASSERT(maxStepsPerFrame >= 1, "maxStepsPerFrame must be at least 1");
}

int FixedStepClock::advance(f64 frameSeconds) {
    // NaN or infinity would poison the accumulator (and static_cast<int>(NaN) is UB).
    // With asserts disabled such a frame counts as zero time.
    PROSTHETIC_ASSERT(std::isfinite(frameSeconds), "FixedStepClock::advance: frame time must be finite");
    if (std::isfinite(frameSeconds) && frameSeconds > 0.0) {
        accumulator_ += frameSeconds;
    }
    const f64 whole = std::floor(accumulator_ / tickSeconds_);
    int steps;
    if (whole > static_cast<f64>(maxSteps_)) {
        steps = maxSteps_;
        // Drop all whole ticks (including the excess); keep only the fractional remainder.
        accumulator_ = std::fmod(accumulator_, tickSeconds_);
    } else {
        steps = static_cast<int>(whole);
        accumulator_ -= static_cast<f64>(steps) * tickSeconds_;
    }
    // Guard against rounding leaving a tiny negative remainder.
    if (accumulator_ < 0.0) {
        accumulator_ = 0.0;
    }
    tickCount_ += static_cast<u64>(steps);
    return steps;
}

} // namespace prosthetic
