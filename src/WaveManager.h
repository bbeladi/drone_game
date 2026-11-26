#ifndef WAVE_MANAGER_H
#define WAVE_MANAGER_H

#include <cstdint>
#include <vector>

#include "Difficulty.h"

struct SpawnEvent {
    int tickOffset;   // ticks after the round starts
    uint8_t type;     // cfg::EnemyType
    uint8_t path;     // path index
};

// Builds each round's spawn schedule from (round, seed). It's deterministic and
// all numbers come from Config.h, scaled by the difficulty preset (Difficulty.h).
class WaveManager {
public:
    static std::vector<SpawnEvent> generate(int round, uint64_t seed, int numPaths,
                                            const cfg::DifficultySettings& diff);
    // Per-round growth only (difficulty roundScaling applied; base enemyHp/enemySpeed are not).
    static float hpMultiplier(int round, const cfg::DifficultySettings& diff);
    static float speedMultiplier(int round, const cfg::DifficultySettings& diff);
};

#endif
