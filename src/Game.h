#ifndef GAME_H
#define GAME_H

#include <cstdint>

struct GameOptions {
    uint64_t seed = 12345;
    bool seedGiven = false;    // false -> each new game gets a fresh random seed
    int threads = 0;           // 0 -> all logical cores
    bool noGrid = false;
    bool benchmark = false;    // run the benchmark instead of the menu
    int benchFrames = 240;     // measured frames per benchmark configuration
    bool benchAutoClose = false;
    const char* screenshot = nullptr;   // save a PNG of the window after ~2 s, then quit
};

// Opens the window and runs the menu/game loop (or the benchmark). Returns the exit code.
int runGame(const GameOptions& options);

#endif
