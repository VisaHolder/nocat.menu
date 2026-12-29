// Vehicle features taken over from other open mods. Full licence texts: licenses/ported/drive.txt. All MIT.
//   Air Suspension (heights, timing, order, automatic), Drift Tires, front and rear grip: VI-Stance, embrayage and the VI-Stance contributors, 64a3c1d
//   Spring, damping, travel and the setups: VIStancer, Bepsi, ae1d3d6
//   Rim and wheel size as the game's own parts, handling copy, hydraulics, trailers, drive through cars, crash bomb, bumper cars, stay on the ground,
//     next seat: OpenLeonidaMenu, James St-Pierre, 095fd58
//   Brakes, handbrake, steering and wheelspin sliders: vice-menu, Exanety, ACDevkit and the Kerosene contributors, 4fb5002
//   Brake lights when stopped (ImmersiveLights), realistic crashes (RealisticDamage): gta6-vise-mods, LoronsoDev, 84b6147
//   Realistic crashes by the real impact speed (RelativeSpeedCrumple, based on RealisticDamage): GTA6-Mods, Kainey, 4690050
//   Copy a car: GTA-6-Car-Copy, shapowed, 66bbb7c
//   No car alarms: VINCO 0.10.0, Ethan Aldrich, 1c4a195 (the MIT one)
//   No flight limits: viceunbound, paulohenriquekavasouza, 1563c12
//   Route arrows, minimap zoom: x3GPS, Alexr03, 4430805; how the game's icons work: Route Arrows, SpysyWeeb, 4746dbd
//   Arrow over the next turn: x3GPS, Alexr03, ab2b403; braking colours: Speed Trace GPS, rafaelcarpeta, 32bd851 (licenses/ported/route.txt)
//   Bike glide: glideline, DCLN, e1c39ca
//   Wheelies that balance themselves: ViceWheelie, Claus, cffb52f (ported_stunts2_bike.inl, licenses/ported/stunts2.txt)
//   Balance wheelies, stoppies, bunny hop: ViceWheelie, Claus, 4d4e8c9; steering in a wheelie: ViceUnleashed, Claus, 99d0ba5
//   Trick points: ScooterFam, the Scooter Fam contributors, ccf108b
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 peds, 1 vehicles
namespace vshop {
void nocatExactly(const Vehicle& v, const std::vector<uint32_t>& parts);
std::vector<uint32_t> nocatAll(uint32_t slot);
int64_t readSlot(const Vehicle& v, uint32_t slot);
}
namespace nocat::modes { int padChords(); }  // the buttons the running game mode uses with LB held (ported_modes.cpp)
namespace nocat::tankbike { void keep(const Vehicle& v, double now); }
namespace nocat::powershare { bool theirs(const Entity& e); }
namespace nocat::ported_drive {
namespace {
constexpr float kPi = 3.14159265f, kRad = kPi / 180.f, kG = 9.81f;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 sub(const Vector3& a, const Vector3& b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
float dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector3 cross(const Vector3& a, const Vector3& b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
bool unit(Vector3& a) { const float l = std::sqrt(dot(a, a)); if (!(l > 1e-6f)) return false; a = v3(a.x / l, a.y / l, a.z / l); return true; }
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR, in the world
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
bool getF(uintptr_t at, float* v) { return peek(at, v, 4) && std::isfinite(*v); }
bool setF(uintptr_t at, float v) { return std::isfinite(v) && poke(at, &v, 4); }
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
void line(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {  // as ported.cpp's
    using Line = void (*)(float, float, float, float, float, uint32_t);
    static const Line fn = [] { HMODULE m = GetModuleHandleW(L"ViceHook.dll"); return m ? reinterpret_cast<Line>(reinterpret_cast<void*>(GetProcAddress(m, "drawLine"))) : nullptr; }();
    if (fn) { fn(x1, y1, x2, y2, width, rgba); ui::noteDrew(); }
}
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (ui::get(i).title == title) return i; return -1; }
bool busy() { return noclip::active() || freecam::active() || spooner::active(); }

struct In { bool pad = false; float lt = 0, rt = 0, lx = 0, ly = 0; uint32_t b = 0, was = 0; bool held(uint32_t m) const { return (b & m) == m; } bool hit(uint32_t m) const { return (b & m) == m && (was & m) != m; } };
In g_in;  // the pad while the menu is closed
constexpr uint32_t kUp = 1, kDown = 2, kLeft = 4, kLB = 0x100, kA = 0x1000;
void readPad() {
    const uint32_t was = g_in.b;
    g_in = In{};
    util::Pad p{};
    if (ui::isOpen() || !util::padState(&p)) return;
    const auto axis = [](SHORT s) { const float v = std::clamp(float(s) / 32767.f, -1.f, 1.f); return std::fabs(v) < 0.15f ? 0.f : v; };
    g_in.pad = true; g_in.lt = p.leftTrigger / 255.f; g_in.rt = p.rightTrigger / 255.f; g_in.lx = axis(p.lx); g_in.ly = axis(p.ly); g_in.b = p.buttons; g_in.was = was;
}
Vehicle mine() { return game::driverSeat() ? game::vehicle() : Vehicle{}; }

// ======== the wheels of a vehicle, in the game's memory ========
constexpr uintptr_t kWheelsFn = 0x515D910, kHeightFn = 0x24F1DD0, kVisualFn = 0x53D5CF0;
bool wheelCode() {
    static const bool ok = [] {
        const uint8_t a[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00}, b[] = {0xC5, 0xFA, 0x11, 0x49, 0x48, 0xE9, 0xE6, 0xFC, 0xD1, 0x02},
                      c[] = {0x56, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x30, 0xC5, 0xF8, 0x29, 0x74, 0x24};
        const bool good = sig(kWheelsFn, a) && sig(kHeightFn, b) && sig(kVisualFn, c);
        if (!good) util::log("drive: the wheel code isn't where 1.0.2.1 has it: no air suspension, springs or handling");
        return good;
    }();
    return ok;
}
constexpr int kMostWheels = 10;
struct Wheel { uintptr_t w = 0, rt = 0; bool rear = false; };
struct Rig { uintptr_t veh = 0, comp = 0; int n = 0; Wheel w[kMostWheels]; };
uintptr_t wheelsOf(uint32_t ecs) {
    NC_TRY { return reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + kWheelsFn)(ecs); } NC_EXCEPT(0) { return 0; }
    return 0;
}
bool rigOf(const Vehicle& v, Rig* r) {
    *r = Rig{};
    vmods::Info in;
    if (!wheelCode() || !vmods::inspect(Entity(v), &in) || !in.vehicle || !in.ecs) return false;
    int32_t n = 0;
    uintptr_t list = 0;
    const uintptr_t comp = wheelsOf(in.ecs);
    if (!comp || !peek(comp + 0x94, &n, 4) || !peek(comp + 0x98, &list, 8) || n < 2 || n > kMostWheels) return false;
    for (int i = 0; i < n; ++i) {
        uintptr_t w = 0, owner = 0, rt = 0, rtOwner = 0;
        uint8_t flags = 0;
        if (!peek(list + 8ull * i, &w, 8) || !peek(w + 0x1160, &owner, 8) || owner != in.vehicle || !peek(w + 0x1198, &flags, 1)) return false;
        if (!peek(w + 0x1180, &rt, 8) || !peek(rt, &rtOwner, 8) || rtOwner != in.vehicle) rt = 0;  // its suspension is still loading
        r->w[i] = {w, rt, (flags & 4) != 0};
    }
    r->veh = in.vehicle; r->comp = comp; r->n = n;
    return true;
}
bool heightTo(const Wheel& w, float v) {  // the game's own setter: it works the limits out again; then where the wheel is drawn
    NC_TRY {
        reinterpret_cast<void (*)(uintptr_t, float)>(base() + kHeightFn)(w.rt, v);
        const uintptr_t info = *reinterpret_cast<const uintptr_t*>(w.rt + 8);
        const uint32_t cap = *reinterpret_cast<const uint32_t*>(w.w + 0xC10), count = *reinterpret_cast<const uint32_t*>(w.w + 0xC14), slot = *reinterpret_cast<const uint32_t*>(w.w + 0x1010);
        if (info && cap == 7 && count && count <= cap && slot < count) {
            const float at = *reinterpret_cast<const float*>(info + 0x9C) + v + *reinterpret_cast<const float*>(w.rt + 0x4C);
            if (std::isfinite(at) && std::fabs(at) < 3.f) reinterpret_cast<void (*)(uintptr_t, float)>(base() + kVisualFn)(w.w + 0xC00, at);
        }
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}

// ======== air suspension, springs ========
// What the parts and the game gave a wheel stays the base; ours comes on top of it. A value that isn't the one written last is the game's new base (parts
// of the Stance page went on or off), so a saved stance and this never fight over a number.
struct Mine { uintptr_t at = 0; float base = 0, wrote = 0; };
float follow(Mine& m, uintptr_t at, float now) {
    if (m.at != at && !(m.at && std::fabs(now - m.wrote) < 1e-5f)) m.base = now;
    else if (std::fabs(now - m.wrote) > 1e-5f) m.base = now;
    m.at = at;
    return m.base;
}
bool g_air = false;
int g_low[2] = {-10, -10}, g_drive[2] = {0, 0}, g_high[2] = {8, 8}, g_level = 1, g_order = 0, g_moving = 0, g_stopped = 0, g_parked = 0;
float g_airTime = 2.f;
float g_spring[2] = {0, 0}, g_damp[2] = {1, 1}, g_travel[2] = {0, 0};  // front, rear
bool springsOn() { return g_spring[0] || g_spring[1] || g_damp[0] != 1.f || g_damp[1] != 1.f || g_travel[0] || g_travel[1]; }
struct Ride {
    Vehicle v;
    Mine h[kMostWheels], trav[kMostWheels];
    int level = 1;
    float at[2] = {0, 0}, from[2] = {0, 0}, to[2] = {0, 0};  // cm
    float t = 1.f, wake = 0;
    int motion = -1;  // 0 moving, 1 stopped, 2 parked
    float still = 0, off = 0;
    double next = 0;
    bool springs = false, air = false;
};
std::vector<Ride> g_rides;
const int* heightsOf(int level) { return level <= 0 ? g_low : level == 1 ? g_drive : g_high; }
void go(Ride& r, int level) {
    r.level = std::clamp(level, 0, 2);
    const int* to = heightsOf(r.level);
    for (int a = 0; a < 2; ++a) { r.from[a] = r.at[a]; r.to[a] = float(to[a]); }
    r.t = r.from[0] == r.to[0] && r.from[1] == r.to[1] ? 1.f : 0.f;
    r.wake = 0.5f;
}
float eased(float u) { return u * u * u * (10.f + u * (-15.f + 6.f * u)); }
void auto_(Ride& r, float dt) {  // moving over 2 km/h; stopped under 0.5 km/h for 2 s; parked: the engine off for half a second
    if (!g_moving && !g_stopped && !g_parked) return;
    const bool engine = yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, r.v));
    const float v = ENTITY::GET_ENTITY_SPEED(r.v);
    int next = r.motion;
    r.off = engine ? 0.f : r.off + dt;
    if (r.off >= 0.5f) next = 2;
    else if (!engine) return;
    else if (v > 2.f / 3.6f) next = 0, r.still = 0;
    else if (v < 0.5f / 3.6f) { r.still += dt; if (r.still >= 2.f || r.motion == 2) next = 1; }
    else r.still = 0;
    if (next == r.motion) return;
    const bool first = r.motion < 0;
    r.motion = next;
    const int want = next == 0 ? g_moving : next == 1 ? g_stopped : g_parked;
    if (!first && want) { go(r, want - 1); if (r.v == game::vehicle()) g_level = r.level; }
}
bool scalar(Mine& m, uintptr_t at, float add, float times, float lo, float hi) {  // true: written
    float now = 0;
    if (!getF(at, &now) || std::fabs(now) > 1e4f) return false;
    const float b = follow(m, at, now), want = add == 0.f && times == 1.f ? b : std::clamp(b * times + add, std::min(lo, b), std::max(hi, b));
    m.wrote = now;
    if (std::fabs(want - now) < 1e-6f || !setF(at, want)) return false;
    m.wrote = want;
    return true;
}
// Damping: two numbers (going in, coming back out) in the suspension data the wheels point to, and wheels share it: each address once, its own
// value kept by address. (+0x74 and +0x44 of a wheel's suspension, which VIStancer writes, are worked out again by the game while it moves.)
std::map<uintptr_t, Mine> g_dampKept;
void dampTo(const Rig& rig, bool springs) {
    std::vector<uintptr_t> done;
    for (int i = 0; i < rig.n; ++i) {
        uintptr_t info = 0;
        if (!rig.w[i].rt || !peek(rig.w[i].rt + 8, &info, 8) || info < 0x10000 || std::find(done.begin(), done.end(), info) != done.end()) continue;
        done.push_back(info);
        float a = 0, b = 0;
        if (!getF(info + 8, &a) || !getF(info + 0xC, &b) || a < 0 || b < 0 || a > 200.f || b > 200.f) continue;
        // +8 holds the car against going down (a half metre drop: 169 mm deep, 50 with three times the number), +0xC against coming back up (22 mm, then 0)
        scalar(g_dampKept[info + 8], info + 8, 0.f, springs ? 1.f + 0.1f * g_spring[rig.w[i].rear] : 1.f, 0.f, 200.f);
        scalar(g_dampKept[info + 0xC], info + 0xC, 0.f, springs ? g_damp[rig.w[i].rear] : 1.f, 0.f, 200.f);
    }
}
void apply(Ride& r, const Rig& rig, bool air, bool springs) {
    uint8_t mode = 0;
    if (!peek(rig.comp + 0x10, &mode, 1) || (mode & 1)) return;  // the game has lowered it itself: left to it
    if (r.springs || springs) dampTo(rig, springs);
    for (int i = 0; i < rig.n; ++i) {
        const Wheel& w = rig.w[i];
        const int a = w.rear;
        if (!w.rt) continue;
        bool again = false;
        if (r.springs || springs) {
            again |= scalar(r.trav[i], w.rt + 0x38, springs ? g_travel[a] : 0.f, 1.f, -0.25f, 0.5f);
        }
        float now = 0;
        if (!getF(w.rt + 0x48, &now) || std::fabs(now) > 1.f) continue;
        const float b = follow(r.h[i], w.rt + 0x48, now), want = std::clamp(b + (air ? r.at[a] / 100.f : 0.f), std::min(-0.45f, b), std::max(0.65f, b));
        r.h[i].wrote = now;
        if (!again && std::fabs(want - now) < 1e-6f) continue;
        if (heightTo(w, want)) r.h[i].wrote = want, r.wake = std::max(r.wake, 0.3f);
    }
    r.springs = springs;
}
void giveBack(Ride& r) {
    Rig rig;
    if (!game::exists(r.v) || !rigOf(r.v, &rig)) return;
    r.at[0] = r.at[1] = 0;
    apply(r, rig, false, false);
    PHYSICS::ACTIVATE_PHYSICS(r.v);
}
Ride& rideOf(const Vehicle& v) {
    for (Ride& r : g_rides) if (r.v == v) return r;
    if (g_rides.size() >= 8) { giveBack(g_rides.front()); g_rides.erase(g_rides.begin()); }
    g_rides.push_back(Ride{});
    g_rides.back().v = v;
    return g_rides.back();
}
void airTo(int level) {
    g_level = std::clamp(level, 0, 2);
    if (!g_air) return;  // also when remembered options come back, before there is a world
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return;
    go(rideOf(v), g_level);
}
void rideTick(double now, float dt) {
    if (!g_air && !springsOn() && g_rides.empty()) return;
    if (!wheelCode()) return;
    const Vehicle me = mine();
    const bool in = game::exists(me);
    if (in && (g_air || springsOn())) {
        Ride& r = rideOf(me);
        if (g_air && !r.air) { r.air = true; r.motion = -1; r.at[0] = r.at[1] = 0; go(r, 1); }  // just switched on, or a new car: from where it stands to Drive
        if (g_air && g_in.held(kLB)) {  // LB and the D-pad, while driving
            pads::block(VH_BLOCK_PAD_NAV);
            const uint32_t theirs = uint32_t(nocat::modes::padChords());
            const int step = !(theirs & kUp) && g_in.hit(kLB | kUp) ? 1 : !(theirs & kDown) && g_in.hit(kLB | kDown) ? -1 : 0;
            if (step) { go(r, r.level + step); g_level = r.level; util::notify(r.level == 0 ? "Suspension: Low" : r.level == 1 ? "Suspension: Drive" : "Suspension: High"); }
        }
        if (ui::isOpen()) g_level = r.level;
    }
    for (size_t i = 0; i < g_rides.size();) {
        Ride& r = g_rides[i];
        if (!game::exists(r.v)) { g_rides.erase(g_rides.begin() + long(i)); continue; }
        const bool driven = in && r.v == me, springs = springsOn() && driven;
        if (!g_air && !springs) { giveBack(r); g_rides.erase(g_rides.begin() + long(i)); continue; }
        if (!g_air) r.air = false;
        if (g_air) auto_(r, dt);
        if (r.t < 1.f && g_air) {
            r.t = std::min(1.f, r.t + dt / std::clamp(g_airTime, 0.25f, 10.f));
            const bool both = r.from[0] != r.to[0] && r.from[1] != r.to[1];
            for (int a = 0; a < 2; ++a) {
                const float u = both && g_order ? std::clamp(r.t * 2.f - (a == (g_order == 1 ? 0 : 1) ? 0.f : 1.f), 0.f, 1.f) : r.t;
                r.at[a] = r.from[a] + (r.to[a] - r.from[a]) * eased(u);
            }
            r.next = 0;
            r.wake = 0.5f;
        }
        if (now >= r.next) { r.next = now + 0.25; Rig rig; if (rigOf(r.v, &rig)) apply(r, rig, g_air, springs); }
        if (r.wake > 0) { r.wake -= dt; PHYSICS::ACTIVATE_PHYSICS(r.v); }  // a sleeping car wouldn't move to its new height
        ++i;
    }
}
const struct { const char* name; float s[2], d[2], t[2]; } kSetups[] = {
    {"Stock", {0, 0}, {1, 1}, {0, 0}}, {"Street", {1, 1}, {1.25f, 1.25f}, {0, 0}}, {"Slammed", {4.5f, 4.5f}, {2, 2}, {-.04f, -.04f}}, {"Drift", {3, 2}, {1.6f, 1.35f}, {0, 0}},
    {"Track", {3.5f, 3.5f}, {1.85f, 1.85f}, {0, 0}}, {"Big Rims", {2, 2}, {1.4f, 1.4f}, {.12f, .12f}}, {"Off-Road", {-1, -1}, {.7f, .7f}, {.18f, .18f}}, {"Squat", {1.5f, 2.5f}, {1.2f, 1.5f}, {.14f, -.04f}}};
int g_setup = 0;
void setupTo(int i) { for (int a = 0; a < 2; ++a) g_spring[a] = kSetups[i].s[a], g_damp[a] = kSetups[i].d[a], g_travel[a] = kSetups[i].t[a]; }

// hydraulics: a kick up, and the stick tips it
bool g_hydro = false;
void hydroTick() {
    if (!g_hydro || !g_in.hit(kLB) || (g_air && std::fabs(g_in.lx) < 0.3f && std::fabs(g_in.ly) < 0.3f)) return;  // with air suspension on, LB alone is that one's
    const Vehicle v = mine();
    if (!game::exists(v) || ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(v, FALSE) > 1.5f) return;
    ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(v, 1, v3(0, 0, 3.5f), FALSE, FALSE, TRUE, FALSE);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v, v3(g_in.ly * 1.5f, g_in.lx * 1.5f, 0.f));
}

// ======== rim and wheel size: the game's own parts, so they are kept with a saved car ========
struct Size { const char* label; const char* desc; const char* key; uint32_t slot; int lo, hi, at; std::vector<std::pair<int, uint32_t>> steps; };
Size g_sizes[] = {{"Front Rim Size", "The front rims alone. Smaller to the left, bigger to the right.", "rim_size_front", 0xC603838Cu, -15, 20, 0, {}},
                  {"Rear Rim Size", "The rear rims alone. Smaller to the left, bigger to the right.", "rim_size_rear", 0x8CBB1281u, -15, 20, 0, {}},
                  {"Front Wheel Size", "The whole front wheel, tire and rim. Smaller to the left, bigger to the right.", "wheel_size_front", 0x011A656Du, -8, 15, 0, {}},
                  {"Rear Wheel Size", "The whole rear wheel, tire and rim. Smaller to the left, bigger to the right.", "wheel_size_rear", 0xF58F0E57u, -8, 15, 0, {}}};
struct Own { Vehicle v; uint32_t slot, part; };  // what a slot had before it was changed here
std::vector<Own> g_own;
Vehicle g_wakeCar;
int g_wakeFrames = 0;
uint32_t stat(const char* key, const char* less, const char* more, int step) {
    return step ? util::joaat(util::fmt("cmn_statmod_%s_%s_%02d", key, step < 0 ? less : more, std::abs(step)).c_str()) : 0;
}
void put(const Vehicle& v, uint32_t slot, uint32_t part) {  // 0: what it had before
    const int64_t cur = vshop::readSlot(v, slot);
    if (cur < 0) return;
    auto it = std::find_if(g_own.begin(), g_own.end(), [&](const Own& o) { return o.v == v && o.slot == slot; });
    if (it == g_own.end()) { if (g_own.size() > 96) g_own.erase(g_own.begin()); g_own.push_back({v, slot, uint32_t(cur)}); it = g_own.end() - 1; }
    if (!part) {  // stock: nothing, or a part of the car's own that isn't one of these steps
        part = it->part;
        for (const Size& s : g_sizes) if (s.slot == slot) for (const auto& k : s.steps) if (k.second == part) part = 0;
    }
    if (uint32_t(cur) == part) return;
    if (part) ::addVehiclePart(v, part);
    else if (cur > 0) ::removeVehiclePart(v, uint32_t(cur));
    g_wakeCar = v; g_wakeFrames = 60;
}
bool readSizes() {  // only the steps the game really has
    if (!g_sizes[0].steps.empty()) return true;
    for (Size& s : g_sizes) {
        const std::vector<uint32_t> all = vshop::nocatAll(s.slot);
        if (all.empty()) continue;
        for (int i = s.lo; i <= s.hi; ++i) {
            const uint32_t p = stat(s.key, "decrease", "increase", i);
            if (!i) s.steps.emplace_back(0, 0);
            else if (std::find(all.begin(), all.end(), p) != all.end()) s.steps.emplace_back(i, p);
        }
    }
    return !g_sizes[0].steps.empty();
}
// front and rear height (cm), camber, camber more in front, track (cm), width, rims (front, rear), wheels (front, rear)
struct Look { const char* name; const char* desc; int f, r, camber, nose, out, wide, rim, wheel, setup; };
const Look kLooks[] = {{"Track Car", "Low and wide with stiff springs, for corners.", -6, -5, 1, 1, 6, 6, 1, 0, 4},
                       {"Big Rims", "High up on the biggest rims that go on.", 26, 26, 0, 0, 5, 1, 20, 15, 5},
                       {"Off-Road", "High, wide tires and soft springs.", 26, 26, 0, 0, 10, 8, 0, 15, 6},
                       {"Squat", "Nose in the air, tail on the ground.", 30, -18, 0, 0, 10, 6, 6, 6, 7}};
void nearest(const Vehicle& v, Size& s, int want) {
    uint32_t part = 0;
    int best = 0;
    for (const auto& k : s.steps) if (k.first <= want && k.first >= best) best = k.first, part = k.second;
    put(v, s.slot, part);
}
void lookOn(const Look& l) {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a car first");
    readSizes();
    put(v, 0x5DABD1FEu, stat("suspension_front", "lower", "raise", l.f));
    put(v, 0xD2BA6A19u, stat("suspension_rear", "lower", "raise", l.r));
    put(v, 0x22102152u, stat("wheel_camber", "decrease", "increase", l.camber));
    put(v, 0xF75A745Au, stat("wheel_camber_front", "decrease", "increase", l.nose));
    put(v, 0x2709D15Cu, stat("wheel_spacing", "decrease", "increase", l.out));
    put(v, 0xAFF34718u, stat("wheel_width", "decrease", "increase", l.wide));
    for (int i = 0; i < 4; ++i) nearest(v, g_sizes[i], i < 2 ? l.rim : l.wheel);
    g_setup = l.setup;
    setupTo(l.setup);
    util::notify("%s: on. The springs under Suspension go with it", l.name);
    ui::refresh();
}
void wakeTick() { if (g_wakeFrames <= 0) return; --g_wakeFrames; if (game::exists(g_wakeCar)) PHYSICS::ACTIVATE_PHYSICS(g_wakeCar); else g_wakeFrames = 0; }
bool bikeModel(const Vehicle& v) { const models::Model* m = models::find(models::VEHICLES, game::modelOf(v)); return m && m->category.find("Motorcycle") != std::string::npos; }
void stanceRows(ui::Menu& m) {
    const Vehicle v = game::vehicle();
    if (!game::exists(v) || bikeModel(v)) return;
    if (readSizes())
        for (Size& s : g_sizes) {
            if (s.steps.size() < 2) continue;
            std::vector<std::string> names;
            const int64_t cur = vshop::readSlot(v, s.slot);
            s.at = 0;
            for (size_t i = 0; i < s.steps.size(); ++i) {
                names.push_back(s.steps[i].first ? util::fmt("%+d", s.steps[i].first) : "Stock");
                if (!s.steps[i].first && !s.at) s.at = int(i);
                if (cur > 0 && s.steps[i].second == uint32_t(cur)) s.at = int(i);
            }
            Size* p = &s;
            m.list(s.label, &s.at, names, s.desc, [p] { const Vehicle c = game::vehicle(); if (game::exists(c)) put(c, p->slot, p->steps[size_t(std::clamp(p->at, 0, int(p->steps.size()) - 1))].second); }).noWrap().noSave();
        }
    for (const Look& l : kLooks) m.action(l.name, std::string(l.desc) + " Select puts it on.", [&l] { lookOn(l); });
}

// ======== handling ========
// The numbers live in the wheel part of the handling. Where the car has no copy of its own they are shared by every car of its model, so they are only
// ever changed while you drive it, and put back when you get out.
int g_brakes = 100, g_hand = 100, g_bias = 0, g_steer = 100, g_spin = 0, g_grip[2] = {100, 100}, g_slide = 100;
bool g_drift = false, g_paste = false;
constexpr int kWords = (0x1B8 - 0x8) / 4, kRec = (0x34 - 0x8) / 4;
struct Word { uint32_t base, wrote; bool used; };
struct Hand { Vehicle v; uintptr_t part = 0, data = 0; int recs = 0; bool on = false; Word w[kWords] = {}, r[2][kRec] = {}; };
Hand g_h;
struct Copied { bool have = false; int recs = 0; uint32_t w[kWords], r[2][kRec]; std::string name; } g_copied;
float asF(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
uint32_t asU(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
bool handlingOn() { return g_drift || (g_paste && g_copied.have) || g_brakes != 100 || g_hand != 100 || g_bias || g_steer != 100 || g_spin || g_grip[0] != 100 || g_grip[1] != 100 || g_slide != 100; }
bool partGood(uintptr_t part, uintptr_t* data, int* recs) {
    uintptr_t type = 0;
    uint16_t n = 0;
    float lock = 0, brake = 0, hand = 0, spin = 0, back = 0;
    if (!base() || !part || (part & 7) || !peek(part, &type, 8) || type != base() + 0x65594C0 || !peek(part + 0x1F8, data, 8) || !*data || (*data & 3) || !peek(part + 0x200, &n, 2) || n < 1 || n > 2) return false;
    if (!getF(part + 8, &lock) || !getF(part + 0xB4, &brake) || !getF(part + 0xCC, &hand) || !getF(part + 0x108, &spin) || !getF(part + 0x10C, &back)) return false;
    if (lock < 0 || lock > 1.6f || brake < 0 || brake > 60.f || hand < 0 || hand > 60.f || spin < 0 || spin > 60.f || back < 0 || back > 100.f) return false;
    *recs = n;
    return true;
}
// Single axle records: the rear wheels look at a number of their own for their peak grip. It outlives this plugin on purpose, so a late look at it is safe.
float* rearPeak() { static float* const p = new float[4]{1.f, 1.f, 1.f, 1.f}; return p; }
void rearLook(const Vehicle& v, uintptr_t data, bool ours) {
    Rig rig;
    if (!rigOf(v, &rig)) return;
    for (int i = 0; i < rig.n; ++i) {
        uintptr_t rec = 0, peak = 0;
        const uintptr_t stock = data + 0x24, own = reinterpret_cast<uintptr_t>(rearPeak());
        if (!rig.w[i].rear || !peek(rig.w[i].w + 0x1178, &rec, 8) || rec != data || !peek(rig.w[i].w + 0xAF0, &peak, 8)) continue;
        if (ours && peak == stock) poke(rig.w[i].w + 0xAF0, &own, 8);
        else if (!ours && peak == own) poke(rig.w[i].w + 0xAF0, &stock, 8);
    }
}
void restoreHandling() {
    if (!g_h.on) return;
    uintptr_t data = 0;
    int n = 0;
    if (partGood(g_h.part, &data, &n)) {
        if (game::exists(g_h.v)) rearLook(g_h.v, g_h.data, false);
        const auto back = [](uintptr_t at, Word& w) { uint32_t now = 0; if (w.used && w.base != w.wrote && peek(at, &now, 4) && now == w.wrote) poke(at, &w.base, 4); };
        for (int i = 0; i < kWords; ++i) back(g_h.part + 8 + 4 * i, g_h.w[i]);
        if (data == g_h.data) for (int r = 0; r < std::min(n, g_h.recs); ++r) for (int i = 0; i < kRec; ++i) back(data + 0x34 * r + 8 + 4 * i, g_h.r[r][i]);
    }
    g_h = Hand{};
}
uint32_t baseOf(uintptr_t at, Word& w, bool* ok) {
    uint32_t now = 0;
    if (!peek(at, &now, 4)) { *ok = false; return 0; }
    if (!w.used || now != w.wrote) w.base = now;  // the game set it since: tuning, a repair
    w.used = true;
    w.wrote = now;
    return w.base;
}
void wordTo(uintptr_t at, Word& w, uint32_t want) { if (want != w.wrote && poke(at, &want, 4)) w.wrote = want; }
void handlingTick(double now) {
    static double s_next = 0;
    if (!g_h.on && !handlingOn()) return;
    if (now < s_next) return;
    s_next = now + 0.1;
    const Vehicle v = mine();
    if (!handlingOn() || !game::exists(v) || (g_h.on && !(g_h.v == v))) { restoreHandling(); if (!handlingOn() || !game::exists(v)) return; }
    Rig rig;
    uintptr_t part = 0, data = 0;
    int n = 0;
    if (!rigOf(v, &rig) || !peek(rig.w[0].w + 0x1170, &part, 8) || !partGood(part, &data, &n)) return;
    if (g_h.on && (part != g_h.part || data != g_h.data)) {  // new parts gave it a new copy, with our numbers in it: the bases are still right; the old one gets its own back
        const Hand was = g_h;
        restoreHandling();
        g_h = was;
    }
    g_h.on = true; g_h.v = v; g_h.part = part; g_h.data = data; g_h.recs = n;
    const bool paste = g_paste && g_copied.have;
    uint32_t b[kWords];
    bool ok = true;
    for (int i = 0; i < kWords; ++i) b[i] = baseOf(part + 8 + 4 * i, g_h.w[i], &ok);
    if (!ok) return;
    if (paste) memcpy(b, g_copied.w, sizeof b);
    const auto f = [&](uint32_t off) { return asF(b[(off - 8) / 4]); };
    const auto put_ = [&](uint32_t off, float x) { if (std::isfinite(x)) b[(off - 8) / 4] = asU(x); };
    if (g_drift) { put_(0x8, 1.31f); put_(0xC, 1.f / 1.31f); put_(0x108, 0.f); put_(0x100, 0.5245f); }  // measured on the game's own drift build
    if (g_steer != 100 && f(0x8) > 0.01f) { const float l = std::min(std::max(1.3f, f(0x8)), f(0x8) * g_steer / 100.f); put_(0x8, l); put_(0xC, 1.f / l); }
    if (g_brakes != 100) put_(0xB4, f(0xB4) * g_brakes / 100.f);
    if (g_hand != 100) put_(0xCC, f(0xCC) * g_hand / 100.f);
    if (g_bias && f(0xB8) >= 0.f && f(0xB8) <= 1.f) put_(0xB8, std::clamp(f(0xB8) + g_bias / 100.f, 0.05f, 0.95f));  // the front's share (MazeSpeedworks, licenses/ported/tune.txt)
    if (g_spin) { const float d = g_spin / 100.f; put_(0x108, std::max(f(0x108), 0.5f) * (1.f + 4.f * d)); put_(0x10C, f(0x10C) / (1.f + 3.f * d)); }
    for (int i = 0; i < kWords; ++i) wordTo(part + 8 + 4 * i, g_h.w[i], b[i]);
    int axle[2] = {0, 0};  // which wheels look at each record: 1 front, 2 rear
    for (int i = 0; i < rig.n; ++i) { uintptr_t rec = 0; if (peek(rig.w[i].w + 0x1178, &rec, 8)) for (int r = 0; r < n; ++r) if (rec == data + 0x34u * r) axle[r] |= rig.w[i].rear ? 2 : 1; }
    for (int r = 0; r < n; ++r) {
        uint32_t c[kRec];
        for (int i = 0; i < kRec; ++i) c[i] = baseOf(data + 0x34 * r + 8 + 4 * i, g_h.r[r][i], &ok);
        if (!ok) return;
        if (paste) memcpy(c, g_copied.r[std::min(r, g_copied.recs - 1)], sizeof c);
        if (g_drift) { c[7] = asU(1.15f); c[8] = asU(1.30f); c[9] = asU(1.05f); c[10] = asU(1.23f); }
        const float front = g_grip[0] / 100.f, rear = g_grip[1] / 100.f, k = axle[r] == 2 ? rear : front, s = g_slide / 100.f;
        if (axle[r] == 3) {
            *rearPeak() = std::clamp(asF(c[7]) * rear, 0.f, 10.f);
            rearLook(v, data, front != rear);
        }
        if (k != 1.f || s != 1.f) { c[7] = asU(asF(c[7]) * k); c[8] = asU(asF(c[8]) * k * s); c[9] = asU(asF(c[9]) * k); c[10] = asU(asF(c[10]) * k * s); }
        for (int i = 0; i < kRec; ++i) wordTo(data + 0x34 * r + 8 + 4 * i, g_h.r[r][i], c[i]);
    }
}
std::string nameOf(const Vehicle& v) { const std::string n = models::vehicleName(game::modelOf(v)); return n.empty() ? std::string("car") : n; }
void copyHandling() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a car first");
    g_paste = false;
    if (g_h.on) restoreHandling();
    Rig rig;
    uintptr_t part = 0, data = 0;
    Copied c;
    if (!rigOf(v, &rig) || !peek(rig.w[0].w + 0x1170, &part, 8) || !partGood(part, &data, &c.recs) || !peek(part + 8, c.w, sizeof c.w)) return util::notify("This one's handling can't be read");
    for (int r = 0; r < c.recs; ++r) if (!peek(data + 0x34 * r + 8, c.r[r], sizeof c.r[r])) return util::notify("This one's handling can't be read");
    c.have = true;
    c.name = nameOf(v);
    g_copied = c;
    util::notify("Copied from %s. Get in another car and switch on Use Copied Handling", c.name.c_str());
}
void stockHandling() { g_brakes = g_hand = g_steer = g_grip[0] = g_grip[1] = g_slide = 100; g_spin = g_bias = 0; g_drift = g_paste = false; }

// ======== brake lights, alarms ========
bool g_brakeLights = false, g_noAlarm = false;
Vehicle g_lit;
void lightsTick(double now) {
    if (g_brakeLights || g_lit.valid()) {
        const Vehicle v = g_brakeLights ? mine() : Vehicle{};
        const bool on = game::exists(v) && yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, v)) && ENTITY::GET_ENTITY_SPEED(v) < 0.5f;
        if (g_lit.valid() && (!on || !(g_lit == v))) { if (game::exists(g_lit)) vh::invoke<void>(0x50DA6AD7E0691AF6ull, g_lit, FALSE); g_lit = Vehicle{}; }
        if (on) { vh::invoke<void>(0x50DA6AD7E0691AF6ull, v, TRUE); g_lit = v; }  // every frame: the game forgets it
    }
    static double s_next = 0;
    if (!g_noAlarm || now < s_next) return;
    s_next = now + 0.25;
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(game::me(), FALSE);
    if (game::exists(v) && yes(VEHICLE::IS_VEHICLE_ALARM_ACTIVATED(v))) VEHICLE::SET_VEHICLE_ALARM(v, FALSE);
}

// ======== no flight limits ========
bool g_noLimit = false, g_limitsOff = false, g_ceilWasSet = false;
uintptr_t g_ceil = 0;
float g_ceilWas = 0;
constexpr float kNoCeiling = 100000.f;
bool limitsKnown() {
    const uint8_t load[] = {0x4C, 0x8B, 0x35, 0x27, 0x79, 0x97, 0x06}, test[] = {0x41, 0xF6, 0x86, 0x52, 0x04, 0x00, 0x00, 0x02}, a[] = {0x48, 0x85, 0xC9}, b[] = {0x0A, 0x80, 0x79, 0x30, 0x02, 0x0F, 0x84, 0x11, 0x00, 0x00, 0x00},
                  top[] = {0xC5, 0xFA, 0x10, 0x15, 0xFF, 0xC8, 0xDE, 0x05}, bounds[] = {0x48, 0x85, 0xF6, 0x74, 0x2E, 0x48, 0x83, 0xC6, 0x08}, after[] = {0x48, 0x89, 0xF1};
    uint8_t je = 0;
    uint16_t take = 0;
    float air[6] = {}, high = 0;
    return sig(0xB84932, load) && sig(0xB84B38, test) && sig(0x18F650, a) && sig(0x18F654, b) && sig(0x37523D, top) && sig(0x5BB055D, bounds) && sig(0x5BB0568, after) && peek(base() + 0x18F653, &je, 1) && (je == 0x74 || je == 0xEB) &&
           peek(base() + 0x5BB0566, &take, 2) && (take == 0xCF89 || take == 0xFF31) && peek(base() + 0x651C2A0, air, 24) && air[0] == 0 && air[1] == 800.f && air[2] == 2000.f && air[3] == 1.f && air[4] == 1.f && (air[5] == 0 || air[5] == 1.f) &&
           peek(base() + 0x6161B44, &high, 4) && (high == 5400.f || high == kNoCeiling);
}
template <class T> void patch(uintptr_t rva, T want) {
    void* at = reinterpret_cast<void*>(base() + rva);
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(at, sizeof(T), PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(at, &want, sizeof(T));
    VirtualProtect(at, sizeof(T), old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, sizeof(T));
}
void limits(bool off) {
    if (off == g_limitsOff) return;
    if (!limitsKnown()) { if (off) { g_noLimit = false; util::notify("No Flight Limits doesn't work on this version of the game"); } return; }
    patch<uint8_t>(0x18F653, off ? 0xEB : 0x74);
    patch<float>(0x651C2B4, off ? 1.f : 0.f);
    patch<float>(0x6161B44, off ? kNoCeiling : 5400.f);
    patch<uint16_t>(0x5BB0566, off ? 0xFF31 : 0xCF89);
    uint8_t f = 0;
    if (!off && g_ceil && peek(g_ceil + 0x452, &f, 1)) { f = uint8_t(g_ceilWasSet ? f | 2 : f & ~2); setF(g_ceil + 0x45C, g_ceilWas); poke(g_ceil + 0x452, &f, 1); }
    g_ceil = 0;
    g_limitsOff = off;
}
void limitsTick(double now) {
    if (g_noLimit != g_limitsOff) limits(g_noLimit);
    static double s_next = 0;
    if (!g_limitsOff || now < s_next) return;
    s_next = now + 0.5;
    uintptr_t at = 0;
    uint8_t f = 0;
    float v = 0;
    if (!peek(base() + 0x74FC260, &at, 8) || !at || !peek(at + 0x452, &f, 1) || !peek(at + 0x45C, &v, 4)) return;
    if (at != g_ceil) { const bool ours = v == kNoCeiling; g_ceil = at; g_ceilWasSet = !ours && (f & 2); g_ceilWas = ours ? 0.f : v; }
    if (v != kNoCeiling) setF(at + 0x45C, kNoCeiling);
    if (!(f & 2)) { f |= 2; poke(at + 0x452, &f, 1); }
}

// ======== copy a car ========
bool g_aimCopy = false, g_aiming = false;
Vehicle g_target;
void aimRay(Vector3* from, Vector3* to) {
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), d = game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    *from = v3(cam.x + d.x * 1.5f, cam.y + d.y * 1.5f, cam.z + d.z * 1.5f);
    *to = v3(cam.x + d.x * 150.f, cam.y + d.y * 150.f, cam.z + d.z * 150.f);
}
Vehicle lookedAt() {  // the vehicle in the middle of the screen, or the one a person there sits in
    Vector3 from, to;
    aimRay(&from, &to);
    const Vehicle own = game::vehicle();
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, game::exists(own) ? Entity(own) : Entity(game::me()), 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF)) {
        Entity e;
        e.a = ent[0]; e.b = ent[1];
        if (game::exists(e) && yes(ENTITY::IS_ENTITY_A_PED(e))) e = PED::GET_VEHICLE_PED_IS_USING(e, FALSE);
        if (game::exists(e) && yes(ENTITY::IS_ENTITY_A_VEHICLE(e))) return e;
    }
    Vehicle best;  // a thin ray misses easily: the nearest one within a metre and a half of it, on this side of what the ray hit
    float most = 150.f;
    if (hit[0] & 0xFF) { Vector3 at; memcpy(&at, end, sizeof at); most = std::max(3.f, game::dist(at, from) + 2.f); }
    for (const Vehicle& v : game::nearbyVehicles(120.f, 48)) {
        if (v == own || !game::exists(v)) continue;
        Vector3 d = sub(to, from);
        unit(d);
        const Vector3 p = sub(game::coords(v), from);
        const float along = dot(p, d), off = std::sqrt(std::max(0.f, dot(p, p) - along * along));
        if (along > 2.f && along < most && off < 1.5f) most = along, best = v;
    }
    return game::exists(best) ? best : own;  // nothing there and you sit in one: yours
}
void copyCar(const Vehicle& v) {
    if (!game::exists(v)) return util::notify("No car in the middle of the screen: nothing copied");
    const std::vector<uint32_t> parts = vpresets::items(v), whole = [&] { uint32_t b[700]; const int n = ::getVehicleParts(v, b, 700); return n > 0 ? std::vector<uint32_t>(b, b + std::min(n, 700)) : std::vector<uint32_t>(); }();  // whole: every part the car is built of, not only what a shop put on
    vpresets::Setup s;
    s.name = nameOf(v);
    s.preset = vehicles::presetOf(v);
    if (!s.preset) s.presets = vpresets::possible(v), s.items = parts;  // of the kit it is on, the one that fits best
    // An ordinary spawned car: it is never put in My Garage or a real garage.
    vehicles::spawnWith(game::modelOf(v), s.name, vpresets::encode(s), [whole](const Vehicle& c) {
        for (int f = 0; f < 8; ++f) WAIT(0);
        for (int t = 0; t < 2 && !whole.empty() && game::exists(c); ++t) { vshop::nocatExactly(c, whole); for (int f = 0; f < 4; ++f) WAIT(0); }  // twice: a part put on late can push another one off
    });
}
void boxAround(const Vehicle& v) {
    Vector3 lo, hi;
    vehicles::bodyBounds(v, lo, hi);
    float x[8], y[8];
    for (int i = 0; i < 8; ++i) if (!game::worldToScreen(game::offset(v, i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z), &x[i], &y[i])) return;
    for (int i = 0; i < 8; ++i) for (int b = 1; b < 8; b <<= 1) if (!(i & b)) line(x[i], y[i], x[i | b], y[i | b], 0.002f, ui::accent());
}
void copyTick() {
    if (!g_aimCopy) { g_aiming = false; return; }
    const bool pad = g_in.held(kLB) && !(nocat::modes::padChords() & kLeft);  // a race or the zombies have LB and Left: then only K aims
    if (pad) pads::block(VH_BLOCK_PAD_NAV);  // the D-pad is ours while LB is held
    const bool held = !ui::isOpen() && !ui::textInputActive() && !busy() && ((pad && g_in.held(kLB | kLeft)) || ui::keyDown('K'));
    if (held) {
        g_aiming = true;
        g_target = lookedAt();
        if (ui::hidden()) return;
        line(0.494f, 0.5f, 0.506f, 0.5f, 0.002f, 0xFFFFFFFFu);
        line(0.5f, 0.49f, 0.5f, 0.51f, 0.002f, 0xFFFFFFFFu);
        if (game::exists(g_target)) { boxAround(g_target); ui::text(nameOf(g_target), 0.5f, 0.54f, 0.022f, 0xFFFFFFFFu, 1); }
    } else if (g_aiming) {
        g_aiming = false;
        if (!ui::isOpen()) copyCar(g_target);
    }
}

// ======== route arrows: the game's own race chevrons, laid on the road along your route, and a big one over the next turn ========
// An arrow is made once and then lies where it is; the route is looked at 15 times a second, and at most four arrows are made in one tick.
bool g_arrows = false, g_arrowPulse = true, g_arrowMission = true, g_arrowTurn = true, g_arrowBrake = false;
int g_arrowColour = 7, g_arrowMissionColour = 9, g_arrowGap = 5, g_arrowReach = 200;
const char* const kArrowNames[] = {"Route Line", "White", "Yellow", "Orange", "Red", "Pink", "Purple", "Blue", "Green", "Race Pink"};
namespace arrows {
struct Point { float x = 0, y = 0, z = 0; };
constexpr uintptr_t kGps = 0x7BC7E88, kGpsManager = 0x7457D40, kSlots = 0x30, kCount = 0x10, kPoints = 0xA0, kSlotSize = 0x2FB90, kKind = 0x2F990;
constexpr uintptr_t kIcons = 0x914B7E0, kIconFree = 0x914B3D0, kIconsInUse = 0x914B5D8, kCreate = 0x39F9760, kNumber = 0x39F9E60, kState = 0x39F4780, kRemove = 0x39F4620, kFade = 0x39FA040, kTurnCount = 0x84, kTurnList = 0x88, kKinds = 0x914B398, kKindCount = 0x914B3A0;
constexpr int kIconSlots = 128, kIconSpare = 32, kMost = 67, kLineMost = 384, kFull = 8, kNameSpots = 12, kKickSpots = 2;
constexpr uint32_t kRace = 0xC7928B7E, kOurs = 0x6538C6CC, kShown = 0xB68B7FF0, kPulse = 0x622421C8, kKickGame = 0x3E800000;
struct Sig { uint32_t rva; uint8_t b[7]; };
constexpr Sig kSigs[] = {{0x39F9786, {0x48, 0x8D, 0x0D, 0x63, 0x70, 0x76, 0x05}}, {0x39F9E78, {0x48, 0x8D, 0x0D, 0x71, 0x69, 0x76, 0x05}}, {0x39F4792, {0x48, 0x8D, 0x0D, 0x57, 0xC0, 0x76, 0x05}}, {0x39F4630, {0x48, 0x8D, 0x0D, 0xB9, 0xC1, 0x76, 0x05}}, {0x39FA04D, {0x48, 0x8D, 0x0D, 0x9C, 0x67, 0x76, 0x05}}};
struct Desc { uint32_t kind, pad[3]; float x[4], y[4], z[4], at[4]; };
static_assert(sizeof(Desc) == 0x50, "what the game's create reads");
struct States { uint32_t room, count; const uint32_t* names; uint8_t flag; };
constexpr uint32_t kColours[][3] = {{0x2799C363, 0xEC43F4EE, 0x9F9CF4D7}, {0x067FA8F3, 0x067FA8F3, 0x067FA8F3}, {0x95D04BEA, 0xD41CAB1D, 0xD41CAB1D}, {0x598C0DF7, 0x18343FD7, 0x18343FD7}, {0x780B9EBB, 0xD85DC4C1, 0xD85DC4C1},
                                    {0xD19F3DF6, 0x06F77286, 0x06F77286}, {0x50EEBE42, 0x0CDCE4D3, 0x0CDCE4D3}, {0x2601BEE4, 0x618870FF, 0x618870FF}, {0xFD7C0139, 0x1D1F793F, 0x1D1F793F}, {0x291B1928, 0x561646E4, 0x7B587834}};
constexpr uint8_t kPlaces[kNameSpots] = {1, 0, 1, 0, 0, 2, 1, 0, 0, 0, 1, 0};
constexpr float kSize = 2.f, kHalfThick = 0.043f, kFirst = 8.f, kGone = 3.f, kFadeOver = 8.f, kOffLine = 0.75f, kSmooth = 5.f;
struct Arrow { int slot = -1, marker = 0, tone = 0, side = 0; float at[3] = {}; Point anchor, pos; float dx = 0, dy = 0, ahead = 0; bool grounded = false; uint8_t phase = 0, shown = 0; };
struct Want { Point anchor, pos; float dx, dy, ahead; };
struct GpsTurn { uint32_t point, points, kind, side; };  // the game's own directions. kind: 0 straight on, 3 keep, 7 there; side: 1 right, 2 left
struct Turn { Point at; float s; int side; bool keep; };  // side: 1 left, -1 right
constexpr int kTurnsMost = 64, kBrakeMost = 57, kProfileMost = 800;  // kBrakeMost: arrows with braking colours at a time
constexpr float kSignReach = 150.f, kSignSize = 5.f, kSignHigh = 5.f, kSameTurn = 20.f;
Arrow g_a[kMost], g_sign;  // g_sign: the big one over the next turn
Want g_w[kMost];
int g_wn = 0, g_wi = 0, g_n = 0, g_colour = -2, g_strength = 0, g_goal = 0, g_serial = 0, g_reground = 0, g_out = 0, g_follow = 0, g_gapWas = 0, g_reachWas = 0;
Point g_line[kLineMost], g_carAt, g_stillAt;
float g_lineAt[kLineMost];
Turn g_turns[kTurnsMost];
int g_turnN = 0, g_speedN = 0;
float g_speed[kProfileMost];  // how fast the road ahead can be driven, a value for each metre of g_line
Ped g_who{};
bool g_lineWhole = false, g_brakeWas = false;
bool g_dead = false, g_live = false, g_driving = false, g_route = false;
uint32_t *g_names[kNameSpots] = {}, *g_kicks[kKickSpots] = {}, g_namesWas[kNameSpots] = {};
uint64_t g_looked = 0, g_stateRead = 0, g_layoutAt = 0, g_stillSince = 0, g_pulseStep = 0, g_regroundAt = 0, g_ownHeld = 0, g_missionHeld = 0;
int reach() { return std::min(g_arrowReach, (g_arrowBrake ? kBrakeMost : kMost - 3) * g_arrowGap); }
uint8_t* routeSlot(int slot) {
    uint8_t* m = *reinterpret_cast<uint8_t**>(base() + kGps);
    if (m != reinterpret_cast<uint8_t*>(base() + kGpsManager)) return nullptr;
    uint8_t* first = *reinterpret_cast<uint8_t**>(m + kSlots);
    return first ? first + slot * kSlotSize : nullptr;
}
bool holds(int slot) {  // that slot has a route now
    const uint8_t* m = *reinterpret_cast<uint8_t**>(base() + kGps);
    return m == reinterpret_cast<uint8_t*>(base() + kGpsManager) && (m[0xC] & (1 << slot)) && yes(vh::invoke<BOOL>(0xA62271C0366ECBA9ull, slot));
}
// The turns of the line just read, from the game's own directions.
void findTurns(const GpsTurn* list, uint32_t count) {
    g_turnN = 0;
    if (!list || count > uint32_t(kTurnsMost)) return;
    for (uint32_t i = 0; i < count; ++i) {
        const GpsTurn t = list[i];
        if (t.point >= uint32_t(g_n) || t.kind == 0 || t.kind >= 7 || (t.side != 1 && t.side != 2)) continue;
        const Turn turn{g_line[t.point], g_lineAt[t.point], t.side == 2 ? 1 : -1, t.kind == 3};
        if (g_turnN && g_turns[g_turnN - 1].side == turn.side && turn.s - g_turns[g_turnN - 1].s < kSameTurn) continue;  // a U-turn is given as two
        g_turns[g_turnN++] = turn;
    }
}
bool readLine(float far_) {
    g_n = g_turnN = 0;
    const uint8_t* slot = routeSlot(g_follow);
    if (!slot) return false;
    const int32_t count = *reinterpret_cast<const int32_t*>(slot + kCount);
    if (count < 2 || count > 2559) return false;
    const float* p = reinterpret_cast<const float*>(slot + kPoints);
    for (int i = 0; i < count && i < kLineMost; ++i) {
        const Point q{p[i * 4], p[i * 4 + 1], p[i * 4 + 2]};
        if (!(std::fabs(q.x) < 1e5f && std::fabs(q.y) < 1e5f && std::fabs(q.z) < 1e4f)) return false;  // the game is writing it
        g_line[i] = q;
        g_lineAt[i] = i ? g_lineAt[i - 1] + std::sqrt((q.x - g_line[i - 1].x) * (q.x - g_line[i - 1].x) + (q.y - g_line[i - 1].y) * (q.y - g_line[i - 1].y) + (q.z - g_line[i - 1].z) * (q.z - g_line[i - 1].z)) : 0.f;
        g_n = i + 1;
        if (g_lineAt[i] > far_) break;
    }
    g_lineWhole = g_n == count;
    findTurns(*reinterpret_cast<const GpsTurn* const*>(slot + kTurnList), *reinterpret_cast<const uint32_t*>(slot + kTurnCount));
    return g_n >= 2;
}
Point pointAt(float s) {
    float* end = g_lineAt + g_n;
    const int i = int(std::upper_bound(g_lineAt + 1, end - 1, s) - g_lineAt) - 1;
    const float len = g_lineAt[i + 1] - g_lineAt[i], t = len > 0.001f ? std::clamp((s - g_lineAt[i]) / len, 0.f, 1.f) : 0.f;
    const Point a = g_line[i], b = g_line[i + 1];
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
float along(Point q, float least, float most, float& off) {  // how far along the line the place nearest q is, on q's level
    float best = 1e18f, at = least;
    int i = std::max(0, int(std::lower_bound(g_lineAt + 1, g_lineAt + g_n, least) - g_lineAt) - 1);
    for (; i + 1 < g_n && g_lineAt[i] <= most; ++i) {
        const Point a = g_line[i], b = g_line[i + 1];
        const float ex = b.x - a.x, ey = b.y - a.y, l2 = ex * ex + ey * ey, t = l2 > 1e-6f ? std::clamp(((q.x - a.x) * ex + (q.y - a.y) * ey) / l2, 0.f, 1.f) : 0.f;
        const float px = a.x + ex * t - q.x, py = a.y + ey * t - q.y, d2 = px * px + py * py;
        if (d2 < best && std::fabs(a.z + (b.z - a.z) * t - q.z) < 4.f) best = d2, at = g_lineAt[i] + (g_lineAt[i + 1] - g_lineAt[i]) * t;
    }
    off = std::sqrt(best);
    return at;
}
uint8_t* icon(int slot) { return reinterpret_cast<uint8_t*>(base() + kIcons + slot * 0x150); }
bool ours(const Arrow& a) {  // the game empties its icons at a new session and gives the slots to its own: those must not be touched
    if (a.slot < 0 || a.slot >= kIconSlots || !*reinterpret_cast<void**>(icon(a.slot))) return false;
    const float* h = reinterpret_cast<const float*>(icon(a.slot) + 0x120);
    return std::fabs(h[0] - a.at[0]) < 0.01f && std::fabs(h[1] - a.at[1]) < 0.01f && std::fabs(h[2] - a.at[2]) < 0.01f;
}
// Braking colours: every chevron of the game's icons has the colour of its kind, so these are the game's race markers instead, one colour each. A marker
// can't be changed, only taken away and put there again.
constexpr uint64_t kMarkerPut = 0x3EE3A8EDB00C611Aull, kMarkerTake = 0xAD5DE3C4D6CD6A2Cull;
constexpr float kMarkerSize = 2.4f, kMarkerThick = 0.05f, kMarkerSolid = 0.95f;
bool markersKnown() { return game::nativeOk(kMarkerPut) && game::nativeOk(kMarkerTake); }
int putMarker(const Vector3& at, const Vector3& tip, const Vector3& up, uint32_t tone, float solid) {
    alignas(16) static const uint64_t s_desc[4] = {0, 0, 0x5BEAAD65474B79D6ull, 0};
    alignas(16) uint8_t room[0x80] = {};
    uint8_t* s = room + 8;  // its vectors, at 18, 38 and 48, lie on 16
    const auto vec = [&](int off, float x, float y, float z, float w) { const float v[4] = {x, y, z, w}; memcpy(s + off, v, 16); };
    const uint64_t desc = reinterpret_cast<uint64_t>(&s_desc);
    const uint32_t type = 0x0C5B4035;
    const Vector3 a = cross(tip, up);  // the model's own axes: x is a, -y is up, z is the tip
    const float sx = std::clamp(-up.z, -1.f, 1.f), rx = std::asin(sx);
    const bool flat = std::fabs(sx) > 0.9999f;
    memcpy(s, &desc, 8);
    memcpy(s + 0x08, &type, 4);
    vec(0x18, at.x, at.y, at.z, 0);
    memcpy(s + 0x28, &tone, 4);
    vec(0x38, rx, flat ? 0.f : std::atan2(-a.z, tip.z), flat ? std::atan2(a.y, a.x) : std::atan2(up.x, -up.y), 0);
    vec(0x48, kMarkerSize, kMarkerSize * kMarkerThick, kMarkerSize, kMarkerSize);
    memcpy(s + 0x58, &solid, 4);
    return vh::invoke<int>(kMarkerPut, reinterpret_cast<Any>(s));
}
void take(Arrow& a) {
    if (a.slot < 0) return;
    if (a.marker) { vh::invoke<void>(kMarkerTake, a.marker); a.marker = 0; }
    else if (ours(a)) reinterpret_cast<void (*)(int, uint8_t, uint32_t, uint8_t)>(base() + kRemove)(a.slot, 0, 0, 1);
    a.slot = -1;
    --g_out;
}
void clear() { for (Arrow& a : g_a) take(a); take(g_sign); g_wn = g_wi = 0; }
bool ground(Point p, float dx, float dy, float& z, float& up, float& side) {
    alignas(16) float found[4] = {}, n[8] = {};
    if (!yes(MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(v3(p.x, p.y, p.z + 2.f), reinterpret_cast<Any>(found), reinterpret_cast<Any>(n))) || !std::isfinite(found[0]) || std::fabs(found[0] - p.z) > 3.f) return false;
    z = found[0];
    const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (std::isfinite(len) && std::fabs(len - 1.f) <= 0.05f && n[2] >= 0.5f) up = -(n[0] * dx + n[1] * dy) / n[2], side = -(n[0] * dy - n[1] * dx) / n[2];
    return true;
}
int nearStep(const Arrow& a) {  // they fade as the car reaches them
    const float share = (a.ahead - kGone) / kFadeOver;
    return share >= 1.f ? kFull : share <= 0.f ? 0 : int(std::ceil(share * kFull));
}
bool layMarker(Arrow& a) {  // or again: in another colour, or fainter
    static const uint32_t s_tones[3] = {util::joaat("COLOR_RED"), util::joaat("COLOR_ORANGE"), util::joaat("COLOR_GREEN")};
    float z = a.pos.z + 0.2f, up = 0, side = 0;
    a.grounded = ground(a.pos, a.dx, a.dy, z, up, side);
    up = std::clamp(up, -0.466f, 0.466f);
    const float c = 1.f / std::sqrt(1.f + up * up);
    const Vector3 tip = v3(a.dx * c, a.dy * c, up * c), over = v3(-a.dx * up * c, -a.dy * up * c, c);
    if (a.marker) { vh::invoke<void>(kMarkerTake, a.marker); a.marker = 0; }
    else ++g_out;
    a.shown = uint8_t((nearStep(a) + 1) / 2 * 2);  // in four steps: each is a new marker
    a.slot = kIconSlots;  // none of the icons
    // The model lies .013 m ahead of its place and .002 m over it.
    a.marker = putMarker(v3(a.pos.x - tip.x * 0.013f + over.x * 0.078f, a.pos.y - tip.y * 0.013f + over.y * 0.078f, z - tip.z * 0.013f + over.z * 0.078f), tip, over, s_tones[std::clamp(a.tone, 0, 2)], kMarkerSolid * float(a.shown) / kFull);
    if (a.marker) return true;
    if (static bool s_said = false; !s_said) s_said = true, util::log("drive: the game made no race marker at %.1f, %.1f, %.1f", a.pos.x, a.pos.y, z);
    a.slot = -1;
    --g_out;
    return false;
}
bool room() { return *reinterpret_cast<uint32_t*>(base() + kIconFree) < uint32_t(kIconSlots) && *reinterpret_cast<uint32_t*>(base() + kIconsInUse) < uint32_t(kIconSlots - kIconSpare); }  // the game's own races and markers keep theirs
bool make(Arrow& a, const Desc& d, float size);
bool lay(Arrow& a) {
    if (g_arrowBrake) return layMarker(a);
    if (!room()) return false;
    float z = a.pos.z + 0.2f, up = 0, side = 0;
    a.grounded = ground(a.pos, a.dx, a.dy, z, up, side);
    up = std::clamp(up, -0.466f, 0.466f);  // steeper than any road: a kerb's or a barrier's face
    side = std::clamp(side, -0.213f, 0.213f);
    const float c = 1.f / std::sqrt(1.f + up * up), l = 1.f / std::sqrt(1.f + up * up + side * side);
    alignas(16) Desc d{};
    d.kind = kOurs;
    d.x[0] = a.dx * c; d.x[1] = a.dy * c; d.x[2] = up * c;
    d.y[0] = (-a.dx * up - a.dy * side) * l; d.y[1] = (a.dx * side - a.dy * up) * l; d.y[2] = l;
    d.z[0] = d.x[1] * d.y[2] - d.x[2] * d.y[1]; d.z[1] = d.x[2] * d.y[0] - d.x[0] * d.y[2]; d.z[2] = d.x[0] * d.y[1] - d.x[1] * d.y[0];
    d.at[0] = d.at[3] = a.pos.x; d.at[1] = a.pos.y; d.at[2] = z + 0.03f + kHalfThick * kSize / l;
    return make(a, d, kSize);
}
bool make(Arrow& a, const Desc& d, float size) {
    const int slot = reinterpret_cast<int (*)(const Desc*)>(base() + kCreate)(&d);
    if (slot < 0 || slot >= kIconSlots) return false;
    const uint32_t state = kShown;
    const States list{1, 1, &state, 0};
    reinterpret_cast<void (*)(int, const States*)>(base() + kState)(slot, &list);
    reinterpret_cast<void (*)(int, float, int)>(base() + kNumber)(slot, size, 0);
    a.slot = slot;
    a.at[0] = d.at[0]; a.at[1] = d.at[1]; a.at[2] = d.at[2];
    a.shown = kFull;
    ++g_out;
    return true;
}
// The big one over the next turn: upright, facing the way the route comes in, pointing to the turn's side, or half up to it for a keep left or right.
bool laySign(const Turn& t) {
    const Point b = pointAt(t.s - 15.f);
    const float dx = t.at.x - b.x, dy = t.at.y - b.y, len = std::hypot(dx, dy);
    if (len < 1.f || !room()) return false;
    const float side = float(t.side) * (t.keep ? 0.70710678f : 1.f) / len;
    float z = t.at.z, up = 0, across = 0;
    ground(t.at, 1.f, 0.f, z, up, across);  // no road loaded there yet: the route's own height
    alignas(16) Desc d{};
    d.kind = kOurs;
    d.x[0] = -dy * side; d.x[1] = dx * side; d.x[2] = t.keep ? 0.70710678f : 0.f;
    d.y[0] = -dx / len; d.y[1] = -dy / len;
    d.z[0] = d.x[1] * d.y[2] - d.x[2] * d.y[1]; d.z[1] = d.x[2] * d.y[0] - d.x[0] * d.y[2]; d.z[2] = d.x[0] * d.y[1] - d.x[1] * d.y[0];
    d.at[0] = d.at[3] = t.at.x; d.at[1] = t.at.y; d.at[2] = z + kSignHigh;
    g_sign.anchor = t.at;
    g_sign.side = t.side;
    return make(g_sign, d, kSignSize);
}
bool sameTurn(const Turn& t) { return t.side == g_sign.side && std::hypot(t.at.x - g_sign.anchor.x, t.at.y - g_sign.anchor.y) < 10.f; }
void signOver(float here) {
    const Turn* next = nullptr;
    for (int i = 0; i < g_turnN && !next; ++i) if (g_turns[i].s - here >= kGone) next = &g_turns[i];
    if (g_sign.slot >= 0) {
        if (!g_arrowTurn || !next || !sameTurn(*next)) take(g_sign);
        else { g_sign.ahead = next->s - here; return; }
    }
    if (!g_arrowTurn || !next || next->s - here < kFirst || next->s - here > kSignReach) return;
    g_sign.ahead = next->s - here;
    laySign(*next);
}

// How fast the road ahead can be driven, from its bends: braking before them and speeding up after.
constexpr float kTop = 38.9f, kGrip = 0.85f * kG, kBraking = 0.75f * kG, kPull = 0.35f * kG;
void profile() {
    g_speedN = 0;
    const float len = g_lineAt[g_n - 1];
    const int n = std::min(int(len) + 1, kProfileMost);
    if (g_n < 3 || n < 5) return;
    static float s_was[kProfileMost];
    const auto heading = [](float s, float* x, float* y) {
        const Point a = pointAt(s - 1.5f), b = pointAt(s + 1.5f);
        const float dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy);
        if (l < 0.01f) return false;
        *x = dx / l; *y = dy / l;
        return true;
    };
    for (int i = 0; i < n; ++i) {
        float radius = 1e9f;
        for (const float look : {2.f, 4.5f}) {  // the tighter of two looks: a short corner isn't averaged away
            const float a = std::max(float(i) - look, 0.f), b = std::min(float(i) + look, len);
            float ax, ay, bx, by;
            if (b - a < 1.5f || !heading(a, &ax, &ay) || !heading(b, &bx, &by)) continue;
            const float turn = std::fabs(std::atan2(ax * by - ay * bx, std::clamp(ax * bx + ay * by, -1.f, 1.f)));
            if (turn > 0.005f) radius = std::min(radius, std::clamp((b - a) / turn, 3.f, 4000.f));
        }
        g_speed[i] = radius < 1e8f ? std::clamp(std::sqrt(kGrip * radius), 4.f, kTop) : kTop;
    }
    for (int pass = 0; pass < 2; ++pass) {  // the colours don't flicker from one metre to the next
        memcpy(s_was, g_speed, size_t(n) * sizeof(float));
        for (int i = 1; i + 1 < n; ++i) g_speed[i] = (s_was[i - 1] + s_was[i] * 2.f + s_was[i + 1]) * 0.25f;
    }
    if (g_lineWhole) g_speed[n - 1] = std::min(g_speed[n - 1], kTop * 0.55f);  // slower to the end of the route
    for (int i = n - 2; i >= 0; --i) g_speed[i] = std::min(g_speed[i], std::sqrt(g_speed[i + 1] * g_speed[i + 1] + 2.f * kBraking));
    for (int i = 1; i < n; ++i) {
        const float part = std::clamp(g_speed[i - 1] / kTop, 0.f, 1.f);
        g_speed[i] = std::min(g_speed[i], std::sqrt(g_speed[i - 1] * g_speed[i - 1] + 2.f * kPull * (0.55f + 0.45f * (1.f - part * part))));
    }
    g_speedN = n;
}
int toneAt(float s) {  // 0 red: brake; 1 orange: ease off; 2 green: speed up
    if (g_speedN < 3) return 2;
    const int i = std::clamp(int(std::lround(s)), 0, g_speedN - 1), a = std::max(i - 2, 0), b = std::min(i + 2, g_speedN - 1);
    const float gain = (g_speed[b] * g_speed[b] - g_speed[a] * g_speed[a]) / (2.f * float(b - a)), part = g_speed[i] / kTop;
    if (gain < -0.28f * kBraking) return 0;
    if (gain > 0.28f * kPull || part >= 0.88f) return 2;
    return part < 0.60f ? 0 : 1;
}
bool spots(uint32_t kind, uint32_t** names, uint32_t** kicks) {
    uint8_t* table = *reinterpret_cast<uint8_t**>(base() + kKinds);
    const uint16_t kinds = *reinterpret_cast<uint16_t*>(base() + kKindCount);
    uint8_t* def = nullptr;
    for (int i = 0; table && kinds <= 64 && i < kinds && !def; ++i) if (*reinterpret_cast<uint32_t*>(table + i * 0x10) == kind) def = *reinterpret_cast<uint8_t**>(table + i * 0x10 + 8);
    if (!def || *reinterpret_cast<uint32_t*>(def + 0xC) != 1) return false;
    uint8_t** parts = *reinterpret_cast<uint8_t***>(def + 0x10);
    uint8_t* part = parts ? *parts : nullptr;
    uint8_t* states = part ? *reinterpret_cast<uint8_t**>(part + 0x48) : nullptr;
    const uint16_t count = part ? *reinterpret_cast<uint16_t*>(part + 0x50) : 0;
    if (!states || count > 16) return false;
    int n = 0, k = 0;
    for (int s = 0; s < count; ++s) {
        uint8_t* tracks = *reinterpret_cast<uint8_t**>(states + s * 0x10 + 8);
        if (!tracks) return false;
        for (const int t : {0, 5, 6}) {
            const uint32_t keys = *reinterpret_cast<uint32_t*>(tracks + t * 0x10 + 4);
            uint8_t* key = *reinterpret_cast<uint8_t**>(tracks + t * 0x10 + 8);
            if (keys > 8 || (keys && !key)) return false;
            for (uint32_t i = 0; i < keys; ++i, key += 0x18) {
                if (t ? n + 2 > kNameSpots : k + 1 > kKickSpots) return false;
                if (t) { names[n++] = reinterpret_cast<uint32_t*>(key + 0x10); names[n++] = reinterpret_cast<uint32_t*>(key + 0x14); }
                else kicks[k++] = reinterpret_cast<uint32_t*>(key + 0x10);
            }
        }
    }
    return n == kNameSpots && k == kKickSpots;
}
void colour(int to) {  // our chevron kind in this colour, -1: as the game made it
    if (g_colour == -2) {
        uint32_t *rn[kNameSpots], *rk[kKickSpots];
        bool good = spots(kOurs, g_names, g_kicks) && spots(kRace, rn, rk);
        for (int i = 0; good && i < kNameSpots; ++i) good = std::find(rn, rn + kNameSpots, g_names[i]) == rn + kNameSpots;
        for (int i = 0; good && i < kKickSpots; ++i) good = (*g_kicks[i] == kKickGame || *g_kicks[i] == 0) && g_kicks[i] != rk[0] && g_kicks[i] != rk[1];
        if (!good) { g_names[0] = nullptr; util::log("drive: the arrows' colours aren't as expected: they stay pink"); }
        else for (int i = 0; i < kNameSpots; ++i) g_namesWas[i] = *g_names[i];
    }
    g_colour = to;
    if (!g_names[0]) return;
    for (int i = 0; i < kNameSpots; ++i) *g_names[i] = to < 0 ? g_namesWas[i] : kColours[to][kPlaces[i]];
    for (uint32_t* k : g_kicks) *k = to < 0 ? kKickGame : 0;
}
void layout(Point car) {
    const float gap = float(g_arrowGap), far_ = float(reach());
    if (!readLine(std::max(far_, kSignReach) + 120.f)) return;
    float off = 0, from = -1.f, nearest_ = 1e9f;
    int again = 0;
    const float here = along(car, 0.f, 80.f, off);
    if (g_follow == 1 && off > 50.f) { clear(); return; }  // a mission's route that far off is not one to follow yet
    signOver(here);
    if (g_arrowBrake) profile();
    for (Arrow& a : g_a) {
        if (a.slot < 0) continue;
        const float s = along(a.anchor, here + a.ahead - 30.f, here + a.ahead + 10.f, off);
        a.ahead = s - here;
        if (off > kOffLine || a.ahead < kGone || a.ahead > far_ + gap * 0.5f) take(a);
        else if (a.ahead < nearest_) nearest_ = a.ahead, from = s;
        if (a.slot >= 0 && a.marker) if (const int tone = toneAt(s); tone != a.tone && again < 4) { a.tone = tone; ++again; layMarker(a); }
    }
    const float first = here + kFirst, last = std::min(here + far_, g_lineAt[g_n - 1]);
    float s = from < 0.f ? first : from - std::floor((from - first) / gap) * gap;
    g_wn = g_wi = 0;
    for (; s <= last && g_wn < kMost; s += gap) {
        bool taken = false;
        for (const Arrow& a : g_a) taken = taken || (a.slot >= 0 && std::fabs(here + a.ahead - s) < gap * 0.5f);
        if (taken) continue;
        const Point b = pointAt(s - kSmooth), on = pointAt(s), e = pointAt(s + kSmooth);
        const float dx = e.x - b.x, dy = e.y - b.y, len = std::hypot(dx, dy);
        if (len < 0.01f) continue;
        g_w[g_wn++] = {on, {(b.x + 2.f * on.x + e.x) / 4.f, (b.y + 2.f * on.y + e.y) / 4.f, (b.z + 2.f * on.z + e.z) / 4.f}, dx / len, dy / len, s - here};
    }
    if (const uint64_t now = GetTickCount64(); now - g_regroundAt >= 250) {  // laid where the road hadn't loaded yet: again once it has
        g_regroundAt = now;
        for (int tried = 0, i = 0; i < kMost && tried < 2; ++i) {
            Arrow& a = g_a[g_reground = (g_reground + 1) % kMost];
            if (a.slot < 0 || a.grounded) continue;
            ++tried;
            float z = 0, up = 0, side = 0;
            if (!ground(a.pos, a.dx, a.dy, z, up, side)) continue;
            take(a);
            lay(a);
        }
    }
}
void look(uint64_t now) {
    if (now - g_stateRead >= 250) {
        g_stateRead = now;
        g_driving = game::driverSeat();
        if (const Ped me = game::me(); !(me == g_who)) { g_who = me; clear(); }  // a load, or the other character
        const bool own = holds(0);
        bool mission = g_arrowMission && holds(1);
        if (mission) { const uint8_t* s = routeSlot(1); mission = s && s[kKind] != 3; }  // a race has chevrons of its own
        if (own) g_ownHeld = now;
        if (mission) g_missionHeld = now;
        const int slot = own || !g_arrowMission ? 0 : g_follow == 1 ? 1 : mission && (!g_ownHeld || now - g_ownHeld >= 2000) ? 1 : 0;
        if (slot != g_follow) { clear(); g_strength = 0; g_layoutAt = 0; g_follow = slot; }
        g_route = slot ? mission || now - g_missionHeld < 750 : own || (g_ownHeld && now - g_ownHeld < 750);  // the game empties a slot for a moment when it plans anew
    }
    if (!g_driving || !g_route) { g_goal = 0; return; }
    const Vector3 at = game::coords(game::me());
    if (!(std::fabs(at.x) < 1e5f && std::fabs(at.y) < 1e5f)) return;
    const Point car{at.x, at.y, at.z};
    if (std::hypot(car.x - g_stillAt.x, car.y - g_stillAt.y) > 1.f) g_stillAt = car, g_stillSince = now;
    g_goal = now - g_stillSince < 10000 ? kFull : 0;  // stood still: they fade out
    if (!g_goal || (std::hypot(car.x - g_carAt.x, car.y - g_carAt.y) < 0.5f && now - g_layoutAt < 500)) return;
    g_carAt = car;
    g_layoutAt = now;
    layout(car);
}
void step(bool on) {
    const uint64_t now = GetTickCount64();
    if (!on) { if (g_live) { clear(); colour(-1); g_live = false; } return; }
    if (!g_live) {
        for (const Sig& s : kSigs) if (memcmp(reinterpret_cast<void*>(base() + s.rva), s.b, 7)) { g_dead = true; util::log("drive: the game's icon code isn't the one the arrows were written for"); return; }
        g_live = true;
    }
    if (g_arrowBrake && !markersKnown()) { g_arrowBrake = false; util::log("drive: this game has no race markers for the braking colors"); }
    if (g_gapWas != g_arrowGap || g_reachWas != reach() || g_brakeWas != g_arrowBrake) { clear(); g_gapWas = g_arrowGap; g_reachWas = reach(); g_brakeWas = g_arrowBrake; g_layoutAt = 0; }
    if (now - g_looked >= 66) { g_looked = now; look(now); }
    if (const int want = std::clamp(g_follow == 1 ? g_arrowMissionColour : g_arrowColour, 0, 9); g_colour != want) colour(want);
    float off = 0;
    if (g_goal && g_n >= 2)
        for (int laid = 0; laid < 4 && g_wi < g_wn; ++g_wi, ++laid) {
            Arrow* a = std::find_if(g_a, g_a + kMost, [](const Arrow& r) { return r.slot < 0; });
            if (a == g_a + kMost) break;
            const Want& w = g_w[g_wi];
            a->anchor = w.anchor; a->pos = w.pos; a->dx = w.dx; a->dy = w.dy; a->ahead = w.ahead;
            a->phase = uint8_t(g_serial++ % 10);
            if (g_arrowBrake) a->tone = toneAt(along(w.anchor, 0.f, g_lineAt[g_n - 1], off));
            if (!lay(*a)) { g_wn = 0; break; }
        }
    if (const uint64_t s = now / 100; s != g_pulseStep) {  // the race's wave: each a tenth of a second after the one before it
        g_pulseStep = s;
        const uint32_t state = kPulse;
        const States list{1, 1, &state, 0};
        for (const Arrow& a : g_a)
            if (g_arrowPulse && a.slot >= 0 && a.shown && a.phase == s % 10 && ours(a)) {
                reinterpret_cast<void (*)(int, const States*)>(base() + kState)(a.slot, &list);
                reinterpret_cast<void (*)(int, float, int)>(base() + kNumber)(a.slot, kSize, 0);
            }
    }
    if (g_strength != g_goal) g_strength += g_goal > g_strength ? 1 : -1;
    const auto fade = [](Arrow& a) {
        if (a.slot < 0) return;
        if (a.marker) { if ((nearStep(a) + 1) / 2 * 2 != a.shown) layMarker(a); return; }
        const int want = std::min(nearStep(a), g_strength);
        if (want == a.shown) return;
        if (ours(a)) reinterpret_cast<void (*)(int, float)>(base() + kFade)(a.slot, float(want) / kFull);
        a.shown = uint8_t(want);
    };
    for (Arrow& a : g_a) fade(a);
    fade(g_sign);
    if (!g_strength && !g_goal && g_out) clear();
}
void tick(bool on) {
    if (g_dead || !base() || (!on && !g_live)) return;
    NC_TRY { step(on); } NC_EXCEPT(0) { g_dead = true; }  // a fault ends them until the game restarts, whatever lies there stays
    if (!g_dead) return;
    for (Arrow& a : g_a) if (a.marker) { vh::invoke<void>(kMarkerTake, a.marker); a.marker = 0; a.slot = -1; }
    util::log("drive: the route arrows ended for this session");
}
}  // namespace arrows

// ======== minimap zoom ========
int g_zoomFoot = 100, g_zoomCar = 100;
uintptr_t g_zoomAt = 0;
float g_zoomWas = 0, g_zoomPut = 0;
int g_zoomNow = 100;
void zoomTo(int percent) {
    uintptr_t m = 0, at = 0;
    float now = 0;
    if (!base() || !peek(base() + 0x74FC260, &m, 8) || !m || !peek(m + 0x498, &at, 8) || !getF(at, &now)) { g_zoomAt = 0; return; }
    if (g_zoomAt && (g_zoomAt != at || percent != g_zoomNow)) {
        float there = 0;
        if (getF(g_zoomAt, &there) && there == g_zoomPut) setF(g_zoomAt, g_zoomWas);  // else the game wrote it since
        if (g_zoomAt == at) getF(at, &now);
        g_zoomAt = 0;
    }
    if (!g_zoomAt && percent != 100 && now > 0.01f && now < 1000.f) { g_zoomWas = now; g_zoomPut = now * percent / 100.f; if (setF(at, g_zoomPut)) g_zoomAt = at; }
    g_zoomNow = percent;
}
void zoomTick(double now) {
    static double s_next = 0;
    if ((g_zoomFoot == 100 && g_zoomCar == 100 && !g_zoomAt) || now < s_next) return;
    s_next = now + 0.2;
    zoomTo(game::exists(game::vehicle()) ? g_zoomCar : g_zoomFoot);
}

// ======== realistic crashes ========
bool g_crash = false, g_crashParts = true, g_crashWheels = true, g_engineDies = true;
bool g_crashDeadly = false, g_crashStops = false;  // people in other cars die, a very hard hit stops the engine
float g_crashMine = 2.f, g_crashOthers = 2.f;
struct Hurt {
    Vehicle v;
    float own = 1.f, applied = -1.f, target = -1.f, pending = 0, gasp = -1.f;
    bool skip = false, partsDone = false, wheelsDone = false;
    int seen = 0;
    // the speed of the hit that may be coming, m/s: against another car both speeds count, against a wall only the part that goes into it
    bool mine = false, close = false, hasV = false, sent = false;  // sent: impactTick set the body since the last visit
    float peak = 0, hold = 0, rest = 0;
    Vector3 vel;
};
std::vector<Hurt> g_hurt;
int g_hurtPoll = 0;
constexpr uint64_t kDeform = 0x900563B76B45FEF7ull, kPartHarm = 0xAE3C5DD8D5A27CA5ull;
bool scaleOf(const Vehicle& v, float* out) {
    static const bool ok = [] {
        const uint8_t a[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x33, 0x81, 0xE1}, b[] = {0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x49};
        return sig(0x4DB7A10, a) && sig(0x5E8B790, b);
    }();
    vmods::Info in;
    if (!ok || !vmods::inspect(Entity(v), &in) || !in.ecs) return false;
    const uint32_t id = in.ecs;
    NC_TRY {
        const uintptr_t o = reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + 0x4DB7A10)(id);
        if (!o) return false;
        *out = *reinterpret_cast<const float*>(o + 0x284);
        return std::isfinite(*out) && *out > 0.f && *out <= 100.f;
    } NC_EXCEPT(0) { return false; }
    return false;
}
void harmEngine(const Vehicle& v, float amount, bool add) { vh::invoke<void>(kPartHarm, v, 0xC647B0E0u, amount, TRUE, add ? TRUE : FALSE, Entity{}, 0); }
void engineWear(Hurt& c, float dt) {
    if (!g_engineDies) { c.target = -1.f; c.pending = 0; return; }
    const float health = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(c.v);
    if (!std::isfinite(health) || health > 1.5f) return;  // it runs 0 to 1
    if (health >= 0.7f || health <= 0.f) { c.target = -1.f; c.pending = 0; c.gasp = -1.f; return; }  // fine, repaired or dead
    if (c.target < 0.f) c.target = health;
    else if (health < c.target - 0.02f) c.target = health, c.pending = 0;  // hit again: on from there
    const bool runs = yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, c.v));
    if (runs) {
        const float next = std::max(0.f, c.target - 0.7f / (7.f * 60.f) * (0.2f + 0.2f * ENTITY::GET_ENTITY_SPEED(c.v) / 27.8f) * dt);
        c.pending += c.target - next;
        c.target = next;
    }
    if (c.target <= 0.f) {
        if (const float add = std::min(c.pending, health - 0.01f); add > 0.f) harmEngine(c.v, add, true);
        c.pending = 0;
        if (c.gasp < 0.f) c.gasp = 15.f;
        if (runs) c.gasp -= dt;
        if (c.gasp <= 0.f) harmEngine(c.v, 1.f, false);
    } else if (c.pending >= 0.005f) {
        if (const float add = std::min(c.pending, health - 0.01f); add > 0.f) harmEngine(c.v, add, true);
        c.pending = 0;
    }
}
void ownBody(const Hurt& c) { if (!c.skip && c.applied >= 0.f && game::exists(c.v)) vh::invoke<void>(kDeform, c.v, c.own); }
void hurtOff() {
    for (const Hurt& c : g_hurt) ownBody(c);
    g_hurt.clear();
}
// How much more a body gives at this speed, straight lines between the points: a parking bump is the game's own, a motorway crash isn't.
float crumpleAt(float speed) {
    static constexpr float kCurve[][2] = {{0, 1}, {50, 3}, {100, 10}, {150, 13}, {200, 15}, {250, 20}};  // km/h, times
    const float kmh = speed * 3.6f;
    if (!(kmh > 0.f)) return 1.f;
    for (size_t i = 1; i < std::size(kCurve); ++i)
        if (kmh <= kCurve[i][0]) return kCurve[i - 1][1] + (kCurve[i][1] - kCurve[i - 1][1]) * (kmh - kCurve[i - 1][0]) / (kCurve[i][0] - kCurve[i - 1][0]);
    return 20.f;
}
// The body's stiffness for that many times the dents (worked back from measured drops: 2.5 times at 0.3, 3.8 at 0.1). The row: 1 the game's own, 2 this curve.
float bodyFor(const Hurt& c, bool own) {
    const float row = std::clamp(own ? g_crashMine : g_crashOthers, 0.1f, 20.f), mult = row < 1.f ? row : std::min(20.f, 1.f + (crumpleAt(c.peak) - 1.f) * (row - 1.f));
    if (mult <= 1.f) return c.own / std::pow(mult, 1.35f);
    const float dents = 1.f + 4.f * (mult - 1.f) / 19.f;
    const float ln = dents <= 2.5f ? -1.204f * (dents - 1.f) / 1.5f : dents <= 3.8f ? -1.204f - 1.099f * (dents - 2.5f) / 1.3f : -2.303f - 1.741f * (dents - 3.8f) / 1.2f;
    return c.own * std::exp(ln);
}
void visit(const Vehicle& v, bool own) {
    auto it = std::find_if(g_hurt.begin(), g_hurt.end(), [&](const Hurt& h) { return h.v == v; });
    if (it == g_hurt.end()) {
        if (g_hurt.size() >= 256) return;
        g_hurt.push_back(Hurt{});
        it = g_hurt.end() - 1;
        it->v = v;
        it->skip = !own && yes(ENTITY::IS_ENTITY_A_MISSION_ENTITY(v)) && !game::spawnedByKerosene(v);
    }
    Hurt& c = *it;
    c.seen = g_hurtPoll;
    c.mine = own;
    if (own) c.skip = false;
    if (c.skip) return;
    float cur = 1.f;
    const bool known = scaleOf(v, &cur);
    if (c.applied < 0.f || (known && !c.sent && std::fabs(cur - c.applied) > 1e-4f)) c.own = known ? cur : 1.f;  // never a value of ours that is only now arriving
    c.sent = false;
    const float want = bodyFor(c, own);
    if (c.applied < 0.f || std::fabs(want - c.applied) > 1e-4f || (known && std::fabs(cur - want) > 1e-4f)) { vh::invoke<void>(kDeform, v, want); c.applied = want; }
    if (g_crashParts && !c.partsDone) { vh::invoke<void>(0x017A5FD5D6677F0Cull, v, 1); c.partsDone = true; }
    if (g_crashWheels && !c.wheelsDone) { VEHICLE::SET_VEHICLE_WHEELS_CAN_BREAK(v, TRUE); vh::invoke<void>(0x62DC67671EB57C32ull, v, TRUE); c.wheelsDone = true; }
    if (g_engineDies || c.target >= 0.f) engineWear(c, 0.5f);
}
// How fast you go INTO what is ahead (grazing a wall at 200 is no 200 crash): three short rays along your way. 0: the way is clear, -1: can't tell.
float speedInto(const Vehicle& car, const Vector3& p, const Vector3& v) {
    const float speed = std::sqrt(dot(v, v)), level = std::hypot(v.x, v.y);
    if (level < 1.f) return -1.f;
    const float reach = speed * 0.6f + 3.f;
    float best = 0.f;
    for (int side = -1; side <= 1; ++side) {
        const Vector3 a = v3(p.x - v.y / level * 0.9f * side, p.y + v.x / level * 0.9f * side, p.z);
        const int id = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, v3(a.x + v.x / speed * reach, a.y + v.y / speed * reach, a.z + v.z / speed * reach), 1 | 16, car, 7);  // the map and objects
        alignas(16) uint64_t hit[2] = {}, at[2] = {}, nrm[2] = {}, ent[2] = {};
        if (!id || vh::invoke<uint32_t>(0xAEF704E212175383ull, id, hit, at, nrm, ent, FALSE) != 2) return -1.f;
        if (!(hit[0] & 0xFF)) continue;
        float n[3] = {};
        memcpy(n, nrm, sizeof n);
        const float into = std::fabs(v.x * n[0] + v.y * n[1] + v.z * n[2]);
        if (std::isfinite(into)) best = std::max(best, std::min(into, speed));
    }
    return best;
}
bool story(const Ped& p) {  // never dies in a crash: you, Jason, Lucia, bodyguards and whoever a mission needs
    return yes(PED::IS_PED_A_PLAYER(p)) || game::leadOf(p) >= 0 || game::leadOfModel(game::modelOf(p)) >= 0 || bodyguards::isBodyguard(p) || yes(ENTITY::IS_ENTITY_A_MISSION_ENTITY(p));
}
bool indestructible() {
    static const bool* s_on = nullptr;
    if (!s_on) for (int m = 0, n = ui::menuCount(); m < n && !s_on; ++m) if (ui::get(m).title == "Protection & Repair") for (const ui::Item& i : ui::get(m).items) if (i.label == "Indestructible") s_on = i.b;
    return s_on && *s_on;
}
// Thirty times a second for the 20 closest cars: is one on its way into another, and how fast?
void impactTick(const Vector3& me, float dt) {
    struct Near { Hurt* c; Vector3 p, v; };
    static std::vector<Near> near_;
    near_.clear();
    for (Hurt& c : g_hurt) {
        Vector3 p;
        if (c.seen == g_hurtPoll && (c.close || c.mine) && game::exists(c.v) && (p = game::coords(c.v), game::dist(p, me) <= 100.f)) near_.push_back({&c, p, velocity(c.v)});
        else c.peak = c.hold = 0, c.hasV = false;
    }
    for (Near& a : near_) {
        Hurt& c = *a.c;
        float rel = -1.f;
        for (const Near& b : near_) {
            if (&a == &b) continue;
            const Vector3 d = sub(b.p, a.p), w = sub(b.v, a.v);
            const float far2 = dot(d, d), w2 = dot(w, w);
            if (far2 > 25.f * 25.f || w2 < 1.f) continue;
            const float t = -dot(d, w) / w2;  // until they are closest
            if (t <= 0.f || (t > 0.8f && far2 > 7.f * 7.f)) continue;
            const Vector3 miss = v3(d.x + w.x * t, d.y + w.y * t, d.z + w.z * t);
            if (dot(miss, miss) <= 3.5f * 3.5f) rel = std::max(rel, std::sqrt(w2));
        }
        float alone = std::sqrt(dot(a.v, a.v));
        if (rel < 0.f && c.mine && alone > 60.f / 3.6f) {
            const float into = speedInto(c.v, a.p, a.v);
            if (into > 0.f) rel = into;
            else if (into == 0.f) alone = 0.f;
        }
        if (rel >= 0.f) {
            if (c.hold <= 0.f || rel > c.peak) c.peak = rel;
            c.hold = 0.7f;  // kept while they hit
        } else if (c.hold > 0.f) c.hold -= dt;
        else c.peak = std::max(alone, c.peak - 40.f * dt);
        const Vector3 jump = sub(a.v, c.vel);
        const bool hit = c.hasV && dot(jump, jump) > 4.f * 4.f && !(c.mine && (teleport::busy() || dot(a.v, a.v) > dot(c.vel, c.vel)));  // brakes never do that. Your own car getting faster is a boost, no crash
        c.vel = a.v; c.hasV = true;
        if (c.skip) continue;
        const float want = bodyFor(c, c.mine);
        if (c.applied < 0.f || std::fabs(want - c.applied) > c.applied * 0.05f) { vh::invoke<void>(kDeform, c.v, want); c.applied = want; c.sent = true; }
        if (c.rest > 0.f) c.rest -= dt;
        else if (hit && g_crashDeadly && !c.mine && c.peak > (95.f + float(rand() % 11)) / 3.6f) {
            c.rest = 5.f;
            for (int s = -1; s <= 6; ++s) if (const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(c.v, s); game::exists(p) && !story(p)) ENTITY::SET_ENTITY_HEALTH(p, 0, Entity{}, FALSE, FALSE);
        }
        if (hit && g_crashStops && c.peak > 150.f / 3.6f && !(c.mine && indestructible())) harmEngine(c.v, 1.f, false);
    }
}
void crashTick(double now) {
    static double s_next = 0, s_impact = 0;
    if (!g_crash) { if (!g_hurt.empty()) hurtOff(); return; }
    if (!g_hurt.empty() && now - s_impact >= 0.033) { impactTick(game::coords(game::me()), float(std::clamp(now - s_impact, 0.0, 0.2))); s_impact = now; }
    if (now < s_next) return;
    s_next = now + 0.5;
    ++g_hurtPoll;
    const Vehicle me = game::vehicle();
    if (game::exists(me)) visit(me, true);
    static Entity all[1024];
    const Vector3 at = game::coords(game::me());
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) if (!(all[i] == me) && game::exists(all[i]) && game::dist(game::coords(all[i]), at) < 150.f) visit(all[i], false);
    for (const Hurt& c : g_hurt) if (g_hurtPoll - c.seen > 40) ownBody(c);  // far off for 20 seconds: its own body back
    g_hurt.erase(std::remove_if(g_hurt.begin(), g_hurt.end(), [](const Hurt& h) { return g_hurtPoll - h.seen > 40; }), g_hurt.end());
    std::vector<std::pair<float, Hurt*>> order;
    for (Hurt& c : g_hurt) { c.close = false; if (c.seen == g_hurtPoll) order.push_back({game::dist(game::coords(c.v), at), &c}); }
    const size_t most = std::min<size_t>(20, order.size());
    std::partial_sort(order.begin(), order.begin() + long(most), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < most; ++i) order[i].second->close = true;
}

// ======== drive through cars, crash bomb, bumper cars, stay on the ground, trailers, seats ========
bool g_through = false, g_bomb = false, g_pinball = false, g_stick = false;
Vehicle g_passing;
void crowdTick(double now, float dt) {
    static double s_pass = 0, s_push = 0, s_bomb = 0;
    static float s_speed = 0;
    if (!g_through && g_passing.valid()) { if (game::exists(g_passing)) vh::invoke<void>(0xFB9CDD3093F62E7Cull, g_passing); g_passing = Vehicle{}; }
    if (!g_through && !g_bomb && !g_pinball && !g_stick) return;
    const Vehicle v = mine();
    if (!game::exists(v)) { s_speed = 0; if (g_passing.valid()) { if (game::exists(g_passing)) vh::invoke<void>(0xFB9CDD3093F62E7Cull, g_passing); g_passing = Vehicle{}; } return; }
    const Vector3 at = game::coords(v), vel = velocity(v);
    const float speed = std::hypot(vel.x, vel.y);
    if (g_through && now >= s_pass) {  // the game has room for 20: the nearest go first
        s_pass = now + 0.08;
        if (g_passing.valid() && !(g_passing == v) && game::exists(g_passing)) vh::invoke<void>(0xFB9CDD3093F62E7Cull, g_passing);
        g_passing = v;
        vh::invoke<void>(0xFB9CDD3093F62E7Cull, v);
        std::vector<Vehicle> near_ = game::nearbyVehicles(40.f, 40);
        std::sort(near_.begin(), near_.end(), [&](const Vehicle& a, const Vehicle& b) { return game::dist(game::coords(a), at) < game::dist(game::coords(b), at); });
        int n = 0;
        for (const Vehicle& o : near_) if (!(o == v) && n < 20) { ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(v, o, FALSE); ++n; }
    }
    if (g_bomb && dt > 0.f) {
        if (s_speed - speed > std::max(6.f, 130.f * dt) && now >= s_bomb) {  // that much lost in one frame is a crash, never a brake
            s_bomb = now + 0.5;
            const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
            FIRE::ADD_EXPLOSION(v3(at.x + f.x * 9.f, at.y + f.y * 9.f, at.z), 0, 1.f, TRUE, FALSE, 0.6f);
        }
        s_speed = speed;
    } else s_speed = speed;
    if (g_pinball) tankbike::keep(v, now);
    if (g_pinball && speed > 5.f && now >= s_push) {
        s_push = now + 0.05;
        for (const Vehicle& o : game::nearbyVehicles(7.f, 12)) {
            if (o == v || !game::exists(o) || powershare::theirs(o)) continue;
            Vector3 d = sub(game::coords(o), at);
            d.z = 0;
            if (unit(d)) ENTITY::SET_ENTITY_VELOCITY(o, v3(d.x * 35.f, d.y * 35.f, 35.f / 3.f));
        }
    }
    if (g_stick) { const float h = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(v, FALSE); if (h > 1.5f && h < 4.f) ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(v, 1, v3(0, 0, -25.f * dt), FALSE, FALSE, TRUE, FALSE); }
}
bool hasTrailer(const Vehicle& v) { return game::exists(v) && yes(vh::invoke<BOOL>(0xC427798F0A4DD78Dull, v)); }
void trailerOn() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a car first");
    if (hasTrailer(v)) return util::notify("There is a trailer on it already");
    Vehicle t;
    float best = 30.f;
    const Vector3 at = game::coords(v);
    for (const Vehicle& o : game::nearbyVehicles(30.f, 48)) {
        const models::Model* m = o == v ? nullptr : models::find(models::VEHICLES, game::modelOf(o));
        if (m && m->category.find("Trailer") != std::string::npos && game::dist(game::coords(o), at) < best) best = game::dist(game::coords(o), at), t = o;
    }
    if (!t.valid()) return util::notify("No trailer within 30 m");
    VEHICLE::ATTACH_VEHICLE_TO_TRAILER(v, t, 0.f);
    jobs::post("Attaching the trailer", [v] { for (int i = 0; i < 30; ++i) WAIT(0); util::notify(hasTrailer(v) ? "The trailer is on" : "The trailer doesn't fit on this one"); });
}
void trailerOff() { const Vehicle v = game::vehicle(); if (!hasTrailer(v)) return util::notify("There is no trailer on it"); vh::invoke<void>(0xC2AA01AE86445C34ull, v); }
void nextSeat() {
    const Ped me = game::me();
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a car first");
    const int n = std::clamp(vh::invoke<int>(0x00C5E83C65A878C9ull, game::modelOf(v)), 1, 16), cur = PED::GET_SEAT_PED_IS_USING(me) + 1;
    for (int i = 1; i < n; ++i) { const int s = (cur + i) % n - 1; if (yes(VEHICLE::IS_VEHICLE_SEAT_FREE(v, s))) { PED::SET_PED_INTO_VEHICLE(me, v, s); return; } }
    util::notify("No free seat");
}

// ======== bikes: glide, balance wheelies and stoppies, bunny hop ========
bool g_glide = false, g_wheelies = false, g_hop = false, g_loopOut = true, g_dial = true, g_startHelp = true, g_tricks = false;
int g_hard = 5, g_wheelSteer = 100, g_wheelAngle = 32;
bool g_selfUp = false;  // Balances Itself: the stick back holds the front up, the triggers set the speed
#include "ported_stunts2_bike.inl"
float g_hopHigh = 1.f;
enum Kind { kNoBike, kMotorbike, kBicycle, kQuad };
Kind kindOf(const Vehicle& v) {
    const models::Model* m = models::find(models::VEHICLES, game::modelOf(v));
    if (!m) return kNoBike;
    const std::string n = util::lower(m->name);
    if (n.rfind("blazer", 0) == 0 || n == "verus" || n == "blast") return kQuad;
    if (m->category.find("Motorcycle") == std::string::npos || n == "mobilityscooter" || n == "wheelchair") return kNoBike;
    for (const char* b : {"aphid", "bmx", "cruiser", "crusher", "eboost", "erode", "lombike", "nimbe", "scorcher", "tribike"}) if (n == b) return kBicycle;
    return kMotorbike;
}
constexpr float kLevels[10][2] = {{1.f, .3f}, {.7f, .3f}, {.45f, .3f}, {.35f, .6f}, {.3f, 1.f}, {.2f, 1.2f}, {.1f, 1.5f}, {.05f, 1.8f}, {0, 2.1f}, {0, 2.5f}};  // help, liveliness
struct Wh { bool on = false, stoppie = false, ready = false, self = false; float let = 0; float b = 0, c = 0, upB = 0, upC = 0, t = 0, tm = 0, dist = 0, seed = 0, air = 0, vWas = -1, acc = 0, hold = -1, lean = -9; double since = 0; };
struct Bike {
    Vehicle v;
    Kind kind = kNoBike;
    bool has = false, inAir = false, onAll = true, comingDown = false, repull = false, dead = false;
    Vector3 pos, F, R, U;
    float pitch = 0, roll = 0, wp = 0, wr = 0, wy = 0, speed = 0, vx = 0, vy = 0, vz = 0;
    double airSince = -9, quiet = 0, rest = 0, lastHop = -9, lowAt = -9, ridden = -9, strike = -9;
    // the push that takes the nose to an angle
    bool pc = false, used = false;
    float pcI = 0, pcTarget = 0, pcWas = 0, pcLast = 0, pcBad = 0, pushed = 0;
    Wh wh;
    double liftUntil = 0, loopUntil = 0, downUntil = 0;
    float liftGoal = 0, liftRate = 0, sign = 1;
    selfw::Pull pull;
    selfw::Drive drive;
    int hopLeft = 0, hopFrames = 0;
    float hopEach = 0, hopWant = 0, hopFrom = 0, hopBest = 0;
    double hopAt = 0;
    bool hopFlat = false;
    // steering on the back wheel
    bool steering = false;
    float stWant = 0, stI = 0, stBad = 0;
    double stRest = 0;
    // the glide
    bool gliding = false;
    float hold = 0, strength = 0;
};
Bike g_bike;
std::map<uint64_t, float> g_hopGain;  // how much each model makes of the hop's push, learnt from its hops on flat ground
std::string g_said;
double g_saidUntil = 0;
float g_best[4] = {0, 0, 0, 0};  // wheelie, stoppie, and the ones that balanced themselves
float hardness() { return std::clamp((kLevels[std::clamp(g_hard, 1, 10) - 1][1] - 0.3f) / 2.2f, 0.f, 1.f); }
float balance() { return float(std::clamp(g_wheelAngle, 20, 60) - (g_bike.kind == kQuad ? 2 : 0)) * kRad; }
float spanOf(float mid, bool st) { return st ? std::clamp(mid - 11 * kRad, 8 * kRad, 16 * kRad) : std::clamp(mid - 14 * kRad, 12 * kRad, 25 * kRad); }
bool motion(const Vehicle& v, float dt) {
    Bike& k = g_bike;
    const Vector3 p = game::coords(v);
    Vector3 F = sub(game::offset(v, 0, 1, 0), p), U0 = sub(game::offset(v, 0, 0, 1), p);
    if (!unit(F) || !unit(U0)) return false;
    Vector3 R = cross(F, U0);
    if (!unit(R)) return false;
    const Vector3 U = cross(R, F);
    const float was = k.wp;
    const bool had = k.has;
    k.speed = ENTITY::GET_ENTITY_SPEED(v);
    if (k.has && dt > 0) {
        k.wp = std::asin(std::clamp((dot(F, k.U) - dot(U, k.F)) / 2, -1.f, 1.f)) / dt;
        k.wr = std::asin(std::clamp((dot(U, k.R) - dot(R, k.U)) / 2, -1.f, 1.f)) / dt;
        k.wy = std::asin(std::clamp((dot(R, k.F) - dot(F, k.R)) / 2, -1.f, 1.f)) / dt;
        const float near_ = std::min(1.f, dt * 25);
        k.vx += ((p.x - k.pos.x) / dt - k.vx) * near_; k.vy += ((p.y - k.pos.y) / dt - k.vy) * near_; k.vz += ((p.z - k.pos.z) / dt - k.vz) * near_;
        if (game::dist(p, k.pos) > 6 + 2 * k.speed * dt) k.wp = k.wr = k.wy = k.vx = k.vy = k.vz = 0, k.wh = Wh{}, k.pushed = 0;  // a teleport: nothing to measure from
    } else k.wp = k.wr = k.wy = k.vx = k.vy = k.vz = 0;
    k.pos = p; k.F = F; k.R = R; k.U = U; k.has = true;
    k.pitch = std::asin(std::clamp(F.z, -1.f, 1.f));
    k.roll = std::asin(std::clamp(-R.z, -1.f, 1.f));
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(v));
    k.onAll = yes(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(v));
    if (air && !k.inAir) k.airSince = util::now();
    k.inAir = air;
    // twice in a second a push followed by a jump far beyond any push, with nothing hit: no more pushes until the next bike
    if (had && k.pushed != 0 && std::fabs(k.wp - was) > 25 && !yes(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(v))) {
        if (util::now() - k.strike <= 1.0) k.dead = true, util::log("drive: the wheelie's pushes threw the bike: off until the next one");
        k.strike = util::now();
    }
    k.pushed = 0;
    return true;
}
void pitchPush(float up) {  // equal and opposite, one at each end: it turns about its middle without moving. Where is in the world's axes, the push in the bike's
    Bike& k = g_bike;
    if (k.dead) return;
    up = std::clamp(up, -0.8f, 0.8f);
    if (std::fabs(up) > 1e-4f) {
        const float arm = k.kind == kBicycle ? 0.55f : k.kind == kQuad ? 0.85f : 0.75f;
        const Vector3 at = v3(k.F.x * arm, k.F.y * arm, k.F.z * arm);
        ENTITY::APPLY_FORCE_TO_ENTITY(k.v, 1, v3(0, 0, up), at, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
        ENTITY::APPLY_FORCE_TO_ENTITY(k.v, 1, v3(0, 0, -up), v3(-at.x, -at.y, -at.z), 0, TRUE, TRUE, TRUE, FALSE, TRUE);
    }
    k.pushed += up;
}
void ramp(float goal, float rate, float dt, bool self = false) {  // the nose to an angle at a rate, and held there
    Bike& k = g_bike;
    const selfw::Gains hold = self ? selfw::firm(dt) : selfw::Gains{30.f, 9.f, 55.f};
    if (!k.pc) k.pc = true, k.pcI = 0, k.pcTarget = k.pitch, k.pcWas = 0, k.pcLast = 0, k.pcBad = 0;
    k.used = true;
    k.pcTarget += std::clamp(goal - k.pcTarget, -rate * dt, rate * dt);
    const float lead = (std::fabs(k.pitch) > std::fabs(goal) ? 30.f : 12.f) * kRad;
    k.pcTarget = std::clamp(k.pcTarget, k.pitch - lead, k.pitch + lead);
    const float turning = self && std::fabs(goal - k.pcTarget) > rate * dt * 0.01f ? std::copysign(rate, goal - k.pcTarget) : 0.f;
    const float e = k.pcTarget - k.pitch;
    const bool carried = std::fabs(k.pitch) > std::fabs(k.pcTarget) && std::fabs(e) > 10 * kRad;
    k.pcI = std::clamp(k.pcI + hold.i * (carried ? 0.35f : 1.f) * e * dt, -16.f, 16.f);
    if (k.pcWas * e < 0) k.pcI *= self ? 0.95f : 0.6f;
    k.pcWas = e;
    const float alpha = std::clamp(hold.p * e - hold.d * (k.wp - turning) + k.pcI, -22.f, 22.f);
    if (std::fabs(k.roll) > 30 * kRad || util::now() < k.rest) return;
    const float most = self ? std::clamp(24.f * dt, 0.4f, 0.8f) : 0.4f, u = std::clamp(alpha * dt / 1.5f, -most, most);
    const bool wrong = std::fabs(k.pcLast) > 0.1f && (std::fabs(k.wr) > 1.5f || (e * k.wp < 0 && std::fabs(k.wp) > 1.5f && std::fabs(e) > 10 * kRad));
    k.pcBad = wrong ? k.pcBad + dt : std::max(0.f, k.pcBad - dt * 0.5f);
    if (k.pcBad > 0.2f) { k.rest = util::now() + 3; k.pc = false; return; }  // the pushes aren't holding it: the bike is the game's for three seconds
    k.pcLast = u;
    pitchPush(u);
}
float wobble(float t, float s) { return 0.55f * std::sin(t * 1.7f + s) + 0.3f * std::sin(t * 3.1f + s * 2.3f) + 0.15f * std::sin(t * 5.3f + s * 0.7f); }
float spotOf(const Wh* w, bool st) {  // where on the dial it balances: further up the faster you go
    const float v = g_bike.speed;
    const float by = st ? -0.3f + 0.6f * std::clamp((v - 4.f) / 16.f, 0.f, 1.f) : -0.4f + 0.8f * std::clamp((v - 6.f) / 20.f, 0.f, 1.f) + 0.15f * std::clamp((v - 26.f) / 14.f, 0.f, 1.f);
    if (!w) return by;
    const float wander = (0.03f + 0.09f * hardness()) * (0.6f * std::sin(w->tm * 1.1f + w->seed * 1.9f) + 0.4f * std::sin(w->tm * 2.7f + w->seed * 0.6f));
    return std::clamp(by + 0.02f * std::clamp(w->acc, -4.f, 4.f) * (st ? -1.f : 1.f) + wander, -0.6f, 0.6f);
}
float liftTo(bool st) { return std::clamp(spotOf(nullptr, st) - 0.05f - 0.3f * hardness(), -0.85f, 0.3f); }
void wheelieStart(bool st, double now) {
    Bike& k = g_bike;
    k.wh = Wh{};
    k.wh.on = true; k.wh.stoppie = st; k.wh.since = now; k.wh.seed = float(std::fmod(now, 10.0));
    k.liftUntil = k.downUntil = 0;
    g_saidUntil = 0;
}
enum End { kFell, kLooped, kOver, kInAir };
void wheelieEnd(double now, End how) {
    Bike& k = g_bike;
    const Wh w = k.wh;
    k.wh = Wh{};
    if (!w.on) return;
    const bool lost = w.self && !w.stoppie && (how == kInAir || (how == kFell && w.let == 0));  // a bump, not the rider: up again while the stick is back
    k.comingDown = !lost; k.repull = false; k.pull.again = lost;
    k.sign = w.stoppie ? -1.f : 1.f;
    if (w.t >= 0.8f && how != kOver) {
        if (how == kLooped) g_said = w.stoppie ? "ENDO" : "LOOPED OUT", g_saidUntil = now + 1.6;
        else if (w.dist >= 1.f) {
            float& best = g_best[w.stoppie + 2 * w.self];
            const bool first = w.dist > best;
            if (first) best = w.dist;
            g_said = util::fmt(first ? "%.0f m  NEW BEST" : "%.0f m  best %.0f m", w.dist, best);
            g_saidUntil = now + 2.6;
        }
    }
    if (how == kLooped && g_loopOut) k.loopUntil = now + 0.7, k.quiet = now + 2.2;
    else if (how == kFell || how == kLooped) k.downUntil = now + 0.9;
}
void wheelieTick(double now, float dt, float gasIn, float brake) {
    Bike& k = g_bike;
    const float sy = -g_in.ly, bp = balance(), hard = hardness(), diff = kLevels[std::clamp(g_hard, 1, 10) - 1][1];
    Wh& w = k.wh;
    const auto pace = [&](float goal, float most) { return selfw::rate(goal, k.pc ? k.pcTarget : k.pitch, most); };
    if (!w.on) {
        if (k.inAir || now < k.quiet) { k.liftUntil = 0; return; }
        if (k.onAll || std::fabs(k.pitch) < 3 * kRad) k.comingDown = false;
        if (k.comingDown && sy < 0.15f) k.repull = true;
        if (!k.onAll && k.speed > 1.5f && std::fabs(k.roll) < 40 * kRad) {
            if (k.pitch > 7 * kRad && sy > 0.3f && (!k.comingDown || k.repull)) wheelieStart(false, now);
            else if (k.pitch < -7 * kRad && k.speed > 3 && brake > 0.15f && sy < -0.3f && !k.comingDown) wheelieStart(true, now);
        }
        if (!w.on) {
            if (g_selfUp && k.speed > 2 && k.pull.asked(now, gasIn, brake, sy) && k.pitch < bp - 2 * kRad && (!k.comingDown || k.repull))
                k.liftUntil = now + 0.08, k.liftGoal = bp, k.liftRate = pace(bp, 75 * kRad);
            else if (g_selfUp && k.speed > 5 && brake > 0.7f && sy < -0.5f && !k.comingDown && k.pitch > -(bp * 0.6f - 2 * kRad))
                k.liftUntil = now + 0.08, k.liftGoal = -bp * 0.6f, k.liftRate = pace(-bp * 0.6f, 65 * kRad);
            else if (k.speed > 2 && g_startHelp && !g_selfUp) {
                const float up = bp + liftTo(false) * spanOf(bp, false), mid = bp * 0.6f, back = mid + liftTo(true) * spanOf(mid, true);
                if (gasIn > 0.8f && sy > 0.5f && k.speed < 30 && k.pitch < up - 2 * kRad && (!k.comingDown || k.repull)) k.liftUntil = now + 0.08, k.liftGoal = up, k.liftRate = 75 * kRad * (1 - 0.35f * hard) * (0.6f + 0.4f * sy);
                else if (brake > 0.7f && sy < -0.5f && k.speed > 5 && !k.comingDown && k.pitch > -(back - 2 * kRad)) k.liftUntil = now + 0.08, k.liftGoal = -back, k.liftRate = 65 * kRad * (1 - 0.35f * hard) * (0.6f - 0.4f * sy);
            }
            if (now < k.liftUntil && std::fabs(k.liftGoal - k.pitch) >= 1.5f * kRad) ramp(k.liftGoal, k.liftRate, dt, g_selfUp);
            return;
        }
    }
    const bool st = w.stoppie;
    const float sign = st ? -1.f : 1.f, mid = st ? bp * 0.6f : bp, span = spanOf(mid, st), from = mid + liftTo(st) * span, a = k.pitch * sign;
    if (k.inAir) { w.air += dt; if (w.air > 0.25f) wheelieEnd(now, kInAir); return; }
    w.air = 0;
    if ((k.onAll && a < 4.2f * kRad) || k.speed < (st ? 1.2f : 0.8f)) return wheelieEnd(now, kFell);
    if (std::fabs(k.roll) > 45 * kRad) return wheelieEnd(now, kOver);
    w.t += dt;
    w.dist += k.speed * dt;
    if (g_selfUp) {  // no needle: up for as long as the stick is held, whatever the triggers do. Its middle may be passed for a moment
        const float back = st ? -sy : sy;
        w.self = w.ready = true;
        w.let = back > 0 ? 0.f : w.let + dt;
        if (back < -0.3f || w.let > 0.12f || (st && brake < 0.1f)) { w.let = 1; return wheelieEnd(now, kFell); }
        return ramp(sign * mid, pace(sign * mid, (st ? 65 : 75) * kRad), dt, true);
    }
    if (w.self) return wheelieEnd(now, kFell);  // switched to balancing it yourself in the middle of one
    if (!w.ready) {
        if (a >= from - 3 * kRad || w.t > 0.6f) {
            w.ready = true;
            w.b = std::clamp((a - mid) / span, -0.85f, 0.3f);
            w.c = std::clamp(spotOf(&w, st), w.b - 0.15f, w.b + 0.15f);
        } else {
            if (st ? brake > 0.3f : gasIn > 0.3f) ramp(sign * from, 60 * kRad, dt);
            w.upB = std::clamp((a - mid) / span, -1.f, 1.f);
            w.upC = std::clamp(spotOf(nullptr, st), w.upB - 0.15f, w.upB + 0.15f);
            return;
        }
    }
    w.tm += dt;
    const float ease = std::clamp(w.tm / (1 - 0.5f * hard), 0.25f, 1.f);
    if (w.vWas >= 0 && dt > 0) w.acc += ((k.speed - w.vWas) / dt - w.acc) * std::min(1.f, dt / 0.33f);
    w.vWas = k.speed;
    w.c += std::clamp(spotOf(&w, st) - w.c, -0.35f * ease * dt, 0.35f * ease * dt);
    const float off = w.b - w.c, inst = (0.5f + 0.1f * (1 + 0.5f * hard) * std::min(w.tm, 14.f)) * (0.5f + 0.5f * diff) * ease * (1 + 2.5f * hard * off * off);
    const float stop = std::max(brake, g_in.held(kA) ? 0.7f : 0.f), gas = st ? stop : gasIn, lean = st ? -sy : sy, slow = st ? gasIn : stop;
    // the throttle that holds the needle still: at first about what keeps the bike's speed, then what you have been giving
    float hold = w.hold >= 0 ? w.hold : st ? 0.5f : 0.46f + 0.26f * std::clamp((k.speed - 8.f) / 7.f, 0.f, 1.f);
    const float down = st ? 1.f : 1.44f, given = gas + 0.35f * std::max(lean, 0.f) / std::max(2.f, down / hold);
    if (w.tm > 1.f) hold += (std::clamp(given, 0.3f, 0.95f) - hold) * std::min(1.f, dt);
    w.hold = hold;
    if (w.lean < -5) w.lean = lean;
    w.lean += (lean - w.lean) * std::min(1.f, dt / 0.4f);
    const float weight = (lean >= 0 ? 0.35f : 1.6f) * lean + 0.75f * (lean - w.lean), braking = (0.9f + 2.f * std::clamp(off, 0.f, 1.f)) * std::pow(std::clamp(slow, 0.f, 1.f), 1.4f);
    const float full = std::max(2.f * (1 - hold), 0.85f), shut = std::max(2.f * hold, down), push = gas > hold ? full * (gas - hold) / (1 - hold) : -shut * (hold - gas) / hold;
    float help = kLevels[std::clamp(g_hard, 1, 10) - 1][0];
    if (gas <= 0.15f && lean <= 0.2f) help = 0;
    const float heard = ease * (1 - 0.5f * help);
    float run = inst * (1 - help) * off;
    if (off < 0) run = std::max(run, -(0.5f + 0.25f * hard) * heard * full);
    w.b += (run - 3.f * help * off + 0.28f * diff * ease * (1 - help) * wobble(w.t, w.seed) + heard * (push + weight - braking)) * dt;
    if (w.b >= 1) return wheelieEnd(now, kLooped);
    if (w.b <= -1) return wheelieEnd(now, kFell);
    ramp(sign * (mid + w.b * span), 120 * kRad, dt);
}
// With the front up a bike has next to nothing to steer with. While a wheelie is on the stick turns the nose (two opposite pushes across its ends, never
// against the game's own turning) and a push square to the way it goes brings that round to the nose, so it neither gains nor loses speed.
void steerTick(double now, float dt) {
    Bike& k = g_bike;
    const float flat = std::hypot(k.F.x, k.F.y), v = std::hypot(k.vx, k.vy);
    if (!k.wh.on || k.wh.stoppie || g_wheelSteer <= 0 || k.dead || now < k.stRest || now < k.rest) { k.steering = false; return; }
    if (k.inAir || flat < 0.2f || v < 1.5f) return;
    if (!k.steering) k.steering = true, k.stWant = k.stI = k.stBad = 0;
    float in = g_in.lx;
    if (!g_in.pad && !ui::isOpen()) in = PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_MOVE_LR"));
    if (!std::isfinite(in)) in = 0;
    const float x = std::copysign(std::pow(std::clamp((std::fabs(in) - 0.12f) / 0.88f, 0.f, 1.f), 1.3f), in);
    const bool held = x != 0.f;
    const float most = std::min(6.5f * std::min(g_wheelSteer, 200) / 100.f / std::max(v, 3.f), 60 * kRad);  // so much to the side at any speed: tight when slow
    k.stWant += (x * most * std::min(1.f, k.wh.t / 0.3f) - k.stWant) * std::min(1.f, dt / (!held ? 0.25f : g_in.pad ? 0.12f : 0.25f));
    if (!held && std::fabs(k.stWant) < 1 * kRad) { k.steering = false; return; }
    const float dir = (held ? x : k.stWant) > 0 ? 1.f : -1.f, turning = -k.wy / flat;                          // to the right
    const float slip = std::asin(std::clamp((k.F.x * k.vy - k.F.y * k.vx) / (flat * v), -1.f, 1.f));            // the nose, right of the way it goes
    float e = k.stWant - turning;
    if (held && e * dir < 0) e = 0;  // the game turns it more than that by itself
    k.stI = held ? std::clamp(k.stI + 12.f * e * dt, -5.f, 5.f) : 0.f;
    if (k.stI * dir < 0) k.stI = 0;
    if (e == 0) k.stI *= std::max(0.f, 1 - 4 * dt);
    float alpha = std::clamp(7.f * e + k.stI, -9.f, 9.f);
    const auto fade = [](float a, float low, float high) { return std::clamp((high - a) / (high - low), 0.f, 1.f); };
    if (alpha * dir > 0) alpha *= fade(k.roll * dir, (k.kind == kQuad ? 10 : 20) * kRad, (k.kind == kQuad ? 20 : 32) * kRad) * fade(slip * dir, 12 * kRad, 24 * kRad);  // no spin, no fall
    const float u = std::clamp(alpha * flat * dt / 3.f, -0.15f, 0.15f);
    k.stBad = u * dir > 0.005f && turning * dir < -0.35f ? k.stBad + dt : std::max(0.f, k.stBad - dt);
    if (k.stBad > 0.5f) { k.steering = false; k.stRest = now + 3; return; }  // it turns the other way: the bike is the game's for three seconds
    if (std::fabs(u) > 1e-4f) {
        const float arm = k.kind == kBicycle ? 0.55f : k.kind == kQuad ? 0.85f : 0.75f;
        const Vector3 at = v3(k.F.x * arm, k.F.y * arm, k.F.z * arm);
        ENTITY::APPLY_FORCE_TO_ENTITY(k.v, 1, v3(u, 0, 0), at, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
        ENTITY::APPLY_FORCE_TO_ENTITY(k.v, 1, v3(-u, 0, 0), v3(-at.x, -at.y, -at.z), 0, TRUE, TRUE, TRUE, FALSE, TRUE);
    }
    if (slip * dir > 0 && k.stWant * dir > 0) {
        const float side = dir * std::min(3.f * std::fabs(std::sin(slip)), std::fabs(k.stWant)) * v * dt;
        ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(k.v, 1, v3(side * k.vy / v, -side * k.vx / v, 0), FALSE, FALSE, TRUE, FALSE);
    }
}
void selfSpeed(float dt, float gas, float brake) {  // the triggers in a wheelie that balances itself
    Bike& k = g_bike;
    const float v = std::hypot(k.vx, k.vy);
    if (!k.wh.on || !k.wh.self || k.wh.stoppie || k.inAir || k.dead || (k.kind != kBicycle && !yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, k.v)))) { k.drive.live = false; return; }  // its engine is off
    const float dv = k.drive.step(dt, v, k.kind == kBicycle ? 18.f : k.kind == kQuad ? 45.f : 60.f, gas, brake);
    if (std::fabs(dv) > 1e-4f) ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(k.v, 1, v3(dv * k.vx / v, dv * k.vy / v, 0), FALSE, FALSE, TRUE, FALSE);
}
bool afterWheelie(double now, float dt) {  // true: it is looping out
    Bike& k = g_bike;
    const float a = k.pitch * k.sign;
    if (k.loopUntil > 0) {
        const float mid = balance() * (k.sign < 0 ? 0.6f : 1.f), past = std::max(mid + spanOf(mid, k.sign < 0) + 9 * kRad, k.sign > 0 ? 76 * kRad : 0.f);
        if (now >= k.loopUntil || k.inAir || a > past) k.loopUntil = 0, k.quiet = now + 1.5;
        else ramp(k.sign * 85 * kRad, 90 * kRad, dt);
        return true;
    }
    if (k.downUntil > 0 && !k.wh.on) {
        if (now >= k.downUntil || k.onAll || k.inAir || a < 2 * kRad) k.downUntil = 0;
        else ramp(0, 130 * kRad, dt);
    }
    return false;
}
void hopTick(double now, float brake) {  // the left stick from its bottom straight to its top
    Bike& k = g_bike;
    if (k.wh.on && now - k.wh.since > 0.25) k.ridden = now;
    const bool late = k.inAir && now - k.airSince <= 0.18;  // just off a ramp's lip still counts
    bool flick = false;
    if (!g_hop || (k.inAir && !late) || brake > 0.15f || now - k.ridden < 0.4 || std::fabs(g_in.lx) > 0.6f || !g_in.pad) k.lowAt = -9;
    else if (g_in.ly <= -0.7f) k.lowAt = now;
    else if (g_in.ly >= 0.7f && k.lowAt > 0) { flick = now - k.lowAt <= 0.18; k.lowAt = -9; }
    float& gain = g_hopGain.emplace(game::modelOf(k.v), 1.f).first->second;
    if (flick && now - k.lastHop > 0.35 && now >= k.quiet) {
        const float vz = std::sqrt(2 * kG * g_hopHigh * (k.kind == kQuad ? 0.7f : 1.f)), add = late ? vz * 0.75f : vz;
        k.liftUntil = 0;
        k.hopLeft = 2; k.hopEach = add * gain / 2; k.hopWant = add; k.hopFrom = k.hopBest = k.vz; k.hopAt = now; k.hopFrames = 0; k.hopFlat = !late && std::fabs(k.vz) < 1;
        k.lastHop = now;
    }
    if (k.hopWant <= 0) return;
    if (k.hopLeft > 0) { ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(k.v, 1, v3(0, 0, k.hopEach), FALSE, FALSE, TRUE, FALSE); --k.hopLeft; return; }
    k.hopBest = std::max(k.hopBest, k.vz + kG * float(now - k.hopAt));
    if (++k.hopFrames < 3) return;
    const float got = k.hopBest - k.hopFrom, ratio = got / k.hopWant;
    if (k.hopFlat && got > 0.2f && k.hopWant > 0.5f && std::fabs(ratio - 1) > 0.08f) gain = std::clamp(gain / (1 + (ratio - 1) * 0.7f), 0.25f, 4.f);
    k.hopWant = 0;
}
void glideEnd() {
    Bike& k = g_bike;
    if (k.gliding && game::exists(k.v)) VEHICLE::SET_VEHICLE_GRAVITY(k.v, TRUE);
    k.gliding = false;
    k.strength = k.hold = 0;
}
void glideTick(float dt) {
    Bike& k = g_bike;
    if (!g_glide || k.kind == kQuad) { if (k.gliding) glideEnd(); return; }
    const float pitch = k.pitch / kRad, away = std::fabs(pitch - 30.f), alt = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(k.v, FALSE);
    const Vector3 v = velocity(k.v);
    k.hold = k.inAir && away <= 28.f ? k.hold + dt : 0.f;
    if (!k.gliding) {
        if (!(k.inAir && k.speed > 8.f && away <= 28.f && alt > 1.2f && k.hold >= 0.08f)) return;
        VEHICLE::SET_VEHICLE_GRAVITY(k.v, FALSE);
        k.gliding = true;
        k.strength = 0;
    }
    if (!k.inAir || k.speed <= 6.f || away > 28.6f || alt <= 0.4f) return glideEnd();
    k.strength = std::min(1.f, k.strength + dt / 0.8f);
    const float s = k.strength, hs = std::hypot(v.x, v.y), fl = std::hypot(k.F.x, k.F.y);
    float mx = hs > 0.05f ? v.x / hs : k.F.x, my = hs > 0.05f ? v.y / hs : k.F.y;
    if (fl > 0.01f && (k.F.x * mx + k.F.y * my) / fl > 0.15f) {  // the nose only nudges the way you are going, and only while it still agrees with it
        const float al = std::clamp(2.f * dt * s, 0.f, 1.f);
        mx += (k.F.x / fl - mx) * al; my += (k.F.y / fl - my) * al;
        const float l = std::hypot(mx, my);
        if (l > 1e-4f) mx /= l, my /= l;
    }
    float ns = hs + 3.f * s * dt;
    if (ns > 45.f) ns -= (ns - 45.f) * std::clamp(dt, 0.f, 1.f);
    ns = std::min(ns, 70.f);
    const float f1 = std::clamp(away / 12.f, 0.f, 1.f), f2 = std::clamp(away / 28.f, 0.f, 1.f), lift = 1 - f1 * f1, glide = 1 - f2 * f2, sf = std::pow(std::clamp((hs - 8.f) / 16.f, 0.f, 1.f), 0.7f);
    const float want = 3.f * lift * sf - 0.6f * (1 - glide);
    float nz = v.z + (want - v.z) * std::clamp(dt / 0.55f, 0.f, 1.f) * s;
    nz = std::min(std::max(nz, v.z - 9.8f * dt), 3.75f);  // never down faster than the game's own gravity
    ENTITY::SET_ENTITY_VELOCITY(k.v, v3(mx * ns, my * ns, nz));
}
void dialDraw(double now) {
    const Bike& k = g_bike;
    if (!g_dial || ui::hidden() || ui::isOpen()) return;
    const float cx = 0.61f, cy = 0.58f, r = 0.055f, asp = std::max(0.5f, ui::winAspect());
    const auto at = [&](float b, float rad, float* x, float* y) { const float a = kPi * (1.f - (b + 1.f) * 0.5f); *x = cx + std::cos(a) * rad / asp; *y = cy - std::sin(a) * rad; };
    if (k.wh.on && !k.wh.self) {
        const float b = k.wh.ready ? k.wh.b : k.wh.upB, c = k.wh.ready ? k.wh.c : k.wh.upC, half = 0.2f - 0.08f * hardness();
        float x1, y1, x2, y2;
        for (int i = 0; i < 24; ++i) {
            const float p = -1.f + i / 12.f, q = p + 1.f / 12.f, m = (p + q) * 0.5f;
            at(p, r, &x1, &y1); at(q, r, &x2, &y2);
            line(x1, y1, x2, y2, 0.006f, std::fabs(m - c) <= half ? 0x46D36BFFu : 0xFFFFFF50u);
        }
        at(b, r * 0.35f, &x1, &y1); at(b, r * 1.12f, &x2, &y2);
        line(x1, y1, x2, y2, 0.0045f, std::fabs(b - c) <= half ? 0xFFFFFFFFu : 0xFF5A4DFFu);
        ui::text(util::fmt("%.0f m", k.wh.dist), cx, cy + 0.012f, 0.02f, 0xFFFFFFFFu, 1);
    } else if (now < g_saidUntil) ui::text(g_said, cx, cy, 0.024f, 0xFFFFFFFFu, 1);
}
// ---- trick points: jumps, half turns, close passes, top speed and wheelies. Each more within four seconds makes the whole run worth more, up to double ----
struct Tricks {
    float left = 0, up = 0, spin = 0, fast = 0, close = 0, wait = 0, landed = 0, heading = 0, rode = 0;
    int raw = 0, n = 0, half = 0, best = 0;
    bool has = false;
    double look = 0, until = 0;
    std::string name, says;
    std::vector<std::pair<Entity, double>> passed;
    float times() const { return std::min(2.f, 1.f + 0.25f * float(std::max(0, n - 1))); }
    int run() const { return int(float(raw) * times() + 0.5f); }
} g_t;
void trickSay(const std::string& name, const std::string& says) { g_t.name = name; g_t.says = says; g_t.until = util::now() + 2.5; }
void trickAdd(const std::string& name, int points) {
    g_t.raw += points; ++g_t.n; g_t.left = 4.f;
    trickSay(name, g_t.n > 1 ? util::fmt("+%d  x%.2f", points, g_t.times()) : util::fmt("+%d", points));
}
void trickEnd(bool fell) {
    Tricks& t = g_t;
    const int points = t.run();
    const bool middle = t.up >= 0.25f || t.wait > 0;
    if (fell) { if (points > 0 || middle) trickSay("Bail", points > 0 ? util::fmt("-%d", points) : std::string("No points")); }
    else if (points > 0) { const bool best = points > t.best; if (best) t.best = points; trickSay(util::fmt("%d points", points), best ? std::string("New best") : util::fmt("Best %d", t.best)); }
    t.raw = t.n = 0;
    t.left = t.up = t.spin = t.fast = t.wait = t.rode = 0;
    t.has = false;
}
void trickTick(double now, float dt) {
    Tricks& t = g_t;
    const Bike& k = g_bike;
    if (yes(PED::IS_PED_RAGDOLL(game::me()))) return trickEnd(true);
    const float heading = std::atan2(-k.F.x, k.F.y);
    if (k.inAir) {
        if (t.up > 0 || k.speed >= 2.f) {
            if (t.up > 0 && t.has) t.spin += std::remainder(heading - t.heading, 2 * kPi);
            t.up += dt;
        }
    } else if (t.up > 0) {
        if (t.up >= 0.25f && t.up < 12.f) t.landed = t.up, t.half = int((std::fabs(t.spin) / kRad + 30.f) / 180.f), t.wait = 0.35f;  // it counts once you stayed on
        t.up = t.spin = 0;
    }
    t.heading = heading; t.has = true;
    if (t.wait > 0 && t.up == 0 && (t.wait -= dt) <= 0) {
        struct Jump { float s; const char* name; int points; };
        for (const Jump& j : {Jump{1.8f, "Huge Air", 200}, Jump{1.1f, "Big Air", 120}, Jump{0.6f, "Jump", 60}, Jump{0.25f, "Hop", 25}})
            if (t.landed >= j.s) { trickAdd(t.half > 0 ? util::fmt("%s %d", j.name, t.half * 180) : std::string(j.name), j.points + t.half * 100); break; }
        t.wait = 0;
    }
    if (k.wh.on) t.rode = k.wh.dist;
    else if (t.rode > 0) { if (t.rode >= 10.f) trickAdd("Wheelie", std::min(300, int(t.rode))); t.rode = 0; }  // a point a metre
    t.close = std::max(0.f, t.close - dt);
    if (k.speed > 4.f && now >= t.look) {  // traffic that goes past, near enough to feel it
        t.look = now + 0.2;
        t.passed.erase(std::remove_if(t.passed.begin(), t.passed.end(), [now](const auto& p) { return now - p.second > 10; }), t.passed.end());
        for (const Vehicle& o : game::nearbyVehicles(9.f, 8)) {
            if (o == k.v || !game::exists(o) || game::dist(game::coords(o), k.pos) >= 2.6f || ENTITY::GET_ENTITY_SPEED(o) <= 5.f) continue;
            if (std::any_of(t.passed.begin(), t.passed.end(), [&o](const auto& p) { return p.first == o; })) continue;
            t.passed.emplace_back(o, now);
            if (t.close == 0 && !yes(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(k.v))) t.close = 1.f, trickAdd("Close One", 40);
        }
    }
    t.fast = k.speed >= (k.kind == kMotorbike ? 30.f : 8.f) ? t.fast + dt : 0.f;
    if (t.fast >= 6.f) t.fast = 0, trickAdd("Flat Out", 20);
    if (t.n > 0 && t.up == 0 && t.wait <= 0 && !k.wh.on && (t.left -= dt) <= 0) trickEnd(false);
}
void trickDraw(double now) {
    if (now >= g_t.until || ui::hidden() || ui::isOpen()) return;
    ui::text(g_t.name, 0.61f, 0.66f, 0.024f, 0xFFFFFFFFu, 1);
    ui::text(g_t.says, 0.61f, 0.69f, 0.02f, 0xFFFFFFB0u, 1);
}
void bikeOff() { glideEnd(); g_bike = Bike{}; g_saidUntil = 0; }
void bikeTick(double now, float dt) {
    if (!g_glide && !g_wheelies && !g_hop && !g_tricks) { if (g_bike.v.valid()) bikeOff(); return; }
    if (g_tricks) trickDraw(now);
    const Vehicle v = busy() || vautodrive::active() ? Vehicle{} : mine();
    if (g_tricks && g_bike.v.valid() && !(g_bike.v == v)) trickEnd(yes(PED::IS_PED_RAGDOLL(game::me())));
    if (!game::exists(v)) { if (g_bike.v.valid()) bikeOff(); return; }
    if (!(g_bike.v == v)) { bikeOff(); g_bike.v = v; g_bike.kind = kindOf(v); }
    if (g_bike.kind == kNoBike || dt <= 0.f || !motion(v, dt)) return;
    float gas = g_in.rt, brake = g_in.lt;
    if (!g_in.pad && !ui::isOpen()) { gas = yes(PAD::IS_CONTROL_PRESSED(0, util::joaat("INPUT_VEH_ACCELERATE"))) ? 1.f : 0.f; brake = yes(PAD::IS_CONTROL_PRESSED(0, util::joaat("INPUT_VEH_BRAKE"))) ? 1.f : 0.f; }
    g_bike.used = false;
    if (g_hop || g_bike.hopWant > 0) hopTick(now, brake);
    if (g_wheelies && !g_bike.gliding) { if (!afterWheelie(now, dt)) wheelieTick(now, dt, gas, brake); steerTick(now, dt); selfSpeed(dt, gas, brake); }
    else g_bike.wh = Wh{};
    if (!g_bike.used) g_bike.pc = false;
    glideTick(dt);
    if (g_tricks) trickTick(now, dt);
    if (g_wheelies) dialDraw(now);
}

// ======== the pages ========
int g_ridePage = -1, g_handPage = -1, g_crashPage = -1, g_bikePage = -1, g_arrowPage = -1;
void rows() {
    g_ridePage = ui::create("Suspension", "vehicle_modshop");
    g_handPage = ui::create("Handling", "vehicle_performance");
    g_crashPage = ui::create("Realistic Crashes", "vehicle");
    g_bikePage = ui::create("Bike Tricks", "vehicle");
    g_arrowPage = ui::create("Route");
    ui::get(g_arrowPage).rememberAs = "Route Arrows";  // its name before Directions came to it: what was set stays
    const std::vector<std::string> pick = {"Stay as It Is", "Low", "Drive", "High"};
    const auto cm = [](const int* x) { return [x] { return *x ? util::fmt("%+d cm", *x) : i18n::tr("Stock"); }; };
    ui::get(g_ridePage)
        .toggle("Air Suspension", &g_air, "Raises and lowers your car, also while you drive. On a controller: hold LB and press {Up} or {Down}.").noSave()
        .list("Height Now", &g_level, {"Low", "Drive", "High"}, "Which height the car goes to. Air Suspension has to be on.", [] { airTo(g_level); }).noSave()
        .integer("Low Front", &g_low[0], -20, 20, 1, "%d", "How high the front sits at Low, from where it is now.", [] { if (g_level == 0) airTo(0); }).val(cm(&g_low[0]))
        .integer("Low Rear", &g_low[1], -20, 20, 1, "%d", "How high the back sits at Low.", [] { if (g_level == 0) airTo(0); }).val(cm(&g_low[1]))
        .integer("Drive Front", &g_drive[0], -20, 20, 1, "%d", "How high the front sits at Drive.", [] { if (g_level == 1) airTo(1); }).val(cm(&g_drive[0]))
        .integer("Drive Rear", &g_drive[1], -20, 20, 1, "%d", "How high the back sits at Drive.", [] { if (g_level == 1) airTo(1); }).val(cm(&g_drive[1]))
        .integer("High Front", &g_high[0], -20, 20, 1, "%d", "How high the front sits at High.", [] { if (g_level == 2) airTo(2); }).val(cm(&g_high[0]))
        .integer("High Rear", &g_high[1], -20, 20, 1, "%d", "How high the back sits at High.", [] { if (g_level == 2) airTo(2); }).val(cm(&g_high[1]))
        .real("Time to Move", &g_airTime, 0.25f, 10.f, 0.25f, "%.2f s", "How long it takes from one height to the next.")
        .list("Which End First", &g_order, {"Both Together", "Front First", "Back First"}, "The order the car moves in.")
        .list("When Moving", &g_moving, pick, "The height it goes to by itself as you drive off.")
        .list("When Stopped", &g_stopped, pick, "The height it goes to by itself after two seconds standing.")
        .list("When Parked", &g_parked, pick, "The height it goes to by itself when the engine is off.")
        .toggle("Hydraulics", &g_hydro, "LB makes the car hop. Push the left stick as you press it to tip the car that way.").noSave()
        .list("Spring Setup", &g_setup, [] { std::vector<std::string> n; for (const auto& s : kSetups) n.push_back(s.name); return n; }(), "Sets the six rows below in one go.", [] { setupTo(g_setup); ui::refresh(); }).noSave()
        .real("Front Springs", &g_spring[0], -8.f, 20.f, 0.5f, "%+.1f", "Right: stiffer, it dips less. Left: softer. 0 is stock.").noSave()
        .real("Rear Springs", &g_spring[1], -8.f, 20.f, 0.5f, "%+.1f", "Right: stiffer, it dips less. Left: softer. 0 is stock.").noSave()
        .real("Front Damping", &g_damp[0], 0.1f, 5.f, 0.05f, "%.2fx", "Lower: it bounces on. Higher: it settles at once.").noSave()
        .real("Rear Damping", &g_damp[1], 0.1f, 5.f, 0.05f, "%.2fx", "Lower: it bounces on. Higher: it settles at once.").noSave()
        .real("Front Travel", &g_travel[0], -0.25f, 0.5f, 0.01f, "%+.2f m", "How far the front wheels can drop on bumps and in the air.").noSave()
        .real("Rear Travel", &g_travel[1], -0.25f, 0.5f, 0.01f, "%+.2f m", "How far the back wheels can drop on bumps and in the air.").noSave();
    ui::get(g_handPage)
        .toggle("Drift Tires", &g_drift, "Long, controlled slides with much more steering, as the game's own drift cars have. For cars with four wheels.").noSave()
        .integer("Front Grip", &g_grip[0], 20, 300, 5, "%d%%", "How hard the front tires hold the road.").noSave()
        .integer("Rear Grip", &g_grip[1], 20, 300, 5, "%d%%", "How hard the back tires hold the road. Less lets the tail out.").noSave()
        .integer("Grip While Sliding", &g_slide, 20, 300, 5, "%d%%", "How much the tires still hold once they slide.").noSave()
        .integer("Brakes", &g_brakes, 20, 500, 10, "%d%%", "How hard the brakes bite.").noSave()
        .integer("Handbrake", &g_hand, 20, 500, 10, "%d%%", "How hard the handbrake bites.").noSave()
        .integer("Brake Balance", &g_bias, -30, 30, 5, "%d", "Right: the front wheels brake more. Left: the back does, and it turns in easier.").noSave()
        .val([] { return !g_bias ? i18n::tr("Stock") : util::fmt(i18n::tr(g_bias > 0 ? "%d%% Front" : "%d%% Rear").c_str(), std::abs(g_bias)); })
        .integer("Steering", &g_steer, 50, 200, 5, "%d%%", "How far the front wheels turn.").noSave()
        .integer("Wheelspin", &g_spin, 0, 100, 5, "%d%%", "How easily the tires spin when you floor it.").noSave()
        .action("Copy This Car's Handling", "Remembers how the car you're in drives, to use it on another one.", [] { copyHandling(); })
        .toggle("Use Copied Handling", &g_paste, "The car you drive handles like the one you copied.", [] { if (g_paste && !g_copied.have) { g_paste = false; util::notify("Copy a car's handling first"); } }).noSave().val([] { return g_copied.have ? (g_paste ? g_copied.name : std::string("Off")) : std::string("Nothing copied"); })
        .action("Reset Handling", "Everything on this page back to how the car drives by itself.", [] { stockHandling(); restoreHandling(); ui::refresh(); util::notify("Handling: stock"); });
    ui::get(g_crashPage)
        .toggle("Realistic Crashes", &g_crash, "The harder the hit, the more cars crumple. They lose parts and wheels, and a badly hit engine slowly dies.").noSave()
        .real("Your Car Crumples", &g_crashMine, 0.5f, 5.f, 0.5f, "%.1fx", "How much your own car bends. 1 is the normal game, 2 is realistic.")
        .real("Other Cars Crumple", &g_crashOthers, 0.5f, 5.f, 0.5f, "%.1fx", "How much every other car bends. 1 is the normal game, 2 is realistic.")
        .toggle("Parts Break Off", &g_crashParts, "Bumpers, doors and hoods can come off.")
        .toggle("Wheels Break Off", &g_crashWheels, "Wheels bend and come off on heavy hits.")
        .toggle("Engines Slowly Die", &g_engineDies, "Under 70% health an engine gets worse while it runs, and quits after some minutes. A repair saves it.")
        .toggle("Deadly Crashes", &g_crashDeadly, "People in other cars can die in a crash above 100 km/h. Never story characters.")
        .toggle("Hard Hits Stop Engines", &g_crashStops, "A crash above 150 km/h stops the engine until the car is repaired.");
    ui::get(g_bikePage)
        .toggle("Balance Wheelies", &g_wheelies, "On a controller: gas and left stick back lifts the front, brake and stick forward lifts the back. Keep the needle in the green with gas, brake and stick.").noSave()
        .toggle("Balances Itself", &g_selfUp, "Hold the left stick back and the front stays up at your angle. The triggers only set the speed.")
        .integer("Wheelie Angle", &g_wheelAngle, 20, 60, 2, "%d\xC2\xB0", "How high the front rides.")
        .integer("Wheelie Difficulty", &g_hard, 1, 10, 1, "%d", "1 nearly balances itself on the gas. 10 is all you.")
        .toggle("Wheelie Start Help", &g_startHelp, "Full gas and the stick back bring the front up by themselves. Off: you get it up.")
        .integer("Wheelie Steering", &g_wheelSteer, 0, 200, 25, "%d%%", "How well you turn with the front up. 0% is as in the game.")
        .toggle("Flip When Too Far Back", &g_loopOut, "Past the end of the dial you go over. Off: the front just drops back down.")
        .toggle("Balance Dial", &g_dial, "The dial beside the bike, and how far each wheelie went.")
        .toggle("Bunny Hop", &g_hop, "Flick the left stick from all the way back to all the way forward: the bike jumps.").noSave()
        .real("Hop Height", &g_hopHigh, 0.2f, 2.5f, 0.1f, "%.1f m", "How high the Bunny Hop goes.")
        .toggle("Bike Glide", &g_glide, "In the air at speed, hold the nose about 30 degrees up and the bike glides instead of falling.").noSave()
        .toggle("Trick Points", &g_tricks, "Points for jumps, spins, wheelies and close passes. Link them for more, fall off and they're gone.", [] { const int best = g_t.best; g_t = Tricks{}; g_t.best = best; });
    const std::vector<std::string> colours(std::begin(kArrowNames), std::end(kArrowNames));
    ui::get(g_arrowPage)
        .toggle("Route Arrows", &g_arrows, "Arrows on the road along your route, like in a race. Set a waypoint and drive.").noSave()
        .toggle("Arrow Over Turns", &g_arrowTurn, "A big arrow floats over the next turn.")
        .toggle("Braking Colors", &g_arrowBrake, "Green where you can speed up, orange where you ease off, red where you brake.")
        .list("Arrow Color", &g_arrowColour, colours, "The color of the arrows to your waypoint.")
        .integer("Arrow Spacing", &g_arrowGap, 3, 10, 1, "%d m", "How far apart the arrows are.")
        .integer("Arrow Distance", &g_arrowReach, 50, 600, 50, "%d m", "How far ahead they go. The game has room for 64, so close spacing ends sooner.")
        .toggle("Arrow Pulse", &g_arrowPulse, "A wave of light runs along them.")
        .toggle("Arrows on Mission Routes", &g_arrowMission, "Also along a mission's route when you have no waypoint.")
        .list("Mission Arrow Color", &g_arrowMissionColour, colours, "The color of the arrows on a mission's route.");
}
const char* const kNoPage = "drive: no page called %s: its rows are left out";
void on(const char* title, std::function<void(ui::Menu&)> f) {
    const int p = pageOf(title);
    if (p < 0) return util::log(kNoPage, title);
    ui::Menu& m = ui::get(p);
    if (auto before = m.rebuild) m.rebuild = [before, f](ui::Menu& r) { before(r); f(r); };  // a page made anew each time it opens
    else f(m);
}
}  // namespace

void off();
void install() {
    util::onPluginUnload([] { off(); });  // handling, camera, limits and suspension back before a reload
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    rows();
    if (const int p = pageOf("Stance"); p >= 0) {  // after its own rows: the looks up there go by their place on the page
        auto before = ui::get(p).rebuild;
        ui::get(p).rebuild = [before](ui::Menu& m) {
            if (before) before(m);
            stanceRows(m);
            if (game::exists(game::vehicle())) m.link("Suspension", g_ridePage, "Air suspension, hydraulics, springs and damping.");
        };
    } else util::log(kNoPage, "Stance");
    on("Vehicle", [](ui::Menu& m) {
        m.link("Suspension", g_ridePage, "Air suspension you raise and lower while driving, hydraulics, springs and damping.")
            .link("Handling", g_handPage, "Drift tires, grip, brakes, steering, and copying one car's handling to another.")
            .link("Bike Tricks", g_bikePage, "Balance wheelies and stoppies, a bunny hop, gliding and trick points.")
            .link("Realistic Crashes", g_crashPage, "Cars crumple, lose parts, and hurt engines die.")
            .link("Route", g_arrowPage, "Directions to your waypoint, and arrows on the road along the way.").saveAs("Route Arrows");
    });
    on("Performance", [](ui::Menu& m) { m.link("Handling", g_handPage, "Drift tires, grip, brakes, steering, and copying one car's handling to another."); });
    on("Boost & Tricks", [](ui::Menu& m) { m.link("Bike Tricks", g_bikePage, "Balance wheelies and stoppies, a bunny hop, gliding and trick points."); });
    on("Visuals", [](ui::Menu& m) {
        m.link("Route", g_arrowPage, "Directions to your waypoint, and arrows on the road along the way.").saveAs("Route Arrows")  // its first name: the menu's order goes by it
            .integer("Minimap Zoom on Foot", &g_zoomFoot, 30, 300, 10, "%d%%", "How close the minimap is while you walk. Higher is closer.")
            .integer("Minimap Zoom in a Vehicle", &g_zoomCar, 30, 300, 10, "%d%%", "How close the minimap is while you drive. Lower shows more road.");
    });
    on("Car Controls", [](ui::Menu& m) {
        m.toggle("Brake Lights When Stopped", &g_brakeLights, "Your brake lights stay on while you stand still with the engine running.")
            .toggle("No Car Alarms", &g_noAlarm, "The alarm of a car you get into is switched off at once.")
            .action("Next Seat", "Moves you to the next free seat of the car you're in.", [] { nextSeat(); })
            .action("Attach Nearest Trailer", "Hooks the closest trailer within 30 m to the vehicle you're in.", [] { trailerOn(); })
            .action("Detach Trailer", "Lets the trailer go.", [] { trailerOff(); });
    });
    on("Driving Extras", [](ui::Menu& m) {
        m.toggle("No Flight Limits", &g_noLimit, "Planes and helicopters go as high and as far as you like. Very far from the map the game can crash.").noSave().exp()
            .toggle("Drive Through Cars", &g_through, "You pass through the 20 cars closest to you. Walls still stop you.").noSave()
            .toggle("Bumper Cars", &g_pinball, "Every car you get close to at speed is thrown away from you.").noSave()
            .toggle("Crash Bomb", &g_bomb, "Hit something hard and it blows up in front of you.").noSave()
            .toggle("Stay on the Ground", &g_stick, "Presses the car back down after bumps and crests.").noSave();
    });
    on("Vehicle Spawner", [](ui::Menu& m) {
        const size_t had = m.items.size();
        m.action("Copy the Car You Look At", "Makes the car in the middle of your screen again, paint and parts included. It isn't saved to a garage.", [] { copyCar(lookedAt()); })
            .toggle("Copy Cars by Aiming", &g_aimCopy, "With the menu closed: hold LB and {Left} (or K) to aim, a box shows which car. Let go to copy it.").noSave();
        size_t at = 0;  // after the search rows, not under every class of car
        while (at < had && m.items[at].type != ui::Type::Link) ++at;
        std::rotate(m.items.begin() + long(at), m.items.begin() + long(had), m.items.end());
    });
    util::onPluginUnload([] { hurtOff(); bikeOff(); });  // the cars' own bodies and gravity back before a reload
    util::onPluginUnload([] { arrows::tick(false); });  // before a reload too: the arrows are the game's and would stay on the road
    util::log("drive: installed");
}
void tick(double now) {
    static double s_last = 0;
    const float dt = s_last > 0 && now - s_last < 0.25 ? float(std::clamp(now - s_last, 0.0, 0.1)) : 0.f;
    s_last = now;
    const bool live = g_air || springsOn() || !g_rides.empty() || g_hydro || g_wakeFrames > 0 || g_h.on || handlingOn() || g_brakeLights || g_lit.valid() || g_noAlarm || g_noLimit || g_limitsOff || g_aimCopy || g_arrows || arrows::g_live ||
                      g_zoomFoot != 100 || g_zoomCar != 100 || g_zoomAt || g_crash || !g_hurt.empty() || g_through || g_passing.valid() || g_bomb || g_pinball || g_stick || g_glide || g_wheelies || g_hop || g_tricks || g_bike.v.valid();
    if (!live) return;
    if (!game::exists(game::me())) return;  // no natives before you are in the world
    readPad();
    rideTick(now, dt);
    hydroTick();
    wakeTick();
    handlingTick(now);
    lightsTick(now);
    limitsTick(now);
    copyTick();
    arrows::tick(g_arrows);
    zoomTick(now);
    crashTick(now);
    crowdTick(now, dt);
    bikeTick(now, dt);
}
bool airOn() { return g_air; }  // LB and the D-pad raise and lower the car: others leave them alone while driving
void off() {
    g_air = g_hydro = g_brakeLights = g_noAlarm = g_noLimit = g_aimCopy = g_arrows = g_crash = g_through = g_bomb = g_pinball = g_stick = g_glide = g_wheelies = g_hop = g_tricks = false;
    g_t = Tricks{};
    stockHandling();
    g_setup = 0;
    setupTo(0);
    g_zoomFoot = g_zoomCar = 100;
    limits(false);
    arrows::tick(false);
    if (g_zoomAt) zoomTo(100);
    restoreHandling();
    for (Ride& r : g_rides) giveBack(r);
    g_rides.clear();
    bikeOff();
    if (!g_hurt.empty()) hurtOff();
    if (g_lit.valid() && game::exists(g_lit)) vh::invoke<void>(0x50DA6AD7E0691AF6ull, g_lit, FALSE);
    if (g_passing.valid() && game::exists(g_passing)) vh::invoke<void>(0xFB9CDD3093F62E7Cull, g_passing);
    g_lit = g_passing = Vehicle{};
    g_aiming = false;
    g_wakeFrames = 0;
}
}  // namespace nocat::ported_drive
