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

void doNothingOnExit(ecs::World&) {}

struct PhaseRow {
    const char* name;
    void (*enter)(ecs::World&);
    void (*tick)(ecs::World&, const ecs::TickContext&);
    void (*exit)(ecs::World&);
};

constexpr std::array<PhaseRow, static_cast<u32>(MatchPhase::Count)> kPhases{{
    {"LOBBY", &enterLobby, &tickLobby, &exitLobby},
    {"BRIEF", &enterBrief, &tickBrief, &doNothingOnExit},
    {"BUILD", &enterBuild, &tickBuild, &exitBuild},
    {"COUNTDOWN", &enterCountdown, &tickCountdown, &doNothingOnExit},
    {"PLAY", &enterPlay, &tickPlay, &doNothingOnExit},
    {"OUTRO", &enterOutro, &tickOutro, &doNothingOnExit},
    {"HIGHLIGHT", &enterHighlight, &tickHighlight, &doNothingOnExit},
    {"RESULTS", &enterResults, &tickResults, &exitResults},
    {"MARKET", &enterMarket, &tickMarket, &doNothingOnExit},
    {"AWARDS", &enterAwards, &tickAwards, &exitAwards},
    {"FINAL", &enterFinal, &tickFinal, &doNothingOnExit},
}};

const PhaseRow& getPhaseRow(MatchPhase p) {
    return kPhases[static_cast<u32>(p)];
}

} // namespace

void changePhases(ecs::World& w) {
    MatchState& s = getMatchState(w);
    for (u32 guard = 0; s.nextPhase != s.phase && guard < static_cast<u32>(MatchPhase::Count); ++guard) {
        getPhaseRow(s.phase).exit(w);
        s.phase = s.nextPhase;
        getPhaseRow(s.phase).enter(w);
    }
}

const char* getPhaseName(MatchPhase phase) {
    return getPhaseRow(phase).name;
}

void writeBotFramesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchFrames& out = ecs::getSingleton<MatchFrames>(w);
    out.frames = {};
    Arena* arena = getMatchStage(w).arena.get();
    if (arena == nullptr || getMatchState(w).phase != MatchPhase::Play) {
        return;
    }
    w.query<MatchPlayer, BotBrain>().each([&](ecs::Entity, const MatchPlayer& mp, BotBrain& brain) {
        out.frames[mp.player] = thinkBot(arena->world, brain, ctx.dt);
    });
}

void updateMatchPhaseSystem(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    getPhaseRow(s.phase).tick(w, ctx);
    changePhases(w);
    // Edges (a press, a stick flick) are against the input of the tick before, whatever the
    // phase: a button held through a phase change is not a press in the next phase.
    forEachSeat(w, [&](MatchPlayer& mp) { mp.lastFrame = ctx.getInput(mp.player); });
    ecs::getSingleton<MatchCommands>(w).count = 0; // a command is for one tick, whatever the phase
}

} // namespace nuts_bolts::game
