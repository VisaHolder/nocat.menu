// Stance and drift features taken over from other open mods. Full licence texts: licenses/ported/stance.txt. All MIT.
//   Extreme Stance (the game's own wheel setters and their order, the fields, limits, tolerances, the 0.5 s re-check, plate keys, the slammed setup):
//     VIStancer, Bepsi, d635be7; the tire's own disc in the physics and the brake sizes: 96c6b21
//   Drift Power and its presets: VIInversePower, Bepsi, 0e30a48 (ported_stance_power.inl)
//   Drift Score, Drift Camera: ViceUnleashed, Claus, 8ae93ce (ported_stance_score.inl, ported_stance_cam.inl, ported_stance_chasefx.inl)
//   Named drift tricks: Drift HUD, Yuskay0, 63eff64 (ported_stance_tricks.inl)
//   Where the game finishes its cameras: FirstPersonRealism, watafoki; fp-drivecam, reqlay; ViceHook, Ethan Aldrich (all MIT, as ViceUnleashed names them)
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include "../nocat/midhook.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
namespace vshop {
std::vector<uint32_t> nocatAll(uint32_t slot);
int64_t readSlot(const Vehicle& v, uint32_t slot);
}
namespace pads { void testTriggers(bool on, float lt, float rt); }  // lab builds only
namespace nocat::ported_stance {
namespace {
constexpr float kPi = 3.14159265f, kRad = kPi / 180.f;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool peek(uintptr_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
bool poke(uintptr_t to, const void* from, size_t n) {
    if (to < 0x10000 || (to >> 47)) return false;
    NC_TRY { memcpy(reinterpret_cast<void*>(to), from, n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0, size = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD && peek(g + pe + 0x50, &size, 4) && size >= 0x0B06D000u ? g : uintptr_t(0);
    }();
    return b;
}
template <size_t N> bool sig(uintptr_t rva, const uint8_t (&want)[N]) {
    uint8_t got[N] = {};
    return base() && peek(base() + rva, got, N) && !memcmp(got, want, N);
}
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (ui::get(i).title == title) return i; return -1; }
bool busy() { return noclip::active() || freecam::active() || spooner::active(); }
bool carModel(const Vehicle& v) {  // four wheels on the road
    const models::Model* m = models::find(models::VEHICLES, game::modelOf(v));
    if (!m) return true;  // a model an addon brought
    for (const char* no : {"Motorcycle", "Boats", "Planes", "Helicopters", "Trailers"}) if (m->category.find(no) != std::string::npos) return false;
    return true;
}

// ======== the car you drive, once a frame, for the three drift features ========
struct Now {
    Vehicle v;
    bool car = false, wheels = false, reversing = false;
    float speed = 0, vx = 0, vy = 0, fx = 1, fy = 0, nose = 0, angle = 0, gas = 0, brake = 0;
    int side = 0;
    Vector3 at{};
};
Now look(double now) {
    static Vehicle s_was;
    static bool s_car = false, s_back = false;
    static double s_rest = -100;
    Now d;
    if (!game::driverSeat() || busy() || vautodrive::active()) { s_back = false; return d; }
    d.v = game::vehicle();
    if (!game::exists(d.v)) return d;
    if (!(d.v == s_was)) { s_was = d.v; s_car = carModel(d.v); s_back = false; }
    if (!s_car) return d;
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(d.v), v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, d.v, FALSE);  // GET_ENTITY_SPEED_VECTOR, in the world
    const float fl = std::hypot(f.x, f.y), sv = std::hypot(v.x, v.y);
    if (!(fl > 0.1f) || !std::isfinite(sv)) return d;  // on its nose or its tail
    d.car = true;
    d.at = game::coords(d.v);
    d.vx = v.x; d.vy = v.y; d.fx = f.x / fl; d.fy = f.y / fl;
    d.speed = std::sqrt(sv * sv + v.z * v.z);
    d.nose = std::atan2(d.fy, d.fx);
    d.wheels = yes(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(d.v));
    d.gas = std::max(PAD::GET_CONTROL_NORMAL(0, 0x5B9FD4E2u), PAD::GET_CONTROL_NORMAL(0, 0xB9F544B0u));      // INPUT_VEH_ACCELERATE, INPUT_VEH_CAR_ACCELERATE
    d.brake = std::max(PAD::GET_CONTROL_NORMAL(0, 0x6E1F639Bu), PAD::GET_CONTROL_NORMAL(0, 0xD1887B3Fu));    // ... BRAKE
    const float cosine = sv > 0.5f ? std::clamp((v.x * d.fx + v.y * d.fy) / sv, -1.f, 1.f) : 1.f;
    if (cosine < 1.f) d.angle = std::acos(cosine) / kRad, d.side = v.x * d.fy - v.y * d.fx >= 0 ? 1 : -1;
    // backing up on purpose is no spin: from a stand, or with the brake held (gears.lua HAND.backing)
    if (d.speed < 1.f) s_rest = now;
    if (cosine >= -0.3f) s_back = false;
    else if (!s_back) s_back = d.gas < 0.2f && (now - s_rest <= 1.5 || d.brake >= 0.2f);
    d.reversing = s_back;
    return d;
}
#include "ported_stance_power.inl"
#include "ported_stance_score.inl"
#include "ported_stance_cam.inl"

// ======== Extreme Stance ========
// The game's own setters for a wheel, each checked before the first use.
constexpr uintptr_t kWheelsFn = 0x515D910, kRadiusFn = 0x5EF6F0, kWidthFn = 0x5EF6C0, kTrackFn = 0x5F1480, kHubFn = 0x5F12D0, kCamberFn = 0x5F1AB0, kBoundsFn = 0x5ED160, kDrawFn = 0x1363A20, kPlateFn = 0x4E681D0;
bool wheelCode() {
    static const bool ok = [] {
        const uint8_t wheels[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}, radius[] = {0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xF8, 0x2E, 0xC8}, width[] = {0xC5, 0xFA, 0x11, 0x89, 0x98, 0x12, 0x00, 0x00},
                      track[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0x78}, hub[] = {0x56, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x29}, bounds[] = {0x83, 0x79, 0x64, 0x00, 0x0F, 0x8E, 0x76, 0x54},
                      draw[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x89};
        const bool good = sig(kWheelsFn, wheels) && sig(kRadiusFn, radius) && sig(kWidthFn, width) && sig(kTrackFn, track) && sig(kHubFn, hub) && sig(kCamberFn, track) && sig(kBoundsFn, bounds) && sig(kDrawFn, draw);
        if (!good) util::log("stance: the wheel code isn't where 1.0.2.1 has it: Extreme Stance is off");
        return good;
    }();
    return ok;
}
bool plateCode() {
    static const bool ok = [] { const uint8_t p[] = {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15}; const bool good = sig(kPlateFn, p); if (!good) util::log("stance: plates can't be read: a car is known by its model and parts only"); return good; }();
    return ok;
}
uintptr_t compOf(uintptr_t fn, uint32_t ecs) {
    NC_TRY { return reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + fn)(ecs); } NC_EXCEPT(0) { return 0; }
    return 0;
}

enum Num { kRadius, kRim, kWidth, kSeen, kTrack, kHub, kCamber, kBaseRadius, kBaseRim, kBaseWidth, kNums };  // kSeen: the width it is drawn with
constexpr uint32_t kAt[kNums] = {0x1290, 0x1294, 0x1298, 0x129C, 0x12B4, 0x12B8, 0x12A8, 0x1284, 0x1288, 0x128C};
constexpr float kNear[kNums] = {.008f, .008f, .008f, .008f, .004f, .004f, .006f, .008f, .008f, .008f};  // the source's tolerances
constexpr int kMostWheels = 10;
struct Wheel { uintptr_t w = 0; bool rear = false; float now[kNums] = {}, stockRadius = 0, stockRim = 0, stockWidth = 0; };
struct Rig { uintptr_t veh = 0, comp = 0; uint32_t ecs = 0; int n = 0; Wheel w[kMostWheels]; };
bool rigOf(const Vehicle& v, Rig* r) {
    *r = Rig{};
    vmods::Info in;
    if (!wheelCode() || !vmods::inspect(Entity(v), &in) || !in.vehicle || !in.ecs) return false;
    int32_t n = 0;
    uintptr_t list = 0;
    const uintptr_t comp = compOf(kWheelsFn, in.ecs);
    if (!comp || !peek(comp + 0x94, &n, 4) || !peek(comp + 0x98, &list, 8) || n < 3 || n > kMostWheels) return false;
    for (int i = 0; i < n; ++i) {
        Wheel& k = r->w[r->n];
        uintptr_t owner = 0;
        uint8_t flags = 0;
        k = Wheel{};
        if (!peek(list + 8ull * i, &k.w, 8) || !k.w || !peek(k.w + 0x1160, &owner, 8) || owner != in.vehicle || !peek(k.w + 0x1198, &flags, 1)) continue;
        bool fine = true;
        for (int f = 0; f < kNums; ++f) fine = fine && peek(k.w + kAt[f], &k.now[f], 4) && std::isfinite(k.now[f]) && std::fabs(k.now[f]) < 10.f;
        if (!fine || k.now[kRadius] < 0.05f || k.now[kWidth] < 0.02f || !peek(k.w + 0x1098, &k.stockRadius, 4) || !peek(k.w + 0x109C, &k.stockRim, 4) || !peek(k.w + 0x1090, &k.stockWidth, 4)) continue;
        k.rear = (flags & 4) != 0;
        ++r->n;
    }
    r->veh = in.vehicle; r->comp = comp; r->ecs = in.ecs;
    return r->n >= 3;
}

enum Row { kIn, kOut, kOffset, kSize, kRims, kWide, kRows };  // degrees in, cm out, cm, times, times, times
struct Tune {
    float a[2][kRows] = {{0, 0, 0, 1, 1, 1}, {0, 0, 0, 1, 1, 1}};  // front, rear
    float brakes[2] = {1, 1};  // disc and caliper, times
    bool braked() const { return std::fabs(brakes[0] - 1.f) > 1e-3f || std::fabs(brakes[1] - 1.f) > 1e-3f; }
    bool stock() const { if (braked()) return false; for (const auto& x : a) for (int i = 0; i < kRows; ++i) if (std::fabs(x[i] - (i < kSize ? 0.f : 1.f)) > 1e-3f) return false; return true; }
};
// What the car's parts and the game gave a wheel stays the base and ours comes on top of it. A number that is neither what was asked for nor what the setter
// made of it is the car's new base: parts went on or off (Stance page, wheel sizes, a saved car coming back). Height, springs and damping are left to the
// Stance and Suspension pages, so nobody fights over a number.
struct Kept { float base = 0, want = 0, wrote = 0; bool have = false; };
struct Held { uintptr_t w = 0; Kept k[kNums]; float brake = 0; bool brakeRead = false; };  // brake: the wheel's own brake size
struct BrakeStock { int found = 0; float disc[10][4] = {}, caliper[10][4] = {}; bool hasDisc[10] = {}, hasCaliper[10] = {}; };
struct Car {
    Vehicle v;
    std::string key;
    Tune t;
    Held w[kMostWheels];
    double next = 0;
    BrakeStock brakes;  // read once, before the first change
    bool braked = false;
    int hold = 0;  // frames the brakes are put on again: the game draws the wheels anew a moment after a change
};
std::vector<Car> g_cars;  // the cars out now that have a stance of ours
bool scales(int f) { return f != kTrack && f != kHub && f != kCamber; }
float limited(int f, float v, float radius) {
    switch (f) {
        case kRadius: case kBaseRadius: return std::clamp(v, 0.12f, 2.50f);
        case kRim: case kBaseRim: return std::clamp(v, 0.08f, radius * 0.96f);
        case kWidth: case kSeen: case kBaseWidth: return std::clamp(v, 0.06f, 1.20f);
        case kTrack: return std::clamp(v, -0.50f, 0.50f);
        case kHub: return std::clamp(v, -0.40f, 0.40f);
        default: return std::clamp(v, -0.80f, 0.80f);
    }
}
#include "ported_stance_wheels.inl"
bool apply(Car& c, bool now, bool lift = true) {  // NOW: as asked, to the last digit; else only when something moved it. False: the car can't be read
    Rig r;
    if (!rigOf(c.v, &r)) return false;
    bool any = false, resized = false;
    float taller = 0;
    for (int i = 0; i < r.n; ++i) {
        const Wheel& w = r.w[i];
        Held* mine_ = nullptr;  // by the wheel itself, never by its place in the list: one that can't be read for a moment must not shift the others
        for (Held& x : c.w) if (x.w == w.w) mine_ = &x;
        if (!mine_) {
            for (Held& x : c.w) if (!mine_ && std::none_of(r.w, r.w + r.n, [&](const Wheel& o) { return o.w == x.w; })) mine_ = &x;
            if (!mine_) continue;
            *mine_ = Held{};
            mine_->w = w.w;
        }
        Held& h = *mine_;
        const float* t = c.t.a[w.rear];
        bool set[kNums] = {};
        for (int f = 0; f < kNums; ++f) {
            Kept& k = h.k[f];
            const float live = w.now[f];
            if (!k.have || (std::fabs(live - k.want) > kNear[f] && std::fabs(live - k.wrote) > kNear[f] && std::fabs(live - k.base) > 1e-4f)) {
                k.base = live;
                // a size that can't be the car's own (more than two and a half times what its tyre is made for): the tyre's own size
                const float made = f == kRadius || f == kBaseRadius ? w.stockRadius : f == kRim || f == kBaseRim ? w.stockRim : f == kWidth || f == kBaseWidth ? w.stockWidth : 0.f;
                if (made > 0.05f && made < 2.f && (live > made * 2.5f || live < made * 0.4f)) k.base = made;
                if (f == kSeen && live < 0.02f) k.base = h.k[kWidth].base;  // not drawn yet
                k.have = true;
            }
            const float times = f == kRadius || f == kBaseRadius ? t[kSize] : f == kRim || f == kBaseRim ? t[kRims] : t[kWide];
            const float add = f == kTrack ? t[kOut] / 100.f : f == kHub ? t[kOffset] / 100.f : t[kIn] * kRad;  // the game's camber: above nothing is the top in
            const bool mine = scales(f) ? times != 1.f : add != 0.f;
            k.want = scales(f) ? k.base * times : k.base + add;
            if (mine || ((f == kRim || f == kBaseRim) && t[kSize] != 1.f)) k.want = limited(f, k.want, h.k[f == kBaseRim ? kBaseRadius : kRadius].want);
            set[f] = std::fabs(live - k.want) > (now ? 1e-5f : kNear[f]);
        }
        const bool size = set[kRadius] || set[kRim] || set[kBaseRadius] || set[kBaseRim], wide = set[kWidth] || set[kSeen] || set[kBaseWidth];
        if (!size && !wide && !set[kTrack] && !set[kHub] && !set[kCamber]) continue;
        const auto want = [&](int f) { return h.k[f].want; };
        const auto call = [&](uintptr_t fn, float v) { reinterpret_cast<void (*)(uintptr_t, float)>(base() + fn)(w.w, v); };
        NC_TRY {
            if (size) {
                *reinterpret_cast<float*>(w.w + kAt[kBaseRadius]) = want(kBaseRadius); *reinterpret_cast<float*>(w.w + kAt[kBaseRim]) = want(kBaseRim);
                reinterpret_cast<void (*)(uintptr_t, float, float)>(base() + kRadiusFn)(w.w, want(kRadius), want(kRim));
            }
            if (wide) {
                *reinterpret_cast<float*>(w.w + kAt[kBaseWidth]) = want(kBaseWidth);
                reinterpret_cast<void (*)(uintptr_t, float, uint8_t)>(base() + kWidthFn)(w.w, want(kWidth), 0);
                *reinterpret_cast<float*>(w.w + kAt[kSeen]) = want(kSeen);
            }
            if (set[kTrack]) call(kTrackFn, want(kTrack));
            if (set[kHub]) call(kHubFn, want(kHub));
            if (set[kCamber]) call(kCamberFn, want(kCamber));
            *reinterpret_cast<uint8_t*>(w.w + 0x1199) |= 0x08;
        } NC_EXCEPT(0) { return false; }
        for (int f = 0; f < kNums; ++f) { float v = 0; h.k[f].wrote = peek(w.w + kAt[f], &v, 4) && std::isfinite(v) ? v : h.k[f].want; }
        any = true;
        resized = resized || size || set[kWidth] || set[kBaseWidth];
        if (size) taller = std::max(taller, want(kRadius) - w.now[kRadius]);
    }
    if (lift && taller > 0.025f) {  // the bigger tire starts on the road, not in it
        const Vector3 p = game::coords(c.v);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(c.v, game::vec(p.x, p.y, p.z + std::clamp(taller + 0.015f, 0.02f, 0.28f)), FALSE, FALSE, FALSE, 0.f);
    }
    if (any && c.t.braked()) c.hold = 10;
    brakes(c, r);
    if (!any) return true;
    NC_TRY {
        reinterpret_cast<void (*)(uintptr_t, const void*)>(base() + kBoundsFn)(r.comp, nullptr);
        if (resized) resizeDiscs(r);
        if (const uintptr_t draw = *reinterpret_cast<const uintptr_t*>(r.veh + 0x28); draw > 0x10000 && !(draw >> 47)) reinterpret_cast<void (*)(uintptr_t, uint8_t)>(base() + kDrawFn)(draw, 0x40);
    } NC_EXCEPT(0) { return false; }
    return true;
}
float grownBy(const Car& c) { float g = 0; for (const Held& h : c.w) if (h.w && h.k[kRadius].have) g = std::max(g, h.k[kRadius].want - h.k[kRadius].base); return g; }
void settle(const Car& c) {  // bigger wheels on a standing car: lifted a little and set down again, so they don't start in the road
    const float g = grownBy(c);
    VEHICLE::SET_CAN_ADJUST_GROUND_CLEARANCE(c.v, TRUE);
    if (g > 0.05f && ENTITY::GET_ENTITY_SPEED(c.v) < 0.5f) {
        const Vector3 p = game::coords(c.v);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(c.v, game::vec(p.x, p.y, p.z + std::clamp(0.18f + g, 0.18f, 0.85f)), FALSE, FALSE, FALSE, 0.f);
        PHYSICS::ACTIVATE_PHYSICS(c.v);
        VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.v, TRUE, 0, TRUE);
    } else if (ENTITY::GET_ENTITY_SPEED(c.v) < 0.5f) {  // awake, so it settles on its wheels
        PHYSICS::ACTIVATE_PHYSICS(c.v);
        ENTITY::SET_ENTITY_VELOCITY(c.v, game::vec(0.f, 0.f, 0.03f));
    }
}

// ---- which car is which, and the file. Never the game's save: Kerosene\extreme_stance.ini
// A car is known by its model and plate. One the menu made (My Garage, the spawner) has the game's stand-in plate: that is known by its model and its parts.
struct Saved { std::string key; uint64_t model = 0; Tune t; std::vector<uint32_t> parts; int64_t height[2] = {-1, -1}; };  // height: the car's own height parts before Show Stance (-1: it didn't touch them)
std::vector<Saved> g_saved;
double g_saveAt = 0;
bool g_quiet = false;  // after Turn Everything Off: nothing is put back on by itself until a slider is moved
std::wstring stanceFile() { return util::dataDir() + L"extreme_stance.ini"; }
std::string plateOf(const Vehicle& v) {  // "": none, or the stand-in many cars share
    vmods::Info in;
    char raw[8] = {};
    if (!plateCode() || !vmods::inspect(Entity(v), &in) || !in.ecs) return "";
    const uintptr_t comp = compOf(kPlateFn, in.ecs);
    if (!comp || !peek(comp + 0x508, raw, 8)) return "";
    std::string s;
    for (char c : raw) { if (!c) break; if (c >= 'a' && c <= 'z') c = char(c - 32); if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_') s += c; }
    return s == "BOBRU" || s == "B0BRU" ? std::string() : s;
}
std::vector<uint32_t> partsOf(const Vehicle& v) {
    std::vector<uint32_t> out;
    vmods::Info in;
    std::vector<vmods::Part> parts;
    if (vmods::inspect(Entity(v), &in) && vmods::parts(in, &parts)) for (const auto& p : parts) if (p.hash) out.push_back(p.hash);
    std::sort(out.begin(), out.end());
    return out;
}
int differ(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) { std::vector<uint32_t> d; std::set_symmetric_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(d)); return int(d.size()); }
Saved* savedOf(const std::string& key) { for (Saved& s : g_saved) if (s.key == key) return &s; return nullptr; }
Car* carOf(const Vehicle& v) { for (Car& c : g_cars) if (c.v == v) return &c; return nullptr; }
std::string textOf(const Saved& s) {
    std::string t;
    for (const auto& a : s.t.a) for (float x : a) t += util::fmt("%.3f ", x);
    t += util::fmt("| %lld %lld |", (long long)s.height[0], (long long)s.height[1]);
    for (uint32_t p : s.parts) t += util::fmt(" %08X", p);
    if (s.t.braked()) t += util::fmt(" | %.3f %.3f", s.t.brakes[0], s.t.brakes[1]);
    return t;
}
void load() {
    util::Ini f;
    if (!f.load(stanceFile())) return;
    for (const auto& kv : f.kv) {
        const std::vector<std::string> part = util::split(kv.second, '|');
        const size_t dash = kv.first.find('_');
        if (part.size() < 3 || dash == std::string::npos) continue;
        Saved s;
        s.key = kv.first;
        s.model = strtoull(kv.first.c_str(), nullptr, 16);
        const char* p = part[0].c_str();
        bool fine = s.model != 0;
        for (auto& a : s.t.a) for (int i = 0; i < kRows; ++i) {
            char* end = nullptr;
            const float x = strtof(p, &end);
            if (end == p || !std::isfinite(x)) { fine = false; break; }
            p = end;
            a[i] = i == kIn ? std::clamp(x, -45.f, 45.f) : i == kOut ? std::clamp(x, -40.f, 40.f) : i == kOffset ? std::clamp(x, -30.f, 30.f) : i == kWide ? std::clamp(x, 0.40f, 2.50f) : std::clamp(x, 0.45f, 2.50f);
        }
        long long h0 = -1, h1 = -1;
        if (sscanf(part[1].c_str(), "%lld %lld", &h0, &h1) == 2) s.height[0] = h0, s.height[1] = h1;
        for (const std::string& x : util::split(part[2], ' ')) if (const uint32_t u = uint32_t(strtoul(x.c_str(), nullptr, 16))) s.parts.push_back(u);
        std::sort(s.parts.begin(), s.parts.end());
        float b0 = 1, b1 = 1;
        if (part.size() > 3 && sscanf(part[3].c_str(), "%f %f", &b0, &b1) == 2 && std::isfinite(b0) && std::isfinite(b1)) s.t.brakes[0] = std::clamp(b0, 0.50f, 2.20f), s.t.brakes[1] = std::clamp(b1, 0.50f, 2.20f);
        if (fine) g_saved.push_back(s);
    }
    util::log("stance: %d cars have a stance of their own", int(g_saved.size()));
}
void save(bool soon = true) {
    while (g_saved.size() > 200) g_saved.erase(g_saved.begin());  // the oldest go
    util::Ini f;
    for (const Saved& s : g_saved) f.set(s.key, textOf(s));
    const char* const head = "# nocat.menu: the Extreme Stance of each car (model and plate = front, rear | height parts | parts | brakes)\n";
    if (soon) f.saveSoon(stanceFile(), head); else f.save(stanceFile(), head);
}
std::string newKey(const Vehicle& v) {
    const std::string plate = plateOf(v), model = util::fmt("%016llX", (unsigned long long)game::modelOf(v));
    if (!plate.empty()) return model + "_" + plate;
    for (int i = 1;; ++i) { const std::string k = model + "_#" + std::to_string(i); if (!savedOf(k)) return k; }
}
Saved& entryFor(Car& c) {
    if (Saved* s = savedOf(c.key)) return *s;
    Saved s;
    s.key = c.key; s.model = game::modelOf(c.v); s.parts = partsOf(c.v);
    g_saved.push_back(s);
    return g_saved.back();
}
void drop(const std::string& key) { g_saved.erase(std::remove_if(g_saved.begin(), g_saved.end(), [&](const Saved& s) { return s.key == key; }), g_saved.end()); }
Car& adopt(const Vehicle& v) {
    if (Car* c = carOf(v)) return *c;
    Car c;
    c.v = v;
    c.key = newKey(v);
    if (const Saved* s = savedOf(c.key)) c.t = s->t;
    readBrakes(c);
    g_cars.push_back(c);
    return g_cars.back();
}

// ---- the cars out now
int g_page = -1, g_driftPage = -1;
struct Seen { Vehicle v; std::vector<uint32_t> parts; int same = 0; };
std::vector<Seen> g_seen;  // cars the menu made, until their parts are all on
void giveBack(Car& c) { if (!game::exists(c.v)) return; c.t = Tune{}; apply(c, true, false); }
void recognise(const Vehicle& v) {
    if (carOf(v)) return;
    const uint64_t model = game::modelOf(v);
    bool known = false;
    for (const Saved& s : g_saved) known = known || s.model == model;
    if (!known) return;
    std::string key;
    const std::string plate = plateOf(v);
    if (!plate.empty()) { key = util::fmt("%016llX_%s", (unsigned long long)model, plate.c_str()); if (!savedOf(key)) key.clear(); }
    if (key.empty() && game::spawnedByKerosene(v)) {
        auto it = std::find_if(g_seen.begin(), g_seen.end(), [&](const Seen& s) { return s.v == v; });
        if (it == g_seen.end()) { g_seen.push_back({v, partsOf(v), 0}); return; }
        const std::vector<uint32_t> parts = partsOf(v);
        if (parts != it->parts) { it->parts = parts; it->same = 0; return; }
        if (++it->same < 2) return;
        int least = 3;
        for (const Saved& s : g_saved) {  // the same car but for two parts at most, and not one that is out already
            if (s.model != model || std::any_of(g_cars.begin(), g_cars.end(), [&](const Car& c) { return c.key == s.key; })) continue;
            if (const int n = differ(s.parts, parts); n < least) least = n, key = s.key;
        }
    }
    const Saved* s = key.empty() ? nullptr : savedOf(key);
    if (!s) return;
    Car c;
    c.v = v; c.key = key; c.t = s->t;
    if (c.t.braked()) {  // its brakes as they came, all of them: they load a moment after the car
        static Vehicle s_wait;
        static int s_waited = 0;
        if (!(s_wait == v)) s_wait = v, s_waited = 0;
        if (readBrakes(c) < 4 && ++s_waited < 4) return;
    }
    if (!apply(c, true)) return;  // still loading: again in a second
    settle(c);
    util::log("stance: a car you set up is out: its stance is on (%s)", key.c_str());
    g_cars.push_back(c);
    if (ui::isOpen() && ui::currentMenu() == g_page) ui::refresh();
}
void carsTick(double now) {
    static double s_scan = 0, s_parts = 0;
    if (g_saveAt && now >= g_saveAt) { g_saveAt = 0; save(); }
    if (g_cars.empty() && (g_saved.empty() || g_quiet)) return;
    for (size_t i = 0; i < g_cars.size();) {
        Car& c = g_cars[i];
        if (!game::exists(c.v)) { g_cars.erase(g_cars.begin() + long(i)); continue; }
        if (now >= c.next) {  // twice a second: the game or a part moved it? Then on top of that again
            c.next = now + 0.5;
            apply(c, false);
        } else if (c.hold > 0) {
            --c.hold;
            Rig r;
            if (rigOf(c.v, &r)) brakes(c, r);
        }
        ++i;
    }
    if (g_quiet) return;
    if (now >= s_scan) {
        s_scan = now + 1.0;
        g_seen.erase(std::remove_if(g_seen.begin(), g_seen.end(), [](const Seen& s) { return !game::exists(s.v); }), g_seen.end());
        if (const Vehicle v = game::vehicle(); game::exists(v)) recognise(v);
        if (!g_saved.empty()) for (const Vehicle& v : game::nearbyVehicles(80.f, 32)) recognise(v);
    }
    if (now >= s_parts) {  // the parts it is known by, as they are now
        s_parts = now + 3.0;
        if (Car* c = carOf(game::vehicle())) if (Saved* s = savedOf(c->key)) if (auto p = partsOf(c->v); !p.empty() && p != s->parts) s->parts = p, g_saveAt = now + 1.0;
    }
}

// ---- the page
constexpr uint32_t kHeightSlot[2] = {0x5DABD1FEu, 0xD2BA6A19u};  // the Stance page's Front Height and Rear Height
Tune g_show;  // what the sliders show
Vehicle g_shown;
bool g_together = true;
float g_sizeWas[2] = {1, 1};
bool standsOn(const Vehicle& v) { Rig r; return game::exists(v) && carModel(v) && rigOf(v, &r); }
void changed(bool big) {
    const Vehicle v = game::vehicle();
    if (!standsOn(v)) return util::notify("Get in a car first");
    g_quiet = false;
    Car& c = adopt(v);
    c.t = g_show;
    apply(c, true);
    if (big) settle(c);
    else { VEHICLE::SET_CAN_ADJUST_GROUND_CLEARANCE(v, TRUE); PHYSICS::ACTIVATE_PHYSICS(v); }  // while you drag: awake, the springs do the rest
    if (c.t.stock() && (!savedOf(c.key) || (savedOf(c.key)->height[0] < 0 && savedOf(c.key)->height[1] < 0))) {
        const std::string key = c.key;
        drop(key);
        g_cars.erase(std::remove_if(g_cars.begin(), g_cars.end(), [&](const Car& x) { return x.v == v; }), g_cars.end());
    } else entryFor(c).t = c.t;
    g_saveAt = util::now() + 1.0;
}
int stepOf(uint32_t item) { const std::string n = item ? vshop::partName(item) : std::string(); const size_t at = n.find_last_of(' '); return at == std::string::npos ? 0 : atoi(n.c_str() + at); }
void showStance() {  // VIStancer's "Slammed / Stance". Its height comes from the game's own height parts, as on the Stance page: 14 cm, the lowest that still drives well
    const Vehicle v = game::vehicle();
    if (!standsOn(v)) return util::notify("Get in a car first");
    const float f[kRows] = {8.f, 7.5f, 2.5f, 0.96f, 1.12f, 1.18f}, r[kRows] = {9.5f, 8.5f, 2.5f, 0.96f, 1.12f, 1.24f};
    std::copy(f, f + kRows, g_show.a[0]); std::copy(r, r + kRows, g_show.a[1]);
    changed(false);
    Car& c = adopt(v);
    Saved& s = entryFor(c);
    for (int a = 0; a < 2; ++a) {
        const int64_t cur = vshop::readSlot(v, kHeightSlot[a]);
        const int step = cur > 0 ? stepOf(uint32_t(cur)) : 0;
        if (cur < 0 || (step >= 14 && step <= 30)) continue;  // can't be read, or as low already
        for (uint32_t p : vshop::nocatAll(kHeightSlot[a])) if (stepOf(p) == 14) { if (s.height[a] < 0) s.height[a] = cur; ::addVehiclePart(v, p); break; }
    }
    s.parts = partsOf(v);
    settle(c);
    util::notify("Show Stance: on");
    ui::refresh();
}
void backToStock() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a car first");
    int64_t height[2] = {-1, -1};
    if (const Car* c = carOf(v)) if (Saved* s = savedOf(c->key)) for (int a = 0; a < 2; ++a) height[a] = s->height[a], s->height[a] = -1;
    g_show = Tune{};
    changed(true);
    for (int a = 0; a < 2; ++a) {
        if (height[a] < 0) continue;
        if (height[a] > 0) ::addVehiclePart(v, uint32_t(height[a]));
        else if (const int64_t cur = vshop::readSlot(v, kHeightSlot[a]); cur > 0) ::removeVehiclePart(v, uint32_t(cur));
    }
    util::notify("Wheels back to stock");
    ui::refresh();
}
void buildStance(ui::Menu& m) {
    const Vehicle v = game::vehicle();
    g_shown = v;
    if (!game::exists(v)) { m.info("Get in a car", "Then set its wheels here."); return; }
    if (!carModel(v)) { m.info("Cars only", "On a bike this only bends the wheels."); return; }
    if (!standsOn(v)) { m.info("This one can't be changed", "Its wheels can't be read."); return; }
    const Car* c = carOf(v);
    g_show = c ? c->t : Tune{};
    g_sizeWas[0] = g_show.a[0][kSize]; g_sizeWas[1] = g_show.a[1][kSize];
    const auto text = [](const float* x, const char* fmt, float times, float none) { return [=] { return std::fabs(*x - none) < 1e-3f ? i18n::tr("Stock") : util::fmt(fmt, *x * times); }; };
    m.action("Show Stance", "Slammed, wide, big rims, lots of tilt. It lowers the car too.", [] { showStance(); })
        .action("Back to Stock", "Takes everything on this page off this car.", [] { backToStock(); });
    const char* const ends[2] = {"Front", "Rear"};
    const auto name = [&](int a, const char* what) { return std::string(ends[a]) + " " + what; };
    const auto rims = [](int a) {  // the rim grows with the wheel, so the tire stays as thick as it was
        float& was = g_sizeWas[a];
        float* t = g_show.a[a];
        if (g_together && was > 0.01f) t[kRims] = std::clamp(t[kRims] * t[kSize] / was, 0.45f, 2.50f);
        was = t[kSize];
        changed(false);
    };
    for (int a = 0; a < 2; ++a) m.real(name(a, "Camber"), &g_show.a[a][kIn], -45.f, 45.f, 0.5f, "%.1f", "Right: the tops of the wheels tip in, the stance look. Left: out.", [] { changed(false); }).val(text(&g_show.a[a][kIn], "%+.1f\xC2\xB0", 1.f, 0.f));
    for (int a = 0; a < 2; ++a) m.real(name(a, "Track Width"), &g_show.a[a][kOut], -40.f, 40.f, 0.5f, "%.1f", "Right: both wheels further out to the fenders. Left: further in.", [] { changed(false); }).val(text(&g_show.a[a][kOut], "%+.1f cm", 1.f, 0.f));
    for (int a = 0; a < 2; ++a) m.real(name(a, "Rim Offset"), &g_show.a[a][kOffset], -30.f, 30.f, 0.5f, "%.1f", "Moves the rim on its hub: right is poke, left is tuck.", [] { changed(false); }).val(text(&g_show.a[a][kOffset], "%+.1f cm", 1.f, 0.f));
    for (int a = 0; a < 2; ++a) m.real(name(a, "Wheel Size"), &g_show.a[a][kSize], 0.45f, 2.50f, 0.01f, "%.2f", "The whole wheel, tire and rim, smaller or bigger.", [a, rims] { rims(a); }).val(text(&g_show.a[a][kSize], "%.0f%%", 100.f, 1.f));
    for (int a = 0; a < 2; ++a) m.real(name(a, "Rim Size"), &g_show.a[a][kRims], 0.45f, 2.50f, 0.01f, "%.2f", "Only the rim. Bigger makes the tire thinner.", [] { changed(false); }).val(text(&g_show.a[a][kRims], "%.0f%%", 100.f, 1.f));
    for (int a = 0; a < 2; ++a) m.real(name(a, "Tire and Rim Width"), &g_show.a[a][kWide], 0.40f, 2.50f, 0.01f, "%.2f", "Wider or thinner wheels.", [] { changed(false); }).val(text(&g_show.a[a][kWide], "%.0f%%", 100.f, 1.f));
    for (int a = 0; a < 2; ++a) m.real(name(a, "Brake Size"), &g_show.brakes[a], 0.50f, 2.20f, 0.01f, "%.2f", "Brake disc and caliper, bigger to fill big rims.", [] { changed(false); }).val(text(&g_show.brakes[a], "%.0f%%", 100.f, 1.f));
    m.toggle("Rims Grow with Wheels", &g_together, "Wheel Size takes the rim along, so the tire stays as thick as it is.");
    m.info("Kept for This Car", "Your stance is remembered for each car and comes back when that car is out again.");
}
void buildDrift() {
    ui::get(g_driftPage)
        .toggle("Drift Power", &g_power, "More power the further the car slides, so a drift doesn't die. Straight ahead it's stock.", [] { if (!g_power) powerOff(); }).noSave()
        .list("Drift Power Feel", &g_feel, [] { std::vector<std::string> n; for (const Feel& f : kFeels) n.push_back(f.name); return n; }(), "Street is mild, Big Angle is wild. Letting go of the handbrake gives a short kick.")
        .toggle("Drift Score", &g_scoreOn, "Points while you slide, more for tricks like a feint or a donut. Hit something and they're gone.", [] { g_score = Score{}; trickOff(); }).noSave()
        .info("Best Drift", "Your best score so far.", [] { return grouped(best()); })
        .toggle("Drift Camera", &dcam::g_on, "Looks where the car slides, not where it points. Right stick: to the side. R3: behind.").noSave()
        .real("Camera Swing", &dcam::g_swing, 0.f, 1.f, 0.05f, "%.2f", "How much of the slide the camera follows. 0 stays behind the car.")
        .real("Camera Speed", &dcam::g_lag, 1.f, 12.f, 0.5f, "%.1f", "Low: slow and smooth. High: quick.")
        .real("Camera Distance", &dcam::g_dist, 2.5f, 12.f, 0.25f, "%.2f m", "How far behind the car.")
        .real("Camera Height", &dcam::g_height, 0.5f, 4.f, 0.1f, "%.1f m", "How high above the car. The same on low and high cars.")
        .toggle("Camera Follows Hills", &dcam::g_road, "The camera rises and falls with the road.")
        .toggle("Look Back in Reverse", &dcam::g_reverse, "The camera turns round when you back up from a stop.");
}
void on(const char* title, std::function<void(ui::Menu&)> f) {
    const int p = pageOf(title);
    if (p < 0) return util::log("stance: no page called %s: its rows are left out", title);
    ui::Menu& m = ui::get(p);
    if (auto before = m.rebuild) m.rebuild = [before, f](ui::Menu& r) { before(r); f(r); };  // a page made anew each time it opens
    else f(m);
}
}  // namespace

void off();
void install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    g_page = ui::create("Extreme Stance", "vehicle_modshop");
    ui::get(g_page).rebuild = buildStance;
    ui::get(g_page).remember = false;  // its numbers belong to the car
    g_driftPage = ui::create("Drifting", "vehicle_performance");
    buildDrift();
    const char* const what = "Camber, track, offset, wheel size and width without steps, front and rear apart. Kept for each car.";
    on("Stance", [what](ui::Menu& m) { if (const Vehicle v = game::vehicle(); game::exists(v) && carModel(v)) m.link("Extreme Stance", g_page, what); });
    on("Vehicle", [what](ui::Menu& m) {
        m.link("Extreme Stance", g_page, what)
            .link("Drifting", g_driftPage, "Drift power, a score and a camera that follows the slide.");
    });
    on("Driving Extras", [](ui::Menu& m) { m.link("Drifting", g_driftPage, "Drift power, a score and a camera that follows the slide."); });
    findRows();
    load();
    util::onPluginUnload([] { off(); });  // before a reload too: the next copy must find the cars' own wheels
    util::log("stance: installed");
}
void tick(double now) {
    static double s_last = 0;
    const float dt = s_last > 0 && now - s_last < 0.25 ? float(std::clamp(now - s_last, 0.0, 0.1)) : 0.f;
    s_last = now;
    const bool drift = g_power || g_push.v.valid() || g_scoreOn || dcam::g_on || dcam::g_side.v.valid();
    const bool page = ui::isOpen() && ui::currentMenu() == g_page;
    if (!drift && !page && !g_saveAt && g_cars.empty() && (g_saved.empty() || g_quiet)) return;
    if (!game::exists(game::me())) return;  // no natives before you are in the world
    carsTick(now);
    if (page && !(game::vehicle() == g_shown)) ui::refresh();
    if (!drift) return;
    const Now d = look(now);
    powerTick(d, dt);
    scoreTick(d, dt);
    dcam::tick(d, now, dt);
}
void off() {
    g_power = g_scoreOn = dcam::g_on = false;
    powerOff();
    g_score = Score{};
    trickOff();
    dcam::letGo();
    for (Car& c : g_cars) giveBack(c);
    g_cars.clear();
    g_seen.clear();
    g_quiet = true;  // the file is kept: they come back after a restart, or once a slider is moved
    if (g_saveAt) { g_saveAt = 0; save(false); }
}
bool nocatShow(const Vehicle& v, const float (&wheels)[2][6]) {  // the skybase's show cars: never in the file, gone with the car
    if (!game::exists(v) || !carModel(v)) return false;
    Car* c = carOf(v);
    if (!c) { Car n; n.v = v, n.key = "show"; g_cars.push_back(n); c = &g_cars.back(); }
    memcpy(c->t.a, wheels, sizeof c->t.a);
    return apply(*c, true, false);
}
}  // namespace nocat::ported_stance
