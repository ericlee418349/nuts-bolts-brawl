#include "app/game_screen.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string>

#include "blueprint/blueprint_code.hpp"
#include "ecs/singleton.hpp"
#include "replay/input_log.hpp"

namespace prosthetic::app {

using namespace game;

GameScreen::GameScreen(SDL_Renderer* r, const WindowedOptions& opt, const game::Tuning& tuning, u32 version)
    : view(r, static_cast<f32>(kWindowW), static_cast<f32>(kWindowH)) {
    tuningHash = hashTuning(tuning);
    tuningVersion = version;
    tickHz = tuning.physics.tickHz;
    if (opt.replayPath != nullptr) {
        InputLog log;
        std::string error;
        if (!loadInputLog(opt.replayPath, log, error)) {
            std::fprintf(stderr, "%s: %s\n", opt.replayPath, error.c_str());
            return; // nothing to show: runWindowed exits
        }
        tickHz = log.tuning.physics.tickHz;
        replay = std::make_unique<ReplayScreen>(r, static_cast<f32>(kWindowW), static_cast<f32>(kWindowH),
                                                std::move(log));
        return;
    }
    if (opt.benchOnly) {
        bench = std::make_unique<BuildBench>(tuning, kBenchPlayers);
        return;
    }
    MatchOptions mo;
    mo.players = kPlayers;
    mo.seed = opt.seed;
    mo.botsOnly = opt.botsOnly;
    mo.loop = opt.botsOnly;
    mo.rounds = opt.rounds;
    match = std::make_unique<MatchFlow>(tuning, mo);
}

void GameScreen::step(std::span<const InputFrame> frames) {
    if (replay != nullptr) {
        replay->step(1.0f / tickHz);
    } else if (match != nullptr) {
        match->step(frames);
    } else {
        bench->step(frames);
    }
}

void GameScreen::retune(const game::Tuning& saved, u32 version) {
    if (version == tuningVersion || replay != nullptr) {
        return;
    }
    tuningVersion = version;
    Tuning tuning = saved;
    if (tuning.physics.tickHz != tickHz) {
        std::fprintf(stderr, "tuning.json: physics.tickHz takes effect on the next start\n");
        tuning.physics.tickHz = tickHz;
    }
    const u64 h = hashTuning(tuning);
    if (h == tuningHash) { // saved without a change, or refused
        return;
    }
    tuningHash = h;
    if (match != nullptr) {
        match->retune(tuning);
        return;
    }
    std::array<BenchPlayer, kBenchPlayers> kept{};
    for (u32 p = 0; p < kBenchPlayers; ++p) {
        kept[p] = *bench->world.get<BenchPlayer>(bench->playerEntity(p));
    }
    bench = std::make_unique<BuildBench>(tuning, kBenchPlayers);
    for (u32 p = 0; p < kBenchPlayers; ++p) {
        bench->setDesign(p, kept[p].design);
    }
}

void GameScreen::handle(const ScreenInput& in) {
    if (replay != nullptr) {
        return;
    }
    ClickZones& zones = match != nullptr ? view.zones : benchZones;
    zones.pointer = in.pointer;
    for (const ScreenInput::Click& c : in.clicks) {
        if (const std::optional<MatchCommand> command = zones.click(c.at, c.right)) {
            send(*command);
        }
    }
    if (in.remove) {
        if (const BenchPlayer* bp = personsBench()) {
            send(
                MatchCommand{MatchCommandKind::Bench, 0, BenchCommand{BenchCommandKind::Remove, bp->cursor}});
        }
    }
    if (in.copy || in.paste) {
        shareBlueprint(in.copy);
    }
    if (in.browse != 0 && match != nullptr && match->state().phase == MatchPhase::Brief) {
        const BriefOptions options = briefOptions(match->world, kHumanSeat);
        const int choice = static_cast<int>(match->player(kHumanSeat).choice) + in.browse;
        if (options.count > 0) {
            send(MatchCommand{MatchCommandKind::Choose,
                              static_cast<u8>(std::clamp(choice, 0, static_cast<int>(options.count) - 1))});
        }
    }
    if (in.confirm && match != nullptr) {
        const MatchPhase phase = match->state().phase;
        if (phase == MatchPhase::Brief || phase == MatchPhase::Build) {
            send(MatchCommand{MatchCommandKind::Ready});
        } else if (phase == MatchPhase::Final || phase == MatchPhase::Awards ||
                   phase == MatchPhase::Highlight) {
            send(MatchCommand{MatchCommandKind::Continue});
        }
    }
}

void GameScreen::send(const game::MatchCommand& c) {
    if (match != nullptr) {
        match->command(c);
    } else if (bench != nullptr && c.kind == game::MatchCommandKind::Bench) {
        bench->command(game::kHumanSeat, c.bench);
    }
}

// Ctrl+C / Ctrl+V on the bench: the design's blueprint code to or from the system clipboard.
void GameScreen::shareBlueprint(bool copy) {
    game::BuildBench* b = match != nullptr ? match->stage().bench.get() : bench.get();
    const BenchPlayer* bp = personsBench();
    if (b == nullptr || bp == nullptr) {
        return;
    }
    BenchCommand c{BenchCommandKind::Note};
    if (copy) {
        const std::string code = encodeBlueprint(bp->design);
        c.arg = static_cast<u8>(SDL_SetClipboardText(code.c_str()) ? BenchMessage::Copied
                                                                   : BenchMessage::BadCode);
    } else {
        char* text = SDL_GetClipboardText();
        const u32 maxParts = static_cast<u32>(ecs::singleton<BenchSettings>(b->world).tuning.maxParts);
        const DecodedBlueprint decoded = decodeBlueprint(text != nullptr ? text : "", maxParts);
        SDL_free(text);
        if (decoded.error == CodeError::None) {
            c.kind = BenchCommandKind::Load;
            c.design = decoded.design;
        } else {
            c.arg = static_cast<u8>(BenchMessage::BadCode);
        }
    }
    send(MatchCommand{MatchCommandKind::Bench, 0, c});
}

const game::BenchPlayer* GameScreen::personsBench() {
    game::BuildBench* b = match != nullptr ? match->stage().bench.get() : bench.get();
    return b != nullptr ? b->world.get<game::BenchPlayer>(b->playerEntity(game::kHumanSeat)) : nullptr;
}

void GameScreen::render(SDL_Renderer* r, f32 alpha, f32 frameSeconds, const game::Theme& theme) {
    if (replay != nullptr) {
        replay->render(theme, alpha);
    } else if (match != nullptr) {
        view.render(*match, theme, alpha, frameSeconds);
    } else {
        benchZones.clear();
        pane.render(r, *bench, game::kHumanSeat,
                    SDL_FRect{0.0f, 0.0f, static_cast<f32>(kWindowW), static_cast<f32>(kWindowH)}, alpha,
                    theme, benchZones, game::BenchHeader{"組裝台"});
    }
}

} // namespace prosthetic::app
