#ifndef SPRITE_ATLAS_H
#define SPRITE_ATLAS_H

#include <cstdint>
#include <vector>

// Procedurally drawn pixel-art sprite sheet (generated at startup; no image files).
//
// Layout: 8 x 8 grid of 32x32 cells in a 256x256 RGBA texture.
// Each drone sprite has 6 animation frames in consecutive cells:
//   frame = rotorFrame (0..2) + (ledOn ? 0 : 3)
// (the Kamikaze Factory uses the same scheme: smoke frame 0..2, ready light on/off)
// so cell = sprite * kFramesPerSprite + frame. The explosion uses frames 0..3.
//
// Pixel encoding (read by the sprite shader):
//   alpha 0   -> transparent
//   alpha 128 -> TEAM pixel: RGB is a grey intensity, multiplied by the instance's team color
//   alpha 255 -> fixed color
namespace sprites {

constexpr int kCell = 32;
constexpr int kCols = 8;
constexpr int kRows = 8;
constexpr int kAtlasW = kCell * kCols;
constexpr int kAtlasH = kCell * kRows;
constexpr int kFramesPerSprite = 6;
constexpr int kRotorFrames = 3;
constexpr int kExplosionFrames = 4;

// Order of the first four matches cfg::DroneType; enemies are offset by
// SPR_ENEMY_BASIC + cfg::EnemyType.
enum Sprite {
    SPR_MINER, SPR_GUNNER, SPR_BOMB, SPR_KAMIKAZE,
    SPR_ENEMY_BASIC, SPR_ENEMY_SCOUT, SPR_ENEMY_TANK, SPR_ENEMY_SWARM, SPR_ENEMY_BOSS,
    SPR_FACTORY,     // Kamikaze Factory building (SPR_KAMIKAZE is the drone it launches)
    SPR_EXPLOSION,   // last: only 4 frames, fills the final cells of the 8x8 sheet
    SPR_COUNT
};

// Side length (pixels) of the art inside its 32x32 cell (centered).
int artSize(int sprite);

inline int frameIndex(int rotorFrame, bool ledOn) { return rotorFrame % kRotorFrames + (ledOn ? 0 : 3); }

// Builds the whole sheet: kAtlasW * kAtlasH * 4 bytes, row 0 = top.
std::vector<uint8_t> buildAtlas();

// Writes the sheet as a PNG preview, scaled up, with team pixels tinted
// (friendly sprites blue, enemy sprites red) on a dark background.
bool dumpAtlasPng(const char* path, int scale);

// Writes raw RGBA pixels (row 0 = top) to a PNG.
bool writePng(const char* path, int w, int h, const uint8_t* rgba);

}

#endif
