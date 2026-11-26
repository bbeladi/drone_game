#ifndef SHAPE_RENDERER_H
#define SHAPE_RENDERER_H

#include <vector>
#include <glad/gl.h>
#include "utils.h"

struct Color {
    float r, g, b, a;
    Color(float r_ = 1, float g_ = 1, float b_ = 1, float a_ = 1) : r(r_), g(g_), b(b_), a(a_) {}
    Color withAlpha(float na) const { return Color(r, g, b, na); }
    Color scaled(float k) const { return Color(r * k, g * k, b * k, a); }
};

enum ShapeKind { SHAPE_RECT = 0, SHAPE_CIRCLE = 1, SHAPE_RING = 2, SHAPE_TRIANGLE = 3, SHAPE_ROUNDRECT = 4 };

struct ShapeInstance {
    float x, y, w, h;           // center + full size
    float rot, kind, param, pad;
    float r, g, b, a;
};

// CPU-side list of shapes; drawn by ShapeRenderer in ONE instanced draw call.
// Works in any coordinate space (world units or screen pixels): the view
// transform passed to draw() decides.
class ShapeBatch {
public:
    std::vector<ShapeInstance> items;

    void clear() { items.clear(); }
    void rect(float cx, float cy, float w, float h, const Color& c, float rot = 0.0f);
    void rectTL(float x, float y, float w, float h, const Color& c);
    void rectOutline(float x, float y, float w, float h, float t, const Color& c);
    // Rectangle with rounded corners (corner radius in the same units as w/h).
    void roundRect(float cx, float cy, float w, float h, float radius, const Color& c, float rot = 0.0f);
    void circle(float cx, float cy, float r, const Color& c);
    void ring(float cx, float cy, float r, float thickness, const Color& c);
    void triangle(float cx, float cy, float size, float rot, const Color& c);
    void line(const Vector2& a, const Vector2& b, float thickness, const Color& c);

    // Text via stb_easy_font. (x, y) = top-left, y pointing down. Supports '\n'.
    void text(float x, float y, const char* s, float scale, const Color& c);
    // Like text() but shrinks the scale so the string fits in maxWidth.
    void textFit(float x, float y, const char* s, float scale, float maxWidth, const Color& c);
    void textCentered(float cx, float y, const char* s, float scale, const Color& c);
    static float textWidth(const char* s, float scale);
    static float lineHeight(float scale) { return 12.0f * scale; }
};

class ShapeRenderer {
public:
    bool init();
    void shutdown();
    // view = {scaleX, scaleY, offsetX, offsetY}: clip = pos * scale + offset
    void draw(const ShapeBatch& batch, const float view[4]);

private:
    GLuint program_ = 0, vao_ = 0, quadVbo_ = 0, instanceVbo_ = 0;
    GLint uView_ = -1;
};

#endif
