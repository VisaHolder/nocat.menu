// Pure sums for the smoother Noclip and freecam, Auto Drive's speed limit, the tornado's wind and the guards' formations. No game calls.
// Sources and licences: licenses/ported/better.txt. Included by src/noclip.cpp, freecam.cpp, autodrive.cpp, sandbox.cpp, bodyguards.cpp and ported_better.cpp.
#pragma once
#include <algorithm>
#include <cmath>
namespace nocat::better {
// Octane 95caf71 (isolyrc): even across the whole stick, gentle near the middle.
inline void roundStick(short rawX, short rawY, float* x, float* y) {
    const float sx = float(rawX) / 32767.f, sy = float(rawY) / 32767.f, length = std::sqrt(sx * sx + sy * sy);
    if (length < 0.15f) return;
    const float strength = std::min(1.f, (length - 0.15f) / 0.8f);
    *x += sx / length * strength * strength;
    *y += sy / length * strength * strength;
}
// VISE ab8ff5f (letilav0): one axis, slow panning near the middle.
inline float curvedStick(short raw) {
    const float v = std::clamp(float(raw) / 32767.f, -1.f, 1.f), mag = std::fabs(v);
    if (mag <= 0.18f) return 0.f;
    const float norm = (mag - 0.18f) / (1.f - 0.18f), curved = norm * (0.45f + 0.55f * norm * norm);
    return v < 0.f ? -curved : curved;
}
// VISE's and Octane's easing (12 and 10 a second), solved over the frame so that the path is the same at every frame rate. Returns how far it went.
inline float glide(float* v, float want, float rate, float dt) {
    if (!(dt > 0.f)) return 0.f;
    const float keep = std::exp(-rate * dt), gap = *v - want, moved = want * dt + gap * (1.f - keep) / rate;
    *v = want + gap * keep;
    if (want == 0.f && std::fabs(*v) < 0.02f) *v = 0.f;
    return moved;
}
// Veyron 9e65500 (Daimy) lifts you onto a floor between your knees and well over your head; here between feet and head, or a low ceiling's upper floor counts too.
// `origin` is the body's middle, `below` how far its feet or wheels are under it. How much to go up; 0: nothing.
inline float liftOut(float origin, float below, float above, float floor) {
    const float feet = origin - below;
    return floor > feet + 0.03f && floor < origin + above ? floor + 0.05f - feet : 0.f;
}
// coil-fsd b2d008f (sephirods): the road's limit in m/s, without the short false drops at car parks and ramps. -1: not known.
struct RoadLimit {
    float smooth = -1.f;
    double dropAt = -1.0, knownAt = -100.0;
    float read(float raw, double now) {
        if (!(raw >= 4.f && raw <= 55.f)) {  // no answer (a crossing, a yard): the last one for 5 s
            dropAt = -1.0;
            if (now - knownAt > 5.0) smooth = -1.f;
            return smooth;
        }
        knownAt = now;
        if (smooth > 1.f && raw < smooth * 0.5f) {
            if (dropAt < 0.0) { dropAt = now; return smooth; }
            if (now - dropAt < 0.8) return smooth;
        }
        dropAt = -1.0;
        return smooth = raw;
    }
};
// How fast to go there at the most, m/s. Calm keeps to the limit, Fast goes a quarter over it (never under 13.4, for car parks and ramps), the other styles know none. 0: no cap.
inline float limitCap(int style, float limit) {
    if (limit < 4.f || style < 0 || style > 1) return 0.f;
    return std::clamp(style == 0 ? limit : std::max(limit, 13.4f) * 1.25f, 5.5f, 58.f);
}
// XS 41f57da (XyraL), tornado.cpp take(): the speed of something (v) after dt in the wind, `from` the funnel's foot. false: out of its reach.
struct Funnel { float reach, core, top, spin, lift; };
struct Air { float x, y, z; };
inline bool wind(const Funnel& f, Air from, Air* v, float dt) {
    const float d = std::sqrt(from.x * from.x + from.y * from.y);
    if (d > f.reach || from.z > f.top || from.z < -20.f) return false;
    const float ox = d > 0.1f ? from.x / d : 1.f, oy = d > 0.1f ? from.y / d : 0.f, close = 1.f - d / f.reach;
    const float in = d > f.core ? 6.f + 10.f * close : -4.f, up = d < f.core * 2.f ? f.lift : f.lift * 0.5f * close;
    Air w{-oy * f.spin * close - ox * in, ox * f.spin * close - oy * in, up};
    if (from.z > f.top * 0.8f) w = {(ox - oy) * f.spin, (oy + ox) * f.spin, 2.f};
    const float rate = 3.f * (0.3f + close), share = 1.f - std::exp(-rate * dt);  // theirs is rate * dt: this is the same at every frame rate
    v->x += (w.x - v->x) * share;
    v->y += (w.y - v->y) * share;
    v->z += (w.z - v->z) * share + 9.8f * close * dt;
    return true;
}
// Where guard `index` of `count` goes, metres right and ahead of you, after XS 41f57da, bodyguard/formation.cpp placeIn(). 1 line behind, 2 single file, 3 wedge, 4 circle,
// 5 side by side. Theirs puts people right behind you, where the camera is: here the line is open in the middle, the file walks beside you and the circle is open at the back.
struct Place { float right, ahead; };
inline bool inView(Place p) { return p.ahead < -0.3f && std::fabs(p.right) < -0.6f * p.ahead; }  // the cone behind you the camera looks from, 31 degrees to each side
inline Place placeIn(int formation, int index, int count, float spacing) {
    const float side = index % 2 == 0 ? 1.f : -1.f, pair = float(index / 2 + 1);
    count = std::max(count, index + 1);
    Place p{};
    switch (formation) {
        case 1: p = {side * (2.f + (pair - 1.f) * spacing), -spacing}; break;
        case 2: p = {2.2f, (float(count - 1) / 2.f - float(index)) * spacing}; break;
        case 3: p = {side * pair * spacing, -pair * spacing}; break;
        case 4: {
            const float a = count == 1 ? 1.57f : (float(index) / float(count - 1) * 2.f - 1.f) * 2.44f, r = std::max(2.f, spacing);  // 140 degrees to each side
            p = {std::sin(a) * r, std::cos(a) * r};
            break;
        }
        default: p = {side * (std::max(1.5f, spacing) + (pair - 1.f) * spacing), 0.f};
    }
    // room for a guard who stands a little off: 2 m to the side, and more the further back
    if (p.ahead < -0.3f) p.right = (p.right < 0.f ? -1.f : 1.f) * std::max(std::fabs(p.right), std::max(2.f, -0.8f * p.ahead));
    return p;
}
}  // namespace nocat::better
