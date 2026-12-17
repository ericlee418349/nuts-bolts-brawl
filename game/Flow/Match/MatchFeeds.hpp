#pragma once

#include <array>
#include <variant>

#include "Arena/GameEvents.hpp"

namespace nuts_bolts::game {

// Moments worth announcing, copied out of the arena's events, which only last a tick, so the view
// sees every one even when a frame runs several ticks.
using AnnouncedEvent = std::variant<FallEvent, EliminatedEvent, FinishEvent, GoalEvent, OwnGoalEvent>;
struct Announcement {
    AnnouncedEvent event;
    u32 serial; // 1, 2, 3, ... in the order they happened
};

struct MatchFeed {
    std::array<Announcement, 16> items{}; // ring buffer indexed by serial
    u32 serial = 0;                       // serial of the newest item
};

// Hard hits and broken parts, where they happened, for the view's impact stars. Copied out of
// the arena's events like MatchFeed; nothing in the match reads it back.
struct Impact {
    Vec2 position; // world position
    u8 player;     // the rig that was hit or lost a part
    bool isBreak;  // a part came off (otherwise just a hard hit)
    u32 serial;
};

struct EffectFeed {
    std::array<Impact, 32> items{}; // ring buffer indexed by serial
    u32 serial = 0;
};

// Every event of the arena, for the sound and the hit feel (game/fx). Copied out like EffectFeed;
// nothing in the match reads it back, so it is not part of any hash.
struct SoundEvent {
    GameEvent event;
    u32 serial;
};

struct SoundFeed {
    std::array<SoundEvent, 64> items{}; // ring buffer indexed by serial
    u32 serial = 0;
};

} // namespace nuts_bolts::game
