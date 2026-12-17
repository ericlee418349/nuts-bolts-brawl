#pragma once

#include "blueprint/blueprint.hpp"
#include "core/rng.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// Random designs for the batch simulator (spec 3.2). Wild: any legal tree, any bindings, the
// way someone mashing the build screen would make it. Sensible: something a first-timer
// trying to make it move would build: a way to move first, every driven part on a key, no
// key driving more than three parts.
enum class BlueprintStyle : u8 { Wild, Sensible };

// Always valid (validate) and within budget.initial; just the core if nothing fits.
Blueprint createRandomBlueprint(Pcg32& rng, BlueprintStyle style, const Tuning& tuning);

} // namespace nuts_bolts::game
