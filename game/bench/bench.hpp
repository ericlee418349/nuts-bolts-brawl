#pragma once

#include <array>
#include <memory>
#include <vector>

#include "blueprint/blueprint.hpp"
#include "core/input_frame.hpp"
#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "sandbox/arena.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// The build bench (spec 1.4): every player edits a design and tries it at once in a private
// sandbox. A flow World: one entity per player with BenchPlayer and BenchSandbox; systems step
// the sandboxes.
//
// The two hands never share a job: the mouse edits (BenchCommands from clicks: pick a socket,
// pick a part for it, set its keys, remove it, reset the test rig) and the keyboard always
// drives the test rig with the same keys as an event. There is no mode to switch.

enum class BenchMessage : u8 {
    None,
    Placed,
    Removed,
    Rebound,
    Replaced,
    OverBudget,
    Full,
    PickSocketFirst,
    Loaded,  // a pasted blueprint code replaced the design
    Copied,  // the design's code went to the clipboard
    BadCode, // the clipboard held no blueprint code
    Count
};

struct BenchPlayer {
    Blueprint design;
    f32 budget;
    f32 messageTime; // seconds left to show message
    u8 player;
    u8 cursor;   // index into listSlots(design) of the chosen socket
    u8 selected; // a socket is chosen (cursor means something)
    PartType preview;
    BenchMessage message;
    u8 dirty;      // design changed or reset asked: rebuild the test rig
    Coupon coupon; // market pick: the first one bought costs less (couponDiscount)
    u8 trayPage;   // the part tray's tab: 0 the common parts, 1 the rest
};

// The part tray's first tab: parts a new player makes sense of at once. The rest wait on the
// second tab, so the first build does not start with eleven choices.
inline constexpr std::array<PartType, 6> kCommonParts{PartType::Wheel,    PartType::Arm,    PartType::Piston,
                                                      PartType::Thruster, PartType::Paddle, PartType::Anchor};
bool isCommonPart(PartType type);

// Which of the three steps the player is on: 1 choose a socket, 2 put a part in it, 3 drive
// the test rig (the chosen socket holds a part).
u32 benchStep(const BenchPlayer& bp);

// The player's private test arena and the rig in it.
struct BenchSandbox {
    std::unique_ptr<Arena> arena;
    ecs::Entity rig;
    std::vector<ecs::Entity> scratch; // reserved; debris to clear on respawn
};

// Singleton: the tuning the bench was opened with.
struct BenchSettings {
    Tuning tuning;
};

enum class BenchPhase : u8 { Edit, Simulate, Count };

// One click on the bench screen.
enum class BenchCommandKind : u8 {
    SelectSocket, // arg: index into listSlots(design)
    ChoosePart,   // arg: PartType; placed in the selected socket (or replacing its part)
    CycleKey,     // arg: action key 0-3 of the selected part: off -> on -> reversed -> off
    Remove,       // arg: socket index; its part and everything on it go (refunded)
    Reset,        // put the test rig back at the start
    ShowTray,     // arg: the part tray's tab, 0 common parts or 1 the rest
    Load,         // design: replaces the whole design (a pasted blueprint code), if it fits the budget
    Note,         // arg: a BenchMessage to show (the clipboard lives outside the bench)
};
struct BenchCommand {
    BenchCommandKind kind;
    u8 arg = 0;
    Blueprint design{}; // Load
};
// Applies one command to a bench player (pure apart from bp; no physics). A part chosen before
// any socket only asks for a socket (BenchMessage::PickSocketFirst).
void applyBenchCommand(BenchPlayer& bp, BenchCommand command, const Tuning& tuning);
// The key a newly placed part is bound to: wheels drive on key 1, anything else takes the
// first of keys 2-4 no part uses yet (key 2 when all are taken).
u32 suggestKey(const Blueprint& bp, PartType type);

// Edit: counts down every player's message.
void benchEditSystem(ecs::World& w, const ecs::TickContext& ctx);
// Simulate: rebuilds changed or fallen test rigs and steps every sandbox one tick, each rig
// driven by its player's frame.
void benchSimulateSystem(ecs::World& w, const ecs::TickContext& ctx);

struct BuildBench {
    ecs::World world;
    ecs::Scheduler scheduler;
    u64 tick = 0;

    BuildBench(const Tuning& tuning, u32 players);
    BuildBench(const BuildBench&) = delete;
    BuildBench& operator=(const BuildBench&) = delete;

    void step(std::span<const InputFrame> inputs);
    // Applies a click on player p's bench at once (between steps).
    void command(u32 p, BenchCommand command);
    // Entity of player p (BenchPlayer + BenchSandbox).
    ecs::Entity playerEntity(u32 p) const;
    void setDesign(u32 p, const Blueprint& bp);

private:
    std::array<ecs::Entity, 4> players_{};
};

} // namespace nuts_bolts::game
