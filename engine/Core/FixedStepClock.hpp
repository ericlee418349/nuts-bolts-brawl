#pragma once

#include "Core/Types.hpp"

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
    int Advance(f64 frameSeconds);

    // Interpolation factor between the last and next step, in [0, 1).
    f64 Alpha() const { return _accumulator / _tickSeconds; }
    // Total number of steps emitted so far.
    u64 TickCount() const { return _tickCount; }
    f64 TickSeconds() const { return _tickSeconds; }

private:
    f64 _tickSeconds;
    int _maxSteps;
    f64 _accumulator = 0.0;
    u64 _tickCount = 0;
};

} // namespace nuts_bolts
