#include "Modes.h"

#ifdef _OPENMP
#include <omp.h>
#endif

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace cfg;

namespace {
void setThreads(int n) {
#ifdef _OPENMP
    omp_set_num_threads(n);
#else
    (void)n;
#endif
}
}

// ------------------------------------------------------------------ bot

void AutoBot::act(Simulation& sim) {
    if (sim.phase == Phase::GAME_OVER || sim.tick % 30 != 0) return;
    if (spots_.empty()) {
        spots_ = sim.candidateSpots();
        std::reverse(spots_.begin(), spots_.end());   // build near the Core first
    }
    static const DroneType kPlan[] = {DRONE_GUNNER, DRONE_GUNNER, DRONE_MINER, DRONE_BOMB, DRONE_GUNNER,
                                      DRONE_KAMIKAZE, DRONE_BOMB, DRONE_GUNNER, DRONE_MINER, DRONE_BOMB};
    const int planLen = static_cast<int>(sizeof(kPlan) / sizeof(kPlan[0]));

    for (const PlacedDrone& d : sim.drones)
        if (d.type == DRONE_KAMIKAZE && d.kState == KAMI_IDLE && sim.enemies.size() > 20) {
            Command c; c.type = CMD_ACTIVATE; c.a = d.id; sim.queue(c);
        }

    const DroneType want = kPlan[order_ % planLen];
    if (sim.crystals >= kDrones[want].cost && nextSpot_ < spots_.size()) {
        Command c; c.type = CMD_PLACE; c.a = want; c.x = spots_[nextSpot_].x; c.y = spots_[nextSpot_].y;
        sim.queue(c);
        ++nextSpot_;
        ++order_;
    } else if (sim.drones.size() >= 6) {
        for (const PlacedDrone& d : sim.drones) {
            if (d.type == DRONE_KAMIKAZE) continue;
            const int path = static_cast<int>(d.id % kUpgrades[d.type].pathCount);
            const int cost = upgrade::nextTierCost(d.type, d.tiers, path);
            if (cost >= 0 && sim.crystals >= cost + 60) {
                Command c; c.type = CMD_UPGRADE; c.a = d.id; c.b = path; sim.queue(c);
                break;
            }
        }
    }
    if (sim.phase == Phase::BUILD) {
        Command c; c.type = CMD_START_ROUND; sim.queue(c);
    }
}

// --------------------------------------------------------------- self-test

int runSelfTest(uint64_t seed, int ticks) {
    std::printf("Self-test: bot game, seed %llu, %d ticks (%.0f s of game time)\n",
                static_cast<unsigned long long>(seed), ticks, ticks * kSimDt);
    bool ok = true;
    uint64_t reference = 0;   // grid @ 1 thread; every other run must match it
    for (int mode = 0; mode < 2; ++mode) {
        const bool grid = (mode == 0);
        for (int threads : {1, 2, 4, 8}) {
            setThreads(threads);
            Simulation sim;
            sim.newGame(seed);
            sim.useGrid = grid;
            AutoBot bot;
            double total = 0.0;
            int peak = 0;
            for (int t = 0; t < ticks; ++t) {
                bot.act(sim);
                sim.step();
                total += sim.lastStepMs;
                peak = std::max(peak, sim.totalDroneCount());
            }
            const uint64_t h = sim.checksum();
            if (grid && threads == 1) reference = h;
            const bool match = (h == reference);
            ok = ok && match;
            std::printf("  %-5s threads=%d  round %2d  score %6d  peak drones %5d  avg step %7.3f ms  checksum %016llx %s\n",
                        grid ? "grid" : "brute", threads, sim.round(), sim.stats.score, peak, total / ticks,
                        static_cast<unsigned long long>(h), match ? "OK" : "MISMATCH");
            if (grid && threads == 1) {
                writeRoundLogCsv(sim, "round_log.csv");
                saveReplay(sim, "selftest.replay");
                std::printf("    round  spawned   total_hp   hp_mul  score  cleared\n");
                for (const RoundRecord& r : sim.roundLog)
                    std::printf("    %5d  %7d  %9.0f   %6.2f  %5d  %s\n", r.round, r.enemiesSpawned,
                                r.totalEnemyHp, r.hpMultiplier, r.score, r.cleared ? "yes" : "no");
            }
        }
    }
    std::printf("%s\n", ok ? "PASS: deterministic across thread counts (grid and brute force)"
                           : "FAIL: checksum mismatch");
    return ok ? 0 : 2;
}

// ------------------------------------------------------------------ replay

bool saveReplay(const Simulation& sim, const std::string& file) {
    std::ofstream out(file);
    if (!out) return false;
    out << "# swarm_commander replay v1\n";
    out << "seed " << sim.seed << "\n";
    out << "ticks " << sim.tick << "\n";
    out << "checksum " << sim.checksum() << "\n";
    char buf[160];
    for (const Command& c : sim.commandLog) {
        std::snprintf(buf, sizeof(buf), "cmd %llu %d %d %d %.9g %.9g\n",
                      static_cast<unsigned long long>(c.tick), c.type, c.a, c.b, c.x, c.y);
        out << buf;
    }
    return static_cast<bool>(out);
}

int runReplay(const std::string& file) {
    std::ifstream in(file);
    if (!in) { std::fprintf(stderr, "Cannot open replay %s\n", file.c_str()); return 1; }
    uint64_t seed = 0, ticks = 0, recorded = 0;
    std::vector<Command> cmds;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string key;
        ss >> key;
        if (key == "seed") ss >> seed;
        else if (key == "ticks") ss >> ticks;
        else if (key == "checksum") ss >> recorded;
        else if (key == "cmd") {
            Command c;
            int type = 0;
            ss >> c.tick >> type >> c.a >> c.b >> c.x >> c.y;
            c.type = static_cast<uint8_t>(type);
            cmds.push_back(c);
        }
    }
    std::printf("Replay %s: seed %llu, %llu ticks, %zu commands\n", file.c_str(),
                static_cast<unsigned long long>(seed), static_cast<unsigned long long>(ticks), cmds.size());
    bool ok = true;
    for (int threads : {1, 2, 4, 8}) {
        setThreads(threads);
        Simulation sim;
        sim.newGame(seed);
        size_t next = 0;
        for (uint64_t t = 0; t < ticks; ++t) {
            while (next < cmds.size() && cmds[next].tick == t) sim.queue(cmds[next++]);
            sim.step();
        }
        const uint64_t h = sim.checksum();
        const bool match = (h == recorded);
        ok = ok && match;
        std::printf("  threads=%d  round %d  score %d  core %.0f  checksum %llu %s\n", threads, sim.round(),
                    sim.stats.score, sim.core.health, static_cast<unsigned long long>(h),
                    match ? "matches recording" : "MISMATCH");
    }
    std::printf("%s\n", ok ? "PASS: replay identical at 1/2/4/8 threads" : "FAIL");
    return ok ? 0 : 2;
}

bool writeRoundLogCsv(const Simulation& sim, const std::string& file) {
    std::ofstream out(file);
    if (!out) return false;
    out << "round,enemies_spawned,total_enemy_hp,hp_multiplier,speed_multiplier,score,crystals,enemies_destroyed,core_health,cleared\n";
    for (const RoundRecord& r : sim.roundLog)
        out << r.round << ',' << r.enemiesSpawned << ',' << r.totalEnemyHp << ',' << r.hpMultiplier << ','
            << r.speedMultiplier << ',' << r.score << ',' << r.crystals << ',' << r.enemiesDestroyed << ','
            << r.coreHealth << ',' << (r.cleared ? 1 : 0) << '\n';
    return static_cast<bool>(out);
}
