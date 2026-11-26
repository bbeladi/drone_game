#ifndef CONFIG_H
#define CONFIG_H

// =============================================================================
//  BALANCE CONFIG: every tunable gameplay number lives here.
//  Rebuild after editing. All values are compile-time constants.
// =============================================================================

namespace cfg {

// ---------------------------------------------------------------- World / map
constexpr float kWorldW        = 1600.0f;   // world units (y points down)
constexpr float kWorldH        = 1000.0f;
constexpr float kSimDt         = 1.0f / 60.0f;  // fixed simulation step (s)
constexpr int   kMinPaths      = 1;         // enemy spawn points / paths per map
constexpr int   kMaxPaths      = 3;
constexpr int   kPathTurns     = 4;         // vertical legs per path
constexpr float kPathHalfWidth = 22.0f;
constexpr float kDroneRadius   = 18.0f;     // placed-drone footprint

// Home base (the Core): a square walled compound centered on Map::core.
// Paths enter through the gate in the bottom wall. The whole footprint is
// unbuildable. Interior layout/colors are in HomeBase.cpp.
constexpr float kBaseHalfSize    = 120.0f;  // half the side of the walled square
constexpr float kBaseGateOffsetX = 52.0f;   // gate center, x offset from the base center (+ = right)
constexpr float kBaseGateWidth   = 64.0f;   // opening in the bottom wall (> 2 * kPathHalfWidth)
constexpr float kBaseApproachGap = 56.0f;   // approach road runs this far below the bottom wall
constexpr float kBaseEntryDepth  = 46.0f;   // path ends this far inside the gate (enemies hit the base there)
constexpr float kGridCellSize  = 32.0f;     // spatial grid cell size

// ---------------------------------------------------------- Rules / economy
constexpr int   kStartingCrystals      = 300;
constexpr float kCoreMaxHealth         = 100.0f;
constexpr float kSellRefund            = 0.70f;  // fraction of total spent
constexpr int   kRoundBonusBase        = 100;    // crystals for clearing a round...
constexpr int   kRoundBonusPerRound    = 20;     // ...plus this x round number
constexpr int   kRoundClearScore       = 100;    // score x round number
constexpr bool  kAllowBuildDuringRound = true;   // place/upgrade/sell mid-round
constexpr int   kMaxUpgradedPaths      = 2;      // paths per drone that may be upgraded
constexpr int   kFastForwardSpeed      = 3;      // sim steps per tick when fast-forwarding
constexpr float kAutoStartDelay        = 3.0f;   // auto-start: build-phase seconds (sim time) before the next round

// ------------------------------------------------------------------- Drones
enum DroneType { DRONE_MINER, DRONE_GUNNER, DRONE_BOMB, DRONE_KAMIKAZE, DRONE_TYPE_COUNT };

struct DroneDef {
    const char* name;
    const char* description;
    int   cost;
    float range;            // targeting range (Kamikaze Factory: strike radius around its beacon)
    float damage;           // per bullet / per explosion (Kamikaze: direct hit; splash = damage * kFactorySplashFrac)
    float fireInterval;     // seconds between shots (Kamikaze Factory: seconds to build one drone)
    int   pierce;           // enemies a bullet can hit
    float blastRadius;      // Bomb / Kamikaze splash radius
    float projectileSpeed;  // bullet / shell / dive speed (units/s)
    float mineRate;         // Miner: crystals per second
    float storage;          // Miner: max crystals produced per phase
    float r, g, b;          // color
};

constexpr DroneDef kDrones[DRONE_TYPE_COUNT] = {
    // name        description                       cost range  dmg  intvl  prc blast speed  rate store  color
    {"Miner",    "Generates crystals over time",     150,   0.f,  0.f, 0.00f, 0,  0.f,   0.f, 1.5f, 40.f, 1.00f, 0.82f, 0.25f},
    {"Gunner",   "Fast single-target shots",         100, 150.f,  4.f, 0.25f, 1,  0.f, 900.f, 0.0f,  0.f, 0.30f, 0.80f, 1.00f},
    {"Bomb",     "Slow splash damage vs groups",     175, 170.f,  8.f, 1.40f, 0, 55.f, 420.f, 0.0f,  0.f, 1.00f, 0.55f, 0.20f},
    {"Kamikaze Factory", "Sends kamikaze drones to its beacon", 300, 130.f, 150.f, 6.00f, 0, 80.f, 500.f, 0.0f, 0.f, 0.85f, 0.35f, 1.00f},
};

// ----------------------------------------------------------------- Upgrades
// Each drone has 2-3 paths x 3 tiers. A tier applies up to two stat mods.
enum Stat {
    STAT_NONE,
    STAT_DAMAGE_MUL,     // damage *= v
    STAT_INTERVAL_MUL,   // fire interval *= v   (< 1 = faster)
    STAT_RANGE_ADD,      // range += v
    STAT_PIERCE_ADD,     // pierce += v
    STAT_BLAST_ADD,      // blast radius += v
    STAT_MINE_RATE_ADD,  // crystals/s += v
    STAT_STORAGE_ADD,    // storage += v
    STAT_CAPACITY_ADD    // Kamikaze Factory hangar slots += v
};
struct Mod     { Stat stat; float value; };
struct TierDef { const char* name; int cost; Mod a; Mod b; };

constexpr int kTiersPerPath    = 3;
constexpr int kMaxUpgradePaths = 3;
struct PathDef       { const char* name; TierDef tiers[kTiersPerPath]; };
struct DroneUpgrades { int pathCount; PathDef paths[kMaxUpgradePaths]; };

constexpr Mod NO_MOD = {STAT_NONE, 0.0f};

constexpr DroneUpgrades kUpgrades[DRONE_TYPE_COUNT] = {
    // Miner
    {2, {
        {"Deep Drill", {{"Faster Drill",  120, {STAT_MINE_RATE_ADD, 0.75f}, NO_MOD},
                        {"Twin Drills",   220, {STAT_MINE_RATE_ADD, 1.00f}, NO_MOD},
                        {"Plasma Core",   400, {STAT_MINE_RATE_ADD, 2.00f}, NO_MOD}}},
        {"Cargo Bay",  {{"Extra Bins",    100, {STAT_STORAGE_ADD, 25.f}, NO_MOD},
                        {"Cargo Pods",    180, {STAT_STORAGE_ADD, 40.f}, NO_MOD},
                        {"Vault Drone",   350, {STAT_STORAGE_ADD, 80.f}, {STAT_MINE_RATE_ADD, 0.5f}}}},
    }},
    // Gunner
    {3, {
        {"Rapid Fire",  {{"Oiled Gears",   90, {STAT_INTERVAL_MUL, 0.80f}, NO_MOD},
                         {"Twin Barrels", 180, {STAT_INTERVAL_MUL, 0.75f}, NO_MOD},
                         {"Minigun",      380, {STAT_INTERVAL_MUL, 0.60f}, NO_MOD}}},
        {"Long Barrel", {{"Scope",         80, {STAT_RANGE_ADD, 35.f}, {STAT_DAMAGE_MUL, 1.25f}},
                         {"Rail Barrel",  170, {STAT_RANGE_ADD, 40.f}, {STAT_DAMAGE_MUL, 1.30f}},
                         {"Railgun",      360, {STAT_RANGE_ADD, 60.f}, {STAT_DAMAGE_MUL, 1.60f}}}},
        {"Piercing",    {{"Hard Rounds",  100, {STAT_PIERCE_ADD, 1.f}, NO_MOD},
                         {"AP Rounds",    200, {STAT_PIERCE_ADD, 2.f}, {STAT_DAMAGE_MUL, 1.2f}},
                         {"Lance Rounds", 420, {STAT_PIERCE_ADD, 3.f}, {STAT_DAMAGE_MUL, 1.5f}}}},
    }},
    // Bomb
    {3, {
        {"Wide Payload",   {{"Shrapnel",     120, {STAT_BLAST_ADD, 15.f}, NO_MOD},
                            {"Cluster",      220, {STAT_BLAST_ADD, 20.f}, NO_MOD},
                            {"Carpet Bomb",  400, {STAT_BLAST_ADD, 35.f}, NO_MOD}}},
        {"Heavy Ordnance", {{"Dense Charge", 130, {STAT_DAMAGE_MUL, 1.4f}, NO_MOD},
                            {"HE Shells",    250, {STAT_DAMAGE_MUL, 1.5f}, NO_MOD},
                            {"Thermobaric",  480, {STAT_DAMAGE_MUL, 1.8f}, NO_MOD}}},
        {"Fast Loader",    {{"Auto Loader",  110, {STAT_INTERVAL_MUL, 0.80f}, NO_MOD},
                            {"Twin Racks",   210, {STAT_INTERVAL_MUL, 0.75f}, NO_MOD},
                            {"Bomb Bay",     420, {STAT_INTERVAL_MUL, 0.60f}, {STAT_RANGE_ADD, 30.f}}}},
    }},
    // Kamikaze Factory (range = beacon strike radius, interval = build time)
    {3, {
        {"Big Bang",      {{"Bigger Charge", 120, {STAT_BLAST_ADD, 20.f}, NO_MOD},
                           {"Shockwave",     220, {STAT_BLAST_ADD, 25.f}, NO_MOD},
                           {"Nova",          420, {STAT_BLAST_ADD, 40.f}, NO_MOD}}},
        {"Warhead",       {{"Dense Core",    150, {STAT_DAMAGE_MUL, 1.5f}, NO_MOD},
                           {"Shaped Charge", 280, {STAT_DAMAGE_MUL, 1.6f}, NO_MOD},
                           {"Annihilator",   520, {STAT_DAMAGE_MUL, 2.0f}, NO_MOD}}},
        {"Assembly Line", {{"Conveyor",      130, {STAT_INTERVAL_MUL, 0.80f}, NO_MOD},
                           {"Robot Arms",    250, {STAT_INTERVAL_MUL, 0.75f}, {STAT_RANGE_ADD, 40.f}},
                           {"Mega Plant",    480, {STAT_INTERVAL_MUL, 0.60f}, {STAT_CAPACITY_ADD, 2.f}}}},
    }},
};

// ------------------------------------------------------------------ Enemies
enum EnemyType { ENEMY_BASIC, ENEMY_FAST, ENEMY_ARMORED, ENEMY_SWARM, ENEMY_BOSS, ENEMY_TYPE_COUNT };

struct EnemyDef {
    const char* name;
    float hp, speed, armor, radius, coreDamage;
    int   drop;    // crystals dropped when destroyed
    int   score;
    float r, g, b;
};

constexpr EnemyDef kEnemies[ENEMY_TYPE_COUNT] = {
    // name        hp     speed  armor radius coreDmg drop score   color
    {"Drone",      10.f,   70.f, 0.f,   8.f,   1.f,    3,   10,  0.95f, 0.35f, 0.30f},
    {"Scout",       6.f,  140.f, 0.f,   6.f,   1.f,    4,   15,  1.00f, 0.90f, 0.30f},
    {"Tank",       45.f,   45.f, 3.f,  12.f,   3.f,   10,   40,  0.60f, 0.62f, 0.68f},
    {"Swarmling",   3.f,   95.f, 0.f,   4.f,   1.f,    1,    3,  1.00f, 0.45f, 0.75f},
    {"Boss",      900.f,   32.f, 4.f,  26.f,  25.f,  150,  500,  0.75f, 0.15f, 0.20f},
};
constexpr float kMaxEnemyRadius     = 26.0f;  // must be >= every radius above
constexpr float kArmorMinDamageFrac = 0.25f;  // armor never reduces a hit below this fraction
constexpr int   kBossEvery          = 5;      // boss round every N rounds
constexpr int   kBossSplitSwarm     = 16;     // children spawned when a boss dies
constexpr int   kBossSplitFast      = 6;

// Per-round scaling: hp *= 1 + lin*(r-1) + quad*(r-1)^2 ; speed *= min(1 + g*(r-1), max)
constexpr float kHpGrowthLinear = 0.12f;
constexpr float kHpGrowthQuad   = 0.004f;
constexpr float kSpeedGrowth    = 0.015f;
constexpr float kSpeedGrowthMax = 1.5f;

// ---------------------------------------------------------------- Waves
constexpr int   kBasicBase             = 6;    // basic drones = base + perRound * round
constexpr int   kBasicPerRound         = 3;
constexpr int   kFastStartRound        = 3;
constexpr int   kFastBase              = 2;
constexpr int   kFastPerRound          = 2;
constexpr int   kArmoredStartRound     = 5;
constexpr float kArmoredPerRound       = 0.7f;
constexpr int   kSwarmStartRound       = 4;
constexpr int   kSwarmGroupEveryRounds = 2;    // +1 swarm group every N rounds
constexpr int   kSwarmGroupBase        = 12;   // swarmlings per group = base + perRound*round
constexpr int   kSwarmGroupPerRound    = 3;
constexpr float kSpawnIntervalStart    = 0.9f; // seconds between basic spawns in round 1
constexpr float kSpawnIntervalPerRound = 0.03f;
constexpr float kSpawnIntervalMin      = 0.2f;
constexpr float kSwarmBurstInterval    = 0.06f;

// ---------------------------------------------------------- Projectiles / FX
constexpr float kBulletRadius     = 3.0f;
constexpr float kBulletRangeMul   = 1.3f;   // bullet lifetime = range * this / speed
constexpr int   kMaxPierce        = 8;
constexpr float kKamikazeHitDist  = 6.0f;   // kamikaze drone hits when this close to its target's edge

// Kamikaze Factory: builds drones (one per fireInterval) into a hangar and launches
// them at the first enemy inside its beacon's strike radius (range).
constexpr int   kFactoryHangar      = 2;      // ready drones it can hold (base)
constexpr float kFactorySplashFrac  = 0.5f;   // splash damage = direct-hit damage * this
constexpr float kFactoryLaunchGap   = 0.35f;  // seconds between two launches from one factory
constexpr float kKamikazeLoiterR    = 36.0f;  // circle radius over the beacon while waiting for a target
constexpr float kExplosionFxTime  = 0.35f;
constexpr float kDropFxSpeed      = 700.0f;

// ---------------------------------------------------------------- Sprites
// Team tint applied to the TEAM pixels of the pixel-art sprites (see SpriteAtlas.cpp).
constexpr float kFriendlyTint[3] = {0.35f, 0.66f, 1.00f};
constexpr float kEnemyTint[3]    = {1.00f, 0.27f, 0.22f};
constexpr float kBossTint[3]     = {1.00f, 0.12f, 0.10f};
constexpr float kFriendlySpriteScale = 1.25f;  // sprite half-size = kDroneRadius * this
constexpr float kEnemySpriteScale    = 1.5f;   // sprite half-size = enemy radius * this
constexpr int   kHitFlashTicks       = 4;      // ticks an enemy flashes white after a hit

// ---------------------------------------------------------------- Benchmark
constexpr int   kBenchPlacedDrones = 40;    // Gunner/Bomb drones in the benchmark arena
constexpr float kBenchEnemyHp      = 1e9f;  // benchmark enemies never die and loop their path

}  // namespace cfg

#endif
