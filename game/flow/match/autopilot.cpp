#include "match/autopilot.hpp"

#include <cmath>

#include "bench/bench.hpp"
#include "blueprint/blueprint.hpp"
#include "ecs/singleton.hpp"
#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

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
bool hasReached(f32 before, f32 now, f32 mark) {
    return before < mark && now >= mark;
}

MatchCommand makeBenchCommand(BenchCommandType type, u8 arg) {
    MatchCommand c{MatchCommandType::Bench};
    c.bench = BenchCommand{type, arg};
    return c;
}

// Right, with a hop and the first action key at the start of every beat.
InputFrame createTestDriveFrame(f32 since) {
    InputFrame f;
    f.moveX = kFullRight;
    if (std::fmod(since, kJumpEvery) < kPressFor) {
        f.buttons = static_cast<u8>(kButtonJump | getActionButton(0));
    }
    return f;
}

// The person's first empty socket on the bench, if any.
bool findFirstEmptySocket(MatchFlow& m, u8& slot) {
    BuildBench* bench = m.stage().bench.get();
    if (bench == nullptr) {
        return false;
    }
    const BenchPlayer& bp = *bench->world.get<BenchPlayer>(bench->getPlayerEntity(m.screenSeat()));
    const SlotList slots = listSlots(bp.design);
    for (u32 i = 0; i < slots.count; ++i) {
        if (findChildAt(bp.design, slots.slots[i].parent, slots.slots[i].socket) == kNoNode) {
            slot = static_cast<u8>(i);
            return true;
        }
    }
    return false;
}

PartType findCheapestCommonPart(const Tuning& t) {
    PartType best = kCommonParts[0];
    for (const PartType type : kCommonParts) {
        if (getPartStats(t, type).cost < getPartStats(t, best).cost) {
            best = type;
        }
    }
    return best;
}

// The contest card: point at another template, back to the first, then start building.
InputFrame createBriefClickFrame(MatchFlow& m, f32 before, f32 now) {
    if (hasReached(before, now, kLook)) {
        m.pushCommand(MatchCommand{MatchCommandType::Choose, 1});
    } else if (hasReached(before, now, kLook + kBeat)) {
        m.pushCommand(MatchCommand{MatchCommandType::Choose, 0});
    } else if (hasReached(before, now, kLook + 2.0f * kBeat)) {
        m.pushCommand(MatchCommand{MatchCommandType::Ready});
    }
    return InputFrame{};
}

InputFrame createBuildClickFrame(MatchFlow& m, f32 before, f32 now) {
    const bool isFirst = m.state().round == 0;
    const f32 driveFrom = isFirst ? kDriveFrom : kLaterDriveFrom;
    const f32 ready = isFirst ? kFirstReady : kLaterReady;
    if (isFirst) {
        u8 slot = 0;
        if (hasReached(before, now, kPickSocket) && findFirstEmptySocket(m, slot)) {
            m.pushCommand(makeBenchCommand(BenchCommandType::SelectSocket, slot));
        } else if (hasReached(before, now, kPickPart)) {
            const Tuning& t = ecs::getSingleton<MatchSettings>(m.world).tuning;
            m.pushCommand(
                makeBenchCommand(BenchCommandType::ChoosePart, static_cast<u8>(findCheapestCommonPart(t))));
        } else if (hasReached(before, now, kMoreTab)) {
            m.pushCommand(makeBenchCommand(BenchCommandType::ShowTray, 1));
        } else if (hasReached(before, now, kCommonTab)) {
            m.pushCommand(makeBenchCommand(BenchCommandType::ShowTray, 0));
        }
    }
    if (hasReached(before, now, ready)) {
        m.pushCommand(MatchCommand{MatchCommandType::Ready});
    }
    return now >= driveFrom && now < ready ? createTestDriveFrame(now - driveFrom) : InputFrame{};
}

} // namespace

Autopilot makeAutopilot(u64 seed) {
    Autopilot pilot;
    pilot.seed = seed;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        pilot.brains.push_back(makeBot(BotType::Utility, static_cast<u8>(p), seed + p * 7919u));
    }
    return pilot;
}

std::array<InputFrame, kMaxContestants> thinkAutopilot(Autopilot& pilot, MatchFlow& m, f32 dt) {
    std::array<InputFrame, kMaxContestants> frames{};
    const MatchPhase phase = m.state().phase;
    const u8 screenSeat = m.screenSeat();
    if (phase != pilot.phase || screenSeat != pilot.screenSeat) {
        pilot.isFinished =
            pilot.isFinished != 0 || (phase != pilot.phase && pilot.phase == MatchPhase::Final) ? 1 : 0;
        if (phase == MatchPhase::Play && phase != pilot.phase) {
            for (u32 p = 0; p < kMaxContestants; ++p) {
                pilot.brains[p] =
                    makeBot(BotType::Utility, static_cast<u8>(p), pilot.seed + p * 7919u + m.state().round);
            }
        }
        pilot.phase = phase;
        pilot.screenSeat = screenSeat;
        pilot.screenSeconds = 0.0f;
    }
    const f32 before = pilot.screenSeconds;
    pilot.screenSeconds += dt;
    switch (phase) {
    case MatchPhase::Brief:
        frames[screenSeat % kMaxContestants] = createBriefClickFrame(m, before, pilot.screenSeconds);
        return frames;
    case MatchPhase::Build:
        frames[screenSeat % kMaxContestants] = createBuildClickFrame(m, before, pilot.screenSeconds);
        return frames;
    case MatchPhase::Play:
        if (m.stage().arena != nullptr) {
            for (u32 p = 0; p < m.playerCount(); ++p) {
                if (m.getPlayer(p).isHuman != 0) {
                    frames[p] = thinkBot(m.stage().arena->world, pilot.brains[p], dt);
                }
            }
        }
        return frames;
    case MatchPhase::Lobby:
    case MatchPhase::Countdown:
    case MatchPhase::Outro:
    case MatchPhase::Highlight:
    case MatchPhase::Results:
    case MatchPhase::Market:
    case MatchPhase::Awards:
    case MatchPhase::Final:
    case MatchPhase::Count:
        return frames;
    }
    return frames;
}

} // namespace nuts_bolts::game
