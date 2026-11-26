#include "Simulation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

using namespace cfg;

namespace {

inline float armorDamage(float dmg, float armor) {
    return std::max(dmg - armor, dmg * kArmorMinDamageFrac);
}

inline float dot(const Vector2& a, const Vector2& b) { return a.x * b.x + a.y * b.y; }

inline uint64_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, sizeof(u));
    return u;
}

}  // namespace

// ============================================================ setup

void Simulation::newGame(uint64_t s, Difficulty d) {
    seed = s;
    difficulty = d;
    map.generate(seed);
    grid_.configure(kWorldW, kWorldH, kGridCellSize);
    enemies.clear();
    drones.clear();
    projectiles.clear();
    pendingExplosions.clear();
    explosionFx.clear();
    drops.clear();
    core = CommandBase(map.core, kCoreMaxHealth * diff().coreHealth);
    stats = ScoreManager();
    crystals = static_cast<int>(std::lround(kStartingCrystals * diff().startingCrystals));
    phase = Phase::BUILD;
    tick = 0;
    benchmark = false;
    commandLog.clear();
    roundLog.clear();
    pending_.clear();
    schedule_.clear();
    spawnCursor_ = 0;
    nextEnemyId_ = nextDroneId_ = 1;
    kamikazeLaunched = kamikazeHits = 0;
}

std::vector<Vector2> Simulation::candidateSpots() const {
    std::vector<Vector2> spots;
    const float offset = kPathHalfWidth + kDroneRadius + 8.0f;
    for (const Path& path : map.paths) {
        for (float d = 60.0f; d < path.length - 60.0f; d += 70.0f) {
            Vector2 p, dir;
            path.sample(d, p, dir);
            const Vector2 n(-dir.y, dir.x);
            for (int side = 0; side < 2; ++side) {
                const Vector2 c = p + n * (side == 0 ? offset : -offset);
                if (canPlace(DRONE_GUNNER, c)) {
                    bool clash = false;
                    for (const Vector2& o : spots)
                        if (Vector2::distanceSquared(o, c) < 4 * kDroneRadius * kDroneRadius) { clash = true; break; }
                    if (!clash) spots.push_back(c);
                }
            }
        }
    }
    return spots;
}

void Simulation::setupBenchmark(uint64_t s, int totalDrones) {
    newGame(s);
    benchmark = true;
    phase = Phase::ROUND;
    crystals = 0;

    // Fixed set of Gunner/Bomb drones along the paths.
    const std::vector<Vector2> spots = candidateSpots();
    const int placed = std::min({kBenchPlacedDrones, static_cast<int>(spots.size()), totalDrones / 10});
    for (int k = 0; k < placed; ++k) {
        PlacedDrone d;
        d.id = nextDroneId_++;
        d.type = (k % 3 == 2) ? DRONE_BOMB : DRONE_GUNNER;
        d.pos = spots[(static_cast<size_t>(k) * 7) % spots.size()];
        d.stats = upgrade::computeStats(d.type, d.tiers);
        bool clash = false;
        for (const PlacedDrone& o : drones) if (Vector2::distanceSquared(o.pos, d.pos) < 1.0f) clash = true;
        if (!clash) drones.push_back(d);
    }
    // Enemies spread over every path; they never die and loop back to the spawn.
    const int enemyCount = std::max(0, totalDrones - static_cast<int>(drones.size()));
    const int numPaths = static_cast<int>(map.paths.size());
    for (int k = 0; k < enemyCount; ++k) {
        const uint64_t h = hashRandom(seed, static_cast<uint64_t>(k), 0, 0xBE0C4ULL);
        const int pathIndex = k % numPaths;
        const float u = hashToFloat01(h);
        const int roll = static_cast<int>(h % 20);
        const int type = roll < 10 ? ENEMY_BASIC : roll < 14 ? ENEMY_FAST : roll < 19 ? ENEMY_SWARM : ENEMY_ARMORED;
        spawnEnemy(type, pathIndex, u * map.paths[pathIndex].length);
    }
}

// ============================================================ queries

bool Simulation::canPlace(int type, const Vector2& p) const {
    if (type < 0 || type >= DRONE_TYPE_COUNT) return false;
    if (!map.isBuildable(p, kDroneRadius)) return false;
    for (const PlacedDrone& d : drones)
        if (Vector2::distanceSquared(d.pos, p) < 4.0f * kDroneRadius * kDroneRadius) return false;
    return true;
}

int Simulation::sellValue(const PlacedDrone& d) const {
    return static_cast<int>(std::floor(d.spent * kSellRefund));
}

const PlacedDrone* Simulation::findDrone(int id) const {
    for (const PlacedDrone& d : drones) if (d.id == id) return &d;
    return nullptr;
}

int Simulation::droneAt(const Vector2& p) const {
    for (const PlacedDrone& d : drones)
        if (Vector2::distanceSquared(d.pos, p) <= kDroneRadius * kDroneRadius * 1.3f) return d.id;
    return -1;
}

template <class F>
void Simulation::forEnemiesInRadius(const Vector2& p, float r, F&& f) const {
    if (useGrid) {
        grid_.forEachInRadius(p, r, f);
    } else {
        const float r2 = r * r;
        const int n = enemies.size();
        for (int j = 0; j < n; ++j) {
            const float d2 = Vector2::distanceSquared(p, enemies.pos[j]);
            if (d2 <= r2) f(j, d2);
        }
    }
}

// "First" = furthest along its path (least distance left to the Core).
// Ties break on the lower index so the grid and brute force agree.
int Simulation::firstEnemyInRange(const Vector2& p, float range) const {
    int best = -1;
    float bestLeft = 0.0f;
    forEnemiesInRadius(p, range, [&](int j, float) {
        if (enemies.hp[j] <= 0.0f) return;
        const float left = map.paths[enemies.path[j]].length - enemies.dist[j];
        if (best < 0 || left < bestLeft || (left == bestLeft && j < best)) {
            best = j;
            bestLeft = left;
        }
    });
    return best;
}

uint64_t Simulation::checksum() const {
    uint64_t h = mix64(tick);
    h = mix64(h ^ static_cast<uint64_t>(crystals));
    h = mix64(h ^ static_cast<uint64_t>(stats.score));
    h = mix64(h ^ bits(core.health));
    h = mix64(h ^ static_cast<uint64_t>(enemies.size()));
    for (int i = 0; i < enemies.size(); ++i) {
        h = mix64(h ^ static_cast<uint64_t>(enemies.id[i]));
        h = mix64(h ^ bits(enemies.pos[i].x));
        h = mix64(h ^ bits(enemies.pos[i].y));
        h = mix64(h ^ bits(enemies.hp[i]));
    }
    for (const PlacedDrone& d : drones) {
        h = mix64(h ^ static_cast<uint64_t>(d.id));
        h = mix64(h ^ bits(d.cooldown));
        h = mix64(h ^ bits(d.pos.x));
    }
    for (const Projectile& q : projectiles) {
        h = mix64(h ^ bits(q.pos.x));
        h = mix64(h ^ bits(q.pos.y));
    }
    return h;
}

// ============================================================ commands / rounds

Vector2 Simulation::clampToWorld(Vector2 p) {
    return Vector2(clamp(p.x, 0.0f, kWorldW), clamp(p.y, 0.0f, kWorldH));
}

void Simulation::applyCommand(const Command& c) {
    if (phase == Phase::GAME_OVER || benchmark) return;
    const bool canBuild = kAllowBuildDuringRound || phase == Phase::BUILD;

    switch (c.type) {
        case CMD_PLACE: {
            const Vector2 p(c.x, c.y);
            if (!canBuild || c.a < 0 || c.a >= DRONE_TYPE_COUNT) return;
            const int cost = kDrones[c.a].cost;
            if (crystals < cost || !canPlace(c.a, p)) return;
            PlacedDrone d;
            d.id = nextDroneId_++;
            d.type = static_cast<DroneType>(c.a);
            d.pos = p;
            d.spent = cost;
            d.stats = upgrade::computeStats(d.type, d.tiers);
            if (d.type == DRONE_KAMIKAZE) d.beacon = clampToWorld(Vector2(c.bx, c.by));
            crystals -= cost;
            drones.push_back(d);
            break;
        }
        case CMD_SELL: {
            if (!canBuild) return;
            for (size_t k = 0; k < drones.size(); ++k) {
                if (drones[k].id != c.a) continue;
                crystals += sellValue(drones[k]);
                drones.erase(drones.begin() + static_cast<long>(k));
                break;
            }
            break;
        }
        case CMD_UPGRADE: {
            if (!canBuild) return;
            for (PlacedDrone& d : drones) {
                if (d.id != c.a) continue;
                const int cost = upgrade::nextTierCost(d.type, d.tiers, c.b);
                if (cost < 0 || crystals < cost) return;
                crystals -= cost;
                d.spent += cost;
                d.tiers[c.b]++;
                d.stats = upgrade::computeStats(d.type, d.tiers);
                break;
            }
            break;
        }
        case CMD_SET_BEACON:   // free, allowed any time (also mid-round)
            for (PlacedDrone& d : drones)
                if (d.id == c.a && d.type == DRONE_KAMIKAZE) d.beacon = clampToWorld(Vector2(c.x, c.y));
            break;
        case CMD_START_ROUND:
            startRound();
            break;
        default: break;
    }
}

void Simulation::resetMiners() {
    for (PlacedDrone& d : drones) {
        d.minedThisPhase = 0.0f;
        d.depositedThisPhase = 0;
    }
}

void Simulation::startRound() {
    if (phase != Phase::BUILD) return;
    phase = Phase::ROUND;
    schedule_ = WaveManager::generate(round(), seed, static_cast<int>(map.paths.size()), diff());
    spawnCursor_ = 0;
    roundStartTick_ = tick;
    roundSpawned_ = 0;
    roundHp_ = 0.0;
    resetMiners();
}

void Simulation::endRound(bool cleared) {
    if (cleared) {
        const int bonus = static_cast<int>(std::lround((kRoundBonusBase + kRoundBonusPerRound * round()) * diff().roundBonus));
        crystals += bonus;
        stats.crystalsCollected += bonus;
        stats.addScore(kRoundClearScore * round());
    }
    roundLog.push_back({round(), roundSpawned_, roundHp_, WaveManager::hpMultiplier(round(), diff()),
                        WaveManager::speedMultiplier(round(), diff()), stats.score, crystals,
                        stats.enemiesDestroyed, core.health, cleared});
    if (cleared) {
        stats.nextWave();
        phase = Phase::BUILD;
        resetMiners();
    } else {
        phase = Phase::GAME_OVER;
    }
}

void Simulation::spawnEnemy(int type, int pathIndex, float dist) {
    const EnemyDef& def = kEnemies[type];
    const DifficultySettings& ds = diff();
    const float hp = benchmark ? kBenchEnemyHp : def.hp * ds.enemyHp * WaveManager::hpMultiplier(round(), ds);
    const float speed = benchmark ? def.speed : def.speed * ds.enemySpeed * WaveManager::speedMultiplier(round(), ds);
    const float maxLane = std::max(0.0f, kPathHalfWidth - def.radius * 0.5f);
    const float u = hashToFloat01(hashRandom(seed, static_cast<uint64_t>(nextEnemyId_), 0, 0x1A7EULL));
    const float lane = (u - 0.5f) * 2.0f * maxLane * 0.9f;
    enemies.add(nextEnemyId_++, type, pathIndex, std::max(0.0f, dist), lane, hp, def.armor * ds.enemyArmor, speed,
                def.radius, map);
    ++roundSpawned_;
    roundHp_ += hp;
}

// ============================================================ tick

void Simulation::step() {
    const auto t0 = std::chrono::steady_clock::now();

    for (Command c : pending_) {
        c.tick = tick;
        applyCommand(c);
        if (!benchmark) commandLog.push_back(c);
    }
    pending_.clear();

    if (phase != Phase::GAME_OVER) {
        enemies.prepareScratch();
        if (useGrid) grid_.build(enemies.pos.data(), enemies.size());   // O(n) counting sort
        // Enemy id -> index (serial), so homing kamikaze drones can find their target.
        bool kamikazeFlying = false;
        for (const Projectile& q : projectiles)
            if (q.kind == PROJ_KAMIKAZE) { kamikazeFlying = true; break; }
        if (kamikazeFlying) {
            idToIndex_.assign(static_cast<size_t>(nextEnemyId_), -1);
            for (int i = 0; i < enemies.size(); ++i) idToIndex_[static_cast<size_t>(enemies.id[i])] = i;
        }

        // Parallel phases: all read the tick-N snapshot, each writes only its own slot.
        moveEnemies();
        targetDrones();
        updateProjectiles();
        gatherSplash();
        enemies.swapNext();

        // Serial phase: cross-entity effects in index order.
        resolve();
    }

    // Visual-only effects.
    for (ExplosionFx& fx : explosionFx) fx.age += kSimDt;
    explosionFx.erase(std::remove_if(explosionFx.begin(), explosionFx.end(),
                                     [](const ExplosionFx& f) { return f.age > kExplosionFxTime; }),
                      explosionFx.end());
    for (EnergyCrystal& c : drops) {
        const Vector2 to = map.core - c.position;
        const float d = to.length();
        if (d <= kDropFxSpeed * kSimDt) { c.isBeingHarvested = true; continue; }
        c.position += to * (kDropFxSpeed * kSimDt / d);
    }
    drops.erase(std::remove_if(drops.begin(), drops.end(),
                               [](const EnergyCrystal& c) { return c.isBeingHarvested; }),
                drops.end());

    ++tick;
    const auto t1 = std::chrono::steady_clock::now();
    lastStepMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
}

// ---- Phase A: enemy movement along paths + lateral separation (OpenMP) ----
void Simulation::moveEnemies() {
    const int n = enemies.size();
    const float dt = kSimDt;
    const bool loop = benchmark;
    #pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
        const float r = enemies.radius[i];
        const Vector2 p = enemies.pos[i];
        const float h = enemies.heading[i];
        const Vector2 normal(-std::sin(h), std::cos(h));

        // Sense nearby allies through the grid: push sideways out of overlaps.
        // Summed in fixed point (integer addition is order-independent), so
        // the grid and brute force produce bit-identical results.
        long long pushQ = 0;
        forEnemiesInRadius(p, 2.0f * r + 2.0f, [&](int j, float d2) {
            if (j == i) return;
            const float minD = (r + enemies.radius[j]) * 0.8f;
            if (d2 >= minD * minD) return;
            float contrib;
            if (d2 > 1e-6f) {
                const float d = std::sqrt(d2);
                contrib = dot((p - enemies.pos[j]) / d, normal) * (minD - d);
            } else {
                contrib = (i < j) ? -0.5f : 0.5f;
            }
            pushQ += std::llround(contrib * 1e6f);
        });
        const float push = static_cast<float>(pushQ) * 1e-6f;

        const Path& path = map.paths[enemies.path[i]];
        const float maxLane = std::max(0.0f, kPathHalfWidth - r * 0.5f);
        const float lane = clamp(enemies.lane[i] + clamp(push * 0.25f, -1.5f, 1.5f), -maxLane, maxLane);
        float nd = enemies.dist[i] + enemies.speed[i] * dt;
        uint8_t reached = 0;
        if (nd >= path.length) {
            if (loop) nd -= path.length;
            else { nd = path.length; reached = 1; }
        }
        Vector2 c, dir;
        path.sample(nd, c, dir);
        enemies.nextPos[i] = c + Vector2(-dir.y, dir.x) * lane;
        enemies.nextDist[i] = nd;
        enemies.nextLane[i] = lane;
        enemies.nextHeading[i] = std::atan2(dir.y, dir.x);
        enemies.reached[i] = reached;
    }
}

// ---- Phase B: placed-drone targeting (OpenMP, read-only) ----
void Simulation::targetDrones() {
    const int n = static_cast<int>(drones.size());
    droneTarget_.assign(n, -1);
    #pragma omp parallel for schedule(static)
    for (int k = 0; k < n; ++k) {
        const PlacedDrone& d = drones[k];
        if (d.type == DRONE_GUNNER || d.type == DRONE_BOMB)
            droneTarget_[k] = firstEnemyInRange(d.pos, d.stats.range);
        else if (d.type == DRONE_KAMIKAZE && d.ready > 0)   // factory: first enemy in the beacon zone
            droneTarget_[k] = firstEnemyInRange(d.beacon, d.stats.range);
    }
}

// ---- Phase C: projectile movement + hit test (OpenMP) ----
void Simulation::updateProjectiles() {
    const int n = static_cast<int>(projectiles.size());
    const float dt = kSimDt;
    projNext_.resize(n);
    projHit_.assign(n, -1);
    #pragma omp parallel for schedule(static)
    for (int k = 0; k < n; ++k) {
        Projectile q = projectiles[k];
        if (q.kind == PROJ_BULLET) {
            const Vector2 a = q.pos, b = q.pos + q.vel * dt;
            const Vector2 ab = b - a;
            const float l2 = ab.lengthSquared();
            int best = -1;
            float bestT = 2.0f;
            forEnemiesInRadius((a + b) * 0.5f, std::sqrt(l2) * 0.5f + kBulletRadius + kMaxEnemyRadius,
                               [&](int j, float) {
                if (enemies.hp[j] <= 0.0f) return;
                for (int h = 0; h < q.hitCount; ++h) if (q.hitIds[h] == enemies.id[j]) return;
                const Vector2 pj = enemies.pos[j];
                const float t = l2 > 0.0f ? clamp(dot(pj - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
                const float rr = kBulletRadius + enemies.radius[j];
                if (Vector2::distanceSquared(a + ab * t, pj) > rr * rr) return;
                if (t < bestT || (t == bestT && j < best)) { best = j; bestT = t; }
            });
            projHit_[k] = best;
            q.pos = b;
            q.life -= dt;
        } else if (q.kind == PROJ_SHELL) {   // shell: fly to the target point
            const Vector2 to = q.target - q.pos;
            const float d = to.length();
            const float stepLen = q.speed * dt;
            if (d <= stepLen) { q.pos = q.target; projHit_[k] = -2; }
            else q.pos += to * (stepLen / d);
        } else {   // kamikaze drone: home on its target; retarget inside the beacon zone; else circle the beacon
            int j = -1;
            if (q.targetId >= 0 && q.targetId < static_cast<int>(idToIndex_.size())) j = idToIndex_[q.targetId];
            if (j >= 0 && enemies.hp[j] <= 0.0f) j = -1;
            if (j < 0) {
                j = firstEnemyInRange(q.target, q.range);
                q.targetId = j >= 0 ? enemies.id[j] : -1;
            }
            const float stepLen = q.speed * dt;
            if (j >= 0) {
                const Vector2 to = enemies.pos[j] - q.pos;
                const float d = to.length();
                if (d <= stepLen + enemies.radius[j] + kKamikazeHitDist) {
                    q.pos = enemies.pos[j];
                    projHit_[k] = j;   // impact; resolved serially
                } else {
                    q.vel = to * (q.speed / d);
                    q.pos += to * (stepLen / d);
                }
            } else {
                const Vector2 to = q.target - q.pos;
                const float d = to.length();
                if (d > kKamikazeLoiterR + stepLen) {
                    q.vel = to * (q.speed / d);
                    q.pos += to * (stepLen / d);
                } else {
                    const float a = (d > 1e-3f ? std::atan2(-to.y, -to.x) : 0.0f) + stepLen / kKamikazeLoiterR;
                    const Vector2 np = q.target + Vector2(std::cos(a), std::sin(a)) * kKamikazeLoiterR;
                    q.vel = (np - q.pos) / dt;
                    q.pos = np;
                }
            }
        }
        projNext_[k] = q;
    }
}

// ---- Phase D: splash damage gathered per enemy (OpenMP) ----
void Simulation::gatherSplash() {
    const int ne = static_cast<int>(pendingExplosions.size());
    if (ne == 0) return;
    const int n = enemies.size();
    #pragma omp parallel for schedule(static)
    for (int i = 0; i < n; ++i) {
        float dmg = 0.0f;
        for (int e = 0; e < ne; ++e) {
            const Explosion& x = pendingExplosions[e];
            const float rr = x.radius + enemies.radius[i];
            if (Vector2::distanceSquared(x.pos, enemies.pos[i]) > rr * rr) continue;
            dmg += (x.killId == enemies.id[i]) ? 1e30f : armorDamage(x.damage, enemies.armor[i]);
        }
        enemies.splash[i] = dmg;
    }
}

// ---- Serial resolve: everything that touches more than one entity ----
void Simulation::resolve() {
    const float dt = kSimDt;
    const int n = enemies.size();
    std::vector<Explosion> newExplosions;

    // 1) splash damage from last tick's explosions
    for (int i = 0; i < n; ++i)
        if (enemies.splash[i] > 0.0f) {
            enemies.hp[i] -= enemies.splash[i];
            enemies.lastHit[i] = static_cast<int>(tick);
        }

    // 2) bullet hits, in projectile order
    for (size_t k = 0; k < projNext_.size(); ++k) {
        Projectile& q = projNext_[k];
        const int j = projHit_[k];
        if (q.kind == PROJ_BULLET && j >= 0 && enemies.hp[j] > 0.0f) {
            enemies.hp[j] -= armorDamage(q.damage, enemies.armor[j]);
            enemies.lastHit[j] = static_cast<int>(tick);
            if (q.hitCount < kMaxPierce) q.hitIds[q.hitCount++] = enemies.id[j];
            if (--q.pierce <= 0) q.life = 0.0f;
        } else if (q.kind == PROJ_SHELL && j == -2) {
            newExplosions.push_back({q.target, q.blast, q.damage, -1});
            explosionFx.push_back({q.target, q.blast, 0.0f});
            q.life = 0.0f;
        } else if (q.kind == PROJ_KAMIKAZE && j >= 0) {
            // Impact: full damage to the target now, splash on everything around next tick.
            if (enemies.hp[j] > 0.0f) {
                enemies.hp[j] -= armorDamage(q.damage, enemies.armor[j]);
                enemies.lastHit[j] = static_cast<int>(tick);
            }
            newExplosions.push_back({q.pos, q.blast, q.damage * kFactorySplashFrac, -1});
            explosionFx.push_back({q.pos, q.blast, 0.0f});
            q.life = 0.0f;
            ++kamikazeHits;
        }
    }

    // 3) deaths and Core hits, in enemy order
    keep_.assign(n, 1);
    struct Split { int path; float dist; };
    std::vector<Split> splits;
    for (int i = 0; i < n; ++i) {
        const EnemyDef& def = kEnemies[enemies.type[i]];
        if (enemies.hp[i] <= 0.0f) {
            keep_[i] = 0;
            const int drop = std::max(def.drop > 0 ? 1 : 0, static_cast<int>(std::lround(def.drop * diff().killDrops)));
            crystals += drop;
            stats.crystalsCollected += drop;
            stats.addScore(def.score);
            stats.enemiesDestroyed++;
            drops.push_back(EnergyCrystal(enemies.id[i], enemies.pos[i], static_cast<float>(drop)));
            if (enemies.type[i] == ENEMY_BOSS) splits.push_back({enemies.path[i], enemies.dist[i]});
        } else if (enemies.reached[i]) {
            keep_[i] = 0;
            core.takeDamage(def.coreDamage * diff().enemyCoreDamage);
        }
    }

    // 4) Gunner/Bomb fire, Miner production, Kamikaze Factory build + launch
    for (size_t k = 0; k < drones.size(); ++k) {
        PlacedDrone& d = drones[k];
        d.cooldown = std::max(0.0f, d.cooldown - dt);
        if (d.type == DRONE_MINER) {
            if (d.minedThisPhase < d.stats.storage) {
                d.minedThisPhase = std::min(d.stats.storage, d.minedThisPhase + d.stats.mineRate * dt);
                const int whole = static_cast<int>(d.minedThisPhase);
                if (whole > d.depositedThisPhase) {
                    const int gain = whole - d.depositedThisPhase;
                    crystals += gain;
                    stats.crystalsCollected += gain;
                    d.depositedThisPhase = whole;
                }
            }
            continue;
        }
        if (d.type == DRONE_KAMIKAZE) {
            if (d.ready < d.stats.capacity) {
                d.build += dt;
                if (d.build >= d.stats.fireInterval) { d.build -= d.stats.fireInterval; ++d.ready; }
            } else {
                d.build = 0.0f;
            }
            const int j = droneTarget_[k];
            if (d.ready > 0 && d.cooldown <= 0.0f && j >= 0 && keep_[j]) {
                Projectile q;
                q.kind = PROJ_KAMIKAZE;
                q.origin = q.pos = d.pos;
                q.target = d.beacon;
                q.range = d.stats.range;
                q.speed = d.stats.projectileSpeed;
                q.damage = d.stats.damage;
                q.blast = d.stats.blastRadius;
                q.life = 1.0f;   // never runs out; removed on impact
                q.targetId = enemies.id[j];
                q.vel = (enemies.pos[j] - d.pos).normalized() * q.speed;
                d.aim = std::atan2(q.vel.y, q.vel.x);
                projNext_.push_back(q);
                --d.ready;
                ++kamikazeLaunched;
                d.cooldown = kFactoryLaunchGap;
            }
            continue;
        }
        if (d.type != DRONE_GUNNER && d.type != DRONE_BOMB) continue;
        const int j = droneTarget_[k];
        if (j < 0 || !keep_[j]) continue;
        const Vector2 tp = enemies.pos[j];
        d.aim = std::atan2(tp.y - d.pos.y, tp.x - d.pos.x);
        if (d.cooldown > 0.0f) continue;
        d.cooldown = d.stats.fireInterval;

        Projectile q;
        q.origin = d.pos;
        q.pos = d.pos;
        q.speed = d.stats.projectileSpeed;
        q.damage = d.stats.damage;
        if (d.type == DRONE_GUNNER) {
            q.kind = PROJ_BULLET;
            q.vel = (tp - d.pos).normalized() * q.speed;
            q.life = d.stats.range * kBulletRangeMul / q.speed;
            q.pierce = std::max(1, d.stats.pierce);
        } else {
            // Lead the target: predict where it will be along its path on impact.
            const float flight = Vector2::distance(d.pos, tp) / q.speed;
            Vector2 c, dir;
            map.paths[enemies.path[j]].sample(enemies.dist[j] + enemies.speed[j] * flight, c, dir);
            q.kind = PROJ_SHELL;
            q.target = c + Vector2(-dir.y, dir.x) * enemies.lane[j];
            q.blast = d.stats.blastRadius;
            q.life = 1.0f;
        }
        projNext_.push_back(q);
    }

    // 5) stable compaction
    enemies.compact(keep_);
    projectiles.clear();
    for (const Projectile& q : projNext_) {
        const bool inside = q.pos.x > -50 && q.pos.y > -50 && q.pos.x < kWorldW + 50 && q.pos.y < kWorldH + 50;
        if (q.life > 0.0f && inside) projectiles.push_back(q);
    }

    // 6) spawns: boss splits, then the wave schedule
    for (const Split& s : splits) {
        const int nFast = static_cast<int>(std::lround(kBossSplitFast * diff().bossSplit));
        const int total = nFast + static_cast<int>(std::lround(kBossSplitSwarm * diff().bossSplit));
        for (int c = 0; c < total; ++c)
            spawnEnemy(c < nFast ? ENEMY_FAST : ENEMY_SWARM, s.path, s.dist - 3.0f * c);
    }
    if (phase == Phase::ROUND && !benchmark) {
        while (spawnCursor_ < schedule_.size() &&
               static_cast<uint64_t>(schedule_[spawnCursor_].tickOffset) <= tick - roundStartTick_) {
            spawnEnemy(schedule_[spawnCursor_].type, schedule_[spawnCursor_].path, 0.0f);
            ++spawnCursor_;
        }
    }
    pendingExplosions.swap(newExplosions);

    // 7) round / game end
    if (core.isDestroyed()) {
        endRound(false);
    } else if (phase == Phase::ROUND && !benchmark && spawnCursor_ >= schedule_.size() &&
               enemies.size() == 0 && pendingExplosions.empty()) {
        endRound(true);
    }
}
