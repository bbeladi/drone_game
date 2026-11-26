// =============================================================================
//  BATTLEFIELD scenery (decoration only). Tweak colors, counts and sizes below.
// =============================================================================
#include "Battlefield.h"
#include "Config.h"
#include "Map.h"
#include "ShapeRenderer.h"

#include <cmath>
#include <vector>

namespace {

// ---------------------------------------------------------------- colors
const Color kGrass        (0.26f, 0.39f, 0.19f);
const Color kGrassLight   (0.33f, 0.47f, 0.23f, 0.40f);
const Color kGrassDark    (0.19f, 0.31f, 0.14f, 0.40f);
const Color kGrassDry     (0.43f, 0.44f, 0.24f, 0.30f);
const Color kTuftDark     (0.16f, 0.27f, 0.11f, 0.70f);
const Color kTuftLight    (0.40f, 0.54f, 0.27f, 0.60f);
const Color kScorch       (0.09f, 0.08f, 0.06f, 0.35f);
const Color kRoadEdge     (0.29f, 0.23f, 0.15f);
const Color kRoad         (0.45f, 0.36f, 0.24f);
const Color kRoadTrack    (0.36f, 0.28f, 0.18f, 0.65f);
const Color kCraterRim    (0.50f, 0.42f, 0.29f, 0.85f);
const Color kCraterHole   (0.22f, 0.17f, 0.11f);
const Color kCraterDeep   (0.12f, 0.09f, 0.06f);
const Color kSandbag      (0.68f, 0.60f, 0.42f);
const Color kSandbagEdge  (0.46f, 0.40f, 0.27f);
const Color kShadow       (0.00f, 0.00f, 0.00f, 0.30f);
const Color kWreckHull    (0.22f, 0.21f, 0.19f);
const Color kWreckTrack   (0.12f, 0.12f, 0.11f);
const Color kWreckTurret  (0.17f, 0.16f, 0.15f);
const Color kRust         (0.42f, 0.22f, 0.12f, 0.70f);
const Color kTreeDark     (0.11f, 0.24f, 0.10f);
const Color kTreeMid      (0.17f, 0.34f, 0.14f);
const Color kTreeLight    (0.26f, 0.45f, 0.19f);
const Color kBush         (0.20f, 0.36f, 0.15f);
const Color kBushLight    (0.29f, 0.47f, 0.21f);
const Color kOutside      (0.03f, 0.035f, 0.05f);   // window clear color (Game.cpp), hides spill past the map edge

// ---------------------------------------------------------------- counts / sizes
constexpr int   kGrassPatches   = 90;
constexpr float kPatchMinR      = 35.0f, kPatchMaxR = 110.0f;
constexpr int   kTufts          = 1100;
constexpr int   kScorchMarks    = 22;
constexpr int   kCraters        = 34;
constexpr float kCraterMinR     = 7.0f, kCraterMaxR = 20.0f;
constexpr int   kSandbagWalls   = 12;
constexpr int   kWrecks         = 4;
constexpr int   kTreeClumps     = 11;      // small woods
constexpr int   kTreesPerClump  = 7;
constexpr int   kLoneTrees      = 22;
constexpr float kTreeMinR       = 11.0f, kTreeMaxR = 22.0f;
constexpr int   kBushes         = 60;
constexpr float kRoadTrackOffset = 9.0f;   // tire ruts either side of the road center
constexpr float kPathClearance  = 6.0f;    // extra gap between scenery and the road edge
constexpr float kBaseClearance  = 26.0f;   // extra gap around the home base
constexpr int   kPlaceTries     = 40;      // attempts to find a free spot per item

constexpr float kPi = 3.14159265f;

// Deterministic random numbers from the map seed (render-only stream).
struct Rng {
    uint64_t seed, n = 0;
    float next() { return hashToFloat01(hashRandom(seed, 0xB477'1EF1ULL, 0, ++n)); }
    float range(float a, float b) { return a + (b - a) * next(); }
};

// Is a round item of radius r at p clear of the roads, the base and the map edge?
bool clear(const Map& map, Vector2 p, float r) {
    if (p.x < r || p.y < r || p.x > cfg::kWorldW - r || p.y > cfg::kWorldH - r) return false;
    const float b = cfg::kBaseHalfSize + kBaseClearance + r;
    if (std::fabs(p.x - map.core.x) < b && std::fabs(p.y - map.core.y) < b) return false;
    return map.distanceToPaths(p) >= cfg::kPathHalfWidth + kPathClearance + r;
}

bool findSpot(const Map& map, Rng& rng, float r, Vector2& out) {
    for (int i = 0; i < kPlaceTries; ++i) {
        const Vector2 p(rng.range(0, cfg::kWorldW), rng.range(0, cfg::kWorldH));
        if (clear(map, p, r)) { out = p; return true; }
    }
    return false;
}

Vector2 rotate(Vector2 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return Vector2(v.x * c - v.y * s, v.x * s + v.y * c);
}

void road(const Map& map, ShapeBatch& b) {
    for (int pass = 0; pass < 2; ++pass) {
        const float w = cfg::kPathHalfWidth * 2 + (pass == 0 ? 8.0f : 0.0f);
        const Color& c = pass == 0 ? kRoadEdge : kRoad;
        for (const Path& p : map.paths) {
            for (size_t i = 1; i < p.pts.size(); ++i) b.line(p.pts[i - 1], p.pts[i], w, c);
            for (const Vector2& v : p.pts) b.rect(v.x, v.y, w, w, c);
        }
    }
    for (const Path& p : map.paths)
        for (size_t i = 1; i < p.pts.size(); ++i) {
            const Vector2 a = p.pts[i - 1], z = p.pts[i];
            const Vector2 d = (z - a).normalized(), n(-d.y, d.x);
            for (int side = -1; side <= 1; side += 2) {
                const Vector2 o = n * (side * kRoadTrackOffset);
                // extend each rut by the offset so ruts meet at the corners
                b.line(a + o - d * kRoadTrackOffset, z + o + d * kRoadTrackOffset, 3.0f, kRoadTrack);
            }
        }
}

void crater(ShapeBatch& b, Vector2 p, float r) {
    b.circle(p.x, p.y, r * 1.35f, kCraterRim);
    b.circle(p.x, p.y, r, kCraterHole);
    b.circle(p.x + r * 0.12f, p.y + r * 0.15f, r * 0.55f, kCraterDeep);
}

void sandbags(ShapeBatch& b, Rng& rng, Vector2 c, float facing) {
    const int bags = 5 + static_cast<int>(rng.next() * 3);
    const float arc = 0.22f;
    for (int row = 0; row < 2; ++row)
        for (int i = 0; i < bags - row; ++i) {
            const float a = facing + (i - (bags - row - 1) * 0.5f) * arc;
            const float rad = 26.0f - row * 7.0f;
            const Vector2 p = c + Vector2(std::cos(a), std::sin(a)) * rad;
            b.roundRect(p.x + 1.5f, p.y + 2.0f, 11, 6.5f, 3.0f, kShadow, a + kPi / 2);
            b.roundRect(p.x, p.y, 11, 6.5f, 3.0f, row == 0 ? kSandbagEdge : kSandbag, a + kPi / 2);
            b.roundRect(p.x, p.y, 8.5f, 4.0f, 2.0f, kSandbag, a + kPi / 2);
        }
}

void wreck(ShapeBatch& b, Rng& rng, Vector2 c, float rot) {
    b.circle(c.x, c.y, 34.0f, kScorch);
    b.roundRect(c.x + 3, c.y + 4, 38, 24, 4, kShadow, rot);
    const Vector2 side = rotate(Vector2(0, 10.5f), rot);
    b.roundRect(c.x + side.x, c.y + side.y, 40, 6, 2, kWreckTrack, rot);
    b.roundRect(c.x - side.x, c.y - side.y, 40, 6, 2, kWreckTrack, rot);
    b.roundRect(c.x, c.y, 34, 18, 3, kWreckHull, rot);
    b.circle(c.x + rng.range(-6, 6), c.y + rng.range(-4, 4), 5.0f, kRust);
    const float turret = rot + rng.range(-1.2f, 1.2f);
    const Vector2 tip = c + rotate(Vector2(24, 0), turret);
    b.line(c, tip, 3.0f, kWreckTurret);
    b.circle(c.x, c.y, 7.5f, kWreckTurret);
}

struct Tree { Vector2 p; float r; float seed; };

void treeCanopy(ShapeBatch& b, const Tree& t) {
    const float r = t.r;
    for (int i = 0; i < 5; ++i) {   // lumpy outline from overlapping blobs
        const float a = t.seed * 6.28f + i * 1.257f;
        b.circle(t.p.x + std::cos(a) * r * 0.42f, t.p.y + std::sin(a) * r * 0.42f, r * 0.62f, kTreeDark);
    }
    b.circle(t.p.x - r * 0.12f, t.p.y - r * 0.14f, r * 0.70f, kTreeMid);
    b.circle(t.p.x - r * 0.28f, t.p.y - r * 0.30f, r * 0.38f, kTreeLight);
}

}  // namespace

void buildBattlefield(const Map& map, ShapeBatch& out) {
    out.clear();
    Rng rng{map.seed};
    const float W = cfg::kWorldW, H = cfg::kWorldH;

    // Grass: base color, big soft patches, then small tufts.
    out.rectTL(0, 0, W, H, kGrass);
    for (int i = 0; i < kGrassPatches; ++i) {
        const float roll = rng.next();
        const Color& c = roll < 0.45f ? kGrassLight : roll < 0.85f ? kGrassDark : kGrassDry;
        out.circle(rng.range(0, W), rng.range(0, H), rng.range(kPatchMinR, kPatchMaxR), c);
    }
    for (int i = 0; i < kTufts; ++i) {
        const float x = rng.range(0, W), y = rng.range(0, H);
        const Color& c = rng.next() < 0.6f ? kTuftDark : kTuftLight;
        out.triangle(x, y, rng.range(1.5f, 3.2f), -kPi / 2 + rng.range(-0.4f, 0.4f), c);
    }
    // Scorched ground from old fighting.
    for (int i = 0; i < kScorchMarks; ++i) {
        Vector2 p;
        const float r = rng.range(18.0f, 45.0f);
        if (findSpot(map, rng, r * 0.5f, p)) {
            out.circle(p.x, p.y, r, kScorch);
            out.circle(p.x + rng.range(-8, 8), p.y + rng.range(-8, 8), r * 0.6f, kScorch);
        }
    }

    road(map, out);

    for (int i = 0; i < kCraters; ++i) {
        Vector2 p;
        const float r = rng.range(kCraterMinR, kCraterMaxR);
        if (findSpot(map, rng, r * 1.35f, p)) crater(out, p, r);
    }
    for (int i = 0; i < kSandbagWalls; ++i) {
        Vector2 p;
        if (findSpot(map, rng, 30.0f, p)) sandbags(out, rng, p, rng.range(0, 2 * kPi));
    }
    for (int i = 0; i < kWrecks; ++i) {
        Vector2 p;
        if (findSpot(map, rng, 30.0f, p)) wreck(out, rng, p, rng.range(0, 2 * kPi));
    }

    // Trees: small woods plus scattered trees. All shadows first, then canopies,
    // so a shadow never darkens a neighbouring tree's leaves.
    std::vector<Tree> trees;
    for (int k = 0; k < kTreeClumps; ++k) {
        Vector2 c;
        if (!findSpot(map, rng, 30.0f, c)) continue;
        for (int i = 0; i < kTreesPerClump; ++i) {
            const float r = rng.range(kTreeMinR, kTreeMaxR);
            const Vector2 p = c + Vector2(rng.range(-45, 45), rng.range(-45, 45));
            if (clear(map, p, r)) trees.push_back({p, r, rng.next()});
        }
    }
    for (int i = 0; i < kLoneTrees; ++i) {
        const float r = rng.range(kTreeMinR, kTreeMaxR);
        Vector2 p;
        if (findSpot(map, rng, r, p)) trees.push_back({p, r, rng.next()});
    }
    for (int i = 0; i < kBushes; ++i) {
        const float r = rng.range(4.5f, 8.5f);
        Vector2 p;
        if (!findSpot(map, rng, r, p)) continue;
        out.circle(p.x + 2, p.y + 3, r, kShadow);
        out.circle(p.x, p.y, r, kBush);
        out.circle(p.x - r * 0.5f, p.y + r * 0.2f, r * 0.7f, kBush);
        out.circle(p.x - r * 0.25f, p.y - r * 0.3f, r * 0.45f, kBushLight);
    }
    for (const Tree& t : trees) out.circle(t.p.x + t.r * 0.35f, t.p.y + t.r * 0.45f, t.r * 1.05f, kShadow);
    for (const Tree& t : trees) treeCanopy(out, t);

    // Mask: grass patches and scorch marks near the edge spill past the map, so
    // cover everything outside the world rectangle with the window background.
    const float m = 400.0f;
    out.rectTL(-m, -m, W + 2 * m, m, kOutside);
    out.rectTL(-m, H, W + 2 * m, m, kOutside);
    out.rectTL(-m, 0, m, H, kOutside);
    out.rectTL(W, 0, m, H, kOutside);
}
