#include "app/game_screen.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string>

#include "blueprint/blueprint_code.hpp"
#include "ecs/singleton.hpp"
#include "replay/input_log.hpp"

namespace nuts_bolts::app {

using namespace game;

GameScreen::GameScreen(SDL_Renderer* r, const WindowedOptions& opt, const game::Tuning& tuning, u32 version)
    : view(r, static_cast<f32>(kWindowWidth), static_cast<f32>(kWindowHeight)) {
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
        replay = std::make_unique<ReplayScreen>(r, static_cast<f32>(kWindowWidth),
                                                static_cast<f32>(kWindowHeight), std::move(log));
        return;
    }
    if (opt.isBenchOnly) {
        bench = std::make_unique<BuildBench>(tuning, kBenchPlayers);
        return;
    }
    MatchOptions mo;
    mo.playerCount = kPlayers;
    mo.seed = opt.seed;
    mo.isBotsOnly = opt.isBotsOnly;
    mo.isLooping = opt.isBotsOnly;
    mo.rounds = opt.rounds;
    mo.peopleCount = opt.peopleCount;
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
        kept[p] = *bench->world.get<BenchPlayer>(bench->getPlayerEntity(p));
    }
    bench = std::make_unique<BuildBench>(tuning, kBenchPlayers);
    for (u32 p = 0; p < kBenchPlayers; ++p) {
        bench->setDesign(p, kept[p].design);
    }
}

void GameScreen::seatGamepads(InputContext& input) {
    if (match == nullptr || match->peopleCount() < 2) {
        return;
    }
    for (u32 p = 1; p < match->peopleCount(); ++p) {
        bool hasPad = false;
        for (u8 slot = 0; slot < 8; ++slot) {
            hasPad = hasPad || findPadPlayer(input, slot) == static_cast<int>(p);
        }
        for (u32 n = 0; !hasPad; ++n) {
            const int slot = findConnectedPad(input, n);
            if (slot < 0) {
                break;
            }
            if (findPadPlayer(input, static_cast<u8>(slot)) <= 0) { // free, or 1P's spare
                bindGamepad(input, p, static_cast<u8>(slot));
                hasPad = true;
            }
        }
    }
}

void GameScreen::handleInput(const ScreenInput& in, InputContext& input) {
    if (replay != nullptr) {
        return;
    }
    seatGamepads(input);
    bool isConfirmed = in.isConfirmPressed;
    for (u8 slot = 0; slot < 8; ++slot) {
        if ((in.startedPads & (1u << slot)) == 0) {
            continue;
        }
        const int player = findPadPlayer(input, slot);
        const bool canJoin = match != nullptr && match->state().phase == MatchPhase::Brief &&
                             match->state().round == 0 && match->peopleCount() < match->playerCount() &&
                             (player <= 0); // a pad nobody plays, or 1P's spare one
        if (canJoin) {
            bindGamepad(input, match->peopleCount(), slot); // the seat the Join command is about to turn over
            sendCommand(MatchCommand{MatchCommandType::Join});
        } else if (player >= 0) {
            isConfirmed = true;
        }
    }
    ClickZones& zones = match != nullptr ? view.zones : benchZones;
    zones.pointer = in.pointer;
    for (const ScreenInput::Click& c : in.clicks) {
        if (const std::optional<MatchCommand> command = zones.click(c.position, c.isRight)) {
            sendCommand(*command);
        }
    }
    if (in.isRemovePressed) {
        if (const BenchPlayer* bp = findPersonBench()) {
            sendCommand(
                MatchCommand{MatchCommandType::Bench, 0, BenchCommand{BenchCommandType::Remove, bp->cursor}});
        }
    }
    if (in.isCopyPressed || in.isPastePressed) {
        shareBlueprint(in.isCopyPressed);
    }
    if (in.browse != 0 && match != nullptr && match->state().phase == MatchPhase::Brief) {
        const BriefOptions options = createBriefOptions(match->world, match->screenSeat());
        const int choice = static_cast<int>(match->getPlayer(match->screenSeat()).choiceIndex) + in.browse;
        if (options.count > 0) {
            sendCommand(
                MatchCommand{MatchCommandType::Choose,
                             static_cast<u8>(std::clamp(choice, 0, static_cast<int>(options.count) - 1))});
        }
    }
    if (isConfirmed && match != nullptr) {
        const MatchPhase phase = match->state().phase;
        if (phase == MatchPhase::Brief || phase == MatchPhase::Build) {
            sendCommand(MatchCommand{MatchCommandType::Ready});
        } else if (phase == MatchPhase::Final || phase == MatchPhase::Awards ||
                   phase == MatchPhase::Highlight) {
            sendCommand(MatchCommand{MatchCommandType::Continue});
        }
    }
}

void GameScreen::sendCommand(const game::MatchCommand& c) {
    if (match != nullptr) {
        match->pushCommand(c);
    } else if (bench != nullptr && c.type == game::MatchCommandType::Bench) {
        bench->pushCommand(game::kHumanSeat, c.bench);
    }
}

// Ctrl+C / Ctrl+V on the bench: the design's blueprint code to or from the system clipboard.
void GameScreen::shareBlueprint(bool shouldCopy) {
    game::BuildBench* b = match != nullptr ? match->stage().bench.get() : bench.get();
    const BenchPlayer* bp = findPersonBench();
    if (b == nullptr || bp == nullptr) {
        return;
    }
    BenchCommand c{BenchCommandType::Note};
    if (shouldCopy) {
        const std::string code = encodeBlueprint(bp->design);
        c.arg = static_cast<u8>(SDL_SetClipboardText(code.c_str()) ? BenchMessage::Copied
                                                                   : BenchMessage::BadCode);
    } else {
        char* text = SDL_GetClipboardText();
        const u32 maxParts = static_cast<u32>(ecs::getSingleton<BenchSettings>(b->world).tuning.maxParts);
        const DecodedBlueprint decoded = decodeBlueprint(text != nullptr ? text : "", maxParts);
        SDL_free(text);
        if (decoded.error == CodeError::None) {
            c.type = BenchCommandType::Load;
            c.design = decoded.design;
        } else {
            c.arg = static_cast<u8>(BenchMessage::BadCode);
        }
    }
    sendCommand(MatchCommand{MatchCommandType::Bench, 0, c});
}

const game::BenchPlayer* GameScreen::findPersonBench() {
    game::BuildBench* b = match != nullptr ? match->stage().bench.get() : bench.get();
    const u8 seat = match != nullptr ? match->screenSeat() : game::kHumanSeat;
    return b != nullptr ? b->world.get<game::BenchPlayer>(b->getPlayerEntity(seat)) : nullptr;
}

void GameScreen::render(SDL_Renderer* r, f32 alpha, f32 frameSeconds, const game::Theme& theme) {
    if (replay != nullptr) {
        replay->render(theme, alpha);
    } else if (match != nullptr) {
        view.render(*match, theme, alpha, frameSeconds);
    } else {
        benchZones.clear();
        pane.render(r, *bench, game::kHumanSeat,
                    SDL_FRect{0.0f, 0.0f, static_cast<f32>(kWindowWidth), static_cast<f32>(kWindowHeight)},
                    alpha, theme, benchZones, game::BenchHeader{"組裝台"});
    }
}

} // namespace nuts_bolts::app
