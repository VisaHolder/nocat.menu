// The other half of ported_modes.cpp: the beach landing on World > Game Modes, smarter and wilder traffic on World > Traffic & Peds, the police's
// response on Wanted Level and the builder's scenes on Builder.
//   Beach Landing                 Dia D, Buzzacaro, da3394f (MIT)                     github.com/Buzzacar0/dia-d
//   Smart Traffic                 Kronos-True-Traffic, KronosQC, 1f6e7d7 (MIT)        github.com/KronosQC21/Kronos-True-Traffic
//   Wild Streets, police response VISE, letilav0, fc9d801 (MIT)
//   Street Chaos                  Chaos VI, Ghostdudes, 24b53eb (MIT)
//   Scenes                        Riptide, Dev-gu, 985b8b1 (MIT)
// The licences are in licenses/ported/modes.txt.
#include "kerosene.h"
namespace nocat::ported_zworld { bool mine(const Entity& e); }  // Zombie World's zombies are the street, though the menu made them
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace world { void copsBack(); float pace(); }  // world.cpp: No Random Police, Game Speed (0: the menu has the time)
namespace weather { void windBack(); }                // weather.cpp: the Wind row
namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool alive(const Ped& p);
bool loading();
const char* blocked();
bool begin(const char* name, void (*stop)(const char*));
void ended();
void stopAll(const char* why);
float rnd(float lo, float hi);
float faceTo(const Vector3& from, const Vector3& to);
void gone(Entity e);
bool hate(const Ped& x, const Ped& y);
void calm();
void noPolice(const Ped& me);
void policeBack();
int page(const char* title);
void bar(const std::string& s, uint32_t edge);
}  // namespace nocat::modes

namespace nocat::ported_modes2 {
using namespace nocat::modes;

// ==== Beach Landing (Dia D): boats full of soldiers land on Ocean Beach, against rifles, tanks, jets and shells ====
namespace beach {
namespace {
constexpr int kShell = 40, kSmoke = 13, kRocket = 38, kBomb = 6;  // the game's explosion types, as Dia D found them
constexpr const char *kFriend = "ex_puzzsubstn_m_00", *kFoe = "ex_secrelm_m_00", *kBoat = "dinghy", *kTank = "rhino", *kJet = "lazer";
int g_boatsN = 6, g_foesN = 24, g_tanksN = 2, g_jetsN = 3;
float g_shells = 1.f;
bool g_want = false, g_inBoat = true, g_storm = true;
enum class State { Idle, Coming, On, Won };
State g_state = State::Idle;
struct Boat { Vehicle v; Ped pilot; std::vector<Ped> crew; Vector3 to; double left = 0; bool landed = false; };
struct Jet { Vehicle v; double nextBomb = 0; };
std::vector<Boat> g_boats;
std::vector<Ped> g_friends, g_foes, g_drivers;
std::vector<Vehicle> g_tanks;
std::vector<Jet> g_jets;
Vector3 g_sand;  // where the sand meets the water; the sea is to the east
uint32_t g_epoch = 0;
Hash g_ours = 0, g_theirs = 0;
int g_hour = -1, g_minute = 0;
double g_nextShell = 0, g_nextAim = 0, g_nextJets = 0, g_wonAt = 0;
bool g_told = false;

bool waterZ(const Vector3& at, float* z) {
    alignas(16) float h[4] = {};
    if (!yes(WATER::GET_WATER_HEIGHT_NO_WAVES(at, reinterpret_cast<Any>(h))) || !std::isfinite(h[0])) return false;
    *z = h[0];
    return true;
}
bool findSand(float y, Vector3* out) {  // from the city toward the sea until the water is above the ground
    float last = 0;
    bool had = false;
    for (float x = 1700.f; x < 2700.f; x += 4.f) {
        float gz = 0, wz = 0;
        const bool g = game::groundZ(game::vec(x, y, 80.f), &gz), w = waterZ(game::vec(x, y, 80.f), &wz);
        if (w && (!g || wz > gz + 0.6f)) {
            if (!had) continue;
            *out = game::vec(x - 6.f, y, last);
            return true;
        }
        if (g) { last = gz; had = true; }
    }
    return false;
}
void clear() {
    ++g_epoch;
    for (Boat& b : g_boats) { for (Ped& p : b.crew) gone(p); gone(b.pilot); gone(b.v); }
    for (auto* all : {&g_friends, &g_foes, &g_drivers}) { for (Ped& p : *all) gone(p); all->clear(); }
    for (Vehicle& v : g_tanks) gone(v);
    for (Jet& j : g_jets) gone(j.v);
    g_boats.clear();
    g_tanks.clear();
    g_jets.clear();
    if (g_hour >= 0) {
        CLOCK::SET_CLOCK_TIME(g_hour, g_minute, 0, FALSE);
        MISC::SET_RAIN(-1.f);
        weather::windBack();
        g_hour = -1;
    }
    policeBack();
    calm();
    if (g_ours) PED::REMOVE_RELATIONSHIP_GROUP(g_ours);
    if (g_theirs) PED::REMOVE_RELATIONSHIP_GROUP(g_theirs);
    g_ours = g_theirs = 0;
}
void stop(const char* why) {
    if (g_state == State::Idle) return;
    g_state = State::Idle;
    g_want = false;
    clear();
    ended();
    if (why) util::notify("The landing is over: %s", why);
}
Ped soldier(const char* model, const Vector3& at, float heading, Hash side, const char* kit, int accuracy) {
    const uint64_t key = util::modelKey(model);
    Ped p;
    if (!game::loadModel(key, 5000) || !game::createPed(key, at, heading, &p) || !game::exists(p)) return Ped{};
    game::releaseModel(key);
    PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, side);
    WEAPON::_GIVE_WEAPON_COLLECTION_TO_PED(p, util::joaat(kit), 0x066532DDu);  // the game's own kits; the reason "LoadOut"
    PED::SET_PED_ACCURACY(p, accuracy);
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 7, TRUE);   // always fights
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 23, TRUE);
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 43, TRUE);  // never runs
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 8, FALSE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    return p;
}
bool vehicle(const char* model, const Vector3& at, float heading, Vehicle* out) {
    const uint64_t key = util::modelKey(model);
    if (!game::loadModel(key, 6000) || !game::createVehicle(key, at, heading, out) || !game::exists(*out)) return false;
    game::releaseModel(key);
    VEHICLE::SET_VEHICLE_ENGINE_ON(*out, TRUE, TRUE, FALSE);
    return true;
}
void put(const Ped& p, const Vehicle& v, int seat) { PED::SET_PED_INTO_VEHICLE(p, v, seat); }
void work(uint32_t epoch) {  // worker fiber
    auto off = [&] { return epoch != g_epoch; };
    teleport::Request there;
    there.to = game::vec(1950.f, 300.f, 0.f);
    there.label = "the beach";
    there.quiet = true;
    if (!teleport::land(there).ok) { if (!off()) stop("couldn't get to the beach"); return; }
    if (off()) return;
    Vector3 sand;
    bool found = false;
    for (int tries = 0; tries < 6 && !found && !off(); ++tries) {  // until the shore around it has loaded
        for (float y : {300.f, 200.f, 450.f, 100.f, 600.f}) if ((found = findSand(y, &sand))) break;
        if (!found) WAIT(700);
    }
    if (off()) return;
    if (!found) return stop("the shore didn't load");
    const Ped me = game::me();
    g_sand = sand;
    g_hour = CLOCK::GET_CLOCK_HOURS();
    g_minute = CLOCK::GET_CLOCK_MINUTES();
    CLOCK::SET_CLOCK_TIME(6, 20, 0, FALSE);
    if (g_storm) { MISC::SET_RAIN(0.7f); MISC::SET_WIND_SPEED(9.f); }
    noPolice(me);
    alignas(16) uint32_t a[4] = {}, b[4] = {};
    PED::ADD_RELATIONSHIP_GROUP(int(util::joaat("NOCAT_LANDING")), reinterpret_cast<Any>(a));
    PED::ADD_RELATIONSHIP_GROUP(int(util::joaat("NOCAT_SHORE")), reinterpret_cast<Any>(b));
    g_ours = a[0] ? a[0] : util::joaat("NOCAT_LANDING");
    g_theirs = b[0] ? b[0] : util::joaat("NOCAT_SHORE");
    const Hash mine = PED::GET_PED_RELATIONSHIP_GROUP_HASH(me);
    for (auto side : {std::make_pair(g_ours, g_theirs), std::make_pair(g_theirs, g_ours), std::make_pair(g_theirs, mine), std::make_pair(mine, g_theirs)})
        PED::SET_RELATIONSHIP_BETWEEN_GROUPS(5, side.first, side.second);
    PED::SET_RELATIONSHIP_BETWEEN_GROUPS(1, g_ours, mine);
    PED::SET_RELATIONSHIP_BETWEEN_GROUPS(1, mine, g_ours);
    const Vector3 sea = game::vec(sand.x + 250.f, sand.y, sand.z);
    for (int i = 0; i < g_foesN && !off(); ++i) {  // every third with a machine gun
        Vector3 at = game::vec(sand.x - rnd(28.f, 70.f), sand.y + rnd(-70.f, 70.f), sand.z + 2.f);
        float z = 0;
        if (game::groundZ(game::vec(at.x, at.y, at.z + 40.f), &z)) at.z = z + 0.1f;
        const Ped p = soldier(kFoe, at, faceTo(at, sea), g_theirs, i % 3 ? "lo_airforce_rifle" : "lo_ag_tss_heavymg", 22);
        if (p.valid()) { if (off()) return gone(p); g_foes.push_back(p); }
        if ((i & 3) == 3) WAIT(0);
    }
    if (off()) return;
    if (g_foes.empty()) return stop("the game refused the soldiers here");
    for (int i = 0; i < g_tanksN && !off(); ++i) {
        Vector3 at = game::vec(sand.x - 85.f, sand.y + (float(i) - float(g_tanksN - 1) * 0.5f) * 45.f, sand.z + 2.f);
        float z = 0;
        if (game::groundZ(game::vec(at.x, at.y, at.z + 40.f), &z)) at.z = z + 0.5f;
        Vehicle t;
        if (!vehicle(kTank, at, faceTo(at, sea), &t)) continue;
        const Ped d = soldier(kFoe, game::vec(at.x, at.y, at.z + 3.f), 0.f, g_theirs, "lo_airforce_rifle", 30);
        if (off()) { gone(d); return gone(t); }
        if (d.valid()) { put(d, t, -1); g_drivers.push_back(d); }
        g_tanks.push_back(t);
    }
    bool aboard = false;
    for (int i = 0; i < g_boatsN && !off(); ++i) {
        const float side = (float(i) - float(g_boatsN - 1) * 0.5f) * 16.f;
        Vector3 at = game::vec(sand.x + 230.f + rnd(0.f, 40.f), sand.y + side, 1.f);
        float wz = 0;
        if (waterZ(game::vec(at.x, at.y, 60.f), &wz)) at.z = wz + 0.6f;
        Boat boat;
        boat.to = game::vec(sand.x - 6.f, sand.y + side, sand.z);
        if (!vehicle(kBoat, at, faceTo(at, boat.to), &boat.v)) continue;
        const Vector3 above = game::vec(at.x, at.y, at.z + 2.f);
        boat.pilot = soldier(kFriend, above, 0.f, g_ours, "lo_airforce_rifle", 45);
        if (boat.pilot.valid()) put(boat.pilot, boat.v, -1);
        for (int s = 0; s < 3; ++s) {
            if (!aboard && s == 0 && g_inBoat && !off()) { put(me, boat.v, 0); aboard = true; continue; }
            const Ped p = soldier(kFriend, above, 0.f, g_ours, "lo_airforce_rifle", 45);
            if (p.valid()) { put(p, boat.v, s); boat.crew.push_back(p); }
        }
        if (off()) { for (Ped& p : boat.crew) gone(p); gone(boat.pilot); return gone(boat.v); }
        if (boat.pilot.valid()) TASK::TASK_VEHICLE_DRIVE_TO_COORD(boat.pilot, boat.v, boat.to, 16.f, 0, 0u, 0x00104083, 3.f, 40.f);
        boat.left = util::now();
        g_boats.push_back(boat);
        WAIT(0);
    }
    if (off()) return;
    const double now = util::now();
    g_nextShell = now + 1.0;
    g_nextAim = now + 2.0;
    g_nextJets = now + 6.0;
    g_told = false;
    g_state = State::On;
    util::notify("%d boats against %d soldiers and %d tanks. Take the beach", int(g_boats.size()), int(g_foes.size()), int(g_tanks.size()));
}
void start() {
    if (!begin("The landing", stop)) { g_want = false; return; }
    clear();
    g_state = State::Coming;
    const uint32_t epoch = g_epoch;
    if (!jobs::post("Beach landing", [epoch] { if (epoch == g_epoch) work(epoch); })) stop("the menu is busy, try again");
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }
Ped nearest(const Vector3& from, const std::vector<Ped>& all, float reach) {
    Ped best;
    for (const Ped& p : all) {
        if (!alive(p)) continue;
        const float d = game::dist(from, game::coords(p));
        if (d < reach) { reach = d; best = p; }
    }
    return best;
}
void boom(const Vector3& at, int type, float scale, float shake) { FIRE::ADD_EXPLOSION(at, type, scale, TRUE, FALSE, shake); }
void sendJets() {
    for (Jet& j : g_jets) gone(j.v);
    g_jets.clear();
    const uint32_t epoch = g_epoch;
    const Vector3 sand = g_sand;
    const int n = g_jetsN;
    jobs::post("Jets", [epoch, sand, n] {
        const float side = rnd(-90.f, 90.f);
        for (int i = 0; i < n && epoch == g_epoch; ++i) {  // in from the sea, over the beach, toward the city
            const Vector3 at = game::vec(sand.x + 650.f, sand.y + side + float(i) * 35.f, sand.z + 140.f + float(i) * 12.f);
            Jet j;
            if (!vehicle(kJet, at, faceTo(at, game::vec(sand.x, at.y, at.z)), &j.v)) continue;
            if (epoch != g_epoch) return gone(j.v);
            j.nextBomb = util::now() + 2.0;
            g_jets.push_back(j);
        }
    });
}
void tick(double now) {
    if (g_state != State::On && g_state != State::Won) return;
    const Ped me = game::me();
    if (!alive(me)) return stop("you died");
    const Vector3 mine = game::coords(me);
    if (game::dist(mine, g_sand) > 900.f) return stop("you left the beach");
    for (Boat& b : g_boats) {  // on the sand, or stuck for 45 s: out they get
        if (b.landed || !game::exists(b.v)) continue;
        if (game::dist(game::coords(b.v), b.to) >= 18.f && now - b.left <= 45.0) continue;
        b.landed = true;
        b.crew.push_back(b.pilot);
        for (Ped& p : b.crew) if (alive(p)) TASK::TASK_LEAVE_ANY_VEHICLE(p, 0, 0);
        for (Ped& p : b.crew) if (p.valid()) g_friends.push_back(p);
        b.crew.clear();
        b.pilot = Ped{};
        if (yes(PED::IS_PED_IN_VEHICLE(me, b.v, FALSE, FALSE, FALSE))) TASK::TASK_LEAVE_ANY_VEHICLE(me, 0, 0);
        if (!g_told) { g_told = true; util::notify("They're landing. Up the beach"); }
    }
    static int s_foes = 0, s_friends = 0;
    if (now >= g_nextAim) {  // everyone goes for whoever is nearest
        g_nextAim = now + 2.5;
        noPolice(me);
        std::vector<Ped> targets = g_friends;
        targets.push_back(me);
        s_foes = s_friends = 0;
        for (const Ped& p : g_friends) {
            if (!alive(p)) continue;
            ++s_friends;
            if (yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE))) continue;
            const Ped t = nearest(game::coords(p), g_foes, 400.f);
            if (t.valid()) TASK::TASK_COMBAT_PED(p, t, 0u, 0, 0, 0);
        }
        for (const Boat& b : g_boats) for (const Ped& p : b.crew) s_friends += alive(p);
        for (const Ped& p : g_foes) {
            if (!alive(p)) continue;
            ++s_foes;
            const Ped t = nearest(game::coords(p), targets, 300.f);
            if (t.valid()) TASK::TASK_COMBAT_PED(p, t, 0u, 0, 0, 0);
        }
        for (const Ped& p : g_drivers) if (alive(p)) TASK::TASK_COMBAT_PED(p, me, 0u, 0, 0, 0);
        if (!s_foes && g_state == State::On) {
            g_state = State::Won;
            g_wonAt = now;
            util::notify("The beach is yours");
            for (int i = 0; i < 8; ++i) boom(game::vec(g_sand.x - rnd(40.f, 120.f), g_sand.y + rnd(-80.f, 80.f), g_sand.z + 60.f), kRocket, 0.4f, 0.f);
        }
    }
    if (g_state == State::Won) {
        if (!ui::hidden()) bar(util::fmt("The beach is yours   %d of your side still up", s_friends), ui::accent());
        if (now - g_wonAt > 20.0) stop("you won");
        return;
    }
    if (!ui::hidden()) bar(util::fmt("%d defenders   %d on your side", s_foes, s_friends), ui::accent());
    if (g_shells > 0.f && now >= g_nextShell) {  // on the water around the boats, or on the sand; one in five is smoke
        g_nextShell = now + double(rnd(0.5f, 1.5f) / g_shells);
        const bool wet = rand() % 2 == 0;
        Vector3 at = game::vec(g_sand.x + (wet ? rnd(-10.f, 200.f) : rnd(-60.f, 5.f)), g_sand.y + rnd(-90.f, 90.f), g_sand.z);
        float z = 0;
        if (wet && waterZ(game::vec(at.x, at.y, 50.f), &z)) at.z = z;
        else if (game::groundZ(game::vec(at.x, at.y, at.z + 40.f), &z)) at.z = z;
        if (game::dist(at, mine) > 14.f) boom(at, rand() % 5 ? kShell : kSmoke, 1.f, 0.35f);
    }
    if (g_jetsN > 0 && now >= g_nextJets) { g_nextJets = now + 40.0; sendJets(); }
    for (size_t i = 0; i < g_jets.size();) {
        Jet& j = g_jets[i];
        if (!game::exists(j.v)) { g_jets.erase(g_jets.begin() + long(i)); continue; }
        ENTITY::SET_ENTITY_VELOCITY(j.v, game::vec(-75.f, 0.f, 0.f));
        const Vector3 at = game::coords(j.v);
        const float out = at.x - g_sand.x;  // above 0: still over the sea
        if (out < 30.f && out > -140.f && now >= j.nextBomb) {
            j.nextBomb = now + 0.35;
            Vector3 hit = game::vec(at.x, at.y, g_sand.z);
            float z = 0;
            if (game::groundZ(at, &z)) hit.z = z;
            if (game::dist(hit, mine) > 12.f) boom(hit, kBomb, 1.f, 0.6f);
        }
        if (out < -800.f) { gone(j.v); g_jets.erase(g_jets.begin() + long(i)); continue; }
        ++i;
    }
}
int build() {
    const int id = ui::create("Beach Landing");
    ui::get(id)
        .toggle("Start the Landing", &g_want, "Takes you to Ocean Beach at dawn, in a boat full of soldiers. Bring a gun and clear the defenders off the sand.", toggle)
        .noSave()
        .toggle("Ride in the First Boat", &g_inBoat, "Off: you wait on the beach.")
        .toggle("Rain and Wind", &g_storm, "Bad weather for the landing. It goes back after.")
        .integer("Boats", &g_boatsN, 1, 12, 1, "%d", "Four soldiers in each.")
        .integer("Defenders", &g_foesN, 4, 60, 2, "%d", "Every third one has a machine gun.")
        .integer("Tanks", &g_tanksN, 0, 6, 1, "%d", "They stand behind the defenders.")
        .integer("Jets", &g_jetsN, 0, 8, 1, "%d", "They come over every 40 seconds and drop bombs.")
        .real("Shells", &g_shells, 0.f, 5.f, 0.25f, "%.2f/s", "How many a second come down on the water and the sand.");
    return id;
}
}  // namespace
}  // namespace beach

// ==== Smart Traffic: Kronos True Traffic, its own logic.h, lanes.cpp and traffic.cpp ====
// Decisions that need neither the game nor ViceHook, so they can be tested on their own.

namespace logic {

struct Vec2 { float x, y; };

// Where `point` is seen from `from` facing the unit vector `forward`: metres ahead and metres to the right.
inline void Relative(Vec2 from, Vec2 forward, Vec2 point, float& ahead, float& right)
{
    const float dx = point.x - from.x, dy = point.y - from.y;
    ahead = dx * forward.x + dy * forward.y;
    right = dx * forward.y - dy * forward.x;
}

// ---- Driver personalities ------------------------------------------------------------------------------------------

enum class Personality { Calm, Normal, Aggressive };

struct Style {
    float speed;       // times the speed the road allows
    float reaction;    // seconds before they answer
    float signalTime;  // seconds of indicator before they move
    float nerve;       // SET_DRIVER_AGGRESSIVENESS
    float ability;     // SET_DRIVER_ABILITY
};

inline Style StyleOf(Personality p)
{
    switch (p) {
    case Personality::Calm: return {0.90f, 0.5f, 1.5f, 0.0f, 1.0f};
    case Personality::Aggressive: return {1.15f, 1.5f, 0.6f, 1.0f, 0.8f};
    default: return {1.00f, 1.0f, 1.0f, 0.4f, 0.9f};
    }
}

// The same car always gets the same number.
inline uint32_t Roll(uint64_t a, uint64_t b, uint64_t salt)
{
    uint64_t h = a ^ (b * 0x9E3779B97F4A7C15ull) ^ salt;
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBull;
    h ^= h >> 31;
    return static_cast<uint32_t>(h % 100);
}

inline Personality PersonalityOf(uint64_t a, uint64_t b, int calmPercent, int aggressivePercent)
{
    const int roll = static_cast<int>(Roll(a, b, 1));
    if (roll < aggressivePercent)
        return Personality::Aggressive;
    return roll < aggressivePercent + calmPercent ? Personality::Calm : Personality::Normal;
}

// ---- Weather and night ---------------------------------------------------------------------------------------------

// rain, snow, fog: 0..1. Returns the factor careful drivers put on their speed.
inline float CautionFactor(float rain, float snow, float fog, int hour)
{
    auto unit = [](float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; };
    float f = 1.0f - 0.20f * unit(rain) - 0.30f * unit(snow) - 0.20f * unit(fog);
    if (hour >= 20 || hour < 6)
        f -= 0.08f;
    return f < 0.6f ? 0.6f : f;
}

// ---- Crashes -------------------------------------------------------------------------------------------------------

// Hard braking is about 1 g. Losing speed at twice that, and more than a little of it, is a hit.
inline bool IsCrash(float speedBefore, float speedNow, float seconds)
{
    const float lost = speedBefore - speedNow;
    return seconds > 0.0f && seconds < 0.5f && lost > 2.5f && lost / seconds > 20.0f;
}

// ---- Route speeds --------------------------------------------------------------------------------------------------

constexpr int kMaxPoints = 35;

// What was last written to a route, by road node, so a factor is always put on the game's own speed and never twice.
struct SpeedMemory {
    struct Point { uint32_t node; float original, written; };
    Point point[kMaxPoints];
    int count = 0;
};

// Scales the speeds (m/s) of a route in place. A factor of 1 puts the game's own speeds back.
inline void ScaleSpeeds(const uint32_t* node, float* speed, int n, float factor, SpeedMemory& memory)
{
    if (n > kMaxPoints)
        n = kMaxPoints;
    float original[kMaxPoints];
    for (int i = 0; i < n; i++) {
        original[i] = speed[i];
        for (int j = 0; j < memory.count; j++)
            if (memory.point[j].node == node[i] && std::fabs(memory.point[j].written - speed[i]) < 1e-3f)
                original[i] = memory.point[j].original;
    }
    SpeedMemory next;
    for (int i = 0; i < n; i++) {
        const float base = original[i];
        if (!(base > 1.0f && base < 70.0f)) // points without a speed of their own hold a huge number
            continue;
        float f = factor;
        if (factor > 1.0f) { // a point slower than the road around it is a bend: no extra speed there
            float top = base;
            for (int j = i > 4 ? i - 4 : 0; j < n && j <= i + 4; j++)
                if (original[j] < 70.0f && original[j] > top)
                    top = original[j];
            const float straight = (base / top - 0.6f) / 0.35f;
            f = 1.0f + (factor - 1.0f) * (straight < 0 ? 0 : straight > 1 ? 1 : straight);
        }
        float to = base * f;
        if (factor > 1.0f && to > 54.0f)
            to = base > 54.0f ? base : 54.0f;
        speed[i] = to;
        if (std::fabs(to - base) > 1e-3f)
            next.point[next.count++] = {node[i], base, to};
    }
    memory = next;
}

} // namespace logic
// Lane changes and route speeds, through the game's memory. GTA VI 1.0.2.1 (build 1794606036) only.

namespace lanes {

enum class Result {
    Started,  // the new lane is in the car's plan
    Keeping,  // the game was changing to that side by itself: now it stays there
    Busy,     // the game is changing to the other side
    NoLane,   // no lane on that side that goes on long enough
    NoRoute,  // not an ambient traffic car, or its route can't be read
    Failed,   // a game function faulted: lanes are off until the plugins reload
};

// False on an unknown game build; `why` then says what did not match.
bool Init(char* why, size_t capacity);
bool Ready();

// True when the lane on that side (1 right, -1 left) goes on for at least `metres` beside the car.
bool HasLane(const Entity& car, const Vector3& position, int side, float metres);
// side: 1 right, -1 left. The change begins `lead` metres ahead and is done `length` metres after that.
Result ChangeLane(const Entity& car, const Vector3& position, int side, float lead, float length);
// The side the game is changing this car to by itself: 1, -1, or 0 for none.
int GameChange(const Entity& car, const Vector3& position);
// Cancels a change the game started toward `side`, so a car that made room does not come straight back.
void StayOut(const Entity& car, const Vector3& position, int side);

// Scales the speeds of the car's route until it is set back to 1.
void SetSpeed(const Entity& car, float factor);
// Call every frame: the game rebuilds routes all the time, so speeds and lane curves have to be put back.
void Tick();
// Gives the car its own speeds back and forgets it.
void Release(const Entity& car);
void ReleaseAll();

}  // namespace lanes

// Every entry of a car's node list (AI part +0x5D0: 8 bytes each, +0 road node, +4 link, +6 lane counted from the left)
// says which lane it drives in from there on. The game builds the route from that list, so a lane written there becomes
// the car's own plan: its line, bends, brakes and who it minds all follow. A route point's +0xA4 is a part of a lane on
// top of that; it turns the step into a curve. The route has its point count at +0x15F0 and 0xA0-byte points:
// +0x20 lane centre, +0x68 road node, +0x78 speed m/s, +0x8C lane width, +0xAD planned lane (high half).

namespace lanes {
namespace {

constexpr uint32_t kBuild = 1794606036u; // Xbox Series 1.0.2.1

struct Function { uintptr_t rva; uint8_t start[8]; };
constexpr Function kResolve{0x00D35050, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22}};   // vehicle* (Entity*)
constexpr Function kComponent{0x04FE39F0, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}}; // ai* (uint32 index)
constexpr Function kFindTask{0x04F3EA40, {0x44, 0x8B, 0x41, 0x10, 0x41, 0x83, 0xF8, 0xFF}};  // task* (manager*, uint32)
constexpr Function kMind{0x04E24670, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}};      // AI part* (uint32 index)
constexpr Function kPickLanes{0x002F4CC0, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x4C}}; // (list*, int from, vec*)
constexpr Function kFromList{0x002F4B70, {0x48, 0x83, 0xEC, 0x38, 0x44, 0x8A, 0x89, 0x14}};  // (route*, vehicle*, list*)
constexpr Function kRebuild{0x002F4B10, {0x45, 0x31, 0xC0, 0xE9, 0x08, 0x00, 0x00, 0x00}};   // (route*, vehicle*)
constexpr uintptr_t kRouteTable = 0x063CD510;
constexpr uintptr_t kRoads = 0x0A9E88C0;
constexpr uintptr_t kTrafficTaskTable = 0x066BE710;
constexpr uint32_t kTrafficTask = 0x204;
constexpr uint64_t kStride = 0xA0;
constexpr int kMax = logic::kMaxPoints;

uintptr_t g_base = 0;
bool g_ready = false;
int g_faults = 0;

// The game's memory is read and written directly: this runs thousands of times a second, and a guard costs nothing
// until something faults. Vodka logs a whole stack for every fault, so a few of them switch the module off.
bool Copy(void* to, const void* from, size_t size)
{
    NC_TRY {
        std::memcpy(to, from, size);
        return true;
    } NC_EXCEPT(0) {
        if (++g_faults == 4) {
            g_ready = false;
            util::log("smart traffic: reading the game faulted; lane changes and speed control are off until the game restarts");
        }
        return false;
    }
}

bool Usable(uintptr_t address) { return address >= 0x10000 && address <= 0x7FFFFFFFFFFFull; }
bool Read(uintptr_t address, void* out, size_t size) { return Usable(address) && Copy(out, reinterpret_cast<const void*>(address), size); }

template <class T> T Get(uintptr_t address)
{
    T value{};
    return Read(address, &value, sizeof value) ? value : T{};
}

template <class T> void Put(uintptr_t address, T value)
{
    if (Usable(address))
        Copy(reinterpret_cast<void*>(address), &value, sizeof value);
}

template <class F> F Game(const Function& f) { return reinterpret_cast<F>(g_base + f.rva); }

struct Point { float x, y; };

// A route's points, read in one go: this runs for every managed car in every frame.
struct Points {
    uint8_t bytes[0x20 + kMax * kStride];
    bool Load(uintptr_t route, int n) { return Read(route, bytes, 0x20 + n * kStride); }
    template <class T> T At(int i, size_t offset) const
    {
        T value;
        std::memcpy(&value, bytes + offset + i * kStride, sizeof value);
        return value;
    }
    Point Centre(int i) const { return At<Point>(i, 0x20); }
    uint32_t Node(int i) const { return At<uint32_t>(i, 0x68); }
};

struct Car { uintptr_t vehicle, route; int n; };

bool FindCar(const Entity& entity, Car& car)
{
    alignas(16) Entity handle = entity;
    car.vehicle = Game<uintptr_t (*)(Entity*)>(kResolve)(&handle);
    if (!car.vehicle)
        return false;
    const auto ai = Game<uintptr_t (*)(uint32_t)>(kComponent)(Get<uint32_t>(car.vehicle + 0x9C));
    const auto manager = ai ? Get<uintptr_t>(ai + 0x78) : 0;
    if (!manager)
        return false;
    const auto task = Game<uintptr_t (*)(uintptr_t, uint32_t)>(kFindTask)(manager, kTrafficTask);
    if (!task || Get<uintptr_t>(task) != g_base + kTrafficTaskTable)
        return false;
    car.route = Get<uintptr_t>(task + 0x268);
    car.n = car.route ? Get<int>(car.route + 0x15F0) : 0;
    return car.n >= 4 && car.n <= kMax;
}

// A car's node list and route, as far as they match.
struct Plan {
    Car car;
    uintptr_t mind, list;
    int count, at;    // list entries, the piece the car is on
    float s[kMax];    // metres along the lane's middle
    float here;       // where the car is
};

bool ReadPlan(const Entity& entity, const Vector3& position, Plan& p)
{
    if (!FindCar(entity, p.car) || Get<uintptr_t>(p.car.route) != g_base + kRouteTable)
        return false;
    p.mind = Game<uintptr_t (*)(uint32_t)>(kMind)(Get<uint32_t>(p.car.vehicle + 0x9C));
    if (!p.mind)
        return false;
    p.list = p.mind + 0x5D0;
    p.count = Get<int>(p.list + 0x12C);
    if (p.count < 4 || p.count > kMax || p.car.n > p.count)
        return false;
    Points points;
    uint8_t entries[kMax * 8];
    if (!points.Load(p.car.route, p.car.n) || !Read(p.list, entries, p.car.n * 8ull))
        return false;
    for (int i = 0; i < p.car.n; i++)
        if (std::memcmp(entries + i * 8, points.bytes + 0x68 + i * kStride, 4) != 0)
            return false;
    float best = 1e9f;
    p.at = 0;
    p.here = 0;
    p.s[0] = 0;
    for (int i = 0; i + 1 < p.car.n; i++) {
        const Point a = points.Centre(i), b = points.Centre(i + 1);
        const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
        p.s[i + 1] = p.s[i] + len;
        if (len < 0.1f)
            continue;
        float t = ((position.x - a.x) * dx + (position.y - a.y) * dy) / len;
        t = t < 0 ? 0 : t > len ? len : t;
        const float ex = a.x + dx * t / len - position.x, ey = a.y + dy * t / len - position.y, d = ex * ex + ey * ey;
        if (d < best) {
            best = d;
            p.at = i;
            p.here = p.s[i] + t;
        }
    }
    return best < 15.0f * 15.0f;
}

// How many lanes go the car's way on the piece after list entry i. 0: not known.
int LaneCount(uintptr_t list, int i)
{
    const uint32_t region = Get<uint32_t>(list + i * 8ull) & 0xFFFF;
    const int link = Get<int16_t>(list + i * 8ull + 4);
    if (region > 0x12BF || link < 0)
        return 0;
    const auto roads = Get<uintptr_t>(g_base + kRoads);
    const auto part = roads ? Get<uintptr_t>(roads + region * 8ull + 0xC30) : 0;
    if (!part || link >= Get<uint16_t>(part + 0x18))
        return 0;
    const auto links = Get<uintptr_t>(part + 0x10);
    return links ? Get<uint8_t>(links + link * 0x20ull + 0x1B) : 0;
}

int LaneAt(uintptr_t list, int i) { return Get<int8_t>(list + i * 8ull + 6); }
void SetLane(uintptr_t list, int i, int lane) { Put(list + i * 8ull + 6, static_cast<int8_t>(lane)); }

// Is there a lane on that side of the car's own at list entry i?
bool NextTo(uintptr_t list, int i, int side)
{
    const int lane = LaneAt(list, i) + side;
    return lane >= 0 && lane < LaneCount(list, i);
}

// How far the lane on one side goes on beside the car's own, in metres from the car.
float Beside(const Plan& p, int side)
{
    int i = p.at;
    while (i + 1 < p.car.n && NextTo(p.list, i, side))
        i++;
    const float d = p.s[i] - p.here;
    return d > 0 ? d : 0;
}

// The game's own change of lanes under way: 0 none, else its side. A change toward `keep` becomes the car's plan
// instead of a visit; a change toward `drop` is turned back to the car's own lane.
int Passing(const Plan& p, int keep, int drop)
{
    const uintptr_t m = p.mind + 0x130;
    const int n = Get<int>(m + 0x47C);
    const auto all = Get<uintptr_t>(m + 0x110);
    int side = 0;
    for (int i = 0; all && i < n && i < 16; i++) {
        const uintptr_t e = all + Get<uint8_t>(m + 0x480 + i) * 0xD8ull;
        const int from = Get<int16_t>(e + 4), len = Get<int>(e + 0xC);
        const auto at = Get<uintptr_t>(e + 0x10);
        if (Get<uint8_t>(e + 0xD2) || !Get<uint8_t>(e + 0xD5) || !(Get<uint8_t>(e + 0xD3) & 1) || !at || len <= 0 || len > kMax)
            continue;
        for (int j = 0; j < len; j++) {
            const int k = from + j;
            const uintptr_t slot = at + j * 16ull;
            const int to = Get<uint8_t>(slot + 0xC) & 0xF;
            if (k < p.at || k >= p.car.n || to == 0xF)
                continue;
            const int own = Get<uint8_t>(p.car.route + k * kStride + 0xAD) >> 4;
            if (to == own || own == 0xF)
                continue;
            side = to > own ? 1 : -1;
            if (drop == side)
                Put(slot + 0xC, static_cast<uint8_t>((Get<uint8_t>(slot + 0xC) & 0xF0) | own));
            if (keep == side) // the lane it would go back to afterwards
                Put(slot + 0xD, static_cast<uint8_t>(to));
        }
    }
    return side;
}

// The curve of a lane change: how much of a lane is still missing at each road node.
struct Ramp { uint32_t node[kMax]; float part[kMax]; int n = 0; };

struct Tracked {
    Entity car;
    float factor = 1.0f;
    logic::SpeedMemory speeds;
    Ramp ramp;
};

std::map<std::pair<uint64_t, uint64_t>, Tracked> g_tracked;

Tracked& Track(const Entity& car)
{
    Tracked& t = g_tracked[{car.a, car.b}];
    t.car = car;
    return t;
}

// Writes the curve where the route lost it. True: something was written.
bool ApplyRamp(const Car& car, const Ramp& r)
{
    Points points;
    if (!points.Load(car.route, car.n))
        return false;
    bool wrote = false;
    for (int i = 0; i < car.n; i++) {
        const uint32_t node = points.Node(i);
        const float part = points.At<float>(i, 0xA4);
        for (int j = 0; j < r.n; j++)
            if (r.node[j] == node && std::fabs(part - r.part[j]) > 0.01f) {
                Put(car.route + 0xA4 + i * kStride, r.part[j]);
                wrote = true;
            }
    }
    return wrote;
}

void ApplySpeeds(const Car& car, Tracked& t)
{
    if (t.factor == 1.0f && t.speeds.count == 0)
        return;
    Points points;
    if (!points.Load(car.route, car.n))
        return;
    uint32_t node[kMax];
    float speed[kMax], before[kMax];
    for (int i = 0; i < car.n; i++) {
        node[i] = points.Node(i);
        before[i] = speed[i] = points.At<float>(i, 0x78);
    }
    logic::ScaleSpeeds(node, speed, car.n, t.factor, t.speeds);
    for (int i = 0; i < car.n; i++)
        if (speed[i] != before[i])
            Put(car.route + 0x78 + i * kStride, speed[i]);
}

void Reapply(Tracked& t)
{
    Car car{};
    if (!FindCar(t.car, car))
        return;
    ApplySpeeds(car, t);
    if (t.ramp.n && ApplyRamp(car, t.ramp))
        Game<void (*)(uintptr_t, uintptr_t)>(kRebuild)(car.route, car.vehicle);
}

float Ease(float t) { return t <= 0 ? 0.0f : t >= 1 ? 1.0f : 0.5f - 0.5f * std::cos(t * 3.14159265f); }

Result Change(const Entity& entity, const Vector3& position, int side, float lead, float length, Ramp& r)
{
    Plan p{};
    if (!ReadPlan(entity, position, p))
        return Result::NoRoute;
    const int own = Passing(p, side, 0);
    if (own)
        return own == side ? Result::Keeping : Result::Busy;

    const float start = p.here + lead;
    int k = p.at + 1;
    while (k < p.car.n && p.s[k] <= start)
        k++;
    if (Beside(p, side) < lead + length + 8.0f || k >= p.car.n - 1)
        return Result::NoLane;
    int b = k;
    while (b < p.count - 1 && NextTo(p.list, b, side))
        b++;
    for (int i = k; i < b; i++)
        SetLane(p.list, i, LaneAt(p.list, i) + side);
    if (b == p.count - 1) // the end of the list: no road after it yet
        SetLane(p.list, b, LaneAt(p.list, b - 1));
    else // another road: the game picks the lanes that follow from this one
        Game<void (*)(uintptr_t, int, void*)>(kPickLanes)(p.list, b, nullptr);
    Put<uint32_t>(p.list + 0x120, 0); // the lanes' checksum, to be made again

    for (int i = k; i < b && p.s[i] < start + length; i++) {
        float done = Ease((p.s[i] - start) / length);
        const float t = i == k ? (p.here - p.s[k - 1]) / (p.s[k] - p.s[k - 1] + 0.01f) : 0.0f;
        if (t > 0.05f && done * t > 0.12f) // the line is straight from the point behind the car to this one: no jolt
            done = 0.12f / t;
        r.node[r.n] = Get<uint32_t>(p.list + i * 8ull);
        r.part[r.n++] = -2.0f * static_cast<float>(side) * (1.0f - done);
    }
    Game<void (*)(uintptr_t, uintptr_t, uintptr_t)>(kFromList)(p.car.route, p.car.vehicle, p.list);
    p.car.n = Get<int>(p.car.route + 0x15F0);
    if (r.n && p.car.n > 0 && p.car.n <= kMax && ApplyRamp(p.car, r))
        Game<void (*)(uintptr_t, uintptr_t)>(kRebuild)(p.car.route, p.car.vehicle);
    return Result::Started;
}

int Sidestep(const Entity& car, const Vector3& position, int drop)
{
    Plan p{};
    return ReadPlan(car, position, p) ? Passing(p, 0, drop) : 0;
}

void Fault()
{
    g_ready = false;
    util::log("smart traffic: a game function faulted; lane changes and speed control are off until the game restarts");
}

} // namespace

bool Init(char* why, size_t capacity)
{
    g_ready = false;
    g_faults = 0;
    g_tracked.clear();
    if (getGameVersion() != kBuild) {
        std::snprintf(why, capacity, "game build %u is not 1.0.2.1", getGameVersion());
        return false;
    }
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    for (const auto& f : {kResolve, kComponent, kFindTask, kMind, kPickLanes, kFromList, kRebuild}) {
        uint8_t start[8]{};
        if (!g_base || !Read(g_base + f.rva, start, 8) || std::memcmp(start, f.start, 8) != 0) {
            std::snprintf(why, capacity, "the game's code at 0x%llX is not the known one", static_cast<unsigned long long>(f.rva));
            return false;
        }
    }
    g_ready = true;
    return true;
}

bool Ready() { return g_ready; }

bool HasLane(const Entity& car, const Vector3& position, int side, float metres)
{
    if (!g_ready)
        return false;
    NC_TRY {
        Plan p{};
        return ReadPlan(car, position, p) && Beside(p, side) >= metres;
    } NC_EXCEPT(0) {
        Fault();
        return false;
    }
}

Result ChangeLane(const Entity& car, const Vector3& position, int side, float lead, float length)
{
    if (!g_ready)
        return Result::NoRoute;
    Ramp ramp;
    Result result;
    NC_TRY {
        result = Change(car, position, side, lead, length, ramp);
    } NC_EXCEPT(0) {
        Fault();
        return Result::Failed;
    }
    if (result == Result::Started)
        Track(car).ramp = ramp;
    return result;
}

int GameChange(const Entity& car, const Vector3& position)
{
    if (!g_ready)
        return 0;
    NC_TRY {
        return Sidestep(car, position, 0);
    } NC_EXCEPT(0) {
        Fault();
        return 0;
    }
}

void StayOut(const Entity& car, const Vector3& position, int side)
{
    if (!g_ready)
        return;
    NC_TRY {
        Sidestep(car, position, side);
    } NC_EXCEPT(0) {
        Fault();
    }
}

void SetSpeed(const Entity& car, float factor)
{
    if (!g_ready || (factor == 1.0f && !g_tracked.count({car.a, car.b})))
        return;
    Track(car).factor = factor;
}

static bool Guarded(Tracked& t)
{
    NC_TRY {
        Reapply(t);
        return true;
    } NC_EXCEPT(0) {
        Fault();
        return false;
    }
}

void Tick()
{
    for (auto& entry : g_tracked)
        if (!g_ready || !Guarded(entry.second))
            return;
}

void Release(const Entity& car)
{
    const auto found = g_tracked.find({car.a, car.b});
    if (found == g_tracked.end())
        return;
    found->second.factor = 1.0f;
    found->second.ramp.n = 0;
    if (g_ready)
        Guarded(found->second);
    g_tracked.erase(found);
}

void ReleaseAll()
{
    while (!g_tracked.empty())
        Release(Entity(g_tracked.begin()->second.car));
}

} // namespace lanes
// What the traffic does: sirens, flash to pass, personalities, weather, crashes, indicators and density.

namespace traffic {

struct Settings {
    bool enabled = false;
    bool flash = true, sirens = true, signals = true, personalities = true, caution = true, crashes = true;
    int flashCars = 2, reach = 200;    // flash to pass: cars per flash, metres
    bool cops = false;                 // an officer flashed at too often comes after you
    int copFlashes = 3;
    int calm = 30, aggressive = 20;    // percent of drivers
    int parked = 100;   // percent
    int speed = 100;                   // percent of the speed the road allows
};

struct Counts { int drivers, changing, crashes; };
// What the addon costs: milliseconds per frame on average, and the longest frame, over the last few seconds.
struct Cost { float average, worst; };
Cost Spent();

// Only the nearest drivers are managed: each one costs time in every frame.
constexpr int kMaxManaged = 24;

// Call every frame; `now` is in seconds and only needs to grow.
void Update(const Settings& settings, double now);
// The player flashes the headlights.
void Flash(const Settings& settings, double now);
// Undoes what was done to the game and forgets everything.
void Stop();
Counts Status();

} // namespace traffic

namespace traffic {
namespace {

using logic::Personality;

constexpr double kScanEvery = 0.25;
constexpr double kCheckDriverEvery = 5.0;
constexpr int kGameChecksPerScan = 6; // looking for the game's own lane changes reads a car's whole plan
constexpr double kCrashLasts = 30.0;
constexpr Hash kFullBeam = 0xE3A0BAC9, kLowBeam = 0xC6A2C4F2;
constexpr int kHazards = 2;

enum class Phase { Idle, Waiting, Signalling, Changing, Holding };
enum class Reason { Flash, Crash, Siren };

// A vehicle as seen in the last scan.
struct Seen { Entity car; Vector3 position; logic::Vec2 forward; float speed; };

struct Driver {
    Seen at{};
    Entity ped;
    bool eligible = false, managed = false;
    float distance = 0; // from the player
    double checkedAt = -10, sampledAt = -10, gameCheckedAt = -10;
    float sampledSpeed = 0;
    Vector3 sampledPosition;
    Personality kind = Personality::Normal;
    int appliedKind = -1;

    Phase phase = Phase::Idle;
    Reason reason = Reason::Flash;
    int side = 0, gameSide = 0;
    bool triedOtherSide = false;
    double phaseAt = 0, giveUpAt = 0, cooldownUntil = 0, sirenRetryAt = 0;

    double hazardUntil = 0, crashedUntil = 0, slowUntil = 0, boostUntil = 0;
    int flashSeen = 0;
    int lamps = 0; // the indicators we set: 0 none, -1 left, 1 right, 2 both
    float factor = 1.0f;
    uint32_t scan = 0;
};

struct Site { Entity car; logic::Vec2 position; double until; };
struct Blink { Entity car; double start; bool full, low; };
struct Annoyance { int flashes = 0; double last = 0; }; // one officer's patience
struct Chaser { Entity car; double since; };

using Key = std::pair<uint64_t, uint64_t>;
Key KeyOf(const Entity& e) { return {e.a, e.b}; }

std::map<Key, Driver> g_drivers;
std::vector<Seen> g_seen;      // every vehicle in range, also those we leave alone
std::vector<Seen> g_emergency; // sirens going
std::vector<Site> g_sites;
std::vector<Blink> g_blinks;
std::map<Key, Annoyance> g_annoyed;
std::vector<Chaser> g_chasers; // officers whose siren we switched on
double g_flashedAt = -10;
Driver g_player;               // only the speed samples are used
Seen g_playerCar{};
bool g_driving = false;
double g_scannedAt = -10, g_weatherAt = -10;
float g_caution = 1.0f;
double g_flashUntil = 0;
int g_flash = 0, g_flashAnswered = 0;
uint32_t g_scan = 0;
int g_gameChecks = 0;

// Time spent, summed over a few seconds.
struct Meter { double list = 0, cars = 0, decide = 0, lane = 0, worst = 0, since = 0; int frames = 0; };
Meter g_meter;
Cost g_cost{0, 0};

using Clock = std::chrono::steady_clock;
double Since(Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }

// ---- Natives that natives.h only knows by hash ----------------------------------------------------------------------

bool IsCop(const Entity& ped) { return yes(vh::invoke<BOOL>(0xCC532654BF7AE433ull, ped)); }
bool IsPoliceCar(const Entity& car) { return yes(vh::invoke<BOOL>(0x1A222320871FDED3ull, car)); }
bool LightsOn(const Entity& car, Hash group) { return yes(vh::invoke<BOOL>(0x67AB7A0838693A63ull, car, group)); }
void SetLights(const Entity& car, Hash group, bool on) { vh::invoke<void>(0x322DBCF7D628E999ull, car, group, on, 0, 0); }
void ReleaseLights(const Entity& car, Hash group) { vh::invoke<void>(0xE4DD7ADCA161102Bull, car, group, false, 0, 0); }
void SetSiren(const Entity& car, bool on) { vh::invoke<void>(0x1B9107B9A2DDFF65ull, car, on ? TRUE : FALSE); }

bool Exists(const Entity& e) { return e.valid() && yes(ENTITY::DOES_ENTITY_EXIST(e)); }

bool SirenGoing(const Entity& car) // lights alone are not a call
{
    return yes(VEHICLE::IS_VEHICLE_SIREN_ON(car)) && yes(VEHICLE::IS_VEHICLE_SIREN_AUDIO_ON(car));
}

float Dot(logic::Vec2 a, logic::Vec2 b) { return a.x * b.x + a.y * b.y; }
logic::Vec2 Flat(const Vector3& v) { return {v.x, v.y}; }

float Distance(const Vector3& a, const Vector3& b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

Seen Look(const Entity& car, const Vector3& position)
{
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
    const float len = std::sqrt(f.x * f.x + f.y * f.y);
    const logic::Vec2 forward = len > 0.01f ? logic::Vec2{f.x / len, f.y / len} : logic::Vec2{0, 1};
    return {car, position, forward, ENTITY::GET_ENTITY_SPEED(car)};
}

// An ordinary driver on an ordinary drive: nobody from a mission, no police, not the player.
bool Ordinary(const Entity& car, Entity& ped)
{
    ped = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);
    return Exists(ped) && yes(PED::IS_PED_HUMAN(ped)) && !yes(PED::IS_PED_A_PLAYER(ped)) && !yes(PED::IS_PED_DEAD_OR_DYING(ped, TRUE)) &&
           game::streetEntity(ped) && game::streetEntity(car) && !game::spawnedByKerosene(car) && !IsCop(ped) && !IsPoliceCar(car);
}

// ---- Indicators and headlights --------------------------------------------------------------------------------------

void Indicate(Driver& d, int lamps)
{
    if (lamps == d.lamps)
        return;
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(d.at.car, TRUE, lamps == -1 || lamps == kHazards); // left
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(d.at.car, FALSE, lamps == 1 || lamps == kHazards); // right
    d.lamps = lamps;
}

void StartBlink(const Entity& car, double now)
{
    for (const Blink& b : g_blinks)
        if (b.car == car)
            return;
    g_blinks.push_back({car, now, LightsOn(car, kFullBeam), LightsOn(car, kLowBeam)});
}

void EndBlink(const Blink& b)
{
    if (!Exists(b.car))
        return;
    SetLights(b.car, kFullBeam, b.full);
    SetLights(b.car, kLowBeam, b.low);
    ReleaseLights(b.car, kFullBeam);
    ReleaseLights(b.car, kLowBeam);
}

// Two short flashes. By day the low beam blinks too, or nothing would show.
void Blinks(double now)
{
    for (size_t i = 0; i < g_blinks.size();) {
        const Blink& b = g_blinks[i];
        const double t = now - b.start;
        if (t >= 0.54 || !Exists(b.car)) {
            EndBlink(b);
            g_blinks.erase(g_blinks.begin() + i);
            continue;
        }
        const bool on = t < 0.12 || (t >= 0.22 && t < 0.34);
        SetLights(b.car, kLowBeam, on || b.low); // set every frame: the game may set it back
        SetLights(b.car, kFullBeam, on);
        i++;
    }
}

// ---- Police ----------------------------------------------------------------------------------------------------------

bool Officer(const Entity& car, const Entity& ped)
{
    return Exists(ped) && !yes(PED::IS_PED_A_PLAYER(ped)) && !yes(PED::IS_PED_DEAD_OR_DYING(ped, TRUE)) && IsCop(ped) &&
           game::streetEntity(ped) && game::streetEntity(car);
}

// Flash at the same officer often enough and he comes after you: one star, and the game's police take it from there.
void Provoke(const Settings& set, const Entity& me, const Entity& mine, double now)
{
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0)
        return;
    const auto own = std::find_if(g_seen.begin(), g_seen.end(), [&](const Seen& s) { return s.car == mine; });
    if (own == g_seen.end())
        return;
    std::vector<std::pair<float, Entity>> ahead;
    for (const Seen& s : g_seen) {
        float metres, right;
        logic::Relative(Flat(own->position), own->forward, Flat(s.position), metres, right);
        if (s.car != mine && metres > 0 && metres < 60.0f && std::fabs(right) < 8.0f &&
            std::fabs(s.position.z - own->position.z) < 6.0f)
            ahead.push_back({metres, s.car});
    }
    std::sort(ahead.begin(), ahead.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : ahead) {
        const Entity car = entry.second;
        const Entity driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);
        if (!Officer(car, driver))
            continue;
        Annoyance& a = g_annoyed[KeyOf(car)];
        if (now - a.last > 15.0)
            a.flashes = 0; // he has forgotten
        a.last = now;
        if (++a.flashes >= set.copFlashes) {
            a.flashes = 0;
            PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, 1);
            SetSiren(car, true);
            g_chasers.push_back({car, now});
        }
        return; // only the nearest officer takes it personally
    }
}

void CallOff()
{
    for (const Chaser& c : g_chasers)
        if (Exists(c.car))
            SetSiren(c.car, false);
    g_chasers.clear();
}

// Once you have shaken them off, the siren we switched on goes off.
void EndChases(double now)
{
    if (!g_chasers.empty() && now - g_chasers.back().since > 3.0 && PLAYER::GET_PLAYER_WANTED_LEVEL(PLAYER::PLAYER_PED_ID()) == 0)
        CallOff();
}

// ---- Scanning -------------------------------------------------------------------------------------------------------

// Samples the speed and notes a crash site when it drops like only a hit drops it.
void Watch(Driver& d, const Seen& s, double now)
{
    const float seconds = static_cast<float>(now - d.sampledAt);
    const bool jumped = Distance(s.position, d.sampledPosition) > 15.0f; // teleported or spawned, not driven
    if (!jumped && logic::IsCrash(d.sampledSpeed, s.speed, seconds) && d.crashedUntil <= now) {
        d.crashedUntil = now + kCrashLasts;
        bool known = false;
        for (Site& site : g_sites) {
            const float x = site.position.x - s.position.x, y = site.position.y - s.position.y;
            known = known || x * x + y * y < 100.0f;
        }
        if (!known)
            g_sites.push_back({s.car, Flat(s.position), now + kCrashLasts});
    }
    d.sampledAt = now;
    d.sampledSpeed = s.speed;
    d.sampledPosition = s.position;
}

void Forget(Driver& d)
{
    if (d.lamps && Exists(d.at.car))
        Indicate(d, 0);
    lanes::Release(d.at.car);
}

// Stops managing a driver who stays in view.
void LetGo(Driver& d)
{
    Forget(d);
    d.managed = false;
    d.phase = Phase::Idle;
    d.factor = 1.0f;
    d.gameSide = 0;
}

void Scan(const Settings& set, double now)
{
    static Entity all[1024];
    g_scan++;
    g_seen.clear();
    g_emergency.clear();
    g_driving = false;

    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!Exists(me))
        return;
    const Vector3 origin = ENTITY::GET_ENTITY_COORDS(me, TRUE);
    const Entity mine = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    const bool inCar = Exists(mine) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(mine, -1) == me;
    const float radius = static_cast<float>((std::max)(set.reach, 160));

    const Clock::time_point listing = Clock::now();
    int n = nocatAll(1, all, 1024);
    g_meter.list += Since(listing);
    n = n > 1024 ? 1024 : n;
    for (int i = 0; i < n; i++) {
        const Entity car = all[i];
        const Vector3 position = ENTITY::GET_ENTITY_COORDS(car, TRUE);
        const float distance = Distance(position, origin);
        if (distance > radius)
            continue;
        const Seen s = Look(car, position);
        g_seen.push_back(s);
        const bool siren = SirenGoing(car);
        if (siren)
            g_emergency.push_back(s);
        if (inCar && car == mine) {
            g_playerCar = s;
            g_driving = true;
            if (set.crashes)
                Watch(g_player, s, now);
            continue;
        }

        Driver& d = g_drivers[KeyOf(car)];
        d.at = s;
        d.distance = distance;
        d.scan = g_scan;
        if (now - d.checkedAt >= kCheckDriverEvery || siren) {
            d.checkedAt = now;
            const bool eligible = !siren && Ordinary(car, d.ped);
            if (d.eligible && !eligible) {
                LetGo(d);
                d.appliedKind = -1;
            }
            d.eligible = eligible;
        }
        d.kind = logic::PersonalityOf(car.a, car.b, set.calm, set.aggressive);
        if (set.crashes)
            Watch(d, s, now);
    }

    for (auto it = g_drivers.begin(); it != g_drivers.end();) {
        if (it->second.scan == g_scan) {
            ++it;
            continue;
        }
        Forget(it->second);
        it = g_drivers.erase(it);
    }
    g_sites.erase(std::remove_if(g_sites.begin(), g_sites.end(), [now](const Site& s) { return s.until <= now; }), g_sites.end());
}

// The game's hash of a name (joaat of the lower-case name).
constexpr Hash Joaat(const char* name)
{
    uint32_t h = 0;
    for (; *name; name++) {
        h += static_cast<uint8_t>(*name);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

float Caution()
{
    static constexpr Hash kFog[] = {
        Joaat("am_fog"), Joaat("am_veryfoggy"), Joaat("am_seafog"), Joaat("am_misty"), Joaat("am_patchymist"),
        Joaat("am_fog_w"), Joaat("am_veryfoggy_w"), Joaat("am_seafog_w"), Joaat("am_misty_w"), Joaat("am_patchymist_w"),
        Joaat("am_fog_sp"), Joaat("am_veryfoggy_sp"), Joaat("am_seafog_sp"), Joaat("am_misty_sp"), Joaat("am_patchymist_sp"),
        Joaat("am_fog_au"), Joaat("am_veryfoggy_au"), Joaat("am_seafog_au"), Joaat("am_misty_au"), Joaat("am_patchymist_au"),
        Joaat("fog"), Joaat("misty")};
    const Hash now[] = {MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()};
    float fog = 0;
    for (Hash h : now)
        if (std::find(std::begin(kFog), std::end(kFog), h) != std::end(kFog))
            fog += 0.5f; // halfway while the weather turns
    return logic::CautionFactor(MISC::GET_RAIN_LEVEL(), MISC::GET_SNOW_LEVEL(), fog, CLOCK::GET_CLOCK_HOURS());
}

// ---- Lane changes ---------------------------------------------------------------------------------------------------

void GiveUp(Driver& d, double now)
{
    if (d.reason == Reason::Siren) {
        d.slowUntil = now + 3.0; // no lane to go to: let the emergency by
        d.sirenRetryAt = now + 5.0;
    }
    d.phase = Phase::Idle;
    d.cooldownUntil = now + 5.0;
}

// No lane on the side tried. Flash to pass only ever goes right (the left lane is the fast one); others try left too.
void NoLane(Driver& d, double now)
{
    if (d.reason == Reason::Flash || d.triedOtherSide) {
        GiveUp(d, now);
        return;
    }
    d.side = -d.side;
    d.triedOtherSide = true;
    d.phase = Phase::Waiting;
    d.phaseAt = now;
}

void Ask(Driver& d, Reason reason, double now)
{
    const bool free = d.phase == Phase::Idle || (d.phase == Phase::Holding && reason == Reason::Siren);
    // A siren does not wait out the pause after another change, only after finding no lane for a siren.
    const double pausedUntil = reason == Reason::Siren ? d.sirenRetryAt : d.cooldownUntil;
    if (!free || !lanes::Ready() || d.crashedUntil > now || d.at.speed < 2.0f || now < pausedUntil)
        return;
    const float reaction = reason == Reason::Siren ? 0.3f : logic::StyleOf(d.kind).reaction;
    d.phase = Phase::Waiting;
    d.reason = reason;
    d.side = 1;
    d.triedOtherSide = false;
    d.phaseAt = now + reaction;
    d.giveUpAt = now + reaction + 6.0;
}

bool GapClear(const Driver& d)
{
    for (const Seen& o : g_seen) {
        if (o.car == d.at.car || Dot(o.forward, d.at.forward) < 0)
            continue;
        float ahead, right;
        logic::Relative(Flat(d.at.position), d.at.forward, Flat(o.position), ahead, right);
        const float beside = right * static_cast<float>(d.side);
        const float behindBy = 8.0f + (std::max)(0.0f, o.speed - d.at.speed) * 2.0f;
        const float aheadBy = 10.0f + (std::max)(0.0f, d.at.speed - o.speed) * 2.0f;
        if (beside > 1.5f && beside < 5.5f && ahead > -behindBy && ahead < aheadBy)
            return false;
    }
    return true;
}

void Step(const Settings& set, Driver& d, double now)
{
    const float v = d.at.speed;
    const float lead = (std::min)(2.0f + v * 0.2f, 59.0f);
    const float length = (std::min)((std::max)(v * 2.4f, 22.0f), 240.0f);
    switch (d.phase) {
    case Phase::Idle:
        break;
    case Phase::Waiting:
        if (now < d.phaseAt)
            break;
        if (now > d.giveUpAt) {
            GiveUp(d, now);
        } else if (!lanes::HasLane(d.at.car, d.at.position, d.side, lead + length + 8.0f)) {
            NoLane(d, now); // before the indicator: nobody signals toward a lane that is not there
        } else if (GapClear(d)) {
            d.phase = Phase::Signalling;
            d.phaseAt = now + (set.signals ? logic::StyleOf(d.kind).signalTime : 0.0f);
        } else if (d.reason == Reason::Flash) {
            d.boostUntil = now + 0.5; // speed up to get in ahead of the car there
        }
        break;
    case Phase::Signalling: {
        if (!GapClear(d)) {
            d.phase = Phase::Waiting;
            d.phaseAt = now;
            break;
        }
        if (now < d.phaseAt)
            break;
        const lanes::Result result = lanes::ChangeLane(d.at.car, d.at.position, d.side, lead, length);
        if (result == lanes::Result::Started || result == lanes::Result::Keeping) {
            d.phase = Phase::Changing;
            d.phaseAt = now + (lead + length) / (std::max)(v, 5.0f) + 0.5;
        } else if (result == lanes::Result::Busy && now <= d.giveUpAt) {
            d.phaseAt = now + 0.3;
        } else if (result == lanes::Result::NoLane) {
            NoLane(d, now);
        } else {
            GiveUp(d, now);
        }
        break;
    }
    case Phase::Changing:
        if (now >= d.phaseAt) {
            d.phase = Phase::Holding;
            d.phaseAt = now + (d.reason == Reason::Siren ? 6.0 : 20.0);
        }
        break;
    case Phase::Holding:
        lanes::StayOut(d.at.car, d.at.position, -d.side);
        if (now >= d.phaseAt) {
            d.phase = Phase::Idle;
            d.cooldownUntil = now + 5.0;
        }
        break;
    }
}

// ---- Decisions ------------------------------------------------------------------------------------------------------

// Is `d` in the lane of the vehicle `behind`, going the same way, within `reach` metres ahead of it?
bool InTheWay(const Driver& d, const Seen& behind, float reach, float& ahead)
{
    float right;
    logic::Relative(Flat(behind.position), behind.forward, Flat(d.at.position), ahead, right);
    return Dot(behind.forward, d.at.forward) > 0.7f && ahead > 3.0f && ahead < reach && std::fabs(right) < 2.2f &&
           std::fabs(behind.position.z - d.at.position.z) < 6.0f;
}

void AnswerFlash(const Settings& set, double now)
{
    if (now >= g_flashUntil || !g_driving)
        return;
    const float reach = (std::min)(static_cast<float>(set.reach), 60.0f + g_playerCar.speed * 5.0f);
    std::vector<std::pair<float, Driver*>> ahead;
    for (auto& entry : g_drivers) {
        Driver& d = entry.second;
        float metres;
        if (d.eligible && d.managed && d.flashSeen != g_flash && InTheWay(d, g_playerCar, reach, metres))
            ahead.push_back({metres, &d});
    }
    std::sort(ahead.begin(), ahead.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : ahead) {
        if (g_flashAnswered >= set.flashCars)
            break;
        Driver& d = *entry.second;
        d.flashSeen = g_flash;
        g_flashAnswered++;
        const bool stubborn = set.personalities && d.kind == Personality::Aggressive && logic::Roll(d.at.car.a, d.at.car.b, 2) < 40;
        if (stubborn) { // flashes back and floors it
            StartBlink(d.at.car, now);
            d.boostUntil = now + 6.0;
        } else {
            Ask(d, Reason::Flash, now);
        }
    }
}

// The nearest drivers are managed, plus anyone in the middle of something or in the way of a flash.
void Choose(const Settings& set, double now)
{
    std::vector<std::pair<float, Driver*>> order;
    for (auto& entry : g_drivers) {
        Driver& d = entry.second;
        if (!d.eligible)
            continue;
        float metres;
        const bool first = d.phase != Phase::Idle ||
                           (set.flash && g_driving && now < g_flashUntil && InTheWay(d, g_playerCar, static_cast<float>(set.reach), metres));
        order.push_back({first ? -1.0f : d.distance, &d});
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < order.size(); i++) {
        Driver& d = *order[i].second;
        if (i < static_cast<size_t>(kMaxManaged))
            d.managed = true;
        else if (d.managed)
            LetGo(d);
    }
}

void Decide(const Settings& set, double now)
{
    Choose(set, now);
    if (set.flash)
        AnswerFlash(set, now);
    g_gameChecks = 0;
    for (auto& entry : g_drivers) {
        Driver& d = entry.second;
        if (!d.eligible || !d.managed)
            continue;

        if (set.sirens) {
            float metres;
            for (const Seen& e : g_emergency)
                if (e.car != d.at.car && InTheWay(d, e, 90.0f, metres))
                    Ask(d, Reason::Siren, now);
        }

        if (set.crashes) {
            if (d.crashedUntil > now)
                d.hazardUntil = d.crashedUntil;
            for (const Site& site : g_sites) {
                float ahead, right;
                logic::Relative(Flat(d.at.position), d.at.forward, site.position, ahead, right);
                if (site.car == d.at.car || ahead <= 0 || ahead > 80.0f || std::fabs(right) > 6.0f)
                    continue;
                d.slowUntil = (std::max)(d.slowUntil, now + 1.5);
                if (ahead < 35.0f)
                    d.hazardUntil = (std::max)(d.hazardUntil, now + 1.5);
                if (std::fabs(right) < 2.5f && ahead > 20.0f)
                    Ask(d, Reason::Crash, now);
            }
        }

        Step(set, d, now);

        if (!set.signals || (d.phase != Phase::Idle && d.phase != Phase::Holding)) {
            d.gameSide = 0;
        } else if (now - d.gameCheckedAt >= 1.0 && g_gameChecks < kGameChecksPerScan) {
            g_gameChecks++;
            d.gameCheckedAt = now;
            d.gameSide = lanes::GameChange(d.at.car, d.at.position);
        }
        int lamps = d.gameSide;
        if (set.signals && (d.phase == Phase::Signalling || d.phase == Phase::Changing))
            lamps = d.side;
        if (d.hazardUntil > now)
            lamps = kHazards;
        Indicate(d, lamps);

        const logic::Style style = logic::StyleOf(set.personalities ? d.kind : Personality::Normal);
        float factor = static_cast<float>(set.speed) / 100.0f * style.speed * (set.caution ? g_caution : 1.0f);
        if (d.slowUntil > now)
            factor *= 0.5f;
        if (d.boostUntil > now)
            factor *= 1.2f;
        factor = std::round((std::min)((std::max)(factor, 0.3f), 1.6f) * 100.0f) / 100.0f;
        if (factor != d.factor) {
            lanes::SetSpeed(d.at.car, factor);
            d.factor = factor;
        }

        const int kind = set.personalities ? static_cast<int>(d.kind) : -1;
        if (kind >= 0 && kind != d.appliedKind) {
            PED::SET_DRIVER_AGGRESSIVENESS(d.ped, style.nerve);
            PED::SET_DRIVER_ABILITY(d.ped, style.ability);
            d.appliedKind = kind;
        }
    }
}

void Density(const Settings& set)
{
    if (set.parked != 100)
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(static_cast<float>(set.parked) / 100.0f);
}

// Sums up what the frames cost, and writes it to ViceHook.log when it is enough to be felt.
void Measure(double frame, double now)
{
    Meter& m = g_meter;
    if (!m.frames)
        m.since = now;
    m.frames++;
    m.worst = (std::max)(m.worst, frame);
    if (now - m.since < 5.0)
        return;
    const double total = m.list + m.cars + m.decide + m.lane;
    g_cost = {static_cast<float>(total / m.frames), static_cast<float>(m.worst)};
    if (g_cost.average > 1.0f || g_cost.worst > 15.0f) {
        util::log("smart traffic: %.2f ms a frame, worst %.1f ms (car list %.2f, cars %.2f, decisions %.2f, lanes %.2f; "
                      "%d vehicles near)",
                      g_cost.average, g_cost.worst, m.list / m.frames, m.cars / m.frames, m.decide / m.frames, m.lane / m.frames,
                      static_cast<int>(g_seen.size()));
    }
    m = Meter{};
}

} // namespace

void Update(const Settings& set, double now)
{
    if (!set.enabled)
        return;
    Density(set);
    Blinks(now);
    if (now - g_weatherAt >= 1.0) {
        g_weatherAt = now;
        g_caution = Caution();
        EndChases(now);
    }
    const Clock::time_point frame = Clock::now();
    if (now - g_scannedAt >= kScanEvery) {
        g_scannedAt = now;
        const double listed = g_meter.list;
        Scan(set, now);
        g_meter.cars += Since(frame) - (g_meter.list - listed);
        const Clock::time_point deciding = Clock::now();
        Decide(set, now);
        g_meter.decide += Since(deciding);
    }
    const Clock::time_point lane = Clock::now();
    lanes::Tick();
    g_meter.lane += Since(lane);
    Measure(Since(frame), now);
}

void Flash(const Settings& set, double now)
{
    if (!set.enabled || !set.flash || now - g_flashedAt < 0.3) // one press can arrive as both a key and a button
        return;
    const Entity me = PLAYER::PLAYER_PED_ID();
    const Entity car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!Exists(car) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) != me)
        return;
    g_flashedAt = now;
    StartBlink(car, now);
    if (set.cops)
        Provoke(set, me, car, now);
    g_flash++;
    g_flashAnswered = 0;
    g_flashUntil = now + 4.0;
}

void Stop()
{
    for (auto& entry : g_drivers)
        if (entry.second.lamps && Exists(entry.second.at.car))
            Indicate(entry.second, 0);
    lanes::ReleaseAll();
    for (const Blink& b : g_blinks)
        EndBlink(b);
    g_blinks.clear();
    CallOff();
    g_annoyed.clear();
    g_flashedAt = -10;
    g_drivers.clear();
    g_seen.clear();
    g_emergency.clear();
    g_sites.clear();
    g_player = Driver{};
    g_driving = false;
    g_scannedAt = g_weatherAt = -10;
    g_flashUntil = 0;
    g_meter = Meter{};
    g_cost = {0, 0};
}

Cost Spent() { return g_cost; }

Counts Status()
{
    Counts c{0, 0, static_cast<int>(g_sites.size())};
    for (const auto& entry : g_drivers) {
        const Driver& d = entry.second;
        c.drivers += d.eligible && d.managed;
        c.changing += d.phase == Phase::Waiting || d.phase == Phase::Signalling || d.phase == Phase::Changing;
    }
    return c;
}

} // namespace traffic

namespace smart {
namespace {
traffic::Settings g_set;
bool g_running = false, g_checked = false;
void tick(double now, bool pause) {
    if (!g_set.enabled || pause) {
        if (g_running) { traffic::Stop(); g_running = false; }
        return;
    }
    if (!g_checked) {
        g_checked = true;
        char why[160] = {};
        if (!lanes::Init(why, sizeof why)) {
            util::log("smart traffic: %s; no lane changes or speeds", why);
            util::notify("This game version is new to Smart Traffic: no lane changes or speeds, the rest works");
        }
    }
    g_running = true;
    traffic::Update(g_set, now);
    static bool s_was = true;
    util::Pad pad{};
    const bool free = !ui::isOpen() && !ui::textInputActive() && game::driverSeat();
    const bool down = util::padState(&pad) && (pad.buttons & 0x0002) && !(pad.buttons & 0x0300);  // d-pad down alone: with LB or RB it's something else
    if (free && ((down && !s_was) || ui::keyPressed('B'))) traffic::Flash(g_set, now);
    s_was = down;
}
void off() { if (g_running) traffic::Stop(); g_running = false; }
int build() {
    const int id = ui::create("Smart Traffic");
    ui::get(id)
        .toggle("Smart Traffic", &g_set.enabled, "Drivers near you change lanes with their signals on, make room and drive in their own way. Off gives them back.")
        .toggle("Flash to Pass", &g_set.flash, "Flash your lights while driving: cars ahead of you move right. Menu closed: {Down} twice, or B.")
        .integer("Cars per Flash", &g_set.flashCars, 1, 6, 1, "%d", "How many cars ahead answer one flash.")
        .integer("Flash Reach", &g_set.reach, 60, 260, 20, "%d m", "The farthest car that notices you at high speed.")
        .toggle("Police Take Offence", &g_set.cops, "Flash at a police car too often and it comes after you.")
        .integer("Flashes Before a Chase", &g_set.copFlashes, 2, 10, 1, "%d", "At the same officer, less than 15 seconds apart.")
        .toggle("Room for Sirens", &g_set.sirens, "Cars in front of a siren change lanes or slow down.")
        .toggle("Signals", &g_set.signals, "They use their indicators before a lane change.")
        .toggle("Personalities", &g_set.personalities, "Some are calm, some drive fast and hard. The same car always keeps its driver's ways.")
        .integer("Calm Drivers", &g_set.calm, 0, 50, 5, "%d%%", "How many are calm.")
        .integer("Aggressive Drivers", &g_set.aggressive, 0, 50, 5, "%d%%", "How many are in a hurry. Some of them won't let you by.")
        .toggle("Careful in Bad Weather", &g_set.caution, "Rain, snow, fog and night slow them down.")
        .toggle("Slow for Crashes", &g_set.crashes, "They put their hazard lights on, slow down and go around a crash.")
        .integer("Driving Speed", &g_set.speed, 50, 150, 5, "%d%%", "Of what the road allows.")
        .integer("Parked Cars", &g_set.parked, 0, 100, 10, "%d%%", "How many the game parks along the streets while Smart Traffic is on.")
        .info("Now", "Drivers it looks after, changing lanes now, and crashes near you.", [] {
            if (!g_running) return std::string("Off");
            const traffic::Counts c = traffic::Status();
            return util::fmt("%d drivers, %d changing, %d crashes", c.drivers, c.changing, c.crashes);
        });
    return id;
}
}  // namespace
}  // namespace smart

// ==== Wild Streets and the police's response (VISE's world chaos) ====
namespace wild {
namespace {
bool g_rage = false, g_hit = false;
float g_speed = 1.f;
int g_ambush = 0, g_response = 0, g_minStars = 0;
constexpr uint32_t kCalmStyle = 0x00104083u, kRageStyle = 0x00184200u;
constexpr int kBatch[] = {0, 1, 2, 4};
constexpr double kEvery[] = {0, 6.0, 3.0, 1.5};
constexpr Hash kPlayerGroup = 0x6F0783F5u, kCop = 0xA49E591Cu, kMilitary = 0xAD7B8C13u, kLaw = 0x11CA4541u, kCompanion = 0x880E50D5u, kNoGroup = 0x252FF97Du, kFists = 0xA2719263u;
struct Touched { Ped ped; bool chase; };
std::vector<Touched> g_drivers;
std::vector<Ped> g_ambushers;
double g_nextDrive = 0, g_nextAmbush = 0, g_nextPolice = 0;

std::vector<Entity> nearestOf(int kind, const Vector3& c, float reach, size_t most) {
    static Entity all[1024];
    const int n = std::clamp(nocatAll(kind, all, 1024), 0, 1024);
    std::vector<std::pair<float, Entity>> near_;
    for (int i = 0; i < n; ++i) {
        if (!game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), c);
        if (d < reach) near_.push_back({d, all[i]});
    }
    std::sort(near_.begin(), near_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (near_.size() > most) near_.resize(most);
    std::vector<Entity> out;
    for (const auto& p : near_) out.push_back(p.second);
    return out;
}
void drive(const Ped& p, float nerve, float ability, float mps, uint32_t style) {
    PED::SET_DRIVER_AGGRESSIVENESS(p, nerve);
    PED::SET_DRIVER_ABILITY(p, ability);
    TASK::SET_DRIVE_TASK_CRUISE_SPEED(p, mps);
    TASK::SET_DRIVE_TASK_DRIVING_STYLE(p, style);
}
void fight(const Ped& p, bool on) {
    PED::SET_PED_FLEE_ATTRIBUTES(p, on ? 0x7FF : 2, on ? FALSE : TRUE);  // calm again: may flee in the car
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 7, on ? TRUE : FALSE);   // always fights
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 8, on ? FALSE : TRUE);   // always flees
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 65, on ? FALSE : TRUE);  // flees in the vehicle
    PED::SET_PED_KEEP_TASK(p, on ? TRUE : FALSE);
}
void calmDriver(const Touched& t) {
    if (!alive(t.ped)) return;
    drive(t.ped, 0.5f, 0.5f, 12.f, kCalmStyle);
    if (t.chase) fight(t.ped, false);
}
void driversBack() { for (const Touched& t : g_drivers) calmDriver(t); g_drivers.clear(); }
void ambushBack() {
    for (const Ped& p : g_ambushers) if (alive(p)) { TASK::CLEAR_PED_TASKS(p, TRUE, FALSE); fight(p, false); }
    g_ambushers.clear();
}
bool street(const Ped& p, const Ped& me) {
    return p.valid() && p != me && alive(p) && !yes(PED::IS_PED_A_PLAYER(p)) && game::streetEntity(p) && (!game::spawnedByKerosene(p) || nocat::ported_zworld::mine(p)) && !bodyguards::isBodyguard(p);
}
void sweepDrivers(const Ped& me, const Vector3& c) {
    g_drivers.erase(std::remove_if(g_drivers.begin(), g_drivers.end(), [](const Touched& t) { return !game::exists(t.ped); }), g_drivers.end());
    const Vehicle mine = game::vehicle();
    const bool fast = g_speed > 1.001f;
    int done = 0;
    for (const Entity& v : nearestOf(1, c, 150.f, 250)) {
        if (done >= 8) break;
        if (v == mine) continue;
        const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
        if (!street(p, me)) continue;
        const int hp = ENTITY::GET_ENTITY_HEALTH(v), full = ENTITY::GET_ENTITY_MAX_HEALTH(v, FALSE);
        const bool damaged = full > 0 && hp < full, chase = g_hit && damaged, rage = g_rage || chase;
        auto known = std::find_if(g_drivers.begin(), g_drivers.end(), [&](const Touched& t) { return t.ped == p; });
        if (!rage && !fast) {
            if (known != g_drivers.end()) { calmDriver(*known); g_drivers.erase(known); }
            continue;
        }
        if (known == g_drivers.end()) known = g_drivers.insert(g_drivers.end(), {p, false});
        const float mps = std::clamp(std::max(15.f * g_speed, rage ? 32.f : 0.f), 12.f, 45.f);
        drive(p, rage ? 1.f : std::clamp((g_speed - 1.f) * 0.5f, 0.f, 1.f), rage ? 1.f : 0.5f, mps, rage ? kRageStyle : kCalmStyle);
        if (rage && damaged) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, mps, TRUE);  // the surge after a hit
        if (chase && !known->chase) { fight(p, true); known->chase = true; }
        ++done;
    }
}
void sweepAmbush(const Ped& me, const Vector3& c) {
    g_ambushers.erase(std::remove_if(g_ambushers.begin(), g_ambushers.end(), [](const Ped& p) { return !alive(p); }), g_ambushers.end());
    const Hash mine = PED::GET_PED_RELATIONSHIP_GROUP_HASH(me);
    int done = 0;
    for (const Entity& p : nearestOf(0, c, 60.f, 24)) {
        if (done >= kBatch[g_ambush]) break;
        if (!street(p, me) || !yes(PED::IS_PED_HUMAN(p))) continue;
        const Hash side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(p), gun = WEAPON::GET_BEST_PED_WEAPON(p, FALSE, FALSE);
        if (side == kPlayerGroup || side == kCompanion || (mine && side == mine)) continue;
        const bool law = side == kCop || side == kMilitary || side == kLaw, armed = gun && gun != kFists;
        if (!law && !yes(PED::IS_PED_IN_COMBAT(p, me)) && !(armed && side && side != kNoGroup)) continue;
        fight(p, true);
        PED::SET_PED_COMBAT_ABILITY(p, 2);
        TASK::TASK_COMBAT_PED(p, me, 0u, 0, 12000, 0);
        if (std::find(g_ambushers.begin(), g_ambushers.end(), p) == g_ambushers.end()) g_ambushers.push_back(p);
        ++done;
    }
}
// ---- the police ----
struct Response { float difficulty; bool chase, flag, most, none; };
constexpr Response kResponses[] = {{0, false, false, false, false}, {0.75f, true, false, false, false}, {1.f, true, true, true, false}, {0.2f, false, false, false, false}, {0, false, false, false, true}};
int g_applied = 0, g_incident = -1;
bool g_chase = false, g_flag = false, g_most = false;
void incident(uint64_t native, int id, bool on) { vh::invoke<void>(native, id, on ? TRUE : FALSE); }
constexpr uint64_t kDispatch = 0x37C62CA51CFFFBFFull, kUse = 0x83959D5574D7F0BEull, kCops = 0x7042B9CCAD69C9ECull, kChase = 0x21BDB85D84375015ull, kFlag = 0xDE3A98CC00C0AD3Dull;
void responseBack() {
    if (!g_applied) return;
    const Ped me = game::me();
    if (game::exists(me)) vh::invoke<void>(0x7174F351F9D2EB0Eull, me);  // RESET_WANTED_LEVEL_DIFFICULTY
    world::copsBack();
    if (g_incident >= 0) {
        for (uint64_t n : {kDispatch, kUse, kCops}) incident(n, g_incident, true);
        if (g_chase) incident(kChase, g_incident, false);
        if (g_flag) incident(kFlag, g_incident, false);
    }
    g_applied = 0;
    g_incident = -1;
    g_chase = g_flag = g_most = false;
}
void respond(const Ped& me) {
    if (g_applied && g_applied != g_response) responseBack();
    const Response& r = kResponses[g_response];
    if (r.none) vh::invoke<void>(0x7174F351F9D2EB0Eull, me);
    else vh::invoke<void>(0x6A7ECA88BD1256CEull, me, r.difficulty);  // SET_WANTED_LEVEL_DIFFICULTY_FOR_PED
    if (r.none) PED::SET_CREATE_RANDOM_COPS(FALSE); else world::copsBack();
    const int id = vh::invoke<int>(0xC6083B9EAAA46238ull, me, 0, FALSE);  // GET_WANTED_INCIDENT_FOR_PED
    if (id != g_incident) g_most = false;
    g_incident = id;
    g_applied = g_response;
    if (id < 0) return;
    for (uint64_t n : {kDispatch, kUse, kCops}) incident(n, id, !r.none);
    if (r.chase) { incident(kChase, id, true); g_chase = true; }
    if (r.flag) { incident(kFlag, id, true); g_flag = true; }
    if (r.most && !g_most) { vh::invoke<void>(0xD83248EA117A958Cull, id); g_most = true; }  // SET_WANTED_FORCE_MAX_RESPONSE
}
void tick(double now, bool pause) {
    const bool drivers = !pause && (g_rage || g_hit || g_speed > 1.001f), ambush = !pause && g_ambush > 0, police = !pause && g_response > 0;
    if (!drivers && !g_drivers.empty()) driversBack();
    if (!ambush && !g_ambushers.empty()) ambushBack();
    if (!police && g_applied) responseBack();
    if (!drivers && !ambush && !police && (pause || !g_minStars)) return;
    const Ped me = game::me();
    if (!alive(me)) return;
    if (drivers && now >= g_nextDrive) { g_nextDrive = now + 0.75; sweepDrivers(me, game::coords(me)); }
    if (ambush && now >= g_nextAmbush) { g_nextAmbush = now + kEvery[std::clamp(g_ambush, 0, 3)]; sweepAmbush(me, game::coords(me)); }
    if (now < g_nextPolice) return;
    g_nextPolice = now + 0.75;
    if (police) respond(me);
    if (g_minStars && !player::state().neverWanted) {
        const int stars = PLAYER::GET_PLAYER_WANTED_LEVEL(me);
        if (stars > 0 && stars < g_minStars) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, g_minStars);
    }
}
void off() {
    driversBack();
    ambushBack();
    responseBack();
}
int build() {
    const int id = ui::create("Wild Streets");
    ui::get(id)
        .toggle("Road Rage", &g_rage, "Drivers near you go flat out and stop for nothing.").noSave()
        .toggle("Rage When Hit", &g_hit, "A driver whose car is damaged loses it and keeps coming.").noSave()
        .real("Traffic Speed", &g_speed, 1.f, 3.f, 0.25f, "%.2fx", "How fast the cars near you drive.").noSave()
        .list("Ambushes", &g_ambush, {"Off", "Now and Then", "Often", "Nonstop"}, "Police, gang members and anyone armed near you attack you.").noSave();
    return id;
}
}  // namespace
}  // namespace wild

// ==== Street Chaos (Chaos VI's effects, as switches) ====
namespace mayhem {
namespace {
bool g_ram = false, g_spin = false, g_crash = false, g_people = false, g_flat = false, g_still = false;
bool g_ramOn = false, g_slowed = false;
using Key = std::pair<uint64_t, uint64_t>;
struct Car { float speed, body; double at; };
struct Hurt { int hp; bool down, rag; };
std::vector<Entity> g_rammers, g_spinners, g_watched;
std::map<Key, Car> g_cars;
std::map<Key, Hurt> g_seen;
std::vector<Key> g_boomed;
struct Rider { Ped ped; Vehicle car; int seat; };
std::vector<Rider> g_riders;
double g_nextRam = 0, g_nextPull = 0, g_nextSpin = 0, g_nextList = 0, g_nextPeople = 0, g_nextFlat = 0, g_nextRiders = 0, g_last = 0;
float g_scale = 1.f;

void push(const Entity& e, float x, float y, float z) { ENTITY::APPLY_FORCE_TO_ENTITY(e, 1, game::vec(x, y, z), game::vec(0, 0, 0), 0, FALSE, TRUE, TRUE, FALSE, TRUE); }
bool plain(const Entity& e) { return game::streetEntity(e) && (!game::spawnedByKerosene(e) || nocat::ported_zworld::mine(e)); }  // the street's own: nothing you or the menu made
std::vector<Entity> cars(const Vector3& c, float reach, size_t most) {
    std::vector<Entity> v = wild::nearestOf(1, c, reach, most);
    v.erase(std::remove_if(v.begin(), v.end(), [](const Entity& e) { return e == game::vehicle() || !plain(e); }), v.end());
    return v;
}
void ramOff() {
    for (const Entity& v : g_rammers) {
        if (!game::exists(v)) continue;
        const Ped d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
        if (!alive(d) || d == game::me()) continue;
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(d, FALSE);
        TASK::CLEAR_PED_TASKS(d, FALSE, FALSE);
    }
    g_rammers.clear();
    g_ramOn = false;
}
void ram(const Ped& me, const Vector3& c, double now) {
    g_ramOn = true;
    if (now >= g_nextRam) {
        g_nextRam = now + 3.0;
        for (const Entity& v : cars(c, 150.f, 250)) {
            const Ped d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
            if (!wild::street(d, me)) continue;
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(d, TRUE);
            TASK::TASK_VEHICLE_MISSION_PED_TARGET(d, v, me, 2, 40.f, 786468u, 0.f, 0.f, TRUE);  // the game's ram mission
            if (std::find(g_rammers.begin(), g_rammers.end(), v) == g_rammers.end()) g_rammers.push_back(v);
        }
        g_rammers.erase(std::remove_if(g_rammers.begin(), g_rammers.end(), [](const Entity& v) { return !game::exists(v); }), g_rammers.end());
    }
    if (now < g_nextPull) return;
    g_nextPull = now + 0.25;
    for (const Entity& v : g_rammers) {
        if (!game::exists(v) || v == game::vehicle()) continue;
        const Vector3 p = game::coords(v);
        const float dx = c.x - p.x, dy = c.y - p.y, len = std::sqrt(dx * dx + dy * dy);
        if (len >= 3.f && len < 200.f) push(v, dx / len * 1.2f, dy / len * 1.2f, 0.f);
    }
}
void crashes(const Vector3& c, double now) {  // a crash: the speed drops far harder than any brakes manage, or the body takes a real hit
    if (now >= g_nextList) {
        g_nextList = now + 0.5;
        g_watched = cars(c, 100.f, 40);
        if (game::exists(game::vehicle())) g_watched.push_back(game::vehicle());
    }
    std::map<Key, Car> next;
    for (const Entity& v : g_watched) {
        if (!game::exists(v) || yes(ENTITY::IS_ENTITY_DEAD(v))) continue;
        const Car is{ENTITY::GET_ENTITY_SPEED(v), VEHICLE::GET_VEHICLE_BODY_HEALTH(v), now};
        const auto was = g_cars.find({v.a, v.b});
        if (was != g_cars.end()) {
            const Car& w = was->second;
            const float drop = w.speed - is.speed, dt = std::max(0.001f, float(now - w.at));
            if ((drop > 2.5f && drop / dt > 50.f && w.speed > 5.f) || (w.body - is.body > 25.f && w.speed > 4.f)) { VEHICLE::EXPLODE_VEHICLE(v, TRUE, FALSE, Entity{}); continue; }
        }
        next[{v.a, v.b}] = is;
    }
    g_cars.swap(next);
}
void people(const Ped& me, const Vector3& c, double now) {  // whoever is hurt, knocked over or killed blows up, once
    if (now < g_nextPeople) return;
    g_nextPeople = now + 0.1;
    std::map<Key, Hurt> next;
    int booms = 0;
    for (const Entity& p : wild::nearestOf(0, c, 70.f, 48)) {
        const Key key{p.a, p.b};
        if (p == me || !plain(p) || yes(PED::IS_PED_A_PLAYER(p)) || bodyguards::isBodyguard(p) || std::find(g_boomed.begin(), g_boomed.end(), key) != g_boomed.end()) continue;
        const Hurt is{ENTITY::GET_ENTITY_HEALTH(p), yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE)), yes(PED::IS_PED_RAGDOLL(p))};
        const auto was = g_seen.find(key);
        if (was != g_seen.end() && booms < 4 && ((is.down && !was->second.down) || (is.rag && !was->second.rag) || is.hp < was->second.hp - 5)) {
            FIRE::ADD_EXPLOSION(game::coords(p), 0, 1.f, TRUE, FALSE, 0.4f);
            g_boomed.push_back(key);
            ++booms;
        } else next[key] = is;
    }
    if (g_boomed.size() > 400) g_boomed.erase(g_boomed.begin(), g_boomed.begin() + 200);
    g_seen.swap(next);
}
void letGo(const Rider& r) {
    if (!alive(r.ped)) return;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(r.ped, FALSE);
    PED::SET_PED_KEEP_TASK(r.ped, FALSE);
    PED::SET_PED_COMBAT_ATTRIBUTES(r.ped, 75, TRUE);
    TASK::CLEAR_PED_TASKS(r.ped, FALSE, FALSE);
}
void ridersOut() { for (const Rider& r : g_riders) letGo(r); g_riders.clear(); }
void fill() {
    if (const char* why = blocked()) return util::notify("%s", why);
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return util::notify("Get in a vehicle first");
    const Ped me = game::me();
    std::vector<Entity> pool = wild::nearestOf(0, game::coords(me), 150.f, 60);
    int n = 0;
    for (int seat = 0; seat < VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v) && seat < 16; ++seat) {
        if (!yes(VEHICLE::IS_VEHICLE_SEAT_FREE(v, seat))) continue;
        while (!pool.empty()) {
            const Ped p = pool.front();
            pool.erase(pool.begin());
            if (!wild::street(p, me) || !yes(PED::IS_PED_HUMAN(p)) || yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE))) continue;
            PED::SET_PED_INTO_VEHICLE(p, v, seat);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
            PED::SET_PED_FLEE_ATTRIBUTES(p, 0x7FF, FALSE);
            PED::SET_PED_COMBAT_ATTRIBUTES(p, 75, FALSE);  // may leave vehicles
            PED::SET_PED_KEEP_TASK(p, TRUE);
            g_riders.push_back({p, v, seat});
            ++n;
            break;
        }
    }
    util::notify(n ? "%d strangers got in" : "No free seat, or nobody near", n);
}
void keepRiders(const Ped& me, double now) {  // back in while you're in it; let go once you've left
    if (now < g_nextRiders) return;
    g_nextRiders = now + 0.5;
    for (size_t i = 0; i < g_riders.size();) {
        const Rider r = g_riders[i];
        bool done = !alive(r.ped) || !game::exists(r.car);
        if (!done && !yes(PED::IS_PED_IN_VEHICLE(me, r.car, FALSE, FALSE, FALSE))) { letGo(r); done = true; }
        else if (!done && !yes(PED::IS_PED_IN_VEHICLE(r.ped, r.car, FALSE, FALSE, FALSE)) && yes(VEHICLE::IS_VEHICLE_SEAT_FREE(r.car, r.seat))) PED::SET_PED_INTO_VEHICLE(r.ped, r.car, r.seat);
        if (done) g_riders.erase(g_riders.begin() + long(i)); else ++i;
    }
}
void blowUp() {
    if (const char* why = blocked()) return util::notify("%s", why);
    const Vector3 c = game::coords(game::me());
    int n = 0;
    for (const Entity& v : cars(c, 150.f, 80)) {
        if (game::dist(game::coords(v), c) < 6.f || yes(ENTITY::IS_ENTITY_DEAD(v))) continue;
        VEHICLE::EXPLODE_VEHICLE(v, TRUE, FALSE, Entity{});
        ++n;
    }
    util::notify("%d vehicles", n);
}
void timeBack() { if (g_slowed) MISC::SET_TIME_SCALE(1.f); g_slowed = false; g_scale = 1.f; }
bool any() { return g_ram || g_spin || g_crash || g_people || g_flat || g_still || g_ramOn || g_slowed || !g_riders.empty(); }
void tick(double now, bool pause) {
    const float dt = std::clamp(float(now - g_last), 0.f, 0.1f);
    g_last = now;
    const Ped me = game::me();
    const bool can = !pause && alive(me);
    if (g_ramOn && (!g_ram || !can)) ramOff();
    if (g_slowed && (!g_still || !can)) timeBack();
    if (!can) { ridersOut(); g_cars.clear(); g_seen.clear(); g_spinners.clear(); return; }
    const Vector3 c = game::coords(me);
    if (!g_riders.empty()) keepRiders(me, now);
    if (g_ram) ram(me, c, now);
    if (g_spin) {
        if (now >= g_nextSpin) { g_nextSpin = now + 0.5; g_spinners = cars(c, 400.f, 150); }
        for (const Entity& v : g_spinners) if (game::exists(v) && v != game::vehicle()) ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v, game::vec(0, 0, 8.f));
    }
    if (g_crash) crashes(c, now); else g_cars.clear();
    if (g_people) people(me, c, now); else g_seen.clear();
    if (g_flat && now >= g_nextFlat) {
        g_nextFlat = now + 1.0;
        for (const Entity& v : cars(c, 120.f, 60)) for (int wheel = 0; wheel < 6; ++wheel) VEHICLE::SET_VEHICLE_TYRE_BURST(v, wheel, TRUE, 1000.f);
    }
    if (g_still) {
        const float want = ENTITY::GET_ENTITY_SPEED(game::mover()) > 1.f ? 1.f : 0.2f;
        g_scale += (want - g_scale) * std::min(1.f, dt * 6.f);
        if (const float p = world::pace(); p > 0.f) { MISC::SET_TIME_SCALE(g_scale * p); g_slowed = true; }  // Game Speed counts too; the open menu's freeze wins
    }
}
void off() {
    g_ram = g_spin = g_crash = g_people = g_flat = g_still = false;
    ramOff();
    ridersOut();
    timeBack();
    g_cars.clear();
    g_seen.clear();
    g_boomed.clear();
    g_spinners.clear();
    g_watched.clear();
}
int build() {
    const int id = ui::create("Street Chaos");
    ui::get(id)
        .toggle("Everyone Rams You", &g_ram, "Every driver around you tries to drive into you.").noSave()
        .toggle("Spinning Cars", &g_spin, "Every car, boat and truck near you spins like a top. Not yours.").noSave()
        .toggle("Crashes Explode", &g_crash, "Any car near you that crashes blows up, yours too.").noSave()
        .toggle("Explosive People", &g_people, "Anyone near you who gets hurt or knocked over blows up.").noSave()
        .toggle("Flat Tires for Everyone", &g_flat, "The tires of every car near you burst. Not yours.").noSave()
        .toggle("Time Moves When You Do", &g_still, "Stand still and the world nearly stops.").noSave()
        .action("Fill My Car", "Strangers near you are suddenly sitting in your free seats. They stay until you get out.", fill)
        .action("Blow Up All Traffic", "Every vehicle within 150 m, except yours and any right next to you.", blowUp);
    return id;
}
}  // namespace
}  // namespace mayhem

// ==== Scenes (Riptide): what you built, kept in a file and put up again ====
namespace scenes {
namespace {
struct Piece { int kind; uint64_t key; Vector3 pos, rot; bool frozen, still; std::string name; };  // kind: 0 object, 1 vehicle, 2 ped
struct Scene { std::string name; std::wstring path; Vector3 base; float radius = 0; std::vector<Piece> pieces; };
struct Up { Entity e; std::string scene; };
constexpr char kKind[] = {'O', 'V', 'P'};
constexpr size_t kMost = 2000;
std::vector<Up> g_up;
std::string g_open;
int g_list = -1, g_page = -1, g_total = 0, g_done = 0;
uint32_t g_run = 0;
double g_sure = 0;
std::wstring dir() {
    const std::wstring d = util::dataDir() + L"scenes\\";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}
bool sane(const Vector3& v, float most) { return std::isfinite(v.x + v.y + v.z) && std::fabs(v.x) < most && std::fabs(v.y) < most && std::fabs(v.z) < most; }
std::string oneLine(std::string s) {
    for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = ' ';
    return util::trim(s);
}
std::wstring freePath(const std::string& name) {  // what Windows allows in a file name
    std::string f = "Scene ";
    for (char c : name) f += isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' ? c : '_';
    f = util::trim(f);
    for (int i = 1;; ++i) {
        const std::wstring p = dir() + util::toWide(i == 1 ? f : util::fmt("%s (%d)", f.c_str(), i)) + L".txt";
        if (!util::fileExists(p)) return p;
    }
}
bool read(const std::wstring& path, Scene* out) {
    Scene s;
    s.path = path;
    for (const std::string& raw : util::readLines(path)) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("name=", 0) == 0) { s.name = util::trim(line.substr(5)); continue; }
        if (line.rfind("base=", 0) == 0) { sscanf(line.c_str() + 5, "%f|%f|%f|%f", &s.base.x, &s.base.y, &s.base.z, &s.radius); continue; }
        const std::vector<std::string> f = util::split(line, '|');
        if (f.size() < 9 || f[0].size() != 1 || s.pieces.size() >= kMost) continue;
        auto num = [&](int i) { return float(atof(f[size_t(i)].c_str())); };
        Piece p;
        p.kind = f[0][0] == 'O' ? 0 : f[0][0] == 'V' ? 1 : f[0][0] == 'P' ? 2 : -1;
        p.key = strtoull(f[1].c_str(), nullptr, 16);
        p.pos = game::vec(num(2), num(3), num(4));
        p.rot = game::vec(num(5), num(6), num(7));
        p.frozen = f[8].find('f') != std::string::npos;
        p.still = f[8].find('s') != std::string::npos;
        p.name = f.size() > 9 ? util::trim(f[9]) : std::string();
        if (p.kind < 0 || !p.key || !sane(p.pos, 50000.f) || !sane(p.rot, 100000.f)) continue;
        s.pieces.push_back(p);
    }
    if (s.name.empty() || s.pieces.empty() || !sane(s.base, 50000.f) || !std::isfinite(s.radius)) return false;
    *out = std::move(s);
    return true;
}
std::vector<Scene> all() {
    std::vector<Scene> out;
    WIN32_FIND_DATAW d;
    const HANDLE h = FindFirstFileW((dir() + L"*.txt").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        Scene s;
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && read(dir() + d.cFileName, &s)) out.push_back(std::move(s));
    } while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const Scene& a, const Scene& b) { return util::lower(a.name) < util::lower(b.name); });
    return out;
}
bool find(const std::string& name, Scene* out) {
    for (Scene& s : all()) if (util::lower(s.name) == util::lower(name)) { *out = std::move(s); return true; }
    return false;
}
bool save(Scene& s) {
    s.name = oneLine(s.name);
    if (s.name.empty() || s.pieces.empty()) return false;
    if (s.path.empty()) s.path = freePath(s.name);
    std::string out = "# nocat.menu scene: KIND|model key|x|y|z|rotation x|y|z|flags|name\nname=" + s.name + "\n";
    out += util::fmt("base=%.4f|%.4f|%.4f|%.2f\n", s.base.x, s.base.y, s.base.z, s.radius);
    for (const Piece& p : s.pieces)
        out += util::fmt("%c|0x%016llX|%.4f|%.4f|%.4f|%.3f|%.3f|%.3f|%s%s|", kKind[p.kind], (unsigned long long)p.key, p.pos.x, p.pos.y, p.pos.z, p.rot.x, p.rot.y, p.rot.z,
                         p.frozen ? "f" : "", p.still ? "s" : p.frozen ? "" : "-") + oneLine(p.name) + "\n";
    return util::writeFile(s.path, out);
}
bool capture(Scene* s) {  // everything the menu made that stands within 150 m of you
    static Entity found[2048];
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    const float k = game::rotIsDegrees() ? 1.f : 57.2957795f;
    s->pieces.clear();
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, z0 = 1e9f;
    for (int kind : {0, 1, 2}) {
        const int n = std::clamp(kind == 0 ? worldGetAll(VH_WORLD_OBJECTS, found, 2048) : nocatAll(kind == 1 ? 1 : 0, found, 2048), 0, 2048);
        for (int i = 0; i < n && s->pieces.size() < kMost; ++i) {
            const Entity e = found[i];
            if (!game::spawnedByKerosene(e) || !game::exists(e) || e == me || e == game::vehicle() || yes(ENTITY::IS_ENTITY_ATTACHED(e))) continue;
            Piece p;
            p.kind = kind;
            p.key = game::modelOf(e);
            p.pos = game::coords(e);
            if (!p.key || game::dist(p.pos, c) > 150.f) continue;
            if (kind == 2 && (!alive(e) || bodyguards::isBodyguard(e) || PED::GET_VEHICLE_PED_IS_USING(e, FALSE).valid())) continue;
            const Vector3 r = ENTITY::GET_ENTITY_ROTATION(e, 2);
            p.rot = game::vec(r.x * k, r.y * k, r.z * k);
            p.frozen = yes(ENTITY::_IS_ENTITY_FROZEN(e));
            p.still = kind == 2;
            x0 = std::min(x0, p.pos.x), x1 = std::max(x1, p.pos.x), y0 = std::min(y0, p.pos.y), y1 = std::max(y1, p.pos.y);
            float z = 0;  // the ground under it, unless it floats
            z0 = std::min(z0, game::groundZ(game::vec(p.pos.x, p.pos.y, p.pos.z + 0.5f), &z) && p.pos.z - z < 3.f ? z : p.pos.z);
            s->pieces.push_back(p);
        }
    }
    if (s->pieces.empty()) return false;
    s->base = game::vec((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, z0);
    s->radius = 0;
    for (const Piece& p : s->pieces) s->radius = std::max(s->radius, std::hypot(p.pos.x - s->base.x, p.pos.y - s->base.y));
    return true;
}
bool putUp(const Piece& p, const Vector3& at, Entity* out) {  // worker fiber; held still until the whole scene is up
    if (!game::loadModel(p.key, 9000)) return false;
    bool ok = false;
    if (p.kind == 1) { Vehicle v; ok = game::modelIsVehicle(p.key) && game::createVehicle(p.key, at, 0.f, &v); *out = v; }
    else if (p.kind == 2) { Ped d; ok = game::modelIsPed(p.key) && game::createPed(p.key, at, 0.f, &d); *out = d; }
    else { Object o; ok = game::createObject(p.key, at, &o, true); *out = o; }
    game::releaseModel(p.key);
    if (!ok || !game::exists(*out)) return false;
    ENTITY::FREEZE_ENTITY_POSITION(*out, TRUE);
    const float k = game::rotIsDegrees() ? 1.f : 0.01745329252f;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(*out, at, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_ROTATION(*out, game::vec(p.rot.x * k, p.rot.y * k, p.rot.z * k), 2, FALSE);
    return true;
}
void prune() { g_up.erase(std::remove_if(g_up.begin(), g_up.end(), [](const Up& u) { return !game::exists(u.e); }), g_up.end()); }
int takeDown(const std::string& name) {  // "": every one
    int n = 0;
    for (Up& u : g_up) if ((name.empty() || u.scene == name) && game::exists(u.e) && u.e != game::vehicle()) { gone(u.e); ++n; }
    g_up.erase(std::remove_if(g_up.begin(), g_up.end(), [&](const Up& u) { return name.empty() || u.scene == name; }), g_up.end());
    return n;
}
void load(const Scene& s, bool here) {
    if (g_total) return util::notify("A scene is still going up");
    if (const char* why = blocked()) if (weatherfix::missionNow() == 1 || loading()) return util::notify("%s", why);
    prune();
    const Ped me = game::me();
    Vector3 to = s.base;
    if (here) {
        to = game::offset(me, 0.f, s.radius + 5.f, 0.f);
        float z = 0;
        to.z = game::groundZ(game::vec(to.x, to.y, to.z + 4.f), &z) && std::fabs(z - to.z) < 15.f ? z : to.z - 1.f;
    }
    const uint32_t run = ++g_run;
    g_total = int(s.pieces.size());
    g_done = 0;
    if (!jobs::post("Loading a scene", [s, to, here, run] {
            struct Done { ~Done() { g_total = g_done = 0; } } done;
            if (run != g_run) return;
            if (!here && game::dist(game::coords(game::me()), s.base) > 200.f) {
                teleport::Request r;
                r.to = game::vec(s.base.x + s.radius + 4.f, s.base.y, s.base.z + 1.f);
                r.label = s.name;
                if (!teleport::land(r).ok || run != g_run) return;
            }
            std::vector<Piece> order = s.pieces;  // objects first: cars and people may stand on them
            std::stable_sort(order.begin(), order.end(), [](const Piece& a, const Piece& b) { return a.kind < b.kind; });
            std::vector<std::pair<Entity, Piece>> up;
            for (const Piece& p : order) {
                if (run != g_run) break;
                Entity e;
                if (putUp(p, game::vec(p.pos.x + to.x - s.base.x, p.pos.y + to.y - s.base.y, p.pos.z + to.z - s.base.z), &e)) {
                    up.push_back({e, p});
                    g_up.push_back({e, s.name});
                } else util::log("scenes: 0x%016llX wouldn't load", (unsigned long long)p.key);
                ++g_done;
                WAIT(0);
            }
            if (run != g_run) { for (auto& u : up) gone(u.first); return prune(); }
            for (auto& u : up) {
                if (!game::exists(u.first)) continue;
                if (u.second.kind == 2 && u.second.still) {
                    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(u.first, TRUE);
                    TASK::TASK_STAND_STILL(u.first, -1);
                }
                ENTITY::FREEZE_ENTITY_POSITION(u.first, u.second.frozen ? TRUE : FALSE);
            }
            util::notify("%s is up: %d of %d pieces", s.name.c_str(), int(up.size()), int(s.pieces.size()));
            ui::refresh();
        })) g_total = 0;
}
void off() { ++g_run; takeDown(""); }
void saveNew() {
    Scene s, other;
    if (!capture(&s)) return util::notify("Nothing you built is near you");
    for (int i = 1;; ++i) if (!find(s.name = util::fmt("My Scene %d", i), &other)) break;
    if (!save(s)) return util::notify("Couldn't save it");
    util::notify("Saved as %s: %d pieces", s.name.c_str(), int(s.pieces.size()));
    ui::refresh();
}
int build() {
    g_list = ui::create("Saved Scenes");
    g_page = ui::create("Saved Scene");
    ui::get(g_list).remember = ui::get(g_page).remember = false;
    ui::get(g_list).rebuild = [](ui::Menu& m) {
        m.items.clear();
        m.action("Save What I Built", "Keeps every object, vehicle and person the menu put within 150 m of you, just as they stand. You can rename it after.", saveNew);
        for (const Scene& s : all()) {
            const std::string name = s.name;
            m.link(name, g_page, "Put it up, change it or delete it.", [name] { g_open = name; }).val([n = int(s.pieces.size())] { return util::fmt("%d pieces", n); });
        }
    };
    ui::get(g_page).rebuild = [](ui::Menu& m) {
        m.items.clear();
        Scene s;
        if (!find(g_open, &s)) { m.info("It's Gone", "Go back and pick another."); return; }
        m.action("Put It Up Where I Built It", "Everything goes back to its own place. If that's far away, you go there first.", [s] { load(s, false); });
        m.action("Put It Up Here", "The whole scene in front of you.", [s] { load(s, true); });
        m.action("Take It Down", "Removes its pieces from the world. The saved scene stays.", [s] { util::notify("%d pieces removed", takeDown(s.name)); });
        m.action("Save Over It", "What stands near you now becomes this scene.", [s] {
            Scene t = s;
            if (!capture(&t)) return util::notify("Nothing you built is near you");
            util::notify(save(t) ? "Saved: %d pieces" : "Couldn't save it", int(t.pieces.size()));
            ui::refresh();
        });
        m.action("Rename Scene", "Needs a keyboard.", [s] {
            ui::textInput("Name", s.name, [s](const std::string& typed) {
                Scene t = s, other;
                t.name = oneLine(typed);
                if (t.name.empty()) return;
                if (util::lower(t.name) != util::lower(s.name) && find(t.name, &other)) return util::notify("You already have %s", other.name.c_str());
                if (!save(t)) return util::notify("Couldn't rename it");
                for (Up& u : g_up) if (u.scene == s.name) u.scene = t.name;
                g_open = t.name;
                ui::refresh();
            });
        });
        m.action("Delete Scene", "Press it twice. What stands in the world stays.", [s] {
            const double t = util::now();
            if (t >= g_sure) { g_sure = t + 3.0; return util::notify("Press it again to delete %s", s.name.c_str()); }
            g_sure = 0;
            util::notify(DeleteFileW(s.path.c_str()) ? "Deleted %s" : "Couldn't delete %s", s.name.c_str());
            ui::refresh();
        });
    };
    return g_list;
}
void tick() {
    if (!g_total) return;
    if (!teleport::busy() && loading()) ++g_run;  // a loading screen: what's up of it goes again
    if (!ui::hidden()) bar(util::fmt("Putting the scene up   %d of %d", g_done, g_total), ui::accent());
}
}  // namespace
}  // namespace scenes

// ==== all of it ====
void install(int modes) {
    if (modes >= 0) ui::get(modes).link("Beach Landing", beach::build(), "Storm Ocean Beach with boats full of soldiers, against tanks, jets and shells.");
    const int traffic = page("Traffic & Peds"), wanted = page("Wanted Level"), builder = page("Builder");
    const int to = traffic >= 0 ? traffic : modes;
    if (to >= 0) {
        ui::get(to).link("Smart Traffic", smart::build(), "Drivers change lanes, make room when you flash your lights, and mind sirens, crashes and the weather.");
        ui::get(to).link("Wild Streets", wild::build(), "Road rage, faster cars and people who come after you.");
        ui::get(to).link("Street Chaos", mayhem::build(), "Cars that ram you, spin or explode, and time that waits for you.");
    }
    if (wanted >= 0)
        ui::get(wanted)
            .list("Police Response", &wild::g_response, {"Normal", "Fast", "Instant", "Slow", "None"}, "How quickly the police come once you have stars.")
            .integer("Minimum Stars", &wild::g_minStars, 0, 5, 1, "%d", "Your first star jumps straight to this many. 0 is off.");
    if (builder >= 0) ui::get(builder).link("Saved Scenes", scenes::build(), "Keep what you built and put it up again any time, there or where you are.");
    if (traffic < 0 || wanted < 0 || builder < 0) util::log("modes: a page is missing (%d %d %d)", traffic, wanted, builder);
}
void tick(double now) {
    beach::tick(now);
    scenes::tick();
    const bool street = smart::g_set.enabled || smart::g_running || wild::g_rage || wild::g_hit || wild::g_speed > 1.001f || wild::g_ambush || wild::g_response || wild::g_minStars ||
                        wild::g_applied || !wild::g_drivers.empty() || !wild::g_ambushers.empty();
    if (!street && !mayhem::any()) return;
    const Ped me = game::me();
    if (!me.valid()) return;
    const bool pause = !game::exists(me) || loading() || weatherfix::missionNow() == 1;  // a mission keeps the game's own streets
    smart::tick(now, pause);
    wild::tick(now, pause);
    mayhem::tick(now, pause);
}
void off() {
    beach::stop(nullptr);
    smart::g_set.enabled = false;
    smart::off();
    wild::g_rage = wild::g_hit = false;
    wild::g_speed = 1.f;
    wild::g_ambush = wild::g_response = wild::g_minStars = 0;
    wild::off();
    mayhem::off();
    scenes::off();
}

}  // namespace nocat::ported_modes2
