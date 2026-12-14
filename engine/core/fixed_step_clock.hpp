#pragma once

#include "core/types.hpp"

namespace nuts_bolts {

// Converts variable frame times into a whole number of fixed simulation steps.
// Pure arithmetic on f64 inputs; it never reads a real clock, so it is deterministic.
class FixedStepClock {
public:
    explicit FixedStepClock(f64 tickSeconds = 1.0 / 60.0, int maxStepsPerFrame = 5);

    // Adds frameSeconds (negative values are clamped to 0; non-finite values assert and,
    // with asserts disabled, are treated as 0) and returns how many steps to run
    // this frame, at most maxStepsPerFrame. When the cap is hit, whole ticks beyond it are
    // dropped (not caught up later) and only the fractional remainder is kept.
    int advance(f64 frameSeconds);

    // Interpolation factor between the last and next step, in [0, 1).
    f64 alpha() const { return accumulator_ / tickSeconds_; }
    // Total number of steps emitted so far.
    u64 tickCount() const { return tickCount_; }
    f64 tickSeconds() const { return tickSeconds_; }

private:
    f64 tickSeconds_;
    int maxSteps_;
    f64 accumulator_ = 0.0;
    u64 tickCount_ = 0;
};

} // namespace nuts_bolts
