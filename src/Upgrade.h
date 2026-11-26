#ifndef UPGRADE_H
#define UPGRADE_H

#include "Config.h"

// Effective stats of a placed drone after its upgrades.
struct DroneStats {
    float range = 0, damage = 0, fireInterval = 0, blastRadius = 0, projectileSpeed = 0;
    float mineRate = 0, storage = 0;
    int pierce = 0;
    int capacity = 0;   // Kamikaze Factory hangar slots
};

// Upgrade rules over the data tables in Config.h.
namespace upgrade {

DroneStats computeStats(cfg::DroneType type, const int tiers[cfg::kMaxUpgradePaths]);

// Cost of the next tier on `path`, or -1 if it can't be bought
// (maxed, path doesn't exist, or the cross-path limit is reached).
int nextTierCost(cfg::DroneType type, const int tiers[cfg::kMaxUpgradePaths], int path);

// Why nextTierCost returned -1 (for the UI).
const char* lockReason(cfg::DroneType type, const int tiers[cfg::kMaxUpgradePaths], int path);

int pathsUsed(const int tiers[cfg::kMaxUpgradePaths]);

}

#endif
