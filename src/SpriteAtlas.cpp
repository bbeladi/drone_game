// =============================================================================
//  PIXEL ART: all drone sprites are drawn here, pixel by pixel, at startup.
//  Tweak the palette below or the per-type draw functions at the bottom.
//  Every sprite faces +X (right); the renderer rotates it.
// =============================================================================
#include "SpriteAtlas.h"
#include "Config.h"

#include <algorithm>
#include <cmath>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace sprites {

namespace {

struct Px { uint8_t r, g, b, a; };
constexpr Px rgb(int r, int g, int b) { return {uint8_t(r), uint8_t(g), uint8_t(b), 255}; }
// Team pixel: grey intensity, tinted by the instance's team color in the shader.
constexpr Px team(int i) { return {uint8_t(i), uint8_t(i), uint8_t(i), 128}; }

// ---------------------------------------------------------------- palette
const Px kOutline     = rgb(14, 16, 22);
const Px kBody        = rgb(44, 50, 62);
const Px kBodyLight   = rgb(66, 74, 90);
const Px kPanel       = rgb(112, 124, 146);
const Px kPanelHi     = rgb(170, 182, 200);
const Px kArm         = rgb(84, 90, 104);
const Px kArmDark     = rgb(52, 56, 68);
const Px kHub         = rgb(28, 28, 34);
const Px kBlade       = rgb(186, 192, 202);
const Px kSteel       = rgb(152, 158, 170);
const Px kSteelDark   = rgb(90, 96, 108);
const Px kCrystal     = rgb(90, 250, 225);
const Px kCrystalDark = rgb(36, 150, 140);
const Px kYellow      = rgb(250, 206, 40);
const Px kBlack       = rgb(24, 24, 26);
const Px kBomb        = rgb(36, 38, 46);
const Px kBombHi      = rgb(110, 114, 128);
const Px kArmor       = rgb(96, 102, 116);
const Px kArmorHi     = rgb(140, 146, 160);
const Px kRivet       = rgb(190, 196, 206);
const Px kTrim        = team(205);
const Px kLedOn       = team(255);
const Px kLedOff      = team(70);
const Px kGlow        = team(150);

// ---------------------------------------------------------------- canvas
// Draws into one sprite's art square (size S) inside its atlas cell.
struct Canvas {
    std::vector<uint8_t>& img;
    int x0, y0, S;

    void set(int x, int y, Px c) {
        if (x < 0 || y < 0 || x >= S || y >= S) return;
        uint8_t* p = &img[(static_cast<size_t>(y0 + y) * kAtlasW + (x0 + x)) * 4];
        p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = c.a;
    }
    void rect(int x, int y, int w, int h, Px c) {
        for (int j = y; j < y + h; ++j)
            for (int i = x; i < x + w; ++i) set(i, j, c);
    }
    void frame(int x, int y, int w, int h, Px c) {
        rect(x, y, w, 1, c); rect(x, y + h - 1, w, 1, c);
        rect(x, y, 1, h, c); rect(x + w - 1, y, 1, h, c);
    }
    // Pixel (i, j) is inside if its center is within r of (cx, cy).
    void disc(float cx, float cy, float r, Px c) {
        for (int j = 0; j < S; ++j)
            for (int i = 0; i < S; ++i) {
                const float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
                if (dx * dx + dy * dy <= r * r) set(i, j, c);
            }
    }
    void line(float ax, float ay, float bx, float by, Px c, int thick = 1) {
        const float len = std::sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay));
        const int steps = static_cast<int>(len * 3.0f) + 1;
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / steps;
            const float x = ax + (bx - ax) * t, y = ay + (by - ay) * t;
            if (thick <= 1) set(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), c);
            else disc(x, y, thick * 0.5f, c);
        }
    }
    // Filled triangle pointing +X: base at x = xb (half-height hh), tip at x = xt.
    void wedge(float xb, float xt, float cy, float hh, Px c) {
        for (int j = 0; j < S; ++j)
            for (int i = 0; i < S; ++i) {
                const float x = i + 0.5f, y = j + 0.5f;
                if (x < xb || x > xt) continue;
                const float allowed = hh * (1.0f - (x - xb) / (xt - xb));
                if (std::fabs(y - cy) <= allowed + 0.25f) set(i, j, c);
            }
    }
};

uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

// ---------------------------------------------------------------- base quadcopter
struct QuadSpec {
    float bodyW, bodyH;   // body size (pixels); W is along the facing direction
    float arm;            // rotor center offset from the middle on each axis
    float rotorLen;       // half-length of the blade pair
    int armThick;
    int ledSize;          // 1 or 2 pixels
    bool armor;           // armor plates on the body
    bool glow;            // glowing halo around LEDs (boss)
};

void drawQuad(Canvas& c, const QuadSpec& q, int rotorFrame, bool ledOn) {
    const float m = c.S * 0.5f;   // center
    const int bx = static_cast<int>(std::round(m - q.bodyW / 2));
    const int by = static_cast<int>(std::round(m - q.bodyH / 2));
    const int bw = static_cast<int>(q.bodyW), bh = static_cast<int>(q.bodyH);
    const float sx[4] = {1, -1, -1, 1}, sy[4] = {1, 1, -1, -1};

    // Arms: from the body corners out to the rotors (X shape).
    for (int k = 0; k < 4; ++k) {
        const float rx = m + sx[k] * q.arm, ry = m + sy[k] * q.arm;
        c.line(m + sx[k] * q.bodyW * 0.3f, m + sy[k] * q.bodyH * 0.3f, rx, ry, kArmDark, q.armThick + 1);
        c.line(m + sx[k] * q.bodyW * 0.3f, m + sy[k] * q.bodyH * 0.3f, rx, ry, kArm, q.armThick);
    }
    // Rotors: hub + two thin blades (one line through the hub). Opposite rotors spin the other way.
    for (int k = 0; k < 4; ++k) {
        const float rx = m + sx[k] * q.arm, ry = m + sy[k] * q.arm;
        const float dir = (k % 2 == 0) ? 1.0f : -1.0f;
        const float a = (0.26f + dir * rotorFrame * 1.047f);   // 60 degrees per frame
        const float ux = std::cos(a) * q.rotorLen, uy = std::sin(a) * q.rotorLen;
        c.line(rx - ux, ry - uy, rx + ux, ry + uy, kBlade, 1);
        c.set(static_cast<int>(rx), static_cast<int>(ry), kHub);
        if (q.armThick >= 2) c.set(static_cast<int>(rx) - 1, static_cast<int>(ry), kHub);
    }
    // LEDs on the arms (60% out).
    for (int k = 0; k < 4; ++k) {
        const float lx = m + sx[k] * q.arm * 0.62f, ly = m + sy[k] * q.arm * 0.62f;
        if (q.glow) c.disc(lx, ly, q.ledSize + 0.9f, ledOn ? kGlow : team(100));
        const Px led = ledOn ? kLedOn : (q.glow ? team(170) : kLedOff);
        c.rect(static_cast<int>(lx) - (q.ledSize - 1) / 2, static_cast<int>(ly) - (q.ledSize - 1) / 2,
               q.ledSize, q.ledSize, led);
    }
    // Body: outline, fill, lighter top panel, highlight, team trim on the front edge.
    c.rect(bx - 1, by - 1, bw + 2, bh + 2, kOutline);
    c.rect(bx, by, bw, bh, kBody);
    if (q.armor) {
        c.rect(bx, by, bw, bh, kArmor);
        c.frame(bx, by, bw, bh, kArmorHi);
        for (int x = bx + 2; x < bx + bw - 2; x += 3) c.rect(x, by + 1, 1, bh - 2, kBodyLight);
        c.set(bx + 1, by + 1, kRivet); c.set(bx + bw - 2, by + 1, kRivet);
        c.set(bx + 1, by + bh - 2, kRivet); c.set(bx + bw - 2, by + bh - 2, kRivet);
    }
    if (bw >= 5 && bh >= 4) {
        const int pw = std::max(2, bw - 4), ph = std::max(1, bh / 2 - 1);
        c.rect(bx + 1, by + 1, pw, ph, q.armor ? kArmorHi : kPanel);
        c.rect(bx + 1, by + 1, pw, 1, kPanelHi);
    } else {
        c.set(bx, by, kBodyLight);
    }
    c.rect(bx + bw - 1, by, 1, bh, kTrim);    // front trim
    c.set(bx, by + bh / 2, kTrim);            // rear marker
}

// ---------------------------------------------------------------- friendly types
void drawMiner(Canvas& c, int f, bool led) {
    const float m = c.S * 0.5f;
    drawQuad(c, {10, 8, 9, 4, 2, 2, false, false}, f, led);
    // Drill bit on the front with spiral stripes.
    c.wedge(m + 5, m + 13, m, 3.0f, kSteel);
    for (int x = static_cast<int>(m) + 6; x < static_cast<int>(m) + 12; x += 2)
        c.line(x + 0.5f, m - 2.5f, x + 1.5f, m + 2.5f, kSteelDark);
    c.rect(static_cast<int>(m) + 4, static_cast<int>(m) - 3, 2, 6, kSteelDark);
    // Crystal cargo pod at the back.
    const int px = static_cast<int>(m) - 10, py = static_cast<int>(m) - 3;
    c.rect(px - 1, py - 1, 6, 8, kOutline);
    c.rect(px, py, 4, 6, kCrystalDark);
    c.rect(px + 1, py + 1, 2, 3, kCrystal);
    c.set(px + 1, py + 1, rgb(220, 255, 250));
}

void drawGunner(Canvas& c, int f, bool led) {
    const float m = c.S * 0.5f;
    drawQuad(c, {10, 8, 9, 4, 2, 2, false, false}, f, led);
    const int cx = static_cast<int>(m), cy = static_cast<int>(m);
    // Barrel pointing forward.
    c.rect(cx, cy - 2, 14, 4, kOutline);
    c.rect(cx, cy - 1, 13, 2, kSteelDark);
    c.rect(cx, cy - 1, 13, 1, kSteel);
    c.rect(cx + 11, cy - 2, 2, 4, team(230));   // muzzle
    // Turret base.
    c.disc(m, m, 3.6f, kOutline);
    c.disc(m, m, 2.8f, kSteel);
    c.set(cx - 1, cy - 2, kPanelHi);
}

void drawBomb(Canvas& c, int f, bool led) {
    const float m = c.S * 0.5f;
    drawQuad(c, {13, 11, 10, 4.5f, 3, 2, false, false}, f, led);
    // Round bomb pod with fins and a team band.
    c.rect(static_cast<int>(m) - 9, static_cast<int>(m) - 4, 3, 8, kOutline);
    c.rect(static_cast<int>(m) - 8, static_cast<int>(m) - 3, 2, 6, kSteelDark);
    c.disc(m, m, 6.2f, kOutline);
    c.disc(m, m, 5.3f, kBomb);
    c.disc(m - 1.5f, m - 1.5f, 2.0f, kBombHi);
    c.set(static_cast<int>(m) - 2, static_cast<int>(m) - 3, kPanelHi);
    for (int j = -4; j <= 4; ++j) c.set(static_cast<int>(m) + 2, static_cast<int>(m) + j, team(200));
}

void drawKamikaze(Canvas& c, int f, bool led) {
    const float m = c.S * 0.5f;
    drawQuad(c, {9, 7, 9, 4, 2, 2, false, false}, f, led);
    // Warhead nose with yellow/black warning stripes.
    c.wedge(m + 3, m + 14, m, 4.5f, kOutline);
    c.wedge(m + 3, m + 13, m, 3.6f, kYellow);
    for (int x = static_cast<int>(m) + 4; x < static_cast<int>(m) + 13; ++x) {
        if (((x - static_cast<int>(m)) / 2) % 2 == 0) continue;
        for (int y = 0; y < c.S; ++y) {
            const uint8_t* p = &c.img[(static_cast<size_t>(c.y0 + y) * kAtlasW + c.x0 + x) * 4];
            if (p[3] == 255 && p[0] == kYellow.r && p[1] == kYellow.g) c.set(x, y, kBlack);
        }
    }
    c.set(static_cast<int>(m) + 12, static_cast<int>(m), team(255));   // fuse light
}

// Kamikaze Factory, seen from above, drawn upright (not rotated in game).
// f = smoke puff frame, led = "drone ready" light.
void drawFactory(Canvas& c, int f, bool led) {
    const Px kConcrete = rgb(78, 82, 88), kConcreteHi = rgb(104, 108, 114), kSmoke = rgb(150, 152, 158);
    // Concrete pad.
    c.rect(0, 2, 30, 28, kOutline);
    c.rect(1, 3, 28, 26, kConcrete);
    c.rect(1, 3, 28, 1, kConcreteHi);
    // Main hall: corrugated team-colored roof.
    c.rect(2, 7, 21, 19, kOutline);
    c.rect(3, 8, 19, 17, team(150));
    for (int x = 4; x < 22; x += 3) c.rect(x, 8, 1, 17, team(110));
    c.rect(3, 8, 19, 1, team(210));
    // Launch rail across the roof with a parked-drone cradle.
    c.rect(3, 11, 19, 3, kOutline);
    c.rect(3, 12, 19, 1, kSteel);
    c.rect(16, 10, 5, 5, kSteelDark);
    c.frame(16, 10, 5, 5, kOutline);
    // Hangar door with hazard stripes.
    c.rect(6, 21, 13, 6, kOutline);
    c.rect(7, 22, 11, 4, kSteelDark);
    for (int x = 7; x < 18; ++x) c.set(x, 25, ((x / 2) % 2) ? kYellow : kBlack);
    for (int y = 22; y < 25; ++y) c.rect(7, y, 11, 1, (y % 2) ? kSteelDark : kArm);
    // Ready light on the roof.
    c.rect(8, 16, 5, 4, kOutline);
    c.rect(9, 17, 3, 2, led ? kLedOn : kLedOff);
    // Smokestack (top right) with an animated smoke puff.
    c.disc(25.5f, 9.5f, 3.6f, kOutline);
    c.disc(25.5f, 9.5f, 2.7f, kSteelDark);
    c.disc(25.5f, 9.5f, 1.5f, kBlack);
    const float py = 5.0f - f * 1.5f, pr = 1.6f + f * 0.6f;
    c.disc(25.5f + f * 0.7f, py, pr, kSmoke);
    // Fuel tank (bottom right).
    c.disc(25.5f, 22.5f, 3.2f, kOutline);
    c.disc(25.5f, 22.5f, 2.4f, kYellow);
    c.set(24, 21, rgb(255, 240, 150));
}

// ---------------------------------------------------------------- enemy types
void drawEnemyBasic(Canvas& c, int f, bool led)  { drawQuad(c, {6, 5, 5, 2.5f, 1, 1, false, false}, f, led); }
void drawEnemyScout(Canvas& c, int f, bool led)  { drawQuad(c, {5, 3, 5.5f, 2.0f, 1, 1, false, false}, f, led); }
void drawEnemyTank(Canvas& c, int f, bool led)   {
    drawQuad(c, {10, 9, 7, 3.0f, 2, 1, true, false}, f, led);
    // Side armor skirts.
    const int m = c.S / 2;
    c.rect(m - 4, m - 6, 8, 1, kArmorHi);
    c.rect(m - 4, m + 5, 8, 1, kArmorHi);
}
void drawEnemySwarm(Canvas& c, int f, bool led) {
    // Tiny: a 2x2 body, 4 rotor pixels that flicker, 1 LED.
    c.rect(3, 3, 2, 2, kBody);
    c.set(4, 3, kBodyLight);
    const Px rotor = f == 0 ? kBlade : f == 1 ? kSteelDark : kSteel;
    c.set(2, 2, kArm); c.set(5, 2, kArm); c.set(2, 5, kArm); c.set(5, 5, kArm);
    c.set(1, 1, rotor); c.set(6, 1, rotor); c.set(1, 6, rotor); c.set(6, 6, rotor);
    c.set(5, 3, led ? kLedOn : kLedOff);
    c.set(5, 4, kTrim);
}
void drawEnemyBoss(Canvas& c, int f, bool led) {
    const float m = c.S * 0.5f;
    drawQuad(c, {15, 13, 11, 5.0f, 3, 2, true, true}, f, led);
    // Extra armor: shoulder plates and a glowing core eye.
    const int cx = static_cast<int>(m), cy = static_cast<int>(m);
    c.rect(cx - 6, cy - 9, 12, 2, kArmor); c.rect(cx - 6, cy - 9, 12, 1, kArmorHi);
    c.rect(cx - 6, cy + 7, 12, 2, kArmor); c.rect(cx - 6, cy + 8, 12, 1, kArmorHi);
    c.disc(m + 3, m, 2.6f, kOutline);
    c.disc(m + 3, m, 1.8f, led ? team(255) : team(190));
    c.set(cx - 8, cy - 9, kRivet); c.set(cx + 5, cy - 9, kRivet);
}

// ---------------------------------------------------------------- explosion
void drawExplosion(Canvas& c, int frame) {
    const float m = c.S * 0.5f;
    const float r = 4.0f + frame * 3.6f;
    for (int j = 0; j < c.S; ++j)
        for (int i = 0; i < c.S; ++i) {
            const float dx = i + 0.5f - m, dy = j + 0.5f - m;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float jitter = (hash32(static_cast<uint32_t>(i * 131 + j * 7919 + frame * 31)) & 255) / 255.0f;
            const float edge = r + (jitter - 0.5f) * 2.5f;
            if (d > edge) continue;
            const float k = d / std::max(edge, 1.0f);
            Px p;
            if (frame >= 3)      p = k > 0.55f ? rgb(90, 80, 76) : (jitter > 0.6f ? rgb(250, 140, 40) : rgb(60, 54, 52));
            else if (k < 0.35f)  p = frame == 0 ? rgb(255, 255, 240) : rgb(255, 230, 120);
            else if (k < 0.7f)   p = rgb(255, 170, 50);
            else                 p = frame >= 2 ? rgb(170, 70, 30) : rgb(235, 100, 30);
            c.set(i, j, p);
        }
}

}  // namespace

int artSize(int sprite) {
    switch (sprite) {
        case SPR_MINER: case SPR_GUNNER: case SPR_KAMIKAZE: return 28;
        case SPR_BOMB:         return 30;
        case SPR_ENEMY_BASIC:  return 16;
        case SPR_ENEMY_SCOUT:  return 14;
        case SPR_ENEMY_TANK:   return 20;
        case SPR_ENEMY_SWARM:  return 8;
        case SPR_ENEMY_BOSS:   return 30;
        case SPR_FACTORY:      return 30;
        case SPR_EXPLOSION:    return 32;
        default:               return 32;
    }
}

std::vector<uint8_t> buildAtlas() {
    std::vector<uint8_t> img(static_cast<size_t>(kAtlasW) * kAtlasH * 4, 0);
    typedef void (*DrawFn)(Canvas&, int, bool);
    const DrawFn fns[SPR_EXPLOSION] = {drawMiner, drawGunner, drawBomb, drawKamikaze, drawEnemyBasic,
                                       drawEnemyScout, drawEnemyTank, drawEnemySwarm, drawEnemyBoss, drawFactory};
    for (int s = 0; s < SPR_COUNT; ++s) {
        const int frames = s == SPR_EXPLOSION ? kExplosionFrames : kFramesPerSprite;
        const int S = artSize(s);
        for (int f = 0; f < frames; ++f) {
            const int cell = s * kFramesPerSprite + f;
            const int off = (kCell - S) / 2;
            Canvas c{img, (cell % kCols) * kCell + off, (cell / kCols) * kCell + off, S};
            if (s == SPR_EXPLOSION) drawExplosion(c, f);
            else fns[s](c, f % kRotorFrames, f < kRotorFrames);
        }
    }
    return img;
}

bool writePng(const char* path, int w, int h, const uint8_t* rgba) {
    return stbi_write_png(path, w, h, 4, rgba, w * 4) != 0;
}

bool dumpAtlasPng(const char* path, int scale) {
    const std::vector<uint8_t> src = buildAtlas();
    const int W = kAtlasW * scale, H = kAtlasH * scale;
    std::vector<uint8_t> out(static_cast<size_t>(W) * H * 4);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const int sx = x / scale, sy = y / scale;
            const uint8_t* p = &src[(static_cast<size_t>(sy) * kAtlasW + sx) * 4];
            uint8_t* o = &out[(static_cast<size_t>(y) * W + x) * 4];
            const int cell = (sy / kCell) * kCols + sx / kCell;
            const int spr = cell / kFramesPerSprite;
            const bool enemy = spr >= SPR_ENEMY_BASIC && spr <= SPR_ENEMY_BOSS;
            const float* tint = enemy ? cfg::kEnemyTint : cfg::kFriendlyTint;
            const bool gridLine = (x % (kCell * scale) == 0) || (y % (kCell * scale) == 0);
            if (p[3] == 0) {
                const uint8_t bg = gridLine ? 60 : 28;
                o[0] = bg; o[1] = bg; o[2] = static_cast<uint8_t>(bg + 8); o[3] = 255;
            } else if (p[3] < 192) {
                for (int k = 0; k < 3; ++k) o[k] = static_cast<uint8_t>(std::min(255.0f, p[k] * tint[k] * 1.2f));
                o[3] = 255;
            } else {
                o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = 255;
            }
        }
    return writePng(path, W, H, out.data());
}

}  // namespace sprites
