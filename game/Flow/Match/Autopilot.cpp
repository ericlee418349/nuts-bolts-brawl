#include "Match/Autopilot.hpp"

#include <cmath>

#include "Bench/BuildBench.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Ecs/Singleton.hpp"
#include "Parts/PartCatalog.hpp"

namespace nuts_bolts::game {

namespace {

// Seconds into a screen: long enough to read it before anything moves.
constexpr f32 LOOK_SECONDS = 2.5f;
constexpr f32 BEAT = 1.2f; // between two clicks
// The first bench: one edit, a look at the second tray tab, then a test drive.
constexpr f32 PICK_SOCKET = 2.0f;
constexpr f32 PICK_PART = 3.4f;
constexpr f32 MORE_TAB = 4.8f;
constexpr f32 COMMON_TAB = 6.0f;
constexpr f32 DRIVE_FROM = 7.0f;
constexpr f32 FIRST_READY = 12.5f;
// Later benches: a short test drive, then ready.
constexpr f32 LATER_DRIVE_FROM = 1.5f;
constexpr f32 LATER_READY = 5.0f;
constexpr f32 JUMP_EVERY = 1.6f; // test drive: a hop and an action key press per beat
constexpr f32 PRESS_FOR = 0.3f;
constexpr i8 FULL_RIGHT = 127;

// Fires once, on the tick that passes mark.
bool HasReached(f32 before, f32 now, f32 mark) {
    return before < mark && now >= mark;
}

MatchCommand MakeBenchCommand(BenchCommandType type, u8 arg) {
    MatchCommand c{MatchCommandType::Bench};
    c.bench = BenchCommand{type, arg};
    return c;
}

// Right, with a hop and the first action key at the start of every beat.
InputFrame CreateTestDriveFrame(f32 since) {
    InputFrame f;
    f.moveX = FULL_RIGHT;
    if (std::fmod(since, JUMP_EVERY) < PRESS_FOR) {
        f.buttons = static_cast<u8>(ButtonJump | GetActionButton(0));
    }
    return f;
}

// The person's first empty socket on the bench, if any.
bool FindFirstEmptySocket(MatchFlow& m, u8& slot) {
    BuildBench* bench = m.Stage().bench.get();
    if (bench == nullptr) {
        return false;
    }
    const BenchPlayer& bp = *bench->world.Get<BenchPlayer>(bench->GetPlayerEntity(m.ScreenSeat()));
    const SlotList slots = ListSlots(bp.design);
    for (u32 i = 0; i < slots.count; ++i) {
        if (FindChildAt(bp.design, slots.slots[i].parent, slots.slots[i].socket) == NO_NODE) {
            slot = static_cast<u8>(i);
            return true;
        }
    }
    return false;
}

PartType FindCheapestCommonPart(const Tuning& t) {
    PartType best = COMMON_PARTS[0];
    for (const PartType type : COMMON_PARTS) {
        if (GetPartStats(t, type).cost < GetPartStats(t, best).cost) {
            best = type;
        }
    }
    return best;
}

// The contest card: point at another template, back to the first, then start building.
InputFrame CreateBriefClickFrame(MatchFlow& m, f32 before, f32 now) {
    if (HasReached(before, now, LOOK_SECONDS)) {
        m.PushCommand(MatchCommand{MatchCommandType::Choose, 1});
    } else if (HasReached(before, now, LOOK_SECONDS + BEAT)) {
        m.PushCommand(MatchCommand{MatchCommandType::Choose, 0});
    } else if (HasReached(before, now, LOOK_SECONDS + 2.0f * BEAT)) {
        m.PushCommand(MatchCommand{MatchCommandType::Ready});
    }
    return InputFrame{};
}

InputFrame CreateBuildClickFrame(MatchFlow& m, f32 before, f32 now) {
    const bool isFirst = m.State().round == 0;
    const f32 driveFrom = isFirst ? DRIVE_FROM : LATER_DRIVE_FROM;
    const f32 ready = isFirst ? FIRST_READY : LATER_READY;
    if (isFirst) {
        u8 slot = 0;
        if (HasReached(before, now, PICK_SOCKET) && FindFirstEmptySocket(m, slot)) {
            m.PushCommand(MakeBenchCommand(BenchCommandType::SelectSocket, slot));
        } else if (HasReached(before, now, PICK_PART)) {
            const Tuning& t = ecs::GetSingleton<MatchSettings>(m.world).tuning;
            m.PushCommand(
                MakeBenchCommand(BenchCommandType::ChoosePart, static_cast<u8>(FindCheapestCommonPart(t))));
        } else if (HasReached(before, now, MORE_TAB)) {
            m.PushCommand(MakeBenchCommand(BenchCommandType::ShowTray, 1));
        } else if (HasReached(before, now, COMMON_TAB)) {
            m.PushCommand(MakeBenchCommand(BenchCommandType::ShowTray, 0));
        }
    }
    if (HasReached(before, now, ready)) {
        m.PushCommand(MatchCommand{MatchCommandType::Ready});
    }
    return now >= driveFrom && now < ready ? CreateTestDriveFrame(now - driveFrom) : InputFrame{};
}

} // namespace

Autopilot MakeAutopilot(u64 seed) {
    Autopilot pilot;
    pilot.seed = seed;
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        pilot.brains.push_back(MakeBot(BotType::Utility, static_cast<u8>(p), seed + p * 7919u));
    }
    return pilot;
}

std::array<InputFrame, MAX_CONTESTANTS> ThinkAutopilot(Autopilot& pilot, MatchFlow& m, f32 dt) {
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
    const MatchPhase phase = m.State().phase;
    const u8 screenSeat = m.ScreenSeat();
    if (phase != pilot.phase || screenSeat != pilot.screenSeat) {
        pilot.isFinished =
            pilot.isFinished != 0 || (phase != pilot.phase && pilot.phase == MatchPhase::Final) ? 1 : 0;
        if (phase == MatchPhase::Play && phase != pilot.phase) {
            for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
                pilot.brains[p] =
                    MakeBot(BotType::Utility, static_cast<u8>(p), pilot.seed + p * 7919u + m.State().round);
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
        frames[screenSeat % MAX_CONTESTANTS] = CreateBriefClickFrame(m, before, pilot.screenSeconds);
        return frames;
    case MatchPhase::Build:
        frames[screenSeat % MAX_CONTESTANTS] = CreateBuildClickFrame(m, before, pilot.screenSeconds);
        return frames;
    case MatchPhase::Play:
        if (m.Stage().arena != nullptr) {
            for (u32 p = 0; p < m.PlayerCount(); ++p) {
                if (m.GetPlayer(p).isHuman != 0) {
                    frames[p] = ThinkBot(m.Stage().arena->world, pilot.brains[p], dt);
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
