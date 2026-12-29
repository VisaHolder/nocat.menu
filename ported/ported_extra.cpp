// Fast forward, wet roads without rain, the traffic plow, the real giant, and a photo light.
//   Game Speed above 1x   Flamingo (flamingo.luau), BlackPaw21, 9e2a3cf (MIT)
//   Wet Streets           gta6-golden-hour-director, nocturnalworship5-glitch, caa3bf9 (MIT); the two natives behind it: VISE, letilav0, cc9230f (MIT)
//   Traffic Plow          gta6-traffic-plow (traffic_plow_core.luau), 3150214587, 4f5a08b, levels 6 to 10 and the styles e06de44 (MIT)
//   Giant, Studio Light   FurryWardrobe (bones.inc, settings.inc, cam.inc), TNTBomber178, c67a636 (MIT)
// The licences are in licenses/ported/extra.txt. Lines in world.cpp, vehicles.cpp and bodyshape.cpp that go with this: the changes in src/.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people, 1 vehicles
namespace bodyshape { bool nocatSized(); }                // In src/: Body Size is in use on the one you play

namespace nocat::tankbike { bool is(const Vehicle& v); void keep(const Vehicle& v, double now); }
namespace nocat::powershare { bool theirs(const Entity& e); }

namespace nocat::ported_extra {
bool fastClock(bool on);      // world.cpp: the game may run faster than normal. False: not in this game version
void wetStreets(float level); // for other features: roads at least this wet, 0 to 1; below 0 lets go again. Call it once, from the menu's own fiber
bool plowing();               // vehicles.cpp: the plow is at work
bool threw(const Vehicle& v);  // vehicles.cpp: the plow just threw this one, so Tank Mode leaves it. What the plow leaves alone, Tank Mode pushes
bool giantOn();               // bodyshape.cpp: the size on the body is ours, not the character's own
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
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
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0, size = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD && peek(g + pe + 0x50, &size, 4) && size >= 0x0B06D000u ? g : uintptr_t(0);
    }();
    return b;
}
template <size_t N> bool same(uintptr_t rva, const uint8_t (&want)[N]) {
    uint8_t got[N] = {};
    return base() && peek(base() + rva, got, N) && !memcmp(got, want, N);
}
template <size_t N, size_t M> bool holds(const uint8_t (&code)[N], const uint8_t (&part)[M]) { return std::search(code, code + N, part, part + M) != code + N; }
bool cutscene() { constexpr uint64_t kPlaying = 0x5729033625EDA6F2ull; return game::nativeOk(kPlaying) && yes(vh::invoke<BOOL>(kPlaying)); }

ui::Item* row(const char* page, const char* label) {
    for (int m = 0, n = ui::menuCount(); m < n; ++m) {
        ui::Menu& p = ui::get(m);
        if (p.copies || p.title != page) continue;
        for (ui::Item& i : p.items) if (i.label == label || i.key == label) return &i;
    }
    return nullptr;
}

// ======== fast forward ========
// The game has seven speeds (scripts, the weapon wheel...) and runs at the lowest. All are 1, so asking for 2 does nothing. One of its own values makes it take
// the highest instead. "Is that value zero?" is asked at kAsk; the value is where that instruction points.
constexpr uintptr_t kAsk = 0x3E957CA, kPick = kAsk + 7 + 0x6CE20DF;
bool g_fast = false;
bool fastCode() {
    static const bool ok = [] {
        const uint8_t code[] = {0x83, 0x3D, 0xDF, 0x20, 0xCE, 0x06, 0x00};
        const bool good = same(kAsk, code);
        if (!good) util::log("extra: the game's speed code isn't where 1.0.2.1 has it: no game speed above 1x");
        return good;
    }();
    return ok;
}

// ======== wet streets ========
constexpr uint64_t kPuddles = 0x6A9F030D8D984D25ull, kPuddlesFree = 0x3A56D3FE817FF82Full;  // MISC::_SET_PUDDLE_LEVEL_OVERRIDE, _CLEAR_PUDDLE_LEVEL_OVERRIDE
int g_wet = 0;             // the row, percent
float g_wetAsked = -1.f;   // another feature's wish
float g_wetNow = -1.f;     // what the game was given
void wetTick(double now) {
    static double s_again = 0;
    const float want = std::max(g_wet > 0 ? float(g_wet) / 100.f : -1.f, g_wetAsked);
    if (want < 0.f && g_wetNow < 0.f) return;
    if (!game::nativeOk(kPuddles) || !game::nativeOk(kPuddlesFree)) {
        if (g_wet > 0) util::notify("Wet Streets isn't made for this game version");
        g_wet = 0;
        g_wetAsked = g_wetNow = -1.f;
        return;
    }
    if (want < 0.f) vh::invoke<void>(kPuddlesFree);  // the weather decides again
    else if (std::fabs(want - g_wetNow) > 0.001f || now >= s_again) { vh::invoke<void>(kPuddles, want); s_again = now + 1.0; }
    g_wetNow = want;
}
void wetOut() {
    if (g_wetNow >= 0.f) vh::invoke<void>(kPuddlesFree);
    g_wetNow = -1.f;
}

// ======== traffic plow ========
// A car on a course that is about to meet yours gets a velocity up and out of your lane, once. Your own car's mass, engine and grip stay as they are.
int g_plow = 0;       // 0 off, 1 to 10
int g_plowStyle = 0;  // classic, rocket, bowling, split, heavy, spring, random
constexpr float kForward[] = {5, 10, 17, 25, 36, 44, 53, 63, 74, 87}, kRebound[] = {0.8f, 1.35f, 1.98f, 2.15f, 2.5f, 2.7f, 2.9f, 3.1f, 3.3f, 3.5f},
                kSideways[] = {9, 22, 46, 68, 95, 110, 128, 148, 170, 195}, kUpward[] = {3, 9, 21, 30, 40, 46, 53, 60, 68, 76};
struct Push { float ahead = 0, side = 0, up = 0; };
// Seen along the car's own forward and right. Only a short, closing course counts, not a ring around the player.
bool impulse(int level, float speed, float along, float lateral, float height, float relF, float relR, float side, Push* out) {
    if (level < 1 || level > 10 || speed < 2.f || speed > 145.f) return false;
    if (along < 0.25f || std::fabs(height) > 1.75f || std::fabs(lateral) > 7.f) return false;
    const float closing = -relF;
    if (closing < -2.f || closing > 240.f) return false;
    const float reach = 5.25f + std::min(9.75f, std::max(0.f, closing) * 0.125f);
    if (along > reach || (closing < 0.f && along > 5.f)) return false;
    const float predicted = lateral + relR * std::clamp((along - 4.15f) / std::max(1.f, closing), 0.f, 0.15f);
    if (std::fabs(predicted) > 2.35f) return false;
    const float way = std::fabs(predicted) < 0.16f ? side : predicted > 0.f ? 1.f : -1.f;
    const float gain = std::clamp(0.95f + std::max(0.f, closing) * 0.005f, 0.95f, 1.05f);
    // a wall that weighs without end: v_target' = v_target + 2 * (v_player - v_target)
    // Hit in the middle it flies straight on; only a car caught at its side goes a little to that side.
    const float aside = std::min(1.f, std::fabs(predicted) / 2.f) * 0.14f;
    *out = {std::max(kForward[level - 1], closing * kRebound[level - 1]), way * kSideways[level - 1] * gain * aside, kUpward[level - 1] * gain};
    return true;
}
// The style shapes the push of the one car that is hit. Classic leaves it as it is.
Push styled(int style, Push p, float lateral, float side) {
    float gain = 1.f;
    if (style == 6) style = rand() % 6, gain = 0.90f + float(1 + rand() % 20) * 0.01f;
    if (style == 1) p = {p.ahead * 0.6f, p.side * 0.35f, p.up * 2.2f};
    else if (style == 2) p = {p.ahead * 1.65f, p.side * 0.15f, p.up * 0.48f};
    else if (style == 3) p = {p.ahead * 0.65f, (std::fabs(lateral) < 0.16f ? side : lateral > 0.f ? 1.f : -1.f) * p.ahead * 1.6f, p.up * 0.75f};  // this one is meant to go to the side
    else if (style == 4) p = {p.ahead * 1.22f, p.side * 0.55f, p.up * 0.28f};
    else if (style == 5) p = {p.ahead * 0.28f, p.side * 0.18f, p.up * 1.55f};
    return {p.ahead * gain, p.side * gain, std::min(80.f, p.up * gain)};
}
bool sane(const Vector3& v, float most) { return std::fabs(v.x) < most && std::fabs(v.y) < most && std::fabs(v.z) < most; }  // false for NaN too
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR, in the world
Ped driverOf(const Vehicle& v) { return VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1); }
int population(const Entity& e) { return int(ENTITY::GET_ENTITY_POPULATION_TYPE(e)); }
bool roadCar(const Vehicle& v, bool own) {
    if (!own && !yes(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(v))) return false;
    const uint64_t model = game::modelOf(v);  // whole: the SDK's own wrappers drop the high half
    if (own && tankbike::is(v)) return true;  // a bike of yours throws them too, it is only never thrown itself
    for (const uint64_t is : {0xDEDA33888CCE42E0ull, 0xD7CA5AE9D45F5198ull, 0x535078529427C5E3ull, 0x6241EB3F464A92E9ull, 0xA48BC4EA86630383ull, 0x3E120E8B03F73707ull})  // IS_THIS_MODEL_A_BIKE, BICYCLE, PLANE, HELI, BOAT, TRAIN
        if (yes(vh::invoke<BOOL>(is, model))) return false;
    return true;
}
// Why the plow threw nothing, for the lab: the reason that came nearest to a throw wins (1 the plow rested .. 4 the car itself was refused).
#define WHY(r, ...) ((void)0)
// The menu's own cars have a mission's population type (or 8), so that the game does not take them away.
bool made(const Entity& e) {
    return game::spawnedByKerosene(e);
}
// Whether this one may be thrown: never a mission's, your last car, a guard's, one in the air or hooked to something.
bool mayThrow(const Vehicle& t, const Ped& me, Ped* driver, bool* empty) {
    const int pop = population(t);
    if (powershare::theirs(t)) { WHY(4, "it is another player's"); return false; }  // their own game moves it
    const bool ours = made(t);
    if (!ours && (pop < 0 || pop >= 7)) { WHY(4, "it is a mission's or kept by the game (population type %d)", pop); return false; }
    if (t == PLAYER::GET_PLAYERS_LAST_VEHICLE()) { WHY(4, "it is the last car you drove"); return false; }
    if (yes(ENTITY::IS_ENTITY_ATTACHED(t))) { WHY(4, "it is hooked to something"); return false; }
    if (yes(ENTITY::IS_ENTITY_IN_AIR(t))) { WHY(4, "it is in the air"); return false; }
    if (!roadCar(t, false)) { WHY(4, "it is no car, or not on all its wheels"); return false; }
    const Ped p = driverOf(t);
    *driver = p;
    *empty = !p.valid();
    if (*empty) { if (pop == 0 && !ours) WHY(4, "it is empty and of no known kind (population type 0)"); return pop != 0 || ours; }
    if (p == me || !game::exists(p) || yes(PED::IS_PED_A_PLAYER(p)) || bodyguards::isBodyguard(p)) { WHY(4, "you, a player or a bodyguard drives it"); return false; }
    const int dp = population(p);
    if (ours && made(p)) return true;
    const bool street = dp >= 0 && dp < 7 && (ours || (pop >= 1 && pop <= 5) || (dp >= 1 && dp <= 5) || (pop == 6 && dp == 6));
    if (!street) WHY(4, "its driver is no one from the street (population types: car %d, driver %d)", pop, dp);
    return street;
}
struct Sample { bool on = false, gas = false, hit = false; Entity car, me, target; float fx = 0, fy = 0, speed = 0, lift = 0; Vector3 at; };
struct Shield { bool on = false; Entity target; float fx = 0, fy = 0, speed = 0; double until = 0; int left = 0; };  // the speed you may win back after a hit
struct Plow {
    Sample last;
    Shield guard;
    std::vector<std::pair<Entity, double>> cool;
    std::vector<Vehicle> list;
    double wake = 0, scanAt = 0, refreshAt = 0, typeUntil = 0;
    int clock = 0, cursor = 0, sampled = 0;
    bool timed = false, nearSeen = false, clearRoad = false;
    float side = 1;
    Entity ownType;
    int sent = 0, lifted = 0;  // for the lab
} g_p;
bool gasNow() {
    util::Pad p{};
    if (util::padFollow(&p) && (p.rightTrigger > 25 || p.leftTrigger > 25)) return p.rightTrigger > 25 && p.leftTrigger <= 25 && !(p.buttons & 0x0200);  // RB: handbrake
    return !ui::textInputActive() && ui::keyDown('W') && !ui::keyDown('S') && !ui::keyDown(VK_SPACE);
}
bool* bumperCars() { ui::Item* i = row("Driving Extras", "Bumper Cars"); return i ? i->b : nullptr; }
bool g_plowFits = true;    // not in a boat or an aircraft: there Tank Mode does its own push
bool g_plowRests = false;  // Bumper Cars was switched on after it: that one throws, not both
void plowTick(const Ped& me, double now, float step) {
    Plow& k = g_p;
    static double s_look = 0;
    if (g_plow > 0 && now >= s_look) {
        s_look = now + 0.5;
        const bool* b = bumperCars();
        const bool rests = b && *b;
        if (rests && !g_plowRests) util::notify("Traffic Plow waits until you switch Bumper Cars off");
        g_plowRests = rests;
    }
    if (g_plow <= 0 || g_plowRests || noclip::active() || freecam::active() || teleport::busy()) {
        k.last = Sample{}; k.guard = Shield{}; k.timed = false; k.wake = k.scanAt = 0;
        WHY(1, g_plow <= 0 ? "it is off" : g_plowRests ? "it waits for Bumper Cars" : "noclip, the freecam or a teleport is on");
        return;
    }
    const int level = std::min(g_plow, 10);
    const float cap = 150.f + float(std::max(0, level - 5)) * 18.f, sideCap = level <= 5 ? 110.f : cap * 0.72f;
    if (now + 0.00001 < k.wake && step <= 0.12f) return;
    Sample prior = k.last;
    Shield shield = k.guard;
    k.guard = Shield{};
    k.last = Sample{};  // every early return makes the sample before worthless
    if (yes(CAM::IS_SCREEN_FADED_OUT())) { k.wake = now + 0.2; k.timed = false; return; }
    const int clock = MISC::GET_GAME_TIMER(), elapsed = k.timed ? clock - k.clock : 1;
    k.clock = clock;
    k.timed = true;
    if (elapsed <= 0 || elapsed > 240 || step > 0.12f) { WHY(1, "the game was paused or too slow (%d ms, %.2f s)", elapsed, step); k.scanAt = 0; return; }  // paused, or a gap (240: 0.12 s at twice the speed)
    k.cool.erase(std::remove_if(k.cool.begin(), k.cool.end(), [now](const std::pair<Entity, double>& c) { return now >= c.second; }), k.cool.end());
    const Vehicle car = game::vehicle();
    if (!game::exists(car)) { k.wake = now + 0.2; k.timed = false; return; }
    if (!(driverOf(car) == me)) { WHY(1, "you are not at the controls"); k.wake = now + 0.15; k.timed = false; return; }
    const Vector3 v = velocity(car);
    Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
    if (!sane(v, 150.f) || !sane(f, 1.1f)) return;
    const float len = std::hypot(f.x, f.y);
    if (len < 0.7f) { WHY(1, "it stands on end"); return; }
    const float fx = f.x / len, fy = f.y / len, speed = v.x * fx + v.y * fy;
    if (speed > 145.f) return;
    bool sudden = prior.on && prior.car == car && prior.me == me && prior.speed - speed > 1.5f && speed >= -1.f && prior.gas;
    if (speed < 2.f && !shield.on && !sudden) { WHY(1, "only %.1f m/s", speed); k.wake = now + 0.09; k.timed = false; return; }
    const Vector3 at = game::coords(car);
    if (!sane(at, 100000.f)) return;
    if (yes(ENTITY::IS_ENTITY_IN_AIR(car))) { WHY(2, "yours is in the air"); k.wake = now + 0.05; return; }
    if (!(car == k.ownType) || now >= k.typeUntil) {
        g_plowFits = roadCar(car, true);
        if (!g_plowFits) { WHY(2, "yours is a boat or an aircraft"); k.wake = now + 0.18; k.timed = false; return; }
        k.ownType = car;
        k.typeUntil = now + 0.5;
    }
    tankbike::keep(car, now);
    const bool gas = gasNow();
    if (prior.on) {
        const float moved = game::dist(prior.at, at);
        if (!(prior.car == car) || !(prior.me == me) || prior.fx * fx + prior.fy * fy < 0.94f || moved > std::fabs(prior.speed) * 0.24f + 2.f) prior = Sample{};
    }
    k.last.on = true; k.last.car = car; k.last.me = me; k.last.fx = fx; k.last.fy = fy; k.last.speed = speed; k.last.at = at; k.last.gas = gas;
    if (prior.on && prior.hit && game::exists(prior.target) && velocity(prior.target).z > prior.lift * 0.35f) ++k.lifted;
    // What the hit took from your speed comes back, twice at most within 0.16 s, and only while you hold the gas and go straight.
    const auto finish = [&] {
        if (!prior.on || !gas || !prior.gas || std::fabs(v.z) >= 4.f || speed < -1.f) shield = Shield{};
        if (shield.on && now <= shield.until && shield.fx * fx + shield.fy * fy > 0.94f && std::fabs(v.x * fy - v.y * fx) < std::max(4.f, shield.speed * 0.35f) && game::exists(shield.target)) {
            const float loss = shield.speed - speed;
            if (loss > std::max(0.45f, shield.speed * 0.018f) && shield.left > 0) {
                const float back = loss * (level >= 3 ? 1.f : float(level) * 0.4f);
                ENTITY::SET_ENTITY_VELOCITY(car, game::vec(v.x + fx * back, v.y + fy * back, v.z));
                --shield.left;
            }
            if (shield.left > 0) k.guard = shield;
        }
        if (!k.guard.on && !k.last.hit) k.wake = k.scanAt;
    };
    if (!prior.on) shield = Shield{}, sudden = false;
    if (!gas) sudden = false;
    if ((speed < 2.f || now + 0.00001 < k.scanAt) && !sudden) return finish();
    const float approach = sudden ? prior.speed : speed;
    k.scanAt = now + std::clamp(1.7f / std::max(2.f, approach), 0.035f, 0.085f);
    if (!prior.on || sudden || now >= k.refreshAt) {
        if (!prior.on || sudden) k.clearRoad = false;
        k.sampled = 0;
        k.nearSeen = false;
        k.list = game::nearbyVehicles(40.f, 24);
        k.refreshAt = now + std::clamp(6.f / std::max(2.f, approach), 0.10f, 0.25f);
    }
    const int n = int(k.list.size());
    if (!n) { WHY(2, "no car is within 40 m"); k.refreshAt = k.scanAt; return finish(); }
    struct Best { bool on = false, empty = false; Vehicle car; Ped driver; float along = 0, lateral = 0, ox = 0, oy = 0, lift = 0, had = 0, on_ = 0; Push push; } best;
    float score = 1e9f;
    const int start = k.cursor % n, look = std::min(10, n);
    k.cursor = (start + look) % n;
    for (int j = 0, detail = 0; j < look; ++j) {
        const Vehicle t = k.list[size_t((start + j) % n)];
        if (t == car || std::any_of(k.cool.begin(), k.cool.end(), [&t](const std::pair<Entity, double>& c) { return c.first == t; }) || !game::exists(t)) continue;
        const Vector3 p = game::coords(t);
        if (!sane(p, 100000.f)) continue;
        const float dx = p.x - at.x, dy = p.y - at.y;
        if (dx * dx + dy * dy <= 22.f * 22.f) k.clearRoad = false, k.nearSeen = true;
        const float along = dx * fx + dy * fy, lateral = dx * fy - dy * fx, away = along + std::fabs(lateral) * 0.6f;
        if (away >= score || along < 0.25f || along > 15.f || std::fabs(lateral) > 7.f || std::fabs(p.z - at.z) > 1.75f) {
            if (away < score && dx * dx + dy * dy < 225.f) WHY(3, "the nearest is not in front: %.1f m ahead, %.1f m aside, %.1f m higher", along, lateral, p.z - at.z);
            continue;
        }
        const Vector3 u = velocity(t);
        if (!sane(u, 150.f) || std::fabs(u.z) > 6.f) continue;
        const float df = (u.x - v.x) * fx + (u.y - v.y) * fy, dr = (u.x - v.x) * fy - (u.y - v.y) * fx;
        // The hit may have happened between two looks: the speed from before it counts only right at the bumper, never for a car further off.
        const float impact = sudden && along <= 5.2f && std::fabs(lateral) <= 2.2f ? approach : speed;
        Push push;
        if (!impulse(level, impact, along, lateral, p.z - at.z, df + speed - impact, dr, k.side, &push)) { WHY(3, "not on a course to hit it: %.1f m ahead, %.1f m aside, closing at %.1f m/s", along, lateral, -df); continue; }
        if (detail >= 3) break;
        ++detail;
        Ped driver;
        bool empty = false;
        if (!mayThrow(t, me, &driver, &empty)) continue;
        score = away;
        best.on = true; best.empty = empty; best.car = t; best.driver = driver; best.along = along; best.lateral = lateral; best.push = push;
        best.had = u.x * fy - u.y * fx; best.on_ = u.x * fx + u.y * fy;
    }
    if (best.on) {
        const Push push = styled(g_plowStyle, best.push, best.lateral, k.side);
        const float outR = std::clamp(push.side > 0.f ? std::max(0.f, best.had) + push.side : std::min(0.f, best.had) + push.side, -sideCap, sideCap);
        const float room = std::sqrt(cap * cap - outR * outR), outF = std::clamp(best.on_ + push.ahead, -room, room);
        best.lift = push.up;
        best.ox = fx * outF + fy * outR;
        best.oy = fy * outF - fx * outR;
    }
    if (!best.on) {  // a longer rest only after the whole list was gone through with nobody near
        k.sampled += look;
        if (k.sampled >= n && !k.nearSeen) k.clearRoad = true;
        if (k.clearRoad) k.scanAt = now + std::min(0.095f, 3.f / std::max(1.f, approach));
        return finish();
    }
    if (!game::exists(best.car) || !(driverOf(best.car) == best.driver) || !(driverOf(car) == me)) return finish();
    if (best.empty) PHYSICS::ACTIVATE_PHYSICS(best.car);
    const float scale = std::min(1.f, cap / std::max(1.f, std::hypot(best.ox, best.oy)));
    ENTITY::SET_ENTITY_VELOCITY(best.car, game::vec(best.ox * scale, best.oy * scale, best.lift));
    k.last.hit = true; k.last.target = best.car; k.last.lift = best.lift;
    if (gas && (!prior.on || prior.gas)) {
        shield.on = true; shield.fx = fx; shield.fy = fy; shield.target = best.car; shield.until = now + 0.16; shield.left = 2;
        shield.speed = sudden && best.along <= 5.2f && std::fabs(best.lateral) <= 2.2f ? approach : speed;
    }
    if (!prior.on) prior = k.last;
    k.cool.emplace_back(best.car, now + 1.25);
    k.side = -k.side;
    ++k.sent;
    finish();
}
void plowPicked() {
    if (g_plow <= 0) return;
    bool* b = bumperCars();
    if (b && *b) { *b = false; util::notify("Bumper Cars is off: the plow does the throwing now"); }
    g_plowRests = false;
}

// ======== giant ========
// Every person has a part that holds their size. The game's own setter takes the skeleton, the animations, what is worn and carried, the collision shape and the
// seat in a car along. The game itself puts another size over it for a while (seats, some animations); a third routine takes that off again.
//   04E726B0 (the person's number)  that part: +10 flags (1: the other size counts), +30 size, +34 the other size
//   029688F0 (part, size)  the setter         02968D40 (part, seconds)  the other size off
constexpr uintptr_t kPartFn = 0x4E726B0, kSizeFn = 0x29688F0, kOtherOffFn = 0x2968D40;
constexpr float kMostGiant = 3.f;
float g_giant = 1.f;       // the row: times your own size, never below 1
bool g_giantCars = false, g_giantBroke = false;
struct Giant { bool on = false, checked = false; Ped ped; float own = 1.f, now = 1.f, tall = 0.f; double wrote = 0, cleared = 0, there = 0; } g_g;
struct Kept { uint64_t a, b; float own; uint32_t on; };  // outlives a reload of the menu, so that a size of ours is never taken for your own
Kept* kept() { static Kept* const k = static_cast<Kept*>(util::keptMemory(L"nocatgiant", sizeof(Kept))); return k; }
bool giantCode() {
    static const bool ok = [] {
        const uint8_t part[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x0F, 0xAF, 0x0D, 0x01};  // as skin.cpp has it
        uint8_t size[32] = {}, off[32] = {};
        // what each has to do, as the processor reads it: put the size at +30 of the part; look at bit 1 of its flags
        const uint8_t store[] = {0xC5, 0xFA, 0x11, 0x49, 0x30}, flags[] = {0x8B, 0x41, 0x10}, bit[] = {0xA8, 0x01};
        const auto jumps = [](uint8_t b) { return b == 0xE9 || b == 0xEB || b == 0xFF || b == 0xCC; };  // somebody else's hook
        const bool good = same(kPartFn, part) && peek(base() + kSizeFn, size, sizeof size) && peek(base() + kOtherOffFn, off, sizeof off) &&
                          holds(size, store) && !jumps(size[0]) && holds(off, flags) && holds(off, bit) && !jumps(off[0]);
        if (!good) util::log("extra: the game's size code isn't what 1.0.2.1 has: no Giant");
        return good;
    }();
    return ok;
}
uintptr_t partOf(const Ped& p) {  // 0: none (still loading)
    const uintptr_t ped = uintptr_t(metaped::pedObject(p));
    uint32_t id = 0;
    if (!ped || !peek(ped + 0x9C, &id, 4) || !id) return 0;
    uintptr_t part = 0;
    NC_TRY { part = reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + kPartFn)(id); } NC_EXCEPT(0) { g_giantBroke = true; return 0; }
    uint8_t all[0x50];
    return part && peek(part, all, sizeof all) ? part : 0;
}
bool sizeTo(uintptr_t part, float size) {
    NC_TRY { reinterpret_cast<void (*)(uintptr_t, float)>(base() + kSizeFn)(part, size); return true; } NC_EXCEPT(0) { g_giantBroke = true; return false; }
    return false;
}
bool otherOff(uintptr_t part) {
    NC_TRY { reinterpret_cast<void (*)(uintptr_t, float)>(base() + kOtherOffFn)(part, 0.f); return true; } NC_EXCEPT(0) { g_giantBroke = true; return false; }
    return false;
}
bool sizes(uintptr_t part, float* own, bool* other) {
    uint32_t flags = 0;
    if (!part || !peek(part + 0x30, own, 4) || !peek(part + 0x10, &flags, 4) || !std::isfinite(*own)) return false;
    *other = (flags & 1) != 0;
    return true;
}
void giantOut() {  // the person's own size back, at once
    if (!g_g.on) return;
    if (game::exists(g_g.ped)) if (const uintptr_t part = partOf(g_g.ped)) sizeTo(part, g_g.own);
    g_g = Giant{};
    if (Kept* k = kept()) k->on = 0;
}
void giantLeft() {  // a copy of the menu that went without tidying up: your own size back, once
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    Kept* k = kept();
    const Ped me = game::me();
    uint64_t h[2] = {};
    memcpy(h, &me, sizeof h);
    if (!k || !k->on || g_g.on) return;
    if (k->a == h[0] && k->b == h[1] && k->own > 0.5f && k->own < 1.6f && giantCode()) if (const uintptr_t part = partOf(me)) sizeTo(part, k->own);
    k->on = 0;
}
void giantStop(const char* why) {
    giantOut();
    g_giant = 1.f;
    util::notify("%s", why);
}
void giantTick(const Ped& me, double now, float dt) {
    Giant& g = g_g;
    if (g_giant <= 1.001f && !g.on) return;
    if (!giantCode()) return giantStop("Giant isn't made for this game version");
    if (g_giantBroke) return giantStop("Giant didn't work and is off until you restart the game");
    if (g.on && !(g.ped == me)) giantOut();  // you play the other one now
    if (g_giant > 1.001f && bodyshape::nocatSized()) { g_giant = 1.f; util::notify("Giant is off: set Body Size in Body Shape back to normal first"); }
    const bool drives = game::vehicle().valid(), dead = yes(PED::IS_PED_DEAD_OR_DYING(me, TRUE));
    const bool scene = cutscene() || yes(CAM::IS_SCREEN_FADED_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    const float want = scene || dead || (drives && !g_giantCars) ? 1.f : std::clamp(g_giant, 1.f, kMostGiant);
    if (yes(PED::IS_PED_RAGDOLL(me))) return;  // limp: as soon as they stand again
    const uintptr_t part = partOf(me);
    float is = 1.f;
    bool other = false;
    if (!sizes(part, &is, &other)) return;
    if (!g.on) {
        if (want <= 1.f) return;
        const Kept* k = kept();
        uint64_t h[2] = {};
        memcpy(h, &me, sizeof h);
        const float own = k && k->on && k->a == h[0] && k->b == h[1] ? k->own : is;
        if (!(own > 0.5f && own < 1.6f)) return giantStop("Giant doesn't work on this character");
        g = Giant{};
        g.on = true;
        g.ped = me;
        g.own = own;
        g.tall = other ? 0.f : PED::_GET_PED_HEIGHT(me) * own / std::max(0.1f, is);
        if (Kept* s = kept()) { s->a = h[0]; s->b = h[1]; s->own = own; s->on = 1; }
        util::log("extra: giant: own size %.3f, %.2f m", own, g.tall);
    }
    g.now += (want - g.now) * std::min(1.f, dt / 0.15f);  // not in one jump
    if (std::fabs(g.now - want) < 0.01f) g.now = want;
    const float size = g.own * g.now;
    if (std::fabs(is - size) > 0.001f) {
        g.there = 0;
        if (now - g.wrote < 0.08) return;  // each one builds the collision shape again
        g.wrote = now;
        if (!sizeTo(part, size)) return;
    } else if (g.there == 0) g.there = now;
    if (want > 1.f && other && now - g.cleared >= 0.2) { g.cleared = now; otherOff(part); }
    if (!g.checked && want > 1.05f && g.now == want && g.there > 0 && now - g.there > 0.5 && !other && g.tall > 0.3f) {  // does the game's own height for you follow?
        g.checked = true;
        const float tall = PED::_GET_PED_HEIGHT(me), got = tall / g.tall - 1.f;
        util::log("extra: giant: %.2fx, %.2f m, was %.2f m", want, tall, g.tall);
        if (!std::isfinite(got) || std::fabs(got - (want - 1.f)) > 0.35f * (want - 1.f)) return giantStop("Giant doesn't work here");
    }
    if (g_giant <= 1.001f && g.now == 1.f && std::fabs(is - g.own) <= 0.001f) giantOut();
}

// ======== studio light ========
constexpr uint64_t kLight = 0xF206D80B2D261FB3ull;  // DRAW_LIGHT_WITH_RANGE
struct Lamp { const char* name; int r, g, b; float range, strength; };
constexpr Lamp kLamps[] = {{"Off", 0, 0, 0, 0, 0}, {"Warm", 255, 232, 200, 12.f, 3.5f}, {"Cool White", 225, 240, 255, 12.f, 3.8f}, {"Golden", 255, 185, 110, 14.f, 4.2f}, {"Pink", 255, 70, 180, 12.f, 4.5f}, {"Cyan", 60, 230, 255, 12.f, 4.5f}};
int g_lamp = 0, g_lampDrawn = 0;
float g_lampBy = 1.f;
void lampTick(const Ped& me) {
    Vector3 cam;
    if (g_lamp <= 0 || g_lamp >= int(std::size(kLamps)) || !freecam::position(&cam) || !game::nativeOk(kLight)) return;
    const Lamp& l = kLamps[g_lamp];
    const Vector3 p = game::coords(me);
    const float dx = cam.x - p.x, dy = cam.y - p.y, d = std::hypot(dx, dy);
    if (d < 0.05f) return;  // the freecam's fallback flies you along: there is nobody to light
    GRAPHICS::DRAW_LIGHT_WITH_RANGE(game::vec(p.x + dx / d * 1.8f, p.y + dy / d * 1.8f, p.z + 1.1f), l.r, l.g, l.b, l.range, l.strength * g_lampBy);  // between you and the camera
    ++g_lampDrawn;
}

int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (!ui::get(i).copies && ui::get(i).title == title) return i; return -1; }
template <class F> void on(const char* page, const char* after, F&& rows) {  // after: the row they go under, if it's there
    const int m = pageOf(page);
    if (m < 0) return util::log("extra: no page %s", page);
    ui::Menu& p = ui::get(m);
    const size_t had = p.items.size();
    rows(p);
    for (size_t i = 0; after && i < had; ++i)
        if (p.items[i].label == after || p.items[i].key == after) { std::rotate(p.items.begin() + long(i) + 1, p.items.begin() + long(had), p.items.end()); break; }
}
void speedOut() { if (g_fast) { fastClock(false); MISC::SET_TIME_SCALE(1.0f); } }
void letGo() {  // the plugin goes: the game mustn't be left fast, wet or big
    speedOut();
    wetOut();
    giantOut();
}
}  // namespace

bool fastClock(bool on) {
    if (on == g_fast) return true;
    if (!fastCode()) {
        if (on) util::notify("Game Speed above 1x isn't made for this game version");
        return !on;
    }
    const int32_t v = on ? 1 : 0;
    if (!poke(base() + kPick, &v, 4)) return !on;
    g_fast = on;
    return true;
}
void wetStreets(float level) { g_wetAsked = level < 0.f ? -1.f : std::min(level, 1.f); }
bool plowing() { return g_plow > 0 && !g_plowRests && g_plowFits; }
bool threw(const Vehicle& v) {
    if (!plowing()) return false;
    const double now = util::now();
    return std::any_of(g_p.cool.begin(), g_p.cool.end(), [&](const std::pair<Entity, double>& c) { return c.first == v && now < c.second; });
}
bool giantOn() { return g_g.on; }

void install() {
    util::onPluginUnload(&letGo);
    on("Time & Weather", "Rain", [](ui::Menu& m) {
        m.integer("Wet Streets", &g_wet, 0, 100, 5, "%d%%", "Shiny wet roads under a clear sky, without rain. 0% leaves it to the weather. Looks best at night.");
    });
    on("Driving Extras", "Bumper Cars", [](ui::Menu& m) {
        m.list("Traffic Plow", &g_plow, {"Off", "1 Gentle", "2 Light", "3 Strong", "4 Heavy", "5 Wild", "6 Bulldozer", "7 Brutal", "8 Insane", "9 Extreme", "10 Mayhem"},
               "Cars in your way fly up and out of your lane when you drive into them, parked ones too. Keep the gas held and you hardly slow down.", [] { plowPicked(); }).noSave()
            .list("Plow Style", &g_plowStyle, {"Classic", "Rocket", "Bowling", "Split", "Heavy", "Spring", "Random"}, "Where Traffic Plow sends them: high up, straight ahead, to both sides, low, a small hop, or a new way each time.");
    });
    on("Player Extras", "Heavy Body", [](ui::Menu& m) {
        m.real("Giant", &g_giant, 1.f, kMostGiant, 0.1f, "%.1fx", "Makes you really bigger, with everything you wear and carry. 1.0x is your own size. Doors and low roofs can stop you.").noSave()
            .toggle("Giant in Vehicles", &g_giantCars, "Off: you're your own size in a vehicle, so you fit in the seat. In cutscenes you always are.").noSave();
    });
    on("Creator & Freecam", "Freecam FOV", [](ui::Menu& m) {
        std::vector<std::string> names;
        for (const Lamp& l : kLamps) names.push_back(l.name);
        m.list("Studio Light", &g_lamp, names, "A light on your character for photos. It stands between you and the freecam and goes round with the camera.")
            .real("Studio Light Brightness", &g_lampBy, 0.2f, 20.f, 0.2f, "%.1fx", "How bright the Studio Light is.");
    });
    util::log("extra: installed");
}

void tick(double now) {
    static double s_last = 0;
    const float step = s_last > 0 ? float(now - s_last) : 1.f;
    s_last = now;
    const bool idle = g_wet <= 0 && g_wetAsked < 0.f && g_wetNow < 0.f && g_plow <= 0 && g_giant <= 1.001f && !g_g.on && g_lamp <= 0;
    static bool s_first = true;
    if (idle && !s_first) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;  // no natives before you are in the world
    if (s_first) s_first = false, giantLeft();
    wetTick(now);
    plowTick(me, now, step);
    giantTick(me, now, std::clamp(step, 0.001f, 0.1f));
    lampTick(me);
}

void off() {
    g_wet = g_plow = g_lamp = 0;
    g_wetAsked = -1.f;
    g_giant = 1.f;
    g_giantCars = false;
    g_p = Plow{};
    speedOut();
    wetOut();
    if (g_g.on && !(game::exists(g_g.ped) && yes(PED::IS_PED_RAGDOLL(g_g.ped)))) giantOut();  // limp: the tick does it as soon as they stand
}

}  // namespace nocat::ported_extra
