#include "Bench/BuildBench.hpp"

#include <algorithm>

#include "Ecs/Singleton.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigSpawn.hpp"
#include "Sandbox/SandboxLevel.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 MESSAGE_SECONDS = 1.5f;

void ShowBenchMessage(BenchPlayer& bp, BenchMessage m) {
    bp.message = m;
    bp.messageSeconds = MESSAGE_SECONDS;
}

// Keeps an edit only if the design still fits the budget.
bool CommitDesign(BenchPlayer& bp, const Blueprint& edited, const Tuning& t, BenchMessage ok) {
    if (ComputeTotalCost(edited, t) - ComputeCouponDiscount(edited, t, bp.coupon) > bp.budget + 1e-4f) {
        ShowBenchMessage(bp, BenchMessage::OverBudget);
        return false;
    }
    bp.design = edited;
    bp.needsRebuild = 1;
    ShowBenchMessage(bp, ok);
    return true;
}

void RespawnRig(BenchPlayer& bp, BenchSandbox& sb) {
    ecs::World& w = sb.arena->world;
    if (w.IsAlive(sb.rig)) {
        DestroyAssembly(w, sb.rig);
    }
    // Loose debris from the previous rig would only clutter the bench.
    std::vector<ecs::Entity>& clusters = sb.scratch;
    clusters.clear();
    w.Query<DebrisCluster>().Each([&](ecs::Entity e, const DebrisCluster&) { clusters.push_back(e); });
    for (const ecs::Entity e : clusters) {
        DestroyAssembly(w, e);
    }
    sb.rig = SpawnRig(w, bp.design, bp.player, SANDBOX_SPAWN, SANDBOX_GROUND_Y);
    bp.needsRebuild = 0;
}

} // namespace

u32 GetBenchStep(const BenchPlayer& bp) {
    const SlotList slots = ListSlots(bp.design);
    if (bp.hasSelection == 0 || bp.cursor >= slots.count) {
        return 1;
    }
    const Slot slot = slots.slots[bp.cursor];
    return FindChildAt(bp.design, slot.parent, slot.socket) == NO_NODE ? 2 : 3;
}

u32 SuggestKey(const Blueprint& bp, PartType type) {
    if (type == PartType::Wheel) {
        return 0;
    }
    for (u32 k = 1; k < static_cast<u32>(ACTION_BUTTON_COUNT); ++k) {
        bool isUsed = false;
        for (u32 i = 0; i < bp.count; ++i) {
            isUsed = isUsed || bp.nodes[i].bind[k] != 0;
        }
        if (!isUsed) {
            return k;
        }
    }
    return 1;
}

bool IsCommonPart(PartType type) {
    return std::find(COMMON_PARTS.begin(), COMMON_PARTS.end(), type) != COMMON_PARTS.end();
}

void ApplyBenchCommand(BenchPlayer& bp, BenchCommand command, const Tuning& t) {
    if (command.type == BenchCommandType::Reset) {
        bp.needsRebuild = 1;
        return;
    }
    if (command.type == BenchCommandType::ShowTray) {
        bp.trayPage = command.arg != 0 ? 1 : 0;
        return;
    }
    if (command.type == BenchCommandType::Note) {
        if (command.arg < static_cast<u8>(BenchMessage::Count)) {
            ShowBenchMessage(bp, static_cast<BenchMessage>(command.arg));
        }
        return;
    }
    if (command.type == BenchCommandType::Load) {
        Blueprint loaded = command.design;
        for (u32 i = 0; i < loaded.count; ++i) {
            loaded.nodes[i].flags = 0; // a shared design is bought in full
        }
        if (!IsValidBlueprint(loaded, static_cast<u32>(t.maxParts))) {
            ShowBenchMessage(bp, BenchMessage::BadCode);
            return;
        }
        if (CommitDesign(bp, loaded, t, BenchMessage::Loaded)) {
            bp.cursor = 0;
            bp.hasSelection = 0;
        }
        return;
    }
    const SlotList slots = ListSlots(bp.design);
    if (slots.count == 0) {
        return;
    }
    switch (command.type) {
    case BenchCommandType::SelectSocket:
        if (command.arg < slots.count) {
            bp.cursor = command.arg;
            bp.hasSelection = 1;
        }
        return;
    case BenchCommandType::ChoosePart: {
        if (command.arg >= PART_TYPE_COUNT) {
            return;
        }
        if (bp.hasSelection == 0 || bp.cursor >= slots.count) {
            ShowBenchMessage(bp, BenchMessage::PickSocketFirst);
            return;
        }
        bp.preview = static_cast<PartType>(command.arg);
        const Slot slot = slots.slots[std::min<u32>(bp.cursor, slots.count - 1)];
        const i32 child = FindChildAt(bp.design, slot.parent, slot.socket);
        Blueprint edited = bp.design;
        if (child != NO_NODE) {
            if (bp.design.nodes[static_cast<u32>(child)].type != bp.preview) {
                ReplacePart(edited, child, bp.preview, nullptr, nullptr, &t);
                CommitDesign(bp, edited, t, BenchMessage::Replaced);
            }
            return;
        }
        i32 index = NO_NODE;
        if (AddPart(edited, slot.parent, slot.socket, bp.preview, &index) != EditResult::Ok ||
            edited.count > static_cast<u32>(t.maxParts)) {
            ShowBenchMessage(bp, BenchMessage::Full);
            return;
        }
        if (IsActuated(bp.preview)) {
            edited.nodes[static_cast<u32>(index)].bind[SuggestKey(bp.design, bp.preview)] = 1;
        }
        CommitDesign(bp, edited, t, BenchMessage::Placed);
        return;
    }
    case BenchCommandType::CycleKey: {
        if (bp.hasSelection == 0) {
            return;
        }
        const Slot slot = slots.slots[std::min<u32>(bp.cursor, slots.count - 1)];
        const i32 child = FindChildAt(bp.design, slot.parent, slot.socket);
        if (child == NO_NODE || command.arg >= static_cast<u32>(ACTION_BUTTON_COUNT)) {
            return;
        }
        Blueprint edited = bp.design;
        CycleBinding(edited.nodes[static_cast<u32>(child)], command.arg);
        CommitDesign(bp, edited, t, BenchMessage::Rebound);
        return;
    }
    case BenchCommandType::Remove: {
        if (command.arg >= slots.count) {
            return;
        }
        const Slot slot = slots.slots[command.arg];
        const i32 child = FindChildAt(bp.design, slot.parent, slot.socket);
        if (child == NO_NODE) {
            return;
        }
        Blueprint edited = bp.design;
        RemoveSubtree(edited, child, nullptr, nullptr);
        if (CommitDesign(bp, edited, t, BenchMessage::Removed)) {
            // Depth-first order: the emptied socket keeps its index, only sockets on the
            // removed part went. It stays chosen, ready for another part.
            bp.cursor = command.arg;
            bp.hasSelection = 1;
        }
        return;
    }
    case BenchCommandType::Reset:
    case BenchCommandType::ShowTray:
    case BenchCommandType::Load:
    case BenchCommandType::Note:
        return;
    }
}

void UpdateBenchMessageSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.Query<BenchPlayer>().Each([&](ecs::Entity, BenchPlayer& bp) {
        bp.messageSeconds = bp.messageSeconds > ctx.dt ? bp.messageSeconds - ctx.dt : 0.0f;
    });
}

void SimulateBenchSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.Query<BenchPlayer, BenchSandbox>().Each([&](ecs::Entity, BenchPlayer& bp, BenchSandbox& sb) {
        ecs::World& sim = sb.arena->world;
        const Rig* rig = sim.IsAlive(sb.rig) ? sim.Get<Rig>(sb.rig) : nullptr;
        if (bp.needsRebuild != 0 || rig == nullptr || rig->needsRespawn != 0) {
            RespawnRig(bp, sb);
        }
        std::array<InputFrame, 4> frames{};
        if (bp.player < frames.size()) {
            frames[bp.player] = ctx.GetInput(bp.player);
        }
        sb.arena->Step(frames);
    });
}

BuildBench::BuildBench(const Tuning& tuning, u32 playerCount) {
    world.RegisterComponent<BenchPlayer>("BenchPlayer");
    world.RegisterComponent<BenchSandbox>("BenchSandbox");
    world.RegisterComponent<BenchSettings>("BenchSettings");
    world.SpawnWith(BenchSettings{tuning});
    const u32 count = playerCount < _players.size() ? playerCount : static_cast<u32>(_players.size());
    for (u32 p = 0; p < count; ++p) {
        BenchSandbox sb{std::make_unique<Arena>(tuning, ArenaOptions{tuning.gravity}), ecs::Entity{}, {}};
        sb.scratch.reserve(MAX_PARTS);
        BuildSandboxLevel(*sb.arena);
        BenchPlayer bp{};
        bp.budget = tuning.budget.initial;
        bp.player = static_cast<u8>(p);
        bp.preview = PartType::Wheel;
        bp.needsRebuild = 1;
        _players[p] = world.SpawnWith(bp, std::move(sb));
    }
    scheduler.Add(BenchPhase::Edit, "UpdateBenchMessage", &UpdateBenchMessageSystem);
    scheduler.Add(BenchPhase::Simulate, "SimulateBench", &SimulateBenchSystem);
}

void BuildBench::Step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / ecs::GetSingleton<BenchSettings>(world).tuning.physics.tickHz;
    scheduler.Tick(world, ecs::TickContext{tick++, dt, inputs});
}

void BuildBench::PushCommand(u32 p, BenchCommand c) {
    if (BenchPlayer* bp = world.Get<BenchPlayer>(GetPlayerEntity(p))) {
        ApplyBenchCommand(*bp, c, ecs::GetSingleton<BenchSettings>(world).tuning);
    }
}

ecs::Entity BuildBench::GetPlayerEntity(u32 p) const {
    return p < _players.size() ? _players[p] : ecs::Entity{};
}

void BuildBench::SetDesign(u32 p, const Blueprint& design) {
    if (BenchPlayer* bp = world.Get<BenchPlayer>(GetPlayerEntity(p))) {
        bp->design = design;
        bp->needsRebuild = 1;
        bp->cursor = 0;
        bp->hasSelection = 0;
    }
}

} // namespace nuts_bolts::game
