#include "match/match_access.hpp"

#include <array>
#include <span>

#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/commands.hpp"
#include "match/match_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

// The frame seat p plays with this tick.
InputFrame getSeatFrame(ecs::World& w, const MatchPlayer& mp, const ecs::TickContext& ctx) {
    return mp.isHuman != 0 ? ctx.getInput(mp.player) : ecs::getSingleton<MatchFrames>(w).frames[mp.player];
}

} // namespace

const Tuning& getMatchTuning(ecs::World& w) {
    return ecs::getSingleton<MatchSettings>(w).tuning;
}

MatchState& getMatchState(ecs::World& w) {
    return ecs::getSingleton<MatchState>(w);
}

MatchStage& getMatchStage(ecs::World& w) {
    return ecs::getSingleton<MatchStage>(w);
}

MatchPlayer* findPlayer(ecs::World& w, u8 player) {
    MatchPlayer* found = nullptr;
    forEachSeat(w, [&](MatchPlayer& mp) {
        if (mp.player == player) {
            found = &mp;
        }
    });
    return found;
}

std::span<const MatchCommand> getCommands(ecs::World& w) {
    const MatchCommands& c = ecs::getSingleton<MatchCommands>(w);
    return std::span<const MatchCommand>(c.items.data(), c.count);
}

MatchPlayer* findHumanSeat(ecs::World& w) {
    MatchPlayer* mp = findPlayer(w, getMatchState(w).screenSeat);
    return mp != nullptr && mp->isHuman != 0 ? mp : nullptr;
}

u8 getPeopleMask(ecs::World& w) {
    u8 mask = 0;
    forEachSeat(
        w, [&](MatchPlayer& mp) { mask = static_cast<u8>(mask | (mp.isHuman != 0 ? 1u << mp.player : 0u)); });
    return mask;
}

u8 findNextPerson(ecs::World& w, u8 after, bool shouldSkipReady) {
    const u32 n = ecs::getSingleton<MatchSettings>(w).playerCount;
    for (u32 k = 1; k <= n; ++k) {
        const MatchPlayer* mp = findPlayer(w, static_cast<u8>((after + k) % n));
        if (mp != nullptr && mp->isHuman != 0 && !(shouldSkipReady && mp->isReady != 0)) {
            return mp->player;
        }
    }
    return kNoPlayer;
}

std::array<InputFrame, kMaxContestants> createNeutralFrames() {
    return {};
}

std::array<InputFrame, kMaxContestants> createPlayFrames(ecs::World& w, const ecs::TickContext& ctx) {
    std::array<InputFrame, kMaxContestants> frames{};
    forEachSeat(w, [&](MatchPlayer& mp) { frames[mp.player] = getSeatFrame(w, mp, ctx); });
    return frames;
}

std::span<const InputFrame> getSeatFrames(ecs::World& w,
                                          const std::array<InputFrame, kMaxContestants>& frames) {
    return std::span<const InputFrame>(frames.data(), ecs::getSingleton<MatchSettings>(w).playerCount);
}

} // namespace nuts_bolts::game
