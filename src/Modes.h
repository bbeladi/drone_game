#ifndef MODES_H
#define MODES_H

#include <cstdint>
#include <string>
#include "Simulation.h"

// Scripted player used by --selftest. It decides only from simulation state,
// so it is deterministic and exercises placement, upgrades, Kamikaze
// activation, rounds, splitting bosses, and the economy.
class AutoBot {
public:
    void act(Simulation& sim);
private:
    std::vector<Vector2> spots_;
    size_t nextSpot_ = 0;
    int order_ = 0;
};

// Headless: plays the same seeded game at 1/2/4/8 threads, grid and brute
// force, and checks that every final checksum matches (grid and brute force
// are bit-identical too). Writes round_log.csv + selftest.replay (Hard) or
// round_log_<mode>.csv + selftest_<mode>.replay (Calm / Warfare).
int runSelfTest(uint64_t seed, int ticks, cfg::Difficulty difficulty = cfg::Difficulty::Hard);

// "calm" / "hard" / "warfare" (case-insensitive) -> difficulty; false if unknown.
bool parseDifficulty(const char* text, cfg::Difficulty& out);

// Headless: replays a recorded game at 1/2/4/8 threads and compares checksums.
int runReplay(const std::string& file);

bool saveReplay(const Simulation& sim, const std::string& file);
bool writeRoundLogCsv(const Simulation& sim, const std::string& file);

#endif
