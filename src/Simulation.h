#ifndef SIMULATION_H
#define SIMULATION_H

#include <cstdint>
#include <vector>

#include "CommandBase.h"
#include "Config.h"
#include "EnergyCrystal.h"
#include "Map.h"
#include "ScoreManager.h"
#include "SpatialGrid.h"
#include "Swarm.h"
#include "Upgrade.h"
#include "WaveManager.h"

enum class Phase { BUILD, ROUND, GAME_OVER };
enum KamikazeState : uint8_t { KAMI_IDLE, KAMI_ARMED, KAMI_DIVING };

struct PlacedDrone {
    int id = 0;
    cfg::DroneType type = cfg::DRONE_GUNNER;
    Vector2 pos;
    int tiers[cfg::kMaxUpgradePaths] = {0, 0, 0};
    int spent = 0;            // total crystals paid (cost + upgrades)
    float cooldown = 0.0f;
    float aim = 0.0f;         // last firing angle (rendering)
    DroneStats stats;
    float minedThisPhase = 0.0f;   // Miner: produced this phase (capped at storage)
    int depositedThisPhase = 0;
    uint8_t kState = KAMI_IDLE;
    int kTargetId = -1;
    bool dead = false;
};

enum ProjectileKind : uint8_t { PROJ_BULLET, PROJ_SHELL };

struct Projectile {
    uint8_t kind = PROJ_BULLET;
    Vector2 pos, vel, target, origin;
    float speed = 0, life = 0, damage = 0, blast = 0;
    int pierce = 1, hitCount = 0;
    int hitIds[cfg::kMaxPierce] = {};
};

struct Explosion   { Vector2 pos; float radius, damage; int killId; };
struct ExplosionFx { Vector2 pos; float radius, age; };

enum CommandType : uint8_t { CMD_PLACE, CMD_SELL, CMD_UPGRADE, CMD_ACTIVATE, CMD_START_ROUND };

// Player actions. They're applied at the start of the next tick and logged
// with that tick, so a game can be replayed exactly.
struct Command {
    uint64_t tick = 0;
    uint8_t type = CMD_START_ROUND;
    int a = 0;        // PLACE: drone type | SELL/UPGRADE/ACTIVATE: drone id
    int b = 0;        // UPGRADE: path index
    float x = 0, y = 0;
};

// Per-round record for the "difficulty increases each round" gameplay check.
struct RoundRecord {
    int round;
    int enemiesSpawned;
    double totalEnemyHp;
    float hpMultiplier, speedMultiplier;
    int score, crystals, enemiesDestroyed;
    float coreHealth;
    bool cleared;
};

// Deterministic game simulation. See CLAUDE.md "Per-tick order".
class Simulation {
public:
    void newGame(uint64_t seed);
    void setupBenchmark(uint64_t seed, int totalDrones);
    void queue(const Command& c) { pending_.push_back(c); }
    void step();   // advances exactly one fixed tick (cfg::kSimDt)

    // --- queries for UI / bots ---
    bool canPlace(int type, const Vector2& p) const;
    int sellValue(const PlacedDrone& d) const;
    const PlacedDrone* findDrone(int id) const;
    int droneAt(const Vector2& p) const;     // drone id under p, or -1
    std::vector<Vector2> candidateSpots() const;  // valid build spots next to the paths
    int round() const { return stats.waveNumber; }
    int totalDroneCount() const { return enemies.size() + static_cast<int>(drones.size()); }
    int enemiesLeftToSpawn() const { return static_cast<int>(schedule_.size() - spawnCursor_); }
    uint64_t checksum() const;

    // --- state (read by the renderer) ---
    Map map;
    Swarm enemies;
    std::vector<PlacedDrone> drones;
    std::vector<Projectile> projectiles;
    std::vector<Explosion> pendingExplosions;   // applied next tick
    std::vector<ExplosionFx> explosionFx;       // visual only
    std::vector<EnergyCrystal> drops;           // visual only (crystals credited on kill)
    CommandBase core;
    ScoreManager stats;
    int crystals = 0;
    Phase phase = Phase::BUILD;
    uint64_t tick = 0;
    uint64_t seed = 0;
    bool useGrid = true;
    bool benchmark = false;
    double lastStepMs = 0.0;
    std::vector<Command> commandLog;
    std::vector<RoundRecord> roundLog;

private:
    template <class F> void forEnemiesInRadius(const Vector2& p, float r, F&& f) const;
    int firstEnemyInRange(const Vector2& p, float range) const;

    void applyCommand(const Command& c);
    void startRound();
    void endRound(bool cleared);
    void resetMiners();
    void spawnEnemy(int type, int pathIndex, float dist);

    // parallel phases
    void moveEnemies();
    void targetDrones();
    void updateProjectiles();
    void gatherSplash();
    // serial phase
    void resolve();

    SpatialGrid grid_;
    std::vector<Command> pending_;
    std::vector<SpawnEvent> schedule_;
    size_t spawnCursor_ = 0;
    uint64_t roundStartTick_ = 0;
    int nextEnemyId_ = 1, nextDroneId_ = 1;
    int roundSpawned_ = 0;
    double roundHp_ = 0.0;

    std::vector<int> droneTarget_;
    std::vector<Projectile> projNext_;
    std::vector<int> projHit_;     // enemy index hit this tick, -1 none, -2 shell arrived
    std::vector<uint8_t> keep_;
};

#endif
