// Speed Bomb and Ride Swap (World > Game Modes) and Midas Touch (Sandbox > More Fun).
//   XS, XyraL, 41f57da (MIT)   github.com/XyraL/XS-GTA6-PS5   menu/pages/originals/speed_bomb.cpp, ride_swap.cpp, midas.cpp, vehicle/paints.cpp
// The licence is in licenses/ported/funbits.txt. Left out: nothing of these three; its other modes that pay cash aren't here.
// Ours: your own cars (My Garage, or registered in the game) are never blown up, swapped, deleted or painted; the new car keeps the old one's
// height, slope, speed and passengers; paint comes back when Midas Touch goes off.
#include "kerosene.h"
#include "seh.h"
#include "powershare.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <utility>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool alive(const Ped& p);
bool begin(const char* name, void (*stop)(const char*));
void ended();
const char* current();
void gone(Entity e);
int page(const char* title);
void bar(const std::string& s, uint32_t edge);
}  // namespace nocat::modes
namespace vsaved { bool nocatYours(const Vehicle& v, double age); bool nocatOwnModel(uint64_t key); }  // vehsaved.cpp (in src/)
namespace speedometer { int nocatUnits(); }                          // 0 mph, 1 km/h, 2 m/s

namespace nocat::ported_funbits {
using namespace nocat::modes;
namespace {
constexpr uint32_t kRed = 0xFF4D5EFFu;

float kmh(const Vehicle& v) { const float s = ENTITY::GET_ENTITY_SPEED(v); return std::isfinite(s) ? s * 3.6f : 0.f; }
std::string speedText(float k) {
    const int u = speedometer::nocatUnits();
    return util::fmt("%d %s", int(std::lround(u == 0 ? k * 0.6213712f : u == 2 ? k / 3.6f : k)), u == 0 ? "mph" : u == 2 ? "m/s" : "km/h");
}
std::string clock(double s) { const int n = std::max(0, int(s)); return util::fmt("%d:%02d", n / 60, n % 60); }
bool yours(const Vehicle& v, double age = 5.0) {
    return vsaved::nocatYours(v, age);
}
bool model(uint64_t native, uint64_t key) { return yes(vh::invoke<BOOL>(native, key)); }  // the whole key: the SDK's own wrappers drop the high half
bool isTrain(uint64_t key) { return model(0x3E120E8B03F73707ull, key); }
bool onRoad(uint64_t key) {  // cars, trucks and motorbikes
    for (const uint64_t is : {0xD7CA5AE9D45F5198ull, 0x535078529427C5E3ull, 0x6241EB3F464A92E9ull, 0xA48BC4EA86630383ull})  // BICYCLE, PLANE, HELI, BOAT
        if (model(is, key)) return false;
    return !isTrain(key);
}
int population(const Entity& e) { return int(ENTITY::GET_ENTITY_POPULATION_TYPE(e)); }
// Why this car is left alone; nullptr: it is the street's, or this menu made it. Asked again right before a car goes.
const char* kept(const Vehicle& v, double age = 5.0) {
    if (powershare::theirs(v)) return "This one is somebody else's";
    if (yours(v, age)) return "Your own cars are left alone: take another one";
    const int pop = population(v);
    if (!game::spawnedByKerosene(v) && (pop < 1 || pop > 6)) return "The game needs this one: take another one";
    return nullptr;
}

// Every car these three take away goes through here. fresh: made a moment ago by Ride Swap and not shown yet.
bool takeAway(const Vehicle& v, const char* why, bool fresh = false) {
    if (!game::exists(v)) return true;
    if (const char* no = fresh ? nullptr : kept(v, 0.0)) {  // asked anew: it may have become yours a second ago
        util::log("funbits: not taken away (%s): %s", why, no);
        return false;
    }
    util::log("funbits: a car goes: %s", why);
    gone(v);
    return true;
}

#include "ported_funbits_modes.inl"
#include "ported_funbits_midas.inl"

bool g_rows = false, g_midasRows = false;
void rows() {
    if (const int at = g_rows ? -1 : page("Game Modes"); at >= 0) {
        g_rows = true;
        ui::get(at)
            .toggle("Speed Bomb", &bomb::g_want, "Get up to speed and stay there. Too slow for too long and it blows up with you in it. With God Mode you live.", bomb::toggle).noSave()
            .integer("Bomb Speed", &bomb::g_limit, 30, 250, 10, "%d km/h", "How fast you have to stay.").val([] { return speedText(float(bomb::g_limit)); })
            .integer("Bomb Timer", &bomb::g_fuse, 1, 15, 1, "%d s", "How long you can be too slow.")
            .toggle("Ride Swap", &ride::g_want, "Your car turns into another one again and again, at the same speed. Never one of your own cars.", ride::toggle).noSave()
            .integer("New Car Every", &ride::g_every, 5, 120, 5, "%d s", "How long you keep each car.", [] { ride::g_left = std::min(ride::g_left, double(ride::g_every)); });
    }
    if (const int at = g_midasRows ? -1 : page("More Fun"); at >= 0) {
        g_midasRows = true;
        ui::get(at)
            .toggle("Midas Touch", &midas::g_on, "Every car you get into turns to shiny metal, never your own ones. Their paint comes back when it's off.").noSave()
            .list("Midas Metal", &midas::g_metal, midas::names(), "What the cars turn to.", midas::again)
            .toggle("Midas Cars Near You", &midas::g_near, "Cars you come close to turn too.");
    }
}
bool g_there = false;  // one of these ran in the world
}  // namespace

void off() {
    if (!g_there) { bomb::g_want = ride::g_want = midas::g_on = false; return; }
    bomb::stop(nullptr);
    ride::stop(nullptr);
    ride::settle();
    midas::off();
    bomb::unshield();
}
void install() {
    rows();
    if (!g_rows || !g_midasRows) util::log("funbits: a page isn't there yet, its rows come with the first frame");
    util::onPluginUnload([] { off(); });
}
void tick(double now) {
    if (!g_rows || !g_midasRows) { rows(); if (g_rows && g_midasRows) ui::refresh(); }
    static double s_last = 0;
    const double dt = std::clamp(now - s_last, 0.0, 0.1);
    s_last = now;
    if (!bomb::any() && !ride::any() && !midas::any()) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    g_there = true;
    bomb::tick(now, dt, me);
    ride::tick(now, dt, me);
    midas::tick(now, me);
}

}  // namespace nocat::ported_funbits
