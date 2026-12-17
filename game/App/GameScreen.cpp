#include "App/GameScreen.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string>

#include "Blueprint/BlueprintCode.hpp"
#include "Ecs/Singleton.hpp"
#include "Replay/InputLog.hpp"

namespace nuts_bolts::app {

using namespace game;

GameScreen::GameScreen(SDL_Renderer* r, const WindowedOptions& opt, const game::Tuning& tuning, u32 version)
    : view(r, static_cast<f32>(WINDOW_WIDTH), static_cast<f32>(WINDOW_HEIGHT)) {
    tuningHash = HashTuning(tuning);
    tuningVersion = version;
    tickHz = tuning.physics.tickHz;
    if (opt.replayPath != nullptr) {
        InputLog log;
        std::string error;
        if (!LoadInputLog(opt.replayPath, log, error)) {
            std::fprintf(stderr, "%s: %s\n", opt.replayPath, error.c_str());
            return; // nothing to show: RunWindowed exits
        }
        tickHz = log.tuning.physics.tickHz;
        replay = std::make_unique<ReplayScreen>(r, static_cast<f32>(WINDOW_WIDTH),
                                                static_cast<f32>(WINDOW_HEIGHT), std::move(log));
        return;
    }
    if (opt.isBenchOnly) {
        bench = std::make_unique<BuildBench>(tuning, BENCH_PLAYERS);
        return;
    }
    MatchOptions mo;
    mo.playerCount = PLAYERS;
    mo.seed = opt.seed;
    mo.isBotsOnly = opt.isBotsOnly;
    mo.isLooping = opt.isBotsOnly;
    mo.rounds = opt.rounds;
    mo.peopleCount = opt.peopleCount;
    match = std::make_unique<MatchFlow>(tuning, mo);
}

void GameScreen::Step(std::span<const InputFrame> frames) {
    if (replay != nullptr) {
        replay->Step(1.0f / tickHz);
    } else if (match != nullptr) {
        match->Step(frames);
    } else {
        bench->Step(frames);
    }
}

void GameScreen::Retune(const game::Tuning& saved, u32 version) {
    if (version == tuningVersion || replay != nullptr) {
        return;
    }
    tuningVersion = version;
    Tuning tuning = saved;
    if (tuning.physics.tickHz != tickHz) {
        std::fprintf(stderr, "tuning.json: physics.tickHz takes effect on the next start\n");
        tuning.physics.tickHz = tickHz;
    }
    const u64 h = HashTuning(tuning);
    if (h == tuningHash) { // saved without a change, or refused
        return;
    }
    tuningHash = h;
    if (match != nullptr) {
        match->Retune(tuning);
        return;
    }
    std::array<BenchPlayer, BENCH_PLAYERS> kept{};
    for (u32 p = 0; p < BENCH_PLAYERS; ++p) {
        kept[p] = *bench->world.Get<BenchPlayer>(bench->GetPlayerEntity(p));
    }
    bench = std::make_unique<BuildBench>(tuning, BENCH_PLAYERS);
    for (u32 p = 0; p < BENCH_PLAYERS; ++p) {
        bench->SetDesign(p, kept[p].design);
    }
}

void GameScreen::SeatGamepads(InputContext& input) {
    if (match == nullptr || match->PeopleCount() < 2) {
        return;
    }
    for (u32 p = 1; p < match->PeopleCount(); ++p) {
        bool hasPad = false;
        for (u8 slot = 0; slot < 8; ++slot) {
            hasPad = hasPad || FindPadPlayer(input, slot) == static_cast<int>(p);
        }
        for (u32 n = 0; !hasPad; ++n) {
            const int slot = FindConnectedPad(input, n);
            if (slot < 0) {
                break;
            }
            if (FindPadPlayer(input, static_cast<u8>(slot)) <= 0) { // free, or 1P's spare
                BindGamepad(input, p, static_cast<u8>(slot));
                hasPad = true;
            }
        }
    }
}

void GameScreen::HandleInput(const ScreenInput& in, InputContext& input) {
    if (replay != nullptr) {
        return;
    }
    SeatGamepads(input);
    bool isConfirmed = in.isConfirmPressed;
    for (u8 slot = 0; slot < 8; ++slot) {
        if ((in.startedPads & (1u << slot)) == 0) {
            continue;
        }
        const int player = FindPadPlayer(input, slot);
        const bool canJoin = match != nullptr && match->State().phase == MatchPhase::Brief &&
                             match->State().round == 0 && match->PeopleCount() < match->PlayerCount() &&
                             (player <= 0); // a pad nobody plays, or 1P's spare one
        if (canJoin) {
            BindGamepad(input, match->PeopleCount(), slot); // the seat the Join request is about to turn over
            SendRequest(MatchRequest{MatchRequestType::Join});
        } else if (player >= 0) {
            isConfirmed = true;
        }
    }
    ClickZones& zones = match != nullptr ? view.zones : benchZones;
    zones.pointer = in.pointer;
    for (const ScreenInput::Click& c : in.clicks) {
        if (const std::optional<MatchRequest> request = zones.FindRequestAt(c.position, c.isRight)) {
            SendRequest(*request);
        }
    }
    if (in.isRemovePressed) {
        if (const BenchPlayer* bp = FindPersonBench()) {
            SendRequest(
                MatchRequest{MatchRequestType::Bench, 0, BenchCommand{BenchCommandType::Remove, bp->cursor}});
        }
    }
    if (in.isCopyPressed || in.isPastePressed) {
        ShareBlueprint(in.isCopyPressed);
    }
    if (in.browse != 0 && match != nullptr && match->State().phase == MatchPhase::Brief) {
        const BriefOptions options = CreateBriefOptions(match->world, match->ScreenSeat());
        const int choice = static_cast<int>(match->GetPlayer(match->ScreenSeat()).choiceIndex) + in.browse;
        if (options.count > 0) {
            SendRequest(
                MatchRequest{MatchRequestType::Choose,
                             static_cast<u8>(std::clamp(choice, 0, static_cast<int>(options.count) - 1))});
        }
    }
    if (isConfirmed && match != nullptr) {
        const MatchPhase phase = match->State().phase;
        if (phase == MatchPhase::Brief || phase == MatchPhase::Build) {
            SendRequest(MatchRequest{MatchRequestType::Ready});
        } else if (phase == MatchPhase::Final || phase == MatchPhase::Awards ||
                   phase == MatchPhase::Highlight) {
            SendRequest(MatchRequest{MatchRequestType::Continue});
        }
    }
}

void GameScreen::SendRequest(const game::MatchRequest& request) {
    if (match != nullptr) {
        match->PushRequest(request);
    } else if (bench != nullptr && request.type == game::MatchRequestType::Bench) {
        bench->PushCommand(game::HUMAN_SEAT, request.bench);
    }
}

// Ctrl+C / Ctrl+V on the bench: the design's blueprint code to or from the system clipboard.
void GameScreen::ShareBlueprint(bool shouldCopy) {
    game::BuildBench* b = match != nullptr ? match->Stage().bench.get() : bench.get();
    const BenchPlayer* bp = FindPersonBench();
    if (b == nullptr || bp == nullptr) {
        return;
    }
    BenchCommand c{BenchCommandType::Note};
    if (shouldCopy) {
        const std::string code = EncodeBlueprint(bp->design);
        c.arg = static_cast<u8>(SDL_SetClipboardText(code.c_str()) ? BenchMessage::Copied
                                                                   : BenchMessage::BadCode);
    } else {
        char* text = SDL_GetClipboardText();
        const u32 maxParts = static_cast<u32>(ecs::GetSingleton<BenchSettings>(b->world).tuning.maxParts);
        const DecodedBlueprint decoded = DecodeBlueprint(text != nullptr ? text : "", maxParts);
        SDL_free(text);
        if (decoded.error == CodeError::None) {
            c.type = BenchCommandType::Load;
            c.design = decoded.design;
        } else {
            c.arg = static_cast<u8>(BenchMessage::BadCode);
        }
    }
    SendRequest(MatchRequest{MatchRequestType::Bench, 0, c});
}

const game::BenchPlayer* GameScreen::FindPersonBench() {
    game::BuildBench* b = match != nullptr ? match->Stage().bench.get() : bench.get();
    const u8 seat = match != nullptr ? match->ScreenSeat() : game::HUMAN_SEAT;
    return b != nullptr ? b->world.Get<game::BenchPlayer>(b->GetPlayerEntity(seat)) : nullptr;
}

void GameScreen::Render(SDL_Renderer* r, f32 alpha, f32 frameSeconds, const game::Theme& theme) {
    if (replay != nullptr) {
        replay->Render(theme, alpha);
    } else if (match != nullptr) {
        view.Render(*match, theme, alpha, frameSeconds);
    } else {
        benchZones.Clear();
        pane.Render(r, *bench, game::HUMAN_SEAT,
                    SDL_FRect{0.0f, 0.0f, static_cast<f32>(WINDOW_WIDTH), static_cast<f32>(WINDOW_HEIGHT)},
                    alpha, theme, benchZones, game::BenchHeader{"組裝台"});
    }
}

} // namespace nuts_bolts::app
