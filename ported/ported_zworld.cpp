// Zombie World: the screen goes black, the area loads again, and what comes back is a dead city. Instead of passers-by there are sick people who
// shuffle about on their own, and only come for you once they have seen or heard you. The parts:
//   ported_zworld_screen.inl  the loading screen
//   ported_zworld_world.inl   what is taken away and given back: people, traffic, police, time, weather, lights, the game's saves
//   ported_zworld_return.inl  what you had, and the way back to it
//   ported_zworld_sound.inl   what you hear
//   ported_zworld_horde.inl   a horde now and then, a survivor who comes with you, the hint
//   ported_zworld_quiet.inl   missions, street events, easter eggs and collectibles wait
//   ported_zworld_mind.inl    what a zombie sees, hears and does
//   ported_zworld_spawn.inl   where they appear, in the street and in buildings
//   ported_zworld_city.inl    in the zombie city
// Our own work on helpers this menu has: the screen's fade (ported_rescue_you.inl), pavements (ported_people_crowd.inl), the list of interiors
// (extras_vision.cpp), the walk (ported_better.cpp), sides (feud.h). the changes in src/: world.cpp keeps the streets empty while on() says so,
// failsafe.cpp holds the game's saves, sandbox.cpp keeps the old Zombie Mode out of it.
#include "kerosene.h"
#include "engine.h"
#include "../nocat/feud.h"
#include "../nocat/powershare.h"
#include "ported_zworld.h"
#if __has_include("darkcity.h") && (__has_include("ported_darkcity.cpp") || __has_include("darkcity.cpp"))
#include "darkcity.h"  // the city's lights, a module of its own: without it only the far lights go out
#define ZWORLD_DARKCITY 1
#endif
#if __has_include("ported_zplace.h") && __has_include("ported_zplace.cpp")
#include "ported_zplace.h"  // the zombie city, a module of its own
#define ZWORLD_CITY 1
#endif
#if __has_include("zattack.h") && (__has_include("ported_zattack.cpp") || __has_include("zattack.cpp"))
#include "zattack.h"  // the game's own zombie attacks, a module of its own: without it they press in and it hurts
#define ZWORLD_ZATTACK 1
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people, 1 vehicles
namespace game { int ray(const Vector3& from, const Vector3& to, const Entity& ignore, bool glassStops, Vector3* at, Entity* what); }  // 1 something, 0 nothing, below 0 no answer
namespace world { void clockBack(); void copsBack(); bool nocatKeepsClear(); }
namespace bodyguards { bool nocatEnlist(engine::Handle t); void nocatDrop(engine::Handle t); void nocatFoe(engine::Handle t); }
namespace weather { void stormStep(const char* id, float seconds); void stormLook(); void stormCalm(float seconds); void stormDone(); bool storming(); bool owned(); void nocatKeepSky(uint32_t was, float seconds); bool nocatHeld(); bool nocatWind(); void windBack(); void nocatSkyNow(const char* id); bool nocatTaken(uint32_t mine); uint32_t nocatKept(); }
namespace ui { void nocatFace(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align); void nocatTopRow(const char* label, const char* desc, std::function<void()> fn); }
namespace nocat::ported { bool* quiet(); }  // No Crime Reports
namespace pads { bool nocatWorldPad(uint32_t hide); bool blockKey(int vk); }
namespace vsaved { bool nocatYours(const Vehicle& v, double age); bool nocatOwnModel(uint64_t key); std::string nocatNote(const Vehicle& v); void nocatFit(const Vehicle& v, const std::string& note); }
namespace relation { bool nocatHold(bool on); }
namespace remember { std::map<std::string, std::string> nocatAll(); }  // lab builds
extern bool g_unloaded;  // main.cpp
namespace failsafe { const char* nocatWorldSave(bool on); bool nocatWorldHeld(); const char* nocatDontSave(bool on); bool nocatDontSaving(); int nocatAutosave(); }
namespace sandbox { bool nocatZombies(); }
namespace player { void nocatMostStars(int most); }
namespace ui { void nocatStar(float x, float cy, float r, uint32_t c); }
namespace bodyguards { std::vector<engine::Handle> nocatGuards(); }
namespace nocat::extrasv { bool cityDark(); }
namespace nocat::ported_better { void zombieWalk(const Ped& p, bool on); }
namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool alive(const Ped& p);
bool loading();
const char* blocked();
const char* current();
float rnd(float lo, float hi);
float faceTo(const Vector3& from, const Vector3& to);
bool spot(const Vector3& c, float angle, float distance, float level, Vector3* out);
void gone(Entity e);
void lateTick(double now);
void noPolice(const Ped& me);
void policeBack();
int page(const char* title);
}

#if __has_include("ported_survive.cpp")
namespace nocat::ported_survive { bool on(); }
#endif
namespace nocat::ported_zworld {
bool on();
namespace {
using namespace nocat::modes;
constexpr int kBudget[] = {20, 36, 50}, kSurvivorsMost = 2, kHordeHerd = -1000000;
constexpr float kRunners[] = {0.f, 1.f / 15.f, 0.2f}, kSharp[] = {0.6f, 1.f, 1.5f};
enum Moods { kDeadCity, kDusk, kOvercastDay, kNight, kLeaveIt };
int g_moodKind = kDeadCity, g_fog = 0, g_lights = 0;  // fog: thick, light, none (Dead City only); lights: almost none, off, normal
bool g_want = false;
int g_many = 1, g_run = 1, g_sense = 1, g_surv = 1;

enum State { kOff, kStarting, kOn, kEnding };
State g_state = kOff;
bool g_on = false;       // the streets are empty and ours
bool g_dark = false;     // behind the black screen: nobody sees who comes or goes
uint32_t g_epoch = 0;    // goes up when it ends: a job from before stops
int g_lead = -1;
bool g_testing = false;  // lab builds: an open menu holds nothing up
bool g_walk = false;     // Zombie World is off and you are in the zombie city: a few of ours walk about there, nothing more (ported_zworld_own.inl)
bool g_unseen = false;   // lab builds: nobody sees you
double g_startedAt = 0, g_diedAt = -1e9, g_loadSince = 0, g_endAt = 0, g_upSince = 0, g_lastDown = -1e9;
bool g_hospital = false;  // the scene the game shows after you went down
int g_drawn = 0;         // the stars you set in the menu meanwhile: drawn by us, the game knows nothing of them
bool g_given = false;    // the stars you came with are yours again, behind the black screen
std::vector<std::string> g_quietFor;  // other modes that want no crime reported (noCrimeNotice)
int g_rows[2] = {-1, -1};  // your density rows as it started: traffic, people
bool g_yours[2] = {};      // ... and whether you changed them since
Ped g_body;                             // who you are; another one after a loading screen: a save was loaded
enum Over { kPlain, kTheirs };  // how it ends: by you; by a mission, a scene or a save that has its own hour and sky
bool g_moved = false;     // you are somebody else than when it began: they stay where they are
double g_switchAt = -1e9; // the last change of character

struct Cost { double sum = 0, worst = 0; int n = 0; } g_cost, g_place;  // ms a tick; ms a go at finding a place in the street, between two waits
const char* const kPartNames[] = {"sweep", "quiet", "mind", "sides", "spawn", "police and sky", "attacks", "the rest"};
double msNow() { static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / double(f.QuadPart); }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return double(t.QuadPart) * k; }
struct Part { double sum = 0, worst = 0; } g_part[8];  // where the ms go, in the order of the names above
struct Seen { int removed = 0, parked = 0, hid = 0, story = 0, items = 0, made = 0, popped = 0, moved = 0, bare = 0, bites = 0, noticed = 0, lost = 0, driven = 0, disarmed = 0; } g_count;  // driven: of the removed, those in cars

void costNew() { g_cost = g_place = {}; for (Part& p : g_part) p = {}; }
std::string parts() {  // ms a tick by part, the worst in brackets
    std::string s;
    for (int i = 0; i < 8; ++i) s += util::fmt("%s%s %.3f (%.1f)", i ? ", " : "", kPartNames[i], g_cost.n ? g_part[i].sum / g_cost.n : 0.0, g_part[i].worst);
    return s + util::fmt(", a place in the street %.3f (%.2f) over %d", g_place.n ? g_place.sum / g_place.n : 0.0, g_place.worst, g_place.n);
}
enum Mind { kIdle, kLook, kCome, kChase, kSearch };
struct Dead {
    Ped p, prey;
    int room = 0, herd = 0;       // the interior they belong to (0: the street), who they keep together with
    bool runner = false, down = false, horde = false, heavy = false;
    bool you = false;             // it is you they saw or heard, not a survivor
    bool comes = true;            // after a noise: goes there; the others only look, or shuffle a little that way
    Mind mind = kIdle;
    double next = 0, walk = 0, sensed = -1e9, since = 0, bite = 0, diedAt = 0, heard = -1e9;
    float patience = 15.f;
    Vector3 goal{}, last{};       // last, moved: where and when they last got anywhere
    double moved = 0;
    bool skip = false;            // far off with nothing in mind: every other turn is enough
    bool rest = false;            // a short stop between two ways
    int stuck = 0;
    float d = 0;                  // how far from you, as it last thought
    Vector3 mark{};               // since `stood` within a metre of it
    double stood = 0, struck = -1e9, nudged = -1e9;
    int nudges = 0;
    double strip = 0;             // until then: what it had in its hands is being taken off it
};
std::vector<Dead> g_z;
struct Survivor { Ped p; bool down = false; double diedAt = 0, loud = 0, full = 0; };  // full: until then you have too many with you to ask again
std::vector<Survivor> g_surv_;
struct Horde { bool on = false, walking = false, heavy = false; int size = 0, want = 0, loud = 0; double next = 0, last = 0, until = 0, retry = 0, loudAt = -1e9; Vector3 from{}, to{}, noise{}; } g_horde;  // ported_zworld_horde.inl
std::vector<Ped> g_follow;  // survivors with you now: your bodyguards, until it ends

float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool dead(const Ped& p) { return yes(ENTITY::IS_ENTITY_DEAD(p)) || yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE)); }
bool cutscene() { constexpr uint64_t kPlaying = 0x5729033625EDA6F2ull; return game::nativeOk(kPlaying) && yes(vh::invoke<BOOL>(kPlaying)); }
bool loadingScreen() { constexpr uint64_t kActive = 0x6F9A64F38E2B40A7ull; return game::nativeOk(kActive) && yes(vh::invoke<BOOL>(kActive)); }
int living() { int n = 0; for (const Dead& z : g_z) n += !z.down; return n; }
int budget() { return g_walk ? 40 : kBudget[std::clamp(g_many, 0, 2)]; }
Vector3 ring(const Vector3& c, float from, float to) {
    const float a = rnd(0.f, 6.2831853f), r = rnd(from, to);
    return game::vec(c.x + std::cos(a) * r, c.y + std::sin(a) * r, c.z);
}
Vector3 going(const Entity& e) {  // which way and how fast it goes (ahead: nothing here reads a sideways slide)
    const Vector3 a = game::coords(e), b = game::offset(e, 0.f, 1.f, 0.f);
    const float s = ENTITY::GET_ENTITY_SPEED(e);
    return game::vec((b.x - a.x) * s, (b.y - a.y) * s, (b.z - a.z) * s);
}
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
}
bool clearWay(Vector3 from, const Vector3& to) {  // nothing between the two but people: a ray stops at a body too
    Entity skip = game::mover();
    for (int i = 0; i < 4; ++i) {
        Vector3 hit{};
        Entity what;
        if (game::ray(from, to, skip, false, &hit, &what) != 1) return true;
        if (!what.valid() || !game::exists(what) || !yes(ENTITY::IS_ENTITY_A_PED(what))) return false;
        skip = what, from = hit;
    }
    return true;
}
bool visible(const Vector3& feet) {  // on the screen with nothing in between
    float x, y;
    const Vector3 at = game::vec(feet.x, feet.y, feet.z + 1.2f);
    if (!game::worldToScreen(at, &x, &y) || x < -0.05f || x > 1.05f || y < -0.1f || y > 1.1f) return false;
    return clearWay(CAM::GET_GAMEPLAY_CAM_COORD(), at);
}

#ifdef ZWORLD_CITY
namespace zp = nocat::zplace;
#else
namespace zp {  // without that module: never there
struct Bounds { float x0, y0, x1, y1, street; };
bool on() { return false; }
bool there() { return false; }
bool leave(std::string*) { return false; }
void night(bool) {}
bool within(const Vector3&) { return false; }
bool floor(float, float, float*) { return false; }
std::vector<Vector3> spots(int) { return {}; }
}
#endif
extern bool g_city;  // ported_zworld_city.inl: it is on in the zombie city
bool cityPlace(Vector3* out, uint32_t epoch, bool survivor);
bool citySpots(uint32_t epoch);
bool citySpot(const Vector3& about, float from, float to, Vector3* out);
bool cityNear(const Vector3& about, Vector3* out);
Vector3 footing(const Vector3& to);
bool cityOwns(const Entity& car);
void cityNight();
#include "ported_zworld_screen.inl"
#include "ported_zworld_world.inl"
#include "ported_zworld_quiet.inl"
// How they strike. 1: it does (that module does the harm), 0: not from here, -1: there is no such module.
#ifdef ZWORLD_ZATTACK
constexpr bool kOwnWalks = true;  // the game's own zombie walks come with the attacks
void attackReady(const Ped& p, bool runner) { nocat::zattack::ready(p, runner); }
void attackDrop(const Ped& p) { nocat::zattack::drop(p); }
int attack(const Ped& p, const Ped& prey) { return nocat::zattack::strike(p, prey) ? 1 : 0; }
void attackTick(double now) { static double s_was = 0; const float dt = float(std::clamp(now - s_was, 0.0, 0.1)); s_was = now; nocat::zattack::tick(now, dt); }
void attackOff() { nocat::zattack::off(); }
#else
constexpr bool kOwnWalks = false;
void attackReady(const Ped&, bool) {}
void attackDrop(const Ped&) {}
int attack(const Ped&, const Ped&) { return -1; }
void attackTick(double) {}
void attackOff() {}
#endif
#include "ported_zworld_mind.inl"
#include "ported_zworld_spawn.inl"
#include "ported_zworld_return.inl"
#include "ported_zworld_sound.inl"
#include "ported_zworld_horde.inl"
#include "ported_zworld_city.inl"
#include "ported_zworld_own.inl"

void cityTold() { if (g_city) util::notify("The zombie city keeps its own night, fog and lamps"); }  // Mood, Fog, City Lights
// ---- on and off ----
void clearOurs() {
    g_sweepN = g_sweepAt = 0;
    attackOff();
    soundBack();
    nocat::feud::end(nocat::feud::kZombies);
    gone(std::exchange(g_making, Ped{}));
    for (const Dead& z : g_z) gone(z.p);
    followBack();
    g_horde = Horde{};
    g_hintAt = 0;
    for (const Survivor& s : g_surv_) gone(s.p);
    for (const Entity& c : g_cars) gone(c);  // never the car you sit in (modes::gone)
    g_z.clear();
    g_surv_.clear();
    g_cars.clear();
    g_left.clear();
    g_alone.clear();
    g_noises.clear();
    roomsBack();
    for (const Look& l : g_looks) game::releaseModel(l.key);  // (a street model the game uses too stays by itself)
    g_looks.clear();
}
void worldBack(bool black = false, bool theirs = false) {  // everything as it was, the saves last
    g_on = false;
    clearOurs();
    unpark();
    showAll();
    quietBack();
    moodBack(black, theirs);
    lightsBack();
    policeAgain();
}
// Every switch of the game's that stays as it was last set, back to what it is without us, whatever the way out. The densities are asked for
// anew each frame; world.cpp asks for the ordinary ones a few seconds more (settling), should the game have kept a last nought.
double g_settle = 0, g_settleAgain = 0;
void switchesBack(bool theirs) {
    const Ped me = game::me();
    trafficCap(1.f);
    policeBack();
    world::copsBack();
    if (game::exists(me) && !player::state().policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(me, FALSE);
    if (game::exists(me) && !player::state().neverWanted) PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, FALSE);
    const double now = util::now();
    g_settle = now + (theirs ? 0.5 : 5.0), g_settleAgain = theirs ? 0 : now + 6.0;
}
void settleTick(double now) {  // once more, after whatever a row or a job was still at
    if (g_settleAgain <= 0 || now < g_settleAgain) return;
    g_settleAgain = 0;
    if (!sandbox::nocatZombies()) trafficCap(1.f), world::copsBack(), player::nocatMostStars(g_stock.most);
}
void done(Over how = kPlain) {
    focusBack();
    letGo();
    g_dark = false;
    relation::nocatHold(false);
    freeCar();
    const bool stay = std::exchange(g_city, false) && zp::there();  // no stars out there
    if (!stay) g_cityAt.clear();
    if (g_stock.lead >= 0 && game::lead() != g_stock.lead) g_moved = true;
    const bool given = std::exchange(g_given, false);  // the ones you came with (giveStars)
    g_drawn = 0;
    g_stock.known = false;
    switchesBack(how == kTheirs);
    if (g_stock.most > 0) player::nocatMostStars(g_stock.most);  // a row of the menu may have lowered it meanwhile
    if (g_took && !given) g_heatAsk = true;  // it ended at once: the next ticks do it
    calmAfter(how == kPlain && !given ? 6.0 : 0.0);  // before anybody sees anything
    g_fade.in(how == kPlain ? 250 : 0);
    how == kPlain ? screenOut(0.45, 1.0) : screenOut(0.0, 0.3);  // a scene of the game waits for nobody
    g_state = kOff;
    g_want = false;
    if (const char* why = failsafe::nocatWorldSave(false); *why) util::log("zworld: the saves: %s", why);
}
void finish(const char* why, Over how = kPlain) {  // at once, from any fiber, any number of times
    if (g_state == kOff) return;
    if (weatherfix::missionNow() == 1 || (cutscene() && !g_hospital) || (loadingScreen() && util::now() - g_diedAt >= 45.0)) how = kTheirs;
    ++g_epoch;
    util::log("zworld: over at once (%s): %d made, %d taken away, %d kept aside, %d hidden, tick %.3f ms on average, %.2f at most: %s", why ? why : "off", g_count.made, g_count.removed, g_count.parked, g_count.hid,
              g_cost.n ? g_cost.sum / g_cost.n : 0.0, g_cost.worst, parts().c_str());
    worldBack(false, how == kTheirs);
    done(how);
    if (why) util::notify("Zombie World is over: %s", why);
}
void startJob(uint32_t epoch) {  // worker fiber
    const auto off_ = [epoch] { return epoch != g_epoch; };
    step(0.05f, "Saving your game");
    const int clock_ = clockSeconds();
    for (int i = 0; i < 9; ++i) { WAIT(50); if (off_()) return; }  // our own screen first
    g_clockRan = clockSeconds() != clock_;
    holdCar();
    g_fade.out(200);
    for (int i = 0; i < 40 && !Fade::black(); ++i) { WAIT(50); if (off_()) return; }
    hold();
    g_dark = true;
    const bool saving = askForSave();
    const double savedAt = util::now();
    step(0.11f);
    WAIT(300);
    if (off_()) return;
    step(0.18f, "Clearing the streets");
    g_on = true;
    sweepNow();
    if (!g_city && !reload(epoch, 0.20f, 0.50f)) return;
    if (off_()) return;
    sweepNow();  // who came back meanwhile
    if (saving) step(0.52f, "Saving your game");
    if (saving) while (util::now() - savedAt < 9.0 && (util::now() - savedAt < 1.0 || failsafe::nocatAutosave() == 1)) { WAIT(100); if (off_()) return; }
    if (const char* why = failsafe::nocatWorldSave(true); *why) { util::log("zworld: the game's saves aren't held: %s", why); return finish("the saves can't be held"); }
    step(0.57f, "Night falls");
    if (!relation::nocatHold(true)) util::log("zworld: the two's relationship can't be held here");  // the game takes the jump of the clock for hours apart
    mood();
    lightsOut();
    walkGone();  // those who walked about in the city before it began
    loadLooks();
    if (off_()) return clearOurs();
    if (g_city) citySpots(epoch);
    if (off_()) return;
    step(0.62f, "The dead come out");
    const double from = util::now();
    for (int i = 0; i < 90 && living() < budget() * 3 / 4 && util::now() - from < 11.0; ++i) { makeOne(epoch); if (off_()) return; step(0.62f + 0.32f * std::min(1.f, float(living()) / float(std::max(1, budget() * 3 / 4)))); WAIT(0); }
    for (int i = 0; i < 3 && !g_city && util::now() - from < 12.5; ++i) { makeCar(epoch); if (off_()) return; }
    step(0.97f);
    if (!skySettle(epoch)) return;
    for (int i = 0; i < 10; ++i) { WAIT(100); if (off_()) return; }  // the fog settles behind the screen
    step(1.f, "Stay quiet");
    for (int i = 0; i < 40 && !screenFull(); ++i) { WAIT(100); if (off_()) return; }
    letGo();
    g_dark = false;
    g_state = kOn;
    util::log("zworld: behind the black screen: a tick %.3f ms on average, %.2f at most", g_cost.n ? g_cost.sum / g_cost.n : 0.0, g_cost.worst);
    costNew();
    g_startedAt = util::now();
    g_hintAt = g_startedAt + 2.0;
    g_fade.in(250);
    screenOut(0.45, 1.2);
    util::log("zworld: on after %.1f s: %d zombies, %zu cars, %d taken away, %d hidden", util::now() - savedAt, living(), g_cars.size(), g_count.removed, g_count.hid);
}
void endedLog() { util::log("zworld: ended: %d made, %d taken away, %d kept aside, %d hidden, tick %.3f ms on average, %.2f at most: %s", g_count.made, g_count.removed, g_count.parked, g_count.hid, g_cost.n ? g_cost.sum / g_cost.n : 0.0, g_cost.worst, parts().c_str()); }
void heatGone(uint32_t epoch) {  // stars that came past us left a heat: gone before the picture is back. Worker fiber, the tick does it
    if (!g_took && g_heatIs <= g_heatWas) return;
    g_heatAsk = true;
    for (int i = 0; i < 60 && epoch == g_epoch && (g_heatAsk || g_heatBusy); ++i) WAIT(100);
    util::log("zworld: the police heat before the end: %s", g_heatAsk || g_heatBusy ? "still being cleared" : "cleared");
}
bool giveStars() {  // the stars you came with, while the screen is still black: the game says "Crime reported" with them
    const Ped me = game::me();
    if (!g_stock.known || g_stock.stars <= 0 || g_moved || player::state().neverWanted || !game::exists(me)) return false;
    g_given = true;
    for (int i = 0; i < 6; ++i) { WAIT(50); if (!g_given) return false; }  // lawTick lets go of what stops them
    g_police = false;
    switchesBack(false);
    if (g_stock.most > 0) player::nocatMostStars(g_stock.most);
    g_calmUntil = 0;
    unhush();
    PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, g_stock.stars);
    return true;
}
void cityEnd(uint32_t epoch) {  // in the zombie city: you stay there, in its night. On your way out it's one journey home, behind this one screen
    const bool leaving = zp::on() && !zp::there();
    step(0.40f, leaving ? "Taking you back" : "The dead are gone");
    if (!g_moved && !leaving) bodyBack();
    std::string why;
    bool home_ = false;
    if (leaving) {
        g_endAt = g_fade.since = util::now() + 20.0;  // it may take that long, and it has a rescue of its own
        letGo();
        home_ = zp::leave(&why);
        if (epoch != g_epoch) return;
        g_endAt = g_fade.since = util::now();
    }
    heatGone(epoch);
    if (epoch != g_epoch) return;
    const int most_ = leaving && home_ && giveStars() ? 50 : 12;
    for (int i = 0; i < most_; ++i) { WAIT(100); if (epoch != g_epoch) return; step(0.76f + 0.24f * float(i + 1) / float(most_)); }
    ++g_epoch;
    done();
    g_moved = false;
    endedLog();
    if (leaving && !home_) util::notify("Zombie City: %s", why.empty() ? "the way back did not work" : why.c_str());
    else util::notify(leaving ? "The living are back, and so are you" : "The dead are gone. The city is yours until you leave it");
    if (g_unloaded) { WAIT(1500); skyTick(1e18); calmTick(1e18); }
}
void endJob(uint32_t epoch) {
    step(0.10f, "Bringing everyone back");
    for (int i = 0; i < 9; ++i) { WAIT(50); if (epoch != g_epoch) return; }
    g_fade.out(200);
    for (int i = 0; i < 40 && !Fade::black(); ++i) { WAIT(50); if (epoch != g_epoch) return; }
    for (int i = 0; i < 300 && (dead(game::me()) || loadingScreen() || (g_hospital && cutscene())); ++i) {  // you're down: on your feet again first
        g_endAt = g_fade.since = util::now(), g_screen.since = util::now() - 1.0;
        WAIT(100);
        if (epoch != g_epoch) return;
    }
    hold();
    g_dark = true;
    g_moved = g_stock.lead >= 0 && game::lead() != g_stock.lead;
    const bool city = g_city;
    if (!g_moved && !city) outOfCar();
    if (epoch != g_epoch) return;
    worldBack(true);
    if (city) return cityEnd(epoch);
    step(0.20f, g_moved ? "Bringing everyone back" : "Taking you back");
    bool far_ = false;
    std::string said;
    if (!g_moved) {
        const Held was = std::exchange(g_held, Held{});  // the way back holds you itself
        if (game::exists(was.e)) ENTITY::FREEZE_ENTITY_POSITION(was.e, FALSE);
        said = takeBack(epoch, &far_);
        if (epoch != g_epoch) return;
        const Held fly = g_held;
        g_held = Held{};
        hold();
        if (fly.e.valid()) g_held.speed = fly.speed;
    }
    const bool ok = reload(epoch, 0.40f, 0.76f, !far_);
    if (!ok || epoch != g_epoch) return;
    step(0.76f, "People come back");
    heatGone(epoch);
    if (epoch != g_epoch) return;
    const int most_ = giveStars() ? 50 : 25;  // the game tells of them behind the screen
    for (int i = 0; i < most_; ++i) { WAIT(100); if (epoch != g_epoch) return; step(0.76f + 0.24f * float(i + 1) / float(most_)); }  // people come back
    for (int i = 0; i < 10 && !screenFull(); ++i) { WAIT(100); if (epoch != g_epoch) return; }
    const bool moved = g_moved;
    CLOCK::SET_CLOCK_TIME(g_stockHour[0], g_stockHour[1], g_stockHour[2], FALSE);  // to the minute: it ran on behind the screen
    ++g_epoch;
    done();
    g_moved = false;
    endedLog();
    const int who = game::lead();
    util::notify("%s%s", moved ? (who == 1 ? "The living are back. You're Jason now, so you stay where you are" : who == 0 ? "The living are back. You're Lucia now, so you stay where you are" : "The living are back. You're somebody else now, so you stay where you are") : "The living are back, and so are you", said.c_str());
    if (g_unloaded) { WAIT(1500); skyTick(1e18); calmTick(1e18); }  // the menu goes too: nobody ticks any more
}
// What the game is doing (a scene, a loading screen, a change of character) is asked ten times a second, not each tick, and at once when your body is another one.
struct Facts { double next = 0; int lead = -1; bool switching = false, screen = false, black = false, scene = false; int mission = 0; Ped me; } g_facts;
void start() {
    if (g_state != kOff) { g_want = g_state != kEnding; return; }
    const int mission = weatherfix::missionNow();
    // With a multiplayer mod in the game there are other players about, and their people, cars and saves.
    const bool friends = GetModuleHandleW(L"vimp.asi") || GetModuleHandleW(L"vimp.dll");
    const char* why = friends ? "Zombie World is for single player" : mission > 0 ? "Not during a mission or an activity" : mission < 0 ? "Zombie World isn't made for this game version" : cutscene() || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) ? "Wait until you're in the game"
                      : sandbox::nocatZombies() ? "Turn Zombie Brawl off first" : blocked();
    if (const char* mode = why ? nullptr : current()) { util::notify("%s is still running: stop it first", mode); g_want = false; return; }
    if (why) util::notify("%s", why);
    if (why) { g_want = false; return; }
    if (zp::on() && !zp::there()) { util::notify("Wait until you are in the zombie city"); g_want = false; return; }
    g_walk = g_walkReady = false;  // the walkers stay until the screen is black
    g_city = zp::there(), g_cityAt.clear();
    if (g_city) g_parkMost = kMostParked;
    takeStock();
    g_stockHour[0] = g_stock.hour, g_stockHour[1] = g_stock.minute, g_stockHour[2] = g_stock.second, g_clockRan = true, g_stockSky = g_stock.sky, g_stockTo = g_stock.skyTo, g_stockPart = g_stock.skyPart;
    g_state = kStarting;
    g_moved = false, g_switchAt = -1e9;
    ui::close();
    screenIn(false);
    g_want = true;
    g_lead = game::lead();
    g_facts = {};
    g_diedAt = g_lastDown = -1e9, g_hospital = false;
    g_loadSince = 0;
    skyTick(1e18);
    g_calmUntil = 0;
    costNew();
    g_upSince = 0;
    g_body = game::me();
    g_count = {};
    g_told = 0;
    g_drawn = 0, g_given = false, g_took = false;
    g_rows[0] = g_rows[1] = -1, g_yours[0] = g_yours[1] = false;
    resetSpawn();
    const uint32_t epoch = ++g_epoch;
    if (jobs::post("Zombie World", [epoch] { if (epoch == g_epoch) startJob(epoch); })) return lawTick(1e18);  // no crime from here on
    g_state = kOff;
    g_stock.known = false;
    g_city = false;
    g_want = false;
    screenOut(0.0, 0.3);
    unhush();
    util::notify("One moment, then try again");
}
void end() {
    if (g_state == kOff) return util::notify("Zombie World isn't on");
    if (g_state == kEnding) return;
    if (g_state == kStarting) return finish("you ended it");
    g_state = kEnding;
    ui::close();
    screenIn(true);
    g_endAt = util::now();
    g_want = false;
    const uint32_t epoch = ++g_epoch;
    if (!jobs::post("Zombie World", [epoch] { if (epoch == g_epoch) endJob(epoch); })) finish("you ended it");
}
template <class F> void timed(int part, F f) { const double from = msNow(); f(); const double ms = msNow() - from; g_part[part].sum += ms, g_part[part].worst = std::max(g_part[part].worst, ms); }
void starsDraw() {  // where the game has its own
    if (!lawHeld() || ui::hidden() || g_screen.on || g_facts.scene || (g_state != kOn && g_state != kOff)) return;
    for (int i = 0; i < g_drawn; ++i) ui::nocatStar(0.9754f - 0.0188f * float(i), 0.040f, 0.0150f, 0xECEAE6FFu);
}
void factsTick(double now, const Ped& me) {
    Facts& f = g_facts;
    if (now < f.next && f.next - now < 1.0 && f.me == me) return;
    f.next = now + 0.1, f.me = me;
    f.lead = game::lead(), f.switching = yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()), f.screen = loadingScreen(), f.black = Fade::black(), f.scene = cutscene(), f.mission = weatherfix::missionNow();
}
void run(double now) {
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    // Another character: it goes on round them. The clock and the sky stay as they are.
    factsTick(now, me);
    const Facts& f = g_facts;
    const int lead = f.lead;
    const bool busy = f.black || f.switching;  // loading()
    if (f.switching) { g_switchAt = now; g_upSince = 0; return; }
    if (lead >= 0 && g_lead >= 0 && lead != g_lead) util::log("zworld: you're somebody else now (%d, was %d): it goes on", lead, g_lead), g_lead = lead, g_body = me, g_switchAt = now;
    const bool switched = now - g_switchAt < 45.0;
    // A save was loaded: a loading screen or another body, and everyone we made is gone at once. Coming back after a death leaves them where they are.
    const bool screen = f.screen, other = !(me == g_body);
    if (g_state == kOn && !switched && !(now >= g_lastDown && now - g_lastDown < 60.0) && (screen || other || busy) && g_z.size() >= 3 && std::none_of(g_z.begin(), g_z.end(), [](const Dead& z) { return game::exists(z.p); })) return finish("the game loaded", kTheirs);
    if (!screen && !busy) g_body = me;
    if (f.mission == 1) return finish("a mission began");
    if (g_state == kOn && !failsafe::nocatWorldHeld()) return finish("the saves can't be held");
    const bool down = dead(me);
    if (down) g_diedAt = g_lastDown = now;
    // The game shows a scene of its own as you leave the hospital: that one doesn't end it. A mission's does, above.
    if (!f.scene) g_hospital = false;
    else if (g_hospital || (now >= g_lastDown && now - g_lastDown < 60.0)) {
        if (!std::exchange(g_hospital, true)) util::log("zworld: the scene after you went down: it goes on");
        g_lastDown = now, g_upSince = 0, g_loadSince = 0;
        if (g_on && g_state == kOn) hushTick(now, me);
        return;
    } else return finish("a cutscene began");
    deathTick(down);
    if (down || screen || busy) g_upSince = 0;
    else if (g_upSince <= 0) g_upSince = now;
    else if (now - g_upSince > 2.0 && g_diedAt > 0) g_diedAt = -1e9, afterDeath();  // up and about again: the next loading screen is a real one
    if (!screen || switched || teleport::busy() || now - g_diedAt < 45.0) g_loadSince = 0;
    else if (g_loadSince <= 0) g_loadSince = now;
    else if (now - g_loadSince > 1.5) return finish("the game loaded", kTheirs);
    if (g_fade.wanted) {
        coverControls();
        if (now - g_fade.since > 30.0) { util::log("zworld: the screen was black too long"); g_fade.in(500); screenOut(0.3, 0.6); letGo(); focusBack(); g_dark = false; }
    }
    if (!g_on) return;
    timed(5, [&] { hushTick(now, me); });
    if (g_city) timed(0, [&] { ownTick(now); });
    timed(0, [&] { sweepTick(now, 16, g_dark ? 4.0 : 1.0); });
    if (g_state != kOn || busy || teleport::busy() || (zp::on() && !zp::there())) return;  // the last: on the way into the zombie city, or out of it
    timed(1, [&] { quietTick(now, me); });
    timed(2, [&] { mindTick(now, me, down); });
    timed(6, [&] { attackTick(now); });
    timed(3, [&] { hateTick(now); soundTick(now); guardsTick(now); if (!down) hordeTick(now, me), meetTick(now, me); });
    if (!down) timed(4, [&] { spawnTick(now, me); });
}
}  // namespace

bool on() { return g_on; }
bool settling() { return !g_on && g_state == kOff && util::now() < g_settle; }  // world.cpp
// For the zombie city (ported_zplace.cpp): it may be entered while this runs, and its way home may be ours.
bool canMove() { return g_state == kOn && !g_city; }
bool clockRan() { return g_clockRan; }
void moveIn() { cityCome(); }
bool firstPlace(Vector3* at, float* heading) { if (!g_owed.known) return false; *at = g_owed.at, *heading = g_owed.heading; return true; }
bool wayHome() { return cityHome(); }
void homeDone(bool there) { cityForget(); if (there && g_state == kOff) letGo(); }  // there: you came back; else the city went without that
bool clockHeld() { return g_mood.on; }  // for world::clockBack
bool mine(const Entity& e) { if (g_on || g_walk) for (const Dead& z : g_z) if (z.p == e) return true; return false; }
bool unarmed(const Entity& e) { return mine(e) && !(e == game::me()); }  // game.cpp, weapons.cpp, spawn.cpp: never gets a weapon
bool outOfWorld(const Entity& e) { return ownHidden(e) || (g_on && (parked(e) || std::any_of(g_hidden.begin(), g_hidden.end(), [&](const Hidden& h) { return h.e == e; }))); }  // game.cpp: kept aside, no row should find them
void hunt(const Ped& p, const Ped& foe) { if (g_on && g_state == kOn) sendAfter(p, foe, util::now()); }  // feud.h
bool empties(int which, int row) {  // world.cpp, each frame: your traffic (0) and people (1) rows; one you change while it's on wins
    if (!g_on) return false;
    if (g_rows[which] < 0) g_rows[which] = row;
    g_yours[which] = row != g_rows[which];
    return !g_yours[which];
}
// player.cpp: Set Wanted Level and Lock Wanted Level. Raising the level is what makes the game say "Crime reported" and send police, so meanwhile it isn't raised:
// the stars are drawn. false: not ours, the game's own way.
bool stars(int level) {
    if (!lawHeld()) {
        if (level > 0 && g_calmUntil > 0) calmTick(1e18);  // it is over, and you want them
        return false;
    }
    g_drawn = std::clamp(level, 0, 6);
    if (!g_drawn) return true;
    static double s_said = -1e9;
    if (const double now = util::now(); now - s_said > 60.0 || now < s_said) s_said = now, util::notify("Only the stars: no police come now");
    return true;
}
int shown(int real) { return lawHeld() ? g_drawn : real; }  // player.cpp: the level its rows go by
bool calming() { return g_calmUntil > 0; }  // player.cpp: Lock Wanted Level waits that long
void noCrimeNotice(const char* who, bool on) {
    const auto k = std::find(g_quietFor.begin(), g_quietFor.end(), who ? who : "");
    if (on == (k != g_quietFor.end())) return;
    if (on) { g_quietFor.push_back(who ? who : ""); if (g_state == kOff) g_drawn = 0; return lawTick(1e18); }
    g_quietFor.erase(k);
    if (g_state != kOff || !g_quietFor.empty()) return;
    g_drawn = 0;
    calmAfter(6.0);
}
void cover(double now) { screenDraw(now); }  // main.cpp, after everything else that draws: nothing of the menu's shows over the loading screen
void tick(double now) {
    hintDraw(now);
    if (g_drawn > 0) starsDraw();
    noCrimeNotice("zombie city", zp::on());  // in there without Zombie World too
    lawTick(now);
    carsLateTick(now);
    skyTick(now);
    static bool s_row = false;
    if (const bool want = g_state == kOn; want != s_row) {  // here and not in start() and end(): those run inside a row
        s_row = want;
        ui::nocatTopRow("End Zombie World", "Everyone and everything comes back as it was.", want ? std::function<void()>([] { end(); }) : nullptr);
    }
    if (g_state == kOff || !g_city) ownTick(now);
    if (g_state == kOff) {
        const double from_ = msNow();
        walkTick(now);
        if (g_walk) { const double ms_ = msNow() - from_; g_ownCost.sum += ms_, ++g_ownCost.n, g_ownCost.worst = std::max(g_ownCost.worst, ms_); }
    }
    if (g_state == kOff) return settleTick(now), calmTick(now);
    if (g_state == kEnding && now - g_endAt > 30.0) return finish("it took too long");
    const auto listed = [] { double s = 0; for (int i = 0; i < 7; ++i) s += g_part[i].sum; return s; };
    const double from = msNow(), before = listed();
    run(now);
    const double ms = msNow() - from, rest = std::max(0.0, ms - (listed() - before));
    g_part[7].sum += rest, g_part[7].worst = std::max(g_part[7].worst, rest);
    g_cost.sum += ms, ++g_cost.n, g_cost.worst = std::max(g_cost.worst, ms);
}
void off() {  // Turn Everything Off, and the menu being unloaded: the ordinary end, with the way back. Its job runs without the menu too
    if (g_state == kOn) return end();
    if (g_state == kStarting) finish(nullptr);
    if (g_state == kOff) skyTick(1e18), calmTick(1e18);
}
void install() {
    util::onPluginUnload([] { finish(nullptr); if (!g_quietFor.empty()) g_quietFor.clear(), calmAfter(1.0); carsLateTick(1e18); unblock(); walkOff(); ownOff(); skyTick(1e18); calmTick(1e18); lateTick(util::now() + 60); });
    const int fun = page("Sandbox");
    if (fun < 0) return util::log("zworld: no page for its rows");
    const int more = ui::create("Zombie World Settings");
    ui::get(more)
        .list("Zombies", &g_many, {"Few", "Normal", "Many"}, "How many are around you at once.").saveAs("How Many Zombies")
        .list("Runners", &g_run, {"None", "A Few", "Many"}, "How many of them run once they notice you.")
        .list("Mood", &g_moodKind, {"Dead City", "Dusk", "Overcast Day", "Night", "Leave It"}, "The hour and the sky, kept until you end it.", [] { if (g_on && g_state == kOn) mood(), cityTold(); })
        .list("Fog", &g_fog, {"Thick", "Light", "None"}, "How far you see. It belongs to the Dead City mood.", [] { if (g_on && g_state == kOn && g_moodKind == kDeadCity) mood(), cityTold(); })
        .list("City Lights", &g_lights, {"Almost None", "Off", "Normal"}, "Almost None leaves a street lamp on here and there.", [] { if (g_on && g_state == kOn) lightsOut(), cityTold(); })
        .list("Survivors", &g_surv, {"None", "Rare"}, "Now and then somebody else is still alive. Walk up to them and they may come with you.");
    ui::get(fun)
        .toggle("Zombie World", &g_want, "The world loads again, dark and full of the dead. Missions, events and saves wait until you end it.", [] { if (g_want) start(); else end(); })
        .noSave()
        .action("End Zombie World", "Everything comes back as it was, and you to where you were.", [] { end(); })
        .link("Zombie World Settings", more, "How many, how fast, the mood, the lights, the fog and survivors.");
}
}  // namespace nocat::ported_zworld
