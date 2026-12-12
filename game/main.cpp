#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "app/app_config.hpp"
#include "app/cli_modes.hpp"
#include "app/window_loop.hpp"
#include "core/types.hpp"
#include "match/match.hpp"

// The command line: picks a mode in game/app/ and hands it the parsed options.
namespace {

using namespace prosthetic::app;

int usage() {
    std::fprintf(
        stderr,
        "usage: prosthetic_olympics [--assets DIR] [--bots-only | --bench] [--seed N] [--rounds 1-3] "
        "[--touch]\n"
        "                           [--screenshot FILE.bmp [--frame N] [--brief] | --record DIR]\n"
        "       prosthetic_olympics --demo [--video FILE] [--seed N] [--rounds 1-3]\n"
        "                           the person's match played by itself; --video writes raw RGB24\n"
        "                           1280x720 frames at 30 fps (for ffmpeg) and exits after the match\n"
        "       prosthetic_olympics --headless-ticks N     sandbox script, prints the state hash\n"
        "       prosthetic_olympics --replay FILE.porec     watch a saved input log re-simulate\n"
        "       prosthetic_olympics --headless-match SEED [--save-records DIR]\n"
        "                           bots-only match: prints scores and hash, saves input logs\n"
        "       prosthetic_olympics --verify-replay FILE.porec  re-simulate, compare every tick's hash\n"
        "       prosthetic_olympics --profile-match SEED    time a bots-only match tick by tick\n"
        "       with --bots-only, --record DIR saves --frames N frames (default 480) from --frame on\n");
    return 2;
}

// usage() after saying which argument was wrong: numbers are whole and 1 or more (seed 0 is not
// a seed), and the flags that take a value need one.
int badArgument(const char* arg) {
    std::fprintf(stderr, "bad argument: %s (numbers are whole and 1 or more)\n",
                 arg != nullptr ? arg : "(missing)");
    return usage();
}

bool parsePositive(const char* s, prosthetic::u64& out) {
    if (s == nullptr || *s < '0' || *s > '9') {
        return false; // also rejects signs and leading whitespace
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0' || v == 0) {
        return false;
    }
    out = static_cast<prosthetic::u64>(v);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    // Headless runs never read data files: they must hash the same on every machine.
    if (argc == 3 && std::strcmp(argv[1], "--headless-ticks") == 0) {
        prosthetic::u64 ticks = 0;
        return parsePositive(argv[2], ticks) ? runHeadless(ticks) : badArgument(argv[2]);
    }
    if ((argc == 3 || argc == 5) && std::strcmp(argv[1], "--headless-match") == 0) {
        prosthetic::u64 seed = 0;
        const bool records = argc == 5 && std::strcmp(argv[3], "--save-records") == 0;
        if (!parsePositive(argv[2], seed)) {
            return badArgument(argv[2]);
        }
        if (argc == 5 && !records) {
            return badArgument(argv[3]);
        }
        return runHeadlessMatch(seed, records ? argv[4] : nullptr);
    }
    if (argc == 3 && std::strcmp(argv[1], "--profile-match") == 0) {
        prosthetic::u64 seed = 0;
        return parsePositive(argv[2], seed) ? runProfileMatch(seed) : badArgument(argv[2]);
    }
    if (argc == 3 && std::strcmp(argv[1], "--verify-replay") == 0) {
        return verifyReplay(argv[2]);
    }
    WindowedOptions opt;
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        const bool hasValue = i + 1 < argc;
        prosthetic::u64 n = 0;
        if (std::strcmp(a, "--assets") == 0 && hasValue) {
            opt.assetDir = argv[++i];
        } else if (std::strcmp(a, "--touch") == 0) {
            opt.touchOverlay = true;
        } else if (std::strcmp(a, "--bots-only") == 0) {
            opt.botsOnly = true;
        } else if (std::strcmp(a, "--bench") == 0) {
            opt.benchOnly = true;
        } else if (std::strcmp(a, "--demo") == 0) {
            opt.demo = true;
        } else if (std::strcmp(a, "--video") == 0 && hasValue) {
            opt.videoPath = argv[++i];
        } else if (std::strcmp(a, "--brief") == 0) {
            opt.briefShot = true;
        } else if (std::strcmp(a, "--seed") == 0 && hasValue && parsePositive(argv[i + 1], n)) {
            opt.seed = n;
            ++i;
        } else if (std::strcmp(a, "--rounds") == 0 && hasValue && parsePositive(argv[i + 1], n) &&
                   n <= prosthetic::game::kMaxRounds) {
            opt.rounds = static_cast<prosthetic::u32>(n);
            ++i;
        } else if (std::strcmp(a, "--record") == 0 && hasValue) {
            opt.recordDir = argv[++i];
        } else if (std::strcmp(a, "--frames") == 0 && hasValue && parsePositive(argv[i + 1], n) &&
                   n <= 36000) {
            opt.recordFrames = static_cast<int>(n);
            ++i;
        } else if (std::strcmp(a, "--replay") == 0 && hasValue) {
            opt.replayPath = argv[++i];
        } else if (std::strcmp(a, "--screenshot") == 0 && hasValue) {
            opt.screenshotPath = argv[++i];
        } else if (std::strcmp(a, "--frame") == 0 && hasValue && parsePositive(argv[i + 1], n) &&
                   n < 100000) {
            opt.screenshotFrame = static_cast<int>(n);
            ++i;
        } else {
            return badArgument(
                hasValue && a[0] == '-' && a[1] == '-' ? (std::string(a) + " " + argv[i + 1]).c_str() : a);
        }
    }
    if (opt.videoPath != nullptr && !opt.demo) {
        return usage(); // the video is of the demo match
    }
    if (opt.demo && (opt.benchOnly || opt.botsOnly || opt.briefShot || opt.replayPath != nullptr ||
                     opt.screenshotPath != nullptr || opt.recordDir != nullptr)) {
        return usage(); // the demo is the person's match, played through
    }
    if (opt.replayPath != nullptr && (opt.benchOnly || opt.botsOnly || opt.recordDir != nullptr)) {
        return usage(); // a replay plays what it recorded: no bench, no bots, no recording
    }
    if (opt.recordDir != nullptr && !opt.botsOnly) {
        opt.benchOnly = true; // touches drive player 1 on the bench
    }
    if (opt.briefShot && (opt.screenshotPath == nullptr || opt.benchOnly || opt.botsOnly)) {
        return usage(); // the event card is only on screen while the person's match waits
    }
    if (opt.screenshotPath != nullptr && !opt.benchOnly && !opt.briefShot && opt.replayPath == nullptr) {
        opt.botsOnly = true; // a scripted match: nobody to press anything
    }
    return runWindowed(opt);
}
