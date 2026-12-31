// The skybase: a glass hall of two floors on top of a tower in the city, one of the game's own places (ported_skybase_room.inl), with a weapon shop and a
// clothes shop (ported_skybase_shop.inl), a lounge, lifts, and a roof with a range, a helicopter and parachutes to jump with (ported_skybase_fly.inl). Its rows
// are on Fun. The game saves nothing while you are up there or in the air. The way back is to where you were; a jump is a way out too, and then that way back is
// kept for a quarter of an hour. Credits: licenses/ported/skybase.txt.
//
// For several players it would need: the same coordinates (g_base and g_yaw are fixed), the pieces made by everyone for themselves (local props, none
// is the network's), "in the skybase" as one state of a player so that the others build before they arrive, no autosave hold across the session, and the
// shopkeepers local as well. Nothing in the hall itself is random or depends on who made it.
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>
namespace game { const std::vector<Entity>& nocatMade(); int ray(const Vector3& from, const Vector3& to, const Entity& ignore, bool glassStops, Vector3* at, Entity* what); }
namespace game { void nocatObjectMade(const Object& o); }
namespace vspawn { bool nocatObjectBegin(uint64_t key, Vector3 pos, uint64_t holder[4]); int nocatObjectPoll(uint64_t holder[4], Object* out); void nocatObjectDrop(uint64_t holder[4]); }  // several at a time
namespace failsafe { const char* nocatWorldSave(bool on); bool nocatWorldHeld(); void nocatWorldSay(const char* text); }
namespace nocat::modes { bool yes(BOOL b); bool alive(const Ped& p); const char* blocked(); bool loading(); bool begin(const char* name, void (*stop)(const char*)); void ended(); const char* current(); void gone(Entity e); int page(const char* title); }
namespace vsaved { bool nocatOwnModel(uint64_t key); std::string nocatNote(const Vehicle& v); void nocatFit(const Vehicle& v, const std::string& note); }
#if __has_include("ported_zworld.cpp")
namespace relation { bool nocatHold(bool on); }
#else
namespace relation { inline bool nocatHold(bool) { return false; } }
#endif
namespace pads { bool nocatWorldPad(uint32_t hide); bool blockKey(int vk); void testTriggers(bool on, float lt, float rt); }
namespace ui { void nocatFace(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align); float nocatSkyButton(const char* key, bool pad, float x, float cy, float h, float opacity); }
#if __has_include("ported_zworld.cpp")
namespace nocat::ported_zworld { bool on(); }
#else
namespace nocat::ported_zworld { inline bool on() { return false; } }
#endif
#if __has_include("ported_zplace.cpp")
namespace nocat::zplace { bool on(); }
#else
namespace nocat::zplace { inline bool on() { return false; } }
#endif
#if __has_include("ported_survive.cpp")
#include "ported_survive_prompt.h"
namespace nocat::ported_survive { bool on(); }
#else
namespace nocat::ported_survive { inline bool on() { return false; } }
#include <string>
namespace nocat::gameprompt { enum Answer { kOurs, kShown, kDone }; inline Answer hold(double, const std::string&, bool, float) { return kOurs; } inline bool key() { return false; } inline void gone() {} inline bool shown() { return false; } }
#endif
namespace nocat::portalscene { int allowTint(); }  // portalscene.cpp
namespace nocat { void lookAt(float heading, float pitch); }  // aimcam.cpp
extern bool g_unloaded;  // main.cpp
extern HMODULE g_module;
namespace nocat::skybase {
namespace {
using namespace nocat::modes;
constexpr const char* kRowText = "A glass hall on top of the city: a weapon shop, a clothes shop, a lounge, and a roof to jump from. The game saves nothing while you are up there. It stays in the sky until you switch it off.";
constexpr const char* kBackText = "After a jump: back to where you were before the skybase, and to your car. Kept for 15 minutes.";
constexpr double kKept = 900.0;

bool g_on = false, g_going = false, g_leaving = false, g_cancel = false, g_died = false, g_ownSave = false;
Vector3 g_home{};
float g_homeHeading = 0;
Vehicle g_car;           // the one you came from
bool g_carHeld = false;
Vehicle g_carLeft;       // one from the street, held until you have gone away from it
std::string g_carIs;     // its parts and colours
uint64_t g_carKey = 0;
Vector3 g_carAt{};
float g_carHeading = 0;
Vector3 g_carTurn{};
bool g_carAlong = false, g_carSeen = true;
struct Thaw { Vehicle v; Vector3 at{}; uint64_t key = 0; float heading = 0; std::string is; } g_thaw;  // put back while you are far from it: loose as soon as its ground is there
Ped g_body;
int g_lead = -1, g_row = -1, g_caught = 0;
double g_farSince = 0, g_loadSince = 0, g_holdNext = 0, g_holdBad = 0;
struct Gun { uint32_t w, type; int ammo; };
std::vector<Gun> g_guns;
std::string g_refused;
bool g_missionTest = false;  // the lab says a mission began
bool g_floorTest = false;    // the lab says the floor does not hold
int g_offs = 0;              // how often Turn Everything Off came: also before you are on the way

void beat(double more = 0);
struct Steps { double from = 0; void say(const char* what) const; } g_steps;  // every step of the way there is in the log, with its time
void Steps::say(const char* what) const { util::log("skybase: %5.1f s: %s", util::now() - from, what); }
bool nearBy(const Vector3& p);  // in the room or close by it
void pause(double secs) {
    for (const double end = util::now() + secs; util::now() < end;) {
        WAIT(0);
        beat();
    }
}
constexpr bool kOwnShops = true;  // our own building: the two stores, the barber and the tattooist are in
constexpr bool kFloats = true;  // the Skybase floats over the bay; false: the hall on its tower
constexpr bool kOwn = kFloats;  // our own building up there (ported_skybase_own_data.inl, own.py); false: the copy of the tower's hall
bool g_arrived = false;         // you see it: from now on no piece may come or go
int g_afterMade = 0, g_afterGone = 0;
#include "ported_skybase_pool.inl"
#include "ported_skybase_way.inl"
bool flying();
bool loungeBusy();
float big();
uint32_t fade(uint32_t c, float a);
void tell(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align);
#include "ported_skybase_own_places.inl"
#include "ported_skybase_beam.inl"
void parkedTake();  // ported_skybase_parked.inl
#include "ported_skybase_room.inl"
#include "ported_skybase_spots.inl"
#include "ported_skybase_fly.inl"
bool flying() { return g_fly.on; }
bool rangeSpot(double now, const Vector3& at);
#include "ported_skybase_shop.inl"
bool onFloor();
void leaveSoon(const char* what);
#include "ported_skybase_lift.inl"
#include "ported_skybase_looks.inl"
#include "ported_skybase_lounge2.inl"
#include "ported_skybase_range_play.inl"
#include "ported_skybase_cars.inl"
#include "ported_skybase_parked.inl"
#include "ported_skybase_portals.inl"
bool friends();
void savesBack();
const char* savesHold();
Vehicle carThere(const Vector3& at, uint64_t key);
bool enter(std::string* why, int offs);
void refuse(const std::string& why);
#include "ported_skybase_stays.inl"
bool showOwn(const Vehicle& v) { for (const Show& s : g_shows) if (s.v.valid() && s.v == v) return true; return false; }
bool nearBy(const Vector3& p) { return std::hypot(p.x - g_base.x, p.y - g_base.y) < 60.f && std::fabs(p.z - g_base.z) < 60.f; }
bool inRoom(const Vector3& r) { return inShops(r) || inHall(r) || inRange(r) || onRoof(r); }
bool friends() { return GetModuleHandleW(L"vimp.asi") || GetModuleHandleW(L"vimp.dll"); }
#include "ported_skybase_wind.inl"
const char* savesHold() {  // "" when they are held, or why not
    failsafe::nocatWorldSay("Not saved: you are up in the Skybase. The game saves again once you are back down (nocat.menu)");
    const char* no = failsafe::nocatWorldSave(true);
    if (no && *no) failsafe::nocatWorldSay(nullptr);
    return no;
}
void savesBack() { if (g_ownSave) failsafe::nocatWorldSay(nullptr); if (std::exchange(g_ownSave, false) && !ported_zworld::on() && !zplace::on()) failsafe::nocatWorldSave(false); }
// You went off at once and far (a teleport): the game had put your car away before it could come along, and nobody brings you home, where it would be made again.
// It is made again where it stood as soon as you are near there.
struct Lost { Vector3 at{}; float heading = 0; uint64_t key = 0; std::string is; int looked = 0; };
std::vector<Lost> g_lost;
void lostAdd(const Lost& l) {
    for (const Lost& o : g_lost) if (o.key == l.key && game::dist(o.at, l.at) < 1.f) return;
    if (g_lost.size() >= 8) g_lost.erase(g_lost.begin());
    g_lost.push_back(l);
}
void thawLater() {  // nobody waits for it any more, and its ground may be far away: let go there it would fall through, or be put away and gone. So it is looked after when you come near
    if (!g_thaw.key) return;
    if (game::exists(g_thaw.v) && game::dist(game::coords(game::me()), g_thaw.at) < 140.f && yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(g_thaw.v))) loosen(g_thaw.v);
    else lostAdd({g_thaw.at, g_thaw.heading, g_thaw.key, g_thaw.is}), util::log("skybase: your car is looked after when you come near its place");
    g_thaw = {};
}
void lostCar() {
    if (!g_car.valid() || game::exists(g_car) || !g_carKey || showCar(g_car) || carThere(g_carAt, g_carKey).valid()) return;
    if (g_carIs.empty() || vsaved::nocatOwnModel(g_carKey)) return util::notify("Your car is gone%s", g_carIs.empty() ? "" : ": get it back from your garage");  // never two of a registered one
    lostAdd({g_carAt, g_carHeading, g_carKey, g_carIs});
    util::log("skybase: the game has put your car away: it is made again when you come near its place");
}
void lostTick() {
    static bool s_busy = false;
    if (g_lost.empty() || s_busy || g_on || g_going || !game::exists(game::me())) return;
    for (size_t i = 0; i < g_lost.size(); ++i) {
        Lost& l = g_lost[i];
        float z = 0;
        if (game::dist(game::coords(game::me()), l.at) > 140.f || !game::groundZ(game::vec(l.at.x, l.at.y, l.at.z + 1.f), &z)) { l.looked = 0; continue; }
        for (const Vehicle& v : game::nearbyVehicles(170.f, 128)) if (game::modelOf(v) == l.key && game::dist(game::coords(v), l.at) < 3.f) {  // the game made it anew by itself
            loosen(v), g_lost.erase(g_lost.begin() + long(i));
            return util::log("skybase: your car stands there again by itself");
        }
        if (++l.looked < 8) return;
        const Lost it = l;
        g_lost.erase(g_lost.begin() + long(i));
        if (it.is.empty() || vsaved::nocatOwnModel(it.key)) return util::notify("Your car is gone%s", it.is.empty() ? "" : ": get it back from your garage");  // never two of a registered one
        s_busy = jobs::post("Your car", [it] {
            Vehicle v;
            const bool ok = game::loadModel(it.key, 4000) && game::createVehicle(it.key, it.at, it.heading, &v) && game::exists(v);
            game::releaseModel(it.key);
            if (ok) vsaved::nocatFit(v, it.is);
            else util::notify("Your car is gone");
            util::log("skybase: your car %s, %.0f m from you", ok ? "stands where you left it, built from what it was" : "could not be made again", game::dist(game::coords(game::me()), it.at));
            s_busy = false;
        });
        if (!s_busy) g_lost.push_back(it);
        return;
    }
}
void afterEnd() {  // the way back is given up: the car stays where it is, as any other
    thawLater();  // also without a way back: nobody else knows it any more
    if (!std::exchange(g_after.on, false)) return;
    lostCar();
    freeCar();
    letCarGo();
    g_carIs.clear(), g_carKey = 0;
}
void carWatch(double now) {
    static double s_next = 0;
    static int s_gone = 0;
    if (g_on && g_carAlong) carAlong();
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.4;
    if (g_thaw.key && !g_on && !g_going) {
        if (game::dist(game::coords(game::me()), g_thaw.at) < 140.f) {
            const Vehicle v = game::exists(g_thaw.v) ? g_thaw.v : carThere(g_thaw.at, g_thaw.key);
            if (game::exists(v)) { s_gone = 0; if (yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(v))) loosen(v), g_thaw = {}; }
            else if (++s_gone > 8 && !g_after.on) s_gone = 0, thawLater();
            else if (s_gone > 8) s_gone = 0, g_thaw = {}, g_going = jobs::post("Your car", [] { carHome(), freeCar(), g_going = false, g_after.on = false; });  // you walked or drove back yourself
        } else s_gone = 0;
    }
    if (g_after.on && now > g_after.until) afterEnd();
    lostTick();
    if (!g_carLeft.valid()) return;
    if (!game::exists(g_carLeft)) { g_carLeft = Vehicle{}; return; }
    if (!(game::vehicle() == g_carLeft) && game::dist(game::coords(game::me()), game::coords(g_carLeft)) > 250.f) letCarGo();
}
void clean() {  // what is ours up there
    parkedTake();  // first: while the show cars and the helicopter are still known as ours
    padBack();
    portalsGone();
    loungeGone();
    sellersGone(), looksGone();
    rangeGone(), showGone();
    windBack();
    roomGone(), hallBack();
    g_chute = g_warned = g_atRack = false;
}
bool home(std::string* why) {  // to where you were; held there until the ground is loaded
    if (game::dist(game::coords(game::me()), g_home) < 1.f) { ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE); return true; }  // you never left
    teleport::Request r;
    r.to = g_home, r.mode = teleport::Mode::Exact, r.heading = true, r.headingRad = g_homeHeading, r.remember = false, r.quiet = true, r.label = "where you were";
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
    noclip::off();
    if (freecam::active()) freecam::setActive(false);
    if (spooner::active()) spooner::off();
    const Vehicle in = game::vehicle();
    onFoot();
    parkedTake();
    beat(14.0);
    carToPlace();
    thinOut("on your way back"), pause(0.15);
    const teleport::Result got = teleport::land(r);
    if (in.valid() && game::exists(in) && !(in == g_car) && !parkedHas(in) && game::spawnedByKerosene(in)) gone(in);
    const bool ok = got.ok && game::dist(game::coords(game::me()), g_home) < 30.f;
    if (!ok && why) *why = "the way back did not work";
    return ok;
}
bool onFloor() {  // on the floor by the middle, still; the floor has to be there
    const Vector3 at = toWorld(v3(kStandX, kStandY, 1.02f));
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(game::me(), facing(kStandYaw));
    float z = 9;
    for (const double end = util::now() + 3.0; util::now() < end && !(floorAt(kStandX, kStandY, &z) && std::fabs(z) < 0.1f);) pause(0.05);
    if (std::fabs(z) > 0.1f) return false;
    ENTITY::SET_ENTITY_VELOCITY(game::me(), Vector3{});
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
    pause(0.5);
    const float h = toRoom(game::coords(game::me())).z;
    if (h > 0.6f && h < 1.5f) return true;
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    util::log("skybase: the floor did not hold: you are at %.2f", h);
    return false;
}
bool undo(std::string* why) {
    for (const double end = util::now() + 95; util::now() < end && g_down.on && !g_unloaded;) pause(0.1);  // the game is still busy with you
    dark();
    hallBack();  // while it is there around you
    const bool ok = home(why);
    if (!ok && nearBy(game::coords(game::me()))) {  // still there: the floor stays under you
        if (why) *why += "; you are still in the skybase, and it stays";
        thickAgain();
        g_going = g_leaving = g_cancel = false;
        onFloor();
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
        g_fade.in();
        return false;
    }
    if (g_fly.on || g_drove.on) shield(game::me(), false), g_fly = Fly{}, g_drove = Drove{};
    clean();
    if (!g_guns.empty()) gunsBack();
    beat(8.0);
    if (ok) carHome();
    freeCar();
    savesBack();
    g_on = g_going = g_leaving = g_died = false;
    ended();
    g_fade.in();
    return ok;
}
void release(const char* what) {  // you are somewhere else already: the room goes, you stay where you are
    clean();
    carToPlace();
    lostCar();
    savesBack(), freeCar();
    g_guns.clear();
    shield(game::me(), false);
    g_fly = Fly{};
    g_on = g_leaving = g_died = g_down.on = false;
    ended();
    util::log("skybase: %s: gone", what);
}
bool onTower(const Vector3& p) { return kRealHall && std::hypot(p.x - g_base.x, p.y - g_base.y) < 75.f && p.z > 25.f && p.z < g_base.z + 60.f; }  // one of the terraces below, high above the street
void landed(const char* how) {  // after a jump: everything as in any other minute of the game, but the way back is kept
    const double t = util::now() - g_fly.from;
    const bool well = alive(game::me());
    shield(g_fly.p, false);
    util::log("skybase: %s after %.1f s, the parachute %s, at %.0f, %.0f, %.0f", how, t, g_fly.opened ? "was open" : "never opened", game::coords(game::me()).x, game::coords(game::me()).y, game::coords(game::me()).z);
    g_fly = Fly{};
    clean();
    carToPlace();
    savesBack();
    g_guns.clear();
    g_on = g_leaving = g_died = g_down.on = false;
    ended();
    g_after = {true, util::now() + kKept, well && onTower(game::coords(game::me()))};
    if (g_after.tower) util::notify("You're on a terrace of the tower. Jump again, or go back up from here");
    else if (well) util::notify(g_car.valid() || g_thaw.key ? "Back From the Jump on the Fun page takes you to your car" : "Back From the Jump on the Fun page takes you to where you were");
}
void leaveJob();
void leaveSoon(const char* what) {  // from any fiber
    if (!g_on || g_leaving || g_fly.on || showFlies() || looksFirst(what)) return;
    g_leaving = true;
    if (what) util::log("skybase: %s: back to where you were", what);
    if (!jobs::post("Leaving the skybase", [] { leaveJob(); })) g_leaving = false;
}
bool leave(std::string* why) {
    if (!g_on || g_going) { if (why) *why = "you are not there"; return false; }
    g_going = true;
    if (nativeWardrobe::storeUp()) {  // the shop first
        nativeWardrobe::storeShut();
        for (const double end = util::now() + 8.0; nativeWardrobe::storeUp() && util::now() < end;) pause(0.05);
    }
    return undo(why);
}
void leaveJob() {
    if (!g_on || g_going) { g_leaving = false; return; }
    bool other = false;  // a save is loading or the character changes: never carried off in the middle of it; step() sees who and where you are after it
    for (const double end = util::now() + 120; util::now() < end && !g_unloaded && (loadingScreen() || !game::exists(game::me()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()));) other = true, pause(0.1);
    if (other) { g_leaving = false; return; }
    std::string why;
    const bool ok = leave(&why);
    g_leaving = false;
    if (!ok) util::notify("Skybase: %s", why.c_str());
}
void asked(const char* why) {  // the game's side, or another feature of the menu: it has to end
    if (g_going || g_leaving || g_fly.on || showFlies() || g_down.on || g_fade.wanted || !alive(game::me())) return;
    if (loadingScreen() || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return;  // step() looks after both once they are over
    leaveSoon(why ? why : "asked to stop");
}
void catchJob() {  // over the wall or the railing by accident
    noclip::off();
    dark();
    onFoot();
    const bool ok = piecesThere() > 0 && onFloor();
    if (ok) { g_going = false, ++g_caught; g_fade.in(); return; }
    std::string why = "the floor is gone";
    if (!undo(&why)) util::notify("Skybase: %s", why.c_str());
}
bool enter(std::string* why) { return enter(why, g_offs); }
bool enter(std::string* why, int offs) {  // worker fiber. offs: as it was when you asked
    std::string none;
    if (!why) why = &none;
    g_steps.from = util::now();
    if (friends()) { *why = "it is for single player"; return false; }
    if (g_on || g_going) { *why = g_fly.on ? "land first" : "you are there already"; return false; }
    if (ported_zworld::on()) { *why = "end Zombie World first"; return false; }
    if (ported_survive::on()) { *why = "end your Survival run first"; return false; }
    if (zplace::on()) { *why = "leave the zombie city first"; return false; }
    if (const char* mode = current()) { *why = util::fmt("%s is still running: stop it first", mode); return false; }
    if (const char* no = blocked()) { *why = no; return false; }
    if (weatherfix::missionNow() == 1) { *why = "finish the mission first"; return false; }
    if (cutscene()) { *why = "wait until the scene is over"; return false; }
    if (game::ray(game::coords(game::me()), v3(0, 0, 0), game::me(), false, nullptr, nullptr) < 0) { *why = "it needs a newer ViceHook (rays)"; return false; }
    const Vehicle car = g_stay.door ? Vehicle{} : game::vehicle();
    if (car.valid()) {
        if (yes(ENTITY::IS_ENTITY_IN_AIR(car)) || yes(ENTITY::IS_ENTITY_IN_WATER(car)) || game::modelIsBoat(game::modelOf(car))) { *why = "get to solid ground first"; return false; }
        if (ENTITY::GET_ENTITY_SPEED(car) > 3.f) { *why = "stop the car first"; return false; }
    }
    const Ped me = game::me();
    if (!car.valid()) {  // a jump or a curb: that settles by itself
        const auto loose = [&] { return yes(ENTITY::IS_ENTITY_IN_AIR(me)) || yes(PED::IS_PED_SWIMMING(me)) || yes(PED::IS_PED_RAGDOLL(me)); };
        double still = util::now();  // just put down by a teleport you are still sinking, and the game doesn't always call that the air: the place to come back to is the ground
        float z = game::coords(me).z;
        for (const double end = util::now() + 6.0; util::now() < end && util::now() - still < 0.3; pause(0.03)) if (const float is = game::coords(me).z; std::fabs(is - z) > 0.01f || loose()) z = is, still = util::now();
        if (loose()) { *why = yes(PED::IS_PED_SWIMMING(me)) ? "get out of the water first" : "stand on the ground first"; return false; }
        if (const char* no = blocked()) { *why = no; return false; }
    }
    g_cancel = false;
    if (!failsafe::nocatWorldHeld()) {
        const char* no = savesHold();
        for (const double end = util::now() + 8; no && *no && util::now() < end && offs == g_offs;) pause(0.5), no = savesHold();  // it is saving right now
        if (no && *no) { *why = no; return false; }
        g_ownSave = true;
    }
    g_steps.say("you stand still, the saves are held");
    if (offs != g_offs) { savesBack(); *why = "stopped"; return false; }  // Turn Everything Off in the meantime
    if (!begin("Skybase", asked)) { savesBack(); *why = "something else began"; return false; }
    afterEnd();
    g_home = g_stay.door ? g_stay.ground : game::coords(me), g_homeHeading = g_stay.door ? g_stay.groundHeading : game::heading(me);  // in from the roof: back to the last ground you stood on
    g_on = g_going = true;
    g_leaving = g_died = g_down.on = false;
    g_lead = game::lead(), g_body = me;
    g_farSince = g_loadSince = g_holdNext = g_holdBad = 0, g_caught = 0;
    g_guns.clear(), shield(me, false), g_fly = Fly{};
    static bool s_showDone = false, s_beside = false;
    s_showDone = s_beside = false;
    const auto back = [&] {
        g_cancel = true;
        for (const double end = util::now() + 15.0; s_beside && !s_showDone && util::now() < end;) pause(0.03);  // what the other fibers still make would stay behind
        g_steps.say("stopped: back to where you were"); std::string more; undo(&more); g_steps.say(g_ownSave ? "back, the saves are STILL held" : "back, nothing left, the game saves again"); if (!more.empty()) *why += "; " + more; return false; };
    dark();
    if (car.valid()) {  // it stays where it stands, and you come back beside it
        g_car = car, g_carHeld = false;
        g_carIs = vsaved::nocatNote(car), g_carKey = game::modelOf(car), g_carAt = game::coords(car), g_carHeading = game::heading(car), g_carTurn = ENTITY::GET_ENTITY_ROTATION(car, 2), g_carAlong = false, g_thaw = {};
        if (game::streetEntity(car)) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(car, TRUE, TRUE), g_carHeld = !game::spawnedByKerosene(car);  // or the game tidies it up
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, FALSE, TRUE, FALSE);
        if (!onFoot()) { *why = "you did not get out of the car"; g_home = game::coords(game::me()); return back(); }
        const Vector3 mid = game::coords(car);
        for (const float side : {-1.7f, 1.7f, -2.3f, 2.3f}) {
            const Vector3 at = game::offset(car, side, 0.2f, 0.2f);
            float z = 0;
            if (game::ray(v3(mid.x, mid.y, mid.z + 0.2f), at, car, false, nullptr, nullptr) == 1 || !game::groundZ(v3(at.x, at.y, at.z + 0.5f), &z) || std::fabs(z - mid.z) > 2.f) continue;
            g_home = v3(at.x, at.y, z + 1.f), g_homeHeading = game::heading(car);
            game::teleport(game::me(), g_home);
            break;
        }
        if (game::dist(g_home, mid) < 0.9f) g_home = game::coords(game::me());
    }
    const double t0 = util::now();
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    if (!prepare([](float) { beat(14.0); return !g_cancel && alive(game::me()); })) { *why = "stopped"; return back(); }
    g_steps.say("black; up now");
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), toWorld(v3(kStandX, kStandY, 1.02f)), FALSE, FALSE, FALSE, -1.0f);
    carAlong();
    if (!kOwn || kOwnShops) for (Seller& x : g_sellers) sellerIn(x, util::now());
    loungeAsk(), showAsk();
    g_onFirm = kRealHall ? std::function<void()>() : [] { 
        s_beside = aside([] { if (kOwn) portalsBegin(); showIn(); if (!kOwn || kOwnShops) sellersIn(), looksIn(); if (kOwn) portalsIn(); else loungeIn(); s_showDone = true; });
    };  // up there the cars come in while the hall is still being made
    const Built b = build([](float) { beat(14.0); return !g_cancel && alive(game::me()); });
    if (g_cancel) { *why = "stopped"; return back(); }
    if (!b.firm) { util::log("skybase: not without floor and walls:%s", b.missing.c_str()); *why = "the hall did not load: try again in a moment"; return back(); }
    if (!onFloor() || g_floorTest) { *why = "the floor did not hold"; return back(); }
    g_steps.say("the floor holds");
    if (kOwn) g_making2 = true;  // what build() has left goes on from step(), still behind the black; the worker makes no pieces from here on
    if (g_cancel) { *why = "stopped"; return back(); }
    if (kRealHall || !s_beside) {
        s_beside = aside([] { showIn(); s_showDone = true; });
        sellersIn(), looksIn(), loungeIn();
        if (kOwn && s_beside) portalsIn();
    }
    else if (kOwn) loungeIn();  // the guests here while the cars, the staff and the portals come beside it
    if (!s_beside) showIn();
    else {  // it ends by itself, stopped or not; should the game never answer, you still arrive
        for (const double end = util::now() + 20.0; !s_showDone && util::now() < end;) pause(0.03);
        if (!s_showDone) util::log("skybase: the cars, the staff or the portals did not get done in 20 s: up without waiting for them");
    }
    pause(std::max(0.0, 0.8 - (util::now() - g_satAt)));  // the guests sit
    for (const double end = t0 + (kRealHall ? 14.0 : kOwn ? 25.0 : 11.0); !g_restDone && util::now() < end && !g_cancel; pause(0.05)) { beat(5.0); if (!open_(2) && g_making.empty() && g_lending.empty()) break; }  // nothing appears after the black
    if (!s_beside) portalsIn();
    pause(std::max(0.3, 2.0 - (util::now() - t0)));  // the city below settles behind the black
    if (!g_cancel) stayUp();
    util::log("skybase: up after %.1f s, %d of %d pieces", util::now() - t0, int(g_made.size()), b.asked);
    g_making2 = false;
    g_going = false;
    g_arrived = true, g_afterMade = g_afterGone = 0;
    g_fade.in();
    if (g_cancel) leaveSoon("stopped on the way");
    return true;
}
void refuse(const std::string& why) {
    g_refused = why;
    util::log("skybase: not now: %s", why.c_str());
    util::notify("Skybase: %s", why.c_str());
}
void row() {
    g_refused.clear();
    if (g_on) {
        if (g_fly.on || showFlies()) return refuse("land first");
        if (g_going || g_leaving) return;
        ui::close();
        if (g_down.on) return util::notify("You're taken back as soon as you're on your feet");
        g_stay.on = false;  // Leave takes it down; a jump, a car, a flight or a portal leaves it up
        return leaveSoon(nullptr);
    }
    if (g_going) return refuse("one moment");
    ui::close();
    if (!jobs::post("Skybase", [offs = g_offs] { std::string why; if (!enter(&why, offs)) refuse(why.empty() ? "it did not work" : why); })) refuse("the menu is busy: try again in a moment");
}
void offRow() {
    if (g_on || g_going) return g_going || g_fly.on || showFlies() ? refuse("land first") : row();
    if (!g_stay.on) return refuse("it is not in the sky");
    stayOff();
    util::notify("The Skybase is gone");
}
void backJob() {
    if (!g_after.on || g_on) return;
    g_going = true;
    dark();
    std::string why;
    const bool ok = home(&why);
    if (ok) carHome();
    freeCar();
    g_after.on = g_going = false;
    g_fade.in();
    if (!ok) refuse(why);
}
void upJob() {  // from a terrace of the tower: to where you came from, behind the black, and up from there, so that the way down stays the same
    if (!g_after.on || g_on) return;
    g_going = true;
    dark();
    std::string why;
    const bool ok = home(&why);
    if (ok) carHome();
    freeCar();
    g_after = {}, g_going = false;
    if (ok) g_fade.in();  // a black screen counts as "the game is loading", and nothing starts then
    if (ok) for (const double end = util::now() + 8.0; blocked() && util::now() < end;) pause(0.1);  // just put down there: the world is not back yet
    if (ok && enter(&why)) return;
    g_fade.in();
    refuse(why.empty() ? "it did not work" : why);
}
void towerTick(double now) {  // you jumped and came down on the tower: nobody is stuck there, the game's own prompt takes you up again
    static bool s_shown = false;
    const Ped me = game::me();
    const bool here = g_after.on && g_after.tower && !g_on && !g_going && game::exists(me) && alive(me) && onTower(game::coords(me));
    if (here) g_after.until = now + kKept;
    const bool can = here && !game::vehicle().valid() && !yes(ENTITY::IS_ENTITY_IN_AIR(me)) && !loadingScreen() && !cutscene() && !teleport::busy() && !friends() && !current() && !blocked() && !noclip::active() && !freecam::active() && !spooner::active()
        && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    if (!can) { if (std::exchange(s_shown, false)) spotTick(now, 0, ""); return; }
    s_shown = true;
    if (!spotTick(now, 9, "Back Up to the Skybase")) return;
    s_shown = false, padBack();
    if (!jobs::post("Skybase", [] { upJob(); })) refuse("the menu is busy: try again in a moment");
}
void backRow() {
    if (g_fly.on) return refuse("land first");
    if (!g_after.on || g_going) return refuse("there's no jump to come back from");
    if (friends()) return refuse("it is for single player");
    if (ported_zworld::on() || zplace::on() || ported_survive::on() || current()) return refuse("end what is running first");
    if (const char* no = blocked()) return refuse(no);
    ui::close();
    if (!jobs::post("Back From the Jump", [] { backJob(); })) refuse("the menu is busy: try again in a moment");
}
void label() {  // one row, two names. It is still saved and found as "Skybase"
    static int s_was = -1;
    const int is = g_on && !g_fly.on ? 1 : g_stay.on ? 2 : 0;
    if (g_row < 0 || is == s_was) return;
    for (ui::Item& it : ui::get(g_row).items) if (it.key == "Skybase" && it.type == ui::Type::Action) {
        it.label = i18n::tr(is == 1 ? "Leave Skybase" : is ? "Back Up to the Skybase" : "Skybase");
        it.desc = i18n::tr(is == 1 ? "Back to exactly where you were. The Skybase is taken down; jump, drive or take a portal and it stays in the sky." : is ? "It is still in the sky. Up again, and what you left there is where you left it." : kRowText);
        s_was = is;
        return;
    }
}
void saveTick(double now) {
    if (failsafe::nocatWorldHeld()) { g_holdBad = 0; return; }
    if (now < g_holdNext) return;
    g_holdNext = now + 0.25;
    if (const char* no = savesHold(); no && *no) {
        if (!g_holdBad) g_holdBad = now;
        else if (now - g_holdBad > 6.0 && !g_going && !g_fly.on) { g_holdBad = now; util::notify("The game's saves can't be held any more: back from the skybase"); leaveSoon(no); }
        return;
    }
    g_ownSave = true, g_holdBad = 0;
}
}  // namespace
bool on() { return g_on; }
void off() {  // at once, nothing may wait: the menu is being unloaded
    if (!g_on && g_made.empty() && !g_after.on && !g_thaw.key && g_stay.all.empty()) return;
    g_stay.on = false;
    const Ped me = game::me();
    if (g_on && game::exists(me)) {
        if (g_fly.on) { if (chuteState(me) < 1) PED::FORCE_PED_TO_OPEN_PARACHUTE(me); }  // you're on your own from here
        else {
            ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
            if (nearBy(game::coords(me))) {
                if (inCar()) TASK::TASK_LEAVE_ANY_VEHICLE(me, 0, 16), game::teleport(me, g_home);
                STREAMING::REQUEST_COLLISION_AT_COORD(g_home);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, g_home, FALSE, FALSE, FALSE, -1.0f);
                ENTITY::SET_ENTITY_HEADING(me, g_homeHeading);
                ENTITY::SET_ENTITY_VELOCITY(me, Vector3{});
            }
        }
    }
    release("off at once"), stayOffNow(), parkedLoose();
    if (g_thaw.key) { if (game::exists(g_thaw.v)) loosen(g_thaw.v); g_thaw = {}; }  // nobody ticks any more
    g_after.on = false;
    letCarGo();
    g_going = false, g_cancel = true;
    g_fade.in();
}
void soon() {  // Turn Everything Off: the ordinary way back; who is in the air already lands by themselves
    ++g_offs;
    stayOff();
    if (!g_on || g_fly.on || showFlies()) return;
    g_cancel = true;
    if (!g_going) leaveSoon("everything off");
}
// Another save was loaded: a loading screen that is no teleport of ours, and another body after it (down at the hospital it is the same one, and a change of
// character shows none). The cars and the way back noted here belong to the game from before: made again in this one they would be a second car, so they are forgotten.
int g_loads = 0;
void loadWatch(double now) {
    static Ped s_body;
    static double s_seen = 0;
    const Ped me = game::me();
    if (loadingScreen() && !teleport::busy()) { s_seen = now; if (!game::exists(me) || me == s_body) return; }
    if (!game::exists(me)) return;
    const bool other = s_body.valid() && !(s_body == me);
    s_body = me;
    if (!other || s_seen <= 0 || now - s_seen > 3.0 || weatherfix::missionNow() == 1) return;  // a mission may change the character behind a loading screen: no loaded save
    s_seen = 0, ++g_loads;
    if (!g_stay.all.empty()) g_stay.loaded = true;
    const size_t cars = g_lost.size() + g_parked.size() + (g_thaw.key != 0) + g_car.valid();
    g_lost.clear(), g_parked.clear(), g_thaw = {}, g_after = {};
    g_car = g_carLeft = Vehicle{}, g_carHeld = g_carAlong = false, g_carIs.clear(), g_carKey = 0;
    util::log("skybase: another save was loaded: %zu noted cars of the game before it are forgotten", cars);
}
void step(double now) {
    loadWatch(now);
    label();
    nativeWardrobe::storeTick(now);
    g_fade.tick(now);
    carWatch(now);
    lookTick(now), looksTick(now);
    loungeTick(now);
    rangeTick(now), showTick(now);
    windTick(now);
    portalTick(now);
    parkedTick(now);
    stayTick(now);
    takeTick();
    towerTick(now);
    if (!g_on) return;
    if (g_going && g_making2) laterTick(now);
    if (!lightsOwn()) { if (!g_fly.on) lightTick(now); else brightOff(); }
    saveTick(now);
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (g_arrived && !g_making2) {
        const Vector3 p = game::coords(me), r = toRoom(p);
        if (inRoom(r)) { if (!g_thin) g_stoodAt = r; else if (!g_going && !g_leaving && !teleport::busy()) thickAgain(); }
        else if (!g_thin && !g_fly.on && (std::hypot(p.x - g_base.x, p.y - g_base.y) > 300.f || std::fabs(p.z - g_base.z) > 200.f)) thinOut("you are far");
        else if (g_thin && !g_thinAll && (stayFree() < kStayLow || stayOver())) g_thin = false, thinOut("the street needs the room");
    }
    if (g_fly.on) return flyTick(now, me);
    if (showDrove(now, me)) return;  // off the edge in one of the cars
    g_down.tick(now, me);
    if (g_going || g_leaving || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return padBack();
    const Vector3 at = game::coords(me);
    const bool in = nearBy(at);
    const int lead = game::lead();
    if (lead >= 0 && g_lead >= 0 && lead != g_lead) {  // somebody else now: the one you were is taken back, the room goes unless you are in it
        if (game::exists(g_body) && !(g_body == me) && nearBy(game::coords(g_body))) {
            ENTITY::FREEZE_ENTITY_POSITION(g_body, FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_body, g_home, FALSE, FALSE, FALSE, -1.0f);
        }
        g_lead = lead, g_body = me;
        return in ? leaveSoon("another character") : release("another character");
    }
    g_body = me;
    if (!alive(me)) {
        padBack();
        if (!std::exchange(g_died, true)) g_guns = gunsOn(me);
        return;
    }
    if (g_died) {
        if (g_down.on) return;  // the hospital and its scene first
        g_died = false;
        if (in) return g_guns.clear();
        return leaveSoon("you went down");
    }
    if (looksBusy() && !loadingScreen()) return padBack();  // one of the game's own menus has you
    if (loadingScreen() && !teleport::busy()) {
        if (!g_loadSince) g_loadSince = now;
        else if (now - g_loadSince > 1.5) release("the game loaded");
        return;
    }
    g_loadSince = 0;
    if (cutscene()) return in ? void() : release("a scene began");
    if (weatherfix::missionNow() == 1 || g_missionTest) return in ? leaveSoon("a mission began") : release("a mission began");
    if (g_cancel) return leaveSoon("everything off");  // it came while the lift or a catch was still at work
    if (teleport::busy()) return;
    const Vector3 r = toRoom(at);
    const bool free_ = noclip::active() || freecam::active() || spooner::active();
    static Vector3 s_floor{};  // the last place you stood on
    if (inRoom(r) && !yes(ENTITY::IS_ENTITY_IN_AIR(me))) s_floor = r;
    if (inRoom(r) && !free_ && portalWalk(now, me, r)) return;
    if (inRoom(r) && !free_) { g_farSince = 0; shineTick(now); hallTick(now), game::vehicle().valid() ? padBack() : spots(now, r); edgeTick(r); return; }
    static double s_outside = 0;  // since when you stand on the tower itself, close by but not in the base
    const bool stands = in && !free_ && !game::vehicle().valid() && onTower(at) && !yes(ENTITY::IS_ENTITY_IN_AIR(me));
    if (!stands) s_outside = 0;
    else if (s_outside <= 0) s_outside = now;
    if (stands && now - s_outside > 1.0) {  // a ledge or a pergola just below the roof: no jump, but no way back on foot either
        if (!spotTick(now, 9, "Back Up to the Skybase")) return;
        padBack(), s_outside = 0;
        g_going = true;
        if (!jobs::post("Back into the skybase", [] { catchJob(); })) g_going = false;
        return;
    }
    padBack();
    if (in && !free_ && !game::vehicle().valid() && s_floor.z - r.z > 4.f && yes(ENTITY::IS_ENTITY_IN_AIR(me))) {  // off the building: that is a jump
        if (kRealHall || kOwn || atEdge(s_floor) || (s_floor.z > kRoofZ - 1.f && rimAway(r) < 0.f)) return jump(me);
        g_going = true;
        ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
        util::log("skybase: fell at %.1f, %.1f: back inside", r.x, r.y);
        if (!jobs::post("Back into the skybase", [] { catchJob(); })) g_going = false, ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
        return;
    }
    const bool away = std::hypot(at.x - g_base.x, at.y - g_base.y) > 300.f || std::fabs(at.z - g_base.z) > 200.f;
    if (!away) g_farSince = 0;
    else if (!g_farSince) g_farSince = now;
    else if (now - g_farSince > 1.0) release("you left by another way");
}
// One of the game's shop menus turns what the game streams round to its real shop, 5 km off, and what is not ours alone is tidied away at once so far from there:
// up to 450 pieces of the room. So the game looks at you for as long as one is up, and a moment longer.
int g_focusHeld = 0;  // the lab: frames
int g_focusHow = 1;  // 2: the game's own loading of the other place is stopped too
void focusTick() {
    static double s_until = 0;
    static bool s_on = false;
    const double now = util::now();
    const bool up = g_on && !g_going && !g_leaving && !g_fly.on && (looksBusy() || nativeWardrobe::storeUp() || nativeWardrobe::nocatShopUp());
    if (up) s_until = now + 2.0;
    const Ped me = game::me();
    if (g_on && now < s_until && s_until - now < 3.0 && game::exists(me)) {
        STREAMING::SET_FOCUS_ENTITY(me), s_on = true, ++g_focusHeld;
        if (g_focusHow == 2) STREAMING::NEW_LOAD_SCENE_STOP();
        return;
    }
    if (std::exchange(s_on, false)) STREAMING::CLEAR_FOCUS();
}
int g_crowdHow = 3;  // 1 from the menu's tick, 2 from the fiber of its own, 4 the sphere
void crowdTick() {  // every frame: nobody new on foot and few new cars on the streets 160 m below, while you are in the hall or on its roof. Each person and each car keeps one of the
    // game's references: 480 of the 1850, and 300 more parked cars when the barber's menu has the game load the real shop's street
    if (!g_going && (!g_on || toRoom(game::coords(game::me())).z < -2.f)) return;
    PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.35f);
    VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.35f);
    VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.2f);
    if (g_crowdHow & 4) PED::SET_POP_CONTROL_SPHERE_THIS_FRAME(game::coords(game::me()), 1.f, 250.f);  // where they may be made: people, cars
}
void lights() {  // from the fiber of its own, every frame
    if (!g_on || g_made.empty() || !game::exists(game::me())) { if (g_on || !g_stayLamps || !g_stayLamps()) beamsNone(); if (g_bright.held) brightOff(); return; }
    g_lightsAt = util::now();
    if (g_fly.on) return beamsNone(), brightOff();
    beamsStart();
    lightTick(g_lightsAt);
    showLamps(), boostLamps();
    beamsDone();
}
void rows() {
    shopPages();
    g_row = page("Sandbox");
    if (g_row < 0) return util::log("skybase: no page for its rows");
    ui::get(g_row)
        .action("Skybase", kRowText, [] { row(); })
        .action("Skybase Off", "Takes the Skybase out of the sky. A car you left up there comes to you.", [] { offRow(); })
        .action("Back From the Jump", kBackText, [] { backRow(); });
}
}  // namespace nocat::skybase

namespace nocat::ported_skybase {
void lightMain() {  // a fiber of its own
    for (;;) {
        if (!g_unloaded && skybase::g_on && skybase::g_carAlong) skybase::carAlong();  // after the worker in the same frame: a teleport of the menu moved you, and a car a frame behind is put away by the game
        if (!g_unloaded) skybase::lights(), (skybase::g_crowdHow & 2 ? skybase::crowdTick() : void()), skybase::focusTick();
        WAIT(0);
    }
}
template <int N> void sideMain() {
    for (;;) {
        skybase::g_sideAt[N] = util::now();
        if (skybase::g_side[N]) skybase::g_side[N](), skybase::g_side[N] = nullptr;
        WAIT(0);
    }
}
void install() {
    util::onPluginUnload(&skybase::off);
    skybase::rows();
    HMODULE us = nullptr;
    const auto more = reinterpret_cast<void (*)(HMODULE, void (*)())>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "scriptRegisterAdditionalThread")));
    if (more && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&lightMain), &us)) more(us, &lightMain), more(us, &sideMain<0>), more(us, &sideMain<1>);
    else util::log("skybase: no fibers of its own here: its lights go with the menu's frames");
}
void off() { skybase::soon(); }
void tick(double now) {
    skybase::step(now);
    if (skybase::g_crowdHow & 1) skybase::crowdTick();  // the other fiber does it, also while a job of the menu waits
}
}  // namespace nocat::ported_skybase
