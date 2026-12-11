#pragma once

#include <memory>
#include <vector>

#include "blueprint/blueprint.hpp"
#include "core/input_frame.hpp"
#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "sandbox/arena.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// The build bench (spec 1.4): every player edits a design and tries it at once in a private
// sandbox. A flow World: one entity per player with BenchPlayer and BenchSandbox; systems turn
// input frames into edits and step the sandboxes.
//
// Two ways to edit, both ending in the same Blueprint edits:
//  * BenchCommands, from the mouse (or a tap) on the bench screen: pick a socket, pick a part
//    for it, toggle its keys, remove it, switch to the test drive.
//  * The InputFrame (a gamepad, or the keyboard without the mouse):
//      left / right   move the cursor between sockets (depth-first through the design)
//      up             next part type for the empty socket
//      action k       empty socket: place the part bound to k;  part: cycle its binding on k
//      jump           replace the part under the cursor with the chosen type
//      pick           remove the part under the cursor and everything on it (refunded)
//      down           switch between editing and driving the test rig

enum class BenchMode : u8 { Edit, Drive };

enum class BenchMessage : u8 { None, Placed, Removed, Rebound, Replaced, OverBudget, Full, Driving, Editing };

struct BenchPlayer {
    Blueprint design;
    InputFrame last; // previous frame, for presses
    f32 budget;
    f32 messageTime; // seconds left to show message
    u8 player;
    u8 cursor; // index into listSlots(design)
    PartType preview;
    BenchMode mode;
    BenchMessage message;
    u8 dirty;      // design changed: rebuild the test rig
    Coupon coupon; // market pick: the first one bought costs less (couponDiscount)
};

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

// Applies one frame of edit controls to a bench player (pure apart from bp; no physics).
void applyBenchInput(BenchPlayer& bp, InputFrame now, const Tuning& tuning);

// One click on the bench screen.
enum class BenchCommandKind : u8 {
    SelectSocket, // arg: index into listSlots(design)
    ChoosePart,   // arg: PartType; placed in the selected socket (or replacing its part)
    CycleKey,     // arg: action key 0-3 of the selected part: off -> on -> reversed -> off
    Remove,       // arg: socket index; its part and everything on it go (refunded)
    ToggleDrive,  // switch between editing and driving the test rig
};
struct BenchCommand {
    BenchCommandKind kind;
    u8 arg = 0;
};
// Applies one command to a bench player (pure apart from bp; no physics). Edits are ignored
// while test-driving, like the edit controls.
void applyBenchCommand(BenchPlayer& bp, BenchCommand command, const Tuning& tuning);
// The key a newly placed part is bound to: wheels drive on key 1, anything else takes the
// first of keys 2-4 no part uses yet (key 2 when all are taken).
u32 suggestKey(const Blueprint& bp, PartType type);

// Edit: applyBenchInput for every player.
void benchEditSystem(ecs::World& w, const ecs::TickContext& ctx);
// Simulate: rebuilds changed or fallen test rigs and steps every sandbox one tick; driving
// players' frames reach their rig, editing players' rigs get a neutral frame.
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
    void setDesign(u32 p, const Blueprint& bp, BenchMode mode);

private:
    std::array<ecs::Entity, 4> players_{};
};

const char* benchMessageText(BenchMessage m);

} // namespace prosthetic::game
