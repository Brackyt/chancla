#pragma once
#include <stdint.h>

namespace chancla {

inline constexpr float pi = 3.14159265f, gravity = 9.81f;

inline float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }
inline float root(float v) { return v > 0 ? __builtin_sqrtf(v) : 0; }
inline float size(float v) { return v < 0 ? -v : v; }
inline float whole(float v) { const auto i = static_cast<float>(static_cast<int64_t>(v)); return i > v ? i - 1 : i; }
inline float mix(float a, float b, float part) { return a + (b - a) * part; }
// From 0 to 1, slow at both ends.
inline float ease(float t) { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); }
float sine(float angle);
inline float cosine(float angle) { return sine(angle + pi / 2); }
float angleOf(float x, float y); // atan2(y, x)
float angleOfSine(float v);
inline float turned(float angle) { return angle - 2 * pi * whole(angle / (2 * pi) + 0.5f); } // into -pi to pi
float chance(); // 0 to 1

// As the game passes them: four floats, 16 bytes, east, north, up.
struct alignas(16) Vec {
    float x = 0, y = 0, z = 0, w = 0;

    constexpr Vec operator+(const Vec& o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec operator-(const Vec& o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec operator*(float f) const { return {x * f, y * f, z * f}; }
    Vec& operator+=(const Vec& o) { return *this = *this + o; }
    float dot(const Vec& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec cross(const Vec& o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    float size() const { return root(dot(*this)); }
    float flat() const { return root(x * x + y * y); }
    Vec unit() const { const float s = size(); return s > 0.0001f ? *this * (1 / s) : Vec{0, 1, 0}; }
    bool isSane() const { return x > -30000 && x < 30000 && y > -30000 && y < 30000 && z > -3000 && z < 5000; }
};
inline Vec mix(const Vec& a, const Vec& b, float part) { return a + (b - a) * part; }

// Heading 0 is north and grows to the west.
inline Vec ahead(float heading) { return {-sine(heading), cosine(heading), 0}; }
inline Vec beside(float heading) { return {cosine(heading), sine(heading), 0}; } // to the right
inline float headingOf(const Vec& v) { return angleOf(v.y, -v.x); }
// Pitch, roll, heading as the game's order 2 has them, of something that looks along `forward` with `up` above it.
Vec anglesOf(const Vec& forward, const Vec& up);

}
