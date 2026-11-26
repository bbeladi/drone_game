#ifndef SWARM_H
#define SWARM_H

#include <cstdint>
#include <vector>
#include "utils.h"

struct Map;

// Structure-of-arrays storage for every ENEMY drone. The OpenMP movement
// pass (Simulation::moveEnemies) reads the current arrays and writes the
// next* arrays for its own index only; swapNext() then publishes them.
struct Swarm {
    // persistent state
    std::vector<int>     id;
    std::vector<uint8_t> type;
    std::vector<uint8_t> path;
    std::vector<float>   dist;      // distance travelled along the path
    std::vector<float>   lane;      // lateral offset from the path center line
    std::vector<float>   heading;   // radians (for rendering + lateral normal)
    std::vector<Vector2> pos;
    std::vector<float>   hp, maxHp, armor, speed, radius;
    std::vector<int>     lastHit;   // tick of the last damage (visual hit flash only; set serially)

    // per-tick scratch written in parallel (one slot per enemy)
    std::vector<float>   nextDist, nextLane, nextHeading;
    std::vector<Vector2> nextPos;
    std::vector<uint8_t> reached;   // reached the Core this tick
    std::vector<float>   splash;    // splash damage gathered this tick

    int size() const { return static_cast<int>(id.size()); }
    void clear();
    void add(int newId, int enemyType, int pathIndex, float d, float laneOffset,
             float hpValue, float armorValue, float speedValue, float radiusValue, const Map& map);
    void prepareScratch();                           // size scratch arrays to size()
    void swapNext();                                 // publish next* -> current
    void compact(const std::vector<uint8_t>& keep);  // stable removal
};

#endif
