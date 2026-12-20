// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Vehicle > Driving Extras, Car Show & Weapons; Player > Getting Around; World > Crowd & Battles, Time & Screen.
// What a switch here changes in the game is remembered with the thing it was changed on and put back once: when the switch goes
// off, when you change car, or by off(). Arguments marked GUESS follow GTA V / RDR2 and want a look in game.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nocat::ported { void waterTick(const Ped& p, bool on); }
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::neon { bool colour(const Vehicle& v, int r, int g, int b); void restore(const Vehicle& v); bool state(const Vehicle& v, std::string* what); }  // neon.cpp
namespace nocat::extrasm {
int buildDrivingMenu();
int buildShowMenu();
int buildMoveMenu();
int buildCrowdMenu();
int buildTimeMenu();
void tick(double now);
void off();
bool check(const char* label, std::string* what);

namespace {
using game::vec;
constexpr float kPi = 3.14159265f, kTurn = 6.28318531f;
constexpr uint64_t kPaintFit = 0xF8D9720AB9633C40ull, kPaintOff = 0xBAF45734DD937C4Eull, kSize = 0x2FAB58182347222Aull,
                   kNode = 0x34DBCCABDC3002B3ull, kTrain = 0x3E120E8B03F73707ull, kDayGet = 0x9AFE13AD1B3472EDull,
                   kDaySet = 0xB7253097FB1124C7ull, kLight = 0xF206D80B2D261FB3ull, kSpin = 0x6C024422F1CAC1EAull,
                   kBurn = 0x59D3075D3CDA5945ull, kBeams = 0x9408EC238C9C66B2ull, kCabin = 0x0A0EB658A09199B2ull,
                   kAnchor = 0xFA46D9A65154FBB0ull, kEngine = 0x3465D18749B305EBull, kChute = 0x68117E542D0E3AC3ull,
                   kBlipOf = 0x4292902F92D3BE57ull, kImpact = 0x30BEE7EB3EAC1A43ull, kDropAmmo = 0x14344DEBE47C3F21ull,
                   kKnockOff = 0xE4B883B7859ACA96ull, kWater = 0x5D9D3FC0230C96F5ull;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool need(uint64_t native, const char* what) {
    if (game::nativeOk(native)) return true;
    util::notify("%s isn't available in this game build", what);
    return false;
}
std::function<void()> needs(uint64_t native, bool* b, const char* what) {  // a switch the build can't do goes straight back off
    return [native, b, what] { if (*b && !need(native, what)) *b = false; };
}
void refuse(const char* text) {  // a refusal, at most once every two seconds
    static double s_next = 0;
    if (util::now() < s_next) return;
    s_next = util::now() + 2.0;
    util::toast("%s", text);
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand()) / float(RAND_MAX); }
float flat(float x, float y) { return std::sqrt(x * x + y * y); }
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR, in the world
bool alive(const Ped& p) { return game::exists(p) && !yes(ENTITY::IS_ENTITY_DEAD(p)); }
bool otherMode() { return noclip::active() || freecam::active() || spooner::active() || teleport::busy(); }  // something else moves you
bool waterAt(const Vector3& at, float* z) {  // the surface there, waves left out
    if (!game::nativeOk(kWater)) return false;
    alignas(16) float h[4] = {};
    if (!yes(WATER::GET_WATER_HEIGHT_NO_WAVES(vec(at.x, at.y, at.z + 3.f), reinterpret_cast<Any>(h))) || !std::isfinite(h[0])) return false;
    *z = h[0];
    return true;
}

struct Hit { Vector3 at, normal; Entity e; };
bool cast(const Vector3& from, const Vector3& to, const Entity& ignore, Hit* out) {  // as extras_player.cpp
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, ignore, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t state = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);  // GET_SHAPE_TEST_RESULT
    if (state != 2 || !(hit[0] & 0xFF)) return false;
    std::memcpy(&out->at, end, sizeof(Vector3));
    std::memcpy(&out->normal, normal, sizeof(Vector3));
    out->e.a = ent[0];
    out->e.b = ent[1];
    return std::isfinite(out->at.x) && std::isfinite(out->at.y) && std::isfinite(out->at.z);
}
// Where the middle of the screen points, from beside you on, through you and your own car.
bool lookHit(float range, Hit* out, Vector3* dir = nullptr) {
    const Ped me = game::me();
    const Vehicle mine = game::vehicle();
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), c = game::coords(me);
    if (dir) *dir = d;
    float t = std::max(0.f, (c.x - cam.x) * d.x + (c.y - cam.y) * d.y + (c.z - cam.z) * d.z);
    const float end = t + range;
    for (int i = 0; i < 6 && t < end; ++i) {
        if (!cast(vec(cam.x + d.x * t, cam.y + d.y * t, cam.z + d.z * t), vec(cam.x + d.x * end, cam.y + d.y * end, cam.z + d.z * end),
                  mine.valid() ? mine : me, out)) return false;
        if (out->e != me && !(mine.valid() && out->e == mine)) return true;
        t = game::dist(cam, out->at) + 0.3f;
    }
    return false;
}

// ---- the size of a model: half its width and length, and how far its origin is from its bottom and its top ----
struct Dims { float wide = 1.f, along = 2.4f, down = 0.7f, up = 0.9f; bool known = false; };
Dims dims(uint64_t key) {
    static std::vector<std::pair<uint64_t, Dims>> s_known;
    for (const auto& k : s_known) if (k.first == key) return k.second;
    Dims d;
    alignas(16) float lo[8] = {}, hi[8] = {};
    if (key && game::nativeOk(kSize)) vh::invoke<void>(kSize, key, reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));
    const float w = hi[0] - lo[0], l = hi[1] - lo[1], h = hi[2] - lo[2];
    if (std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.2f && w < 40.f && l > 0.2f && l < 60.f && h > 0.05f && h < 30.f)
        d = {std::max(std::fabs(lo[0]), std::fabs(hi[0])), std::max(std::fabs(lo[1]), std::fabs(hi[1])), -lo[2], hi[2], true};
    if (s_known.size() < 128) s_known.push_back({key, d});
    return d;
}

// ---- who is never touched: you, Jason, Lucia, your bodyguards ----
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;  // joaat("player_jason"), joaat("player_lucia")
struct Leads { Ped me, body, p[2]; };
Leads leads() {
    Leads l;
    l.me = game::me();
    l.body = game::basePed();
    for (int i = 0; i < 2; ++i)
        if (const Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(i ? kLucia : kJason); pc.valid()) l.p[i] = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
    return l;
}
bool ours(const Ped& p, const Leads& l) {
    if (p == l.me || p == l.body || p == l.p[0] || p == l.p[1] || yes(PED::IS_PED_A_PLAYER(p)) || bodyguards::isBodyguard(p)) return true;
    const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
    if (!pc.valid()) return false;
    const uint32_t who = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc));
    return who == kJason || who == kLucia;
}
// Story people and cars: what a mission made (world.cpp's finding: population type 7), unless this menu made it.
bool storys(const Entity& e) { return !game::spawnedByKerosene(e) && uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(e)) == 7u; }
bool attacker(const Entity& e);  // one of Survival's
// People near you, nearest first: never ours(), an attacker or a story mission's. onFoot: not in a vehicle.
std::vector<Ped> people(float radius, size_t most, bool onFoot) {
    static Entity all[1024];
    std::vector<std::pair<float, Ped>> found;
    const Leads l = leads();
    if (!game::exists(l.me)) return {};
    const Vector3 at = game::coords(l.me);
    const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        if (!game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), at);
        if (d <= radius) found.push_back({d, all[i]});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const Vehicle mine = game::vehicle();
    std::vector<Ped> out;
    for (const auto& q : found) {
        const Ped& p = q.second;
        if (out.size() >= most) break;
        if (!yes(PED::IS_PED_HUMAN(p)) || ours(p, l) || attacker(p) || engine::ped::isKilled(toHandle(p)) || storys(p)) continue;
        const bool rides = yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE));
        if (rides && (onFoot || (mine.valid() && PED::GET_VEHICLE_PED_IS_USING(p, FALSE) == mine))) continue;
        out.push_back(p);
    }
    return out;
}
// Cars near a spot, nearest first; never yours or a train.
std::vector<Vehicle> cars(const Vector3& at, float radius, size_t most) {
    static Entity all[1024];
    std::vector<std::pair<float, Vehicle>> found;
    const Vehicle mine = game::vehicle();
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        if (all[i] == mine || !game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), at);
        if (d <= radius) found.push_back({d, all[i]});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Vehicle> out;
    for (const auto& q : found) {
        if (out.size() >= most) break;
        const uint64_t key = game::modelOf(q.second);
        if (key && game::nativeOk(kTrain) && (vh::invoke<uint64_t>(kTrain, key) & 0xFF)) continue;
        out.push_back(q.second);
    }
    return out;
}
// Jason, Lucia or a bodyguard within r of a spot (you don't count): no blast of ours goes off there. Looked up once a second.
bool friendNear(const Vector3& at, float r) {
    static std::vector<Ped> s_friends;
    static double s_next = 0;
    static Entity all[1024];
    const double now = util::now();
    if (now >= s_next) {
        s_next = now + 1.0;
        s_friends.clear();
        const Leads l = leads();
        for (const Ped& p : {l.body, l.p[0], l.p[1]}) if (game::exists(p) && p != l.me) s_friends.push_back(p);
        const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
        for (int i = 0; i < n; ++i) if (bodyguards::isBodyguard(all[i])) s_friends.push_back(all[i]);
    }
    for (const Ped& p : s_friends) if (game::exists(p) && game::dist(game::coords(p), at) < r) return true;
    return false;
}

// ---- no damage while the Grapple or a Skydive has you ----
enum { kGrapple = 1, kSky = 2 };
int g_shield = 0;
void shield(const Ped& p, int who) {
    g_shield |= who;
    ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
}
void unshield(const Ped& p, int who) {
    if (!(g_shield & who)) return;
    g_shield &= ~who;
    if (g_shield || player::state().god || noclip::active() || !game::exists(p)) return;  // God Mode and Noclip keep their own
    ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, TRUE);
}

// ==== Driving Extras ====
struct Pedals { float gas = 0, brake = 0; bool hand = false, horn = false; };
Pedals pedals() {
    static const uint32_t kHorn = util::joaat("input_veh_horn");  // GUESS: GTA V / RDR2's name; E and L3 are read too
    Pedals p;
    if (ui::textInputActive() || ui::capturingKey()) return p;
    p.gas = ui::keyDown('W') ? 1.f : 0.f;
    p.brake = ui::keyDown('S') ? 1.f : 0.f;
    p.hand = ui::keyDown(VK_SPACE);
    p.horn = ui::keyDown('E') || PAD::GET_CONTROL_NORMAL(0, kHorn) > 0.5f;
    util::Pad pad;
    if (util::padState(&pad)) {
        p.gas = std::max(p.gas, float(pad.rightTrigger) / 255.f);
        p.brake = std::max(p.brake, float(pad.leftTrigger) / 255.f);
        if (!ui::isOpen()) {
            p.hand = p.hand || (pad.buttons & 0x0200);  // RB
            p.horn = p.horn || (pad.buttons & 0x0040);  // L3
        }
    }
    return p;
}

// A car that slides keeps going the way it was going while its nose turns: each frame only part of the turn its tyres made is let
// through. Nothing is set on the car, so there's nothing to put back.
struct Slide { Vehicle v; float dir = 0, speed = 0; bool on = false; double seen = 0; };
void slide(Slide& s, float keep, float gas, double now) {
    const Vector3 v = velocity(s.v);
    const float speed = flat(v.x, v.y);
    if (speed < 3.f || yes(ENTITY::IS_ENTITY_IN_AIR(s.v)) || yes(ENTITY::IS_ENTITY_IN_WATER(s.v))) { s.on = false; return; }
    const float dir = std::atan2(v.y, v.x), turned = std::remainder(dir - s.dir, kTurn);
    const bool fresh = !s.on || now - s.seen > 0.3 || std::fabs(turned) > 1.2f;  // just began, a pause, or it hit something
    s.seen = now;
    s.on = true;
    if (fresh) { s.dir = dir; s.speed = speed; return; }
    s.dir = std::remainder(s.dir + turned * (1.f - keep), kTurn);
    float go = speed;
    if (gas > 0.1f && s.speed > speed && s.speed - speed < 3.f) go += (s.speed - speed) * 0.6f * gas;  // on the gas, scrubbing costs less speed
    s.speed = go;
    ENTITY::SET_ENTITY_VELOCITY(s.v, vec(std::cos(s.dir) * go, std::sin(s.dir) * go, v.z));
}
bool g_drift = false, g_ice = false;
int g_driftMuch = 6;
Slide g_mySlide;
std::vector<Slide> g_icy;
double g_iceNext = 0;
void iceTick(double now) {
    if (!g_ice) { g_icy.clear(); return; }
    if (now >= g_iceNext) {
        g_iceNext = now + 0.5;
        std::vector<Slide> next;
        for (const Vehicle& v : cars(game::coords(game::me()), 70.f, 24)) {
            Slide s;
            s.v = v;
            for (const Slide& o : g_icy) if (o.v == v) s = o;
            next.push_back(s);
        }
        g_icy.swap(next);
    }
    for (Slide& s : g_icy) if (game::exists(s.v)) slide(s, 0.93f, 0.f, now);
}

bool g_boost = false, g_cruise = false, g_limit = false, g_autoFlip = false;
float g_boostPower = 25.f, g_limitKmh = 80.f, g_cruiseAt = 0;
double g_roofSince = 0;
void flipUp(const Vehicle& v) {
    const Vector3 r = ENTITY::GET_ENTITY_ROTATION(v, 2), at = game::coords(v);
    game::teleport(v, vec(at.x, at.y, at.z + 0.8f));
    ENTITY::SET_ENTITY_ROTATION(v, vec(0, 0, r.z), 2, TRUE);
}
void cruiseChanged() {
    if (!g_cruise) return;
    g_cruiseAt = game::driverSeat() ? ENTITY::GET_ENTITY_SPEED(game::vehicle()) : 0.f;
    if (g_cruiseAt >= 3.f) return util::notify("Cruise Control: %.0f km/h. Brake to end it", g_cruiseAt * 3.6f);
    g_cruise = false;
    util::notify("Cruise Control: drive at the speed you want first");
}

// Stunts: the whole move is guided, take-off to landing. The car flies a clean arc, and how far round it is comes from how much of
// that arc is left to the ground below, so it's always back on its wheels when it gets there, on a hill or off a bridge too.
enum Trick { kRoll, kBack, kFront };
struct Stunt { Vehicle v; Trick kind = kRoll; int spins = 1; Vector3 rot, go; double from = 0; float up = 0, share = 0, angle = 0; } g_stunt;
int g_spins = 1;
constexpr float kStuntFall = 9.81f, kStuntLongest = 8.f;
float unitsPerRadian() { return game::rotIsDegrees() ? 57.2957795f : 1.f; }
void stunt(Trick kind) {
    const Vehicle v = game::vehicle();
    if (!game::driverSeat() || otherMode()) return util::notify("Drive something first");
    if (g_stunt.v.valid() || yes(ENTITY::IS_ENTITY_IN_AIR(v)) || yes(ENTITY::IS_ENTITY_IN_WATER(v))) return;
    const int spins = std::clamp(g_spins, 1, 3);
    g_stunt = Stunt{};
    g_stunt.v = v;
    g_stunt.kind = kind;
    g_stunt.spins = spins;
    g_stunt.rot = ENTITY::GET_ENTITY_ROTATION(v, 2);
    g_stunt.go = velocity(v);
    g_stunt.from = util::now();
    // High enough that nothing touches the road on the way round: a flip swings the whole length of the car, a roll only its width.
    g_stunt.up = (kind == kRoll ? 6.2f : 8.8f) * (0.65f + 0.35f * float(spins));
}
void stuntEnd() {
    if (game::exists(g_stunt.v)) ENTITY::SET_ENTITY_ANGULAR_VELOCITY(g_stunt.v, vec(0, 0, 0));
    g_stunt = Stunt{};
}
void stuntTick(double now) {
    Stunt& t = g_stunt;
    const float s = float(now - t.from);
    if (!game::exists(t.v) || !game::driverSeat() || s > kStuntLongest) return stuntEnd();
    const Vector3 at = game::coords(t.v);
    const float vz = t.up - kStuntFall * s;
    Hit floor;
    const float high = cast(at, vec(at.x, at.y, at.z - 120.f), t.v, &floor) ? std::max(0.f, at.z - floor.at.z - 0.6f) : 120.f;
    const float left = std::max(0.f, (vz + std::sqrt(vz * vz + 2.f * kStuntFall * high)) / kStuntFall);  // seconds to the ground
    const bool landed = s > 0.3f && vz < 0.f && left < 0.04f;
    t.share = landed ? 1.f : std::max(t.share, std::clamp((s - 0.06f) / std::max(0.2f, s - 0.06f + left - 0.10f), 0.f, 1.f));  // round a moment before the wheels touch
    const float ease = t.share * t.share * (3.f - 2.f * t.share), part = 0.35f * t.share + 0.65f * ease;  // in and out gently, steady in between
    const float angle = part * kTurn * float(t.spins), unit = unitsPerRadian();
    Vector3 r = t.rot;
    if (t.kind == kRoll) r.y += angle * unit;
    else r.x += (t.kind == kBack ? angle : -angle) * unit;
    if (t.share > 0.75f) {  // down along the slope it lands on
        const float yaw = t.rot.z / unit, fx = -std::sin(yaw), fy = std::cos(yaw);
        Hit a, b;
        if (cast(vec(at.x + fx * 1.5f, at.y + fy * 1.5f, at.z), vec(at.x + fx * 1.5f, at.y + fy * 1.5f, at.z - 30.f), t.v, &a) &&
            cast(vec(at.x - fx * 1.5f, at.y - fy * 1.5f, at.z), vec(at.x - fx * 1.5f, at.y - fy * 1.5f, at.z - 30.f), t.v, &b))
            r.x += (std::clamp(std::atan2(a.at.z - b.at.z, 3.f), -0.5f, 0.5f) * unit - t.rot.x) * (t.share - 0.75f) * 4.f;
    }
    ENTITY::SET_ENTITY_ROTATION(t.v, r, 2, TRUE);
    ENTITY::SET_ENTITY_VELOCITY(t.v, vec(t.go.x, t.go.y, std::max(vz, -25.f)));
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(t.v, vec(0, 0, 0));  // only the path above turns it
    t.angle = angle;
    if (landed) stuntEnd();
}

void driveTick(double now, float dt, const Vehicle& car) {
    if (!car.valid() || !game::driverSeat() || otherMode()) {
        g_mySlide = Slide{};
        g_roofSince = 0;
        if (g_cruise) { g_cruise = false; util::notify("Cruise Control off"); }
        return;
    }
    if (g_autoFlip) {
        const bool over = ENTITY::GET_ENTITY_UPRIGHT_VALUE(car) < 0.35f && ENTITY::GET_ENTITY_SPEED(car) < 3.f && !g_stunt.v.valid();
        if (!over) g_roofSince = 0;
        else if (g_roofSince == 0) g_roofSince = now;
        else if (now - g_roofSince > 1.0) { flipUp(car); g_roofSince = 0; }
    }
    if (!(g_drift || g_boost || g_cruise || g_limit) || vautodrive::active()) { g_mySlide.on = false; return; }
    const Pedals in = pedals();
    if (g_drift) {
        if (!(g_mySlide.v == car)) { g_mySlide = Slide{}; g_mySlide.v = car; }
        slide(g_mySlide, in.hand ? 0.96f : 0.5f + 0.045f * float(std::clamp(g_driftMuch, 1, 10)), in.gas, now);
    }
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(car));
    const float speed = ENTITY::GET_ENTITY_SPEED(car);
    float push = g_boost && in.horn && speed < 120.f ? g_boostPower * dt : 0.f;
    if (g_cruise) {
        if (in.brake > 0.1f || in.hand) { g_cruise = false; util::notify("Cruise Control off"); }
        else if (in.gas > 0.1f || push > 0.f) g_cruiseAt = std::max(g_cruiseAt, speed);  // faster by your own foot: that's the speed now
        else if (!air && speed < g_cruiseAt) push = std::min(g_cruiseAt - speed, 60.f * dt);  // the car brakes by itself with your foot off the gas
    }
    if (push > 0.f) {
        const Vector3 v = velocity(car), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
        ENTITY::SET_ENTITY_VELOCITY(car, vec(v.x + f.x * push, v.y + f.y * push, v.z + f.z * push));
        g_mySlide.speed += push;
    }
    if (g_limit && !air) {
        const Vector3 v = velocity(car);
        const float is = flat(v.x, v.y), most = g_limitKmh / 3.6f;
        if (is > most) ENTITY::SET_ENTITY_VELOCITY(car, vec(v.x * most / is, v.y * most / is, v.z));
    }
}

// Seatbelt: the game is told you can't be thrown out, and if it throws you out anyway you're put straight back in.
bool g_belt = false;
Ped g_beltPed;
struct Buckled { Vehicle v; int seat = -1; float speed = 0; double at = -100, chose = -100; } g_in;
double g_beltNext = 0;
void unbelt() {
    if (game::exists(g_beltPed) && !player::state().noVehicleEjection && game::nativeOk(kKnockOff)) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(g_beltPed, 0);
    g_beltPed = Ped{};
    g_in = Buckled{};
}
void beltTick(double now, const Ped& me) {
    if (g_beltPed.valid() && (!g_belt || g_beltPed != me)) unbelt();
    if (!g_belt) return;
    g_beltPed = me;
    util::Pad pad;
    const bool leave = (!ui::textInputActive() && ui::keyDown('F')) || (!ui::isOpen() && util::padState(&pad) && (pad.buttons & 0x8000));
    if (leave || yes(PED::IS_PED_JUMPING_OUT_OF_VEHICLE(me))) g_in.chose = now;  // you want out
    if (now >= g_beltNext && game::nativeOk(kKnockOff)) { g_beltNext = now + 0.5; PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(me, 1); }
    if (yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) {
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return;
        g_in.v = v;
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, g_in.seat) != me)
            for (int s = -1; s < 8; ++s) if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s) == me) { g_in.seat = s; break; }
        g_in.speed = std::max(ENTITY::GET_ENTITY_SPEED(v), g_in.speed * 0.95f);
        g_in.at = now;
        return;
    }
    if (!g_in.v.valid()) return;
    if (now - g_in.at > 1.0) { g_in.v = Vehicle{}; return; }
    if (now - g_in.chose < 2.5 || g_in.speed < 6.f || otherMode() || velocity(me).z > 12.f) return;  // got out, or the Ejector Seat
    if (!yes(PED::IS_PED_RAGDOLL(me)) && !yes(PED::IS_PED_FALLING(me)) && !yes(ENTITY::IS_ENTITY_IN_AIR(me))) return;
    if (!game::exists(g_in.v) || yes(ENTITY::IS_ENTITY_DEAD(g_in.v)) || !yes(VEHICLE::IS_VEHICLE_SEAT_FREE(g_in.v, g_in.seat))) return;
    PED::SET_PED_INTO_VEHICLE(me, g_in.v, g_in.seat);
    g_in.at = now;
}

// Switches held on the car you're in and taken off the one you leave.
struct Held { bool want; Vehicle on; void (*set)(const Vehicle&, bool); bool (*fits)(const Vehicle&); };
bool isBoat(const Vehicle& v) { return game::modelIsBoat(game::modelOf(v)); }
bool anyCar(const Vehicle&) { return true; }
Held g_beams{false, {}, [](const Vehicle& v, bool on) { VEHICLE::SET_VEHICLE_FULLBEAM(v, on ? TRUE : FALSE); }, anyCar};
Held g_cabin{false, {}, [](const Vehicle& v, bool on) { VEHICLE::SET_VEHICLE_INTERIORLIGHT(v, on ? TRUE : FALSE); }, anyCar};
Held g_burn{false, {}, [](const Vehicle& v, bool on) { VEHICLE::SET_VEHICLE_BURNOUT(v, on ? TRUE : FALSE); }, anyCar};
Held g_anchor{false, {}, [](const Vehicle& v, bool on) {
    VEHICLE::SET_BOAT_REMAINS_ANCHORED_WHILE_PLAYER_IS_DRIVER(v, on ? TRUE : FALSE, FALSE);  // GUESS: what the last one does
    VEHICLE::SET_BOAT_ANCHOR(v, on ? TRUE : FALSE);
}, isBoat};
Held* const kHeld[] = {&g_beams, &g_cabin, &g_burn, &g_anchor};
void heldTick(Held& h, const Vehicle& car) {
    const Vehicle on = h.want ? car : Vehicle{};
    if (on == h.on) return;
    if (game::exists(h.on)) h.set(h.on, false);
    h.on = Vehicle{};
    if (!on.valid() || !h.fits(on)) return;
    h.set(on, true);
    h.on = on;
}
Vehicle inCar() {
    const Vehicle v = game::vehicle();
    if (game::exists(v)) return v;
    util::notify("Get in a vehicle first");
    return Vehicle{};
}
void windows(bool down) {
    const Vehicle v = inCar();
    if (!v.valid()) return;
    if (down) VEHICLE::ROLL_DOWN_WINDOWS(v);
    else for (int w = 0; w < 4; ++w) VEHICLE::ROLL_UP_WINDOW(v, w);  // GUESS: GTA V's numbers, the four side windows
}
void kickOut() {
    const Vehicle v = inCar();
    if (!v.valid()) return;
    const Leads l = leads();
    int n = 0;
    for (int s = -1; s < 8; ++s) {
        const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s);
        if (game::exists(p) && !ours(p, l)) { TASK::TASK_LEAVE_ANY_VEHICLE(p, 0, 0); ++n; }
    }
    if (n) util::notify("%d told to get out", n);
    else util::notify("Nobody else in here to throw out");
}

// ---- Solid Water: a big flat prop, unseen and frozen, kept under you at the water's surface ----
bool g_solid = false, g_padMaking = false;
Object g_pad;
Dims g_padSize;
bool g_padUsed = false;
double g_liftNext = 0, g_padRetry = 0;
void padGone() {
    if (game::exists(g_pad)) game::deleteEntity(g_pad);
    g_pad = Object{};
    g_padUsed = false;
}
void makePad() {
    g_padMaking = true;
    g_padRetry = util::now() + 5.0;
    if (!jobs::post("Solid Water", [] {
            for (const char* name : {"prop_am_con_container_02a", "prop_am_dock_dieseldelivery_01a", "prop_am_platform_01a"}) {  // from objects.txt
                const uint64_t key = util::modelKey(name);
                if (!g_solid || !game::loadModel(key, 3000)) continue;
                const Dims d = dims(key);
                const Vector3 c = game::coords(game::me());
                Object o;
                const bool ok = d.known && std::min(d.wide, d.along) > 0.8f && std::max(d.wide, d.along) > 1.7f &&
                                game::createObject(key, vec(c.x, c.y, c.z - 60.f), &o) && game::exists(o);
                game::releaseModel(key);
                if (!ok) continue;
                engine::entity::keep(toHandle(o));
                ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
                ENTITY::SET_ENTITY_VISIBLE(o, FALSE);
                ENTITY::SET_ENTITY_INVINCIBLE(o, TRUE);
                g_pad = o;
                g_padSize = d;
                util::log("solid water: %s, %.1f x %.1f m", name, d.wide * 2.f, d.along * 2.f);
                break;
            }
            g_padMaking = false;
            if (!g_solid) padGone();  // switched off meanwhile
            else if (!g_pad.valid()) { g_solid = false; util::notify("Solid Water: the game didn't give us anything to stand on"); }
        }))
        g_padMaking = false;
}
void solidTick(double now, const Ped& me) {
    if (g_padMaking) return;
    if (!g_solid) { ported::waterTick(me, false); return padGone(); }
    if (!game::exists(g_pad)) { g_pad = Object{}; g_padUsed = false; if (now >= g_padRetry) makePad(); return; }
    const Vehicle car = game::vehicle();
    const bool drives = game::exists(car);
    ported::waterTick(me, !drives && alive(me) && !otherMode());  // on foot: ViceHook's blocks, which never move under you
    if (!drives) { if (g_padUsed) { const Vector3 c = game::coords(me); ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_pad, vec(c.x, c.y, c.z - 80.f), FALSE, FALSE, FALSE, -1.0f); g_padUsed = false; } return; }
    const Entity who = drives ? Entity(car) : Entity(me);
    const Vector3 at = game::coords(who), v = velocity(who);
    const float up = drives ? vehicles::baseHeight(car) : 1.f, feet = at.z - up;
    float water = 0, ground = 0;
    bool use = alive(me) && !otherMode() && !(drives && isBoat(car)) && waterAt(at, &water) && feet > water - 2.5f && feet < water + 6.f;
    if (use && game::groundZ(at, &ground) && ground < at.z + 1.f && ground > water - 0.4f)  // land here (our own prop reads as ground too)
        use = g_padUsed && ground < water + 0.4f;
    if (use) {
        const float top = water + 0.05f, go = flat(v.x, v.y) > 1.f ? std::atan2(-v.x, v.y) : game::heading(who);
        ENTITY::SET_ENTITY_HEADING(g_pad, std::remainder(g_padSize.along >= g_padSize.wide ? go : go + kPi * 0.5f, kTurn));
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_pad, vec(at.x + v.x * 0.05f, at.y + v.y * 0.05f, top - g_padSize.up), FALSE, FALSE, FALSE, -1.0f);
        if (feet < water - 0.25f && now >= g_liftNext) {  // in the water already: up onto it
            g_liftNext = now + 0.4;
            game::teleport(who, vec(at.x, at.y, top + up + 0.15f));
            ENTITY::SET_ENTITY_VELOCITY(who, vec(v.x, v.y, 0));
        }
    } else if (g_padUsed) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_pad, vec(at.x, at.y, at.z - 80.f), FALSE, FALSE, FALSE, -1.0f);
    }
    g_padUsed = use;
}

// ==== Car Show & Weapons ====
struct Rgb { int r, g, b; };
Rgb hue(float h, float sat = 1.f) {  // h: 0 to 1 round the colour wheel
    const float x = (h - std::floor(h)) * 6.f;
    auto part = [&](float k) { return int(255.f * (1.f - sat + sat * std::clamp(std::fabs(std::fmod(x + k, 6.f) - 3.f) - 1.f, 0.f, 1.f))); };
    return {part(0.f), part(4.f), part(2.f)};
}
// ---- Rainbow Paint: the game's own paint items in the car's paint slots, as Vehicle > Paint fits them (vehcustom.cpp) ----
constexpr uint32_t kMainPaint = 0xFDB508CBu, kOtherPaints[2] = {0x96853611u, 0x32A87BF6u};
bool g_rainbow = false, g_rainbowBoth = true;
float g_rainbowStep = 0.5f;
struct Painted { Vehicle v; uint32_t slot[2] = {}, was[2] = {}, put[2] = {}; bool on[2] = {}; } g_painted;
std::vector<uint32_t> g_wheel[2];
size_t g_hueNow = 0;
double g_paintNext = 0;
void paintOff(const Vehicle& v, uint32_t item) { vh::invoke<void>(kPaintOff, v, uint64_t(item)); }
void putPaint(int i, uint32_t item) {
    const int64_t cur = vshop::readSlot(g_painted.v, g_painted.slot[i]);
    if (cur < 0 || cur == int64_t(item)) return;
    if (cur > 0) paintOff(g_painted.v, uint32_t(cur));
    if (g_painted.put[i] && int64_t(g_painted.put[i]) != cur && g_painted.put[i] != item) paintOff(g_painted.v, g_painted.put[i]);  // ours, not showing yet
    if (item) vh::invoke<void>(kPaintFit, g_painted.v, uint64_t(item), uint64_t(0));
    g_painted.put[i] = item;
}
void unpaint() {
    if (game::exists(g_painted.v)) for (int i = 0; i < 2; ++i) if (g_painted.on[i]) putPaint(i, g_painted.was[i]);
    g_painted = Painted{};
}
bool wheelOf(int i, uint32_t slot) {  // 36 colours round the wheel, the nearest of the game's paints to each
    if (!g_wheel[i].empty()) return true;
    for (int k = 0; k < 36; ++k) {
        const Rgb c = hue(float(k) / 36.f, 0.92f);
        const vmods::PaintItem* p = vmods::nearestPaint(slot, c.r, c.g, c.b);
        if (p && (g_wheel[i].empty() || g_wheel[i].back() != p->item)) g_wheel[i].push_back(p->item);
    }
    if (g_wheel[i].size() >= 4) return true;
    g_wheel[i].clear();
    return false;
}
bool startPaint(const Vehicle& car) {
    const int64_t main = vshop::readSlot(car, kMainPaint);
    if (!game::nativeOk(kPaintFit) || !game::nativeOk(kPaintOff) || main < 0 || !wheelOf(0, kMainPaint)) return false;
    g_painted.v = car;
    g_painted.slot[0] = kMainPaint;
    g_painted.was[0] = uint32_t(main);
    g_painted.on[0] = true;
    static int s_second = -2;  // which of the two second-colour slots the game has paints for
    if (s_second == -2) s_second = wheelOf(1, kOtherPaints[0]) ? 0 : wheelOf(1, kOtherPaints[1]) ? 1 : -1;
    const int64_t second = s_second >= 0 && g_rainbowBoth ? vshop::readSlot(car, kOtherPaints[s_second]) : -1;
    if (second < 0) return true;
    g_painted.slot[1] = kOtherPaints[s_second];
    g_painted.was[1] = uint32_t(second);
    g_painted.on[1] = true;
    return true;
}
void paintTick(double now, const Vehicle& car) {
    if (!g_rainbow) return unpaint();
    if (now < g_paintNext) return;
    g_paintNext = now + std::max(0.3, double(g_rainbowStep));
    if (g_painted.v.valid() && (!game::exists(g_painted.v) || (car.valid() && !(car == g_painted.v)))) unpaint();
    if (!g_painted.v.valid()) {
        if (!car.valid()) return;
        if (!startPaint(car)) {
            g_rainbow = false;
            return util::notify("Rainbow Paint: this vehicle's paint can't be changed");
        }
    }
    ++g_hueNow;
    for (int i = 0; i < 2; ++i)
        if (g_painted.on[i]) putPaint(i, g_wheel[i][(g_hueNow + (i ? g_wheel[i].size() / 2 : 0)) % g_wheel[i].size()]);
}

// ---- Underglow: the game's own neons (a slot only the minivan's kit uses; any car takes the parts), so they stay on by themselves ----
constexpr uint32_t kNeonSlot = 0xE709E2D2u, kNeon = 0x9A2FFC41u;        // the white one: every color is put on top of it (neon.cpp)
constexpr uint32_t kWheelSlot = 0x439FDDACu, kWheelLight = 0x0F4ECFA1u;  // "lights_rims": lit wheel wells
const char* const kGlowNames[] = {"Off", "White", "Red", "Orange", "Yellow", "Green", "Mint", "Cyan", "Blue", "Purple", "Pink", "RGB Shift", "Disco", "Police"};
const Rgb kGlowRgb[] = {{0, 0, 0}, {255, 255, 255}, {255, 8, 8}, {255, 70, 0}, {255, 190, 0}, {10, 255, 20}, {0, 255, 70}, {0, 170, 255}, {0, 8, 255}, {60, 0, 255}, {255, 10, 140}};
enum { kGlowShift = 11, kGlowDisco, kGlowPolice };
int g_glow = 0;
bool g_wheelGlow = false;
float g_shiftTime = 6.f, g_discoStep = 0.3f;
struct Fitted { Vehicle v; uint32_t slot = 0, was = 0, put = 0; bool on = false; } g_neon, g_arch;
double g_neonNext = 0;
bool putPart(const Vehicle& v, uint32_t slot, uint32_t item) {  // what's in the slot off, this one on; 0: just off
    const int64_t cur = vshop::readSlot(v, slot);
    if (cur < 0) return false;
    if (cur == int64_t(item)) return true;
    if (cur > 0) paintOff(v, uint32_t(cur));
    if (!item) return true;
    vmods::Info info;
    uint64_t def = 0;
    return vmods::inspect(v, &info) && vmods::findItems(&item, 1, &def) && def && vmods::addPart(info, def);
}
// The neons hang on the car's lights: off with them, so they're kept on meanwhile (2 on, 0 the game's own).
void keepLights(const Vehicle& v, bool on) { if (game::exists(v)) VEHICLE::SET_VEHICLE_LIGHTS(v, on ? 2 : 0); }
void unfit(Fitted& f) {
    if (f.on) keepLights(f.v, false);
    if (f.on && game::exists(f.v)) putPart(f.v, f.slot, f.was);
    f = Fitted{};
}
bool fitOn(Fitted& f, const Vehicle& car, uint32_t slot, uint32_t item) {
    if (f.on && (!game::exists(f.v) || (car.valid() && !(car == f.v)))) unfit(f);  // another car now: the old one is as it was
    if (!f.on) {
        if (!car.valid()) return true;
        const int64_t was = vshop::readSlot(car, slot);
        if (was < 0) return false;
        f.v = car; f.slot = slot; f.was = uint32_t(was); f.on = true;
    }
    if (f.put == item && vshop::readSlot(f.v, slot) == int64_t(item)) return true;
    f.put = item;
    return putPart(f.v, slot, item);
}
Rgb glowColour(double now) {
    if (g_glow == kGlowShift) return hue(float(std::fmod(now, double(g_shiftTime)) / double(g_shiftTime)));
    if (g_glow == kGlowDisco) { static const int kOrder[] = {2, 8, 10, 5, 9, 4, 7, 3}; return kGlowRgb[kOrder[size_t(now / double(std::max(0.1f, g_discoStep))) % 8]]; }
    if (g_glow == kGlowPolice) return int(now * 4.0) & 1 ? Rgb{255, 0, 0} : Rgb{0, 30, 255};
    return kGlowRgb[std::clamp(g_glow, 1, 10)];
}
double g_neonCost = 0, g_neonWorst = 0;  // seconds, for the tests
int g_neonTicks = 0;
void neonTick(double now, const Vehicle& car) {
    struct Clock { double from = util::now(); ~Clock() { const double d = util::now() - from; g_neonCost += d; g_neonWorst = std::max(g_neonWorst, d); ++g_neonTicks; } } clock;
    if (!g_glow && g_neon.on) { if (game::exists(g_neon.v)) neon::restore(g_neon.v); unfit(g_neon); }
    if (!g_wheelGlow && g_arch.on) unfit(g_arch);
    if (!g_glow && !g_wheelGlow) return;
    if (now >= g_neonNext) {  // the parts: twice a second is plenty
        g_neonNext = now + 0.5;
        if (g_glow && !fitOn(g_neon, car, kNeonSlot, kNeon)) { g_glow = 0; util::notify("Underglow: this vehicle doesn't take it"); }
        if (g_neon.on) keepLights(g_neon.v, true);
        if (g_wheelGlow && !fitOn(g_arch, car, kWheelSlot, kWheelLight)) { g_wheelGlow = false; util::notify("Wheel Lights: this vehicle doesn't take them"); }
        if (g_arch.on) keepLights(g_arch.v, true);
    }
    static double s_next = 0;  // the color: smooth for the shift, now and then for one that stays
    if (!g_glow || !g_neon.on || now < s_next) return;
    s_next = now + (g_glow == kGlowShift ? 0.0 : g_glow >= kGlowDisco ? 0.05 : 0.25);
    const Rgb c = glowColour(now);
    if (game::exists(g_neon.v)) neon::colour(g_neon.v, c.r, c.g, c.b);
}

// ---- guns on the car ----
enum { kNoGun, kMachineGuns, kCannon, kRockets };
int g_carGun = 0, g_carKey = 0;
bool g_turret = false;
double g_carShot = 0;
int g_carSide = 0;
Vector3 g_carHit;
bool g_carHas = false;
const int kCarKeys[] = {VK_CAPITAL, 'E', 'X', VK_SHIFT};
bool trigger() {
    if (!ui::textInputActive() && !ui::capturingKey() && ui::keyDown(kCarKeys[std::clamp(g_carKey, 0, 3)])) return true;
    util::Pad pad;
    return !ui::isOpen() && util::padState(&pad) && (pad.buttons & 0x0040);  // L3
}
void carFire(const Vehicle& car, const Ped& me) {
    const Dims d = dims(game::modelOf(car));
    Vector3 dir = ENTITY::GET_ENTITY_FORWARD_VECTOR(car), from;
    g_carSide ^= 1;
    if (g_turret) {  // from above the roof, at what you look at
        from = game::offset(car, 0.f, 0.f, d.up + 0.5f);
        Hit h;
        Vector3 look;
        const bool got = lookHit(300.f, &h, &look);
        const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
        const Vector3 to = got ? h.at : vec(cam.x + look.x * 300.f, cam.y + look.y * 300.f, cam.z + look.z * 300.f);
        const float l = game::dist(from, to);
        if (l < 3.f) return;
        dir = vec((to.x - from.x) / l, (to.y - from.y) / l, (to.z - from.z) / l);
    } else {
        from = game::offset(car, (g_carSide ? 0.6f : -0.6f) * d.wide, d.along + 0.7f, 0.1f);
    }
    const Vector3 end = vec(from.x + dir.x * 300.f, from.y + dir.y * 300.f, from.z + dir.z * 300.f);
    Hit h;
    const bool got = cast(from, end, car, &h);
    const Vector3 at = got ? h.at : end;
    if (got && friendNear(at, g_carGun == kMachineGuns ? 1.5f : 9.f)) return refuse("Car Weapon: one of yours is in the way");
    if (got && g_carGun != kMachineGuns && game::dist(from, at) < 8.f) return refuse("Car Weapon: too close");
    g_carHit = at;
    g_carHas = got;
    if (g_carGun == kMachineGuns) engine::weapon::fireBullet(toVec3(from), toVec3(end), 45, 0xD1882243u, toHandle(me));  // AdB M350
    else if (g_carGun == kRockets) engine::weapon::fireBullet(toVec3(from), toVec3(end), 300, 0x1FEF3CBDu, toHandle(me));  // Hauners H-AT. GUESS: a real rocket flies
    else if (got) FIRE::ADD_EXPLOSION(at, 0, 1.5f, TRUE, FALSE, 0.6f);
}
void carGunTick(double now, const Vehicle& car, const Ped& me) {
    if (!car.valid() || otherMode() || !trigger() || !game::driverSeat()) return;
    const double gap = g_carGun == kMachineGuns ? 0.07 : g_carGun == kCannon ? 0.5 : 0.9;
    if (now - g_carShot < gap) return;
    g_carShot = now;
    carFire(car, me);
}
struct Mine { Vector3 at; double armed; };
std::vector<Mine> g_mines;
double g_mineNext = 0;
Vector3 g_lastMine;
bool g_mined = false;
void dropMine() {
    if (!alive(game::me())) return;
    if (g_mines.size() >= 10) return util::notify("10 mines are out already");
    const Entity e = game::mover();
    Vector3 at = game::offset(e, 0.f, game::isPed(e) ? -1.f : -dims(game::modelOf(e)).along - 1.f, 0.f);
    Hit h;
    if (cast(vec(at.x, at.y, at.z + 0.5f), vec(at.x, at.y, at.z - 6.f), e, &h)) at = h.at;
    g_mines.push_back({at, util::now() + 2.0});
    g_lastMine = at;
    g_mined = true;
    util::notify("Mine down: the next vehicle over it sets it off");
}
void mineTick(double now) {
    for (const Mine& m : g_mines)
    if (now < g_mineNext) return;
    g_mineNext = now + 0.2;
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    const Vehicle mine = game::vehicle();
    for (int i = 0; i < n && !g_mines.empty(); ++i) {
        if (all[i] == mine || !game::exists(all[i])) continue;
        const Vector3 at = game::coords(all[i]);
        for (size_t k = 0; k < g_mines.size(); ++k) {
            if (now < g_mines[k].armed || game::dist(at, g_mines[k].at) > 2.8f || friendNear(g_mines[k].at, 9.f)) continue;
            FIRE::ADD_EXPLOSION(g_mines[k].at, 0, 2.f, TRUE, FALSE, 0.6f);
            g_mines.erase(g_mines.begin() + long(k));
            break;
        }
    }
}
// ---- EMP ----
std::vector<Vehicle> g_dead;
double g_deadUntil = 0, g_deadNext = 0;
void empBack() {
    for (const Vehicle& v : g_dead) if (game::exists(v) && !yes(ENTITY::IS_ENTITY_DEAD(v))) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, FALSE, FALSE);
    g_dead.clear();
}
void emp() {
    if (!need(kEngine, "EMP Blast") || !game::exists(game::me())) return;
    for (const Vehicle& v : cars(game::coords(game::me()), 60.f, 40)) {
        const Ped d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
        if (!game::exists(d) || storys(v) || bodyguards::isBodyguard(d)) continue;  // parked ones are off anyway
        if (std::find(g_dead.begin(), g_dead.end(), v) == g_dead.end()) g_dead.push_back(v);
    }
    if (g_dead.empty()) return util::notify("No running vehicles near you");
    g_deadUntil = util::now() + 15.0;
    g_deadNext = 0;
    util::notify("%d vehicles out for 15 seconds", int(g_dead.size()));
}
void empTick(double now) {
    if (now >= g_deadUntil) return empBack();
    if (now < g_deadNext) return;
    g_deadNext = now + 1.0;
    for (const Vehicle& v : g_dead) if (game::exists(v)) VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, TRUE);  // as Car Controls' Engine Off
}

// ==== Getting Around ====
bool freeOnFoot(const char* what) {
    const Ped me = game::me();
    if (!alive(me) || otherMode() || player::state().freeze) { util::notify("%s: not right now", what); return false; }
    if (yes(PED::IS_PED_ON_FOOT(me))) return true;
    util::notify("%s: get out of the vehicle first", what);
    return false;
}
bool roomAt(const Vector3& feet, const Ped& me) {
    Hit h;
    return !cast(vec(feet.x, feet.y, feet.z + 0.3f), vec(feet.x, feet.y, feet.z + 1.9f), me, &h);
}
// ---- Grapple: you're carried there frame by frame, held still as Noclip holds you, so nothing on the way stops it half done ----
struct Rope { bool on = false, flying = false, stands = false; Ped p; Vector3 from, to; double start = 0, end = 0, freed = 0; } g_rope;
void ropeOff() {
    if (!g_rope.on) return;
    if (g_rope.flying && game::exists(g_rope.p) && !noclip::active()) ENTITY::FREEZE_ENTITY_POSITION(g_rope.p, g_rope.p == game::me() && player::state().freeze ? TRUE : FALSE);
    unshield(g_rope.p, kGrapple);
    g_rope = Rope{};
}
void grapple() {
    if (g_rope.flying) {  // again: let go here, unhurt till you're down
        g_rope.flying = g_rope.stands = false;
        g_rope.freed = util::now();
        if (game::exists(g_rope.p)) ENTITY::FREEZE_ENTITY_POSITION(g_rope.p, FALSE);
        return;
    }
    if (!freeOnFoot("Grapple")) return;
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    Hit h, way;
    if (!lookHit(150.f, &h)) return util::notify("Grapple: nothing to hold on to within 150 m");
    if (cast(vec(c.x, c.y, c.z + 0.6f), h.at, me, &way) && game::dist(way.at, h.at) > 1.f) h = way;  // something nearer is in the way
    Vector3 to;
    bool stands = h.normal.z > 0.6f;
    if (stands) {
        to = vec(h.at.x, h.at.y, h.at.z + 1.02f);
    } else {
        to = vec(h.at.x + h.normal.x * 0.6f, h.at.y + h.normal.y * 0.6f, h.at.z + h.normal.z * 0.6f);
        Hit ledge;  // just under an edge: up onto it
        const Vector3 over = vec(h.at.x - h.normal.x * 0.6f, h.at.y - h.normal.y * 0.6f, h.at.z + 3.f);
        if (cast(over, vec(over.x, over.y, h.at.z), me, &ledge) && ledge.normal.z > 0.6f && roomAt(ledge.at, me)) {
            to = vec(ledge.at.x, ledge.at.y, ledge.at.z + 1.02f);
            stands = true;
        }
    }
    const float d = game::dist(c, to);
    if (d < 2.f) return;
    ropeOff();
    bookmarks::rememberSpot();  // Undo Last Teleport brings you back
    g_rope.on = g_rope.flying = true;
    g_rope.stands = stands;
    g_rope.p = me;
    g_rope.from = c;
    g_rope.to = to;
    g_rope.start = util::now();
    g_rope.end = g_rope.start + std::max(0.25, double(d) / 38.0);
    shield(me, kGrapple);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    ENTITY::SET_ENTITY_HEADING(me, std::atan2(-(to.x - c.x), to.y - c.y));
}
void ropeTick(double now, const Ped& me) {
    if (me != g_rope.p || !alive(me) || otherMode()) return ropeOff();
    if (!g_rope.flying) {
        const double since = now - g_rope.freed;
        if ((since > 0.5 && !yes(ENTITY::IS_ENTITY_IN_AIR(me))) || since > 12.0) ropeOff();
        return;
    }
    const float k = float(std::clamp((now - g_rope.start) / (g_rope.end - g_rope.start), 0.0, 1.0)), s = k * k * (3.f - 2.f * k);
    const Vector3 a = g_rope.from, b = g_rope.to;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, vec(a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, a.z + (b.z - a.z) * s), FALSE, FALSE, FALSE, -1.0f);
    if (k < 1.f) return;
    g_rope.flying = false;
    g_rope.freed = now;
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    if (g_rope.stands) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(me, vec(0, 0, 0));
}

// ---- Skydive, Open Parachute ----
constexpr uint32_t kChuteItem = 0x02874CE7u;  // "Parachute" (items_catalog.inc)
bool g_chuteGiven = false;  // one at a time: a second one given while you fall takes both away again
void giveChute() {
    if (g_chuteGiven) return;
    g_chuteGiven = true;
    jobs::post("Parachute", [] { items::giveLab(kChuteItem, false); });
}
struct Dive { bool on = false, asked = false, opened = false; Ped p; double from = 0, next = 0; } g_dive;
int chute(const Ped& p) { return PED::GET_PED_PARACHUTE_STATE(p); }  // GTA V's: -1 none, 0 free fall, 1 opening, 2 open, 3 landing
void diveOff() {
    if (g_dive.on && g_dive.opened) g_chuteGiven = false;  // used up
    if (g_dive.on) unshield(g_dive.p, kSky);
    g_dive = Dive{};
}
void watchDive(const Ped& me, bool asked) {
    if (!g_dive.on) { g_dive.p = me; g_dive.from = util::now(); }
    g_dive.on = true;
    g_dive.asked = g_dive.asked || asked;
    g_dive.next = 0;
    shield(me, kSky);
}
void skydive() {
    if (!need(kChute, "Skydive") || !freeOnFoot("Skydive")) return;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    float z = at.z;
    if (!game::groundZ(at, &z)) z = at.z;
    ropeOff();
    diveOff();
    giveChute();  // without one in your inventory the game never opens it
    bookmarks::rememberSpot();
    game::teleport(me, vec(at.x, at.y, std::max(at.z, z) + 700.f));
    ENTITY::SET_ENTITY_VELOCITY(me, vec(0, 0, -5));
    watchDive(me, false);
    util::notify("Open your parachute in time: it opens by itself at 120 m");
}
void parachute() {
    if (!need(kChute, "Open Parachute") || !freeOnFoot("Open Parachute")) return;
    const Ped me = game::me();
    if (ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, TRUE) < 12.f) return util::notify("Open Parachute: you're not high enough");
    giveChute();
    watchDive(me, true);
}
void diveTick(double now, const Ped& me) {
    if (me != g_dive.p || !alive(me) || noclip::active() || now - g_dive.from > 300.0) return diveOff();
    const double t = now - g_dive.from;
    const int state = chute(me);
    if (t > (g_dive.asked ? 1.0 : 2.0) && state != 1 && state != 2 && !yes(ENTITY::IS_ENTITY_IN_AIR(me))) {
        if (state < 0 && !yes(PED::IS_PED_SWIMMING(me)) && !yes(PED::IS_PED_RAGDOLL(me))) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);  // a fall task left over
        return diveOff();
    }
    if (now < g_dive.next || (!g_dive.asked && t < 0.4)) return;
    g_dive.next = now + 1.0;
    shield(me, kSky);
    if (state == 1 || state == 2) { g_dive.opened = true; return; }
    // GUESS: (you, gives you one, opens at once), GTA V's. First the free fall with one on your back, then open it.
    if (state < 0 && (g_dive.asked || t < 3.0)) TASK::TASK_PARACHUTE(me, TRUE, FALSE);
    else if (g_dive.asked || ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, TRUE) < 120.f) PED::FORCE_PED_TO_OPEN_PARACHUTE(me);
}

// ---- short hops ----
void throughWall() {
    if (!freeOnFoot("Through the Wall")) return;
    const Ped me = game::me();
    const Vector3 c = game::coords(me), look = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    const float l = std::max(0.01f, flat(look.x, look.y)), x = look.x / l, y = look.y / l;
    Hit wall;
    if (!cast(c, vec(c.x + x * 6.f, c.y + y * 6.f, c.z), me, &wall)) return util::notify("No wall in front of you");
    for (float d = 0.8f; d <= 12.f; d += 0.4f) {
        const Vector3 p = vec(wall.at.x + x * d, wall.at.y + y * d, c.z);
        Hit back, floor;
        // Out of the wall again: looking back you see its other side, facing you.
        if (!cast(p, vec(p.x - x * (d + 0.5f), p.y - y * (d + 0.5f), p.z), me, &back) || back.normal.x * x + back.normal.y * y < 0.3f || game::dist(back.at, p) < 0.45f) continue;
        if (!cast(p, vec(p.x, p.y, p.z - 4.f), me, &floor) || floor.normal.z < 0.6f || !roomAt(floor.at, me)) continue;
        bookmarks::rememberSpot();
        game::teleport(me, vec(floor.at.x, floor.at.y, floor.at.z + 1.f));
        return;
    }
    util::notify("No room behind that wall");
}
void toRoof() {
    if (!freeOnFoot("Up to the Roof")) return;
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    float z = 0;
    if (!game::groundZ(c, &z) || z < c.z + 1.5f) return util::notify("Nothing above you");
    bookmarks::rememberSpot();
    game::teleport(me, vec(c.x, c.y, z + 1.f));
}
void goTo(const Vector3& to, float heading, bool face, const char* label) {
    teleport::Request r;
    r.to = to;
    r.mode = teleport::Mode::Exact;
    r.label = label;
    r.heading = face;
    r.headingRad = heading;
    teleport::go(r);
}
// The game only knows the roads right around the place asked about, at its height: so from a roof or a beach it's asked again further
// out and further down. The nearest one on the map counts.
bool roadFrom(const Vector3& at, Vector3* out, float* heading) {  // asked as autodrive.cpp does
    alignas(16) float pos[8] = {}, dir[4] = {};
    if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(at, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(dir), 1, 3.0f, FALSE))) return false;
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) || (pos[0] == 0.f && pos[1] == 0.f)) return false;
    *out = vec(pos[0], pos[1], pos[2]);
    *heading = !std::isfinite(dir[0]) ? 0.f : std::fabs(dir[0]) > 6.3f ? dir[0] * 0.0174533f : dir[0];
    return true;
}
bool nearestRoad(Vector3* out, float* heading) {
    if (!game::nativeOk(kNode)) return false;
    const Vector3 c = game::coords(game::mover());
    float best = 1e9f;
    for (const float ring : {0.f, 35.f, 80.f, 150.f}) {
        for (int i = 0; i < (ring > 0.f ? 8 : 1); ++i) {
            const float a = kTurn * float(i) / 8.f;
            for (const float down : {0.f, 12.f, 30.f, 60.f}) {
                Vector3 p;
                float h = 0;
                if (!roadFrom(vec(c.x + std::cos(a) * ring, c.y + std::sin(a) * ring, c.z - down), &p, &h)) continue;
                const float d = flat(p.x - c.x, p.y - c.y);
                if (d < best) { best = d; *out = p; *heading = h; }
                break;
            }
        }
        if (best < ring + 20.f) break;  // nothing nearer further out
    }
    return best < 400.f;
}
void toRoad() {
    Vector3 at;
    float h = 0;
    if (!alive(game::me())) return;
    if (!nearestRoad(&at, &h)) return util::notify("The game knows no road near you");
    const Entity e = game::mover();
    at.z += game::isPed(e) ? 1.f : vehicles::baseHeight(e) + 0.3f;
    goTo(at, h, true, "the nearest road");
}
// The person or vehicle your mission has marked on the map, when it's close enough to be loaded.
Entity target() {
    static Entity all[1024];
    static const uint32_t kStyles[] = {util::joaat("blip_style_objective"), util::joaat("blip_style_mission")};
    Entity best;
    float bestD = 1e9f;
    const Ped me = game::me();
    const Vehicle mine = game::vehicle();
    const Vector3 at = game::coords(me);
    for (int kind = 0; kind < 2; ++kind) {
        const int n = std::clamp(nocatAll(kind, all, 1024), 0, 1024);
        for (int i = 0; i < n; ++i) {
            if (all[i] == me || all[i] == mine || !game::exists(all[i])) continue;
            for (const uint32_t style : kStyles) {
                const int b = HUD::GET_BLIP_FROM_ENTITY(all[i], style);  // GUESS: none is 0 or -1
                if (b == 0 || b == -1 || !yes(HUD::DOES_BLIP_EXIST(b))) continue;
                const float d = game::dist(game::coords(all[i]), at);
                if (d < bestD) { bestD = d; best = all[i]; }
            }
        }
    }
    return best;
}
void toTarget() {
    if (!need(kBlipOf, "To Mission Target") || !alive(game::me())) return;
    const Entity e = target();
    if (!e.valid()) return util::notify("No person or vehicle near you is marked by a mission");
    goTo(game::offset(e, (game::isPed(e) ? 0.f : dims(game::modelOf(e)).wide) + 2.5f, 0.f, 0.5f), 0.f, false, "the mission's target");
}

// ---- Slow-Mo Aim ----
bool g_slowAim = false, g_slowHeld = false;
float g_slowTo = 0.3f, g_rate = 1.f;
void slowTick(double now) {
    const bool want = g_slowAim && engine::world::playerAiming();
    if (want) MISC::SET_TIME_SCALE(g_slowTo);
    else if (g_slowHeld) MISC::SET_TIME_SCALE(1.0f);  // World > Game Speed sets its own again next frame
    g_slowHeld = want;
    static double s_at = 0;
    static int s_game = 0;
    if (now - s_at < 0.4) return;
    const int t = MISC::GET_GAME_TIMER();
    if (now - s_at < 2.0) g_rate = float(double(t - s_game) / 1000.0 / (now - s_at));
    s_at = now;
    s_game = t;
}

// ==== Crowd & Battles ====
// ---- guns handed out, and taken back as far as the game lets us: emptied and put away ----
struct Gunman { Ped p; bool own; int tries = 0; };  // own: it had that gun already, only its hands were empty
std::vector<Gunman> g_armed;
int g_crowdGuns = 0;
bool hasGun(const Ped& p) { return engine::weapon::isGun(engine::weapon::held(toHandle(p))); }
void draw(const Ped& p, Hash w) { if (w) WEAPON::SET_CURRENT_PED_WEAPON(p, w, TRUE, 0, FALSE, FALSE, 0); }  // as weapons.cpp and Zombie Mode
uint32_t gunOn(const Ped& p) {  // a gun it carries, in its hands or not
    for (uint32_t w : weapons::carriedList(p)) if (engine::weapon::isGun(w)) return w;
    return 0;
}
void arm(const Ped& p) {
    if (hasGun(p)) return;
    for (Gunman& g : g_armed) {
        if (g.p != p) continue;
        if (g.tries++ < 6) draw(p, gunOn(p));
        return;
    }
    if (g_armed.size() >= 120) return;
    const uint32_t w = gunOn(p);
    if (w) draw(p, w);
    else game::giveWeaponSet(p, std::clamp(g_crowdGuns, 0, game::kWeaponSetCount - 1));
    g_armed.push_back({p, w != 0});
}
void disarm() {
    for (const Gunman& g : g_armed) {
        if (!alive(g.p)) continue;
        if (!g.own && game::nativeOk(kDropAmmo)) WEAPON::_REMOVE_ALL_PED_AMMO(g.p);
        draw(g.p, WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(g.p));
    }
    g_armed.clear();
}
bool g_everyArmed = false, g_war = false;
enum { kWar = -1, kNothing, kFollow, kHands, kCower, kStill, kDance };
int g_crowd = 0, g_crowdSet = 0;
const char* const kCrowdNames[] = {"Nothing", "Follow You", "Hands Up", "Cower", "Stand Still", "Dance"};
constexpr int kFightFlags[] = {7, 23};  // always fights; fights armed people without a gun (builds/b1794606036.h)
struct Member { Ped p; int side = 0; double again = 0; bool blocked = false, fights[2] = {}; };
std::vector<Member> g_members;
double g_crowdNext = 0;
void release(const Member& m) {
    if (!alive(m.p)) return;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(m.p, m.blocked ? TRUE : FALSE);
    PED::SET_PED_KEEP_TASK(m.p, FALSE);
    if (g_crowdSet == kWar) for (int i = 0; i < 2; ++i) PED::SET_PED_COMBAT_ATTRIBUTES(m.p, kFightFlags[i], m.fights[i] ? TRUE : FALSE);
    TASK::CLEAR_PED_TASKS(m.p, FALSE, FALSE);
}
void letCrowdGo() {
    for (const Member& m : g_members) release(m);
    g_members.clear();
}
void order(Member& m, const Ped& me, double now) {
    static const uint32_t kDances[] = {0x24B4D1A8u, 0x2D4B22B4u, 0xA9227024u, 0x4C47DFD6u};  // animations_data.inc, for men and women
    m.again = now + 9.0;
    switch (g_crowdSet) {  // each as the NPC Inspector and Animations ask for it
    case kFollow: engine::ped::follow(toHandle(m.p), toHandle(me), {rnd(-5.f, 5.f), rnd(-6.f, -1.5f), 0.f}, 3.f); m.again = now + 30.0; break;
    case kHands: TASK::TASK_HANDS_UP(m.p, 10000, me, -1, 0); break;
    case kCower: TASK::TASK_COWER(m.p, 10000, me, 0); break;
    case kStill: TASK::TASK_STAND_STILL(m.p, 10000); break;
    default: TASK::TASK_START_SCENARIO_IN_PLACE_HASH(m.p, kDances[rand() % 4], -1, TRUE, 0, -1.0f, FALSE); m.again = now + 1e6;
    }
}
void warOrders() {
    for (const Member& m : g_members) {
        const engine::Handle after = engine::ped::currentTarget(toHandle(m.p));
        const Vector3 here = game::coords(m.p);
        const Member* foe = nullptr;
        float best = 1e9f;
        bool busy = false;
        for (const Member& o : g_members) {
            if (o.side == m.side) continue;
            busy = busy || toHandle(o.p) == after;
            const float d = game::dist(here, game::coords(o.p));
            if (d < best) { best = d; foe = &o; }
        }
        if (foe && !busy && !yes(PED::IS_PED_IN_COMBAT(m.p, foe->p))) TASK::TASK_COMBAT_PED(m.p, foe->p, 0, 0, 0, 0);
    }
}
void crowdTick(double now, const Ped& me) {
    const int want = g_war ? int(kWar) : g_crowd;
    if (want != g_crowdSet) { letCrowdGo(); g_crowdSet = want; g_crowdNext = 0; }
    if (!g_everyArmed && !g_war && !g_armed.empty()) disarm();
    if (now < g_crowdNext || (want == kNothing && !g_everyArmed)) return;
    g_crowdNext = now + 1.5;
    g_armed.erase(std::remove_if(g_armed.begin(), g_armed.end(), [](const Gunman& g) { return !game::exists(g.p); }), g_armed.end());
    const std::vector<Ped> close = people(60.f, 40, want > kNothing);
    if (g_everyArmed) for (const Ped& p : close) arm(p);
    if (want == kNothing) return;
    const Vector3 at = game::coords(me);
    for (size_t i = 0; i < g_members.size();) {  // gone, dead or left behind
        const Ped p = g_members[i].p;
        if (game::exists(p) && !engine::ped::isKilled(toHandle(p)) && game::dist(game::coords(p), at) < 90.f) { ++i; continue; }
        release(g_members[i]);
        g_members[i] = g_members.back();
        g_members.pop_back();
    }
    int sides[2] = {};
    for (const Member& m : g_members) ++sides[m.side];
    for (const Ped& p : close) {
        if (g_members.size() >= 40) break;
        if (std::any_of(g_members.begin(), g_members.end(), [&](const Member& m) { return m.p == p; })) continue;
        Member m;
        m.p = p;
        m.side = sides[1] < sides[0] ? 1 : 0;
        ++sides[m.side];
        m.blocked = yes(PED::_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p));
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        PED::SET_PED_KEEP_TASK(p, TRUE);
        if (want == kWar) {
            for (int i = 0; i < 2; ++i) {
                m.fights[i] = false;  // asking the game faults on bystanders; they don't fight by themselves
                PED::SET_PED_COMBAT_ATTRIBUTES(p, kFightFlags[i], TRUE);
            }
            arm(p);
        }
        g_members.push_back(m);
    }
    if (want == kWar) return warOrders();
    for (Member& m : g_members) if (now >= m.again) order(m, me, now);
}

// ---- attackers and Survival ----
struct Foe { Ped p; double died = 0; };
std::vector<Foe> g_foes;
int g_coming = 0, g_hard = 1, g_wave = 0, g_kills = 0;
uint32_t g_epoch = 0;  // counts Remove Attackers: one still being made then is deleted
bool g_waves = false, g_wasWaves = false, g_rest = false;
double g_foeNext = 0, g_waveAt = 0;
bool attacker(const Entity& e) {
    for (const Foe& f : g_foes) if (f.p == e) return true;
    return false;
}
const engine::combat::Style& charge() {
    using F = engine::combat::Flag;
    static const engine::combat::Style s = [] {
        engine::combat::Style st;
        st.movement = engine::combat::Movement::WillAdvance;
        st.on = {F::AlwaysFight, F::DisableFleeFromCombat, F::CanChaseTargetOnFoot, F::CanFightArmedPedsWhenNotArmed, F::CanCharge, F::UseCover};
        st.off = {F::AlwaysFlee, F::CanArrest};
        return st;
    }();
    return s;
}
bool foeSpot(const Vector3& c, Vector3* out) {  // 25 to 45 m off, on your level, not in the water
    for (int i = 0; i < 16; ++i) {
        const float a = rnd(0.f, kTurn), d = rnd(25.f, 45.f);
        Vector3 p = vec(c.x + std::cos(a) * d, c.y + std::sin(a) * d, c.z);
        float z = 0, water = 0;
        if (!game::groundZ(p, &z) || std::fabs(z - c.z) > (i < 10 ? 4.f : 12.f)) continue;
        p.z = z + 1.f;
        if (waterAt(p, &water) && water > z + 0.5f) continue;
        *out = p;
        return true;
    }
    return false;
}
bool makeFoe(uint64_t key, uint32_t epoch) {  // worker fiber: it waits
    const Ped me = game::me();
    Vector3 at;
    if (!alive(me) || !foeSpot(game::coords(me), &at)) return false;
    const Vector3 c = game::coords(me);
    Ped p;
    if (!game::createPed(key, at, std::atan2(-(c.x - at.x), c.y - at.y), &p) || !game::exists(p)) return false;
    if (epoch != g_epoch) { game::deleteEntity(p); return false; }
    const engine::Handle h = toHandle(p), you = toHandle(game::me());
    engine::entity::keep(h);
    engine::ped::stripLaw(h);
    engine::ped::giveWeaponSet(h, g_hard == 2 ? 2 : rand() % 2);
    engine::ped::setAim(h, 12 + 18 * g_hard, 60 + 40 * g_hard);
    engine::ped::ignoreEvents(h);
    engine::combat::apply(h, charge());
    engine::ped::registerTarget(h, you);
    engine::ped::fight(h, you);
    g_foes.push_back({p, 0});
    return true;
}
void send(int n) {
    const uint32_t epoch = g_epoch;
    g_coming += n;
    if (jobs::post("Sending attackers", [n, epoch] {
            std::vector<uint64_t> pool, use;
            for (const models::Model& m : models::list(models::PEDS)) if (m.category == "Gangs" && m.key && m.state >= 0) pool.push_back(m.key);
            for (int i = 0; i < 8 && !pool.empty() && use.size() < 3 && epoch == g_epoch; ++i) {
                const uint64_t k = pool[size_t(rand()) % pool.size()];
                if (std::find(use.begin(), use.end(), k) == use.end() && game::loadModel(k, 4000)) use.push_back(k);
            }
            int made = 0;
            for (int i = 0; i < n && epoch == g_epoch; ++i) {
                if (!use.empty()) made += makeFoe(use[size_t(i) % use.size()], epoch);
                if (epoch == g_epoch) --g_coming;
            }
            for (uint64_t k : use) game::releaseModel(k);
            if (made || epoch != g_epoch) return;
            if (g_waves && g_wave > 0) --g_wave;  // that wave never came: tried again
            util::notify("No attackers: the game had no room for them here");
        })) return;
    g_coming = std::max(0, g_coming - n);
}
int foesLeft() {
    int n = g_coming;
    for (const Foe& f : g_foes) n += f.died == 0;
    return n;
}
void clearFoes() {
    ++g_epoch;
    g_coming = 0;
    for (Foe& f : g_foes) if (game::exists(f.p)) game::deleteEntity(f.p);
    g_foes.clear();
}
void foeTick(double now, const Ped& me) {
    if (g_waves != g_wasWaves) {
        g_wasWaves = g_waves;
        g_wave = g_kills = 0;
        g_rest = true;
        g_waveAt = now + 4.0;
        clearFoes();
        if (g_waves) util::notify("Survival: the first wave is on its way");
    }
    if (g_waves && !alive(me)) {
        util::notify("You held out to wave %d and took down %d", g_wave, g_kills);
        g_waves = g_wasWaves = false;
        return clearFoes();
    }
    if (now < g_foeNext) return;
    g_foeNext = now + 0.8;
    const Vector3 c = game::coords(me);
    const engine::Handle you = toHandle(me);
    for (size_t i = 0; i < g_foes.size();) {
        Foe& f = g_foes[i];
        const engine::Handle h = toHandle(f.p);
        bool drop = !game::exists(f.p);
        if (!drop && f.died > 0) {
            if (now - f.died > 20.0) { game::deleteEntity(f.p); drop = true; }
        } else if (!drop) {
            if (engine::ped::isKilled(h)) { f.died = now; ++g_kills; }
            else if (game::dist(game::coords(f.p), c) > 150.f) { game::deleteEntity(f.p); drop = true; }  // you lost it: it counts as gone
            else if (alive(me) && !engine::ped::inCombatWith(h, you)) { engine::ped::registerTarget(h, you); engine::ped::fight(h, you); }
        }
        if (!drop) { ++i; continue; }
        g_foes[i] = g_foes.back();
        g_foes.pop_back();
    }
    if (!g_waves || foesLeft() > 0) return;
    if (!g_rest) {
        g_rest = true;
        g_waveAt = now + 6.0;
        if (g_wave) util::notify("Wave %d done. The next one comes in 6 seconds", g_wave);
        return;
    }
    if (now < g_waveAt) return;
    g_rest = false;
    ++g_wave;
    send(std::min(14, 2 + g_wave * (1 + g_hard)));
}
void foeHud() {
    if (!g_waves || ui::hidden()) return;
    const std::string s = g_wave ? util::fmt("Wave %d     %d left     %d down", g_wave, foesLeft(), g_kills) : std::string("Get ready");
    ui::text(s, 0.5f + ui::PX(2), 0.06f + ui::PY(2), 0.026f, 0x000000C0u, 1);
    ui::text(s, 0.5f, 0.06f, 0.026f, 0xFFFFFFFFu, 1);
}

// ---- Air Strike ----
struct Bomb { double at; Vector3 p; };
std::vector<Bomb> g_bombs;
size_t g_bombNext = 0;
Vector3 g_strikeAt;
bool g_struck = false;
void airStrike() {
    if (!g_bombs.empty()) return util::notify("The last one is still coming down");
    if (!alive(game::me())) return;
    Hit h;
    Vector3 d;
    if (!lookHit(400.f, &h, &d)) return util::notify("Air Strike: look at a spot within 400 m");
    if (game::dist(game::coords(game::me()), h.at) < 30.f) return util::notify("Air Strike: too close to you (30 m)");
    // A strip across the way you look, so no bomb comes back toward you.
    const float l = std::max(0.01f, flat(d.x, d.y)), x = -d.y / l, y = d.x / l;
    g_bombNext = 0;
    for (int i = 0; i < 9; ++i) {
        const float s = (float(i) - 4.f) * 6.f;
        g_bombs.push_back({util::now() + 2.0 + 0.17 * i, vec(h.at.x + x * s + rnd(-1.5f, 1.5f), h.at.y + y * s + rnd(-1.5f, 1.5f), h.at.z)});
    }
    g_strikeAt = h.at;
    g_struck = true;
    util::notify("Air strike on its way");
}
void bombTick(double now, const Ped& me) {
    if (g_bombs[g_bombNext].at > now) return;
    Vector3 p = g_bombs[g_bombNext++].p;
    Hit h;
    if (cast(vec(p.x, p.y, p.z + 25.f), vec(p.x, p.y, p.z - 15.f), me, &h)) p = h.at;
    if (!friendNear(p, 12.f)) FIRE::ADD_EXPLOSION(p, 2, 2.5f, TRUE, FALSE, 1.0f);  // the type Nuke uses
    if (g_bombNext >= g_bombs.size()) { g_bombs.clear(); g_bombNext = 0; }
}

// ==== Time & Screen ====
const char* const kDayNames[] = {"Game's Own", "Real Time", "4x Longer", "2x Longer", "2x Shorter", "10x Shorter", "Time-Lapse"};
const float kDayTimes[] = {1.f, 0.f, 4.f, 2.f, 0.5f, 0.1f, 1.f / 60.f};
int g_day = 0, g_daySet = 0, g_dayWas = 0;
double g_dayNext = 0;
void dayTick(double now) {
    if (g_day == g_daySet && (!g_day || now < g_dayNext)) return;
    g_dayNext = now + 2.0;  // held, in case a script of the game's changes it
    if (!g_daySet) {
        g_dayWas = CLOCK::GET_MILLISECONDS_PER_GAME_MINUTE();
        if (g_dayWas < 1 || g_dayWas > 600000) { g_day = 0; return util::notify("Length of a Day: the game didn't say how long one is"); }
    }
    CLOCK::_SET_MILLISECONDS_PER_GAME_MINUTE(g_day == 1 ? 60000 : std::max(1, int(float(g_dayWas) * kDayTimes[std::clamp(g_day, 0, 6)])));
    g_daySet = g_day;
}
const char* const kTintNames[] = {"Off", "Warm", "Cold", "Sepia", "Night Green", "Blood Red", "Purple Haze", "Darker"};
const uint32_t kTints[] = {0u, 0xFF8A2000u, 0x2070FF00u, 0x80582000u, 0x00FF4000u, 0xC0000000u, 0x8020C000u, 0x00000000u};
int g_tint = 0, g_tintMuch = 20, g_bars = 0;
void screenTick() {
    if (g_tint) ui::rect(0.f, 0.f, 1.f, 1.f, kTints[std::clamp(g_tint, 0, 7)] | uint32_t(std::clamp(g_tintMuch, 5, 60) * 255 / 100));
    if (!g_bars) return;
    const float h = float(g_bars) / 100.f;
    ui::rect(0.f, 0.f, 1.f, h, 0x000000FFu);
    ui::rect(0.f, 1.f - h, 1.f, h, 0x000000FFu);
}
std::vector<std::string> names(const char* const* first, size_t n) { return std::vector<std::string>(first, first + n); }
}  // namespace
// Are you on a road, or right beside one? (extras_unique.cpp: the chase and the convoy need somewhere to drive)
bool byRoad() {
    Vector3 p;
    float h = 0;
    const Vector3 c = game::coords(game::mover());
    return nearestRoad(&p, &h) && flat(p.x - c.x, p.y - c.y) < 45.f && std::fabs(p.z - c.z) < 7.f;
}

int buildDrivingMenu() {
    const int id = ui::create("Driving Extras", "nocat_driving");
    ui::get(id)
        .toggle("Drift Mode", &g_drift, "The car slides where it was going while you steer. Handbrake: even more.").noSave()
        .integer("Slide Amount", &g_driftMuch, 1, 10, 1, "%d", "How much Drift Mode slides. 10 is ice.")
        .toggle("Horn Boost", &g_boost, "Hold the horn (E or L3) to shoot forward.").noSave()
        .real("Boost Strength", &g_boostPower, 10.f, 80.f, 5.f, "%.0f", "How hard Horn Boost pushes.")
        .toggle("Cruise Control", &g_cruise, "Keeps the speed you have now. Brake to end it.", [] { cruiseChanged(); }).noSave()
        .toggle("Speed Limiter", &g_limit, "Your vehicle never goes faster than the limit below.").noSave()
        .real("Speed Limit", &g_limitKmh, 10.f, 300.f, 10.f, "%.0f km/h", "The fastest the Speed Limiter lets you go.")
        .toggle("Auto Flip", &g_autoFlip, "Back on your wheels after a second on the roof or side.")
        .toggle("Seatbelt", &g_belt, "Crashes don't throw you out of the car or off the bike.")
        .toggle("Solid Water", &g_solid, "Walk and drive on water. You can't dive while it's on.").noSave().exp()
        .action("Barrel Roll", "Rolls your car over in the air and lands it on its wheels.", [] { stunt(kRoll); })
        .action("Backflip", "Over backwards, and down on its wheels.", [] { stunt(kBack); })
        .action("Front Flip", "Over forwards, and down on its wheels.", [] { stunt(kFront); })
        .integer("Spins", &g_spins, 1, 3, 1, "%d", "How many times round. More spins go higher.")
        .action("Windows Down", "Opens every window.", [] { windows(true); })
        .action("Windows Up", "Closes them again.", [] { windows(false); })
        .toggle("High Beams", &g_beams.want, "Full beam headlights on the car you're in.", needs(kBeams, &g_beams.want, "High Beams")).noSave()
        .toggle("Interior Light", &g_cabin.want, "The light inside the car.", needs(kCabin, &g_cabin.want, "Interior Light")).noSave()
        .toggle("Boat Anchor", &g_anchor.want, "The boat you're in stays where it is.", needs(kAnchor, &g_anchor.want, "Boat Anchor")).noSave()
        .action("Throw Everyone Out", "Everybody else in your car gets out. Never Jason, Lucia or a bodyguard.", [] { kickOut(); });
    return id;
}
int buildShowMenu() {
    const int id = ui::create("Car Show & Weapons", "nocat_carshow");
    ui::get(id)
        .toggle("Rainbow Paint", &g_rainbow, "Your car goes through every colour. Its own paint comes back when it's off.").noSave()
        .real("Colour Change Every", &g_rainbowStep, 0.3f, 5.f, 0.1f, "%.1f s", "How long Rainbow Paint keeps each colour.")
        .toggle("Rainbow On Both Colours", &g_rainbowBoth, "The second colour changes too.", [] { unpaint(); })
        .list("Underglow", &g_glow, names(kGlowNames, std::size(kGlowNames)), "The game's own neons under your car, whatever it is, in any color.").noSave()
        .real("RGB Shift Time", &g_shiftTime, 1.f, 20.f, 0.5f, "%.1f s", "How long RGB Shift takes to go through every color.")
        .real("Disco Speed", &g_discoStep, 0.1f, 2.f, 0.05f, "%.2f s", "How long Disco keeps each color.")
        .toggle("Wheel Lights", &g_wheelGlow, "Lights up your wheel wells, in the underglow's color when it's on.").noSave()
        .list("Car Weapon", &g_carGun, {"None", "Machine Guns", "Cannon", "Rockets"}, "Guns on any car you drive. Hold the key below to fire.").noSave().exp()
        .list("Car Weapon Key", &g_carKey, {"Caps Lock", "E", "X", "Shift"}, "Hold it to fire. On a pad it's always L3.")
        .toggle("Fire Where You Look", &g_turret, "Fires from the roof at the middle of the screen, not straight ahead.")
        .action("Drop Mine", "Leaves a mine behind you. The next vehicle over it blows up. Ten at most.", [] { dropMine(); })
        .action("EMP Blast", "Every running vehicle within 60 m stops for 15 seconds. Not yours.", [] { emp(); });
    return id;
}
int buildMoveMenu() {
    const int id = ui::create("Getting Around", "nocat_moves");
    ui::get(id)
        .action("Grapple", "Pulls you to what you look at, up to 150 m. Best on a key: Settings > Key Bindings.", [] { grapple(); })
        .action("Skydive", "700 m up with a parachute. It opens by itself if you don't.", [] { skydive(); }).exp()
        .action("Open Parachute", "Opens one while you fall, even if you don't have any.", [] { parachute(); }).exp()
        .action("Through the Wall", "Puts you on the other side of the wall you face.", [] { throughWall(); })
        .action("Up to the Roof", "Puts you on top of the building you're in.", [] { toRoof(); })
        .action("To the Nearest Road", "You, or the car you're in, on the closest road.", [] { toRoad(); })
        .action("To Mission Target", "Next to the person or vehicle your mission marked, if it's near enough.", [] { toTarget(); }).exp()
        .toggle("Slow-Mo Aim", &g_slowAim, "Time slows down while you aim.")
        .real("Slow-Mo Aim Speed", &g_slowTo, 0.1f, 0.9f, 0.1f, "%.1fx", "How fast time runs while you aim.");
    return id;
}
int buildCrowdMenu() {
    const int id = ui::create("Crowd & Battles", "nocat_crowd");
    ui::get(id)
        .toggle("Survival", &g_waves, "Waves of armed gangs come for you, bigger each time, until you die or switch it off.").noSave()
        .list("Attackers' Skill", &g_hard, {"Easy", "Normal", "Hard"}, "How well they shoot, and how many come.")
        .action("Send Attackers", "Four armed gang members come for you.", [] { if (foesLeft() > 16) util::notify("Enough of them already"); else send(4); })
        .action("Remove Attackers", "Takes every attacker away, and ends Survival.", [] { g_waves = g_wasWaves = false; clearFoes(); })
        .toggle("Street War", &g_war, "The people around you split into two sides and fight each other.", [] { if (g_war) g_crowd = 0; }).noSave()
        .list("Everyone Near You", &g_crowd, names(kCrowdNames, 6), "What the people on foot around you do.", [] { if (g_crowd) g_war = false; }).noSave()
        .action("Air Strike", "Nine bombs across the spot you look at, two seconds later. 30 to 400 m away.", [] { airStrike(); })
        .toggle("Slippery Roads", &g_ice, "Every car near you slides as if on ice. Not yours: that's Drift Mode.").noSave();
    return id;
}
int buildTimeMenu() {
    const int id = ui::create("Time & Screen", "nocat_time");
    ui::get(id)
        .list("Length of a Day", &g_day, names(kDayNames, 7), "How fast the game's clock runs. Real Time: a minute is a minute.",
              [] { if (g_day && (!need(kDaySet, "Length of a Day") || !need(kDayGet, "Length of a Day"))) g_day = 0; }).noSave()
        .action("Match Your PC's Clock", "Sets the game to the time it is where you are.", [] {
            SYSTEMTIME t;
            GetLocalTime(&t);
            CLOCK::SET_CLOCK_TIME(t.wHour, t.wMinute, t.wSecond, FALSE);
        })
        .list("Screen Tint", &g_tint, names(kTintNames, 8), "A colour over the whole picture, drawn by the menu.").noSave()
        .integer("Tint Strength", &g_tintMuch, 5, 60, 5, "%d%%", "How strong Screen Tint is.")
        .integer("Cinema Bars", &g_bars, 0, 20, 2, "%d%%", "Black bars above and below, as in a film. 0 is none.").noSave();
    return id;
}

void tick(double now) {
    static double s_last = 0;
    const float dt = float(std::clamp(now - s_last, 0.0, 0.1));
    s_last = now;
    if (g_tint || g_bars) screenTick();
    if (g_day || g_daySet) dayTick(now);
    bool held = false;
    for (const Held* h : kHeld) held = held || h->want || h->on.valid();
    const bool drive = g_drift || g_boost || g_cruise || g_limit || g_autoFlip, paint = g_rainbow || g_painted.v.valid();
    const bool crowd = g_war || g_everyArmed || g_crowd || g_crowdSet || !g_armed.empty(), foes = g_waves || g_wasWaves || !g_foes.empty();
    const bool belt = g_belt || g_beltPed.valid(), inside = drive || held || paint || g_glow || g_wheelGlow || g_neon.on || g_arch.on || g_carGun || belt;
    if (!inside && !crowd && !foes && !g_solid && !g_pad.valid() && !g_ice && g_icy.empty() && !g_slowAim && !g_slowHeld && !g_stunt.v.valid() &&
        !g_rope.on && !g_dive.on && g_bombs.empty() && g_mines.empty() && g_dead.empty()) return;  // all off: not one native
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (foes) foeTick(now, me);  // ends Survival when you die
    foeHud();
    if (g_rope.on) ropeTick(now, me);
    if (g_dive.on) diveTick(now, me);
    if (g_slowAim || g_slowHeld) slowTick(now);
    if (crowd) crowdTick(now, me);
    if (!g_bombs.empty()) bombTick(now, me);
    if (!g_mines.empty()) mineTick(now);
    if (!g_dead.empty()) empTick(now);
    if (g_stunt.v.valid()) stuntTick(now);
    if (g_ice || !g_icy.empty()) iceTick(now);
    if (g_solid || g_pad.valid()) solidTick(now, me);
    if (!inside) return;
    if (belt && alive(me)) beltTick(now, me);
    const Vehicle v = game::vehicle();
    const Vehicle car = alive(me) && game::exists(v) && yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) ? v : Vehicle{};
    if (drive) driveTick(now, dt, car);
    if (held) for (Held* h : kHeld) heldTick(*h, car);
    if (paint) paintTick(now, car);
    neonTick(now, car);
    if (g_carGun) carGunTick(now, car, me);
}

void off() {
    letCrowdGo();  // first: it looks at what they were told to do
    g_drift = g_boost = g_cruise = g_limit = g_autoFlip = g_belt = g_solid = g_rainbow = g_ice = g_slowAim = false;
    g_everyArmed = g_war = g_waves = g_wasWaves = false;
    g_wheelGlow = false;
    if (g_neon.on && game::exists(g_neon.v)) neon::restore(g_neon.v);
    unfit(g_neon);
    unfit(g_arch);
    g_glow = g_carGun = g_crowd = g_crowdSet = g_day = g_tint = g_bars = 0;
    for (Held* h : kHeld) { h->want = false; heldTick(*h, Vehicle{}); }
    unpaint();
    if (g_beltPed.valid()) unbelt();
    if (!g_padMaking) padGone();  // else the job that makes it takes it away
    if (g_stunt.v.valid()) stuntEnd();
    ropeOff();
    if (g_dive.on) {  // in the middle of a dive: nothing opens the parachute any more, so you're set down first
        const Ped p = g_dive.p;
        const int state = alive(p) ? chute(p) : 0;
        float z = 0;
        if (alive(p) && p == game::me() && state != 1 && state != 2 && yes(ENTITY::IS_ENTITY_IN_AIR(p)) && game::groundZ(game::coords(p), &z)) {
            const Vector3 c = game::coords(p);
            game::teleport(p, vec(c.x, c.y, z + 1.f));
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
            ENTITY::SET_ENTITY_VELOCITY(p, vec(0, 0, 0));
        }
        diveOff();
    }
    disarm();
    clearFoes();
    empBack();
    g_mines.clear();
    g_bombs.clear();
    g_bombNext = 0;
    g_icy.clear();
    g_mySlide = Slide{};
    if (g_slowHeld) { MISC::SET_TIME_SCALE(1.0f); g_slowHeld = false; }
    if (g_daySet) dayTick(util::now());
}

// What the game itself says about a row. Windows, High Beams, Interior Light, the drawn lights, the tint and the bars can't be asked.
bool check(const char* label, std::string* what) {
    const Ped me = game::me();
    if (!label || !what || !game::exists(me)) return false;
    const std::string s = label;
    const auto any = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (s == c) return true; return false; };
    const auto sideways = [](const Vehicle& v) {  // degrees between the way it goes and the way it points; -1 standing
        const Vector3 w = velocity(v), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
        return flat(w.x, w.y) < 3.f ? -1.f : std::fabs(std::remainder(std::atan2(w.y, w.x) - std::atan2(f.y, f.x), kTurn)) * 180.f / kPi;
    };
    const Vehicle car = game::vehicle();
    const bool in = game::exists(car);
    if (any({"Drift Mode", "Slide Amount"})) {
        if (!in) return false;
        *what = util::fmt("%.1f m/s, sideways by %.0f degrees", ENTITY::GET_ENTITY_SPEED(car), std::max(0.f, sideways(car)));
    } else if (s == "Slippery Roads") {
        int n = 0;
        float most = 0, sum = 0;
        for (const Vehicle& c : cars(game::coords(me), 70.f, 24)) {
            const float a = sideways(c);
            if (a < 0.f || a > 120.f) continue;  // standing, or backing up
            ++n;
            sum += a;
            most = std::max(most, a);
        }
        if (!n) return false;
        *what = util::fmt("%d moving cars near you, sideways by %.0f degrees on average, %.0f at most", n, sum / float(n), most);
    } else if (any({"Horn Boost", "Boost Strength", "Cruise Control", "Speed Limiter", "Speed Limit"})) {
        if (!in) return false;
        *what = util::fmt("%.0f km/h", ENTITY::GET_ENTITY_SPEED(car) * 3.6f);
    } else if (any({"Auto Flip", "Barrel Roll", "Backflip"})) {
        if (!in) return false;
        *what = util::fmt("upright %.2f (1 is on its wheels), %s", ENTITY::GET_ENTITY_UPRIGHT_VALUE(car), yes(ENTITY::IS_ENTITY_IN_AIR(car)) ? "in the air" : "on the ground");
    } else if (s == "Seatbelt") {
        *what = yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) ? "in a vehicle" : "not in a vehicle";
    } else if (s == "Solid Water") {
        const Entity e = in ? Entity(car) : Entity(me);
        float water = 0;
        const bool w = waterAt(game::coords(e), &water);
        *what = util::fmt("%s, %s, %s", w ? util::fmt("%.2f m above the water", game::coords(e).z - water).c_str() : "no water here",
                          yes(ENTITY::IS_ENTITY_IN_WATER(e)) ? "in the water" : "not in the water", yes(PED::IS_PED_SWIMMING(me)) ? "swimming" : "not swimming");
    } else if (s == "Burnout") {
        if (!in) return false;
        *what = yes(VEHICLE::IS_VEHICLE_IN_BURNOUT(car)) ? "in a burnout" : "not in a burnout";
    } else if (s == "Boat Anchor") {
        if (!in || !isBoat(car)) return false;
        *what = util::fmt("the boat does %.1f m/s", ENTITY::GET_ENTITY_SPEED(car));
    } else if (s == "Throw Everyone Out") {
        if (!in) return false;
        *what = util::fmt("%d passengers", VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(car));
    } else if (any({"Rainbow Paint", "Colour Change Every", "Rainbow On Both Colours"})) {
        const int64_t item = in ? vshop::readSlot(car, kMainPaint) : -1;
        uint8_t r = 0, g = 0, b = 0;
        if (item < 0) return false;
        *what = item && vmods::itemColour(uint32_t(item), &r, &g, &b) ? util::fmt("paint %08X (%d, %d, %d)", uint32_t(item), r, g, b) : util::fmt("paint %08X", uint32_t(item));
    } else if (any({"Car Weapon", "Fire Where You Look"})) {
        if (!g_carHas || !game::nativeOk(kImpact)) return false;
        *what = util::fmt("where the last shot went: bullet %s, blast %s", yes(MISC::HAS_BULLET_IMPACTED_IN_AREA(g_carHit, 3.f, FALSE, FALSE)) ? "yes" : "no",
                          yes(FIRE::IS_EXPLOSION_IN_SPHERE(-1, g_carHit, 8.f)) ? "yes" : "no");  // GUESS: -1 is any kind, as in GTA V
    } else if (s == "Drop Mine" || s == "Air Strike") {
        const bool mine = s == "Drop Mine";
        if (!(mine ? g_mined : g_struck)) return false;
        *what = yes(FIRE::IS_EXPLOSION_IN_SPHERE(mine ? 0 : 2, mine ? g_lastMine : g_strikeAt, mine ? 5.f : 30.f)) ? "explosion there" : "no explosion there";
    } else if (s == "EMP Blast") {
        int n = 0, moving = 0;
        for (const Vehicle& v : cars(game::coords(me), 60.f, 40))
            if (game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1))) { ++n; moving += ENTITY::GET_ENTITY_SPEED(v) > 1.f; }
        *what = util::fmt("%d cars with a driver near you, %d moving", n, moving);
    } else if (any({"Grapple", "Through the Wall", "Up to the Roof", "To the Nearest Road"})) {
        const Entity e = game::mover();
        const Vector3 c = game::coords(e);
        Vector3 road;
        float h = 0;
        *what = util::fmt("at %.1f %.1f %.1f, %.1f m above ground", c.x, c.y, c.z, ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(e, TRUE));
        if (s == "To the Nearest Road" && nearestRoad(&road, &h)) *what += util::fmt(", %.1f m from the road", flat(road.x - c.x, road.y - c.y));
    } else if (any({"Skydive", "Open Parachute"})) {
        *what = util::fmt("parachute state %d, %.0f m above ground, %s", chute(me), ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, TRUE), yes(ENTITY::IS_ENTITY_IN_AIR(me)) ? "in the air" : "down");
    } else if (s == "To Mission Target") {
        const Entity e = target();
        *what = e.valid() ? util::fmt("the marked one is %.1f m away", game::dist(game::coords(e), game::coords(me))) : "nobody near is marked";
    } else if (any({"Slow-Mo Aim", "Slow-Mo Aim Speed"})) {
        if (!g_slowAim) return false;  // measured only while it's on
        *what = util::fmt("%.2f game seconds a second, aiming: %s", g_rate, engine::world::playerAiming() ? "yes" : "no");
    } else if (any({"Survival", "Send Attackers", "Remove Attackers", "Attackers' Skill"})) {
        int there = 0, up = 0, after = 0;
        for (const Foe& f : g_foes) {
            if (!game::exists(f.p)) continue;
            ++there;
            if (engine::ped::isKilled(toHandle(f.p))) continue;
            ++up;
            after += yes(PED::IS_PED_IN_COMBAT(f.p, me));
        }
        *what = util::fmt("%d attackers in the world, %d alive, %d fighting you", there, up, after);
    } else if (any({"Street War", "Everyone Armed", "Crowd Guns", "Everyone Near You"})) {
        int n = 0, guns = 0, after = 0, told = 0;
        for (const Ped& p : people(60.f, 40, false)) {
            ++n;
            guns += hasGun(p);
            told += yes(PED::_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p));
            after += engine::ped::currentTarget(toHandle(p)).valid();
        }
        *what = util::fmt("%d people near you: %d with a gun out, %d after someone, %d under orders", n, guns, after, told);
    } else if (s == "Length of a Day") {
        if (!game::nativeOk(kDayGet)) return false;
        *what = util::fmt("%d ms a game minute", CLOCK::GET_MILLISECONDS_PER_GAME_MINUTE());
    } else if (s == "Match Your PC's Clock") {
        *what = util::fmt("%02d:%02d", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES());
    } else {
        return false;
    }
    return true;
}
std::string neonCost() {
    const std::string s = util::fmt("%.3f ms a frame, worst %.2f ms", g_neonTicks ? 1000.0 * g_neonCost / g_neonTicks : 0.0, 1000.0 * g_neonWorst);
    g_neonCost = g_neonWorst = 0;
    g_neonTicks = 0;
    return s;
}
}  // namespace nocat::extrasm
