// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// How the Flying Car (extras_vehicle.cpp) and the UFO (extras_fun.cpp) fly: only arithmetic, no game functions, so that
// flight_test.cpp can try it all without the game. After a change here, touch those two files: build.sh looks at their dates.
//
// Axes as in the game: x east, y north, z up, metres, seconds, radians. Yaw 0 looks north and grows to the left; pitch is nose
// up; roll leans to the right. A rotation of the game is Rz(yaw) * Rx(pitch) * Ry(roll) (its order 2).
//
// Credits (all MIT, texts in licenses/ported/flight.txt): Flying Broom (Suat-Gta): the shape of this file, braking in time over
// the ground, the look ahead, the bob while it hangs still. FlyingCars (iMex6K): the way it goes turns toward the nose bit by
// bit, so momentum and sliding stay; drag chosen from the top speed. gta6-flying-cars (gabeparra): the bank turns it, together
// with a little straight from the stick.
#pragma once
#include <algorithm>
#include <cmath>
namespace nocat::flightmath {
constexpr float kPi = 3.14159265f, kG = 9.81f;
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
inline bool finite(V3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
inline float wrap(float a) { return std::remainder(a, 2 * kPi); }
inline float part(float rate, float dt) { return 1 - std::exp(-rate * dt); }  // of the way there after dt, whatever the frame rate
inline float unit(float v) { return std::isfinite(v) ? std::clamp(v, -1.f, 1.f) : 0.f; }
inline float smooth(float lo, float hi, float v) { const float t = std::clamp((v - lo) / (hi - lo), 0.f, 1.f); return t * t * (3 - 2 * t); }
inline V3 noseOf(float yaw, float pitch) { return {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)}; }

// A value that follows another without a jerk: its own speed never jumps.
struct Spring {
    float at = 0, speed = 0;
    void step(float want, float stiff, float dt) {  // critically damped, solved exactly
        const float d = at - want, c = speed + stiff * d, e = std::exp(-stiff * dt);
        at = want + (d + c * dt) * e;
        speed = (speed - stiff * c * dt) * e;
    }
};

struct Input {
    float x = 0, y = 0;         // left stick: right, forward
    float gas = 0, brake = 0;   // 0 to 1
    float up = 0;               // -1 to 1
    float cameraYaw = 0;        // the UFO only
};
struct Ground {
    bool known = false, aheadKnown = false;
    float space = 0;       // free below: from where it would stand to where it is
    float ahead = 0;       // the same over the place it will be at `soon` seconds from now (the least, of several)
    float soon = 0.5f;
};
constexpr float kStep = 1.f / 120.f;

// Never faster down than it can still slow in time, and up over ground that rises ahead. FLOOR: how much stays free below.
inline float safeRise(float vz, const Ground& g, float floor, float touch, float slow) {
    if (!g.known) return std::max(vz, -12.f);  // blind: slowly
    float space = g.space - floor;
    if (g.aheadKnown) space = std::min(space, std::max(0.f, g.ahead - floor));
    vz = std::max(vz, -(touch + std::min(std::sqrt(2 * slow * std::max(0.f, space)), 2.5f * std::max(0.f, space))));
    float need = std::clamp((floor - g.space) * 1.5f, 0.f, 9.f);
    if (g.aheadKnown) need = std::max(need, std::clamp((floor - 0.3f - g.ahead) / std::max(0.1f, g.soon) * 1.3f, 0.f, 30.f));
    return std::max(vz, need > 0.05f ? need : -1e6f);
}

// ======== the car ========
struct Car {
    static constexpr float kBank = 0.80f, kNose = 0.75f, kGrip = 2.2f, kPull = 32, kLift = 8.5f;  // kPull, kLift: the most it's pulled round, and up or down (m/s2)
    V3 v;                      // the way it goes, without `rise`
    float rise = 0, lifting = 0;  // straight up and down, from the shoulder buttons; how fast that changes now
    float yaw = 0, pitch = 0;  // where it flies to
    Spring roll, nose, dip;    // the lean; the nose; the nose going down as it speeds up
    float x = 0, y = 0, gas = 0, brake = 0, turning = 0, time = 0, up = 0, stopped = 0, kickRoll = 0, kickNose = 0;

    void start(V3 speed, float yaw0, float pitch0, float roll0) {
        *this = Car{};
        v = speed;
        yaw = yaw0;
        pitch = nose.at = std::clamp(pitch0, -1.f, 1.f);
        roll.at = roll0;
    }
    V3 velocity() const { return v + V3{0, 0, rise + calm() * 0.09f * std::cos(time * 1.9f)}; }
    float calm() const { return 1 - smooth(0.f, 3.f, length(v) + std::fabs(rise)); }  // 1: hanging still
    float shownPitch() const { return std::clamp(nose.at + dip.at + kickNose, -1.2f, 1.2f); }
    float shownRoll() const { return roll.at + kickRoll + calm() * 0.012f * std::sin(time * 1.3f); }
    float along() const { return dot(v, noseOf(yaw, pitch)); }

    void bumped(V3 real) {  // flown into something: what's left of the speed, and a small knock that dies away
        if (!finite(real)) real = V3{};
        const V3 d = real - velocity(), ahead = noseOf(yaw, 0), right{ahead.y, -ahead.x, 0};
        kickRoll = std::clamp(kickRoll + dot(d, right) * 0.012f, -0.2f, 0.2f);
        kickNose = std::clamp(kickNose + dot(d, ahead) * 0.006f, -0.15f, 0.15f);
        v = real;
        rise = lifting = 0;
    }
    void step(float dt, Input in, const Ground& g, float top) {
        if (!(dt > 0)) return;
        dt = std::min(dt, 0.1f);
        const int n = std::max(1, int(std::ceil(dt / kStep)));
        Ground at = g;
        for (int i = 0; i < n; ++i) {
            little(dt / n, in, at, std::max(5.f, top));
            at.space += velocity().z * dt / n;
            at.ahead += velocity().z * dt / n;
        }
    }

private:
    void little(float dt, const Input& in, const Ground& g, float top) {
        time += dt;
        const float soft = part(10, dt);  // fingers, not switches
        x += (unit(in.x) - x) * soft;
        y += (unit(in.y) - y) * soft;
        up += (unit(in.up) - up) * soft;
        gas += (std::clamp(unit(in.gas), 0.f, 1.f) - gas) * part(6, dt);
        brake += (std::clamp(unit(in.brake), 0.f, 1.f) - brake) * part(6, dt);
        const float speed = length(v), fast = smooth(3.f, 16.f, speed);
        const float low = g.known ? smooth(0.f, 5.f, std::min(g.space, g.aheadKnown ? g.ahead : g.space)) : 1.f;

        // The stick leans it, the lean turns it; slow, the stick turns it on the spot.
        const float most = kBank * (0.25f + 0.75f * low);
        roll.step(x * most * (0.12f + 0.88f * fast), 5.5f, dt);
        const float turn = std::min(1.25f, 28.f / std::max(speed, 1.f));
        const float want = -(0.65f * std::sin(roll.at) / std::sin(kBank) + 0.35f * x) * turn * fast - x * 1.4f * (1 - fast);
        turning += (want - turning) * part(6, dt);
        yaw = wrap(yaw + turning * dt);

        // The nose: stick back lifts it, let go and it comes level. Down near the ground only as far as there is room.
        float up1 = -y * kNose * (0.35f + 0.65f * fast) * std::clamp(45.f / std::max(speed, 1.f), 0.55f, 1.f);
        if (up1 < 0) up1 *= low;
        nose.step(up1, 5.f, dt);
        pitch = nose.at;

        const V3 ahead = noseOf(yaw, pitch);
        float u = dot(v, ahead);
        const float push = 5 + 0.1f * top, was = u;
        u += gas * push * (1 - brake) * dt;
        const float size = std::fabs(u), glide = push / (top * top) * size * size + std::min(8.f, 1.5f + 0.2f * size) * (1 - gas);  // full gas ends at the top speed, hands off it glides to a hover
        u = std::copysign(std::max(0.f, size - glide * (u > 0 ? 1 - brake : 1) * dt), u);
        u -= 0.5f * kG * ahead.z * smooth(6.f, 20.f, std::fabs(u)) * dt;  // climbing costs speed, diving gives some
        if (brake > 0.02f) {
            if (u > 0.05f) { u = std::max(0.f, u - brake * (19 + 0.1f * u) * (0.35f + 0.65f * smooth(0.f, 6.f, u)) * dt); stopped = 0; }
            else if ((stopped += dt) > 0.4f && gas < 0.1f) u = std::max(-std::min(12.f, top * 0.25f), u - brake * 7 * dt);  // held on: it backs up
        } else stopped = 0;

        // It doesn't go at once where the nose points: that's the slide. Most of what the slide loses goes into the way ahead.
        V3 side = v - ahead * was;
        const float before = dot(side, side);
        const float slide = std::sqrt(before), grip = kGrip + brake;
        if (slide > 1e-5f) side = side * (std::max(slide * std::exp(-grip * dt), slide - kPull * dt) / slide);
        if (u > 1.f && brake < 0.1f) u = std::sqrt(u * u + 0.75f * (before - dot(side, side)));
        v = ahead * u + side;

        // Straight up and down. Close over the ground, slow and with the hands off, it sets itself down.
        float lift = up * (7 + 0.05f * top);
        if (g.known && g.space < 0.9f && up < 0.1f && y > -0.1f && gas < 0.1f && speed < 4.f) lift = std::min(lift, -0.7f);
        if (time < 1.8f && up > -0.1f && g.known && g.space < 2.2f) lift = std::max(lift, 2.4f);  // off the road, to a low hover
        lift = std::max(lift, safeRise(v.z + lift, g, 0, 0.7f, 6) - v.z);
        lifting += (std::clamp((lift - rise) * 3, -kLift, kLift) - lifting) * part(9, dt);  // it eases in and out
        rise += lifting * dt;
        const float vz = v.z + rise, safe = safeRise(vz, g, 0, 0.7f, 6);
        if (safe != vz) {
            const float fix = std::clamp(safe - vz, -45 * dt, 45 * dt);
            rise += fix;
            if (fix > 0) lifting = std::max(lifting, 0.f);  // its own curve is smooth; ground that jumps up isn't
            if (rise > 0 && v.z < 0) { const float take = std::min(rise, -v.z); v.z += take; rise -= take; }  // out of the dive itself
        }
        dip.step(std::clamp(-(u - was) / dt * 0.011f, -0.13f, 0.13f) * (0.4f + 0.6f * low) + std::atan2(rise, std::max(speed, 10.f)) * 0.45f * fast, 4.f, dt);
        kickRoll -= kickRoll * part(3.5f, dt);
        kickNose -= kickNose * part(3.5f, dt);
        if (!finite(v) || !std::isfinite(rise + yaw + nose.at + nose.speed + roll.at + roll.speed + dip.at + dip.speed + turning)) { const float keep = std::isfinite(yaw) ? yaw : 0.f; *this = Car{}; yaw = keep; }
    }
};

// ======== the saucer ========
struct Saucer {
    static constexpr float kTop = 42, kBoost = 130, kClimb = 14, kFloor = 6.5f;  // kFloor: the ship hangs below its middle
    V3 v;                           // all of it
    Spring leanX, leanY;            // which way it tilts, in the world: east, north
    Spring turn;                    // its heading, unwound
    V3 a;                           // how fast that changes: it eases in and out too
    float x = 0, y = 0, up = 0, boost = 0, brake = 0, time = 0;
    bool landing = false;

    void start(V3 speed, float yaw0) { *this = Saucer{}; v = speed; turn.at = yaw0; }
    float calm() const { return 1 - smooth(0.f, 6.f, length(v)); }
    V3 velocity() const { return v + V3{0, 0, calm() * 0.13f * std::cos(time * 1.5f)}; }
    float yaw() const { return wrap(turn.at); }
    // The tilt and a very light wobble, as the game's angles for the heading it has.
    void angles(float* pitch, float* roll) const {
        const float e = leanX.at + 0.014f * std::sin(time * 1.7f), n = leanY.at + 0.014f * std::sin(time * 2.3f + 1.f), s = std::sin(turn.at), c = std::cos(turn.at);
        *pitch = -(-s * e + c * n);  // the edge ahead goes down
        *roll = c * e + s * n;
    }
    void bumped(V3 real) { v = finite(real) ? real : V3{}; a = {}; }  // it's softer than it looks: the rest is the model's own
    void step(float dt, Input in, const Ground& g) {
        if (!(dt > 0)) return;
        dt = std::min(dt, 0.1f);
        const int n = std::max(1, int(std::ceil(dt / kStep)));
        Ground at = g;
        for (int i = 0; i < n; ++i) {
            little(dt / n, in, at);
            at.space += v.z * dt / n;
            at.ahead += v.z * dt / n;
        }
    }

private:
    void little(float dt, Input in, const Ground& g) {
        time += dt;
        if (landing) { const float yaw = in.cameraYaw; in = Input{}; in.cameraYaw = yaw; }
        if (!std::isfinite(in.cameraYaw)) in.cameraYaw = turn.at;
        const float soft = part(9, dt);
        x += (unit(in.x) - x) * soft;
        y += (unit(in.y) - y) * soft;
        up += (unit(in.up) - up) * soft;
        boost += (std::clamp(unit(in.gas), 0.f, 1.f) - boost) * soft;
        brake += (std::clamp(unit(in.brake), 0.f, 1.f) - brake) * soft;

        // Where the stick points, seen from the camera. The trigger alone: straight ahead.
        float sx = x, sy = y, len = std::hypot(sx, sy);
        if (len < boost) { if (len < 0.15f) sx = 0, sy = boost; else sx *= boost / len, sy *= boost / len; len = boost; }
        if (len > 1) sx /= len, sy /= len;
        const float s = std::sin(in.cameraYaw), c = std::cos(in.cameraYaw), fast = (kTop + (kBoost - kTop) * boost) * (1 - brake);
        const V3 want{(c * sx - s * sy) * fast, (s * sx + c * sy) * fast, 0}, flat{v.x, v.y, 0};
        V3 pull = (want - flat) * (1.5f + brake);
        const float most = 14 + 16 * std::max({boost, brake, std::clamp((length(flat) - kTop) / 60, 0.f, 0.8f)}), pl = length(pull);
        if (pl > most) pull = pull * (most / pl);
        a.x += (pull.x - a.x) * part(8, dt);
        a.y += (pull.y - a.y) * part(8, dt);
        v.x += a.x * dt;
        v.y += a.y * dt;

        const float space = g.known ? g.space - 3.f : 0.f;
        float climb = landing ? (g.known ? -std::min(36.f, 1.f + std::sqrt(2 * 12 * std::max(0.f, space))) : -12.f) : up * kClimb * (1 + boost) * (1 - 0.7f * brake);
        climb = std::max(climb, safeRise(climb, g, landing ? 3.f : kFloor, 0.f, 9 + (landing ? 5.f : 0.f)));
        a.z += (std::clamp((climb - v.z) * 3.f, landing ? -15.f : -10.f, landing ? 15.f : 10.f) - a.z) * part(9, dt);
        v.z += a.z * dt;
        const float safe = safeRise(v.z, g, landing ? 3.f : kFloor, 0.f, 9 + (landing ? 5.f : 0.f));
        if (safe > v.z) a.z = std::max(a.z, 0.f);
        v.z += std::clamp(safe - v.z, -60 * dt, 60 * dt);

        // The edge it goes to dips, most while it gathers speed; slowing down it rears up.
        const float tx = a.x * 0.017f + v.x * 0.0028f, ty = a.y * 0.017f + v.y * 0.0028f, tl = std::hypot(tx, ty), cut = tl > 0.42f ? 0.42f / tl : 1.f;
        leanX.step(tx * cut, 4.f, dt);
        leanY.step(ty * cut, 4.f, dt);
        turn.step(turn.at + wrap(in.cameraYaw - turn.at), 3.f, dt);
        if (!finite(v) || !std::isfinite(leanX.at + leanX.speed + leanY.at + leanY.speed + turn.at + turn.speed)) { const bool l = landing; *this = Saucer{}; landing = l; }
    }
};
// Holds the place it hangs at: a slow pull back to it, never felt as one. AT and the speed to add.
struct Anchor {
    V3 at;
    bool on = false;
    V3 hold(V3 now, bool still, float room) {
        if (!still || !finite(now)) { on = false; return {}; }
        if (!on || length(now - at) > room) { at = now; on = true; }
        const V3 d = (at - now) * 0.7f;
        const float l = length(d);
        return l > 0.6f ? d * (0.6f / l) : d;
    }
};
}  // namespace nocat::flightmath
