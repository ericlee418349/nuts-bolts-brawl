#pragma once

#include "Blueprint/Blueprint.hpp"
#include "Core/Rng.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// Random designs for the batch simulator (spec 3.2). Wild: any legal tree, any bindings, the
// way someone mashing the build screen would make it. Sensible: something a first-timer
// trying to make it move would build: a way to move first, every driven part on a key, no
// key driving more than three parts.
enum class BlueprintStyle : u8 { Wild, Sensible };

// Always valid (IsValidBlueprint) and within budget.initial; just the core if nothing fits.
Blueprint CreateRandomBlueprint(Pcg32& rng, BlueprintStyle style, const Tuning& tuning);

} // namespace nuts_bolts::game
