// Vehicles on and under the water, the roof light bar, rapid fire from a vehicle, and the blast of a jet.
//   Solid Water in a vehicle     Kerosene pull request #485 (vehtricks.cpp), maqrashi, 2cc718a (MIT); the idea: Menyoo (MIT, step_veh_drive_on_water)
//   Drive Underwater             the same pull request (water_question.inl). Its own note: that this question decides it "was learned from how another
//                                trainer for this game does it (closed source: its program file was read, never run, and none of its code is here)"
//   Roof Lights With High Beams  GTA6-Mods (RoofLightSync), Kainey, 4690050 (MIT)
//   Rapid Fire in vehicles       Kerosene pull request #557 (weapons.cpp, driveby_gate.h, rapid_extra.h), Maksim1235678901, e553e4b (MIT)
//   Jet Blast                    GTA6-Mods (JetBlast), Kainey, 4690050 (MIT)
// Realistic Crashes by impact speed, Wheelie Steering and Trick Points are in ported_drive.cpp; the plow's levels and styles in ported_extra.cpp.
// The licences are in licenses/ported/stunts.txt.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);         // pools.cpp: 0 people, 1 vehicles, 2 objects
extern HMODULE g_module;                                         // main.cpp
namespace vehicles { bool drivetrainSupported(uint64_t model); }  // vehicles.cpp: a road vehicle

namespace nocat::ported_stunts {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
bool peek(uintptr_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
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
ui::Item* row(const char* page, const char* label) {
    for (int m = 0, n = ui::menuCount(); m < n; ++m) {
        ui::Menu& p = ui::get(m);
        if (p.copies || p.title != page) continue;
        for (ui::Item& i : p.items) if (i.label == label || i.key == label) return &i;
    }
    return nullptr;
}
bool otherMode() { return noclip::active() || freecam::active() || spooner::active() || teleport::busy(); }  // something else moves you

#include "ported_stunts_jet.inl"

// ======== on the water: the road vehicle you drive is carried at the water's height, along its nose from the throttle, and kept level ========
bool* g_solid = nullptr;  // the Solid Water row (extras_more.cpp)
bool g_under = false;     // Drive Underwater
int g_waterKmh = 90;
constexpr float kRide = 0.70f;  // how far above the water the vehicle's middle rides
struct Riding { bool on = false; Vehicle v; float speed = 0; double last = 0; } g_ride;
void ashore() { g_ride.on = false; g_ride.speed = 0; }
float axis(SHORT v) {  // a stick, its dead middle taken out
    const float f = float(v) / 32767.f;
    return std::fabs(f) < 0.2f ? 0.f : std::clamp((f - (f > 0 ? 0.2f : -0.2f)) / 0.8f, -1.f, 1.f);
}
void waterTick(double now) {
    const float dt = float(std::clamp(now - g_ride.last, 0.0, 0.05));
    g_ride.last = now;
    const Vehicle v = g_solid && *g_solid && !g_under ? game::vehicle() : Vehicle{};
    if (!v.valid() || !game::exists(v) || !game::driverSeat() || yes(ENTITY::IS_ENTITY_DEAD(game::me())) || otherMode() || !vehicles::drivetrainSupported(game::modelOf(v)) || !game::nativeOk(0x5D9D3FC0230C96F5ull) || !game::nativeOk(0x6C024422F1CAC1EAull)) return ashore();
    if (!(v == g_ride.v)) { ashore(); g_ride.v = v; }
    const Vector3 p = game::coords(v);
    alignas(16) float h[4] = {};
    if (!yes(WATER::GET_WATER_HEIGHT_NO_WAVES(v3(p.x, p.y, p.z + 50.f), reinterpret_cast<Any>(h))) || !std::isfinite(h[0])) return ashore();  // no water here
    const float level = h[0] + kRide;
    Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    const float flat = std::hypot(f.x, f.y);
    if (!std::isfinite(flat) || flat < 0.2f) return ashore();  // standing on its nose
    const float noseUp = std::isfinite(f.z) ? f.z : 0.f;
    f = v3(f.x / flat, f.y / flat, 0.f);
    if (!g_ride.on) {
        if (!yes(ENTITY::IS_ENTITY_IN_WATER(v)) || p.z > level) return;  // on land, on a bridge or in a tunnel: left alone
        const Vector3 cur = speedOf(v);
        g_ride.speed = cur.x * f.x + cur.y * f.y;  // goes on at the speed it came in with
        if (!std::isfinite(g_ride.speed)) g_ride.speed = 0.f;
        g_ride.on = true;
    } else if (p.z > level + 1.f || p.z < level - 8.f) return ashore();  // land or a ramp, or far under the water
    float go = 0.f, turn = 0.f;  // the keyboard if a key is held, else the pad as the game gets it
    if (!ui::textInputActive()) {
        go = (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
        turn = (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
    }
    util::Pad pad{};
    if (go == 0.f && turn == 0.f && util::padFollow(&pad)) {
        const float rt = float(pad.rightTrigger) / 255.f, lt = float(pad.leftTrigger) / 255.f;
        go = (rt < 0.08f ? 0.f : rt) - (lt < 0.08f ? 0.f : lt);
        turn = axis(pad.lx);
    }
    const float top = float(std::clamp(g_waterKmh, 20, 150)) / 3.6f, want = go >= 0.f ? go * top : go * top * 0.4f;  // backwards at two fifths
    const float step = dt * (go != 0.f ? 9.f : 3.f);
    g_ride.speed += std::clamp(want - g_ride.speed, -step, step);
    Vector3 vel = v3(f.x * g_ride.speed, f.y * g_ride.speed, std::clamp((level - p.z) * 5.f, -1.5f, 4.f));  // to the surface, and held there
    if (!good(vel)) vel = v3(0, 0, 0);
    ENTITY::SET_ENTITY_VELOCITY(v, vel);
    // Steering, weaker below 30 km/h and the other way round when backing. And level again: the wheels drag in the water, the nose would sink further and further.
    const float yaw = -turn * 0.9f * std::min(std::fabs(g_ride.speed) / 8.f, 1.f) * (g_ride.speed < 0.f ? -1.f : 1.f);
    float rightUp = game::offset(v, 1, 0, 0).z - p.z;
    if (!std::isfinite(rightUp) || std::fabs(rightUp) > 1.f) rightUp = 0.f;
    const float nose = std::clamp(-noseUp * 4.f, -1.5f, 1.5f), roll = std::clamp(rightUp * 4.f, -1.5f, 1.5f);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v, v3(f.y * nose + f.x * roll, -f.x * nose + f.y * roll, yaw));
}

// ======== under the water ========
// What water does to a thing (floating, a stalled engine, swimming) comes from one question of the game: "is there water at this place, and how high?". While this
// is on it gets the game's own "no water here" when it is about the vehicle you drive, or a place inside it while you sit there. Every other question goes on
// unchanged, and nothing is written into the world. The code on the game's threads reads a few atomics: no log, no memory taken, no lock.
constexpr uintptr_t kAsk = 0x000B47E0;
constexpr uint8_t kAskStart[27] = {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x78, 0x01, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00, 0x00, 0x00};
constexpr float kNone = -1.0e8f, kFar = 1.0e8f, kUp[4] = {0.f, 0.f, 1.f, 0.f}, kStill[4] = {0.f, 0.f, 0.f, 0.f};
using AskFn = int (*)(void* query, void* result);
AskFn g_askWas = nullptr;  // the game's own function. Stays good after the hook is out (ViceHook keeps the way to it)
std::atomic<int> g_inside{0};
std::atomic<uintptr_t> g_car{0};  // the vehicle kept dry; 0: nothing is answered here
std::atomic<bool> g_seated{false};
std::atomic<uint32_t> g_stamp{0};  // odd while the place below is being written
std::atomic<float> g_x{0}, g_y{0}, g_z{0}, g_reach2{0};
std::atomic<uint32_t> g_byOwner{0}, g_byPlace{0};

int asked(const uint8_t* q, uintptr_t* owner, float* place) {  // 0 nothing we can read, 1 whose question it is, 2 its first place too
    volatile int got = 0;
    NC_TRY {
        uint32_t n = 0;
        memcpy(&n, q + 0x48, sizeof n);
        if (n <= 64) {  // nothing the game asks has more places
            memcpy(owner, q + 0x18, sizeof *owner);
            got = 1;
            const uint8_t* at = q;
            if (n >= 1) memcpy(&at, q + 0x40, sizeof at);
            if (at) { memcpy(place, at, 3 * sizeof(float)); got = 2; }
        }
    } NC_EXCEPT(1) {}
    return got;
}
bool aboutMine(const uint8_t* q) {
    const uintptr_t car = g_car.load(std::memory_order_relaxed);
    if (!car) return false;
    uintptr_t owner = 0;
    float p[3] = {};
    const int got = asked(q, &owner, p);
    if (!got) return false;
    if ((owner & ~uintptr_t(0xF)) == car) { g_byOwner.fetch_add(1, std::memory_order_relaxed); return true; }
    if (got < 2 || !g_seated.load(std::memory_order_relaxed)) return false;  // out of it you swim, as always
    float x = 0, y = 0, z = 0;
    bool whole = false;  // the three as they were written together, never half of a new place
    for (int tries = 0; tries < 4 && !whole; ++tries) {
        const uint32_t before = g_stamp.load();
        x = g_x.load(); y = g_y.load(); z = g_z.load();
        whole = !(before & 1) && g_stamp.load() == before;
    }
    const float dx = p[0] - x, dy = p[1] - y, dz = p[2] - z;
    if (!whole || !(dx * dx + dy * dy + dz * dz <= g_reach2.load(std::memory_order_relaxed))) return false;
    g_byPlace.fetch_add(1, std::memory_order_relaxed);
    return true;
}
void noWater(const uint8_t* q, const uint8_t* r) {  // what the function itself writes when it finds none
    NC_TRY {
        uint32_t n = 0;
        memcpy(&n, q + 0x48, sizeof n);
        if (n < 1) n = 1;
        uint8_t* out[11];
        memcpy(out, r, sizeof out);
        if (out[6]) memcpy(out[6], &kFar, 4);
        if (out[1]) memcpy(out[1], &kNone, 4);
        for (uint32_t i = 0; i < n; ++i) {
            if (out[0]) memcpy(out[0] + i * 4, &kNone, 4);
            if (out[2]) memcpy(out[2] + i * 4, &kNone, 4);
            if (out[8]) memcpy(out[8] + i * 16, kUp, 16);
            if (out[9]) memcpy(out[9] + i * 16, kStill, 16);
            if (out[10]) memcpy(out[10] + i * 16, kStill, 16);
        }
    } NC_EXCEPT(1) {}
}
int askHook(void* query, void* result) {  // on the game's threads
    g_inside.fetch_add(1, std::memory_order_acq_rel);
    int answer = 0;
    if (query && result && aboutMine(static_cast<const uint8_t*>(query))) noWater(static_cast<const uint8_t*>(query), static_cast<const uint8_t*>(result));
    else if (g_askWas) answer = g_askWas(query, result);
    g_inside.fetch_sub(1, std::memory_order_acq_rel);
    return answer;
}

int g_hook = 0;
Vehicle g_dry, g_asked;  // the one kept dry; the one last looked up
uintptr_t g_dryAt = 0;
bool g_wasSeated = false;
double g_lookAt = 0, g_findAt = 0, g_engineAt = 0;
int (*g_hookFn)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
BOOL (*g_unhookFn)(int) = nullptr;
void letGo() {
    g_car.store(0);
    g_seated.store(false);
    g_dryAt = 0;
    g_dry = Vehicle{};
}
void hookOut() {
    letGo();
    g_asked = Vehicle{};
    g_wasSeated = false;
    if (g_hook <= 0) return;
    g_unhookFn(g_hook);
    g_hook = 0;
    util::log("stunts: underwater off, the game's water code is its own again. Answered: %u for the vehicle, %u for places in it", g_byOwner.load(), g_byPlace.load());
}
bool hookIn() {
    if (g_hook > 0) return true;
    if (!g_hookFn) if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
        const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
        get(g_hookFn, "hookInstall");
        get(g_unhookFn, "hookRemove");
    }
    uint8_t have[sizeof kAskStart] = {};
    const char* why = !base() ? "not game build 1.0.2.1" : !g_hookFn || !g_unhookFn ? "this ViceHook has no hooks" : !peek(base() + kAsk, have, sizeof have) || memcmp(have, kAskStart, sizeof have) ? "the game's water code isn't the one we know" : nullptr;
    if (!why) {
        g_hook = g_hookFn(::g_module, reinterpret_cast<void*>(base() + kAsk), reinterpret_cast<void*>(&askHook), reinterpret_cast<void**>(&g_askWas), kAskStart, int(sizeof kAskStart));
        if (g_hook <= 0) g_hook = 0, why = "ViceHook refused the hook";
    }
    if (why) util::log("stunts: Drive Underwater is off: %s", why);
    else { g_byOwner.store(0); g_byPlace.store(0); util::log("stunts: underwater on"); }
    return !why;
}
void unload() {  // the DLL goes: no thread may still be in our code
    const bool had = g_hook > 0;
    hookOut();
    if (!had && !g_inside.load()) return;
    for (int i = 0; i < 200 && g_inside.load(std::memory_order_acquire) > 0; ++i) Sleep(1);
    Sleep(2);  // a thread between its last line here and its return
    if (g_inside.load(std::memory_order_acquire) <= 0) return;
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&askHook), &pinned);
    util::log("stunts: a water question was still running at unload, the plugin stays in memory");
}
uintptr_t addressOf(const Vehicle& v) { vmods::Info info; return vmods::inspect(v, &info) ? uintptr_t(info.vehicle) : 0; }
void takeDry(const Vehicle& v, uintptr_t addr) {
    letGo();
    const uint64_t model = game::modelOf(v);
    if (!addr || !vehicles::drivetrainSupported(model)) return;
    alignas(16) float mn[8] = {}, mx[8] = {};
    if (game::nativeOk(0x2FAB58182347222Aull)) vh::invoke<void>(0x2FAB58182347222Aull, model, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));  // GET_MODEL_DIMENSIONS
    const float w = mx[0] - mn[0], l = mx[1] - mn[1], h = mx[2] - mn[2];
    float reach = 3.5f;  // a usual car, when the game gives no size
    if (std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.3f && w < 15.f && l > 0.5f && l < 40.f && h > 0.3f && h < 25.f) reach = std::clamp(0.5f * std::sqrt(w * w + l * l + h * h) + 1.f, 2.f, 12.f);
    g_reach2.store(reach * reach);
    g_dry = v;
    g_dryAt = addr;
}
void place(const Vector3& p) {
    if (!good(p)) return;
    g_stamp.fetch_add(1);
    g_x.store(p.x); g_y.store(p.y); g_z.store(p.z);
    g_stamp.fetch_add(1);
}
void underTick(double now) {
    if (!g_under) { if (g_hook > 0) hookOut(); return; }
    if (g_hook <= 0 && !hookIn()) { g_under = false; util::notify("Drive Underwater isn't made for this game version"); return; }
    const Vehicle v = game::vehicle();
    const bool seated = v.valid() && game::driverSeat();
    if (seated) {
        if (!g_wasSeated || !(v == g_asked) || now >= g_lookAt) {  // when you get in or change vehicles, and again every two seconds
            g_lookAt = now + 2.0;
            g_asked = v;
            const uintptr_t addr = addressOf(v);
            if (!addr || addr != g_dryAt) takeDry(v, addr);
        }
        if (g_dryAt) {
            place(game::coords(v)); g_seated.store(true); g_car.store(g_dryAt);
            if (now >= g_engineAt) {  // drowned before the first answer: started again
                g_engineAt = now + 0.5;
                if (!yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, v)) && VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v) > 0.f) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
            }
        }
    } else {  // on foot it stays dry while you are near it, so it still starts when you get back in
        g_seated.store(false);
        if (g_dryAt && now >= g_lookAt) {
            g_lookAt = now + 0.5;
            const bool again = now >= g_findAt;
            if (again) g_findAt = now + 2.0;
            if (!game::exists(g_dry) || (again && addressOf(g_dry) != g_dryAt) || !(game::dist(game::coords(g_dry), game::coords(game::me())) <= 80.f)) letGo();
            else place(game::coords(g_dry));
        }
    }
    g_wasSeated = seated;
}

// ======== the roof light bar goes with the high beams ========
bool g_roof = false;
constexpr uint32_t kHighBeams = 0xE3A0BAC9u, kFogLights = 0x9A7EC23Cu;
struct Bar { Vehicle v; bool lit = false; double next = 0; } g_bar;
const std::vector<uint32_t>& roofGroups() {  // the game's own list of light groups; the bar is the fourth and fifth
    static const std::vector<uint32_t> bar = [] {
        std::vector<uint32_t> out;
        uint32_t count = 0, all[64] = {};
        uintptr_t list = 0;
        if (!base() || !peek(base() + 0x763B514, &count, 4) || count < 5 || count > 64 || !peek(base() + 0x763B528, &list, 8) || !peek(list, all, count * 4) || std::find(all, all + count, kHighBeams) == all + count) {
            util::log("stunts: the game's list of vehicle lights isn't where we know it: no roof lights");
            return out;
        }
        for (int i = 3; i <= 4; ++i) if (all[i] && all[i] != kFogLights && all[i] != kHighBeams) out.push_back(all[i]);
        return out;
    }();
    return bar;
}
void setBar(const Vehicle& v, bool on) { for (const uint32_t g : roofGroups()) vh::invoke<void>(0x322DBCF7D628E999ull, v, g, on, 0, 0); }
void barOff() {
    if (g_bar.lit && game::exists(g_bar.v)) {
        setBar(g_bar.v, false);
        for (const uint32_t g : roofGroups()) vh::invoke<void>(0xE4DD7ADCA161102Bull, g_bar.v, g, false, 0, 0);  // the game's own again
    }
    g_bar = Bar{};
}
void roofTick(double now) {
    if (!g_roof) { if (g_bar.v.valid()) barOff(); return; }
    if (now < g_bar.next) return;
    const Vehicle v = game::vehicle();
    if (!(v == g_bar.v)) { barOff(); g_bar.v = v; }
    g_bar.next = now + 0.25;
    if (!v.valid() || !game::exists(v) || roofGroups().empty()) return;
    const bool lit = yes(vh::invoke<BOOL>(0x67AB7A0838693A63ull, v, kHighBeams));
    if (lit != g_bar.lit) { setBar(v, lit); g_bar.lit = lit; }
}

// ======== Rapid Fire from a vehicle: its own guns, and the gun you hold out of the window ========
bool* g_rapid = nullptr;  // the rows of ported_play.cpp
int* g_rapidRate = nullptr;
constexpr uint32_t kUnarmed = 0x5595784F;
int g_carShots = 0;  // for the lab
struct Mounted { Vehicle v; uint32_t item = 0; bool hand = false, released = false, armed = false; double debt = 0, last = 0; } g_mount;
bool canRapid(uint32_t w) {
    if (!w || w == kUnarmed || w == 0x82ACE2D4u || w == 0xC24E18BFu || w == 0x517AB3F0u || w == 0x25EAE03Cu) return false;  // things you throw
    const uint32_t g = WEAPON::GET_WEAPONTYPE_GROUP(w);
    return g != util::joaat("GROUP_THROWN") && g != util::joaat("GROUP_MELEE") && g != util::joaat("GROUP_HEAVY");
}
void rapidTick(const Ped& me, double now) {
    if (!g_rapid || !*g_rapid) return;
    const Vehicle v = game::vehicle();
    if (!v.valid() || !game::exists(v) || ui::isOpen() || ui::textInputActive() || otherMode() || yes(ENTITY::IS_ENTITY_DEAD(me)) || yes(PED::IS_PED_RELOADING(me)) || yes(PED::IS_PED_RAGDOLL(me)) || yes(CAM::IS_SCREEN_FADED_OUT())) { g_mount = Mounted{}; return; }
    const bool driver = game::driverSeat(), out = yes(PED::IS_PED_DOING_DRIVEBY(me));
    alignas(16) uint64_t cell[4] = {}, held[4] = {};
    WEAPON::GET_CURRENT_PED_WEAPON(me, reinterpret_cast<Any>(held), 0, TRUE);
    uint32_t item = uint32_t(held[0]);
    if (!out) {  // the vehicle's own guns
        const bool has = yes(vh::invoke<BOOL>(0x32C7CD23EFE8A7D4ull, me, cell));
        if (!has || !uint32_t(cell[0]) || uint32_t(cell[0]) == item) { g_mount.armed = false; return; }
        item = uint32_t(cell[0]);
    }
    if (out ? !canRapid(item) : item == kUnarmed) { g_mount.armed = false; return; }
    if (!(g_mount.v == v) || g_mount.item != item || g_mount.hand != out) { g_mount = Mounted{}; g_mount.v = v; g_mount.item = item; g_mount.hand = out; g_mount.released = out; }
    // The game's own fire actions, never the trigger itself: that one is the gas in a car.
    static const Hash kDrive = util::joaat("INPUT_VEH_ATTACK"), kRide_ = util::joaat("INPUT_VEH_PASSENGER_ATTACK"), kFly = util::joaat("INPUT_VEH_FLY_ATTACK"), kDrive2 = util::joaat("INPUT_VEH_ATTACK2"), kFly2 = util::joaat("INPUT_VEH_FLY_ATTACK2");
    const auto pressed = [](Hash a) { return yes(PAD::IS_CONTROL_PRESSED(0, a)) || PAD::GET_CONTROL_NORMAL(0, a) > 0.5f; };
    const bool fire = pressed(driver ? kDrive : kRide_) || (!out && (pressed(kFly) || pressed(kDrive2) || pressed(kFly2) || pressed(kDrive)));
    const double dt = std::clamp(now - g_mount.last, 0.0, 0.1);
    g_mount.last = now;
    if (!fire) { g_mount.released = true; g_mount.armed = false; g_mount.debt = 0; return; }
    if (!g_mount.armed && !g_mount.released) return;  // held since before this gun: only a fresh press counts
    g_mount.armed = true;
    g_mount.debt += dt * std::clamp(g_rapidRate ? *g_rapidRate : 20, 5, 60);
    const int shots = std::min(3, int(g_mount.debt));
    if (shots <= 0) return;
    g_mount.debt -= int(g_mount.debt);
    const bool plane = driver && !out && yes(vh::invoke<BOOL>(0x535078529427C5E3ull, game::modelOf(v)));
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = game::rotToDir(plane ? CAM::GET_FINAL_RENDERED_CAM_ROT(2) : CAM::GET_GAMEPLAY_CAM_ROT(2)), at = game::coords(v);
    if (!good(cam) || !good(dir) || !good(at)) return;
    const float ahead = plane || out ? 1.f : 1.5f;
    const Vector3 b = out ? cam : at, from = v3(b.x + dir.x * ahead, b.y + dir.y * ahead, b.z + dir.z * ahead + (plane || out ? 0.f : 1.1f)), aim = plane ? cam : from;
    const Vector3 to = v3(aim.x + dir.x * 500.f, aim.y + dir.y * 500.f, aim.z + dir.z * 500.f);
    for (int i = 0; i < shots; ++i, ++g_carShots) MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY(from, to, 60, TRUE, item, me, TRUE, 300.f, FALSE, v, Entity{});
}

// ======== the rows ========
template <class F> void on(const char* page, const char* after, F rows) {
    int m = -1;
    for (int i = 0, n = ui::menuCount(); i < n && m < 0; ++i) if (!ui::get(i).copies && ui::get(i).title == page) m = i;
    if (m < 0) return util::log("stunts: no page %s", page);
    ui::Menu& p = ui::get(m);
    const size_t had = p.items.size();
    rows(p);
    for (size_t i = 0; i < had; ++i)
        if (p.items[i].label == after || p.items[i].key == after) { std::rotate(p.items.begin() + long(i) + 1, p.items.begin() + long(had), p.items.end()); break; }
}
void findRows() {
    if (!g_solid) if (const ui::Item* i = row("Driving Extras", "Solid Water")) g_solid = i->b;
    if (!g_rapid) if (const ui::Item* i = row("Gun Extras", "Rapid Fire")) g_rapid = i->b;
    if (!g_rapidRate) if (const ui::Item* i = row("Gun Extras", "Rapid Fire Speed")) g_rapidRate = i->i;
}
}  // namespace

void install() {
    util::onPluginUnload([] { barOff(); unload(); });
    on("Driving Extras", "Solid Water", [](ui::Menu& m) {
        m.integer("Water Speed", &g_waterKmh, 20, 150, 10, "%d km/h", "The fastest a car or bike goes on Solid Water.")
            .toggle("Drive Underwater", &g_under, "Cars and bikes drive along the sea bed, and you stay dry inside. Turns Solid Water off.", [] { if (g_under && g_solid) *g_solid = false; }).noSave().exp();
    });
    on("Driving Extras", "High Beams", [](ui::Menu& m) {
        m.toggle("Roof Lights", &g_roof, "The light bar on the roof goes on and off with your high beams, on cars that have one.", [] {
            if (g_roof && roofGroups().empty()) { g_roof = false; util::notify("Roof Lights aren't made for this game version"); }
        });
    });
    on("Driving Extras", "Throw Everyone Out", [](ui::Menu& m) {
        m.list("Jet Blast", &g_jet, {"Off", "Light", "Strong", "Wild"}, "The engines of a running jet blow away what is behind them, and pull in what is in front.").exp();
    });
    findRows();
    util::log("stunts: installed");
}

void tick(double now) {
    static double s_find = 0;
    if ((!g_solid || !g_rapid) && now >= s_find) { s_find = now + 5.0; findRows(); }
    const bool solid = g_solid && *g_solid;
    if (g_under && solid) g_under = false;  // Solid Water was switched on after it
    if (!g_under && g_hook <= 0 && !solid && !g_roof && !g_bar.v.valid() && !(g_rapid && *g_rapid) && g_jet <= 0 && g_j.look == 0) return;  // all off: not one native
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) { if (g_dryAt) letGo(); return; }  // a load: that vehicle's memory may soon be another's
    if (solid || g_ride.on) waterTick(now);
    underTick(now);
    roofTick(now);
    rapidTick(me, now);
    jetTick(me, now);
}

void off() {
    g_under = g_roof = false;
    g_jet = 0;
    g_j = Jets{};
    g_mount = Mounted{};
    ashore();
    hookOut();
    barOff();
}

}  // namespace nocat::ported_stunts
