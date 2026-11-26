#include "SpriteRenderer.h"
#include "GLUtil.h"
#include "SpriteAtlas.h"

#include <cstddef>

SpriteInstance SpriteBatch::make(float x, float y, float angle, float half, int sprite, int frame,
                                 float r, float g, float b, float a, float flash) {
    SpriteInstance s;
    s.x = x; s.y = y; s.angle = angle; s.half = half;
    s.r = r; s.g = g; s.b = b; s.a = a;
    s.cell = static_cast<float>(sprite * sprites::kFramesPerSprite + frame);
    s.flash = flash;
    s.uvScale = static_cast<float>(sprites::artSize(sprite)) / sprites::kCell;
    s.pad = 0.0f;
    return s;
}

void SpriteBatch::add(float x, float y, float angle, float half, int sprite, int frame,
                      float r, float g, float b, float a, float flash) {
    items.push_back(make(x, y, angle, half, sprite, frame, r, g, b, a, flash));
}

namespace {
const char* kVertexSrc = R"(#version 330 core
layout(location = 0) in vec2 aCorner;    // [-0.5, 0.5]^2
layout(location = 1) in vec4 aXform;     // x, y, angle, half-size
layout(location = 2) in vec4 aTint;      // team rgb, alpha
layout(location = 3) in vec4 aSprite;    // cell, flash, uvScale, -
uniform vec4 uView;
uniform vec2 uGrid;                       // atlas columns, rows
out vec2 vUv;
out vec4 vTint;
out float vFlash;
void main() {
    vec2 local = aCorner * 2.0 * aXform.w;
    float c = cos(aXform.z), s = sin(aXform.z);
    vec2 p = aXform.xy + vec2(local.x * c - local.y * s, local.x * s + local.y * c);
    gl_Position = vec4(p * uView.xy + uView.zw, 0.0, 1.0);
    float cell = aSprite.x + 0.5;
    float row = floor(cell / uGrid.x);
    float col = floor(cell - row * uGrid.x);
    vUv = (vec2(col, row) + vec2(0.5) + aCorner * aSprite.z) / uGrid;
    vTint = aTint;
    vFlash = aSprite.y;
}
)";

const char* kFragmentSrc = R"(#version 330 core
in vec2 vUv;
in vec4 vTint;
in float vFlash;
uniform sampler2D uAtlas;
out vec4 FragColor;
void main() {
    vec4 t = texture(uAtlas, vUv);
    if (t.a < 0.25) discard;
    // alpha ~0.5 marks TEAM pixels: grey intensity x team color.
    vec3 c = (t.a < 0.75) ? min(t.rgb * vTint.rgb * 1.2, vec3(1.0)) : t.rgb;
    c = mix(c, vec3(1.0), vFlash);
    FragColor = vec4(c, vTint.a);
}
)";

const float kQuad[] = {
    -0.5f, -0.5f,  0.5f, -0.5f,  0.5f, 0.5f,
    -0.5f, -0.5f,  0.5f,  0.5f, -0.5f, 0.5f,
};
}

bool SpriteRenderer::init() {
    program_ = glutil::createProgram(kVertexSrc, kFragmentSrc);
    if (!program_) return false;
    uView_ = glGetUniformLocation(program_, "uView");
    uAtlas_ = glGetUniformLocation(program_, "uAtlas");
    uGrid_ = glGetUniformLocation(program_, "uGrid");

    // Pixel-art atlas, generated in code.
    const std::vector<uint8_t> pixels = sprites::buildAtlas();
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sprites::kAtlasW, sprites::kAtlasH, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &quadVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glGenBuffers(1, &instanceVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    for (int a = 0; a < 3; ++a) {
        glEnableVertexAttribArray(1 + a);
        glVertexAttribPointer(1 + a, 4, GL_FLOAT, GL_FALSE, sizeof(SpriteInstance),
                              reinterpret_cast<void*>(static_cast<size_t>(a) * 4 * sizeof(float)));
        glVertexAttribDivisor(1 + a, 1);
    }
    glBindVertexArray(0);
    return true;
}

void SpriteRenderer::shutdown() {
    if (texture_) glDeleteTextures(1, &texture_);
    if (instanceVbo_) glDeleteBuffers(1, &instanceVbo_);
    if (quadVbo_) glDeleteBuffers(1, &quadVbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (program_) glDeleteProgram(program_);
    texture_ = instanceVbo_ = quadVbo_ = vao_ = program_ = 0;
}

void SpriteRenderer::draw(const SpriteBatch& batch, const float view[4]) {
    if (batch.items.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, instanceVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(batch.items.size() * sizeof(SpriteInstance)),
                 batch.items.data(), GL_STREAM_DRAW);
    glUseProgram(program_);
    glUniform4f(uView_, view[0], view[1], view[2], view[3]);
    glUniform2f(uGrid_, static_cast<float>(sprites::kCols), static_cast<float>(sprites::kRows));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glUniform1i(uAtlas_, 0);
    glBindVertexArray(vao_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(batch.items.size()));
    glBindVertexArray(0);
}
