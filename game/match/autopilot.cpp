#include "match/autopilot.hpp"

#include <cmath>

#include "bench/bench.hpp"
#include "blueprint/blueprint.hpp"
#include "ecs/singleton.hpp"
#include "parts/part_catalog.hpp"

namespace prosthetic::game {

namespace {

// Seconds into a screen: long enough to read it before anything moves.
constexpr f32 kLook = 2.5f;
constexpr f32 kBeat = 1.2f; // between two clicks
// The first bench: one edit, a look at the second tray tab, then a test drive.
constexpr f32 kPickSocket = 2.0f;
constexpr f32 kPickPart = 3.4f;
constexpr f32 kMoreTab = 4.8f;
constexpr f32 kCommonTab = 6.0f;
constexpr f32 kDriveFrom = 7.0f;
constexpr f32 kFirstReady = 12.5f;
// Later benches: a short test drive, then ready.
constexpr f32 kLaterDriveFrom = 1.5f;
constexpr f32 kLaterReady = 5.0f;
constexpr f32 kJumpEvery = 1.6f; // test drive: a hop and an action key press per beat
constexpr f32 kPressFor = 0.3f;
constexpr i8 kFullRight = 127;

// Fires once, on the tick that passes mark.
bool reached(f32 before, f32 now, f32 mark) {
    return before < mark && now >= mark;
}

MatchCommand benchCommand(BenchCommandKind kind, u8 arg) {
    MatchCommand c{MatchCommandKind::Bench};
    c.bench = BenchCommand{kind, arg};
    return c;
}

// Right, with a hop and the first action key at the start of every beat.
InputFrame testDrive(f32 since) {
    InputFrame f;
    f.moveX = kFullRight;
    if (std::fmod(since, kJumpEvery) < kPressFor) {
        f.buttons = static_cast<u8>(kButtonJump | actionButton(0));
    }
    return f;
}

// The person's first empty socket on the bench, if any.
bool firstEmptySocket(MatchFlow& m, u8& slot) {
    BuildBench* bench = m.stage().bench.get();
    if (bench == nullptr) {
        return false;
    }
    const BenchPlayer& bp = *bench->world.get<BenchPlayer>(bench->playerEntity(kHumanSeat));
    const SlotList slots = listSlots(bp.design);
    for (u32 i = 0; i < slots.count; ++i) {
        if (childAt(bp.design, slots.slots[i].parent, slots.slots[i].socket) == kNoNode) {
            slot = static_cast<u8>(i);
            return true;
        }
    }
    return false;
}

PartType cheapestCommonPart(const Tuning& t) {
    PartType best = kCommonParts[0];
    for (const PartType type : kCommonParts) {
        if (partStats(t, type).cost < partStats(t, best).cost) {
            best = type;
        }
    }
    return best;
}

// The event card: point at another template, back to the first, then start building.
InputFrame briefClicks(MatchFlow& m, f32 before, f32 now) {
    if (reached(before, now, kLook)) {
        m.command(MatchCommand{MatchCommandKind::Choose, 1});
    } else if (reached(before, now, kLook + kBeat)) {
        m.command(MatchCommand{MatchCommandKind::Choose, 0});
    } else if (reached(before, now, kLook + 2.0f * kBeat)) {
        m.command(MatchCommand{MatchCommandKind::Ready});
    }
    return InputFrame{};
}

InputFrame buildClicks(MatchFlow& m, f32 before, f32 now) {
    const bool first = m.state().round == 0;
    const f32 driveFrom = first ? kDriveFrom : kLaterDriveFrom;
    const f32 ready = first ? kFirstReady : kLaterReady;
    if (first) {
        u8 slot = 0;
        if (reached(before, now, kPickSocket) && firstEmptySocket(m, slot)) {
            m.command(benchCommand(BenchCommandKind::SelectSocket, slot));
        } else if (reached(before, now, kPickPart)) {
            const Tuning& t = ecs::singleton<MatchSettings>(m.world).tuning;
            m.command(benchCommand(BenchCommandKind::ChoosePart, static_cast<u8>(cheapestCommonPart(t))));
        } else if (reached(before, now, kMoreTab)) {
            m.command(benchCommand(BenchCommandKind::ShowTray, 1));
        } else if (reached(before, now, kCommonTab)) {
            m.command(benchCommand(BenchCommandKind::ShowTray, 0));
        }
    }
    if (reached(before, now, ready)) {
        m.command(MatchCommand{MatchCommandKind::Ready});
    }
    return now >= driveFrom && now < ready ? testDrive(now - driveFrom) : InputFrame{};
}

} // namespace

Autopilot makeAutopilot(u64 seed) {
    Autopilot pilot;
    pilot.seed = seed;
    pilot.brain = makeBot(BotKind::Utility, kHumanSeat, seed);
    return pilot;
}

InputFrame autopilotThink(Autopilot& pilot, MatchFlow& m, f32 dt) {
    const MatchPhase phase = m.state().phase;
    if (phase != pilot.phase) {
        pilot.finished = pilot.finished != 0 || pilot.phase == MatchPhase::Final ? 1 : 0;
        pilot.phase = phase;
        pilot.time = 0.0f;
        if (phase == MatchPhase::Play) {
            pilot.brain = makeBot(BotKind::Utility, kHumanSeat, pilot.seed + m.state().round);
        }
    }
    const f32 before = pilot.time;
    pilot.time += dt;
    switch (phase) {
    case MatchPhase::Brief:
        return briefClicks(m, before, pilot.time);
    case MatchPhase::Build:
        return buildClicks(m, before, pilot.time);
    case MatchPhase::Play:
        return m.stage().arena != nullptr ? botThink(m.stage().arena->world, pilot.brain, dt) : InputFrame{};
    case MatchPhase::Lobby:
    case MatchPhase::Countdown:
    case MatchPhase::Outro:
    case MatchPhase::Highlight:
    case MatchPhase::Results:
    case MatchPhase::Market:
    case MatchPhase::Awards:
    case MatchPhase::Final:
    case MatchPhase::Count:
        return InputFrame{};
    }
    return InputFrame{};
}

} // namespace prosthetic::game
