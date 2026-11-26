#include "Swarm.h"
#include "Map.h"

#include <cmath>

void Swarm::clear() {
    id.clear(); type.clear(); path.clear(); dist.clear(); lane.clear(); heading.clear();
    pos.clear(); hp.clear(); maxHp.clear(); armor.clear(); speed.clear(); radius.clear(); lastHit.clear();
    prepareScratch();
}

void Swarm::add(int newId, int enemyType, int pathIndex, float d, float laneOffset,
                float hpValue, float armorValue, float speedValue, float radiusValue, const Map& map) {
    Vector2 p, dir;
    map.paths[pathIndex].sample(d, p, dir);
    const Vector2 normal(-dir.y, dir.x);
    id.push_back(newId);
    type.push_back(static_cast<uint8_t>(enemyType));
    path.push_back(static_cast<uint8_t>(pathIndex));
    dist.push_back(d);
    lane.push_back(laneOffset);
    heading.push_back(std::atan2(dir.y, dir.x));
    pos.push_back(p + normal * laneOffset);
    hp.push_back(hpValue);
    maxHp.push_back(hpValue);
    armor.push_back(armorValue);
    speed.push_back(speedValue);
    radius.push_back(radiusValue);
    lastHit.push_back(-1000);
}

void Swarm::prepareScratch() {
    const size_t n = id.size();
    nextDist.resize(n); nextLane.resize(n); nextHeading.resize(n); nextPos.resize(n);
    reached.assign(n, 0);
    splash.assign(n, 0.0f);
}

void Swarm::swapNext() {
    dist.swap(nextDist);
    lane.swap(nextLane);
    heading.swap(nextHeading);
    pos.swap(nextPos);
}

namespace {
template <class T>
void compactVec(std::vector<T>& v, const std::vector<uint8_t>& keep) {
    size_t w = 0;
    for (size_t r = 0; r < v.size(); ++r)
        if (keep[r]) v[w++] = v[r];
    v.resize(w);
}
}

void Swarm::compact(const std::vector<uint8_t>& keep) {
    compactVec(id, keep); compactVec(type, keep); compactVec(path, keep);
    compactVec(dist, keep); compactVec(lane, keep); compactVec(heading, keep);
    compactVec(pos, keep); compactVec(hp, keep); compactVec(maxHp, keep);
    compactVec(armor, keep); compactVec(speed, keep); compactVec(radius, keep);
    compactVec(lastHit, keep);
}
