// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The Aimbot's maths: where a moving target will be when a bullet gets there, how fast this gun's bullets fly, and how the
// camera turns. Nothing in here asks the game anything, so the offline test runs this very file.
#include "engine.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include "weapon_mods_catalog.inc"
#include "weapon_info_catalog.inc"
namespace nocat::predict {
using engine::Vec3;
namespace {
Vec3 add(Vec3 a, Vec3 b, float k = 1.f) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 cap(Vec3 a, float most) { const float l = len(a); return l > most && l > 0.f ? Vec3{a.x * most / l, a.y * most / l, a.z * most / l} : a; }
bool fine(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

constexpr int kKept = 24;           // positions remembered of each target
constexpr float kLook = 0.13f;      // seconds of them the speed is worked out from
constexpr float kAccLook = 0.20f;   // ... and the change of speed
constexpr float kDull = 2.5f;        // m/s2: smaller changes of speed are ignored
struct Sample { float t; Vec3 pos, said, vel; };  // said: what the game's own velocity adds up to so far
struct Track {
    uint64_t a = 0, b = 0;
    uint32_t used = 0;
    int n = 0, head = 0;  // head: the newest
    float t = 0;
    Sample s[kKept];
    Vec3 vel, acc;
    Vec3 usual;          // the velocity over about the last second
    float speed = 0;     // ... and the speed: much more than `usual` means they keep changing direction
    const Sample& back(int i) const { return s[(head - i + kKept * 2) % kKept]; }
};
Track g_tracks[8];
uint32_t g_clock = 0;
Track* find(uint64_t a, uint64_t b) {
    for (Track& t : g_tracks) if (t.n && t.a == a && t.b == b) return &t;
    return nullptr;
}
// The straight line through the last `look` seconds of a value: its slope. The positions' own jitter averages out.
template <class F> bool slope(const Track& t, float look, F value, Vec3* out) {
    int n = 0;
    float mt = 0;
    Vec3 mv;
    for (; n < t.n && t.t - t.back(n).t <= look; ++n) { mt += t.back(n).t - t.t; mv = add(mv, value(t.back(n))); }
    if (n < 3) return false;
    mt /= float(n);
    mv = {mv.x / float(n), mv.y / float(n), mv.z / float(n)};
    float tt = 0;
    Vec3 tv;
    for (int i = 0; i < n; ++i) { const float d = t.back(i).t - t.t - mt; tt += d * d; tv = add(tv, sub(value(t.back(i)), mv), d); }
    if (tt < 1e-6f) return false;
    *out = {tv.x / tt, tv.y / tt, tv.z / tt};
    return true;
}
}  // namespace

// One frame of a target. said: the velocity the game gives for it (null: none), used only while it adds up to how far the
// target really moved. mostAcc: the hardest it can speed up or turn, m/s2 (0: don't guess at it).
void sample(uint64_t a, uint64_t b, float dt, Vec3 pos, const Vec3* said, float mostAcc) {
    if (!fine(pos)) return;
    if (said && (!fine(*said) || len(*said) > 150.f)) said = nullptr;
    dt = std::max(dt, 1e-4f);
    Track* t = find(a, b);
    ++g_clock;
    if (!t) {
        t = std::min_element(std::begin(g_tracks), std::end(g_tracks), [](const Track& x, const Track& y) { return x.used < y.used; });
        *t = Track{};
        t->a = a;
        t->b = b;
    }
    if (t->n) {  // a teleport, or too long since the last look: start over
        const float step = len(sub(pos, t->back(0).pos)), could = std::max(len(t->vel), said ? len(*said) : 0.f);
        if (dt > 0.25f || t->used + 6 < g_clock || step > 1.f + (could * 2.f + 8.f) * dt) { const uint64_t ka = a, kb = b; *t = Track{}; t->a = ka; t->b = kb; }
    }
    t->used = g_clock;
    const bool first = t->n == 0;
    const Vec3 summed = first ? Vec3{} : t->back(0).said;
    t->t += first ? 0.f : dt;
    t->head = (t->head + 1) % kKept;
    t->n = std::min(t->n + 1, kKept);
    Sample& s = t->s[t->head];
    s = Sample{t->t, pos, said && !first ? add(summed, *said, dt) : summed, {}};
    Vec3 measured;
    const bool have = slope(*t, kLook, [](const Sample& x) { return x.pos; }, &measured);
    const float span = std::clamp(t->t, 0.01f, kLook);  // the first moments say little: a centimetre of jitter looks like speed
    bool trust = said != nullptr;
    if (trust && have) {  // does what the game says match how far they went?
        Vec3 claimed;
        slope(*t, kLook, [](const Sample& x) { return x.said; }, &claimed);
        trust = len(sub(claimed, measured)) < 0.3f + 0.04f / span + 0.12f * len(measured);
    }
    if (trust) {
        const float k = first ? 1.f : 1.f - std::exp(-dt / 0.025f);  // a light smoothing: steps of a walk aren't turns
        t->vel = first ? *said : add(t->vel, sub(*said, t->vel), k);
    } else if (have) {
        t->vel = add({}, measured, std::min(1.f, span / 0.1f));
    } else {
        t->vel = {};
    }
    s.vel = t->vel;
    const float slow = t->t < 1.f ? 1.f / float(t->n) : dt;  // a plain average at first
    const float part = std::clamp(t->t < 1.f ? std::max(slow, dt) : 1.f - std::exp(-dt), 0.f, 1.f);
    t->usual = add(t->usual, sub(t->vel, t->usual), part);
    t->speed += (len(t->vel) - t->speed) * part;
    t->acc = {};
    Vec3 acc;
    if (mostAcc > 0.f && slope(*t, kAccLook, [](const Sample& x) { return x.vel; }, &acc)) {
        const float l = len(acc);  // a small change of speed is more likely noise
        if (l > kDull) t->acc = cap(add({}, acc, 1.f - kDull * kDull / (l * l)), mostAcc);
    }
}
bool motion(uint64_t a, uint64_t b, Vec3* vel, Vec3* acc) {
    const Track* t = find(a, b);
    if (!t) return false;
    *vel = t->vel;
    if (acc) *acc = t->acc;
    return true;
}
void forget() { for (Track& t : g_tracks) t = Track{}; }

// Where to aim so a bullet meets a target now at `at`: it leaves `delay` seconds from now and flies at `speed` m/s (0: it hits at
// once). Longer flights move the target further, which makes the flight longer: worked out again until it settles.
Vec3 lead(uint64_t a, uint64_t b, Vec3 from, Vec3 at, float speed, float delay, float drop, float strength, float* time) {
    const Track* k = find(a, b);
    if (time) *time = delay;
    if (!k || !fine(k->vel) || !fine(k->acc)) return at;
    // Someone who keeps running back and forth: how they move now doesn't last, then it's their usual way.
    const float steady = k->speed > 0.05f ? len(k->usual) / k->speed : 1.f, wavers = k->t < 0.5f ? 0.f : std::clamp((0.75f - steady) / 0.25f, 0.f, 1.f);
    constexpr float kLasts = 0.8f;
    const float moves = std::clamp((len(k->vel) - 0.15f) / 0.45f, 0.f, 1.f);  // under walking pace it's mostly jitter
    float t = delay;
    Vec3 p = at;
    for (int i = 0; i < 8; ++i) {
        const float bend = std::min(t, 0.3f - 0.15f * wavers);  // nobody keeps turning the same way for long
        const float now = t + (kLasts * (1.f - std::exp(-t / kLasts)) - t) * wavers;
        p = add(add(add(at, k->vel, now * moves), k->usual, (t - now) * moves), k->acc, 0.5f * bend * bend * moves);
        const float next = std::min(1.2f, delay + (speed > 1.f ? len(sub(p, from)) / speed : 0.f));
        const bool settled = std::fabs(next - t) < 1e-4f;
        t = next;
        if (settled) break;
    }
    if (time) *time = t;
    p = add(at, sub(p, at), strength);
    const float flight = std::max(0.f, t - delay);
    p.z += 0.5f * drop * flight * flight;
    return fine(p) ? p : at;
}

// ---- how fast bullets fly ----
// From the game's own weapon info (Kerosene's catalogue of build 1.0.2.1). 0: not in it.
float catalogSpeed(uint32_t weapon) {
    for (size_t i = 0; i < std::size(kWmWeapons) && i < std::size(kWmInfo); ++i)
        if (kWmWeapons[i].weapon == weapon) return kWmInfo[i].speed;
    return 0.f;
}
// Whether the game really makes bullets take that long is measured: each clean hit gives how long it should have taken and how
// long it took. The slope through them: 0, they hit at once; 1, the weapon info is right. What's the same for all of them (frames
// between the shot and the damage) is left out.
namespace {
constexpr int kShots = 24;
struct Shot { float should, took; } g_shots[kShots];
int g_shotCount = 0;
float g_scale = 1.f, g_doubt = 9.f, g_frame = 0.017f;
float middle(float* v, int n) { std::nth_element(v, v + n / 2, v + n); return v[n / 2]; }
}  // namespace
void forgetShots() { g_shotCount = 0; g_scale = 1.f; g_doubt = 9.f; }
void landed(float should, float took, float frame) {  // frame: how long a frame lasts now; nothing is timed finer than that
    if (!(should > 0.f) || !(took >= 0.f) || took > 0.8f || should > 1.5f) return;
    g_frame += (std::clamp(frame, 0.002f, 0.1f) - g_frame) * 0.3f;
    g_shots[g_shotCount++ % kShots] = {should, took};
    const int n = std::min(g_shotCount, kShots);
    static float v[kShots * kShots / 2];
    int m = 0;
    float least = 9.f, most = 0.f;
    for (int i = 0; i < n; ++i) { least = std::min(least, g_shots[i].should); most = std::max(most, g_shots[i].should); }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < i; ++j) {  // two shots from the same distance say nothing
            const float d = g_shots[i].should - g_shots[j].should;
            if (std::fabs(d) > 0.004f && std::fabs(d) > 0.3f * (most - least)) v[m++] = (g_shots[i].took - g_shots[j].took) / d;
        }
    g_doubt = 9.f;
    if (n < 8 || m < 12) return;
    const float k = middle(v, m);  // a stray hit by someone else doesn't move the middle
    float r[kShots], mean = 0, spread = 0;
    for (int i = 0; i < n; ++i) { r[i] = g_shots[i].took - k * g_shots[i].should; mean += g_shots[i].should / float(n); }
    const float base = middle(r, n);
    for (int i = 0; i < n; ++i) { r[i] = std::fabs(g_shots[i].took - k * g_shots[i].should - base); spread += (g_shots[i].should - mean) * (g_shots[i].should - mean); }
    const float noise = std::max(0.45f * g_frame, 1.5f * middle(r, n));
    g_scale = k;
    g_doubt = 1.25f * noise / std::sqrt(std::max(spread, 1e-9f));
}
// 0: not enough clean hits yet, the weapon info is used. 1: bullets take time. 2: they hit at once.
int measured(float* scale, int* shots) {
    if (shots) *shots = std::min(g_shotCount, kShots);
    if (g_doubt > 0.17f) { if (scale) *scale = 1.f; return 0; }
    if (g_scale < 0.35f) { if (scale) *scale = 0.f; return 2; }
    if (scale) *scale = std::clamp(g_scale, 0.35f, 3.f);
    return 1;
}

// ---- turning ----
float share(int smooth, float dt) { return smooth <= 1 ? 1.f : 1.f - std::pow(1.f - 1.f / float(smooth), dt * 60.f); }  // the same speed at any FPS
// How far to turn this frame. off: how far the aim is from where it should be; moved: how much that place moved since the last
// frame, made up for in full so a running target isn't trailed; dead: closer than this is close enough (no shaking).
float turn(float off, float moved, float part, float dead) {
    const float left = std::fabs(off) <= dead ? 0.f : off - std::copysign(dead, off);
    return left * part + moved * (1.f - part);
}
// How near the line from `from` along `dir` (length 1) passes to the limb a-b, and how far along it. Behind: 1e9.
float passes(Vec3 from, Vec3 dir, Vec3 a, Vec3 b, float* along) {
    const Vec3 u = sub(b, a), w = sub(a, from);
    const float uu = dot(u, u), ud = dot(u, dir), wu = dot(w, u), wd = dot(w, dir), k = uu - ud * ud;
    const float s = k > 1e-6f ? std::clamp((ud * wd - wu) / k, 0.f, 1.f) : 0.f;
    const Vec3 p = add(a, u, s);
    const float t = dot(sub(p, from), dir);
    if (along) *along = t;
    return t <= 0.f ? 1e9f : len(sub(p, add(from, dir, t)));
}
// Humanize: a slow wander round the aim point, in metres, never the same twice. which: 0 sideways, 1 up.
float wander(double now, uint32_t seed, int which) {
    const double p = double(seed % 1000u) * 0.37 + which * 2.1;
    return float(0.5 * std::sin(now * 1.7 + p) + 0.3 * std::sin(now * 3.1 + p * 1.9) + 0.2 * std::sin(now * 0.6 + p * 3.3));
}
}  // namespace nocat::predict
