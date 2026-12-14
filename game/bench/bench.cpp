#include "bench/bench.hpp"

#include <algorithm>

#include "ecs/singleton.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "sandbox/sandbox_level.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kMessageSeconds = 1.5f;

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

u32 benchStep(const BenchPlayer& bp) {
    const SlotList slots = listSlots(bp.design);
    if (bp.selected == 0 || bp.cursor >= slots.count) {
        return 1;
    }
    const Slot slot = slots.slots[bp.cursor];
    return childAt(bp.design, slot.parent, slot.socket) == kNoNode ? 2 : 3;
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

bool isCommonPart(PartType type) {
    return std::find(kCommonParts.begin(), kCommonParts.end(), type) != kCommonParts.end();
}

void applyBenchCommand(BenchPlayer& bp, BenchCommand command, const Tuning& t) {
    if (command.kind == BenchCommandKind::Reset) {
        bp.dirty = 1;
        return;
    }
    if (command.kind == BenchCommandKind::ShowTray) {
        bp.trayPage = command.arg != 0 ? 1 : 0;
        return;
    }
    if (command.kind == BenchCommandKind::Note) {
        if (command.arg < static_cast<u8>(BenchMessage::Count)) {
            say(bp, static_cast<BenchMessage>(command.arg));
        }
        return;
    }
    if (command.kind == BenchCommandKind::Load) {
        Blueprint loaded = command.design;
        for (u32 i = 0; i < loaded.count; ++i) {
            loaded.nodes[i].flags = 0; // a shared design is bought in full
        }
        if (!validate(loaded, static_cast<u32>(t.maxParts))) {
            say(bp, BenchMessage::BadCode);
            return;
        }
        if (commit(bp, loaded, t, BenchMessage::Loaded)) {
            bp.cursor = 0;
            bp.selected = 0;
        }
        return;
    }
    const SlotList slots = listSlots(bp.design);
    if (slots.count == 0) {
        return;
    }
    switch (command.kind) {
    case BenchCommandKind::SelectSocket:
        if (command.arg < slots.count) {
            bp.cursor = command.arg;
            bp.selected = 1;
        }
        return;
    case BenchCommandKind::ChoosePart: {
        if (command.arg >= kPartTypeCount) {
            return;
        }
        if (bp.selected == 0 || bp.cursor >= slots.count) {
            say(bp, BenchMessage::PickSocketFirst);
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
        if (bp.selected == 0) {
            return;
        }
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
            // Depth-first order: the emptied socket keeps its index, only sockets on the
            // removed part went. It stays chosen, ready for another part.
            bp.cursor = command.arg;
            bp.selected = 1;
        }
        return;
    }
    case BenchCommandKind::Reset:
    case BenchCommandKind::ShowTray:
    case BenchCommandKind::Load:
    case BenchCommandKind::Note:
        return;
    }
}

void benchEditSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<BenchPlayer>().each([&](ecs::Entity, BenchPlayer& bp) {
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
        if (bp.player < frames.size()) {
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
        bp.dirty = 1;
        players_[p] = world.spawnWith(bp, std::move(sb));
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

void BuildBench::setDesign(u32 p, const Blueprint& design) {
    if (BenchPlayer* bp = world.get<BenchPlayer>(playerEntity(p))) {
        bp->design = design;
        bp->dirty = 1;
        bp->cursor = 0;
        bp->selected = 0;
    }
}

} // namespace prosthetic::game
