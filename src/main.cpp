// Swarm Commander: entry point and command-line modes.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Game.h"
#include "Modes.h"
#include "SpriteAtlas.h"

namespace {
const char* argValue(int argc, char** argv, const char* name) {
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return argv[i + 1];
    return nullptr;
}
bool hasFlag(int argc, char** argv, const char* name) {
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], name) == 0) return true;
    return false;
}
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // logs appear immediately, even when redirected
    if (hasFlag(argc, argv, "--help") || hasFlag(argc, argv, "-h")) {
        std::printf(
            "swarm_commander [options]\n"
            "  --seed N          fixed map/game seed (default: random per game; 12345 for test modes)\n"
            "  --threads N       OpenMP threads (default: all logical cores)\n"
            "  --no-grid         start with brute-force sensing instead of the spatial grid\n"
            "  --selftest        headless: bot game at 1/2/4/8 threads, grid + brute force; checks determinism\n"
            "  --ticks N         ticks for --selftest (default 20000)\n"
            "  --replay FILE     headless: replay a recorded game at 1/2/4/8 threads and compare checksums\n"
            "  --benchmark       benchmark mode (1000/2500/5000 drones x 1/2/4/8 threads x grid/brute,\n"
            "                    max drones at 60 FPS); writes benchmark_results.csv\n"
            "  --bench-frames N  measured frames per benchmark configuration (default 240)\n"
            "  --bench-autoclose close the window when the benchmark finishes\n"
            "  --dump-atlas FILE write the pixel-art sprite sheet to a PNG (4x preview) and exit\n"
            "  --screenshot FILE (with --benchmark) save a screenshot after 2 s and exit\n");
        return 0;
    }

    if (const char* p = argValue(argc, argv, "--dump-atlas")) {
        const bool ok = sprites::dumpAtlasPng(p, 4);
        std::printf("%s sprite sheet preview to %s\n", ok ? "Wrote" : "FAILED to write", p);
        return ok ? 0 : 1;
    }

    GameOptions opt;
    if (const char* s = argValue(argc, argv, "--seed")) {
        opt.seed = std::strtoull(s, nullptr, 10);
        opt.seedGiven = true;
    }
    if (const char* t = argValue(argc, argv, "--threads")) opt.threads = std::atoi(t);
    opt.noGrid = hasFlag(argc, argv, "--no-grid");

    if (hasFlag(argc, argv, "--selftest")) {
        const char* t = argValue(argc, argv, "--ticks");
        return runSelfTest(opt.seed, t ? std::atoi(t) : 20000);
    }
    if (const char* file = argValue(argc, argv, "--replay")) return runReplay(file);

    opt.benchmark = hasFlag(argc, argv, "--benchmark");
    if (const char* f = argValue(argc, argv, "--bench-frames")) opt.benchFrames = std::atoi(f);
    opt.benchAutoClose = hasFlag(argc, argv, "--bench-autoclose");
    if (const char* s = argValue(argc, argv, "--screenshot")) opt.screenshot = s;
    return runGame(opt);
}
