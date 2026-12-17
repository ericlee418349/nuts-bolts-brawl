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
InputFrame seatFrame(ecs::World& w, const MatchPlayer& mp, const ecs::TickContext& ctx) {
    return mp.human != 0 ? ctx.input(mp.player) : ecs::singleton<MatchFrames>(w).frames[mp.player];
}

} // namespace

const Tuning& matchTuning(ecs::World& w) {
    return ecs::singleton<MatchSettings>(w).tuning;
}

MatchState& matchState(ecs::World& w) {
    return ecs::singleton<MatchState>(w);
}

MatchStage& matchStage(ecs::World& w) {
    return ecs::singleton<MatchStage>(w);
}

MatchPlayer* findPlayer(ecs::World& w, u8 player) {
    MatchPlayer* found = nullptr;
    forSeats(w, [&](MatchPlayer& mp) {
        if (mp.player == player) {
            found = &mp;
        }
    });
    return found;
}

std::span<const MatchCommand> commandsOf(ecs::World& w) {
    const MatchCommands& c = ecs::singleton<MatchCommands>(w);
    return std::span<const MatchCommand>(c.items.data(), c.count);
}

MatchPlayer* humanSeat(ecs::World& w) {
    MatchPlayer* mp = findPlayer(w, matchState(w).screen);
    return mp != nullptr && mp->human != 0 ? mp : nullptr;
}

u8 peopleMask(ecs::World& w) {
    u8 mask = 0;
    forSeats(w,
             [&](MatchPlayer& mp) { mask = static_cast<u8>(mask | (mp.human != 0 ? 1u << mp.player : 0u)); });
    return mask;
}

u8 nextPerson(ecs::World& w, u8 after, bool skipReady) {
    const u32 n = ecs::singleton<MatchSettings>(w).players;
    for (u32 k = 1; k <= n; ++k) {
        const MatchPlayer* mp = findPlayer(w, static_cast<u8>((after + k) % n));
        if (mp != nullptr && mp->human != 0 && !(skipReady && mp->ready != 0)) {
            return mp->player;
        }
    }
    return kNoPlayer;
}

std::array<InputFrame, kMaxContestants> neutralFrames() {
    return {};
}

std::array<InputFrame, kMaxContestants> playFrames(ecs::World& w, const ecs::TickContext& ctx) {
    std::array<InputFrame, kMaxContestants> frames{};
    forSeats(w, [&](MatchPlayer& mp) { frames[mp.player] = seatFrame(w, mp, ctx); });
    return frames;
}

std::span<const InputFrame> seatsOf(ecs::World& w, const std::array<InputFrame, kMaxContestants>& frames) {
    return std::span<const InputFrame>(frames.data(), ecs::singleton<MatchSettings>(w).players);
}

} // namespace nuts_bolts::game
