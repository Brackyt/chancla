#include "maths.h"

#include "base.h"

namespace chancla {

float sine(float angle) {
    float x = turned(angle);
    if (x > pi / 2) x = pi - x;
    if (x < -pi / 2) x = -pi - x;
    const float s = x * x;
    return x * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72 * (1 - s / 110)))));
}

float angleOf(float x, float y) {
    const float ax = size(x), ay = size(y);
    if (ax + ay < 1e-12f) return 0;
    const bool isSteep = ay > ax;
    float t = isSteep ? ax / ay : ay / ax, base = 0;
    if (t > 0.41421356f) base = pi / 4, t = (t - 1) / (t + 1);
    const float s = t * t;
    float a = base + t * (1 - s * (0.33333333f - s * (0.2f - s * (0.14285714f - s * 0.1105f))));
    if (isSteep) a = pi / 2 - a;
    if (x < 0) a = pi - a;
    return y < 0 ? -a : a;
}

float angleOfSine(float v) {
    v = clamp(v, -1, 1);
    return angleOf(root(1 - v * v), v);
}

float chance() {
    static uint32_t state = 0x9e3779b9;
    state ^= state << 13, state ^= state >> 17, state ^= state << 5;
    return static_cast<float>(state >> 8) / 16777216.0f;
}

Vec anglesOf(const Vec& forward, const Vec& up) {
    const Vec f = forward.unit();
    const float pitch = angleOfSine(f.z), heading = headingOf(f);
    // How far `up` leans to the side, seen from behind.
    const Vec right = beside(heading), top = right.cross(f);
    return {pitch, angleOf(up.dot(top), up.dot(right)), heading};
}

}
