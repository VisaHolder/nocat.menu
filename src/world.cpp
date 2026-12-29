// Kerosene - World controls, Time & Weather, Mission.
#include "kerosene.h"

#include "seh.h"
namespace nocat::ported_extra { bool fastClock(bool on); }
namespace nocat::ported_scene { bool clockHeld(); }  // a City Look stands still
namespace nocat::ported_modes { bool clockHeld(); }  // Zombies' night
namespace nocat::ported_zworld { bool on(); bool empties(int which, int row); bool clockHeld(); bool settling(); }  // Zombie World
#include "../nocat/feud.h"
namespace world {
namespace {
// ---- world ----
bool g_freeze = false, g_riot = false, g_riotPlayer = false, g_flee = false, g_noCops = false, g_keepClear = false;
bool g_spareMission = true;
int g_traffic = 4, g_peds = 4, g_gravity = 0, g_clearR = 1, g_clearWhat = 0;
const float kDensity[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
const char* const kDensityNames[] = {"None", "x0.25", "x0.5", "x0.75", "Normal", "x1.5", "x2"};
const char* const kCrowdNames[] = {"None", "x0.25", "x0.5", "x0.75", "Normal", "Busy", "Packed"};
const float kClearR[] = {25.f, 50.f, 100.f, 250.f};
const char* const kClearNames[] = {"25 m", "50 m", "100 m", "250 m"};
const char* const kClearWhatNames[] = {"Everything", "Peds", "Vehicles"};
const char* const kGravity[] = {"Normal", "Low", "Very Low", "Moon"};
// The physics' own function takes the gravity as a vector. It keeps the strength and gives every car its share, but a car would then have about the
// square of it (once in the world, once in the car): so the cars' part is called once more with 1. Each function is compared byte by byte first
// (-1: an address inside, not compared), and a car slot without a model yet would fault: then it waits for the next frame.
namespace pull {
constexpr float kSteps[] = {9.8f, 7.5f, 5.f, 2.6f}, kNormal = 9.8f;  // gentler than 6, 3 and 1.6: the owner wants these
constexpr uint32_t kSetAt = 0x59B2640, kResetAt = 0x59B2620, kCarsAt = 0x1CA5040, kCarAt = 0x11D9480, kStrengthAt = 0x6DD5D7C, kPoolAt = 0x99AAD98;
constexpr uint32_t kMaxCars = 0x20000, kCarGravity = 0x448;  // the pool's index mask + 1; where a car keeps its share
constexpr short kSetCode[] = {
    0xC5, 0xF8, 0x28, 0x01, 0xC5, 0xE8, 0x57, 0xD2, 0xC4, 0xE2, 0x79, 0x18, 0x25, -1, -1, -1, -1, 0xC5, 0xF8, 0x59, 0xC8, 0xC4, 0xE3, 0x71, 0x0C, 0xCA, 0x08, 0xC5,
    0xF3, 0x7C, 0xC9, 0xC5, 0xF3, 0x7C, 0xC9, 0xC5, 0xF8, 0x52, 0xD1, 0xC5, 0xE8, 0x59, 0xDA, 0xC5, 0xE0, 0x59, 0xD9, 0xC4, 0xE2, 0x61, 0xAA, 0xE4, 0xC5, 0xFA, 0x10, 0x1D,
    -1, -1, -1, -1, 0xC4, 0xE2, 0x69, 0x98, 0xE2, 0xC5, 0xE2, 0xC2, 0xD9, 0x02, 0xC5, 0xDA, 0x59, 0xD1, 0xC5, 0xD8, 0x59, 0xC0, 0xC5, 0xE0, 0x54, 0xD2, 0xC4, 0xE2,
    0x79, 0x18, 0x1D, -1, -1, -1, -1, 0xC5, 0xFA, 0x11, 0x15, -1, -1, -1, -1, 0xC5, 0xE0, 0xC2, 0xC9, 0x01, 0xC5, 0xF0, 0x54, 0xC0, 0xC5, 0xF8, 0x29, 0x05,
    -1, -1, -1, -1, 0xE9, 0x07, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x10, 0x05, -1, -1, -1, -1,
    0xE8, 0x0F, 0x00, 0x00, 0x00, 0xE8, -1, -1, -1, -1, 0x90, 0x48, 0x83, 0xC4, 0x28, 0xE9, -1, -1, -1, -1, 0xC5, 0xFA, 0x59, 0x0D, -1, -1, -1, -1,
    0xC5, 0xE8, 0x57, 0xD2, 0xC5, 0xFA, 0xC2, 0xC2, 0x00, 0xC4, 0xE2, 0x79, 0x18, 0x15, -1, -1, -1, -1, 0xC4, 0xE3, 0x71, 0x4A, 0xC2, 0x00, 0xE9, -1, -1, -1,
    -1};
constexpr short kResetCode[] = {
    0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x28, 0x05, -1, -1, -1, -1, 0x48, 0x8D, 0x4C, 0x24, 0x20, 0xC5, 0xF8, 0x29, 0x01, 0xE8, 0x06, 0x00, 0x00, 0x00, 0x90, 0x48,
    0x83, 0xC4, 0x38, 0xC3};
constexpr short kCarsCode[] = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x8B, 0x35, -1, -1, -1, -1, 0xC5, 0xFA, 0x11, 0x05, -1, -1, -1, -1, 0x8B,
    0x46, 0x0C, 0x85, 0xC0, 0x74, 0x31, 0x31, 0xFF, 0x4C, 0x8B, 0x46, 0x28, 0x89, 0xFA, 0x48, 0x8B, 0x0E, 0x81, 0xE2, 0xFF, 0xFF, 0x01, 0x00, 0x45, 0x8B, 0x04, 0x90, 0xC4,
    0x62, 0x38, 0xF2, 0x46, 0x30, 0x41, 0x0F, 0x95, 0xC0, 0x48, 0x85, 0xC9, 0x41, 0x0F, 0x94, 0xC1, 0x45, 0x08, 0xC1, 0x74, 0x13, 0xFF, 0xC7, 0x39, 0xC7, 0x72, 0xD1, 0xC5,
    0xF8, 0x28, 0x74, 0x24, 0x20, 0x48, 0x83, 0xC4, 0x38, 0x5F, 0x5E, 0xC3, 0xC5, 0xFA, 0x59, 0x0D, -1, -1, -1, -1, 0x0F, 0xAF, 0x56, 0x08, 0xC5, 0xF8, 0x28, 0xF0,
    0x48, 0x01, 0xD1, 0xE8, -1, -1, -1, -1, 0x8B, 0x46, 0x0C, 0xC5, 0xF8, 0x28, 0xC6, 0xEB, 0xCC};
constexpr short kCarCode[] = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x30, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x8B, 0x41, 0x08, 0xC5, 0xFA, 0x10, 0x3D, -1, -1,
    -1, -1, 0x48, 0x89, 0xCE, 0xC5, 0xF9, 0x6F, 0xF1, 0x48, 0x83, 0xE0, 0xF0, 0x0F, 0xB6, 0x88, 0xFA, 0x00, 0x00, 0x00, 0x83, 0xF9, 0x07, 0x0F, 0x84, 0xFF, 0x00, 0x00,
    0x00, 0x83, 0xF9, 0x02, 0x0F, 0x84, 0x15, 0x01, 0x00, 0x00, 0x8B, 0x88, 0x9C, 0x00, 0x00, 0x00, 0xE8, -1, -1, -1, -1, 0x8B, 0x48, 0x30, 0x85, 0xC9};
float g_in = kNormal;  // what the game has from us
int g_faults = 0;
bool g_bad = false;    // not this game version, or it faulted

uintptr_t at(uint32_t rva) { return reinterpret_cast<uintptr_t>(getGameBase()) + rva; }  // not the process's own exe: that is the launcher
// The launchers' own rewriting (clzero, rdpru, rdpid, monitorx, mwaitx, clwb, extrq, insertq, and loads from gs) meets none of these functions. If
// something else is in the way, the log says where it starts, how much of the function it is and what stands there.
template <size_t N> bool same(const char* name, uint32_t rva, const short (&code)[N]) {
    uint8_t b[N];
    if (!memRead(reinterpret_cast<const void*>(at(rva)), b, N)) { util::log("gravity: %s at game+0x%X can't be read", name, rva); return false; }
    size_t first = N, last = 0, bad = 0;
    for (size_t i = 0; i < N; ++i) if (code[i] >= 0 && code[i] != b[i]) { first = std::min(first, i); last = i; ++bad; }
    if (!bad) return true;
    std::string found, want;
    for (size_t i = first > 4 ? first - 4 : 0; i < std::min(N, first + 20); ++i) {
        found += util::fmt(" %02X", b[i]);
        want += code[i] < 0 ? std::string(" ??") : util::fmt(" %02X", code[i]);
    }
    util::log("gravity: %s at game+0x%X isn't the known one: %d of %d bytes differ, from +0x%X to +0x%X; from +0x%X there is%s, wanted%s", name, rva, int(bad), int(N), int(first), int(last),
              int(first > 4 ? first - 4 : 0), found.c_str(), want.c_str());
    return false;
}
bool goes(const char* name, uint32_t rel, uint32_t to) {  // the call, jump or load whose distance is at `rel` leads to `to`
    int32_t d = 0;
    const bool ok = memRead(reinterpret_cast<const void*>(at(rel)), &d, 4) && uint32_t(int64_t(rel) + 4 + d) == to;
    if (!ok) util::log("gravity: %s, read at game+0x%X, leads to game+0x%X, wanted game+0x%X", name, rel, uint32_t(int64_t(rel) + 4 + d), to);
    return ok;
}
bool works() {
    if (!getGameBase()) return false;
    static const bool k = [] {  // all are looked at, so the log has everything at once
        const bool code[] = {same("set", kSetAt, kSetCode), same("reset", kResetAt, kResetCode), same("cars", kCarsAt, kCarsCode), same("car", kCarAt, kCarCode)};
        for (const bool ok : code) if (!ok) return false;
        const bool ways[] = {goes("reset's call of set", kResetAt + 0x16, kSetAt), goes("set's jump to cars", kSetAt + 0xC1, kCarsAt), goes("cars' call of car", kCarsAt + 0x74, kCarAt),
                             goes("the strength", kSetAt + 0x5F, kStrengthAt), goes("the car pool", kCarsAt + 0xF, kPoolAt)};
        for (const bool ok : ways) if (!ok) return false;
        return true;
    }();
    return k;
}
// Every car the game's function will visit has a model. The walk is the game's own: a slot is taken when it has all bits of the mask.
bool carsReady() {
    bool ok = true;
    NC_TRY {
        const uint8_t* pool = *reinterpret_cast<uint8_t* const volatile*>(at(kPoolAt));
        if (!pool) return false;
        const uint8_t* cars = *reinterpret_cast<uint8_t* const*>(pool);
        const uint32_t size = *reinterpret_cast<const uint32_t*>(pool + 8), cap = *reinterpret_cast<const uint32_t*>(pool + 0xC);
        const uint32_t* slots = *reinterpret_cast<uint32_t* const*>(pool + 0x28);
        const uint32_t mask = *reinterpret_cast<const uint32_t*>(pool + 0x30);
        if (cap > kMaxCars || (cap && size <= kCarGravity)) return false;
        if (!cars) return true;
        for (uint32_t i = 0; i < cap; i++)
            if (!(~slots[i] & mask) && !(*reinterpret_cast<const uint64_t*>(cars + uint64_t(i) * size + 8) & ~uint64_t{0xF})) return false;
    } NC_EXCEPT(EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    return ok;
}
bool callGame(float strength) {
    volatile bool ok = false;
    NC_TRY {
        if (strength == kNormal) reinterpret_cast<void (*)()>(at(kResetAt))();
        else {
            alignas(16) const float down[4] = {0, 0, -strength, 0};
            reinterpret_cast<void (*)(const float*)>(at(kSetAt))(down);
            reinterpret_cast<void (*)(float)>(at(kCarsAt))(1.0f);
        }
        ok = true;
    } NC_EXCEPT(EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    return ok;
}
float now() { float g = 0; return memRead(reinterpret_cast<const void*>(at(kStrengthAt)), &g, 4) ? g : 0.f; }
// The step the row says goes in, when it isn't yet: every frame, and at once when it is turned off.
void hold() {
    const float want = kSteps[std::clamp(g_gravity, 0, 3)];
    if (want == g_in || (g_bad && want != kNormal)) return;
    if (!works()) {
        g_bad = true;
        g_gravity = 0;
        util::notify("Gravity doesn't work in this game version");
        return;
    }
    if (!carsReady()) return;
    if (callGame(want)) {
        g_in = want;
        g_faults = 0;
        util::log("gravity: %.1f m/s2", double(now()));
    } else if (++g_faults >= 3) {
        util::log("gravity: the game's function faulted 3 times, %.1f is given up", double(want));
        g_bad = true;
        g_gravity = 0;
        g_faults = 0;
        if (want == kNormal || callGame(kNormal)) g_in = kNormal;
    }
}
void unload() { g_gravity = 0; hold(); }
}  // namespace pull
// CLEAR_AREA takes (position, radius, flags) as in RDR2, whose known flag names include PROJECTILES 0x1,
// BROADCAST 0x80000 and AMBIENT_POPULATION 0x100000. Up to 0.9.0 Kerosene passed 0, and Clear Area did nothing
// visible in game. 0x0B5C0583 is the value gta6master (MIT) passes, taken from a reference trainer; it carries
// the ambient population and projectile bits. Not yet confirmed in game here: the sweep below does the work
// either way, with the deletion Kerosene's spawner already uses (tested).
constexpr int kClearAreaFlags = 0x0B5C0583;
std::vector<Entity> g_frozen;
std::vector<Ped> g_rioters;
double g_nextFreeze = 0, g_nextRiot = 0, g_nextKeepClear = 0;

// Traffic Density None and after (#52; 0.14.1, Daniel210191's pull request #321). None keeps the game's random trains
// and boats off and the ambient vehicle range at 0 every frame. Despite its name, the game's per-frame reset doesn't put
// that range back on 1.0.2.1, and traffic comes from the smaller of the density and the range: leaving None left the
// roads empty at any density until the game restarted. Leaving None (or Turn Everything Off, Reset or Unload Kerosene)
// now sets the range back to 1 once, with the trains and boats. A hot reload (Insert) forgets that None was on while the
// game still holds the 0, so state.ini keeps the game session None was set in (traffic_none_session), cleared again
// when None ends: a marker from an earlier run of the game is ignored.
// Insert can unload the trainer while None is active. Only reclaim a restriction
// set by Kerosene in this same game process, even with Remember Options disabled.
bool trafficSuppressedBeforeReload() {
    const auto& session = util::gameSessionId();
    util::Ini ini;
    return !session.empty() && ini.load(util::dataDir() + L"state.ini") &&
           ini.get("traffic_none_session") == session;
}

void saveTrafficSuppression(bool off) {
    const auto& session = util::gameSessionId();
    if (session.empty()) return;
    const auto path = util::dataDir() + L"state.ini";
    util::Ini ini;
    ini.load(path);
    ini.set("traffic_none_session", off ? session : "");
    ini.save(path, "# nocat.menu runtime state (used to recover after a hot reload)\n");
}

void suppressTraffic(bool off) {
    static bool suppressed = trafficSuppressedBeforeReload();
    // On 1.0.2.1 the per-frame density reset skips the ambient vehicle cap.
    // Leaving it at zero can prevent new traffic even at a positive density.
    if (off || suppressed)
        VEHICLE::SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME(off ? 0.f : 1.f);
    if (off == suppressed) return;
    VEHICLE::SET_RANDOM_TRAINS(off ? FALSE : TRUE);
    VEHICLE::SET_RANDOM_BOATS(off ? FALSE : TRUE);
    suppressed = off;
    saveTrafficSuppression(off);
}

// ---- what is around you ----
// GTA VI's nearby lists are short (yours holds about 16 entries), so a wide area is found the way Visuals finds it:
// your list, then the lists of up to `hops` peds found, then the people in the vehicles found. Every entry is
// checked to exist and to be within r of you.
struct Area {
    std::vector<Ped> peds;
    std::vector<Vehicle> vehs;
};

template <typename T>
void addOnce(std::vector<T>& v, const T& e, size_t cap) {
    if (!e.valid() || v.size() >= cap) return;
    for (const T& o : v)
        if (o == e) return;
    v.push_back(e);
}

int hopsFor(float r) { return r <= 30.f ? 4 : r <= 60.f ? 10 : r <= 120.f ? 20 : 40; }

Area gather(float r, size_t cap, int hops) {
    Area a;
    const Ped me = game::me();
    if (!game::exists(me)) return a;
    const Vector3 c = game::coords(me);
    const Vehicle mine = game::vehicle();
    auto within = [&](const Entity& e) { return game::exists(e) && game::dist(game::coords(e), c) <= r; };
    auto addPed = [&](const Ped& p) {
        if (p.valid() && p != me && within(p) && !PED::IS_PED_A_PLAYER(p)) addOnce(a.peds, p, cap);
    };
    auto addVeh = [&](const Vehicle& v) {
        if (v.valid() && v != mine && within(v)) addOnce(a.vehs, v, cap);
    };
    for (const Ped& p : game::nearbyPeds(r, int(cap))) addOnce(a.peds, p, cap);
    for (const Vehicle& v : game::nearbyVehicles(r, int(cap))) addOnce(a.vehs, v, cap);
    for (size_t i = 0; i < a.peds.size() && hops > 0 && a.peds.size() < cap; ++i, --hops) {
        const Ped src = a.peds[i];
        if (!game::exists(src)) continue;
        for (const Ped& p : game::pedsNear(src, 64)) addPed(p);
        for (const Vehicle& v : game::vehiclesNear(src, 32)) addVeh(v);
    }
    // Drivers and passengers: the nearby lists don't always carry the people in vehicles (seats -1..2, as Visuals).
    for (const Vehicle& v : a.vehs)
        for (int seat = -1; seat < 3; ++seat) addPed(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat));
    return a;
}

bool inVehicle(const Ped& p, const Vehicle& v) {
    if (!p.valid() || !game::exists(v)) return false;
    for (int seat = -1; seat < 3; ++seat)
        if (Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat)) == p) return true;
    return false;
}

// Left alone by Clear Area, Freeze and Riot: you, your story character while you are another ped (hidden under
// you), your bodyguards and anyone riding with you.
bool yours(const Ped& p, const Vehicle& mine) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p) ||
           (mine.valid() && inVehicle(p, mine));
}

// A story mission's own character or vehicle. IS_ENTITY_A_MISSION_ENTITY can't tell: in game (2026-12-06) it was
// true for all 18 ordinary peds and vehicles around you, so GTA VI's ambient population is script-owned, and the
// game's CLEAR_AREA spared them all too. The population type tells: GTA V's ePopulationType has 7 = mission and
// 1-5 = the random kinds (permanent, parked, patrol, scenario, ambient). What Kerosene spawned is never one.
constexpr uint32_t kPopMission = 7;
// 0.14.1 (Daniel210191's pull request #292): with Traffic Density None, a car ordered from ScooterBros vanished as you
// walked up to it: it's neither your current nor your last vehicle, so the sweep took it. A delivery reads population
// type 8 on 1.0.2.1 (an Elegy, a Cypher and a Neon, checked in game). The sweep spares a vehicle of that type, and so
// whoever rides in it; Clear Area and Keep Area Clear still take it (you asked for that). Type 8 is a population
// category, not ownership: another vehicle of that type stays too while it has it.
constexpr uint32_t kPopDelivery = 8;
// Left alone by a clear (with yours, above): a story mission's own (Spare Story Missions on), and in the sweep what
// Kerosene spawned and a delivery. Read the population type only when it can matter.
bool keepForClear(const Entity& e, bool sweep, bool vehicle) {
    if (!sweep && !g_spareMission) return false;
    if (game::spawnedByKerosene(e)) return sweep;
    if (!g_spareMission && !vehicle) return false;
    const uint32_t pop = ENTITY::GET_ENTITY_POPULATION_TYPE(e);
    return (g_spareMission && pop == kPopMission) || (sweep && vehicle && pop == kPopDelivery);
}

// For the log: how many of each population type, and how many say "mission entity" (one line per Clear Area).
std::string census(const std::vector<Entity>& all) {
    int types[16] = {}, other = 0, mission = 0, ours = 0;
    for (const Entity& e : all) {
        if (!game::exists(e)) continue;
        const uint32_t t = ENTITY::GET_ENTITY_POPULATION_TYPE(e);
        if (t < 16) ++types[t]; else ++other;
        mission += ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) ? 1 : 0;
        ours += game::spawnedByKerosene(e) ? 1 : 0;
    }
    std::string s = "population types";
    for (int t = 0; t < 16; ++t)
        if (types[t]) s += util::fmt(" %d:%d", t, types[t]);
    if (other) s += util::fmt(" other:%d", other);
    return s + util::fmt(", mission-entity flag %d, Kerosene's %d", mission, ours);
}

// ---- Clear Area ----
// Kept: you and yours (above), your current and last vehicle and, with Spare Story Missions on, a story mission's
// own peds and vehicles (keepForClear). What you spawned with Kerosene goes too. A vehicle carrying a kept ped is
// kept with it.
struct Cleared {
    int peds = 0, vehs = 0, kept = 0;
};

// sweep (Density None, below; 0.11.1, from akarakalp's pull request #111): what Kerosene spawned stays too, so None never
// takes your cars; the game's own CLEAR_AREA isn't used; and when only people are swept, the drivers and passengers of
// traffic stay (a car left without its driver would stand in the road).
Cleared clearArea(float r, int what, int hops, bool log = false, bool sweep = false) {
    Cleared out;
    const Ped me = game::me();
    if (!game::exists(me)) return out;
    const Vector3 c = game::coords(me);
    const Vehicle mine = game::vehicle();
    const Vehicle last = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    const bool peds = what != 2, vehs = what != 1;
    // Found before the game's own clear, so what it removes is counted too.
    Area a = gather(r, 400, hops);
    if (log) {
        std::vector<Entity> all(a.peds.begin(), a.peds.end());
        all.insert(all.end(), a.vehs.begin(), a.vehs.end());
        util::log("world: clear %.0f m found %d peds, %d vehicles; %s", r, int(a.peds.size()), int(a.vehs.size()), census(all).c_str());
    }

    if (what == 0 && ui::settings.experimental && !sweep) {
        MISC::CLEAR_AREA(c, r, kClearAreaFlags);
        FIRE::STOP_FIRE_IN_RANGE(c, r);
        GRAPHICS::REMOVE_DECALS_IN_RANGE(c, r);
    }

    auto keptPed = [&](const Ped& p) { return yours(p, mine) || keepForClear(p, sweep, false); };
    std::vector<Vehicle> keptVehs;
    for (Vehicle v : a.vehs) {
        if (!game::exists(v)) continue;
        bool keep = v == mine || v == last || (sweep && !vehs) || keepForClear(v, sweep, true);
        for (int seat = -1; seat < 3 && !keep; ++seat) {
            const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
            keep = occ.valid() && game::exists(occ) && keptPed(occ);
        }
        if (keep) keptVehs.push_back(v);
    }
    auto inKeptVehicle = [&](const Ped& p) {
        for (const Vehicle& v : keptVehs)
            if (inVehicle(p, v)) return true;
        return false;
    };

    if (peds)
        for (Ped p : a.peds) {
            if (!game::exists(p)) { ++out.peds; continue; }  // the game's clear took it
            if (keptPed(p) || inKeptVehicle(p)) { ++out.kept; continue; }
            if (game::deleteEntity(p)) ++out.peds;
        }
    if (vehs)
        for (Vehicle v : a.vehs) {
            if (!game::exists(v)) { ++out.vehs; continue; }
            if (std::find(keptVehs.begin(), keptVehs.end(), v) != keptVehs.end()) { ++out.kept; continue; }
            // Its driver and passengers go with it (none of them is kept, or the vehicle would be), so nobody is
            // left standing in the road.
            for (int seat = -1; seat < 3; ++seat) {
                Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
                if (occ.valid() && game::exists(occ) && !PED::IS_PED_A_PLAYER(occ)) game::deleteEntity(occ);
            }
            if (game::deleteEntity(v)) ++out.vehs;
        }
    g_frozen.erase(std::remove_if(g_frozen.begin(), g_frozen.end(), [](const Entity& e) { return !game::exists(e); }), g_frozen.end());
    g_rioters.erase(std::remove_if(g_rioters.begin(), g_rioters.end(), [](const Ped& e) { return !game::exists(e); }), g_rioters.end());
    return out;
}

void clearNow() {
    const Cleared c = clearArea(kClearR[g_clearR], g_clearWhat, hopsFor(kClearR[g_clearR]), true);
    std::string kept = c.kept ? util::fmt(", kept %d (yours or story mission)", c.kept) : std::string();
    if (g_clearWhat == 1) util::notify("Cleared %s: %d peds%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.peds, kept.c_str());
    else if (g_clearWhat == 2) util::notify("Cleared %s: %d vehicles%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.vehs, kept.c_str());
    else util::notify("Cleared %s: %d peds, %d vehicles%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.peds, c.vehs, kept.c_str());
    if (c.peds + c.vehs == 0 && c.kept > 0 && g_spareMission)
        util::notify("Everything here counts as a story mission's: switch off Spare Story Missions to clear it");
    util::log("world: clear %s (%s): %d peds, %d vehicles removed, %d kept, game clear %s", kClearNames[g_clearR],
              kClearWhatNames[g_clearWhat], c.peds, c.vehs, c.kept,
              g_clearWhat == 0 && ui::settings.experimental ? "on" : "off");
}

// ---- reveal map (0.10.1, Kyuhl, pull request #48) ----
// SET_MINIMAP_FOW_REVEAL_COORDINATE(point, map) looks `map` up in the fog manager's table and does nothing for a hash
// that isn't there, which is why every name tried up to 0.10.0 did nothing. Read from the running game (1.0.2.1), the
// table holds a single fog map, 0x36548962 (its name isn't known). Reveals on it clear the pause map's fog (checked in
// game, points 20-25 m apart, then the whole map). The cleared fog is kept in the save; the game's only way back,
// RESET_MINIMAP_FOW, fogs the whole map again, explored parts included: so the row asks for a second press.
// Every kFowStep metres over the map's extent, on the worker fiber, a few milliseconds of calls a frame (about 420,000
// points: a time budget instead of #48's fixed 500 a frame, so it's as quick as the frame rate allows without a stutter).
constexpr uint32_t kFogMap = 0x36548962u;
constexpr float kFowStep = 25.f;
// The map's extent: the 1,414 places in locations.txt span x -9832..3147, y -8000..8929; with a margin.
constexpr float kMapX0 = -10500.f, kMapX1 = 3800.f, kMapY0 = -8700.f, kMapY1 = 9600.f;
constexpr double kFrameBudget = 0.03, kConfirmWithin = 15.0;
bool g_revealing = false;
double g_revealAsked = -100;

void revealMap() {
    if (!game::nativeOk(0xA99134918CCB7BFDull)) return util::notify("Reveal Map: this game build doesn't have the native it needs");
    if (g_revealing) return util::notify("Already revealing the map: give it a few seconds");
    const double t = util::now();
    if (t - g_revealAsked > kConfirmWithin) {
        g_revealAsked = t;
        return util::notify("Not done yet: press Reveal Map once more. The whole map opens up and it can't be undone");
    }
    g_revealAsked = -100;
    g_revealing = true;
    util::notify("Revealing the map...");
    jobs::post("Revealing the map", [] {
        const double started = util::now();
        int sent = 0, frames = 0;
        double sliceEnd = util::now() + kFrameBudget;
        for (float y = kMapY0; y <= kMapY1; y += kFowStep)
            for (float x = kMapX0; x <= kMapX1; x += kFowStep) {
                HUD::SET_MINIMAP_FOW_REVEAL_COORDINATE(game::vec(x, y, 0.f), kFogMap);
                if ((++sent & 63) == 0 && util::now() >= sliceEnd) {  // the clock is read every 64 calls
                    WAIT(0);
                    ++frames;
                    sliceEnd = util::now() + kFrameBudget;
                }
            }
        MAP::_SET_MINIMAP_FOW_SHOULD_UPDATE(TRUE, kFogMap);
        util::log("world: reveal map: %d points over %.0f x %.0f m in %.1f s (%d frames)", sent, kMapX1 - kMapX0, kMapY1 - kMapY0,
                  util::now() - started, frames);
        util::notify("Map revealed: open the pause map");
        g_revealing = false;
    });
}

// ---- time & weather ----
float g_speed = 1.0f;
int g_speedPreset = 0;
const float kSpeeds[] = {1.0f, 0.5f, 0.25f, 0.1f};
const char* const kSpeedNames[] = {"1.0x (normal)", "0.5x", "0.25x", "0.1x"};
// Freeze Time In Menu (0.14.1, Holacarlely's pull request #336): the game speed held while the menu is open. Off leaves Game Speed alone, 0.01x is the slowest
// the game allows (SET_TIME_SCALE bottoms out there), the rest are the slow motion presets. Remembered between
// sessions (Remember Options).
int g_menuSpeed = 0;
const float kMenuSpeeds[] = {1.0f, 0.01f, 0.1f, 0.25f, 0.5f, 1.0f};
const char* const kMenuSpeedNames[] = {"Off", "0.01x", "0.1x", "0.25x", "0.5x", "1.0x (normal)"};
bool g_slowed = false;  // SET_TIME_SCALE is being held away from 1.0 (slow motion or the menu freeze)
int g_hour = 12, g_minute = 0;
bool g_clockFrozen = false;
// Weather: weather.cpp (0.9.2).

// ---- mission ----
double g_failArmed = 0;

void unfreezeAll() {
    for (Entity& e : g_frozen)
        if (game::exists(e)) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    g_frozen.clear();
}

void stopRiot() {
    nocat::feud::end(nocat::feud::kRiot);
    for (Ped& p : g_rioters)
        if (game::exists(p)) {
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
            TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        }
    g_rioters.clear();
}

template <typename T>
std::vector<std::string> names(const T& arr) { return std::vector<std::string>(std::begin(arr), std::end(arr)); }
}  // namespace

int nocatCrowd() { return std::max(0, g_peds - 4); }  // ported_people_crowd.inl
bool nocatTraffic() { return g_traffic >= 4; }
bool nocatClockFrozen() { return g_clockFrozen; }
bool pedsFlee() { return g_flee; }  // Peds Flee From You
bool clockFrozen() { return g_clockFrozen; }
// For whoever lets go of the clock (or of the police): it runs again, unless Freeze Clock, a City Look or a mode's night still holds it.
void clockBack() { CLOCK::PAUSE_CLOCK(g_clockFrozen || nocat::ported_scene::clockHeld() || nocat::ported_modes::clockHeld() || nocat::ported_zworld::clockHeld() ? TRUE : FALSE, FALSE); }
void copsBack() { PED::SET_CREATE_RANDOM_COPS(g_noCops ? FALSE : TRUE); }  // No Random Police
float pace() { return ui::isOpen() && g_menuSpeed > 0 ? 0.f : g_speed; }   // Game Speed; 0: Freeze Time In Menu has the time now

void reset() {
    unfreezeAll();
    stopRiot();
    g_freeze = g_riot = g_flee = g_keepClear = false;
    g_traffic = g_peds = 4;  // the density natives are per frame: not calling them hands density back to the game
    suppressTraffic(false);  // Turn Everything Off, Reset and Unload
    if (g_noCops) { g_noCops = false; PED::SET_CREATE_RANDOM_COPS(TRUE); }
    g_gravity = 0;
    pull::hold();
    if (g_clockFrozen) { g_clockFrozen = false; clockBack(); }
    if (g_slowed || std::fabs(g_speed - 1.f) > 0.001f) { g_speed = 1.f; MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    weather::reset();
    restricted::off();
}

// 0.11.0: World holds Time & Weather (on the main menu before), and its own rows are grouped: Clear Area with its
// settings on one page, the population on another (their remembered values stay under "world").
int buildWorld(int timeM) {
    int id = ui::create("World", "world");
    const int clearM = ui::create("Clear Area", "world_clear");
    const int popM = ui::create("Traffic & Peds", "world_population");
    ui::get(clearM).rememberAs = "world";
    ui::get(popM).rememberAs = "world";
    ui::get(clearM)
        .action("Clear Area",
                "Removes nearby peds and vehicles, including ones you spawned. Keeps you, your guards, passengers "
                "and your vehicles. Set densities to None to keep it empty.",
                [] { clearNow(); })
        .list("Clear Radius", &g_clearR, names(kClearNames), "How far around you Clear Area and Keep Area Clear reach.")
        .list("Clear What", &g_clearWhat, names(kClearWhatNames),
              "Everything: peds and vehicles (with Experimental Options, fires and debris too). Peds: people only. "
              "Vehicles: vehicles and the people in them.")
        .toggle("Keep Area Clear", &g_keepClear,
                "Clears the area again every 1.5 s while you move (same radius and keeps as Clear Area), silently.")
        .noSave()  // it keeps deleting the people and cars around you: never on by itself at a start (Remember Options)
        .toggle("Spare Story Missions", &g_spareMission,
                "Leaves a story mission's own characters and vehicles alone, so Clear Area can't break the mission.")
        .exp();
    ui::get(popM)
        .list("Traffic Density", &g_traffic, names(kDensityNames),
              "How many new cars the game makes. Cars already there stay (use Clear Area). None also removes traffic "
              "within 100 m every second, never your own.")
        .exp()
        .list("Pedestrian Density", &g_peds, names(kCrowdNames),
              "How many people are on the street. Busy and Packed bring in extra people and a few cars once the menu is closed.")
        .exp()
        .toggle("Peds Flee From You", &g_flee, "Every ambient ped runs from you (held every frame).")
        .exp()
        .toggle("No Random Police", &g_noCops,
                "No ambient police are created (patrols). Police sent after a wanted level still come.",
                [] { PED::SET_CREATE_RANDOM_COPS(g_noCops ? FALSE : TRUE); })
        .exp();
    ui::get(id)
        .link("Time & Weather", timeM, "Slow motion, the time of day, every weather type of the game, rain, wind and snow.")
        .link("Clear Area", clearM, "Remove the peds and vehicles around you, how far and which, or keep the area clear.")
        .toggle("Freeze Traffic & Peds", &g_freeze,
                "Freezes every ped and vehicle within 80 m (rechecked every second). Off unfreezes them. Never your "
                "guards or passengers.",
                [] { if (!g_freeze) unfreezeAll(); })
        .noSave()  // Freeze Traffic and Riot Mode never start by themselves (Remember Options)
        .toggle("Riot Mode", &g_riot,
                "Arms the peds around you and sets them on each other (not your guards). Off: they calm down.",
                [] { if (!g_riot) stopRiot(); })
        .noSave()
        .toggle("Riot Includes You", &g_riotPlayer, "Rioters may target you too.")
        .link("Traffic & Peds", popM, "How many cars and people the game creates, peds fleeing from you, no random police.")
        .list("Gravity", &g_gravity, names(kGravity), "How fast people, cars and things fall.",
              [] { pull::g_bad = false; pull::hold(); })
        .action("Reveal Map",
                "Clears the fog from the whole pause map. Press twice: it's saved with your game and can't be "
                "undone.",
                [] { revealMap(); });
    restricted::addItems(id);
    return id;
}

// Lab: `area R [FLAGS]` runs only the game's CLEAR_AREA with those flags (default Kerosene's) and logs how many of
// the peds and vehicles within R it removed, to settle which flags do what in game.
void labArea(float r, uint32_t flags) {
    const Ped me = game::me();
    if (!game::exists(me)) return util::log("lab: area: no player");
    Area a = gather(r, 400, hopsFor(r));
    std::vector<Entity> all(a.peds.begin(), a.peds.end());
    all.insert(all.end(), a.vehs.begin(), a.vehs.end());
    util::log("lab: area %.0f: %s", r, census(all).c_str());
    MISC::CLEAR_AREA(game::coords(me), r, int(flags));
    int peds = 0, vehs = 0;
    for (const Ped& p : a.peds) peds += !game::exists(p);
    for (const Vehicle& v : a.vehs) vehs += !game::exists(v);
    util::log("lab: area %.0f flags 0x%08X: %d of %d peds, %d of %d vehicles gone", r, flags, peds, int(a.peds.size()), vehs,
              int(a.vehs.size()));
}

// ViceHook's unload handler: a reload or unload while the menu is open must not leave the game frozen.
void unloadNow() {
    MISC::SET_TIME_SCALE(1.0f);
    g_slowed = false;
    if (g_clockFrozen) { g_clockFrozen = false; clockBack(); }  // its row starts Off in the next copy
}

int buildTime() {
    int id = ui::create("Time & Weather", "time_weather");
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    ui::get(id)
        .list("Slow Motion Preset", &g_speedPreset, names(kSpeedNames), "Game speed presets.", [] { g_speed = kSpeeds[g_speedPreset]; })
        .noSave()  // the game speed and the clock always start as the game has them (Remember Options)
        .real("Game Speed", &g_speed, 0.1f, 2.0f, 0.05f, "%.2fx", "Slower or faster than normal. 2x needs about 40 fps, at 30 fps 1.5x is the most. Above 1x the game's own slow motion doesn't work.")
        .noSave()
        .list("Freeze Time In Menu", &g_menuSpeed, names(kMenuSpeedNames),
              "Game speed while the menu is open: Off leaves Game Speed alone, 0.01x is the slowest the game allows. "
              "Your Game Speed comes back when the menu closes.")
        .markNew("0.14.1")
        .integer("Time of Day", &g_hour, 0, 23, 1, "%02d:00", "Scrub the clock: the game follows as you scroll.",
                 [] { CLOCK::SET_CLOCK_TIME(g_hour, g_minute, 0, FALSE); })
        .noSave()
        .integer("Minute", &g_minute, 0, 55, 5, ":%02d", "Fine-tune the minute.", [] { CLOCK::SET_CLOCK_TIME(g_hour, g_minute, 0, FALSE); })
        .noSave()
        .action("Morning 07:00", "", [] { g_hour = 7; g_minute = 0; CLOCK::SET_CLOCK_TIME(7, 0, 0, FALSE); })
        .action("Noon 12:00", "", [] { g_hour = 12; g_minute = 0; CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE); })
        .action("Sunset 19:00", "", [] { g_hour = 19; g_minute = 0; CLOCK::SET_CLOCK_TIME(19, 0, 0, FALSE); })
        .action("Midnight 00:00", "", [] { g_hour = 0; g_minute = 0; CLOCK::SET_CLOCK_TIME(0, 0, 0, FALSE); })
        .toggle("Freeze Clock", &g_clockFrozen, "Stops time from passing.", [] { clockBack(); })
        .noSave();
    weather::addItems(id);
    weatherfix::addItems(id);  // 0.13.0: the game's own weather, unstuck on 1.0.2.1
    return id;
}

int buildMission() {
    int id = ui::create("Mission", "mission");
    ui::get(id)
        .action("Force Mission Fail (Wasted)",
                "Fails the active mission the game's way: you get wasted (God Mode turns off first) and get the "
                "retry / skip screen. Press twice.",
                [] {
                    double t = util::now();
                    if (t > g_failArmed) {
                        g_failArmed = t + 3.0;
                        return util::notify("Press Force Mission Fail again within 3 s to confirm");
                    }
                    g_failArmed = 0;
                    player::State before = player::state();
                    player::state().god = false;
                    player::applyOffs(before);
                    ENTITY::SET_ENTITY_HEALTH(game::me(), 0, Entity{}, FALSE, FALSE);
                }).exp()
        .action("Abort Mission Directly",
                "Not possible yet: no native to end a mission has been found. Force Mission Fail works instead.", {}).na()
        .action("Skip to Next Checkpoint", "Not possible yet: no checkpoint native in this build.", {}).na();
    return id;
}

void tick(double now) {
    static const bool s_back = util::onPluginUnload(&pull::unload);
    (void)s_back;
    Ped me = game::me();
    if (!me.valid()) return;
    pull::hold();
    // Every frame. SET_TIME_SCALE is held while slowed (as ViceMenu does) and set back to 1.0 once. While the menu is
    // open, Freeze Time In Menu takes over the game speed.
    const float scale = ui::isOpen() && g_menuSpeed > 0 ? kMenuSpeeds[g_menuSpeed] : g_speed;
    if (!nocat::ported_extra::fastClock(scale > 1.001f)) g_speed = 1.f;  // not in this game version
    if (std::fabs(scale - 1.f) > 0.001f) { MISC::SET_TIME_SCALE(scale); g_slowed = true; }
    else if (g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }

    const bool zombies = nocat::ported_zworld::on(), noCars = nocat::ported_zworld::empties(0, g_traffic), nobody = nocat::ported_zworld::empties(1, g_peds);
    if (noCars) {
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    }
    if (nobody) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
        PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    }
    if (g_traffic != 4 && !noCars) {
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
    }
    if (g_peds < 4 && !nobody) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);
        PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);
        PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);  // as gta6master holds it too
    }
    if (nocat::ported_zworld::settling()) {  // your own rows, where you use them, have spoken above
        if (g_traffic == 4) {
            VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(1.f);
            VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(1.f);
            VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(1.f);
            VEHICLE::SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME(1.f);
        }
        if (g_peds == 4) {
            PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(1.f);
            PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(1.f);
            PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(1.f);
        }
    }
    if (g_flee) PLAYER::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(me);
    static double s_nextCops = 0;  // a switch, not a per-frame native: held every 0.75 s in case a script turns it back
    if (g_noCops && now >= s_nextCops) { s_nextCops = now + 0.75; PED::SET_CREATE_RANDOM_COPS(FALSE); }
    if (g_keepClear && now >= g_nextKeepClear) {
        g_nextKeepClear = now + 1.5;
        clearArea(kClearR[g_clearR], g_clearWhat, std::max(2, hopsFor(kClearR[g_clearR]) / 2));  // lighter: it repeats
    }

    // Density None (#52; 0.11.1, from akarakalp's pull request #111): the multipliers above only hold for the frame they're
    // called in, and plugin scripts run on about a third of the game's frames (20 ticks a second at 60 fps), so the game
    // kept creating traffic and people on the others. None also switches off the game's random trains and boats, shrinks
    // the range ambient cars are made in, and every second removes the traffic or people that still appeared within 100 m
    // (never you, your cars, bodyguards, story-mission characters or anything Kerosene spawned). One sweep for both, and
    // none while Keep Area Clear does the same.
    suppressTraffic(g_traffic == 0 || noCars);
    static double s_nextSweep = 0;
    if ((g_traffic == 0 || g_peds == 0) && !zombies && !g_keepClear && now >= s_nextSweep) {
        s_nextSweep = now + 1.0;
        clearArea(100.f, g_traffic == 0 && g_peds == 0 ? 0 : g_traffic == 0 ? 2 : 1, 2, false, true);
    }

    weather::tick(now);
    weatherfix::tick(now);

    // Freeze traffic & peds: once a second, freeze whatever is new around you.
    if (g_freeze && now >= g_nextFreeze) {
        g_nextFreeze = now + 1.0;
        auto add = [](const Entity& e) {
            for (const Entity& f : g_frozen) if (f == e) return;
            ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
            g_frozen.push_back(e);
        };
        const Area a = gather(80.f, 96, 8);
        const Vehicle mine = game::vehicle();
        for (const Ped& p : a.peds)
            if (!yours(p, mine) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) add(p);
        for (const Vehicle& v : a.vehs) {
            bool carriesYours = false;
            for (int seat = -1; seat < 3 && !carriesYours; ++seat) {
                const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
                carriesYours = occ.valid() && game::exists(occ) && yours(occ, mine);
            }
            if (!carriesYours) add(v);
        }
        g_frozen.erase(std::remove_if(g_frozen.begin(), g_frozen.end(), [](const Entity& e) { return !game::exists(e); }), g_frozen.end());
    }
    // Riot: every 2 s, arm new peds, and whoever has nobody to fight goes for the nearest of another side.
    if (g_riot && now >= g_nextRiot) {
        g_nextRiot = now + 1.0;
        std::vector<Ped> crowd;
        const Vehicle mine = game::vehicle();
        for (const Ped& p : gather(60.f, 32, 6).peds)
            if (crowd.size() < 24 && !yours(p, mine)) crowd.push_back(p);
        for (size_t i = 0; i < crowd.size(); ++i) {
            Ped p = crowd[i];
            if (PED::IS_PED_DEAD_OR_DYING(p, TRUE)) continue;
            bool known = false;
            for (const Ped& r : g_rioters) known = known || r == p;
            if (!known) {
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
                nocat::feud::join(p, nocat::feud::kRiot, -1, true);  // four sides, each against all others
                g_rioters.push_back(p);
            }
        }
        nocat::feud::round(nocat::feud::kRiot, now, g_riotPlayer ? nocat::feud::kSometimesYou : nocat::feud::kLeaveYou);
        g_rioters.erase(std::remove_if(g_rioters.begin(), g_rioters.end(), [](const Ped& e) { return !game::exists(e); }), g_rioters.end());
    }
}

}  // namespace world

namespace world {  // nocat.menu: Unlock Everything asks before, so once is enough
void nocatReveal() { g_revealAsked = util::now(); revealMap(); }
}  // namespace world



namespace world { bool nocatKeepsClear() { return g_keepClear; } }  // ported_zworld.cpp: Keep Area Clear stays clear

namespace world { int nocatGravity() { return g_gravity; } }  // powershare.cpp
