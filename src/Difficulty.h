#ifndef DIFFICULTY_H
#define DIFFICULTY_H

// =============================================================================
//  DIFFICULTY PRESETS: tweak the numbers here.
//  Every value is a multiplier (or offset) on the base balance in Config.h.
//  HARD = the base balance exactly (all 1.0), so Config.h stays the reference.
//  Rebuild after editing. Changing a preset changes that mode's selftest
//  result; regenerate selftest*.replay with --selftest --difficulty all.
// =============================================================================

namespace cfg {

enum class Difficulty { Calm = 0, Hard = 1, Warfare = 2 };
constexpr int kDifficultyCount = 3;

struct DifficultySettings {
    const char* name;          // shown in the menu / HUD ("CALM")
    const char* id;            // command line / replay file ("calm")
    const char* description;   // one line on the select screen
    float r, g, b;             // UI color

    // --- enemies ---
    float enemyCount;          // enemies per wave (every type, incl. swarm group size)
    float enemySpeed;          // base speed
    float enemyHp;             // base HP
    float enemyCoreDamage;     // damage dealt to the Core on arrival
    float enemyArmor;          // flat armor (Tank, Boss)
    float spawnRate;           // spawns per second within a wave (interval /= this)
    float roundScaling;        // per-round growth of HP, speed, counts and spawn rate
    int   newTypeRoundOffset;  // + = Scouts/Tanks/Swarms first appear later, - = earlier
    float bossSplit;           // children spawned when a Boss dies

    // --- player side ---
    float coreHealth;          // Core max HP
    float startingCrystals;
    float killDrops;           // crystals per destroyed enemy
    float roundBonus;          // crystals for clearing a round
    float autoStartDelay;      // "time between waves" (auto-start countdown, A)
};

constexpr DifficultySettings kDifficulties[kDifficultyCount] = {
    // CALM: relaxed, good for learning.
    {"CALM", "calm", "Relaxed: fewer, slower enemies and a tough Core. Good for learning.",
     0.40f, 0.90f, 0.45f,
     /*enemyCount*/ 0.60f, /*enemySpeed*/ 0.75f, /*enemyHp*/ 0.70f, /*enemyCoreDamage*/ 0.50f,
     /*enemyArmor*/ 0.50f, /*spawnRate*/ 0.70f, /*roundScaling*/ 0.60f, /*newTypeRoundOffset*/ +1,
     /*bossSplit*/ 0.50f,
     /*coreHealth*/ 1.50f, /*startingCrystals*/ 1.50f, /*killDrops*/ 1.30f, /*roundBonus*/ 1.30f,
     /*autoStartDelay*/ 1.50f},

    // HARD: the base balance from Config.h (a real challenge).
    {"HARD", "hard", "A real challenge: the standard balance. Mistakes get punished.",
     1.00f, 0.62f, 0.18f,
     /*enemyCount*/ 1.00f, /*enemySpeed*/ 1.00f, /*enemyHp*/ 1.00f, /*enemyCoreDamage*/ 1.00f,
     /*enemyArmor*/ 1.00f, /*spawnRate*/ 1.00f, /*roundScaling*/ 1.00f, /*newTypeRoundOffset*/ 0,
     /*bossSplit*/ 1.00f,
     /*coreHealth*/ 1.00f, /*startingCrystals*/ 1.00f, /*killDrops*/ 1.00f, /*roundBonus*/ 1.00f,
     /*autoStartDelay*/ 1.00f},

    // WARFARE: brutal all-out assault.
    {"WARFARE", "warfare", "All-out assault: huge, fast swarms and almost no downtime.",
     1.00f, 0.25f, 0.22f,
     /*enemyCount*/ 2.50f, /*enemySpeed*/ 1.50f, /*enemyHp*/ 1.80f, /*enemyCoreDamage*/ 2.00f,
     /*enemyArmor*/ 1.50f, /*spawnRate*/ 2.00f, /*roundScaling*/ 1.50f, /*newTypeRoundOffset*/ -1,
     /*bossSplit*/ 1.50f,
     /*coreHealth*/ 0.80f, /*startingCrystals*/ 0.80f, /*killDrops*/ 0.80f, /*roundBonus*/ 0.80f,
     /*autoStartDelay*/ 0.40f},
};

constexpr const DifficultySettings& difficultySettings(Difficulty d) {
    return kDifficulties[static_cast<int>(d)];
}

}  // namespace cfg

#endif
