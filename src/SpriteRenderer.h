#ifndef SPRITE_RENDERER_H
#define SPRITE_RENDERER_H

#include <vector>
#include <glad/gl.h>

// Per-instance data for one sprite (48 bytes).
struct SpriteInstance {
    float x, y, angle, half;      // center, rotation (radians), half-size of the art in world/screen units
    float r, g, b, a;             // team tint (applied to TEAM pixels) + overall alpha
    float cell, flash, uvScale, pad;  // atlas cell (sprite*6 + frame), hit flash 0..1, art/cell ratio
};

// Instances for one SpriteRenderer::draw() call (= one glDrawArraysInstanced).
class SpriteBatch {
public:
    std::vector<SpriteInstance> items;
    void clear() { items.clear(); }
    // sprite: sprites::Sprite, frame: sprites::frameIndex(...) (or explosion frame 0..3)
    void add(float x, float y, float angle, float half, int sprite, int frame,
             float r, float g, float b, float a = 1.0f, float flash = 0.0f);
    static SpriteInstance make(float x, float y, float angle, float half, int sprite, int frame,
                               float r, float g, float b, float a = 1.0f, float flash = 0.0f);
};

// Draws a SpriteBatch with the procedurally generated pixel-art atlas
// (GL_NEAREST: crisp pixels, no blurring).
class SpriteRenderer {
public:
    bool init();
    void shutdown();
    // view = {scaleX, scaleY, offsetX, offsetY}: clip = pos * scale + offset
    void draw(const SpriteBatch& batch, const float view[4]);

private:
    GLuint program_ = 0, vao_ = 0, quadVbo_ = 0, instanceVbo_ = 0, texture_ = 0;
    GLint uView_ = -1, uAtlas_ = -1, uGrid_ = -1;
};

#endif
