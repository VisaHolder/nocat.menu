// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Vehicle > Car Controls and World > Chaos & Extras.
// Everything a switch here changes in the game is remembered with the car it was changed on, and put back once: when the
// switch goes off, when you change car, or by off(). Compiled against 1.0.2.1's natives; the ones marked GUESS below have
// a name from the native list, but what their arguments mean is taken from GTA V / RDR2 and wants a look in game.
#include "seh.h"
#include "kerosene.h"
#include "flightmath.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nocat::ported { void vehicleRows(ui::Menu& m); }
namespace nocat::nearcar { void rows(ui::Menu& m); }
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::extrasn2 { bool flyingUfo(); }
namespace nocat { float frameTime(float wall); }  // aimcam.cpp
namespace nocat {
namespace extrasv {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
constexpr uint64_t kLights = 0x6AD351829D60F5F1ull, kIndicators = 0x1561A233A564614Aull, kEngineOn = 0x3465D18749B305EBull,
                   kDoorOpen = 0x5B98DBEDAAF31C6Dull, kDoorShut = 0xE02F15F695C3DB46ull, kDoorsShut = 0xA4EE0DA55B00329Bull,
                   kDoorBreak = 0x5E39287F699930DFull, kDoorIsOpen = 0xC3856EF8851E6EEBull, kDoorIsBroken = 0xFD52CBFD168644A9ull,
                   kDoorCount = 0x187C68171888220Cull, kLockSet = 0xF8A2AA2669087595ull, kLockGet = 0xB0DB962C379802EBull,
                   kMud = 0x9B34CD75B2EA1B68ull, kWashDecals = 0x4DBA312A4981EA48ull, kLightning = 0xAEF05F7FC9624A4Dull,
                   kTrains = 0x817D5675EEA93911ull, kBoats = 0xB1C924780BB2BB92ull, kFarLights = 0x953D811632D7B1D0ull,
                   kSea = 0x4D39395F74FBE457ull, kIsTrain = 0x3E120E8B03F73707ull, kWaves = 0xD77EC09603574DC0ull,
                   kNoWaves = 0x5D9D3FC0230C96F5ull, kBlastIn = 0x27D3446F29D227B9ull;
bool need(uint64_t native, const char* what) {
    if (game::nativeOk(native)) return true;
    util::notify("%s isn't available in this game build", what);
    return false;
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand()) / float(RAND_MAX); }

// ---- which car ----
Vehicle g_now, g_before;  // the car you're in (or were in last), and the one before it
double g_nextLast = 0;
Vehicle sitting() { const Vehicle v = game::vehicle(); return game::exists(v) ? v : Vehicle{}; }
void noteCar(const Vehicle& v) { if (v.valid() && !(v == g_now)) { g_before = g_now; g_now = v; } }
Vehicle lastCar() {  // the last one that isn't the one you're in
    const Vehicle mine = sitting();
    noteCar(mine);
    const Vehicle games = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    for (const Vehicle& v : {games, g_now, g_before}) if (game::exists(v) && !(v == mine)) return v;
    return Vehicle{};
}
Vehicle target(bool say = true) {  // the car you're in, else your last one while you're near it
    if (const Vehicle v = sitting(); v.valid()) return v;
    const Vehicle v = lastCar();
    if (v.valid() && game::dist(game::coords(v), game::coords(game::me())) < 40.f) return v;
    if (say) util::notify("Get in a vehicle first, or stand near your last one");
    return Vehicle{};
}
bool isTrain(const Entity& v) {  // the whole 64-bit model key, as game.cpp asks about boats
    const uint64_t key = game::modelOf(v);
    return key && game::nativeOk(kIsTrain) && (vh::invoke<uint64_t>(kIsTrain, key) & 0xFF) != 0;
}
int freeSeat(const Vehicle& v) {  // -1 the driver's, then the others; -2 none
    if (yes(VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1))) return -1;
    const int most = std::clamp(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v), 0, 15);
    for (int s = 0; s < most; ++s) if (yes(VEHICLE::IS_VEHICLE_SEAT_FREE(v, s))) return s;
    return -2;
}
// Runs only when you press a row. Hidden vehicles are ones waiting under the map (the Vehicle Gun's).
Vehicle nearest(float within, bool seat) {
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    const Vehicle mine = sitting();
    const Vector3 at = game::coords(game::me());
    std::vector<std::pair<float, Vehicle>> found;
    for (int i = 0; i < n; ++i) {
        if (all[i] == mine || !game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), at);
        if (d <= within) found.push_back({d, all[i]});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& f : found)
        if (yes(ENTITY::IS_ENTITY_VISIBLE(f.second)) && !yes(ENTITY::IS_ENTITY_DEAD(f.second)) && !isTrain(f.second) && (!seat || freeSeat(f.second) != -2)) return f.second;
    return Vehicle{};
}
bool canMove() {
    const Ped me = game::me();
    if (game::exists(me) && !yes(ENTITY::IS_ENTITY_DEAD(me))) return true;
    util::notify("Not while you're dead or loading");
    return false;
}
void getInto(const Vehicle& v) {
    const int seat = freeSeat(v);
    if (seat == -2) return util::notify("Every seat in it is taken");
    if (seat == -1 && vnokey::supported()) vnokey::unlock(v);  // so it starts
    PED::SET_PED_INTO_VEHICLE(game::me(), v, seat);
}
void bring(const Vehicle& v) {
    const Entity me = game::mover();
    Vector3 at = game::offset(me, 0.f, me == game::me() ? 5.f : 9.f, 0.f);
    at.z += 0.3f;
    game::teleport(v, at);
    ENTITY::SET_ENTITY_HEADING(v, game::heading(me));
    ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0, 0, 0));
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE);  // as the Spooner
}

// ---- engine and lock ----
Vehicle g_engineCar, g_lockCar;  // the last car whose engine was stopped / that was locked here, for off()
int g_lockWas = 1;
void engineBack() {
    if (game::exists(g_engineCar)) VEHICLE::SET_VEHICLE_ENGINE_ON(g_engineCar, TRUE, TRUE, FALSE);
    g_engineCar = Vehicle{};
}
void engine(bool on) {
    const Vehicle v = target();
    if (!v.valid() || !need(kEngineOn, "Engine")) return;
    if (!(g_engineCar == v)) engineBack();
    // (car, on, at once, don't start by itself). The last one GUESS: GTA V's; else it starts again because you sit in it.
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, on ? TRUE : FALSE, TRUE, on ? FALSE : TRUE);
    g_engineCar = on ? Vehicle{} : v;
}
void unlockAgain() {
    if (game::exists(g_lockCar)) VEHICLE::SET_VEHICLE_DOORS_LOCKED(g_lockCar, g_lockWas);
    g_lockCar = Vehicle{};
}
void lock(bool on) {
    const Vehicle v = target();
    if (!v.valid() || !need(kLockSet, "Lock")) return;
    if (on) {
        if (!(g_lockCar == v)) {
            unlockAgain();
            g_lockWas = game::nativeOk(kLockGet) ? VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v) : 1;
            g_lockCar = v;
        }
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 2);  // 1 is unlocked (nokey.cpp, seen in game); 2 locked GUESS: GTA V's
    } else {
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 1);
        if (g_lockCar == v) g_lockCar = Vehicle{};
    }
    util::notify(on ? "Locked" : "Unlocked");
}

// ---- doors ----
// GUESS: GTA V's numbers. 0 driver, 1 passenger, 2 and 3 the back ones, 4 hood, 5 trunk; one a car doesn't have is ignored.
constexpr int kDoors = 6;
const char* const kDoorNames[kDoors] = {"Driver's", "Passenger's", "Back Left", "Back Right", "Hood", "Trunk"};
int g_door = 0;
Vehicle doorCar() {
    const Vehicle v = target();
    if (v.valid() && game::nativeOk(kDoorCount) && VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS(v) <= 0) {
        util::notify("This one has no doors");
        return Vehicle{};
    }
    return v;
}
bool doorOpen(const Vehicle& v, int d) { return game::nativeOk(kDoorIsOpen) && yes(VEHICLE::IS_VEHICLE_DOOR_FULLY_OPEN(v, d)); }
bool doorBroken(const Vehicle& v, int d) { return game::nativeOk(kDoorIsBroken) && yes(VEHICLE::_IS_VEHICLE_DOOR_BROKEN(v, d)); }
void openDoor(const Vehicle& v, int d) {
    if (!doorBroken(v, d)) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);  // (car, door, swings loose, at once) GUESS: GTA V's order
}
void openAll() {
    const Vehicle v = doorCar();
    if (!v.valid() || !need(kDoorOpen, "Open Doors")) return;
    for (int d = 0; d < kDoors; ++d) openDoor(v, d);
}
void closeAll() {
    const Vehicle v = doorCar();
    if (v.valid() && need(kDoorsShut, "Close Doors")) VEHICLE::SET_VEHICLE_DOORS_SHUT(v, FALSE);  // (car, at once)
}
void oneDoor() {
    const Vehicle v = doorCar();
    if (!v.valid() || !need(kDoorOpen, "Open Door") || !need(kDoorShut, "Close Door")) return;
    g_door = std::clamp(g_door, 0, kDoors - 1);
    if (doorBroken(v, g_door)) return util::notify("That door is gone");
    if (doorOpen(v, g_door)) VEHICLE::SET_VEHICLE_DOOR_SHUT(v, g_door, FALSE);
    else openDoor(v, g_door);
}
void breakAll() {
    const Vehicle v = doorCar();
    if (!v.valid() || !need(kDoorBreak, "Break Doors Off")) return;
    for (int d = 0; d < kDoors; ++d)
        if (!doorBroken(v, d)) VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, d, FALSE);  // (car, door, delete it) GUESS: FALSE drops it on the road
}

// ---- dirt ----
void dirt(bool filthy) {
    const Vehicle v = target();
    if (!v.valid()) return;
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, filthy ? 15.f : 0.f);  // GUESS: 15 is the most in GTA V (0 is what Repair uses)
    if (game::nativeOk(kMud)) VEHICLE::_SET_VEHICLE_MUD_LEVEL(v, filthy ? 1.f : 0.f);  // GUESS: 0 to 1
    if (!filthy && game::nativeOk(kWashDecals)) GRAPHICS::WASH_DECALS_FROM_VEHICLE(v, 1.f);  // GUESS: how much comes off, 1 all
}

// The switches show how the car really is, whichever car that is now. Only looked at while the menu is open.
bool g_engineOn = true, g_doorsOpen = false, g_locked = false;
double g_syncNext = 0;
void syncSwitches(double now) {
    if (!ui::isOpen() || now < g_syncNext) return;
    g_syncNext = now + 0.5;
    Vehicle v = sitting();
    if (!v.valid()) v = lastCar();
    const bool there = v.valid();
    g_engineOn = !there || !(g_engineCar == v);
    g_locked = there && game::nativeOk(kLockGet) && VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v) >= 2;
    g_doorsOpen = false;
    for (int d = 0; there && d < kDoors && !g_doorsOpen; ++d) g_doorsOpen = !doorBroken(v, d) && doorOpen(v, d);
}

// ---- lights, hazards, invisible: on the car you're in, put back on the one you leave for another ----
int g_lights = 0, g_lightsSet = 0;
bool g_hazard = false, g_invisible = false;
Vehicle g_lightsCar, g_hazardCar, g_hiddenCar;
double g_lightsNext = 0, g_hiddenNext = 0;
void lightsBack() {
    if (g_lightsSet && game::exists(g_lightsCar)) VEHICLE::SET_VEHICLE_LIGHTS(g_lightsCar, 0);
    g_lightsSet = 0;
    g_lightsCar = Vehicle{};
}
void blink(const Vehicle& v, bool on) {
    // GUESS. GTA V's is (car, which side, on); the list here says (car, yes/no, yes/no), maybe (car, left, right). Said in
    // this order, both readings end with both sides on, or both off.
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, on ? FALSE : TRUE, on ? TRUE : FALSE);
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, on ? TRUE : FALSE, on ? TRUE : FALSE);
}
void hazardBack() {
    if (game::exists(g_hazardCar)) blink(g_hazardCar, false);
    g_hazardCar = Vehicle{};
}
void visibleAgain() {
    if (game::exists(g_hiddenCar)) ENTITY::SET_ENTITY_VISIBLE(g_hiddenCar, TRUE);
    g_hiddenCar = Vehicle{};
}
void lookTick(double now, const Vehicle& car) {
    if (!g_lights) {
        if (g_lightsSet) lightsBack();
    } else if (car.valid() && (!(car == g_lightsCar) || g_lightsSet != g_lights || now >= g_lightsNext)) {
        if (!(car == g_lightsCar)) lightsBack();
        VEHICLE::SET_VEHICLE_LIGHTS(car, g_lights);  // GUESS: 0 the game's own, 1 off, 2 on, as GTA V
        g_lightsCar = car;
        g_lightsSet = g_lights;
        g_lightsNext = now + 1.0;
    }
    if (!g_hazard) {
        if (g_hazardCar.valid()) hazardBack();
    } else if (car.valid() && !(car == g_hazardCar)) {
        hazardBack();
        blink(car, true);
        g_hazardCar = car;
    }
    // Seen again as soon as you get out: you'd never find it.
    if (g_hiddenCar.valid() && (!g_invisible || !(car == g_hiddenCar))) { visibleAgain(); g_hiddenNext = 0; }
    if (g_invisible && car.valid() && now >= g_hiddenNext && !extrasn2::flyingUfo()) {  // hiding the UFO's helicopter hides the UFO
        g_hiddenNext = now + 0.5;
        if (yes(ENTITY::IS_ENTITY_VISIBLE(car))) {  // one already hidden by something else isn't ours to show again
            ENTITY::SET_ENTITY_VISIBLE(car, FALSE);
            g_hiddenCar = car;
        }
    }
}

// ---- Flying Car: on the road the game drives it, in the air flightmath.h does ----
// In the air the menu owns the car's rotation and speed; gravity is off, so the game adds no second one. What the game gives back is
// compared with what was sent: far off means it hit something, and the flight goes on with what's left. 
namespace fm = flightmath;
bool g_fly = false;
float g_flyMax = 60.f;  // m/s
Vehicle g_flyCar;       // the one in the air
struct Flying {
    fm::Car body;
    fm::Anchor place;
    fm::V3 sent, sentBefore, at;
    double from = 0, gravity = 0, stuck = 0;
    float space = 0;    // free below its wheels
    bool known = false;
} g_air;
double g_flyLast = 0, g_liftTap = -10, g_liftAsked = 0, g_offGround = 0, g_landed = -10, g_restNext = 0;
float g_rest = 0.6f;    // how high the car's middle is when it stands
bool g_flyLetGo = false;  // the take-off buttons, after a landing
Vehicle g_restCar;
int g_flyKind = 0;      // 0 a car or bike, 1 a boat, 2 one that this isn't for
fm::V3 fv(const Vector3& v) { return {v.x, v.y, v.z}; }
Vector3 gv(const fm::V3& v) { return game::vec(v.x, v.y, v.z); }
fm::V3 worldSpeed(const Entity& e) { return fv(vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE)); }  // GET_ENTITY_SPEED_VECTOR

// The ground or the water below P, seen from OVER above it.
bool floorBelow(const fm::V3& p, float over, const Entity& ignore, float* z) {
    bool got = false;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(p.x, p.y, p.z + over), game::vec(p.x, p.y, p.z - 900.f), 1 | 2 | 16, ignore, 7);  // the world, vehicles, objects
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) == 2 && (hit[0] & 0xFF)) {  // GET_SHAPE_TEST_RESULT
        Vector3 at, n;
        memcpy(&at, end, sizeof at);
        memcpy(&n, normal, sizeof n);
        if (std::isfinite(at.z) && n.z > 0.5f) { *z = at.z; got = true; }
    }
    if (game::nativeOk(kWaves)) {
        alignas(16) float w[4] = {};
        if (yes(WATER::GET_WATER_HEIGHT(game::vec(p.x, p.y, p.z + over), reinterpret_cast<Any>(w))) && std::isfinite(w[0]) && std::fabs(w[0]) < 2000.f) {
            const float level = w[0] + (g_flyKind == 1 ? 0.f : 0.5f);  // a car stays just over it, a boat may sit down on it
            if (!got || level > *z) *z = level;
            got = true;
        }
    }
    return got;
}

void land() {
    if (game::exists(g_flyCar)) ENTITY::SET_ENTITY_HAS_GRAVITY(g_flyCar, TRUE);
    g_flyCar = Vehicle{};
    g_landed = util::now();
    g_flyLetGo = true;
    g_liftAsked = g_offGround = 0;
}
fm::Input flyInput() {
    fm::Input in;
    if (!ui::textInputActive() && !ui::capturingKey()) {
        const auto key = [](int k) { return ui::keyDown(k) ? 1.f : 0.f; };
        in.gas = key('W');
        in.brake = key('S');
        in.x = key('D') - key('A');
        in.up = key(VK_SPACE) - key(VK_CONTROL);
        if (!ui::isOpen()) in.y = key(VK_UP) - key(VK_DOWN);  // open, the arrows are the menu's
    }
    util::Pad pad;
    if (util::padState(&pad)) {
        const float x = float(pad.lx) / 32767.f, y = float(pad.ly) / 32767.f, out = std::hypot(x, y);
        if (out > 0.14f) {
            const float k = std::min(1.f, (out - 0.14f) / 0.82f), fine = k * (0.6f + 0.4f * k) / out;  // finer near the middle
            in.x = x * fine;
            in.y = y * fine;
        }
        in.gas = std::max(in.gas, float(pad.rightTrigger) / 255.f);
        in.brake = std::max(in.brake, float(pad.leftTrigger) / 255.f);
        if (!ui::isOpen()) in.up += ((pad.buttons & 0x0200) ? 1.f : 0.f) - ((pad.buttons & 0x0100) ? 1.f : 0.f);  // RB, LB
    }
    in.up = std::clamp(in.up, -1.f, 1.f);
    return in;
}
void takeOff(double now, const Vehicle& car, const fm::V3& at) {
    static const bool s_unload = util::onPluginUnload(&land);  // a reload in the air: its weight back first
    const fm::V3 nose = fv(game::offset(car, 0.f, 1.f, 0.f)) - at, right = fv(game::offset(car, 1.f, 0.f, 0.f)) - at, top = fv(game::offset(car, 0.f, 0.f, 1.f)) - at;
    g_air = Flying{};
    g_air.body.start(worldSpeed(car), std::atan2(-nose.x, nose.y), std::asin(std::clamp(nose.z, -1.f, 1.f)), std::atan2(-right.z, top.z));
    g_air.sent = g_air.sentBefore = g_air.body.v;
    g_air.at = at;
    g_air.from = g_air.stuck = now;
    g_flyCar = car;
    util::log("flying car: up, at %.1f %.1f %.1f, rest %.2f", at.x, at.y, at.z, g_rest);
    PHYSICS::ACTIVATE_PHYSICS(car);
}
void flyTick(double now, const Vehicle& car) {
    const bool can = g_fly && car.valid() && game::driverSeat() && !yes(ENTITY::IS_ENTITY_DEAD(game::me())) && !yes(ENTITY::IS_ENTITY_DEAD(car)) &&
                     !noclip::active() && !freecam::active() && !spooner::active() && !vautodrive::active() && !teleport::busy() && !extrasn2::flyingUfo();
    if (g_flyCar.valid() && (!can || !(car == g_flyCar))) {
        util::log("flying car: ends: on %d, seat %d, dead %d %d, noclip %d, camera %d %d, auto %d, teleport %d, ufo %d, same car %d", g_fly, game::driverSeat(), yes(ENTITY::IS_ENTITY_DEAD(game::me())), car.valid() && yes(ENTITY::IS_ENTITY_DEAD(car)),
                  noclip::active(), freecam::active(), spooner::active(), vautodrive::active(), teleport::busy(), extrasn2::flyingUfo(), car == g_flyCar);
        land();
    }
    const float wall = float(std::clamp(now - g_flyLast, 0.0, 0.1)), dt = frameTime(wall);  // slow motion slows the flight too
    g_flyLast = now;
    if (!can || wall <= 0.f) return;
    if (!(car == g_restCar)) {
        g_restCar = car;
        g_rest = 0.6f;
        g_restNext = 0;
        const uint64_t model = game::modelOf(car);
        const auto is = [&](uint64_t native) { return game::nativeOk(native) && yes(vh::invoke<BOOL>(native, model)); };
        g_flyKind = is(0x535078529427C5E3ull) || is(0x6241EB3F464A92E9ull) || isTrain(car) ? 2 : game::modelIsBoat(model) ? 1 : 0;  // IS_THIS_MODEL_A_PLANE, _HELI
    }
    if (g_flyKind == 2) return;  // those fly by themselves, or never
    const fm::Input in = flyInput();
    const fm::V3 at = fv(game::coords(car)), real = worldSpeed(car);
    if (!fm::finite(at) || !fm::finite(real)) return;
    const bool wheels = yes(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(car));

    if (!g_flyCar.valid()) {  // the game drives
        const float speed = fm::length(real);
        const bool sits = wheels || (g_flyKind == 1 && yes(ENTITY::IS_ENTITY_IN_WATER(car)));
        if (sits && now >= g_restNext) {
            g_restNext = now + 0.4;
            float z = 0;
            if (floorBelow(at, 0.3f, car, &z) && at.z - z > 0.05f && at.z - z < 3.f) g_rest = at.z - z;
        }
        // RB is the handbrake too: only its second quick press lifts, a long or a single pull never does.
        static bool s_up = false, s_twice = false;
        const bool upNow = in.up > 0.5f;
        if (upNow && !s_up) { s_twice = now - g_liftTap < 0.45; g_liftTap = now; }
        if (!upNow) s_twice = false;
        s_up = upNow;
        const bool twice = upNow && s_twice, asks = twice;
        if (!asks) g_flyLetGo = false;
        if (!asks || g_flyLetGo) g_liftAsked = 0;
        else if (g_liftAsked == 0) g_liftAsked = now;
        if (!(g_liftAsked > 0 && now - g_liftAsked > 0.05)) return;
        takeOff(now, car, at);
    }

    Flying& f = g_air;
    // On its springs it keeps its weight, or they would throw it up.
    if (now >= f.gravity && (!wheels || now - f.from > 0.5)) { f.gravity = now + 0.5; ENTITY::SET_ENTITY_HAS_GRAVITY(car, FALSE); }
    if (fm::length(at - f.at) > 15.f + fm::length(f.sent) * wall * 3.f) { f.body.start({}, f.body.yaw, 0.f, 0.f); f.place.on = false; f.sent = f.sentBefore = {}; }  // put somewhere else
    else if (now - f.from > 0.25) {
        const float off = std::min(fm::length(real - f.sent), fm::length(real - f.sentBefore));
        if (off > std::max(2.5f, fm::length(f.sent) * 0.12f)) { f.body.bumped(real); f.place.on = false; }
    }
    f.at = at;
    fm::Ground g;
    float z = 0;
    const fm::V3 soon = at + f.body.velocity() * g.soon;
    if (floorBelow(at, 0.5f, car, &z)) { g.known = true; g.space = at.z - g_rest - z; }
    if (floorBelow({soon.x, soon.y, at.z}, 3.f, car, &z)) { g.aheadKnown = true; g.ahead = at.z - g_rest - z; }
    f.space = g.space;
    f.known = g.known;
    // Down again: all wheels on it, or as low as it stands, and nothing that wants it up.
    const bool wantsUp = in.up > 0.1f || (in.y < -0.3f && f.body.v.z > 0.5f);
    // The game may still say "on all wheels" from before, high in the air (seen 159 m up): the ground has to be there too.
    const bool onIt = (wheels && (!g.known || g.space < 0.8f)) || (g.known && g.space < 0.06f && f.body.velocity().z < 0.3f && (g_flyKind == 1 || !yes(ENTITY::IS_ENTITY_IN_AIR(car)) || fm::length(f.body.v) < 1.f));
    // Or something keeps it from going lower: a kerb, a wreck under it.
    if (wantsUp || !g.known || g.space > 1.2f || f.sent.z > -0.4f || std::fabs(real.z) > 0.25f || fm::length(real) > 2.f) f.stuck = now;
    if (now - f.from > 1.2 && !wantsUp && (onIt || now - f.stuck > 0.4)) {
        util::log("flying car: down after %.1f s: wheels %d, floor known %d, %.2f m free, stuck %.1f s, real %.2f m/s", now - f.from, wheels, g.known, g.space, now - f.stuck, fm::length(real));
        return land();
    }

    f.body.step(dt, in, g, g_flyMax);
    const bool still = f.body.calm() > 0.97f && std::fabs(in.up) < 0.05f && in.gas < 0.05f && in.brake < 0.05f && f.space > 1.f;
    const fm::V3 v = f.body.velocity() + f.place.hold(at, still, 2.f);
    const float unit = game::rotIsDegrees() ? 0.01745329252f : 1.f;
    ENTITY::SET_ENTITY_ROTATION(car, game::vec(f.body.shownPitch() / unit, f.body.shownRoll() / unit, f.body.yaw / unit), 2, TRUE);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(car, game::vec(0.f, 0.f, 0.f));
    ENTITY::SET_ENTITY_VELOCITY(car, gv(v));
    f.sentBefore = f.sent;
    f.sent = v;
}

// ---- Nuke the Waypoint ----
struct Blast { double at; Vector3 p; float size; bool loud; float shake; };
std::vector<Blast> g_blasts;  // in time order
size_t g_blastNext = 0;
Vector3 g_nukeAt{};
bool g_nuked = false;
double g_nukeAsked = -100;
void nuke() {
    if (g_blastNext < g_blasts.size()) return util::notify("The last one is still going off");
    if (!yes(HUD::IS_WAYPOINT_ACTIVE())) return util::notify("Set a waypoint on the map first");
    Vector3 c = MAP::_GET_WAYPOINT_COORDS();
    if (!std::isfinite(c.x) || !std::isfinite(c.y)) return util::notify("Set a waypoint on the map first");
    const Ped me = game::me();
    if (!game::exists(me)) return;
    float z = 0.f;
    if (game::groundZ(c, &z)) c.z = z;
    else if (!std::isfinite(c.z) || std::fabs(c.z) < 0.01f) return util::notify("Too far away: nothing is loaded there. Get closer first");
    const Vector3 at = game::coords(me);
    const float d = std::hypot(at.x - c.x, at.y - c.y);
    const double now = util::now();
    if (d < 60.f && now - g_nukeAsked > 5.0) {
        g_nukeAsked = now;
        return util::notify("You're %.0f m from it. Press again to do it anyway", d);
    }
    g_nukeAsked = -100;
    g_nukeAt = c;
    g_nuked = true;
    g_blasts.clear();
    g_blastNext = 0;
    for (int i = 0; i < 3; ++i) g_blasts.push_back({now + 0.12 * i, game::vec(c.x, c.y, c.z + 4.f * float(i)), 5.f, i == 0, i == 0 ? 2.5f : 0.f});
    const int count[] = {6, 9, 12};
    for (int r = 0; r < 3; ++r)
        for (int i = 0; i < count[r]; ++i) {
            const float a = 6.2831853f * (float(i) + rnd(-0.3f, 0.3f)) / float(count[r]), out = 11.f * float(r + 1) + rnd(-2.f, 2.f);
            g_blasts.push_back({now + 0.5 + 0.6 * r + 0.5 * double(i) / count[r], game::vec(c.x + std::cos(a) * out, c.y + std::sin(a) * out, c.z), 3.f, i % 3 == 0, i == 0 ? 1.f : 0.f});
        }
    util::notify("Nuked");
}
void nukeTick(double now) {
    for (int n = 0; n < 2 && g_blastNext < g_blasts.size() && g_blasts[g_blastNext].at <= now; ++n) {  // two a frame at most
        Blast b = g_blasts[g_blastNext++];
        const bool middle = g_blastNext <= 3;
        float z = 0.f;
        if (!middle && game::groundZ(b.p, &z) && std::fabs(z - g_nukeAt.z) < 25.f) b.p.z = z;
        FIRE::ADD_EXPLOSION(b.p, middle ? 2 : 0, b.size, b.loud ? TRUE : FALSE, FALSE, b.shake);  // types and order as Sandbox's
    }
    if (g_blastNext >= g_blasts.size()) { g_blasts.clear(); g_blastNext = 0; }
}

// ---- Kill Everyone Near ----
const char* const kRadiusNames[] = {"25 m", "50 m", "100 m", "200 m"};
const float kRadius[] = {25.f, 50.f, 100.f, 200.f};
int g_radius = 1;
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;  // joaat("player_jason"), joaat("player_lucia")
// The living people near you that may die: not you, Jason, Lucia, your bodyguards, or anyone in your car.
std::vector<Ped> victims() {
    static Entity all[1024];
    std::vector<Ped> out;
    const Ped me = game::me(), body = game::basePed();
    if (!game::exists(me)) return out;
    Ped leads[2] = {};
    for (int i = 0; i < 2; ++i)
        if (const Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(i ? kLucia : kJason); pc.valid()) leads[i] = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
    const Vehicle mine = sitting();
    const Vector3 at = game::coords(me);
    const float r = kRadius[std::clamp(g_radius, 0, 3)];
    const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        const Ped p = all[i];
        if (p == me || p == body || p == leads[0] || p == leads[1] || !game::isPed(p) || game::dist(game::coords(p), at) > r) continue;
        if (yes(PED::IS_PED_A_PLAYER(p)) || !yes(PED::IS_PED_HUMAN(p)) || bodyguards::isBodyguard(toHandle(p)) || engine::ped::isKilled(toHandle(p))) continue;
        if (const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p); pc.valid()) {
            const uint32_t who = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc));
            if (who == kJason || who == kLucia) continue;
        }
        if (mine.valid() && PED::GET_VEHICLE_PED_IS_USING(p, FALSE) == mine) continue;
        out.push_back(p);
    }
    return out;
}
void killNear() {
    if (!game::exists(game::me())) return;
    int hit = 0;
    for (const Ped& p : victims())
        if (game::exists(p)) { ENTITY::SET_ENTITY_HEALTH(p, 0, Entity{}, FALSE, FALSE); ++hit; }
    if (hit) util::notify("Killed %d", hit);
    else util::notify("Nobody near you");
}

// ---- trains, boats, lights, sea ----
bool g_noTrains = false, g_noBoats = false, g_dark = false;
bool g_trainsHeld = false, g_boatsHeld = false, g_darkHeld = false;
int g_sea = 0, g_seaHeld = 0;
double g_worldNext = 0;
const char* const kSeaNames[] = {"Game's own", "Calm", "Gentle", "Rough", "Storm"};
// GUESS: how strongly the sea's height is overridden. In GTA V 0 is the game's own, 1 flat calm, and 3 high waves.
const float kSeaStrength[] = {0.f, 1.f, 0.5f, 2.f, 3.f};
void worldTick(double now) {
    if (g_noTrains != g_trainsHeld || g_noBoats != g_boatsHeld || g_dark != g_darkHeld || g_sea != g_seaHeld) g_worldNext = 0;
    if (now < g_worldNext) return;
    g_worldNext = now + 1.0;  // held, in case a script of the game's (or Traffic Density) turns one back
    if (g_noTrains || g_trainsHeld) { VEHICLE::SET_RANDOM_TRAINS(g_noTrains ? FALSE : TRUE); g_trainsHeld = g_noTrains; }
    if (g_noBoats || g_boatsHeld) { VEHICLE::SET_RANDOM_BOATS(g_noBoats ? FALSE : TRUE); g_boatsHeld = g_noBoats; }
    if (g_dark || g_darkHeld) { GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(g_dark ? TRUE : FALSE); g_darkHeld = g_dark; }
    if (g_sea || g_seaHeld) { g_sea = std::clamp(g_sea, 0, 4); MISC::WATER_OVERRIDE_SET_STRENGTH(kSeaStrength[g_sea]); g_seaHeld = g_sea; }
}
// A switch whose native this build doesn't have goes straight back off.
std::function<void()> needs(uint64_t native, bool* b, const char* what) {
    return [native, b, what] { if (*b && !need(native, what)) *b = false; };
}

// How uneven the sea is around you now: the highest wave and the deepest trough against the still water, over 100 m.
bool waves(float* high, float* low, int* spots) {
    if (!game::nativeOk(kWaves) || !game::nativeOk(kNoWaves)) return false;
    const Vector3 c = game::coords(game::me());
    *high = -1e9f;
    *low = 1e9f;
    *spots = 0;
    for (int x = -5; x <= 5; ++x)
        for (int y = -5; y <= 5; ++y) {
            alignas(16) float a[4] = {}, b[4] = {};
            const Vector3 p = game::vec(c.x + 10.f * float(x), c.y + 10.f * float(y), c.z + 5.f);
            if (!yes(WATER::GET_WATER_HEIGHT(p, reinterpret_cast<Any>(a))) || !yes(WATER::GET_WATER_HEIGHT_NO_WAVES(p, reinterpret_cast<Any>(b)))) continue;
            const float d = a[0] - b[0];
            if (!std::isfinite(d) || std::fabs(d) > 50.f) continue;
            *high = std::max(*high, d);
            *low = std::min(*low, d);
            ++*spots;
        }
    return *spots > 0;
}
std::vector<std::string> names(const char* const* first, size_t n) { return std::vector<std::string>(first, first + n); }
}  // namespace
void nocatBring(const Vehicle& v) { bring(v); }  // My Garage: the car itself, not a second one
bool nocatModelNear(const Vector3& at, uint64_t key, float within) {  // one of that model is standing there
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) if (game::exists(all[i]) && game::modelOf(all[i]) == key && game::dist(game::coords(all[i]), at) <= within) return true;
    return false;
}

int buildVehicleMenu() {
    const int id = ui::create("Car Controls", "nocat_car_controls");
    ui::get(id)
        .toggle("Engine", &g_engineOn, "The engine of the car you're in, or your last one if it's near. Off, it stays off until you switch it on here.", [] { engine(g_engineOn); g_syncNext = util::now() + 1.0; })
        .noSave()
        .list("Lights", &g_lights, {"Normal", "Off", "On"}, "Headlights of the car you're in. Normal: the game decides.",
              [] { if (g_lights && !need(kLights, "Lights")) g_lights = 0; })
        .noSave()
        .toggle("Hazard Lights", &g_hazard, "Both indicators blink.", needs(kIndicators, &g_hazard, "Hazard Lights"))
        .noSave()
        .toggle("All Doors Open", &g_doorsOpen, "Every door, the hood and the trunk. Off shuts them all.", [] { if (g_doorsOpen) openAll(); else closeAll(); g_syncNext = util::now() + 2.5; })
        .noSave()
        .list("Which Door", &g_door, names(kDoorNames, kDoors), "The door the next row opens or closes.")
        .noSave()
        .action("Open / Close That Door", "Opens it, or shuts it if it's open.", [] { oneDoor(); })
        .action("Break Doors Off", "Every door falls off. Instant Repair puts them back.", [] { breakAll(); })
        .toggle("Locked", &g_locked, "Locks the car you're in, or your last one if it's near. Off unlocks it.", [] { lock(g_locked); g_syncNext = util::now() + 1.0; })
        .noSave()
        .action("Wash", "Takes the dirt off.", [] { dirt(false); })
        .action("Make Filthy", "As dirty as it gets.", [] { dirt(true); })
        .toggle("Invisible Vehicle", &g_invisible, "Nobody sees the car you're in. It shows again when you get out.")
        .noSave()
        .toggle("Flying Car", &g_fly, "Drive, then press RB twice to lift off. The left stick flies it, RT and LT are gas and brake, RB / LB go up and down.", [] {
            if (g_fly) util::toast("%s", ui::padWords("Press RB twice in a car to lift off").c_str());
        })
        .noSave()
        .real("Flying Speed", &g_flyMax, 10.f, 150.f, 10.f, "%.0f m/s", "The fastest the Flying Car goes.")
        .action("Get Into Nearest Vehicle", "Puts you in the closest one with a free seat, within 150 m.", [] {
            if (!canMove()) return;
            const Vehicle v = nearest(150.f, true);
            if (v.valid()) getInto(v);
            else util::notify("No vehicle with a free seat near you");
        })
        .action("Bring Nearest Vehicle", "Puts the closest one in front of you, whoever is in it too.", [] {
            if (!canMove()) return;
            const Vehicle v = nearest(300.f, false);
            if (v.valid()) bring(v);
            else util::notify("No vehicle near you");
        })
        .action("Get Into Last Vehicle", "Back into the car you were in before.", [] {
            if (!canMove()) return;
            const Vehicle v = lastCar();
            if (!v.valid()) util::notify("Your last vehicle is gone");
            else if (yes(ENTITY::IS_ENTITY_DEAD(v))) util::notify("Your last vehicle is wrecked");
            else getInto(v);
        })
        .action("Bring Last Vehicle", "Puts the car you were in before in front of you.", [] {
            if (!canMove()) return;
            const Vehicle v = lastCar();
            if (v.valid()) bring(v);
            else util::notify("Your last vehicle is gone");
        });
    nearcar::rows(ui::get(id));
    ported::vehicleRows(ui::get(id));
    return id;
}

int buildWorldMenu() {
    const int id = ui::create("Chaos & Extras", "nocat_chaos");
    ui::get(id)
        .action("Nuke the Waypoint", "Blows up everything around your map waypoint. Asks twice if you're close.", [] { nuke(); })
        .action("Kill Everyone Near", "Never you, Jason, Lucia, your bodyguards or your passengers. Mission people die too.", [] { killNear(); })
        .list("Kill Radius", &g_radius, names(kRadiusNames, 4), "How far Kill Everyone Near reaches.")
        .action("Lightning Flash", "One flash of lightning, now.", [] { if (need(kLightning, "Lightning Flash")) MISC::FORCE_LIGHTNING_FLASH(); })
        .toggle("No Trains", &g_noTrains, "No new trains. One already running drives on.", needs(kTrains, &g_noTrains, "No Trains"))
        .noSave()
        .toggle("No Boats", &g_noBoats, "No new boats. Ones already there stay.", needs(kBoats, &g_noBoats, "No Boats"))
        .noSave()
        .toggle("City Lights Out", &g_dark, "The lights of the city far away go dark. See it at night.", needs(kFarLights, &g_dark, "City Lights Out"))
        .noSave()
        .list("Sea", &g_sea, names(kSeaNames, 5), "How high the waves are.", [] { if (g_sea && !need(kSea, "Sea")) g_sea = 0; })
        .noSave();
    return id;
}

void tick(double now) {
    if (now >= g_nextLast) { g_nextLast = now + 0.25; noteCar(sitting()); }
    syncSwitches(now);
    if (g_lights || g_lightsSet || g_hazard || g_hazardCar.valid() || g_invisible || g_hiddenCar.valid() || g_fly || g_flyCar.valid()) {
        const Vehicle car = sitting();
        lookTick(now, car);
        if (g_fly || g_flyCar.valid()) flyTick(now, car);
    }
    if (!g_blasts.empty()) nukeTick(now);
    if (g_noTrains || g_trainsHeld || g_noBoats || g_boatsHeld || g_dark || g_darkHeld || g_sea || g_seaHeld) worldTick(now);
}

void off() {
    g_lights = 0;
    g_hazard = g_invisible = g_fly = false;
    if (g_lightsSet) lightsBack();
    if (g_hazardCar.valid()) hazardBack();
    if (g_hiddenCar.valid()) visibleAgain();
    if (g_flyCar.valid()) land();
    if (g_engineCar.valid()) engineBack();
    if (g_lockCar.valid()) unlockAgain();
    g_blasts.clear();
    g_blastNext = 0;
    g_noTrains = g_noBoats = g_dark = false;
    g_sea = 0;
    g_worldNext = 0;
    worldTick(util::now());
}
bool cityDark() { return g_dark; }  // City Lights Out: for the zombies' storm, when it ends

bool flyingCar() { return g_flyCar.valid(); }

// What the game itself says about the thing a row changes. Engine, lights, hazards, dirt, lightning, trains, boats and the
// city's lights: there's no native that tells, so false.
bool check(const char* label, std::string* what) {
    const std::string s = label ? label : "";
    const Ped me = game::me();
    if (!what || !game::exists(me)) return false;
    const auto any = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (s == c) return true; return false; };
    if (any({"All Doors Open", "Open / Close That Door", "Break Doors Off"})) {
        const bool broke = s == "Break Doors Off";
        const Vehicle v = target(false);
        if (!v.valid() || !game::nativeOk(broke ? kDoorIsBroken : kDoorIsOpen)) return false;
        std::string list;
        for (int d = 0; d < kDoors; ++d)
            if (broke ? doorBroken(v, d) : doorOpen(v, d)) list += (list.empty() ? "" : ", ") + std::string(kDoorNames[d]);
        *what = std::string(broke ? "doors off: " : "doors fully open: ") + (list.empty() ? "none" : list);
        return true;
    }
    if (any({"Locked"})) {
        const Vehicle v = target(false);
        if (!v.valid() || !game::nativeOk(kLockGet)) return false;
        *what = util::fmt("lock status %d", VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v));
        return true;
    }
    if (s == "Invisible Vehicle") {
        const Vehicle v = target(false);
        if (!v.valid()) return false;
        *what = yes(ENTITY::IS_ENTITY_VISIBLE(v)) ? "the car is visible" : "the car is invisible";
        return true;
    }
    if (s == "Flying Car") {
        const Vehicle v = sitting();
        if (!v.valid()) return false;
        *what = util::fmt("%s, height %.1f, %.1f m/s", g_flyCar.valid() ? "flying" : yes(ENTITY::IS_ENTITY_IN_AIR(v)) ? "in the air" : "on the ground", game::coords(v).z, ENTITY::GET_ENTITY_SPEED(v));
        return true;
    }
    if (any({"Get Into Nearest Vehicle", "Get Into Last Vehicle"})) {
        const Vehicle v = sitting();
        const bool in = v.valid() && yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE));
        *what = in ? util::fmt("in vehicle %llX-%llX", (unsigned long long)v.a, (unsigned long long)v.b) : "on foot";
        return true;
    }
    if (any({"Bring Nearest Vehicle", "Bring Last Vehicle"})) {
        const Vehicle v = s == "Bring Last Vehicle" ? lastCar() : nearest(300.f, false);
        if (!v.valid()) return false;
        *what = util::fmt("vehicle %llX-%llX is %.1f m away", (unsigned long long)v.a, (unsigned long long)v.b, game::dist(game::coords(v), game::coords(me)));
        return true;
    }
    if (s == "Kill Everyone Near") { *what = util::fmt("%d people alive in reach", int(victims().size())); return true; }
    if (s == "Nuke the Waypoint") {
        if (!game::nativeOk(kBlastIn)) return false;
        Vector3 c = g_nukeAt;
        if (!g_nuked) {
            if (!yes(HUD::IS_WAYPOINT_ACTIVE())) return false;
            c = MAP::_GET_WAYPOINT_COORDS();
            float z = 0.f;
            if (game::groundZ(c, &z)) c.z = z;
        }
        const bool on = yes(FIRE::IS_EXPLOSION_IN_SPHERE(0, c, 60.f)) || yes(FIRE::IS_EXPLOSION_IN_SPHERE(2, c, 60.f));
        *what = on ? "explosions there" : "no explosion there";
        return true;
    }
    if (s == "Sea") {
        float hi = 0, lo = 0;
        int n = 0;
        if (!waves(&hi, &lo, &n)) return false;
        *what = util::fmt("waves from %.2f to %.2f m over %d spots", lo, hi, n);
        return true;
    }
    return false;
}
}  // namespace extrasv
}  // namespace nocat
