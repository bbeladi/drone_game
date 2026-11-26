#include "Upgrade.h"

namespace upgrade {

namespace {
void applyMod(DroneStats& s, const cfg::Mod& m) {
    switch (m.stat) {
        case cfg::STAT_DAMAGE_MUL:    s.damage *= m.value; break;
        case cfg::STAT_INTERVAL_MUL:  s.fireInterval *= m.value; break;
        case cfg::STAT_RANGE_ADD:     s.range += m.value; break;
        case cfg::STAT_PIERCE_ADD:    s.pierce += static_cast<int>(m.value); break;
        case cfg::STAT_BLAST_ADD:     s.blastRadius += m.value; break;
        case cfg::STAT_MINE_RATE_ADD: s.mineRate += m.value; break;
        case cfg::STAT_STORAGE_ADD:   s.storage += m.value; break;
        case cfg::STAT_CAPACITY_ADD:  s.capacity += static_cast<int>(m.value); break;
        default: break;
    }
}
}

DroneStats computeStats(cfg::DroneType type, const int tiers[cfg::kMaxUpgradePaths]) {
    const cfg::DroneDef& d = cfg::kDrones[type];
    DroneStats s;
    s.range = d.range;
    s.damage = d.damage;
    s.fireInterval = d.fireInterval;
    s.blastRadius = d.blastRadius;
    s.projectileSpeed = d.projectileSpeed;
    s.mineRate = d.mineRate;
    s.storage = d.storage;
    s.pierce = d.pierce;
    s.capacity = type == cfg::DRONE_KAMIKAZE ? cfg::kFactoryHangar : 0;
    const cfg::DroneUpgrades& u = cfg::kUpgrades[type];
    for (int p = 0; p < u.pathCount; ++p)
        for (int t = 0; t < tiers[p] && t < cfg::kTiersPerPath; ++t) {
            applyMod(s, u.paths[p].tiers[t].a);
            applyMod(s, u.paths[p].tiers[t].b);
        }
    if (s.pierce > cfg::kMaxPierce) s.pierce = cfg::kMaxPierce;
    return s;
}

int pathsUsed(const int tiers[cfg::kMaxUpgradePaths]) {
    int n = 0;
    for (int p = 0; p < cfg::kMaxUpgradePaths; ++p) n += tiers[p] > 0 ? 1 : 0;
    return n;
}

const char* lockReason(cfg::DroneType type, const int tiers[cfg::kMaxUpgradePaths], int path) {
    const cfg::DroneUpgrades& u = cfg::kUpgrades[type];
    if (path < 0 || path >= u.pathCount) return "n/a";
    if (tiers[path] >= cfg::kTiersPerPath) return "MAXED";
    if (tiers[path] == 0 && pathsUsed(tiers) >= cfg::kMaxUpgradedPaths) return "LOCKED";
    return nullptr;
}

int nextTierCost(cfg::DroneType type, const int tiers[cfg::kMaxUpgradePaths], int path) {
    if (lockReason(type, tiers, path)) return -1;
    return cfg::kUpgrades[type].paths[path].tiers[tiers[path]].cost;
}

}
