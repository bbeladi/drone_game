#ifndef UTILS_H
#define UTILS_H

#include <cmath>
#include <cstdint>
#include <string>
#include <algorithm>

struct Vector2 {
    float x;
    float y;

    Vector2(float px = 0.0f, float py = 0.0f) : x(px), y(py) {}

    Vector2 operator+(const Vector2& o) const { return Vector2(x + o.x, y + o.y); }
    Vector2& operator+=(const Vector2& o) { x += o.x; y += o.y; return *this; }
    Vector2 operator-(const Vector2& o) const { return Vector2(x - o.x, y - o.y); }
    Vector2& operator-=(const Vector2& o) { x -= o.x; y -= o.y; return *this; }
    Vector2 operator*(float scalar) const { return Vector2(x * scalar, y * scalar); }
    Vector2 operator/(float scalar) const { return scalar != 0.0f ? Vector2(x / scalar, y / scalar) : Vector2(0, 0); }

    float lengthSquared() const { return x * x + y * y; }
    float length() const { return std::sqrt(lengthSquared()); }

    Vector2 normalized() const {
        float len = length();
        if (len > 0.0001f) {
            return *this / len;
        }
        return Vector2(0.0f, 0.0f);
    }

    static float distanceSquared(const Vector2& a, const Vector2& b) {
        float dx = a.x - b.x;
        float dy = a.y - b.y;
        return dx * dx + dy * dy;
    }

    static float distance(const Vector2& a, const Vector2& b) {
        return std::sqrt(distanceSquared(a, b));
    }
};

inline float clamp(float val, float minVal, float maxVal) {
    return std::max(minVal, std::min(val, maxVal));
}

inline float lerp(float a, float b, float t) {
    return a + t * (b - a);
}

// ---- Deterministic, stateless randomness (safe inside OpenMP loops) ----
// The result depends only on the inputs, never on thread scheduling.
inline uint64_t mix64(uint64_t z) {            // splitmix64 finalizer
    z += 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

inline uint64_t hashRandom(uint64_t seed, uint64_t id, uint64_t tick, uint64_t salt = 0) {
    return mix64(seed ^ mix64(id ^ mix64(tick ^ mix64(salt))));
}

// Uniform float in [0, 1) from the top 24 bits.
inline float hashToFloat01(uint64_t h) {
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

#endif
