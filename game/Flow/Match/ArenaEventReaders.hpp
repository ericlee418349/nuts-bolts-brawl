#pragma once

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

struct SoundFeed;

// Play, after the arena's tick: every reader of the arena's events takes what it needs from them
// into the match World (feeds, tallies, highlight moments). The arena is only read.
void ReadArenaEvents(ecs::World& match, ecs::World& arena);

// Adds every event of the arena's last tick to a sound feed.
void FeedSounds(SoundFeed& feed, ecs::World& arena);

} // namespace nuts_bolts::game
