// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Tank Mode, Traffic Plow and Bumper Cars on motorbikes, quads and bicycles (tankbike.cpp).
#pragma once
#include <algorithm>
#include <cmath>
namespace nocat::tankbike {
// A line from `from` to `to`, both as the box sees them, against a box from lo to hi made `wide` bigger on every side.
struct Box { float lo[3], hi[3]; };
inline bool crosses(const float from[3], const float to[3], const Box& b, float wide) {
    float in = 0.f, out = 1.f;
    for (int i = 0; i < 3; ++i) {
        const float lo = b.lo[i] - wide, hi = b.hi[i] + wide, d = to[i] - from[i];
        if (std::fabs(d) < 1e-5f) {
            if (from[i] < lo || from[i] > hi) return false;
            continue;
        }
        const float a = (lo - from[i]) / d, c = (hi - from[i]) / d;
        in = std::max(in, std::min(a, c));
        out = std::min(out, std::max(a, c));
        if (in > out) return false;
    }
    return true;
}
// How far ahead of the bike's own end to look: half a metre, or what it covers in the next frame when that is more.
inline float ahead(float closing, float dt) { return std::clamp(closing * dt * 1.1f, 0.5f, 2.5f); }
}  // namespace nocat::tankbike
