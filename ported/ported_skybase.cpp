// The skybase: a room of our own high over the bay, built from the game's own props (ported_skybase_room.inl), with a weapon shop and a clothes shop
// (ported_skybase_shop.inl), a rack of parachutes and an open edge to jump from (ported_skybase_fly.inl). Its rows are on Fun. The game saves nothing while you are up there or in the air. The way back is to where you were;
// a jump is a way out too, and then that way back is kept for a quarter of an hour. Credits: licenses/ported/skybase.txt.
//
// For several players it would need: the same coordinates (g_base and g_yaw are fixed), the room built by everyone for themselves (local props, none
// is the network's), "in the skybase" as one state of a player so that the others build before they arrive, no autosave hold across the session, and the
// shopkeepers local as well. Nothing in the room itself is random or depends on who built it.
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>
namespace game { const std::vector<Entity>& nocatMade(); int ray(const Vector3& from, const Vector3& to, const Entity& ignore, bool glassStops, Vector3* at, Entity* what); }
namespace failsafe { const char* nocatWorldSave(bool on); bool nocatWorldHeld(); }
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
namespace nocat::ported_survive { bool on(); }
#else
namespace nocat::ported_survive { inline bool on() { return false; } }
#endif
extern bool g_unloaded;  // main.cpp
namespace nocat::skybase {
namespace {
using namespace nocat::modes;
constexpr const char* kRowText = "A clean room high over the bay: a weapon shop, a clothes shop, and parachutes by an open edge. The game saves nothing until you leave.";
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
struct Thaw { Vehicle v; Vector3 at{}; uint64_t key = 0; } g_thaw;  // put back while you are far from it: loose as soon as its ground is there
Ped g_body;
int g_lead = -1, g_row = -1, g_caught = 0;
double g_farSince = 0, g_loadSince = 0, g_holdNext = 0, g_holdBad = 0;
struct Gun { uint32_t w, type; int ammo; };
std::vector<Gun> g_guns;
std::string g_refused;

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
#include "ported_skybase_way.inl"
bool flying();
float big();
uint32_t fade(uint32_t c, float a);
void tell(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align);
#include "ported_skybase_room.inl"
#include "ported_skybase_spots.inl"
#include "ported_skybase_fly.inl"
bool flying() { return g_fly.on; }
#include "ported_skybase_shop.inl"
bool nearBy(const Vector3& p) { return std::hypot(p.x - g_base.x, p.y - g_base.y) < 60.f && std::fabs(p.z - g_base.z) < 60.f; }
bool inRoom(const Vector3& r) { return std::fabs(r.x) < kHalfX + 0.5f && std::fabs(r.y) < kHalfY + 0.4f && r.z > -0.6f && r.z < kHigh; }
bool friends() { return GetModuleHandleW(L"vimp.asi") || GetModuleHandleW(L"vimp.dll"); }
void savesBack() { if (std::exchange(g_ownSave, false) && !ported_zworld::on() && !zplace::on()) failsafe::nocatWorldSave(false); }
void afterEnd() {  // the way back is given up: the car stays where it is, as any other
    if (!std::exchange(g_after.on, false)) return;
    if (g_thaw.key && game::exists(g_thaw.v)) loosen(g_thaw.v);
    g_thaw = {};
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
            else if (++s_gone > 8 && g_after.on) s_gone = 0, g_thaw = {}, g_going = jobs::post("Your car", [] { carHome(), freeCar(), g_going = false, g_after.on = false; });  // you walked or drove back yourself
        } else s_gone = 0;
    }
    if (g_after.on && now > g_after.until) afterEnd();
    if (!g_carLeft.valid()) return;
    if (!game::exists(g_carLeft)) { g_carLeft = Vehicle{}; return; }
    if (!(game::vehicle() == g_carLeft) && game::dist(game::coords(game::me()), game::coords(g_carLeft)) > 250.f) letCarGo();
}
void clean() {  // what is ours up there
    padBack();
    sellersGone();
    roomGone();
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
    beat(14.0);
    carToPlace();
    const teleport::Result got = teleport::land(r);
    if (in.valid() && game::exists(in) && !(in == g_car) && game::spawnedByKerosene(in)) gone(in);
    const bool ok = got.ok && game::dist(game::coords(game::me()), g_home) < 30.f;
    if (!ok && why) *why = "the way back did not work";
    return ok;
}
bool onFloor() {  // on the floor by the middle, still; the floor has to be there
    const Vector3 at = toWorld(v3(kStandX, kStandY, 1.02f));
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(game::me(), facing(180.f));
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
    const bool ok = home(why);
    if (!ok && nearBy(game::coords(game::me()))) {  // still there: the floor stays under you
        if (why) *why += "; you are still in the skybase, and it stays";
        g_going = g_leaving = false;
        onFloor();
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
        g_fade.in();
        return false;
    }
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
    savesBack(), freeCar();
    g_guns.clear();
    shield(game::me(), false);
    g_fly = Fly{};
    g_on = g_leaving = g_died = g_down.on = false;
    ended();
    util::log("skybase: %s: gone", what);
}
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
    g_after = {true, util::now() + kKept};
    if (well) util::notify(g_car.valid() || g_thaw.key ? "Back From the Jump on the Fun page takes you to your car" : "Back From the Jump on the Fun page takes you to where you were");
}
void leaveJob();
void leaveSoon(const char* what) {  // from any fiber
    if (!g_on || g_leaving || g_fly.on) return;
    g_leaving = true;
    if (what) util::log("skybase: %s: back to where you were", what);
    if (!jobs::post("Leaving the skybase", [] { leaveJob(); })) g_leaving = false;
}
bool leave(std::string* why) {
    if (!g_on || g_going) { if (why) *why = "you are not there"; return false; }
    g_going = true;
    return undo(why);
}
void leaveJob() {
    if (!g_on || g_going) { g_leaving = false; return; }
    std::string why;
    const bool ok = leave(&why);
    g_leaving = false;
    if (!ok) util::notify("Skybase: %s", why.c_str());
}
void asked(const char* why) {  // the game's side, or another feature of the menu: it has to end
    if (g_going || g_leaving || g_fly.on || g_down.on || g_fade.wanted || !alive(game::me())) return;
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
bool enter(std::string* why) {  // worker fiber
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
    if (cutscene()) { *why = "wait until the scene is over"; return false; }
    if (game::ray(game::coords(game::me()), v3(0, 0, 0), game::me(), false, nullptr, nullptr) < 0) { *why = "it needs a newer ViceHook (rays)"; return false; }
    const Vehicle car = game::vehicle();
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
        const char* no = failsafe::nocatWorldSave(true);
        for (const double end = util::now() + 8; no && *no && util::now() < end && !g_cancel;) pause(0.5), no = failsafe::nocatWorldSave(true);  // it is saving right now
        if (no && *no) { *why = no; return false; }
        g_ownSave = true;
    }
    g_steps.say("you stand still, the saves are held");
    if (!begin("Skybase", asked)) { savesBack(); *why = "something else began"; return false; }
    afterEnd();
    g_home = game::coords(me), g_homeHeading = game::heading(me);
    g_on = g_going = true;
    g_leaving = g_died = g_down.on = false;
    g_lead = game::lead(), g_body = me;
    g_farSince = g_loadSince = g_holdNext = g_holdBad = 0, g_caught = 0;
    g_guns.clear(), g_fly = Fly{};
    const auto back = [&] { g_steps.say("stopped: back to where you were"); std::string more; undo(&more); g_steps.say(g_ownSave ? "back, the saves are STILL held" : "back, nothing left, the game saves again"); if (!more.empty()) *why += "; " + more; return false; };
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
    g_steps.say("black; up now");
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), toWorld(v3(kStandX, kStandY, 1.02f)), FALSE, FALSE, FALSE, -1.0f);
    carAlong();
    for (Seller& x : g_sellers) sellerIn(x, util::now());
    const Built b = build([](float) { beat(14.0); return !g_cancel && alive(game::me()); });
    if (g_cancel) { *why = "stopped"; return back(); }
    if (!b.firm) { util::log("skybase: not without floor and walls:%s", b.missing.c_str()); *why = "the game did not give the floor and the walls: try again in a moment"; return back(); }
    if (!onFloor()) { *why = "the floor did not hold"; return back(); }
    g_steps.say("the floor holds");
    if (g_cancel) { *why = "stopped"; return back(); }
    sellersIn();
    pause(std::max(0.3, 2.0 - (util::now() - t0)));  // the city below settles behind the black
    util::log("skybase: up after %.1f s, %d of %d pieces", util::now() - t0, b.made, b.asked);
    g_going = false;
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
        if (g_fly.on) return refuse("land first");
        if (g_going || g_leaving) return;
        ui::close();
        if (g_down.on) return util::notify("You're taken back as soon as you're on your feet");
        return leaveSoon(nullptr);
    }
    if (g_going) return refuse("one moment");
    ui::close();
    if (!jobs::post("Skybase", [] { std::string why; if (!enter(&why)) refuse(why.empty() ? "it did not work" : why); })) refuse("the menu is busy: try again in a moment");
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
    const int is = g_on && !g_fly.on;
    if (g_row < 0 || is == s_was) return;
    for (ui::Item& it : ui::get(g_row).items) if (it.key == "Skybase" && it.type == ui::Type::Action) {
        it.label = i18n::tr(is ? "Leave Skybase" : "Skybase");
        it.desc = i18n::tr(is ? "Back to exactly where you were." : kRowText);
        s_was = is;
        return;
    }
}
void saveTick(double now) {
    if (failsafe::nocatWorldHeld()) { g_holdBad = 0; return; }
    if (now < g_holdNext) return;
    g_holdNext = now + 0.25;
    if (const char* no = failsafe::nocatWorldSave(true); no && *no) {
        if (!g_holdBad) g_holdBad = now;
        else if (now - g_holdBad > 6.0 && !g_going && !g_fly.on) { g_holdBad = now; util::notify("The game's saves can't be held any more: back from the skybase"); leaveSoon(no); }
        return;
    }
    g_ownSave = true, g_holdBad = 0;
}
}  // namespace
bool on() { return g_on; }
void off() {  // at once, nothing may wait: the menu is being unloaded
    if (!g_on && g_made.empty() && !g_after.on) return;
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
    release("off at once");
    if (g_thaw.key) { if (game::exists(g_thaw.v)) loosen(g_thaw.v); g_thaw = {}; }  // nobody ticks any more
    g_after.on = false;
    letCarGo();
    g_going = false, g_cancel = true;
    g_fade.in();
}
void soon() {  // Turn Everything Off: the ordinary way back; who is in the air already lands by themselves
    if (!g_on || g_fly.on) return;
    g_cancel = true;
    if (!g_going) leaveSoon("everything off");
}
void step(double now) {
    label();
    g_fade.tick(now);
    carWatch(now);
    lookTick(now);
    if (!g_on) return;
    saveTick(now);
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (g_fly.on) return flyTick(now, me);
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
    if (loadingScreen() && !teleport::busy()) {
        if (!g_loadSince) g_loadSince = now;
        else if (now - g_loadSince > 1.5) release("the game loaded");
        return;
    }
    g_loadSince = 0;
    if (cutscene()) return in ? void() : release("a scene began");
    if (weatherfix::missionNow() == 1) return in ? leaveSoon("a mission began") : release("a mission began");
    if (teleport::busy()) return;
    const Vector3 r = toRoom(at);
    const bool free_ = noclip::active() || freecam::active() || spooner::active();
    static Vector3 s_floor{};  // the last place you stood on
    if (inRoom(r) && !yes(ENTITY::IS_ENTITY_IN_AIR(me))) s_floor = r;
    if (inRoom(r) && !free_) { g_farSince = 0; shineTick(now); captions(r); spots(now, r); edgeTick(r); return; }
    padBack();
    if (in && !free_ && !game::vehicle().valid() && r.z < -0.4f) {  // below the floor: off the open edge that is a jump, anywhere else an accident
        const bool wanted = atEdge(s_floor, 3.0f) || (g_chute && s_floor.y > kHalfY - 1.5f && r.y > kHalfY);
        if (wanted) return jump(me);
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
void rows() {
    shopPages();
    g_row = page("Sandbox");
    if (g_row < 0) return util::log("skybase: no page for its rows");
    ui::get(g_row)
        .action("Skybase", kRowText, [] { row(); })
        .action("Back From the Jump", kBackText, [] { backRow(); });
}
}  // namespace nocat::skybase

namespace nocat::ported_skybase {
void install() { util::onPluginUnload(&skybase::off); skybase::rows(); }
void off() { skybase::soon(); }
void tick(double now) { skybase::step(now); }
}  // namespace nocat::ported_skybase
