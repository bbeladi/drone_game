#include "WaveManager.h"
#include "Config.h"
#include "utils.h"

#include <algorithm>

float WaveManager::hpMultiplier(int round) {
    const float r = static_cast<float>(round - 1);
    return 1.0f + cfg::kHpGrowthLinear * r + cfg::kHpGrowthQuad * r * r;
}

float WaveManager::speedMultiplier(int round) {
    return std::min(1.0f + cfg::kSpeedGrowth * static_cast<float>(round - 1), cfg::kSpeedGrowthMax);
}

std::vector<SpawnEvent> WaveManager::generate(int round, uint64_t seed, int numPaths) {
    std::vector<SpawnEvent> ev;
    uint64_t salt = 0;
    auto pickPath = [&]() {
        return static_cast<uint8_t>(hashRandom(seed, 0x57A5EULL + round, ++salt, 9) % static_cast<uint64_t>(numPaths));
    };
    auto push = [&](float seconds, int type, uint8_t path) {
        ev.push_back({static_cast<int>(seconds / cfg::kSimDt), static_cast<uint8_t>(type), path});
    };

    const float interval = std::max(cfg::kSpawnIntervalMin,
                                    cfg::kSpawnIntervalStart - cfg::kSpawnIntervalPerRound * (round - 1));

    // Basic drones: a steady stream that defines the round length.
    const int basics = cfg::kBasicBase + cfg::kBasicPerRound * round;
    for (int k = 0; k < basics; ++k) push(k * interval, cfg::ENEMY_BASIC, pickPath());
    const float total = basics * interval;

    // Fast scouts: second part of the round.
    if (round >= cfg::kFastStartRound) {
        const int n = cfg::kFastBase + cfg::kFastPerRound * (round - cfg::kFastStartRound);
        for (int k = 0; k < n; ++k) push(total * 0.3f + k * interval * 0.7f, cfg::ENEMY_FAST, pickPath());
    }
    // Armored tanks: spaced out from mid-round.
    if (round >= cfg::kArmoredStartRound) {
        const int n = 1 + static_cast<int>(cfg::kArmoredPerRound * (round - cfg::kArmoredStartRound));
        for (int k = 0; k < n; ++k) push(total * 0.5f + k * interval * 1.5f, cfg::ENEMY_ARMORED, pickPath());
    }
    // Swarm bursts: groups of many small drones.
    if (round >= cfg::kSwarmStartRound) {
        const int groups = 1 + (round - cfg::kSwarmStartRound) / cfg::kSwarmGroupEveryRounds;
        const int size = cfg::kSwarmGroupBase + cfg::kSwarmGroupPerRound * round;
        for (int g = 0; g < groups; ++g) {
            const float t0 = total * (g + 1) / (groups + 1);
            const uint8_t path = pickPath();
            for (int k = 0; k < size; ++k) push(t0 + k * cfg::kSwarmBurstInterval, cfg::ENEMY_SWARM, path);
        }
    }
    // Bosses every kBossEvery rounds, after the stream.
    if (round % cfg::kBossEvery == 0) {
        const int n = round / cfg::kBossEvery;
        for (int k = 0; k < n; ++k) push(total + 2.0f + k * 3.0f, cfg::ENEMY_BOSS, pickPath());
    }

    std::stable_sort(ev.begin(), ev.end(),
                     [](const SpawnEvent& a, const SpawnEvent& b) { return a.tickOffset < b.tickOffset; });
    return ev;
}
