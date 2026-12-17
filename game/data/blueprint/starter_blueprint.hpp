#pragma once

#include "blueprint/blueprint.hpp"
#include "core/types.hpp"

namespace nuts_bolts::game {

// Ready-made designs (variant % 4): used for scripted runs and as the bots' starting points.
Blueprint createStarterBlueprint(u32 variant);

} // namespace nuts_bolts::game
