#ifndef WAVE_MANAGER_H
#define WAVE_MANAGER_H

#include <cstdint>
#include <vector>

struct SpawnEvent {
    int tickOffset;   // ticks after the round starts
    uint8_t type;     // cfg::EnemyType
    uint8_t path;     // path index
};

// Builds each round's spawn schedule from (round, seed). It's deterministic and
// all numbers come from Config.h.
class WaveManager {
public:
    static std::vector<SpawnEvent> generate(int round, uint64_t seed, int numPaths);
    static float hpMultiplier(int round);
    static float speedMultiplier(int round);
};

#endif
