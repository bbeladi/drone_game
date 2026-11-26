#include "Map.h"
#include "Config.h"

#include <algorithm>
#include <cmath>

float distancePointSegment(const Vector2& p, const Vector2& a, const Vector2& b) {
    const Vector2 ab = b - a;
    const float l2 = ab.lengthSquared();
    float t = 0.0f;
    if (l2 > 1e-8f) t = clamp(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / l2, 0.0f, 1.0f);
    return Vector2::distance(p, a + ab * t);
}

void Path::build() {
    std::vector<Vector2> clean;
    for (const Vector2& p : pts)
        if (clean.empty() || Vector2::distanceSquared(clean.back(), p) > 1e-4f) clean.push_back(p);
    pts.swap(clean);
    cum.assign(pts.size(), 0.0f);
    for (size_t i = 1; i < pts.size(); ++i) cum[i] = cum[i - 1] + Vector2::distance(pts[i - 1], pts[i]);
    length = pts.empty() ? 0.0f : cum.back();
}

void Path::sample(float d, Vector2& pos, Vector2& dir) const {
    if (pts.size() < 2) { pos = pts.empty() ? Vector2() : pts[0]; dir = Vector2(1, 0); return; }
    d = clamp(d, 0.0f, length);
    int k = static_cast<int>(std::upper_bound(cum.begin(), cum.end(), d) - cum.begin()) - 1;
    k = std::max(0, std::min(k, static_cast<int>(pts.size()) - 2));
    const float seg = cum[k + 1] - cum[k];
    const float t = seg > 0.0f ? (d - cum[k]) / seg : 0.0f;
    const Vector2 a = pts[k], b = pts[k + 1];
    pos = a + (b - a) * t;
    dir = (b - a).normalized();
}

void Map::generate(uint64_t s) {
    seed = s;
    paths.clear();
    uint64_t salt = 0;
    auto rnd = [&]() { return hashToFloat01(hashRandom(seed, 0xC0FFEEULL, 0, ++salt)); };

    core = Vector2(cfg::kWorldW - 150.0f, 250.0f + rnd() * (cfg::kWorldH - 500.0f));

    const int span = cfg::kMaxPaths - cfg::kMinPaths + 1;
    const int numPaths = cfg::kMinPaths + std::min(span - 1, static_cast<int>(rnd() * span));
    const float yMin = 100.0f, yMax = cfg::kWorldH - 100.0f;

    // Every path finishes on the same approach road: along the bottom of the
    // base, then up through the gate to a point just inside the wall.
    const float approachY = core.y + cfg::kBaseHalfSize + cfg::kBaseApproachGap;
    const float gateX = core.x + cfg::kBaseGateOffsetX;
    const float entryY = core.y + cfg::kBaseHalfSize - cfg::kBaseEntryDepth;

    for (int k = 0; k < numPaths; ++k) {
        Path path;
        // Spawns are spread over the left edge in vertical bands so paths differ.
        const float band = (yMax - yMin) / numPaths;
        float y = yMin + band * (k + 0.2f + 0.6f * rnd());
        path.pts.push_back(Vector2(0.0f, y));
        for (int t = 0; t < cfg::kPathTurns; ++t) {
            const float x = core.x * (t + 1) / (cfg::kPathTurns + 1) + (rnd() - 0.5f) * 80.0f;
            const float ny = (t == cfg::kPathTurns - 1) ? approachY : yMin + rnd() * (yMax - yMin);
            path.pts.push_back(Vector2(x, y));
            path.pts.push_back(Vector2(x, ny));
            y = ny;
        }
        path.pts.push_back(Vector2(gateX, approachY));
        path.pts.push_back(Vector2(gateX, entryY));
        path.build();
        paths.push_back(path);
    }
}

float Map::distanceToPaths(const Vector2& p) const {
    float best = 1e30f;
    for (const Path& path : paths)
        for (size_t i = 1; i < path.pts.size(); ++i)
            best = std::min(best, distancePointSegment(p, path.pts[i - 1], path.pts[i]));
    return best;
}

bool Map::isBuildable(const Vector2& p, float r) const {
    if (p.x < r || p.y < r || p.x > cfg::kWorldW - r || p.y > cfg::kWorldH - r) return false;
    // The walled compound (walls, tents, booth, towers, crates) is solid.
    if (std::fabs(p.x - core.x) < cfg::kBaseHalfSize + r && std::fabs(p.y - core.y) < cfg::kBaseHalfSize + r)
        return false;
    return distanceToPaths(p) >= cfg::kPathHalfWidth + r;
}
