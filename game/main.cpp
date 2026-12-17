#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "App/AppConfig.hpp"
#include "App/CliModes.hpp"
#include "App/WindowLoop.hpp"
#include "Core/Types.hpp"
#include "Match/MatchFlow.hpp"

// The command line: picks a mode in game/App/ and hands it the parsed options.
namespace {

using namespace nuts_bolts::app;

int PrintUsage() {
    std::fprintf(
        stderr,
        "usage: nuts_bolts [--assets DIR] [--bots-only | --bench] [--seed N] [--rounds 1-4] "
        "[--players 1-4] [--touch] [--mute]\n"
        "                           [--screenshot FILE.bmp [--frame N] [--brief] | --record DIR]\n"
        "       nuts_bolts --demo [--video FILE [--audio FILE.wav]] [--seed N] [--rounds 1-4]\n"
        "                           [--players 1-4]\n"
        "                           the people's match played by itself; --video writes raw RGB24\n"
        "                           1280x720 frames at 30 fps (for ffmpeg) and exits after the match;\n"
        "                           --audio writes its sound as a 48 kHz WAV to mux with it\n"
        "       nuts_bolts --headless-ticks N     sandbox script, prints the state hash\n"
        "       nuts_bolts --replay FILE.nbrec     watch a saved input log re-simulate\n"
        "       nuts_bolts --headless-match SEED [--save-records DIR]\n"
        "                           bots-only match: prints scores and hash, saves input logs\n"
        "       nuts_bolts --verify-replay FILE.nbrec  re-simulate, compare every tick's hash\n"
        "       nuts_bolts --profile-match SEED    time a bots-only match tick by tick\n"
        "       nuts_bolts --blueprint-codes       print the code of every built-in design\n"
        "       with --bots-only, --record DIR saves --frames N frames (default 480) from --frame on\n");
    return 2;
}

// PrintUsage() after saying which argument was wrong and why.
int ReportBadArgument(const char* arg, const char* why = "expected a whole number of 1 or more") {
    std::fprintf(stderr, "bad argument: %s (%s)\n", arg != nullptr ? arg : "(missing)", why);
    return PrintUsage();
}

// What an option that takes a value accepts, for the error message; null for an unknown option.
// Options without a value never fail, so they are not listed.
const char* FindValueRule(const char* option) {
    struct OptionRule {
        const char* option;
        const char* rule;
    };
    static constexpr std::array<OptionRule, 10> RULES{{
        {"--seed", "a whole number of 1 or more"},
        {"--rounds", "1 to 4"},
        {"--players", "1 to 4"},
        {"--frames", "1 to 36000"},
        {"--frame", "1 to 99999"},
        {"--assets", "a folder"},
        {"--record", "a folder"},
        {"--video", "a file"},
        {"--screenshot", "a file"},
        {"--replay", "a file"},
    }};
    for (const OptionRule& r : RULES) {
        if (std::strcmp(option, r.option) == 0) {
            return r.rule;
        }
    }
    return nullptr;
}

bool ParsePositive(const char* s, nuts_bolts::u64& out) {
    if (s == nullptr || *s < '0' || *s > '9') {
        return false; // also rejects signs and leading whitespace
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0' || v == 0) {
        return false;
    }
    out = static_cast<nuts_bolts::u64>(v);
    return true;
}

// The arguments without any "--assets DIR" pair, for the headless modes, which never read data
// files (they must hash the same on every machine) but should not reject a run because the
// folder came first.
struct HeadlessArgs {
    std::array<char*, 8> argv{};
    int argc = 0;
    bool hasDroppedAssets = false;
};
HeadlessArgs RemoveAssetsArgument(int argc, char** argv) {
    HeadlessArgs out;
    for (int i = 0; i < argc; ++i) {
        if (i > 0 && std::strcmp(argv[i], "--assets") == 0 && i + 1 < argc) {
            out.hasDroppedAssets = true;
            ++i;
            continue;
        }
        if (out.argc == static_cast<int>(out.argv.size())) {
            out.argc = -1; // too many to be a headless run: let the windowed parser complain
            return out;
        }
        out.argv[static_cast<std::size_t>(out.argc++)] = argv[i];
    }
    return out;
}

bool IsHeadless(const char* a) {
    return std::strcmp(a, "--headless-ticks") == 0 || std::strcmp(a, "--headless-match") == 0 ||
           std::strcmp(a, "--profile-match") == 0 || std::strcmp(a, "--verify-replay") == 0 ||
           std::strcmp(a, "--blueprint-codes") == 0;
}

} // namespace

int main(int rawArgc, char** rawArgv) {
    // Headless runs never read data files: they must hash the same on every machine.
    HeadlessArgs headless = RemoveAssetsArgument(rawArgc, rawArgv);
    const bool shouldRunHeadless = headless.argc >= 2 && IsHeadless(headless.argv[1]);
    if (shouldRunHeadless && headless.hasDroppedAssets) {
        std::fprintf(stderr, "note: %s ignores --assets and uses the built-in data\n", headless.argv[1]);
    }
    int argc = shouldRunHeadless ? headless.argc : rawArgc;
    char** argv = shouldRunHeadless ? headless.argv.data() : rawArgv;
    if (argc == 3 && std::strcmp(argv[1], "--headless-ticks") == 0) {
        nuts_bolts::u64 ticks = 0;
        return ParsePositive(argv[2], ticks) ? RunHeadless(ticks) : ReportBadArgument(argv[2]);
    }
    if ((argc == 3 || argc == 5) && std::strcmp(argv[1], "--headless-match") == 0) {
        nuts_bolts::u64 seed = 0;
        const bool isRecording = argc == 5 && std::strcmp(argv[3], "--save-records") == 0;
        if (!ParsePositive(argv[2], seed)) {
            return ReportBadArgument(argv[2]);
        }
        if (argc == 5 && !isRecording) {
            return ReportBadArgument(argv[3]);
        }
        return RunHeadlessMatch(seed, isRecording ? argv[4] : nullptr);
    }
    if (argc == 3 && std::strcmp(argv[1], "--profile-match") == 0) {
        nuts_bolts::u64 seed = 0;
        return ParsePositive(argv[2], seed) ? RunProfileMatch(seed) : ReportBadArgument(argv[2]);
    }
    if (argc == 3 && std::strcmp(argv[1], "--verify-replay") == 0) {
        return VerifyReplay(argv[2]);
    }
    if (argc == 2 && std::strcmp(argv[1], "--blueprint-codes") == 0) {
        return PrintBlueprintCodes();
    }
    WindowedOptions opt;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool hasValue = i + 1 < argc;
        nuts_bolts::u64 n = 0;
        if (std::strcmp(a, "--assets") == 0 && hasValue) {
            opt.assetDir = argv[++i];
        } else if (std::strcmp(a, "--touch") == 0) {
            opt.hasTouchOverlay = true;
        } else if (std::strcmp(a, "--bots-only") == 0) {
            opt.isBotsOnly = true;
        } else if (std::strcmp(a, "--bench") == 0) {
            opt.isBenchOnly = true;
        } else if (std::strcmp(a, "--demo") == 0) {
            opt.isDemo = true;
        } else if (std::strcmp(a, "--video") == 0 && hasValue) {
            opt.videoPath = argv[++i];
        } else if (std::strcmp(a, "--audio") == 0 && hasValue) {
            opt.audioPath = argv[++i];
        } else if (std::strcmp(a, "--mute") == 0) {
            opt.isMuted = true;
        } else if (std::strcmp(a, "--brief") == 0) {
            opt.isBriefShot = true;
        } else if (std::strcmp(a, "--seed") == 0 && hasValue && ParsePositive(argv[i + 1], n)) {
            opt.seed = n;
            ++i;
        } else if (std::strcmp(a, "--rounds") == 0 && hasValue && ParsePositive(argv[i + 1], n) &&
                   n <= nuts_bolts::game::MAX_ROUNDS) {
            opt.rounds = static_cast<nuts_bolts::u32>(n);
            ++i;
        } else if (std::strcmp(a, "--players") == 0 && hasValue && ParsePositive(argv[i + 1], n) &&
                   n <= nuts_bolts::app::PLAYERS) {
            opt.peopleCount = static_cast<nuts_bolts::u32>(n);
            ++i;
        } else if (std::strcmp(a, "--record") == 0 && hasValue) {
            opt.recordDir = argv[++i];
        } else if (std::strcmp(a, "--frames") == 0 && hasValue && ParsePositive(argv[i + 1], n) &&
                   n <= 36000) {
            opt.recordFrames = static_cast<int>(n);
            ++i;
        } else if (std::strcmp(a, "--replay") == 0 && hasValue) {
            opt.replayPath = argv[++i];
        } else if (std::strcmp(a, "--screenshot") == 0 && hasValue) {
            opt.screenshotPath = argv[++i];
        } else if (std::strcmp(a, "--frame") == 0 && hasValue && ParsePositive(argv[i + 1], n) &&
                   n < 100000) {
            opt.screenshotFrame = static_cast<int>(n);
            ++i;
        } else {
            const char* rule = FindValueRule(a);
            if (rule == nullptr) {
                return ReportBadArgument(a, "unknown option");
            }
            if (!hasValue) {
                return ReportBadArgument(a, "needs a value");
            }
            const std::string why = std::string("expected ") + rule;
            return ReportBadArgument((std::string(a) + " " + argv[i + 1]).c_str(), why.c_str());
        }
    }
    if (opt.audioPath != nullptr && opt.videoPath == nullptr) {
        return PrintUsage(); // the sound track goes with the video
    }
    if (opt.videoPath != nullptr && !opt.isDemo) {
        return PrintUsage(); // the video is of the demo match
    }
    if (opt.isDemo && (opt.isBenchOnly || opt.isBotsOnly || opt.isBriefShot || opt.replayPath != nullptr ||
                       opt.screenshotPath != nullptr || opt.recordDir != nullptr)) {
        return PrintUsage(); // the demo is the person's match, played through
    }
    if (opt.replayPath != nullptr && (opt.isBenchOnly || opt.isBotsOnly || opt.recordDir != nullptr)) {
        return PrintUsage(); // a replay plays what it recorded: no bench, no bots, no recording
    }
    if (opt.recordDir != nullptr && !opt.isBotsOnly) {
        opt.isBenchOnly = true; // touches drive player 1 on the bench
    }
    if (opt.isBriefShot && (opt.screenshotPath == nullptr || opt.isBenchOnly || opt.isBotsOnly)) {
        return PrintUsage(); // the contest card is only on screen while the person's match waits
    }
    if (opt.screenshotPath != nullptr && !opt.isBenchOnly && !opt.isBriefShot && opt.replayPath == nullptr) {
        opt.isBotsOnly = true; // a scripted match: nobody to press anything
    }
    return RunWindowed(opt);
}
