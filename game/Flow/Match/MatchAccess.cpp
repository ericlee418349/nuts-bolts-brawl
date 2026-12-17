#include "Match/MatchAccess.hpp"

#include <array>
#include <span>

#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchCommands.hpp"
#include "Match/MatchComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

// The frame seat p plays with this tick.
InputFrame GetSeatFrame(ecs::World& w, const MatchPlayer& mp, const ecs::TickContext& ctx) {
    return mp.isHuman != 0 ? ctx.GetInput(mp.player) : ecs::GetSingleton<MatchFrames>(w).frames[mp.player];
}

} // namespace

const Tuning& GetMatchTuning(ecs::World& w) {
    return ecs::GetSingleton<MatchSettings>(w).tuning;
}

MatchState& GetMatchState(ecs::World& w) {
    return ecs::GetSingleton<MatchState>(w);
}

MatchStage& GetMatchStage(ecs::World& w) {
    return ecs::GetSingleton<MatchStage>(w);
}

MatchPlayer* FindPlayer(ecs::World& w, u8 player) {
    MatchPlayer* found = nullptr;
    ForEachSeat(w, [&](MatchPlayer& mp) {
        if (mp.player == player) {
            found = &mp;
        }
    });
    return found;
}

std::span<const MatchCommand> GetCommands(ecs::World& w) {
    const MatchCommands& c = ecs::GetSingleton<MatchCommands>(w);
    return std::span<const MatchCommand>(c.items.data(), c.count);
}

MatchPlayer* FindHumanSeat(ecs::World& w) {
    MatchPlayer* mp = FindPlayer(w, GetMatchState(w).screenSeat);
    return mp != nullptr && mp->isHuman != 0 ? mp : nullptr;
}

u8 GetPeopleMask(ecs::World& w) {
    u8 mask = 0;
    ForEachSeat(
        w, [&](MatchPlayer& mp) { mask = static_cast<u8>(mask | (mp.isHuman != 0 ? 1u << mp.player : 0u)); });
    return mask;
}

u8 FindNextPerson(ecs::World& w, u8 after, bool shouldSkipReady) {
    const u32 n = ecs::GetSingleton<MatchSettings>(w).playerCount;
    for (u32 k = 1; k <= n; ++k) {
        const MatchPlayer* mp = FindPlayer(w, static_cast<u8>((after + k) % n));
        if (mp != nullptr && mp->isHuman != 0 && !(shouldSkipReady && mp->isReady != 0)) {
            return mp->player;
        }
    }
    return NO_PLAYER;
}

std::array<InputFrame, MAX_CONTESTANTS> CreateNeutralFrames() {
    return {};
}

std::array<InputFrame, MAX_CONTESTANTS> CreatePlayFrames(ecs::World& w, const ecs::TickContext& ctx) {
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
    ForEachSeat(w, [&](MatchPlayer& mp) { frames[mp.player] = GetSeatFrame(w, mp, ctx); });
    return frames;
}

std::span<const InputFrame> GetSeatFrames(ecs::World& w,
                                          const std::array<InputFrame, MAX_CONTESTANTS>& frames) {
    return std::span<const InputFrame>(frames.data(), ecs::GetSingleton<MatchSettings>(w).playerCount);
}

} // namespace nuts_bolts::game
