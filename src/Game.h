#ifndef GAME_H
#define GAME_H

#include <cstdint>

#include "Difficulty.h"

struct GameOptions {
    uint64_t seed = 12345;
    bool seedGiven = false;    // false -> each new game gets a fresh random seed
    int threads = 0;           // 0 -> all logical cores
    bool noGrid = false;
    bool benchmark = false;    // run the benchmark instead of the menu
    int benchFrames = 240;     // measured frames per benchmark configuration
    bool benchAutoClose = false;
    const char* screenshot = nullptr;   // save a PNG of the window after ~2 s, then quit
    cfg::Difficulty difficulty = cfg::Difficulty::Hard;   // --difficulty: preselected mode (and --preview play)
    const char* preview = nullptr;      // "difficulty" or "play": open straight on that screen
    int previewRound = 6;               // "play" preview: bot plays until this round is underway
    float previewSeconds = 7.0f;        // ...for this many seconds of game time
};

// Opens the window and runs the menu/game loop (or the benchmark). Returns the exit code.
int runGame(const GameOptions& options);

#endif
