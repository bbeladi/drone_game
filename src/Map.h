#ifndef MAP_H
#define MAP_H

#include <cstdint>
#include <vector>
#include "utils.h"

// Polyline path from a spawn point to the Core, sampled by distance travelled.
struct Path {
    std::vector<Vector2> pts;
    std::vector<float> cum;   // cumulative length at each point
    float length = 0.0f;

    void build();             // removes zero-length segments, fills cum/length
    // Position and unit direction at distance d along the path (clamped).
    void sample(float d, Vector2& pos, Vector2& dir) const;
};

// Seeded map: Core position and 1..N paths that end at the Core.
struct Map {
    uint64_t seed = 0;
    Vector2 core;
    std::vector<Path> paths;

    void generate(uint64_t seed);
    float distanceToPaths(const Vector2& p) const;
    // Can a placed drone (footprint radius r) sit at p? Ignores other drones.
    bool isBuildable(const Vector2& p, float r) const;
};

float distancePointSegment(const Vector2& p, const Vector2& a, const Vector2& b);

#endif
