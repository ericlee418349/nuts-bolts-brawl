#include "match/match_systems.hpp"

#include <array>

#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "match/commands.hpp"
#include "match/match.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "match/phases/phases.hpp"

namespace nuts_bolts::game {

namespace {

void noExit(ecs::World&) {}

struct PhaseRow {
    const char* name;
    void (*enter)(ecs::World&);
    void (*tick)(ecs::World&, const ecs::TickContext&);
    void (*exit)(ecs::World&);
};

constexpr std::array<PhaseRow, static_cast<u32>(MatchPhase::Count)> kPhases{{
    {"LOBBY", &lobbyEnter, &lobbyTick, &lobbyExit},
    {"BRIEF", &briefEnter, &briefTick, &noExit},
    {"BUILD", &buildEnter, &buildTick, &buildExit},
    {"COUNTDOWN", &countdownEnter, &countdownTick, &noExit},
    {"PLAY", &playEnter, &playTick, &noExit},
    {"OUTRO", &outroEnter, &outroTick, &noExit},
    {"HIGHLIGHT", &highlightEnter, &highlightTick, &noExit},
    {"RESULTS", &resultsEnter, &resultsTick, &resultsExit},
    {"MARKET", &marketEnter, &marketTick, &noExit},
    {"AWARDS", &awardsEnter, &awardsTick, &awardsExit},
    {"FINAL", &finalEnter, &finalTick, &noExit},
}};

const PhaseRow& rowOf(MatchPhase p) {
    return kPhases[static_cast<u32>(p)];
}

} // namespace

void changePhases(ecs::World& w) {
    MatchState& s = matchState(w);
    for (u32 guard = 0; s.next != s.phase && guard < static_cast<u32>(MatchPhase::Count); ++guard) {
        rowOf(s.phase).exit(w);
        s.phase = s.next;
        rowOf(s.phase).enter(w);
    }
}

const char* phaseName(MatchPhase phase) {
    return rowOf(phase).name;
}

void botFramesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchFrames& out = ecs::singleton<MatchFrames>(w);
    out.frames = {};
    Arena* arena = matchStage(w).arena.get();
    if (arena == nullptr || matchState(w).phase != MatchPhase::Play) {
        return;
    }
    w.query<MatchPlayer, BotBrain>().each([&](ecs::Entity, const MatchPlayer& mp, BotBrain& brain) {
        out.frames[mp.player] = botThink(arena->world, brain, ctx.dt);
    });
}

void matchFlowSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    rowOf(s.phase).tick(w, ctx);
    changePhases(w);
    // Edges (a press, a stick flick) are against the input of the tick before, whatever the
    // phase: a button held through a phase change is not a press in the next phase.
    forSeats(w, [&](MatchPlayer& mp) { mp.last = ctx.input(mp.player); });
    ecs::singleton<MatchCommands>(w).count = 0; // a command is for one tick, whatever the phase
}

} // namespace nuts_bolts::game
