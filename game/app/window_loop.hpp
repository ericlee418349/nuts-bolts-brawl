#pragma once

#include "app/app_config.hpp"

namespace prosthetic::app {

// Runs the game (or the bench alone). With a screenshot path the run is scripted: a bots-only
// match, the person's match waiting on its first event card (--brief), or the bench with a
// starter rig; one frame is saved to that file and the program exits (returns 1 if saving failed).
int runWindowed(const WindowedOptions& opt);

} // namespace prosthetic::app
