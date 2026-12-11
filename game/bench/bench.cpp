#include "bench/bench.hpp"

#include <algorithm>

#include "ecs/singleton.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "sandbox/sandbox_level.hpp"

namespace prosthetic::game {

namespace {

constexpr i8 kStickThreshold = 64;
constexpr f32 kMessageSeconds = 1.5f;

i32 stickDir(i8 v) {
    return v >= kStickThreshold ? 1 : (v <= -kStickThreshold ? -1 : 0);
}

// -1 / +1 when the axis was just pushed that way, else 0.
i32 stickPress(i8 now, i8 last) {
    const i32 d = stickDir(now);
    return d != stickDir(last) ? d : 0;
}

void say(BenchPlayer& bp, BenchMessage m) {
    bp.message = m;
    bp.messageTime = kMessageSeconds;
}

// Keeps an edit only if the design still fits the budget.
bool commit(BenchPlayer& bp, const Blueprint& edited, const Tuning& t, BenchMessage ok) {
    if (totalCost(edited, t) - couponDiscount(edited, t, bp.coupon) > bp.budget + 1e-4f) {
        say(bp, BenchMessage::OverBudget);
        return false;
    }
    bp.design = edited;
    bp.dirty = 1;
    say(bp, ok);
    return true;
}

void respawnRig(BenchPlayer& bp, BenchSandbox& sb) {
    ecs::World& w = sb.arena->world;
    if (w.alive(sb.rig)) {
        destroyAssembly(w, sb.rig);
    }
    // Loose debris from the previous rig would only clutter the bench.
    std::vector<ecs::Entity>& clusters = sb.scratch;
    clusters.clear();
    w.query<DebrisCluster>().each([&](ecs::Entity e, const DebrisCluster&) { clusters.push_back(e); });
    for (const ecs::Entity e : clusters) {
        destroyAssembly(w, e);
    }
    sb.rig = spawnRig(w, bp.design, bp.player, kSandboxSpawn, kSandboxGroundY);
    bp.dirty = 0;
}

} // namespace

const char* benchMessageText(BenchMessage m) {
    switch (m) {
    case BenchMessage::Placed:
        return "PLACED";
    case BenchMessage::Removed:
        return "REMOVED";
    case BenchMessage::Rebound:
        return "KEY CHANGED";
    case BenchMessage::Replaced:
        return "REPLACED";
    case BenchMessage::OverBudget:
        return "OVER BUDGET";
    case BenchMessage::Full:
        return "NO ROOM";
    case BenchMessage::Driving:
        return "TEST DRIVE";
    case BenchMessage::Editing:
        return "EDITING";
    default:
        return "";
    }
}

void applyBenchInput(BenchPlayer& bp, InputFrame now, const Tuning& t) {
    const InputFrame last = bp.last;
    bp.last = now;
    if (stickPress(now.moveY, last.moveY) < 0) {
        bp.mode = bp.mode == BenchMode::Edit ? BenchMode::Drive : BenchMode::Edit;
        say(bp, bp.mode == BenchMode::Drive ? BenchMessage::Driving : BenchMessage::Editing);
        return;
    }
    if (bp.mode != BenchMode::Edit) {
        return;
    }

    const SlotList slots = listSlots(bp.design);
    if (slots.count == 0) {
        return;
    }
    const i32 move = stickPress(now.moveX, last.moveX);
    if (move != 0) {
        const i32 n = static_cast<i32>(slots.count);
        bp.cursor = static_cast<u8>((static_cast<i32>(bp.cursor) + move + n) % n);
    }
    if (bp.cursor >= slots.count) {
        bp.cursor = static_cast<u8>(slots.count - 1);
    }
    if (stickPress(now.moveY, last.moveY) > 0) {
        bp.preview = static_cast<PartType>((static_cast<u32>(bp.preview) + 1) % kPartTypeCount);
    }

    const Slot slot = slots.slots[bp.cursor];
    const i32 child = childAt(bp.design, slot.parent, slot.socket);
    for (u32 k = 0; k < static_cast<u32>(kActionButtonCount); ++k) {
        if (!pressed(now, last, actionButton(static_cast<int>(k)))) {
            continue;
        }
        Blueprint edited = bp.design;
        if (child == kNoNode) {
            i32 index = kNoNode;
            if (addPart(edited, slot.parent, slot.socket, bp.preview, &index) != EditResult::Ok ||
                edited.count > static_cast<u32>(t.maxParts)) {
                say(bp, BenchMessage::Full);
                return;
            }
            if (isActuated(bp.preview)) {
                edited.nodes[static_cast<u32>(index)].bind[k] = 1;
            }
            commit(bp, edited, t, BenchMessage::Placed);
        } else {
            cycleBinding(edited.nodes[static_cast<u32>(child)], k);
            commit(bp, edited, t, BenchMessage::Rebound);
        }
        return; // one edit per frame
    }
    if (child == kNoNode) {
        return;
    }
    if (pressed(now, last, kButtonPick)) {
        Blueprint edited = bp.design;
        removeSubtree(edited, child, nullptr, nullptr);
        commit(bp, edited, t, BenchMessage::Removed);
    } else if (pressed(now, last, kButtonJump) &&
               bp.design.nodes[static_cast<u32>(child)].type != bp.preview) {
        Blueprint edited = bp.design;
        replacePart(edited, child, bp.preview, nullptr, nullptr, &t);
        commit(bp, edited, t, BenchMessage::Replaced);
    }
}

u32 suggestKey(const Blueprint& bp, PartType type) {
    if (type == PartType::Wheel) {
        return 0;
    }
    for (u32 k = 1; k < static_cast<u32>(kActionButtonCount); ++k) {
        bool used = false;
        for (u32 i = 0; i < bp.count; ++i) {
            used = used || bp.nodes[i].bind[k] != 0;
        }
        if (!used) {
            return k;
        }
    }
    return 1;
}

void applyBenchCommand(BenchPlayer& bp, BenchCommand command, const Tuning& t) {
    if (command.kind == BenchCommandKind::ToggleDrive) {
        bp.mode = bp.mode == BenchMode::Edit ? BenchMode::Drive : BenchMode::Edit;
        say(bp, bp.mode == BenchMode::Drive ? BenchMessage::Driving : BenchMessage::Editing);
        return;
    }
    if (bp.mode != BenchMode::Edit) {
        return; // the test drive shows no edit controls: nothing to click
    }
    const SlotList slots = listSlots(bp.design);
    if (slots.count == 0) {
        return;
    }
    switch (command.kind) {
    case BenchCommandKind::SelectSocket:
        if (command.arg < slots.count) {
            bp.cursor = command.arg;
        }
        return;
    case BenchCommandKind::ChoosePart: {
        if (command.arg >= kPartTypeCount) {
            return;
        }
        bp.preview = static_cast<PartType>(command.arg);
        const Slot slot = slots.slots[std::min<u32>(bp.cursor, slots.count - 1)];
        const i32 child = childAt(bp.design, slot.parent, slot.socket);
        Blueprint edited = bp.design;
        if (child != kNoNode) {
            if (bp.design.nodes[static_cast<u32>(child)].type != bp.preview) {
                replacePart(edited, child, bp.preview, nullptr, nullptr, &t);
                commit(bp, edited, t, BenchMessage::Replaced);
            }
            return;
        }
        i32 index = kNoNode;
        if (addPart(edited, slot.parent, slot.socket, bp.preview, &index) != EditResult::Ok ||
            edited.count > static_cast<u32>(t.maxParts)) {
            say(bp, BenchMessage::Full);
            return;
        }
        if (isActuated(bp.preview)) {
            edited.nodes[static_cast<u32>(index)].bind[suggestKey(bp.design, bp.preview)] = 1;
        }
        commit(bp, edited, t, BenchMessage::Placed);
        return;
    }
    case BenchCommandKind::CycleKey: {
        const Slot slot = slots.slots[std::min<u32>(bp.cursor, slots.count - 1)];
        const i32 child = childAt(bp.design, slot.parent, slot.socket);
        if (child == kNoNode || command.arg >= static_cast<u32>(kActionButtonCount)) {
            return;
        }
        Blueprint edited = bp.design;
        cycleBinding(edited.nodes[static_cast<u32>(child)], command.arg);
        commit(bp, edited, t, BenchMessage::Rebound);
        return;
    }
    case BenchCommandKind::Remove: {
        if (command.arg >= slots.count) {
            return;
        }
        const Slot slot = slots.slots[command.arg];
        const i32 child = childAt(bp.design, slot.parent, slot.socket);
        if (child == kNoNode) {
            return;
        }
        Blueprint edited = bp.design;
        removeSubtree(edited, child, nullptr, nullptr);
        if (commit(bp, edited, t, BenchMessage::Removed)) {
            bp.cursor = 0; // the sockets after it moved or went with it
        }
        return;
    }
    case BenchCommandKind::ToggleDrive:
        return;
    }
}

void benchEditSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = ecs::singleton<BenchSettings>(w).tuning;
    w.query<BenchPlayer>().each([&](ecs::Entity, BenchPlayer& bp) {
        applyBenchInput(bp, ctx.input(bp.player), t);
        bp.messageTime = bp.messageTime > ctx.dt ? bp.messageTime - ctx.dt : 0.0f;
    });
}

void benchSimulateSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<BenchPlayer, BenchSandbox>().each([&](ecs::Entity, BenchPlayer& bp, BenchSandbox& sb) {
        ecs::World& sim = sb.arena->world;
        const Rig* rig = sim.alive(sb.rig) ? sim.get<Rig>(sb.rig) : nullptr;
        if (bp.dirty != 0 || rig == nullptr || rig->needsRespawn != 0) {
            respawnRig(bp, sb);
        }
        std::array<InputFrame, 4> frames{};
        if (bp.mode == BenchMode::Drive && bp.player < frames.size()) {
            frames[bp.player] = ctx.input(bp.player);
        }
        sb.arena->step(frames);
    });
}

BuildBench::BuildBench(const Tuning& tuning, u32 players) {
    world.registerComponent<BenchPlayer>("BenchPlayer");
    world.registerComponent<BenchSandbox>("BenchSandbox");
    world.registerComponent<BenchSettings>("BenchSettings");
    world.spawnWith(BenchSettings{tuning});
    const u32 count = players < players_.size() ? players : static_cast<u32>(players_.size());
    for (u32 p = 0; p < count; ++p) {
        BenchSandbox sb{std::make_unique<Arena>(tuning, ArenaOptions{tuning.gravity}), ecs::Entity{}, {}};
        sb.scratch.reserve(kMaxParts);
        buildSandboxLevel(*sb.arena);
        BenchPlayer bp{};
        bp.budget = tuning.budget.initial;
        bp.player = static_cast<u8>(p);
        bp.preview = PartType::Wheel;
        bp.mode = BenchMode::Edit;
        bp.dirty = 1;
        players_[p] = world.spawnWith(std::move(bp), std::move(sb));
    }
    scheduler.add(BenchPhase::Edit, "benchEdit", &benchEditSystem);
    scheduler.add(BenchPhase::Simulate, "benchSimulate", &benchSimulateSystem);
}

void BuildBench::step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / ecs::singleton<BenchSettings>(world).tuning.physics.tickHz;
    scheduler.tick(world, ecs::TickContext{tick++, dt, inputs});
}

void BuildBench::command(u32 p, BenchCommand c) {
    if (BenchPlayer* bp = world.get<BenchPlayer>(playerEntity(p))) {
        applyBenchCommand(*bp, c, ecs::singleton<BenchSettings>(world).tuning);
    }
}

ecs::Entity BuildBench::playerEntity(u32 p) const {
    return p < players_.size() ? players_[p] : ecs::Entity{};
}

void BuildBench::setDesign(u32 p, const Blueprint& design, BenchMode mode) {
    if (BenchPlayer* bp = world.get<BenchPlayer>(playerEntity(p))) {
        bp->design = design;
        bp->mode = mode;
        bp->dirty = 1;
        bp->cursor = 0;
    }
}

} // namespace prosthetic::game
