// =============================================================================
//  HOME BASE visuals. Every color, size and position is a named constant below.
//
//  The layout is authored for a 240 x 240 base (kDesignHalf = 120) and scaled
//  to cfg::kBaseHalfSize, so changing the size in Config.h keeps everything in
//  proportion. Positions are offsets from the base center in design units:
//  +x = right, +y = DOWN (the bottom wall is the front, where the gate is).
//
//  The gate position/width and the footprint are gameplay values (paths and
//  building depend on them), so those live in Config.h (kBase*).
// =============================================================================
#include "HomeBase.h"
#include "ShapeRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

constexpr float kDesignHalf = 120.0f;

// ---------------------------------------------------------------- colors
const Color kAsphalt      (0.23f, 0.24f, 0.25f);
const Color kAsphaltPatch (0.19f, 0.20f, 0.21f, 0.80f);
const Color kAsphaltEdge  (0.15f, 0.15f, 0.16f);
const Color kPaint        (0.93f, 0.93f, 0.88f, 0.80f);
const Color kShadow       (0.00f, 0.00f, 0.00f, 0.32f);
const Color kTent         (0.373f, 0.431f, 0.310f);        // #5f6e4f olive
const Color kTentRidge    (0.47f, 0.53f, 0.40f, 0.65f);    // light along the top of the arch
const Color kTentRib      (0.27f, 0.32f, 0.22f);
const Color kTentOpening  (0.06f, 0.07f, 0.05f);
const Color kCrate        (0.56f, 0.39f, 0.21f);
const Color kCrateTop     (0.64f, 0.46f, 0.26f);
const Color kCrateEdge    (0.35f, 0.23f, 0.12f);
const Color kBoothWall    (0.56f, 0.58f, 0.61f);
const Color kBoothRoof    (0.20f, 0.42f, 0.78f);
const Color kBoothRidge   (0.13f, 0.30f, 0.58f);
const Color kBoothWindow  (0.72f, 0.86f, 0.96f);
const Color kTowerLeg     (0.28f, 0.30f, 0.33f);
const Color kTowerLattice (0.52f, 0.55f, 0.59f, 0.90f);
const Color kTowerDeck    (0.62f, 0.64f, 0.67f);
const Color kTowerRoof    (0.40f, 0.42f, 0.45f);
const Color kTowerRoofLine(0.30f, 0.31f, 0.34f);
const Color kWall         (0.76f, 0.69f, 0.52f);           // tan / khaki concrete
const Color kWallSeam     (0.58f, 0.52f, 0.38f);
const Color kWallPost     (0.66f, 0.60f, 0.45f);
const Color kWallPostTop  (0.82f, 0.76f, 0.60f);
const Color kGateRail     (0.10f, 0.10f, 0.11f, 0.70f);
const Color kGateFrame    (0.13f, 0.14f, 0.16f);
const Color kGateBar      (0.34f, 0.36f, 0.40f);
const Color kSmoke        (0.10f, 0.10f, 0.10f);
const Color kFire         (1.00f, 0.55f, 0.15f);
const Color kBarBack      (0.00f, 0.00f, 0.00f, 0.65f);
const Color kBarGood      (0.40f, 0.90f, 0.45f);
const Color kBarWarn      (1.00f, 0.75f, 0.25f);
const Color kBarBad       (1.00f, 0.35f, 0.30f);
const Color kBarText      (0.95f, 0.96f, 0.98f);

// ---------------------------------------------------------------- ground pad
constexpr float kPadMargin = 7.0f;     // asphalt extends this far past the walls
struct Patch { float x, y, w, h; };
constexpr Patch kPatches[] = {{-70, -95, 40, 16}, {75, 70, 30, 22}, {-20, 85, 46, 12}, {90, -15, 18, 30}};

// ---------------------------------------------------------------- tents (2x2, loose)
// center, size (long axis = x), door end (-1 = left, +1 = right)
struct TentDef { float x, y, w, h; int door; };
constexpr TentDef kTents[] = {
    {-50.0f, -40.0f, 72.0f, 40.0f, -1},
    { 42.0f, -46.0f, 72.0f, 40.0f, +1},
    {-46.0f,  28.0f, 72.0f, 40.0f, -1},
    { 40.0f,  22.0f, 68.0f, 38.0f, +1},
};
constexpr float kTentCorner     = 15.0f;   // rounded-end radius
constexpr float kTentRibSpacing = 7.0f;
constexpr float kTentRibWidth   = 1.6f;
constexpr float kTentRidgeFrac  = 0.36f;   // light band height, fraction of tent height
constexpr float kTentDoorDepth  = 9.0f;
constexpr float kTentDoorFrac   = 0.60f;   // door height, fraction of tent height
constexpr float kShadowOffset   = 3.0f;

// ---------------------------------------------------------------- painted pad lines
constexpr float kPadLineMargin = 7.0f;     // white rectangle this far around each tent
constexpr float kPadLineWidth  = 1.5f;

// ---------------------------------------------------------------- crates (next to the left tower)
struct CrateDef { float x, y, size; };
constexpr CrateDef kCrates[] = {
    {-103.0f, 72.0f, 10.0f}, {-92.0f, 72.0f, 10.0f}, {-103.0f, 83.0f, 10.0f},
    {-97.5f, 77.5f, 9.0f},   // stacked on top
};

// ---------------------------------------------------------------- guard booth (inside the gate, right)
constexpr float kBoothX = 100.0f, kBoothY = 100.0f, kBoothW = 18.0f, kBoothH = 15.0f;

// ---------------------------------------------------------------- watchtowers
struct TowerDef { float x, y; };
constexpr TowerDef kTowers[] = {
    {   0.0f, -120.0f},   // top center
    { 120.0f,  -62.0f},   // right side
    { 120.0f,   40.0f},   // right side
    {-120.0f,   62.0f},   // left side, next to the crates
};
constexpr float kTowerFoot     = 17.0f;   // leg-to-leg span
constexpr float kTowerLegSize  = 3.2f;
constexpr float kTowerLatticeW = 1.2f;    // lattice bar width
constexpr float kTowerDeckSize = 12.0f;
constexpr float kTowerRoofSize = 9.0f;

// ---------------------------------------------------------------- perimeter wall
constexpr float kWallThickness = 6.0f;
constexpr float kWallPanel     = 20.0f;   // panel length between posts
constexpr float kPostSize      = 8.0f;
constexpr float kCornerPost    = 10.0f;

// ---------------------------------------------------------------- sliding gate (two leaves, slid open)
constexpr float kGateThickness = 4.0f;
constexpr float kGateBarStep   = 4.0f;
constexpr float kGateBarSize   = 2.0f;

// ---------------------------------------------------------------- health bar + damage
constexpr float kBarWidth      = 190.0f;  // world units (not scaled)
constexpr float kBarHeight     = 8.0f;
constexpr float kBarGap        = 22.0f;   // above the top wall / tower
constexpr float kBarTextScale  = 1.3f;
constexpr float kSmokeBelow    = 0.66f;   // tents start smoking below this health fraction
constexpr float kFireBelow     = 0.33f;

// Maps design units (relative to the center) to world units.
struct Pen {
    Vector2 c;
    float k;
    Vector2 p(float x, float y) const { return Vector2(c.x + x * k, c.y + y * k); }
    float s(float v) const { return v * k; }
};

void wallRun(ShapeBatch& b, const Pen& pen, Vector2 a, Vector2 z) {
    const Vector2 wa = pen.p(a.x, a.y), wz = pen.p(z.x, z.y);
    b.line(wa, wz, pen.s(kWallThickness), kWall);
    const float len = Vector2::distance(a, z);
    const int panels = std::max(1, static_cast<int>(std::round(len / kWallPanel)));
    const bool horizontal = std::fabs(z.y - a.y) < 1e-3f;
    for (int i = 0; i <= panels; ++i) {
        const Vector2 d = a + (z - a) * (static_cast<float>(i) / panels);
        const Vector2 w = pen.p(d.x, d.y);
        // seam across the wall, then the post on top of it
        if (horizontal) b.rect(w.x, w.y, pen.s(1.0f), pen.s(kWallThickness), kWallSeam);
        else            b.rect(w.x, w.y, pen.s(kWallThickness), pen.s(1.0f), kWallSeam);
        b.rect(w.x, w.y, pen.s(kPostSize), pen.s(kPostSize), kWallPost);
        b.rect(w.x, w.y, pen.s(kPostSize * 0.55f), pen.s(kPostSize * 0.55f), kWallPostTop);
    }
}

void tower(ShapeBatch& b, const Pen& pen, const TowerDef& t, bool top) {
    const Vector2 c = pen.p(t.x, t.y);
    const float h = pen.s(kTowerFoot * 0.5f);
    if (!top) {
        // Frame below the deck: shadow, 4 legs, lattice bracing.
        b.rect(c.x + pen.s(4.0f), c.y + pen.s(5.0f), 2 * h, 2 * h, kShadow);
        const Vector2 l[4] = {{c.x - h, c.y - h}, {c.x + h, c.y - h}, {c.x + h, c.y + h}, {c.x - h, c.y + h}};
        for (int i = 0; i < 4; ++i) b.line(l[i], l[(i + 1) % 4], pen.s(kTowerLatticeW), kTowerLattice);
        b.line(l[0], l[2], pen.s(kTowerLatticeW), kTowerLattice);
        b.line(l[1], l[3], pen.s(kTowerLatticeW), kTowerLattice);
        for (const Vector2& v : l) b.rect(v.x, v.y, pen.s(kTowerLegSize), pen.s(kTowerLegSize), kTowerLeg);
    } else {
        // Deck and roof stand taller than the wall, so they're drawn after it.
        const float d = pen.s(kTowerDeckSize), r = pen.s(kTowerRoofSize);
        b.rect(c.x + pen.s(2.0f), c.y + pen.s(2.5f), d, d, kShadow);
        b.rect(c.x, c.y, d, d, kTowerDeck);
        b.rectOutline(c.x - d / 2, c.y - d / 2, d, d, pen.s(1.0f), kTowerLeg);
        b.rect(c.x, c.y, r, r, kTowerRoof);
        b.line(Vector2(c.x - r / 2, c.y - r / 2), Vector2(c.x + r / 2, c.y + r / 2), pen.s(0.8f), kTowerRoofLine);
        b.line(Vector2(c.x + r / 2, c.y - r / 2), Vector2(c.x - r / 2, c.y + r / 2), pen.s(0.8f), kTowerRoofLine);
    }
}

void gateLeaf(ShapeBatch& b, const Pen& pen, float x0, float x1, float y) {
    const Vector2 a = pen.p(x0, y), z = pen.p(x1, y);
    b.line(a, z, pen.s(kGateThickness), kGateFrame);
    for (float x = x0 + kGateBarStep * 0.5f; x < x1; x += kGateBarStep) {   // tops of the vertical bars
        const Vector2 w = pen.p(x, y);
        b.rect(w.x, w.y, pen.s(kGateBarSize), pen.s(kGateBarSize), kGateBar);
    }
    b.rect(a.x, a.y, pen.s(kGateThickness + 1), pen.s(kGateThickness + 1), kGateFrame);
    b.rect(z.x, z.y, pen.s(kGateThickness + 1), pen.s(kGateThickness + 1), kGateFrame);
}

}  // namespace

void HomeBase::draw(ShapeBatch& g, ShapeBatch& over, float health, float maxHealth, float time) const {
    const Pen pen{center, halfSize / kDesignHalf};
    const float H = kDesignHalf;
    const float gateX = cfg::kBaseGateOffsetX / pen.k;          // Config.h values are world units
    const float gateHalf = cfg::kBaseGateWidth * 0.5f / pen.k;
    const float gateL = gateX - gateHalf, gateR = gateX + gateHalf;

    // 1) ground pad (asphalt)
    {
        const float side = pen.s(2 * (H + kPadMargin));
        g.rect(center.x + pen.s(4.0f), center.y + pen.s(5.0f), side, side, kShadow);
        g.rect(center.x, center.y, side, side, kAsphalt);
        g.rectOutline(center.x - side / 2, center.y - side / 2, side, side, pen.s(2.0f), kAsphaltEdge);
        for (const Patch& q : kPatches) {
            const Vector2 w = pen.p(q.x, q.y);
            g.roundRect(w.x, w.y, pen.s(q.w), pen.s(q.h), pen.s(4.0f), kAsphaltPatch);
        }
    }

    // 2) painted lines: a parking/pad rectangle around each tent
    for (const TentDef& t : kTents) {
        const Vector2 tl = pen.p(t.x - t.w / 2 - kPadLineMargin, t.y - t.h / 2 - kPadLineMargin);
        g.rectOutline(tl.x, tl.y, pen.s(t.w + 2 * kPadLineMargin), pen.s(t.h + 2 * kPadLineMargin),
                      pen.s(kPadLineWidth), kPaint);
    }

    // 3) tents (arched hangars)
    for (const TentDef& t : kTents) {
        const Vector2 c = pen.p(t.x, t.y);
        const float w = pen.s(t.w), h = pen.s(t.h), r = pen.s(kTentCorner);
        g.roundRect(c.x + pen.s(kShadowOffset), c.y + pen.s(kShadowOffset), w, h, r, kShadow);
        // dark opening at one end (drawn first so the roof overlaps its inner half)
        g.roundRect(c.x + t.door * w * 0.5f, c.y, pen.s(kTentDoorDepth), h * kTentDoorFrac, pen.s(2.0f), kTentOpening);
        g.roundRect(c.x, c.y, w, h, r, kTent);
        g.roundRect(c.x, c.y, w - pen.s(6.0f), h * kTentRidgeFrac, h * kTentRidgeFrac * 0.5f, kTentRidge);
        // ribs across the arch, only on the straight part of the roof
        for (float x = -t.w / 2 + kTentCorner; x <= t.w / 2 - kTentCorner + 0.01f; x += kTentRibSpacing) {
            const Vector2 v = pen.p(t.x + x, t.y);
            g.rect(v.x, v.y, pen.s(kTentRibWidth), h - pen.s(2.0f), kTentRib);
        }
    }

    // 4) crates
    for (const CrateDef& cr : kCrates) {
        const Vector2 c = pen.p(cr.x, cr.y);
        const float sz = pen.s(cr.size);
        g.rect(c.x + pen.s(1.5f), c.y + pen.s(2.0f), sz, sz, kShadow);
        g.rect(c.x, c.y, sz, sz, &cr == &kCrates[3] ? kCrateTop : kCrate);
        g.rectOutline(c.x - sz / 2, c.y - sz / 2, sz, sz, pen.s(1.0f), kCrateEdge);
        g.line(Vector2(c.x - sz / 2, c.y - sz / 2), Vector2(c.x + sz / 2, c.y + sz / 2), pen.s(0.9f), kCrateEdge);
    }

    // 5) guard booth (blue roof)
    {
        const Vector2 c = pen.p(kBoothX, kBoothY);
        const float w = pen.s(kBoothW), h = pen.s(kBoothH);
        g.rect(c.x + pen.s(2.5f), c.y + pen.s(3.0f), w, h, kShadow);
        g.rect(c.x, c.y, w, h, kBoothWall);
        g.roundRect(c.x, c.y - pen.s(0.5f), w - pen.s(2.5f), h - pen.s(3.5f), pen.s(1.5f), kBoothRoof);
        g.rect(c.x, c.y - pen.s(0.5f), w - pen.s(2.5f), pen.s(1.0f), kBoothRidge);
        g.rect(c.x, c.y + h / 2 - pen.s(0.9f), w * 0.6f, pen.s(1.4f), kBoothWindow);   // window facing the gate
    }

    // 6) watchtowers: frame (deck + roof come after the walls)
    for (const TowerDef& t : kTowers) tower(g, pen, t, false);

    // 7) perimeter wall (bottom wall leaves the gate opening)
    wallRun(g, pen, Vector2(-H, -H), Vector2(H, -H));      // top
    wallRun(g, pen, Vector2(-H, -H), Vector2(-H, H));      // left
    wallRun(g, pen, Vector2(H, -H), Vector2(H, H));        // right
    wallRun(g, pen, Vector2(-H, H), Vector2(gateL, H));    // bottom, left of the gate
    wallRun(g, pen, Vector2(gateR, H), Vector2(H, H));     // bottom, right of the gate
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2) {
            const Vector2 w = pen.p(sx * H, sy * H);
            g.rect(w.x, w.y, pen.s(kCornerPost), pen.s(kCornerPost), kWallPost);
            g.rect(w.x, w.y, pen.s(kCornerPost * 0.55f), pen.s(kCornerPost * 0.55f), kWallPostTop);
        }
    for (const TowerDef& t : kTowers) tower(g, pen, t, true);

    // 8) gate: rail across the opening, two barred leaves slid open behind the wall
    g.line(pen.p(gateL, H), pen.p(gateR, H), pen.s(1.5f), kGateRail);
    const float leafY = H - kWallThickness * 0.5f - kGateThickness * 0.5f - 0.5f;
    const float leaf = gateHalf;
    gateLeaf(g, pen, gateL - leaf, gateL, leafY);
    gateLeaf(g, pen, gateR, std::min(gateR + leaf, H - kWallThickness), leafY);

    // ---- overlay: damage smoke/fire and the health bar
    const float frac = maxHealth > 0.0f ? clamp(health / maxHealth, 0.0f, 1.0f) : 0.0f;
    const int burning = frac < kFireBelow ? 2 : frac < kSmokeBelow ? 1 : 0;
    static const int kBurnOrder[] = {0, 3};
    for (int b = 0; b < burning; ++b) {
        const TentDef& t = kTents[kBurnOrder[b]];
        const Vector2 c = pen.p(t.x + t.w * 0.18f, t.y);
        if (frac < kFireBelow) {
            const float flick = 0.75f + 0.25f * std::sin(time * 17.0f + b * 2.0f);
            over.circle(c.x, c.y, pen.s(6.0f) * flick, kFire.withAlpha(0.85f));
            over.circle(c.x, c.y, pen.s(3.0f) * flick, Color(1.0f, 0.9f, 0.5f, 0.9f));
        }
        for (int i = 0; i < 6; ++i) {
            const float ph = std::fmod(time * 0.45f + i / 6.0f + b * 0.37f, 1.0f);
            over.circle(c.x + pen.s(std::sin(time + i * 1.7f) * 4.0f + ph * 14.0f), c.y - pen.s(ph * 34.0f),
                        pen.s(4.0f + ph * 9.0f), kSmoke.withAlpha(0.5f * (1.0f - ph)));
        }
    }

    const float top = center.y - halfSize - pen.s(kTowerFoot * 0.5f) - kBarGap;
    const float x0 = center.x - kBarWidth / 2;
    over.rectTL(x0 - 2, top - 2, kBarWidth + 4, kBarHeight + 4, kBarBack);
    over.rectTL(x0, top, kBarWidth * frac, kBarHeight, frac > kSmokeBelow ? kBarGood : frac > kFireBelow ? kBarWarn : kBarBad);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "HOME BASE  %.0f / %.0f", health, maxHealth);
    over.textCentered(center.x, top - 14.0f, buf, kBarTextScale, kBarText);
}
