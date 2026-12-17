#pragma once

#include <array>

#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Moments worth announcing (knockouts, finishes, goals), copied out of the arena's per-tick
// GameEvents so the view sees every one even when a frame runs several ticks.
struct Announcement {
    GameEventType type;
    u8 player;
    u8 other;
    u32 serial;        // 1, 2, 3, ... in the order they happened
    u8 isTrapFall = 0; // a fall a ghost's trap caused
};

struct MatchFeed {
    std::array<Announcement, 16> items{}; // ring buffer indexed by serial
    u32 serial = 0;                       // serial of the newest item
};

// Hard hits and broken parts, where they happened, for the view's impact stars. Copied out of
// the arena's GameEvents like MatchFeed; nothing in the match reads it back.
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

// Every arena GameEvent, for the sound and the hit feel (game/fx). Copied out like EffectFeed;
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
