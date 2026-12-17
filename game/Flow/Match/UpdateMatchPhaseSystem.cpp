#include "Match/MatchSystems.hpp"

#include <array>

#include "Ecs/DestroyAll.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchFlow.hpp"
#include "Match/MatchRequests.hpp"
#include "Match/Phases/MatchPhases.hpp"

namespace nuts_bolts::game {

namespace {

void DoNothingOnExit(ecs::World&) {}

struct PhaseRow {
    const char* name;
    void (*enter)(ecs::World&);
    void (*tick)(ecs::World&, const ecs::TickContext&);
    void (*exit)(ecs::World&);
};

constexpr std::array<PhaseRow, static_cast<u32>(MatchPhase::Count)> PHASES{{
    {"LOBBY", &EnterLobby, &TickLobby, &ExitLobby},
    {"BRIEF", &EnterBrief, &TickBrief, &DoNothingOnExit},
    {"BUILD", &EnterBuild, &TickBuild, &ExitBuild},
    {"COUNTDOWN", &EnterCountdown, &TickCountdown, &DoNothingOnExit},
    {"PLAY", &EnterPlay, &TickPlay, &DoNothingOnExit},
    {"OUTRO", &EnterOutro, &TickOutro, &DoNothingOnExit},
    {"HIGHLIGHT", &EnterHighlight, &TickHighlight, &DoNothingOnExit},
    {"RESULTS", &EnterResults, &TickResults, &ExitResults},
    {"MARKET", &EnterMarket, &TickMarket, &DoNothingOnExit},
    {"AWARDS", &EnterAwards, &TickAwards, &ExitAwards},
    {"FINAL", &EnterFinal, &TickFinal, &DoNothingOnExit},
}};

const PhaseRow& GetPhaseRow(MatchPhase p) {
    return PHASES[static_cast<u32>(p)];
}

} // namespace

void ChangePhases(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    for (u32 guard = 0; s.nextPhase != s.phase && guard < static_cast<u32>(MatchPhase::Count); ++guard) {
        GetPhaseRow(s.phase).exit(w);
        s.phase = s.nextPhase;
        GetPhaseRow(s.phase).enter(w);
    }
}

const char* GetPhaseName(MatchPhase phase) {
    return GetPhaseRow(phase).name;
}

void WriteBotFramesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchFrames& out = ecs::GetSingleton<MatchFrames>(w);
    out.frames = {};
    Arena* arena = GetMatchStage(w).arena.get();
    if (arena == nullptr || GetMatchState(w).phase != MatchPhase::Play) {
        return;
    }
    w.Query<MatchPlayer, BotBrain>().Each([&](ecs::Entity, const MatchPlayer& mp, BotBrain& brain) {
        out.frames[mp.player] = ThinkBot(arena->world, brain, ctx.dt);
    });
}

void UpdateMatchPhaseSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    GetPhaseRow(s.phase).tick(w, ctx);
    ChangePhases(w);
    // Edges (a press, a stick flick) are against the input of the tick before, whatever the
    // phase: a button held through a phase change is not a press in the next phase.
    ForEachSeat(w, [&](MatchPlayer& mp) { mp.lastFrame = ctx.GetInput(mp.player); });
    ecs::DestroyAll<MatchRequest>(w); // a request is for one tick, whatever the phase
}

} // namespace nuts_bolts::game
