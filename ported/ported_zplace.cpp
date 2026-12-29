// The zombie city: the game has a small city for its own zombie arcade game, in shared_minigame000.rpf (the map files are called sea_cargo_02_survivor_city).
// It lies in the ordinary world, over the open sea south of the map, with its streets at a height of 150 m, and is not loaded as a rule. The game's data
// has one switch for it, a group of map states with two of them, "inactive" and "openworld"; the second one brings the four map parts, their layer and the
// arcade game's content. Neither that game's script nor its rules are started here. Nobody is spawned: that is for Zombie World (zplace.h).
// Its rows are on Fun. The way back is always to where you were; the game saves nothing meanwhile.
// What such a place is ordered and given back with: Epilogue VI. Credits: licenses/ported/zplace.txt.
#include "kerosene.h"
#include "ported_zplace.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
namespace game { const std::vector<Entity>& nocatMade(); int ray(const Vector3& from, const Vector3& to, const Entity& ignore, bool glassStops, Vector3* at, Entity* what); }  // 1 something, 0 nothing, below 0 no answer
namespace failsafe { const char* nocatWorldSave(bool on); bool nocatWorldHeld(); const char* nocatDontSave(bool on); bool nocatDontSaving(); }
namespace nocat::modes { bool yes(BOOL b); bool alive(const Ped& p); const char* blocked(); bool loading(); const char* current(); float rnd(float lo, float hi); void gone(Entity e); int page(const char* title); }
namespace nocat::ported_zworld { bool on(); void off(); bool clockHeld(); bool canMove(); bool clockRan(); void moveIn(); bool firstPlace(Vector3* at, float* heading); bool wayHome(); void homeDone(bool there); }  // it may come along into the city; then the way home is where it began
#if __has_include("ported_zworld.h")
#include "ported_zworld.h"
#endif
#ifndef ZWORLD_STREETS  // without it, or an older one: the streets fill by themselves later
namespace nocat::ported_zworld { inline void streetsAhead() {} inline int streetsFill(int, double) { return 0; } inline int streetsCount(float, int*) { return 0; } }
#endif
namespace vsaved { bool nocatYours(const Vehicle& v, double age); bool nocatOwnModel(uint64_t key); std::string nocatNote(const Vehicle& v); void nocatFit(const Vehicle& v, const std::string& note); }
namespace world { void clockBack(); }
namespace relation { bool nocatHold(bool on); }  // In src/: Jason and Lucia's relationship stands still
namespace weather { void stormStep(const char* id, float seconds); void stormLook(); void stormDone(); bool storming(); bool owned(); void nocatKeepSky(uint32_t was, float seconds); bool nocatHeld(); bool nocatTaken(uint32_t mine); void nocatSkyNow(const char* id); }
namespace nocat::ported_power { bool nightPicture(); }
extern bool g_unloaded;  // main.cpp
namespace nocat::zplace {
namespace {
using namespace nocat::modes;
constexpr uint64_t kIs = 0xD27A19DCD53DA5DBull, kOrder = 0xEB259A73699446F5ull, kGive = 0xE52EA7D1124F58AFull, kPending = 0x6D433D5A67282592ull;
constexpr uint64_t kLoad = 0x7191C011FD1040FDull, kLoaded = 0x7A6B9C85D0AEC247ull, kUnload = 0xB0584804833510A0ull;  // an arcade game's content
constexpr uint32_t kGroup = 0x1B905343u, kOpen = 0x24FA5B00u, kShut = 0xB6152EC3u;  // "openworld", "inactive"
constexpr uint32_t kMaps[] = {0xA9DCC92Eu, 0x90FC976Eu, 0x9EBF32F3u, 0x2155381Du};
constexpr uint32_t kPack = 0xF890D7BEu, kItem = 0x95746484u;  // americasminigame000, arcade_survivor
constexpr float kMidX = 2209.5f, kMidY = -6570.5f, kHalfX = 191.f, kHalfY = 154.f, kFloor = 150.f;  // the shape in the game's data that belongs to the switch
constexpr const char* kRowText = "An empty city of its own, far out over the sea, at night and in the fog. The game saves nothing until you leave.";
struct Place { const char* name; float x, y, low, high, top; bool sky; float search; };  // low, high: where its floor is; top: rays start here, under the roof
constexpr Place kPlaces[kSpots] = {{"streets", 2200.f, -6600.f, 148.5f, 152.f, 158.f, true, 60.f}, {"garage", 2069.f, -6583.f, 149.f, 151.5f, 152.6f, false, 7.f}, {"roof", 2317.5f, -6543.f, 187.f, 192.f, 196.f, true, 10.f}};

bool g_on = false, g_asked = false, g_ownContent = false, g_ownSave = false, g_going = false;
bool g_dontToo = false;  // Don't Save as a second hold while Zombie World is on out there: its end lets go of the one it shares with this file
int g_caught = 0;         // over the edge and back on the street
std::string g_refused;    // why the row did nothing, the last time
bool g_leaving = false, g_cancel = false, g_died = false;
Vector3 g_home{};
float g_homeHeading = 0;
Vehicle g_car;           // the one you came from, kept where it stands
bool g_carHeld = false;
Vehicle g_carLeft;       // one from the street, held until you have gone away from it: let go beside you, the game may tidy it up
std::string g_carIs;     // its parts and colours
uint64_t g_carKey = 0;
Vector3 g_carAt{};
float g_carHeading = 0;
Vector3 g_carTurn{};
bool g_carAlong = false, g_carSeen = true;  // it came along, out of sight; it was visible before
struct Thaw { Vehicle v; Vector3 at{}; uint64_t key = 0; } g_thaw;  // put back while you are far from it: loose as soon as its ground is there
bool g_theirs = false;   // Zombie World took you home, and looks after the car itself
Ped g_body;
int g_lead = -1, g_spot = 0, g_row = -1;
double g_lowSince = 0, g_farSince = 0, g_loadSince = 0, g_holdNext = 0, g_holdBad = 0;
struct Gun { uint32_t w, type; int ammo; };
std::vector<Gun> g_guns;  // as you went down
std::vector<Vector3> g_streets;

uint32_t us() { static const uint32_t k = util::joaat("nocatzplace"); return k; }
uint32_t state() { return game::nativeOk(kIs) ? vh::invoke<Hash>(kIs, int(kGroup)) : 0u; }
bool pending() { return game::nativeOk(kPending) && yes(vh::invoke<BOOL>(kPending, Hash(kGroup), BOOL(FALSE))); }
void beat(double more = 0);
void pause(double secs) {
    for (const double end = util::now() + secs; util::now() < end;) {
        WAIT(0);
        beat();
    }
}
void order() {
    g_asked = true;
    vh::invoke<void>(kOrder, int(us()), int(kGroup), int(kOpen), 20000, BOOL(TRUE), BOOL(FALSE), 0.f, 0);
}
void fogOff();
void giveBack() {
    fogOff();
    if (g_asked && game::nativeOk(kGive)) vh::invoke<void>(kGive, int(us()), int(kGroup), BOOL(TRUE));
    if (g_ownContent && game::nativeOk(kUnload)) vh::invoke<BOOL>(kUnload, int(kPack), int(kItem), int(us()));
    g_asked = g_ownContent = false;
}
void savesBack() {
    if (std::exchange(g_ownSave, false) && !ported_zworld::on()) failsafe::nocatWorldSave(false);  // else it lets go itself, at its end
    if (std::exchange(g_dontToo, false)) failsafe::nocatDontSave(false);
}
// The black screen is the game's own fade, one for each name that asks for it: only the one who asked can take it back. So ours always goes again
// (at the latest by tick), and another's, as the game's at the hospital, is waited for and never cut short (Down).
struct Fade {
    static constexpr uint32_t kOurs = 0x5D3A7730u;
    bool wanted = false, told = false;
    double since = 0, beat = 0, gone = 0, next = 0, last = 0;  // beat: the job behind it was still at work; last: how long the latest one took
    void light(int ms) { CAM::_0x4CEEDCC24AA10604(int(kOurs), ms, 0); }
    void out() { if (!std::exchange(wanted, true)) since = beat = util::now(), gone = 0, CAM::_0xF9D89F596FC8A650(int(kOurs), 350, 0, 0, 0, FALSE, 0, 0); }
    void in() {
        if (!std::exchange(wanted, false)) return;
        light(600);
        gone = util::now(), next = gone + 1.5, last = gone - since, told = false;
        util::log("zplace: the screen was black for %.1f s", last);
    }
    void tick(double now) {
        if (wanted && (now - beat > 6.0 || now - since > 45.0)) util::log("zplace: the screen was black too long (%.1f s, last sign of work %.1f s ago): the picture again", now - since, now - beat), in();
        if (wanted || gone <= 0 || now < next) return;
        next = now + 2.0;
        const bool black = yes(CAM::IS_SCREEN_FADED_OUT());
        if (black && now - gone < 60.0) {  // somebody else's, then
            light(0);
            if (!std::exchange(told, true)) util::log("zplace: still black %.1f s after ours went: a scene %d, a loading screen %d, a switch %d, you alive %d", now - gone, yes(AUDIO::_0x5729033625EDA6F2()), yes(vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull)), yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()), alive(game::me()));
            return;
        }
        if (told) util::log("zplace: %s %.1f s after ours went", black ? "STILL black" : "the picture is there", now - gone);
        gone = 0;
    }
} g_fade;
void beat(double more) { g_fade.beat = std::max(g_fade.beat, util::now() + more); }  // more: what comes next doesn't say so for so long
void dark() {  // black before anything jumps
    g_fade.out();
    for (const double end = util::now() + 1.5; util::now() < end && !yes(CAM::IS_SCREEN_FADED_OUT());) pause(0.03);
}
bool cutscene() { constexpr uint64_t k = 0x5729033625EDA6F2ull; return game::nativeOk(k) && yes(vh::invoke<BOOL>(k)); }
bool loadingScreen() { constexpr uint64_t k = 0x6F9A64F38E2B40A7ull; return game::nativeOk(k) && yes(vh::invoke<BOOL>(k)); }
bool friends() { return GetModuleHandleW(L"vimp.asi") || GetModuleHandleW(L"vimp.dll"); }  // a multiplayer mod
// You went down. The game takes you to a hospital, shows you there for some seconds, goes black again and plays a scene of its own; only after that is
// it done with you. Taking you away before that scene left the screen black. Seen from step(), waited for in undo().
struct Down {
    bool on = false, scene = false;
    double at = 0, up = 0;
    void tick(double now, const Ped& me) {
        if (!alive(me)) { on = true, scene = false, at = now, up = 0; return; }
        if (!on) return;
        const bool playing = cutscene(), frozen = yes(ENTITY::_IS_ENTITY_FROZEN(me));
        if (playing && !std::exchange(scene, true)) util::log("zplace: the game's scene at the hospital, %.1f s after you went down: it is left alone", now - at);
        if (playing || loading() || loadingScreen() || yes(CAM::IS_SCREEN_FADING_OUT())) up = 0;
        else if (up <= 0) up = now;
        const Vector3 p = game::coords(me);
        const bool here = std::fabs(p.x - kMidX) < kHalfX + 60.f && std::fabs(p.y - kMidY) < kHalfY + 60.f && p.z > 100.f;  // somebody got you up again right there
        const double need = here ? 2.0 : scene ? 1.5 : frozen ? 20.0 : 8.0;
        if ((up > 0 && now - up > need) || now - at > 90.0) {
            util::log("zplace: up again %.1f s after you went down (%s)", now - at, here ? "in the city" : scene ? "the scene is over" : up > 0 ? "no scene came" : "waited long enough");
            on = false;
        }
    }
} g_down;
// Far from you the game puts a car away and makes it anew when you come back: another handle, and whatever knew the old one has lost it. So your car comes
// along: frozen, unseen and touching nothing, 40 m under you. Its place at home is where it stood, to the centimetre.
void loosen(const Vehicle& v) {
    ENTITY::SET_ENTITY_COLLISION(v, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(v, g_carSeen);
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
}
void carAlong() {  // in the same frame as you, and again whenever you have got far from it
    if (!g_car.valid() || !game::exists(g_car) || game::vehicle() == g_car) return;
    const Vector3 you = game::coords(game::me());
    if (g_carAlong && game::dist(you, game::coords(g_car)) < 120.f) return;
    if (!g_carAlong) {
        if (game::dist(you, g_carAt) < 200.f) return;  // you haven't gone anywhere
        g_carAlong = true, g_carSeen = yes(ENTITY::IS_ENTITY_VISIBLE(g_car));
        ENTITY::SET_ENTITY_VISIBLE(g_car, FALSE);
        ENTITY::SET_ENTITY_COLLISION(g_car, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(g_car, TRUE);
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_car, game::vec(you.x, you.y, you.z - 40.f), FALSE, FALSE, FALSE, -1.0f);
}
void carToPlace() {  // still frozen: its ground may not be there yet
    if (!std::exchange(g_carAlong, false) || !game::exists(g_car)) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_car, g_carAt, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(g_car, g_carTurn, 2, TRUE);
    g_thaw = {g_car, g_carAt, g_carKey};
}
// What differs between two notes of a car. The nitrous part is not his: Unlimited Nitrous puts it on as you sit in it and takes it off as you get out.
std::string partsDiffer(const std::string& was, const std::string& is) {
    const std::vector<std::string> a = util::split(was, '|'), b = util::split(is, '|');
    if (a.size() < 8 || b.size() < 8) return was.empty() ? "" : "its parts could not be read";
    const auto nitrous = [](const std::string& p) { return p == "587B20F4" || p == "1B6F6504"; };
    const auto list = [](const std::string& s) { std::vector<std::string> v; for (const std::string& x : util::split(s, ',')) if (!util::trim(x).empty()) v.push_back(util::trim(x)); return v; };
    std::string out;
    int n = 0;
    const auto add = [&](const std::string& t) { if (++n <= 10) out += (out.empty() ? "" : ", ") + t; };
    if (a[3] != b[3]) add("kit " + a[3] + " is " + b[3]);
    const std::vector<std::string> sa = list(a[6]), sb = list(b[6]), pa = list(a[7]), pb = list(b[7]);
    for (const std::string& x : sa) {
        const size_t k = x.find(':');
        if (k == std::string::npos || std::find(sb.begin(), sb.end(), x) != sb.end()) continue;
        std::string now = "nothing";
        for (const std::string& y : sb) if (y.compare(0, k + 1, x, 0, k + 1) == 0) now = y.substr(k + 1);
        if (!nitrous(x.substr(k + 1)) && !nitrous(now)) add("slot " + x.substr(0, k) + ": " + x.substr(k + 1) + " is " + now);
    }
    for (const std::string& x : pa) if (!nitrous(x) && std::find(pb.begin(), pb.end(), x) == pb.end()) add("part " + x + " is missing");
    return n > 10 ? out + util::fmt(" and %d more", n - 10) : out;
}
std::string noPreset(const std::string& note) {  // for a car that stands there: only what is missing, its version is on already
    std::string out;
    const std::vector<std::string> f = util::split(note, '|');
    for (size_t i = 0; i < f.size(); ++i) out += (i ? "|" : "") + (i == 4 ? std::string("00000000") : f[i]);
    return out;
}
void letCarGo() {
    Entity ref = std::exchange(g_carLeft, Vehicle{});
    if (game::exists(ref)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void freeCar() {
    const Vehicle v = std::exchange(g_car, Vehicle{});
    if (!std::exchange(g_carHeld, false) || !game::exists(v)) return;
    if (!(g_carLeft == v)) letCarGo();
    g_carLeft = v;
}
Vehicle carThere(const Vector3& at, uint64_t key);
void carTick(double now) {
    static double s_next = 0, s_thaw = 0;
    if (g_on && g_carAlong) carAlong();
    if (g_thaw.key && !g_on && (now >= s_thaw || s_thaw - now > 2.0)) {
        s_thaw = now + 0.3;
        if (game::dist(game::coords(game::me()), g_thaw.at) < 150.f) {
            const Vehicle v = game::exists(g_thaw.v) ? g_thaw.v : carThere(g_thaw.at, g_thaw.key);
            if (game::exists(v) && yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(v))) loosen(v), g_thaw = {};
        }
    }
    if (!g_carLeft.valid() || (now < s_next && s_next - now < 3.0)) return;
    s_next = now + 1.0;
    if (!game::exists(g_carLeft)) { g_carLeft = Vehicle{}; return; }
    if (!(game::vehicle() == g_carLeft) && game::dist(game::coords(game::me()), game::coords(g_carLeft)) > 250.f) letCarGo();
}
Vehicle carThere(const Vector3& at, uint64_t key) {  // the same car under a new handle
    for (const Vehicle& v : game::nearbyVehicles(60.f, 64)) if (game::modelOf(v) == key && game::dist(game::coords(v), at) < 3.f) return v;
    return Vehicle{};
}
void carHome() {  // at home again, behind the black: your car stands where you left it, as you left it. Worker fiber
    if (!g_car.valid()) return;
    Vehicle same{};
    for (const double end = util::now() + 1.0;; pause(0.1)) {
        if (game::exists(g_car)) { same = g_car; break; }
        if (same = carThere(g_carAt, g_carKey); same.valid() || util::now() > end) break;
    }
    if (same.valid()) {
        for (const double end = util::now() + 3.0; util::now() < end && !yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(same));) pause(0.05);
        if (g_thaw.key) loosen(same), g_thaw = {};
        const bool other = !(same == g_car);
        if (other) {  // the menu goes on with it as the car it made
            for (Entity& e : const_cast<std::vector<Entity>&>(game::nocatMade())) if (e == g_car) e = same;
            g_car = same, g_carHeld = false;
        }
        if (g_theirs) return;
        std::string differs = partsDiffer(g_carIs, vsaved::nocatNote(same));
        util::log("zplace: your car is there%s, %.2f m from its place; parts and colours: %s", other ? ", under a new handle" : "", game::dist(game::coords(same), g_carAt), differs.empty() ? "as they were" : differs.c_str());
        if (differs.empty() || g_carIs.empty()) return;
        beat(6.0);
        vsaved::nocatFit(same, noPreset(g_carIs));
        pause(0.3);
        differs = partsDiffer(g_carIs, vsaved::nocatNote(same));
        return util::log("zplace: put back on it: %s", differs.empty() ? "everything" : ("not all: " + differs).c_str());
    }
    g_thaw = {};
    if (g_theirs) return;
    if (g_carIs.empty() || vsaved::nocatOwnModel(g_carKey)) {  // never two of a registered one
        util::log("zplace: your car is gone%s", g_carIs.empty() ? "" : ": it is one of your registered cars");
        return util::notify("Your car is gone%s", g_carIs.empty() ? "" : ": get it back from your garage");
    }
    Vehicle v;
    const bool ok = game::loadModel(g_carKey, 4000) && game::createVehicle(g_carKey, g_carAt, g_carHeading, &v) && game::exists(v);
    game::releaseModel(g_carKey);
    if (ok) vsaved::nocatFit(v, g_carIs), g_car = v, g_carHeld = false;
    util::log("zplace: the game had taken your car away: %s", ok ? "it stands there again, built from what it was" : "it could not be made again");
    if (!ok) util::notify("Your car is gone");
}
// ---- night ----
// An hour and one of the game's own weathers, and nothing else: no light or colour value is touched (those blink). Each is set once and then only looked
// at; the clock stands. The street lights are the city's own and stay on. The hour or the weather you pick in the menu stays.
struct Hour { int hour, minute; const char* weather; };
constexpr Hour kNight = {22, 30, "am_veryfoggy"};
// The thickest of the game's fogs lies on the sea and thins out upwards: 150 m up, where these streets are, little of it is left. For this very city the
// game has a fog of its own that starts at 170 m, as thick as the other is down there, with no light or colour in it. It is set once, by the game's own
// call for that, and looked at twice a second: put on again only when nothing is there any more, and somebody else's is left alone.
constexpr uint32_t kFogHigh = 0x83B7F2CAu;  // ARCADE_SUR_1_FogHigh
struct Fog {
    uint32_t which = kFogHigh;
    int index = -1, again = 0;
    bool on = false, other = false;
    double at = 0;
    void set(double now) {
        constexpr uint64_t k = 0x0B7E27F3006D85F6ull;  // SET_TRANSITION_TIMECYCLE_MODIFIER
        if (!which || !game::nativeOk(k)) return;
        vh::invoke<void>(k, which, 0.f);
        GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(1.f);
        index = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX(), at = now;
        if (!std::exchange(on, true)) util::log("zplace: the city's own fog %08X is on, index %d", which, index);
    }
    void tick(bool want, double now) {
        const int is = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
        if (on && is != -1 && is != index && now - at < 1.5) index = is;  // it says so a moment later
        if (!want) return off();
        if (is == -1) {
            if (nocat::ported_power::nightPicture() || (on && now - at < 1.0)) return;
            if (on && ++again <= 8) util::log("zplace: the city's fog again: the game had dropped it");
            other = false;
            return set(now);
        }
        if (is != index && !std::exchange(other, true)) util::log("zplace: something else has the picture (index %d): the city's fog waits", is);
    }
    void off() {
        if (!std::exchange(on, false)) return;
        if (index != -1 && GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == index) GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
        index = -1, again = 0, other = false;
    }
} g_fog;
struct Night {
    bool on = false, owned = false, ran = true, aside = false, end = false;  // aside: Zombie World holds a mood of its own; end: over as soon as that is
    int hour = 0, minute = 0, second = 0, atHour = 0, atMinute = 0, again = 0;
    uint32_t was = 0, seen = 0;
    const char* weather = kNight.weather;
    double calm = 0, setAt = 0, look = 0, asideAt = 0;
    Vector3 at{}, last{};
} g_night;
uint32_t g_skyWas = 0;                 // the weather from before, held for a few of the game's hours: its plan would jump to another at once
double g_skyLook = 0, g_skyFree = 0;
bool g_clockRuns = true;
int clockNow() { return CLOCK::GET_CLOCK_HOURS() * 3600 + CLOCK::GET_CLOCK_MINUTES() * 60 + CLOCK::GET_CLOCK_SECONDS(); }
void skyEnd() { if (std::exchange(g_skyWas, 0u) && weather::storming()) weather::stormDone(); }
void clockTo(int hour, int minute) {
    g_night.atHour = hour, g_night.atMinute = minute, g_night.calm = util::now() + 1.0;
    CLOCK::SET_CLOCK_TIME(hour, minute, 0, FALSE);
    CLOCK::PAUSE_CLOCK(TRUE, FALSE);
}
void fogOff() { g_fog.off(); }
void fogTick(double now) {  // only up there, and only with that weather
    const Vector3 at = game::coords(game::me());
    const bool here = g_on && std::fabs(at.x - kMidX) < 700.f && std::fabs(at.y - kMidY) < 700.f && at.z > 100.f;
    g_fog.tick(here && g_night.on && !g_night.aside && util::joaat(g_night.weather) == util::joaat(kNight.weather) && !weather::nocatTaken(util::joaat(kNight.weather)), now);
}
void nightSet(const Hour& h) {
    clockTo(h.hour, h.minute);
    g_night.weather = h.weather, g_night.seen = 0, g_night.setAt = util::now(), g_night.at = g_night.last = game::coords(game::me());
    weather::nocatSkyNow(h.weather);  // at once, with the clouds: it's done behind the black
    fogTick(util::now());
}
// The game takes the clock's jump to the night and back for hours apart and lowers the two's relationship: it stands still from before the first jump
// until the clock has run again for a moment. Zombie World uses the same hold: whoever ends last lets go.
double g_loveFree = 0;  // when to let go; 0: not ours
bool g_love = false;
void loveHold() {
    g_love = true, g_loveFree = 0;
    static bool s_said = false;
    if (!relation::nocatHold(true) && !s_said) s_said = true, util::log("zplace: the two's relationship can't be held here");
}
void loveFree(bool now) {
    if (!g_love || ported_zworld::clockHeld()) return;
    if (!now) { g_loveFree = util::now() + 3.0; return; }
    g_love = false, g_loveFree = 0;
    relation::nocatHold(false);
}
void nightOn() {
    loveHold();
    if (!g_night.on) {
        const uint32_t was = g_skyWas ? g_skyWas : MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        skyEnd();
        g_night = {};
        g_night.on = true, g_night.ran = g_clockRuns, g_night.owned = weather::owned(), g_night.was = was;
        g_night.hour = CLOCK::GET_CLOCK_HOURS(), g_night.minute = CLOCK::GET_CLOCK_MINUTES(), g_night.second = CLOCK::GET_CLOCK_SECONDS();
        util::log("zplace: night: it was %02d:%02d, the clock %s, weather %08X%s", g_night.hour, g_night.minute, g_night.ran ? "running" : "standing", was, g_night.owned ? " (yours)" : "");
    }
    g_night.end = false;
    if (ported_zworld::clockHeld()) { g_night.aside = true; return; }  // its own mood is on
    nightSet(kNight);
}
void nightBack(bool theirs) {  // theirs: a mission, a scene or a loaded save has its own hour and sky; ours only lets go
    if (!g_night.on) return;
    if (!theirs && ported_zworld::clockHeld()) { g_night.aside = g_night.end = true; return; }  // it puts back what it found, and that is our night: after it, then
    const Night n = g_night;
    g_night = {};
    if (!theirs) CLOCK::SET_CLOCK_TIME(n.hour, n.minute, n.second, FALSE);
    if (theirs || n.ran) world::clockBack();
    loveFree(false);
    if (weather::nocatTaken(util::joaat(n.weather))) return;  // you picked another: it stays
    if (theirs || n.owned) return weather::stormDone();       // yours from before comes back by itself
    weather::nocatKeepSky(n.was, 0.f);
    g_skyWas = n.was, g_skyLook = util::now() + 1.5, g_skyFree = util::now() + 240.0;
}
void nightTick(double now) {
    if (g_skyWas) {
        const bool theirs = weatherfix::missionNow() == 1;
        if (!weather::storming() || weather::nocatTaken(g_skyWas)) g_skyWas = 0;  // you picked one
        else if (g_skyLook > 0 && now >= g_skyLook) g_skyLook = 0, weather::stormLook();
        if (g_skyWas && (theirs || now >= g_skyFree)) skyEnd();
    }
    static double s_next = 0;
    static int s_clock = -1;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.5;
    if (g_love) {
        if (g_night.on) loveHold();  // also after Zombie World has let go
        else if (ported_zworld::clockHeld()) g_loveFree = 0;
        else if (!g_loveFree) g_loveFree = now + 3.0;
        else if (now >= g_loveFree) loveFree(true);
    }
    const int c = clockNow();
    if (!g_night.on) { if (s_clock >= 0) g_clockRuns = c != s_clock; s_clock = c; return; }
    s_clock = -1;
    Night& n = g_night;
    if (ported_zworld::clockHeld()) { n.aside = true, n.asideAt = now; return; }
    if (n.aside) {  // its mood is over: the night again, once it has let go of the sky
        if (weather::storming() && now - n.asideAt < 4.0) return;
        if (n.end) return nightBack(false);
        n.aside = false;
        if (weather::nocatTaken(0)) return n.setAt > 0 ? clockTo(n.atHour, n.atMinute) : clockTo(kNight.hour, kNight.minute);
        return nightSet(kNight);
    }
    const Ped me = game::me();
    if (g_going || loading() || loadingScreen() || teleport::busy() || !alive(me) || yes(CAM::IS_SCREEN_FADING_OUT())) n.calm = now + 4.0;
    const int m = c / 60, at = n.atHour * 60 + n.atMinute, d = std::abs(m - at), off_ = std::min(d, 1440 - d);
    if (off_ > 3 && now >= n.calm) {
        util::log("zplace: the clock was set to %02d:%02d: it stands there now", m / 60, m % 60);
        n.atHour = m / 60, n.atMinute = m % 60;
        CLOCK::PAUSE_CLOCK(TRUE, FALSE);
    } else if (off_) clockTo(n.atHour, n.atMinute);
    // The sky: asked for again only when the game has put its own back, as after a jump.
    if (weather::nocatTaken(util::joaat(n.weather))) return;
    const Vector3 you = game::coords(me);
    const bool jumped = game::dist(you, std::exchange(n.last, you)) > 130.f;
    const uint32_t next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(), ask = util::joaat(n.weather);
    if (now - n.setAt < 1.5 || teleport::busy()) return;
    if (!n.seen && weather::nocatHeld()) n.seen = next;
    if (!jumped && weather::storming() && weather::nocatHeld() && (next == ask || next == n.seen) && game::dist(you, n.at) < 500.f) return;
    if (now - n.setAt < 4.0) return;
    if (++n.again <= 8) util::log("zplace: the night's weather again: the game had %08X", next);
    n.setAt = now, n.at = you, n.seen = 0;
    weather::nocatSkyNow(n.weather);
}
bool inCar() { return yes(PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE)); }
bool onFoot() {  // out of whatever you sit in. Clearing your tasks does not do it for you, only for others: so one way after the other. Worker fiber
    const Vehicle v = game::vehicle();
    if (!v.valid() && !inCar()) return true;
    const double t0 = util::now();
    static const char* const k[] = {"put beside it", "told to be out at once", "told to get out", "tasks cleared"};
    for (int i = 0; i < 4; ++i) {
        const Ped me = game::me();
        if (i == 0) game::teleport(me, game::exists(v) ? game::offset(v, -1.9f, 0.2f, 0.3f) : game::coords(me));
        else if (i < 3) TASK::TASK_LEAVE_ANY_VEHICLE(me, 0, i == 1 ? 16 : 0);
        else TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
        for (const double end = util::now() + (i == 2 ? 3.5 : 0.8); util::now() < end && inCar();) pause(0.05);
        if (inCar()) continue;
        for (const double end = util::now() + 0.5; util::now() < end && game::vehicle().valid();) pause(0.05);
        util::log("zplace: out of the vehicle after %.1f s: %s", util::now() - t0, k[i]);
        return true;
    }
    util::log("zplace: you did not get out of the vehicle in %.1f s", util::now() - t0);
    return false;
}
std::vector<Gun> gunsOn(const Ped& p) {
    std::vector<Gun> out;
    for (const uint32_t w : weapons::carriedList(p)) { const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w); out.push_back({w, type, type ? WEAPON::GET_PED_AMMO_BY_TYPE(p, type) : 0}); }
    return out;
}
void gunsBack() {  // what the hospital kept. Only ever adds
    const std::vector<Gun> had = std::exchange(g_guns, {});
    const Ped me = game::me();
    const std::vector<uint32_t> now = weapons::carriedList(me);
    int n = 0;
    for (const Gun& g : had) if (std::find(now.begin(), now.end(), g.w) == now.end()) ++n, weapons::giveTo(me, g.w);
    if (n) pause(0.2);
    for (const Gun& g : had) if (g.type && g.ammo > 0 && WEAPON::GET_PED_AMMO_BY_TYPE(me, g.type) < g.ammo) WEAPON::SET_PED_AMMO_BY_TYPE(me, g.type, g.ammo, 0);
    if (n) util::log("zplace: %d of %zu guns were missing after you went down and are back", n, had.size());
}
bool inside(const Vector3& p) { return std::fabs(p.x - kMidX) < kHalfX + 60.f && std::fabs(p.y - kMidY) < kHalfY + 60.f && p.z > 100.f; }
bool floorAt(const Place& p, float x, float y, float* z) {
    float from = p.top;
    Entity skip = game::me();
    for (int i = 0; i < 5 && from > p.low; ++i) {
        Vector3 at;
        Entity what;
        if (game::ray(game::vec(x, y, from), game::vec(x, y, p.low - 1.f), skip, false, &at, &what) != 1 || at.z < p.low) return false;
        if (what.valid() && yes(ENTITY::IS_ENTITY_A_PED(what))) { from = at.z + 0.02f, skip = what; if (i > 1) from -= 0.3f; continue; }  // someone stands there: the floor is below them
        if (at.z > p.high) { from = at.z - 0.15f; continue; }  // an awning, a wire, a sign
        if (what.valid() && !yes(ENTITY::IS_ENTITY_AN_OBJECT(what))) return false;  // on a car
        *z = at.z;
        return true;
    }
    return false;
}
// Somewhere to stand: a floor, nothing close by, and in the streets the open sky. The one with the most room, from the middle outwards.
bool stand(const Place& p, Vector3* out, float* room) {
    float best = 0.9f;
    for (float r = 0; r <= p.search; r += p.search / 8.f) for (int k = 0; k < (r > 0 ? 10 : 1); ++k) {
        const float a = float(k) * 0.6283f + r, x = p.x + std::cos(a) * r, y = p.y + std::sin(a) * r;
        float z;
        if (!floorAt(p, x, y, &z)) continue;
        const Vector3 body = game::vec(x, y, z + 1.f);
        if (p.sky && game::ray(body, game::vec(x, y, z + 45.f), game::me(), false, nullptr, nullptr) == 1) continue;
        float clear = 9.f;
        for (int i = 0; i < 8 && clear > best; ++i) {
            const float b = float(i) * 0.7854f;
            Vector3 hit;
            if (game::ray(body, game::vec(x + std::cos(b) * 9.f, y + std::sin(b) * 9.f, z + 1.f), game::me(), false, &hit, nullptr) == 1) clear = std::min(clear, std::hypot(hit.x - x, hit.y - y));
        }
        if (clear > best) best = clear, *out = game::vec(x, y, z);
        if (best >= (p.sky ? 6.f : 2.5f)) { *room = best; return true; }
    }
    *room = best;
    return best > 0.9f;
}
bool home(std::string* why) {  // to where you were; held there until the ground is loaded
    g_theirs = false;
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
    carToPlace();  // first: it must not be alone out there for a moment
    const bool theirs = g_theirs = ported_zworld::wayHome();  // with the car you sat in and all
    teleport::Result got{};
    if (!theirs) got = teleport::land(r);
    if (g_theirs) carHome();
    if (in.valid() && game::exists(in) && !(in == g_car) && game::spawnedByKerosene(in)) gone(in);  // it would drop into the sea
    const bool ok = (theirs || got.ok) && game::dist(game::coords(game::me()), g_home) < 30.f;
    if (!ok && why) *why = "the way back did not work";
    return ok;
}
bool undo(std::string* why) {
    for (const double end = util::now() + 95; util::now() < end && g_down.on && !g_unloaded;) pause(0.1);  // the game is still busy with you
    dark();
    STREAMING::NEW_LOAD_SCENE_STOP();
    STREAMING::CLEAR_FOCUS();
    const bool ok = home(why);
    if (!ok && inside(game::coords(game::me()))) {  // still there: the floor stays under you
        if (why) *why += "; you are still in the zombie city, and it stays";
        g_going = g_leaving = false;
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
        g_fade.in();
        return false;
    }
    nightBack(weatherfix::missionNow() == 1);
    giveBack();
    for (const double end = util::now() + 6; util::now() < end && (state() == kOpen || pending());) pause(0.1);
    if (!g_guns.empty()) gunsBack();
    beat(8.0);
    if (ok && !g_theirs) carHome();
    savesBack();
    freeCar();
    g_streets.clear();
    g_on = g_going = g_leaving = g_died = false;
    ported_zworld::homeDone(true);
    g_fade.in();
    return ok;
}
void release(const char* what, bool theirs = false) {  // you are somewhere else already: the place goes, you stay where you are
    nightBack(theirs);
    carToPlace();
    giveBack(), savesBack(), freeCar();
    g_streets.clear(), g_guns.clear();
    g_on = g_leaving = g_died = g_down.on = false;
    ported_zworld::homeDone(false);
    util::log("zplace: %s: unloaded", what);
}
// Onto a free piece of floor there. false: nothing holds you there (you are held in the air, or still where you were). Worker fiber
bool settle(const Place& p, std::string* why) {
    const double t0 = util::now();
    // You stay where you are until there is a floor over there; only if none shows from here do you go and wait, held in the air.
    const Vector3 there = game::vec(p.x, p.y, (p.low + p.high) * 0.5f + 1.f);
    STREAMING::SET_FOCUS_POS_AND_VEL(there, Vector3{});
    STREAMING::NEW_LOAD_SCENE_START_SPHERE(there, 200.f, 0);
    Vector3 feet{};
    float room = 0;
    bool found = false, went = false;
    const double t1 = util::now();
    while (util::now() - t1 < 10.0) {
        STREAMING::REQUEST_COLLISION_AT_COORD(there);
        if (g_cancel || !alive(game::me())) break;
        if (!went && util::now() - t1 > 3.5) {
            went = true;
            ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), game::vec(p.x, p.y, p.top), FALSE, FALSE, FALSE, -1.0f);
            carAlong();
        }
        if (stand(p, &feet, &room) && (yes(STREAMING::IS_LOAD_SCENE_LOADED()) || util::now() - t1 > 6.0)) { found = true; break; }
        pause(0.25);
    }
    STREAMING::NEW_LOAD_SCENE_STOP();
    STREAMING::CLEAR_FOCUS();
    if (!found) { *why = g_cancel ? std::string("stopped") : util::fmt("no floor in the %s after 10 s", p.name); return false; }
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    game::teleport(game::me(), game::vec(feet.x, feet.y, feet.z + 0.05f));
    carAlong();
    for (const double end = util::now() + 3; util::now() < end && !yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(game::me()));) pause(0.05);
    float z = 0;
    const bool still = floorAt(p, feet.x, feet.y, &z);
    if (still) {
        ENTITY::SET_ENTITY_VELOCITY(game::me(), Vector3{});
        ENTITY::FREEZE_ENTITY_POSITION(game::me(), FALSE);
        for (const double end = util::now() + 1.2; util::now() < end && game::coords(game::me()).z > feet.z - 1.5f;) pause(0.02);
    }
    const Vector3 now = game::coords(game::me());
    if (!still || now.z < feet.z - 0.5f || now.z > feet.z + 2.5f) {
        *why = util::fmt("the floor did not hold (%.1f, you at %.1f)", feet.z, now.z);
        return false;
    }
    util::log("zplace: in the %s at %.1f, %.1f, %.1f, %.1f m clear all round, %.1f s", p.name, feet.x, feet.y, feet.z, room, util::now() - t0);
    return true;
}
void streetJob() {  // over the edge
    std::string why;
    noclip::off();
    dark();
    onFoot();
    const bool ok = settle(kPlaces[kStreet], &why);
    g_lowSince = 0;
    if (ok) { g_going = false; ++g_caught; g_fade.in(); return; }
    util::log("zplace: %s", why.c_str());
    if (!undo(&why)) util::notify("Zombie City: %s", why.c_str());
}
void leaveJob();
void leaveSoon(const char* what) {  // from any fiber
    if (!g_on || g_leaving) return;
    g_leaving = true;
    if (what) util::log("zplace: %s: back to where you were", what);
    if (ported_zworld::on()) ported_zworld::off();  // its end is a job too: this one waits behind it
    if (!jobs::post("Leaving the zombie city", [] { leaveJob(); })) g_leaving = false;
}
void leaveJob() {
    if (!g_on) { g_leaving = false; return; }
    if (g_going) return;  // Zombie World's end takes you along already
    if (ported_zworld::on()) {  // it had only just begun
        ported_zworld::off();
        if (ported_zworld::on()) { if (!jobs::post("Leaving the zombie city", [] { leaveJob(); })) g_leaving = false; return; }
    }
    std::string why;
    const bool ok = leave(&why);
    g_leaving = false;
    if (!ok) util::notify("Zombie City: %s", why.c_str());
    if (g_unloaded) pause(1.5), skyEnd(), loveFree(true);  // nobody ticks any more
}
void refuse(const std::string& why) {
    g_refused = why;
    util::log("zplace: not now: %s", why.c_str());
    util::notify("Zombie City: %s", why.c_str());
}
void row() {
    g_refused.clear();
    if (g_on) {
        if (g_going || g_leaving) return util::log("zplace: the row: already on the way");
        ui::close();
        if (g_down.on) return util::notify("You're taken back as soon as you're on your feet");  // by step
        return leaveSoon(nullptr);
    }
    const char* mode = current();
    if (friends()) return refuse("it is for single player");
    if (mode) return refuse(util::fmt("%s is still running: stop it first", mode));
    if (ported_zworld::on() && !ported_zworld::canMove()) return refuse("Zombie World is still on its way");
    if (const char* no = blocked()) return refuse(no);
    ui::close();
    g_cancel = false;
    if (!jobs::post("Zombie City", [spot = g_spot] { std::string why; if (!enter(spot, &why)) refuse(why.empty() ? "it did not work" : why); })) refuse("the menu is busy: try again in a moment");
}
void label() {  // one row, two names. It is still saved and found as "Zombie City"
    static int s_was = -1;
    if (g_row < 0 || int(g_on) == s_was) return;
    for (ui::Item& it : ui::get(g_row).items) if (it.key == "Zombie City" && it.type == ui::Type::Action) {
        it.label = i18n::tr(g_on ? "Leave Zombie City" : "Zombie City");
        it.desc = i18n::tr(g_on ? "Back to exactly where you were. Zombie World ends too if it's on." : kRowText);
        s_was = g_on;
        return;
    }
}
}  // namespace

bool on() { return g_on; }
void night(bool on_) {
    if (on_) nightOn();
    else if (!g_on) nightBack(false);  // else the city keeps it until you leave
}
bool there() { return g_on && !g_going && !g_leaving; }
Bounds bounds() { return {kMidX - kHalfX, kMidY - kHalfY, kMidX + kHalfX, kMidY + kHalfY, kFloor}; }
bool within(const Vector3& p) { return std::fabs(p.x - kMidX) < kHalfX && std::fabs(p.y - kMidY) < kHalfY && p.z > kFloor - 6.f && p.z < kFloor + 90.f; }
bool floor(float x, float y, float* z) { return g_on && std::fabs(x - kMidX) < kHalfX && std::fabs(y - kMidY) < kHalfY && floorAt(kPlaces[kStreet], x, y, z); }
namespace {
bool street(float x, float y, Vector3* out) {  // at most 6 rays
    float z;
    if (!floor(x, y, &z) || game::ray(game::vec(x, y, z + 1.f), game::vec(x, y, z + 45.f), game::me(), false, nullptr, nullptr) == 1) return false;
    for (int i = 0; i < 4; ++i) if (const float b = float(i) * 1.5708f + 0.4f; game::ray(game::vec(x, y, z + 0.9f), game::vec(x + std::cos(b) * 1.2f, y + std::sin(b) * 1.2f, z + 0.9f), game::me(), false, nullptr, nullptr) == 1) return false;
    *out = game::vec(x, y, z);
    return true;
}
}  // namespace
bool spot(const Vector3& about, float from, float to, Vector3* out) {
    for (int i = 0; i < 8; ++i) if (const float a = rnd(0.f, 6.2831853f), r = rnd(from, to); street(about.x + std::cos(a) * r, about.y + std::sin(a) * r, out)) return true;
    return false;
}
std::vector<Vector3> spots(int n) {
    if (g_on && g_streets.empty()) {
        int asked = 0;
        for (float x = kMidX - kHalfX + 6.f; x < kMidX + kHalfX; x += 12.f) for (float y = kMidY - kHalfY + 6.f; y < kMidY + kHalfY; y += 12.f) {
            Vector3 at;
            if (street(x + rnd(-1.5f, 1.5f), y + rnd(-1.5f, 1.5f), &at)) g_streets.push_back(at);
            if (++asked % 45 == 0) { WAIT(0); if (!g_on) return {}; }
        }
        for (size_t i = g_streets.size(); i > 1; --i) std::swap(g_streets[i - 1], g_streets[std::min(i - 1, size_t(rnd(0.f, float(i))))]);
        util::log("zplace: %zu places in the streets", g_streets.size());
    }
    std::vector<Vector3> out = g_streets;
    if (out.size() > size_t(std::max(0, n))) out.resize(size_t(std::max(0, n)));
    else if (out.size() < 20) g_streets.clear();  // not all loaded yet: looked at again next time
    return out;
}
bool enter(int spot, std::string* why) {
    std::string none;
    if (!why) why = &none;
    if (spot < 0 || spot >= kSpots) { *why = "no such place"; return false; }
    if (friends()) { *why = "it is for single player"; return false; }
    if (g_on || g_going) { *why = "you are there already"; return false; }
    if (ported_zworld::on() && !ported_zworld::canMove()) { *why = "Zombie World is still on its way"; return false; }
    if (const char* no = blocked()) { *why = no; return false; }
    if (cutscene()) { *why = "wait until the scene is over"; return false; }
    if (!game::nativeOk(kIs) || !game::nativeOk(kOrder) || !game::nativeOk(kGive)) { *why = "this game has no such switch"; return false; }
    if (game::ray(game::coords(game::me()), game::vec(0, 0, 0), game::me(), false, nullptr, nullptr) < 0) { *why = "it needs a newer ViceHook (rays)"; return false; }
    const Vehicle car = game::vehicle();
    if (car.valid()) {
        if (yes(ENTITY::IS_ENTITY_IN_AIR(car)) || yes(ENTITY::IS_ENTITY_IN_WATER(car)) || game::modelIsBoat(game::modelOf(car))) { *why = "get to solid ground first"; return false; }
        if (ENTITY::GET_ENTITY_SPEED(car) > 3.f) { *why = "stop the car first"; return false; }
    }
    const Ped me = game::me();
    if (!car.valid()) {  // a jump, a curb or the end of a loading screen: that settles by itself
        const auto loose = [&] { return yes(ENTITY::IS_ENTITY_IN_AIR(me)) || yes(PED::IS_PED_SWIMMING(me)) || yes(PED::IS_PED_RAGDOLL(me)); };
        for (const double end = util::now() + 2.5; util::now() < end && loose();) pause(0.05);
        if (loose()) { *why = yes(PED::IS_PED_SWIMMING(me)) ? "get out of the water first" : "stand on the ground first"; return false; }
        if (const char* no = blocked()) { *why = no; return false; }
    }
    g_cancel = false;
    if (!failsafe::nocatWorldHeld()) {  // such a switch may be written into a save: none is made meanwhile
        const char* no = failsafe::nocatWorldSave(true);
        for (const double end = util::now() + 8; no && *no && util::now() < end && !g_cancel;) pause(0.5), no = failsafe::nocatWorldSave(true);  // it is saving right now
        if (no && *no) { *why = no; return false; }
        g_ownSave = true;
    }
    g_home = game::coords(me), g_homeHeading = game::heading(me);
    g_on = g_going = true;
    g_leaving = g_died = g_down.on = false;
    g_lead = game::lead(), g_body = me;
    g_lowSince = g_farSince = g_loadSince = g_holdNext = g_holdBad = 0;
    g_guns.clear(), g_streets.clear();
    const auto back = [&] { std::string more; undo(&more); if (!more.empty()) *why += "; " + more; return false; };
    dark();
    if (car.valid()) {  // it stays where it stands, and you come back beside it
        g_car = car, g_carHeld = g_theirs = false;
        g_carIs = vsaved::nocatNote(car), g_carKey = game::modelOf(car), g_carAt = game::coords(car), g_carHeading = game::heading(car), g_carTurn = ENTITY::GET_ENTITY_ROTATION(car, 2), g_carAlong = false, g_thaw = {};
        // One from the street is held, or the game tidies it up while you are away. One this menu made is held already, and has to stay the menu's.
        if (game::streetEntity(car)) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(car, TRUE, TRUE), g_carHeld = !game::spawnedByKerosene(car);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, FALSE, TRUE, FALSE);
        if (!onFoot()) { *why = "you did not get out of the car"; g_home = game::coords(game::me()); return back(); }
        const Vector3 mid = game::coords(car);
        for (const float side : {-1.7f, 1.7f, -2.3f, 2.3f}) {
            const Vector3 at = game::offset(car, side, 0.2f, 0.2f);
            float z = 0;
            if (game::ray(game::vec(mid.x, mid.y, mid.z + 0.2f), at, car, false, nullptr, nullptr) == 1 || !game::groundZ(game::vec(at.x, at.y, at.z + 0.5f), &z) || std::fabs(z - mid.z) > 2.f) continue;
            g_home = game::vec(at.x, at.y, z + 1.f), g_homeHeading = game::heading(car);
            game::teleport(game::me(), g_home);
            break;
        }
        if (game::dist(g_home, mid) < 0.9f) g_home = game::coords(game::me());
    }
    ENTITY::FREEZE_ENTITY_POSITION(game::me(), TRUE);
    const Place& p = kPlaces[spot];
    const double t0 = util::now();
    if (state() != kOpen) order();
    ported_zworld::streetsAhead();
    for (const double end = util::now() + 5; util::now() < end && !g_cancel && (state() != kOpen || pending());) pause(0.05);
    if (state() != kOpen && !g_cancel && game::nativeOk(kLoad)) {  // the switch belongs to the arcade games' files: ask for those by hand, then once more
        util::log("zplace: the switch did not move (%08X): asking for the content first", state());
        g_ownContent = true;
        vh::invoke<BOOL>(kLoad, int(kPack), int(kItem), int(us()));
        for (const double end = util::now() + 6; util::now() < end && game::nativeOk(kLoaded) && !yes(vh::invoke<BOOL>(kLoaded, int(kPack), int(kItem), BOOL(FALSE)));) pause(0.05);
        order();
        for (const double end = util::now() + 5; util::now() < end && (state() != kOpen || pending());) pause(0.05);
    }
    if (g_cancel) { *why = "stopped"; return back(); }
    if (state() != kOpen) { *why = util::fmt("the place did not load (state %08X)", state()); return back(); }
    util::log("zplace: the city is loaded after %.1f s", util::now() - t0);
    if (!settle(p, why)) return back();
    if (ported_zworld::on()) {  // it comes along: its own hour and sky go first, so that the night below remembers yours
        ported_zworld::moveIn();
        if (ported_zworld::firstPlace(&g_home, &g_homeHeading)) pause(0.3), g_clockRuns = ported_zworld::clockRan();
    }
    nightOn();
    const double t1 = util::now();
    if (!ported_zworld::on()) {  // ours in the streets before the picture comes; what doesn't get done in time comes later, out of sight
        beat(13.0);
        const int n = ported_zworld::streetsFill(20, 2.4);
        util::log("zplace: %d in the streets, %.1f s", n, util::now() - t1);
    }
    pause(std::max(0.15, 1.0 - (util::now() - t1)));  // the fog settles behind the black
    g_going = false;
    g_fade.in();
    if (g_cancel) leaveSoon("stopped on the way");
    return true;
}
bool leave(std::string* why) {
    if (!g_on || g_going) { if (why) *why = "you are not there"; return false; }
    g_going = true;
    return undo(why);
}
void off() {  // no waiting here
    if (!g_on && !g_asked) return;
    const Ped me = game::me();
    if (game::exists(me)) {
        ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
        if (inside(game::coords(me))) {
            if (inCar()) TASK::TASK_LEAVE_ANY_VEHICLE(me, 0, 16), game::teleport(me, g_home);
            STREAMING::REQUEST_COLLISION_AT_COORD(g_home);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, g_home, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(me, g_homeHeading);
            ENTITY::SET_ENTITY_VELOCITY(me, Vector3{});
        }
    }
    STREAMING::NEW_LOAD_SCENE_STOP();
    STREAMING::CLEAR_FOCUS();
    release("off at once");
    if (g_thaw.key && g_unloaded) { if (game::exists(g_thaw.v)) loosen(g_thaw.v); g_thaw = {}; }  // nobody ticks any more
    letCarGo();
    skyEnd();
    if (g_unloaded) loveFree(true);
    g_going = false, g_cancel = true;
    g_fade.in();
}
void soon() {  // Turn Everything Off: the ordinary way back
    if (!g_on) return;
    g_cancel = true;  // on the way there it turns round
    if (!g_going) leaveSoon("everything off");
}
void saveTick(double now) {
    const bool dead_ = ported_zworld::on();  // the city is full of the dead
    if (dead_ && !g_dontToo && !failsafe::nocatDontSaving() && !*failsafe::nocatDontSave(true)) g_dontToo = true;
    if (failsafe::nocatWorldHeld()) { g_holdBad = 0; return; }
    if (now < g_holdNext) return;
    g_holdNext = now + 0.25;
    if (const char* no = failsafe::nocatWorldSave(true); no && *no) {
        if (!g_holdBad) g_holdBad = now;
        else if (now - g_holdBad > 6.0 && !g_going) { g_holdBad = now; util::notify("The game's saves can't be held any more: back from the zombie city"); leaveSoon(no); }
        return;
    }
    g_ownSave = true, g_holdBad = 0;
    if (!dead_ && std::exchange(g_dontToo, false)) failsafe::nocatDontSave(false);
}
void step(double now) {
    label();
    nightTick(now);
    g_fade.tick(now);
    carTick(now);
    static double s_fog = 0;
    if ((g_on || g_fog.on) && (now >= s_fog || s_fog - now > 2.0)) s_fog = now + 0.5, fogTick(now);
    if (!g_on) return;
    saveTick(now);
    const Ped me = game::me();
    if (game::exists(me)) g_down.tick(now, me);
    if (g_going || g_leaving || !game::exists(me) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return;
    const Vector3 at = game::coords(me);
    const bool in = inside(at);
    // Somebody else now: the one you were is taken back, the place goes unless you are in it.
    const int lead = game::lead();
    if (lead >= 0 && g_lead >= 0 && lead != g_lead) {
        if (game::exists(g_body) && !(g_body == me) && inside(game::coords(g_body))) {
            ENTITY::FREEZE_ENTITY_POSITION(g_body, FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_body, g_home, FALSE, FALSE, FALSE, -1.0f);
        }
        g_lead = lead, g_body = me;
        if (in) return leaveSoon("another character");
        if (ported_zworld::on()) ported_zworld::off();
        return release("another character");
    }
    g_body = me;
    // Down: the game takes you to a hospital, and from there you are brought to where you were before.
    if (!alive(me)) {
        if (!std::exchange(g_died, true)) g_guns = gunsOn(me);
        return;
    }
    if (g_died) {
        if (g_down.on) return;  // the hospital and its scene first
        g_died = false;
        if (in) return g_guns.clear();  // somebody got you up again right there
        return leaveSoon("you went down");
    }
    if (loadingScreen() && !teleport::busy()) {
        if (!g_loadSince) g_loadSince = now;
        else if (now - g_loadSince > 1.5) release("the game loaded", true);
        return;
    }
    g_loadSince = 0;
    if (cutscene()) { if (!in) { if (ported_zworld::on()) ported_zworld::off(); release("a scene began", true); } return; }  // in the city its floor stays until the scene is over
    if (weatherfix::missionNow() == 1) return in ? leaveSoon("a mission began") : release("a mission began", true);
    if (teleport::busy()) return;
    // Over the edge, or in the sea: back to the street. Who flies there on purpose stays.
    const bool near_ = std::fabs(at.x - kMidX) < 1200.f && std::fabs(at.y - kMidY) < 1200.f;
    bool over = near_ && at.z < kFloor - 12.f && !noclip::active() && !freecam::active() && !spooner::active();
    if (over) {
        const Vehicle v = game::vehicle();
        over = v.valid() ? yes(ENTITY::IS_ENTITY_IN_WATER(v)) : yes(PED::IS_PED_FALLING(me)) || yes(PED::IS_PED_SWIMMING(me)) || yes(PED::IS_PED_RAGDOLL(me)) || yes(ENTITY::IS_ENTITY_IN_WATER(me));
    }
    if (!over) g_lowSince = 0;
    else if (!g_lowSince) g_lowSince = now;
    else if (now - g_lowSince > 0.1) {
        g_going = true;
        if (!game::vehicle().valid()) ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
        util::log("zplace: over the edge at %.0f, %.0f, %.0f: back to the street", at.x, at.y, at.z);
        if (!jobs::post("Back to the street", [] { streetJob(); })) g_going = false;
        return;
    }
    // Far away, by a teleport or in the air: the place goes, you go on.
    const bool away = std::hypot(at.x - kMidX, at.y - kMidY) > 600.f || at.z > kFloor + 600.f;
    if (!away) g_farSince = 0;
    else if (!g_farSince) g_farSince = now;
    else if (now - g_farSince > 1.0) {
        if (ported_zworld::on()) return leaveSoon("far away");  // its end takes you to where it began, and that is in here
        util::notify("You left the zombie city. It's gone until you go there again");
        release("you left by another way");
    }
}
void rows() {
    g_row = page("Sandbox");
    if (g_row < 0) return util::log("zplace: no page for its rows");
    ui::get(g_row)
        .action("Zombie City", kRowText, [] { row(); })
        .list("Zombie City Arrival", &g_spot, {"Streets", "Garage", "Roof"}, "Where you arrive in the zombie city.");
}
}  // namespace nocat::zplace

namespace nocat::ported_zplace {
void install() { util::onPluginUnload(&zplace::off); zplace::rows(); }
void off() { zplace::soon(); }
void tick(double now) { zplace::step(now); }
}  // namespace nocat::ported_zplace
