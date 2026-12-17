#pragma once

#include "Blueprint/Blueprint.hpp"
#include "Core/Types.hpp"

namespace nuts_bolts::game {

// Ready-made designs (variant % 4): used for scripted runs and as the bots' starting points.
Blueprint CreateStarterBlueprint(u32 variant);

} // namespace nuts_bolts::game
