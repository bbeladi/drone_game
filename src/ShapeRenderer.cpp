#include "ShapeRenderer.h"
#include "GLUtil.h"

#include <cmath>
#include <cstddef>
#include <cstring>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "stb_easy_font.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

// ------------------------------------------------------------------ batch

void ShapeBatch::rect(float cx, float cy, float w, float h, const Color& c, float rot) {
    items.push_back({cx, cy, w, h, rot, static_cast<float>(SHAPE_RECT), 0.0f, 0.0f, c.r, c.g, c.b, c.a});
}

void ShapeBatch::rectTL(float x, float y, float w, float h, const Color& c) {
    rect(x + w * 0.5f, y + h * 0.5f, w, h, c);
}

void ShapeBatch::rectOutline(float x, float y, float w, float h, float t, const Color& c) {
    rectTL(x, y, w, t, c);
    rectTL(x, y + h - t, w, t, c);
    rectTL(x, y, t, h, c);
    rectTL(x + w - t, y, t, h, c);
}

void ShapeBatch::roundRect(float cx, float cy, float w, float h, float radius, const Color& c, float rot) {
    const float r = clamp(radius, 0.0f, 0.5f * std::min(w, h));
    items.push_back({cx, cy, w, h, rot, static_cast<float>(SHAPE_ROUNDRECT), r, 0.0f, c.r, c.g, c.b, c.a});
}

void ShapeBatch::circle(float cx, float cy, float r, const Color& c) {
    items.push_back({cx, cy, 2 * r, 2 * r, 0.0f, static_cast<float>(SHAPE_CIRCLE), 0.0f, 0.0f, c.r, c.g, c.b, c.a});
}

void ShapeBatch::ring(float cx, float cy, float r, float thickness, const Color& c) {
    const float frac = r > 0.0f ? clamp(thickness / r, 0.0f, 1.0f) : 1.0f;
    items.push_back({cx, cy, 2 * r, 2 * r, 0.0f, static_cast<float>(SHAPE_RING), frac, 0.0f, c.r, c.g, c.b, c.a});
}

void ShapeBatch::triangle(float cx, float cy, float size, float rot, const Color& c) {
    items.push_back({cx, cy, 2 * size, 2 * size, rot, static_cast<float>(SHAPE_TRIANGLE), 0.0f, 0.0f, c.r, c.g, c.b, c.a});
}

void ShapeBatch::line(const Vector2& a, const Vector2& b, float thickness, const Color& c) {
    const Vector2 d = b - a;
    const float len = d.length();
    if (len < 1e-4f) return;
    rect((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, len, thickness, c, std::atan2(d.y, d.x));
}

namespace {
struct EasyFontVertex { float x, y, z; unsigned char color[4]; };
EasyFontVertex g_fontBuf[12000];   // ~3000 quads per call
char g_textBuf[2048];

const char* copyText(const char* s) {
    std::strncpy(g_textBuf, s, sizeof(g_textBuf) - 1);
    g_textBuf[sizeof(g_textBuf) - 1] = '\0';
    return g_textBuf;
}
}

void ShapeBatch::text(float x, float y, const char* s, float scale, const Color& c) {
    copyText(s);
    unsigned char col[4] = {255, 255, 255, 255};
    const int quads = stb_easy_font_print(0.0f, 0.0f, g_textBuf, col, g_fontBuf, static_cast<int>(sizeof(g_fontBuf)));
    for (int q = 0; q < quads; ++q) {
        const EasyFontVertex& v0 = g_fontBuf[q * 4 + 0];
        const EasyFontVertex& v2 = g_fontBuf[q * 4 + 2];
        rectTL(x + v0.x * scale, y + v0.y * scale, (v2.x - v0.x) * scale, (v2.y - v0.y) * scale, c);
    }
}

float ShapeBatch::textWidth(const char* s, float scale) {
    copyText(s);
    return static_cast<float>(stb_easy_font_width(g_textBuf)) * scale;
}

void ShapeBatch::textFit(float x, float y, const char* s, float scale, float maxWidth, const Color& c) {
    const float w = textWidth(s, scale);
    if (w > maxWidth && w > 0.0f) scale *= maxWidth / w;
    text(x, y, s, scale, c);
}

void ShapeBatch::textCentered(float cx, float y, const char* s, float scale, const Color& c) {
    text(cx - textWidth(s, scale) * 0.5f, y, s, scale, c);
}

// --------------------------------------------------------------- renderer

namespace {
const char* kVertexSrc = R"(#version 330 core
layout(location = 0) in vec2 aCorner;   // [-0.5, 0.5]^2
layout(location = 1) in vec4 aRect;     // center.xy, size.wh
layout(location = 2) in vec4 aParams;   // rotation, kind, param, -
layout(location = 3) in vec4 aColor;
uniform vec4 uView;
out vec2 vUv;
out vec4 vColor;
flat out float vKind;
flat out float vParam;
flat out vec2 vSize;
void main() {
    vec2 local = aCorner * aRect.zw;
    float c = cos(aParams.x), s = sin(aParams.x);
    vec2 p = aRect.xy + vec2(local.x * c - local.y * s, local.x * s + local.y * c);
    gl_Position = vec4(p * uView.xy + uView.zw, 0.0, 1.0);
    vUv = aCorner * 2.0;
    vColor = aColor;
    vKind = aParams.y;
    vParam = aParams.z;
    vSize = aRect.zw;
}
)";

const char* kFragmentSrc = R"(#version 330 core
in vec2 vUv;
in vec4 vColor;
flat in float vKind;
flat in float vParam;
flat in vec2 vSize;
out vec4 FragColor;
void main() {
    float a = 1.0;
    if (vKind > 3.5) {                           // rounded rect, vParam = corner radius
        vec2 hs = vSize * 0.5;                   // ("half" is a reserved word in GLSL)
        vec2 q = abs(vUv * hs) - (hs - vec2(vParam));
        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vParam;
        float aa = max(fwidth(d), 1e-4);
        a = 1.0 - smoothstep(-aa, 0.0, d);
    } else if (vKind > 0.5 && vKind < 2.5) {     // circle / ring
        float d = length(vUv);
        float aa = max(fwidth(d), 1e-4);
        a = 1.0 - smoothstep(1.0 - aa, 1.0, d);
        if (vKind > 1.5) {
            float inner = 1.0 - vParam;
            a *= smoothstep(inner - aa, inner, d);
        }
    } else if (vKind > 2.5) {                    // triangle pointing +X (kind 3)
        if (abs(vUv.y) > (1.0 - vUv.x) * 0.5) discard;
    }
    if (a <= 0.0) discard;
    FragColor = vec4(vColor.rgb, vColor.a * a);
}
)";

const float kQuad[] = {
    -0.5f, -0.5f,  0.5f, -0.5f,  0.5f, 0.5f,
    -0.5f, -0.5f,  0.5f,  0.5f, -0.5f, 0.5f,
};
}

bool ShapeRenderer::init() {
    program_ = glutil::createProgram(kVertexSrc, kFragmentSrc);
    if (!program_) return false;
    uView_ = glGetUniformLocation(program_, "uView");

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    glGenBuffers(1, &quadVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glGenBuffers(1, &instanceVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    const GLsizei stride = sizeof(ShapeInstance);
    for (int a = 0; a < 3; ++a) {
        glEnableVertexAttribArray(1 + a);
        glVertexAttribPointer(1 + a, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<void*>(static_cast<size_t>(a) * 4 * sizeof(float)));
        glVertexAttribDivisor(1 + a, 1);
    }
    glBindVertexArray(0);
    return true;
}

void ShapeRenderer::shutdown() {
    if (instanceVbo_) glDeleteBuffers(1, &instanceVbo_);
    if (quadVbo_) glDeleteBuffers(1, &quadVbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
    instanceVbo_ = quadVbo_ = vao_ = program_ = 0;
}

void ShapeRenderer::draw(const ShapeBatch& batch, const float view[4]) {
    if (batch.items.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.items.size() * sizeof(ShapeInstance)),
                 batch.items.data(), GL_STREAM_DRAW);
    glUseProgram(program_);
    glUniform4f(uView_, view[0], view[1], view[2], view[3]);
    glBindVertexArray(vao_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(batch.items.size()));
    glBindVertexArray(0);
}
