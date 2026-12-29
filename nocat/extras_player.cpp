// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Player Extras and Gun Extras: a jetpack, a few looks for you, and four guns that do something where the shot lands.
// Nothing here leaves the game changed: what a switch set is put back once when it goes off, when you become someone else, or by off().
#include "kerosene.h"
#include <cmath>
#include <cstring>

namespace nocat::extrasp {
int buildPlayerMenu();
int buildWeaponMenu();
void tick(double now);
void off();
bool check(const char* label, std::string* what);
void testRise(bool on);  // test builds: as if Space were held (Jetpack)
void testUp(bool on);  // test builds: as if X were held (Ragdoll Now)
void testPush(float x, float y);  // test builds: as if the left stick were held (Ragdoll Steering)
void ragdollRows(bool** steer, int** push);  // ported_feel's test
void testShot();         // test builds: as if you had just shot, at the crosshair

namespace {
using game::vec;
constexpr float kFeet = 1.0f;  // a ped's position is about 1 m above its soles

float len2(float x, float y) { return std::sqrt(x * x + y * y); }
float towards(float from, float to, float most) { return from + std::clamp(to - from, -most, most); }
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR, in the world
bool alive(const Ped& p) { return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p); }

// A refusal, said once every two seconds however fast you shoot.
void refuse(const char* text) {
    static double s_next = 0;
    if (util::now() < s_next) return;
    s_next = util::now() + 2.0;
    util::toast("%s", text);
}

// ---- a line through the world, with which way the surface faces ----
struct Hit { Vector3 at, normal; Entity e; };
bool cast(const Vector3& from, const Vector3& to, const Entity& ignore, Hit* out) {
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
// Metres of air under your feet; `most` when there's no floor that near.
float airBelow(const Ped& p, const Vector3& at, float most) {
    Hit h;
    return cast(at, vec(at.x, at.y, at.z - kFeet - most), p, &h) ? std::max(0.f, at.z - h.at.z - kFeet) : most;
}

// ---- no damage while something here needs it: the flight and Ragdoll Now share it ----
enum { kFlight = 1, kRagdoll = 2 };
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

// ---- Ragdoll Now ----
// SET_PED_TO_RAGDOLL is gone from this game; _REQUEST_RAGDOLL_FOR_PED took its place (its number, its block and the "relax" kind are from
// VISE's notes, MIT). You go limp at once, lose no health, and the game gets you up with its own animation when the least time is over.
// It's asked for in short ones, again and again until X or Space (or Ragdoll Time is over).
// The knockout task used before (0.6 to 0.9) left you lying there for good.
int g_lieFor = 6;  // seconds
bool goLimp(const Ped& p) {
    alignas(16) uint32_t ask[32] = {0x4349E22Bu, 700, 900};  // relax, at least and at most ms
    return (vh::invoke<BOOL>(0x54B629567F80CD9Aull, p, ask) & 0xFF) != 0;
}
bool g_testUp = false;
struct Down { bool on = false, rise = false; Ped ped; int health = 0; double from = 0, again = 0, limp = 0; bool held = true; double riseAt = 0, nudge = 0; } g_down;
// The sure way up, and Ragdoll Steering: RagdollControl by FunniMonki, f7c8491 (MIT, licenses/ported/feel.txt).
void standNow(const Ped& p) {
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);  // ends the ragdoll that runs
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    if (!player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
}
struct Stand { Ped ped; double until = 0, next = 0; } g_stand;  // Get Up: asked again for a moment while you still lie there
void standTick(double now) {
    if (g_stand.until <= 0) return;
    if (now >= g_stand.until || !alive(g_stand.ped)) { g_stand = Stand{}; return; }
    if (now < g_stand.next) return;
    g_stand.next = now + 0.35;
    if (PED::IS_PED_RAGDOLL(g_stand.ped)) standNow(g_stand.ped);
}
void getUp() {
    if (!g_down.on) return;
    if (alive(g_down.ped) && ENTITY::GET_ENTITY_HEALTH(g_down.ped) < g_down.health) ENTITY::SET_ENTITY_HEALTH(g_down.ped, g_down.health, Entity{}, FALSE, FALSE);
    unshield(g_down.ped, kRagdoll);
    g_down = Down{};
}
bool upButton() {  // X on a DualSense, A on an Xbox pad, Space
    if (ui::isOpen() || ui::textInputActive()) return false;
    util::Pad pad{};
    return g_testUp || ui::keyDown(VK_SPACE) || (util::padState(&pad) && (pad.buttons & 0x1000));
}
void downTick(double now) {
    if (!g_down.on) return;
    const bool press = upButton(), fresh = press && !g_down.held;  // the press that chose the row doesn't count
    g_down.held = press || ui::isOpen();
    if (PED::IS_PED_RAGDOLL(g_down.ped)) g_down.limp = now;
    const bool sooner = fresh && g_down.rise;  // pressed again: up at once
    if (!g_down.rise && (fresh || now >= g_down.from + g_lieFor)) g_down.rise = true, g_down.riseAt = now;
    if (!g_down.rise && now >= g_down.again) goLimp(g_down.ped), g_down.again = now + 0.4;
    if (ENTITY::GET_ENTITY_HEALTH(g_down.ped) < g_down.health) ENTITY::SET_ENTITY_HEALTH(g_down.ped, g_down.health, Entity{}, FALSE, FALSE);
    // The game gets you up by itself. Still limp long after: the sure way, not in the middle of a fall unless that never ends.
    if (g_down.rise && g_down.limp >= now && now >= g_down.nudge &&
        (sooner || now > g_down.riseAt + 8.0 || (now > g_down.riseAt + 2.5 && std::fabs(velocity(g_down.ped).z) < 1.5f))) {
        g_down.nudge = now + 0.35;
        standNow(g_down.ped);
    }
    if (g_down.rise && now >= g_down.limp + 1.5) getUp();
    else shield(g_down.ped, kRagdoll);
}

// ---- Jetpack ----
// Pushes and speeds don't hold a ped in this game's air (in game a push swung it between +17 and -23 m/s), so while you fly you're
// held still and moved frame by frame, as Noclip does, along a path worked out here: thrust, gravity, walls, floors and the landing.
constexpr float kTouch = 4.0f;  // the speed you touch down at
constexpr float kBrake = 45.f, kCeiling = 1500.f, kFall = 45.f;
constexpr int kStayUp = 0x3FFFF & ~(1 << 12);  // every cause of falling over, as No Ragdoll blocks them
bool g_jet = false, g_testRise = false;
float g_jetSpeed = 12.f;
struct Flight {
    bool on = false, jet = false, landed = false;
    Ped ped;
    Vector3 at, v, last;  // where you are on the path, how fast, and where the game says that is
    float shift = 0;      // the game's answer over the place asked for, up and down
    double until = 0;     // still protected for a moment after the landing
} F;

struct Stick { float x = 0, y = 0; bool rise = false; };  // x: right, y: forward
Stick input() {
    Stick s;
    s.rise = g_testRise;
    if (!ui::textInputActive()) {
        s.x = (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
        s.y = (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
        s.rise = s.rise || ui::keyDown(VK_SPACE);
    }
    util::Pad pad;
    if (!ui::isOpen() && util::padState(&pad)) {
        const float lx = float(pad.lx) / 32767.f, ly = float(pad.ly) / 32767.f;
        if (len2(lx, ly) > 0.2f) { s.x += lx; s.y += ly; }
        s.rise = s.rise || (pad.buttons & 0x4000);  // X / Square
    }
    const float l = len2(s.x, s.y);
    if (l > 1.f) { s.x /= l; s.y /= l; }
    return s;
}

void hold(const Ped& p) {
    shield(p, kFlight);
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, FALSE);
    PED::SET_RAGDOLL_BLOCKING_FLAGS(p, kStayUp);
}
void flightEnd() {
    if (!F.on) return;
    if (game::exists(F.ped)) {
        if (!F.landed && !player::state().freeze && !noclip::active()) ENTITY::FREEZE_ENTITY_POSITION(F.ped, FALSE);
        if (!player::state().noRagdoll) {
            PED::SET_PED_CAN_RAGDOLL(F.ped, TRUE);
            PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(F.ped, TRUE);
            PED::CLEAR_RAGDOLL_BLOCKING_FLAGS(F.ped, Hash(kStayUp));
        }
    }
    unshield(F.ped, kFlight);
    F = Flight{};
}
// Something else has you: let go at once.
bool taken(const Ped& p) {
    return g_down.on || noclip::active() || freecam::active() || player::state().freeze || teleport::busy() || PED::IS_PED_IN_ANY_VEHICLE(p, TRUE, FALSE, FALSE) ||
           PED::IS_PED_SWIMMING(p) || PED::IS_PED_CLIMBING(p);
}
// Super Jump steers the same flight its own way, so only one of them runs.
void jetChanged() {
    player::State& s = player::state();
    if (!g_jet || !s.superJump) return;
    const player::State before = s;
    s.superJump = false;
    player::applyOffs(before);
    util::notify("Super Jump off: the Jetpack uses the same key");
}

void flightBegin(const Ped& p, bool jet, const Vector3& at) {
    const Vector3 v = velocity(p);
    F = Flight{};
    F.on = true;
    F.jet = jet;
    F.ped = p;
    F.at = F.last = at;
    F.v = vec(std::clamp(v.x, -15.f, 15.f), std::clamp(v.y, -15.f, 15.f), std::clamp(v.z, -kFall, 8.f));
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);  // no falling pose
    hold(p);
}
// How far you can go that way before something solid, up to `want`; three lines: shins, chest and head.
float room(const Ped& p, const Vector3& at, float dx, float dy, float want) {
    float left = want;
    for (float h : {-0.7f, 0.f, 0.6f}) {
        Hit hit;
        const Vector3 a = vec(at.x, at.y, at.z + h), b = vec(at.x + dx * (want + 0.45f), at.y + dy * (want + 0.45f), at.z + h);
        if (cast(a, b, p, &hit)) left = std::min(left, std::max(0.f, len2(hit.at.x - at.x, hit.at.y - at.y) - 0.45f));
    }
    return left;
}
void flightTick(const Ped& p, double now, float dt) {
    if (g_jet && player::state().superJump) {
        g_jet = false;
        util::notify("Jetpack off: Super Jump is on");
    }
    if (!F.on && !g_jet) return;
    if (taken(p)) { flightEnd(); return; }
    const Stick in = input();
    const Vector3 here = game::coords(p);
    if (F.on && F.landed) {  // on your feet again
        if (now >= F.until) flightEnd();
        if (!(g_jet && in.rise)) return;
        flightEnd();
    }
    if (!F.on) {
        if (g_jet && in.rise) flightBegin(p, true, here);
        else return;
    }
    if (game::dist(here, F.last) > 3.f) { F.at = here; F.v = vec(0, 0, 0); F.shift = 0; }  // a teleport: go on from there
    if (!g_jet && F.jet) F.jet = false;                                                    // switched off up there: just the fall and a soft landing
    if (dt <= 0.f) return;
    hold(p);
    if (g_jet) pads::blockKey(VK_SPACE);  // no parachute and no ledge grab on the same key

    Vector3 at = F.at, v = F.v;
    const bool rise = g_jet && in.rise && at.z < kCeiling;
    const float most = std::max(4.f, g_jetSpeed);
    if (rise) v.z = towards(v.z, most * 0.7f, (v.z < 0.f ? 40.f : 18.f) * dt);
    else v.z = std::max(v.z - 9.81f * dt, -kFall);
    const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float yaw = game::rotIsDegrees() ? r.z * 0.01745329252f : r.z, c = std::cos(yaw), s = std::sin(yaw);
    if (F.jet) {
        const bool steer = in.x != 0.f || in.y != 0.f;
        const float gain = (steer ? 25.f : rise ? 12.f : 3.f) * dt;
        v.x = towards(v.x, (c * in.x - s * in.y) * most, gain);
        v.y = towards(v.y, (s * in.x + c * in.y) * most, gain);
        if (steer) ENTITY::SET_ENTITY_HEADING(p, yaw);
    }
    // walls: each way on its own, so you slide along them
    float dx = v.x * dt, dy = v.y * dt, dz = v.z * dt;
    if (std::fabs(dx) > 0.0001f) { const float d = room(p, at, dx > 0 ? 1.f : -1.f, 0, std::fabs(dx)); if (d < std::fabs(dx)) { dx = dx > 0 ? d : -d; v.x = 0; } }
    if (std::fabs(dy) > 0.0001f) { const float d = room(p, vec(at.x + dx, at.y, at.z), 0, dy > 0 ? 1.f : -1.f, std::fabs(dy)); if (d < std::fabs(dy)) { dy = dy > 0 ? d : -d; v.y = 0; } }
    at.x += dx;
    at.y += dy;
    bool down = false;
    if (dz > 0.f) {
        Hit h;
        if (cast(at, vec(at.x, at.y, at.z + 1.0f + dz), p, &h)) { dz = std::max(0.f, h.at.z - at.z - 1.0f); v.z = 0.f; }
    } else {
        const float stop = v.z * v.z / (2.f * kBrake), left = airBelow(p, at, stop + 3.f);
        const float fastest = std::sqrt(kTouch * kTouch + 2.f * kBrake * std::max(0.f, left - 0.4f));  // what still stops by the floor
        if (-v.z > fastest) { v.z = -fastest; dz = v.z * dt; }
        if (left <= -dz + 0.03f) { dz = -left; down = true; }
    }
    at.z += dz;
    ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    game::teleport(p, vec(at.x, at.y, at.z - F.shift));
    F.last = game::coords(p);
    const float off = F.last.z - at.z;  // the place the game gives back can sit a little higher or lower than asked
    if (std::fabs(off) > 0.02f && std::fabs(off) < 1.5f) F.shift += off;
    F.at = at;
    F.v = v;
    if (!down) return;
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(p, vec(std::clamp(v.x, -4.f, 4.f), std::clamp(v.y, -4.f, 4.f), 0.f));
    F.landed = true;
    F.until = now + 1.0;
}
// Switched off for good in mid-air: you're set down on the floor below, as nothing will slow the fall any more.
void setDown() {
    if (!F.on) return;
    const Ped p = F.ped;
    if (alive(p) && p == game::me() && !F.landed && !taken(p)) {
        const Vector3 at = game::coords(p);
        const float left = airBelow(p, at, 2000.f);
        if (left > 0.5f && left < 2000.f) game::teleport(p, vec(at.x, at.y, at.z - left));
    }
    flightEnd();
}

// ---- how you look and feel: Drunk, Soaked, Ghost Look ----
int g_drunk = 0, g_seeThrough = 60;
bool g_soaked = false, g_ghost = false;
struct Applied { Ped ped; int drunk = 0, alpha = 255; bool wet = false; double next = 0; } g_look;

void lookTick(const Ped& p, double now) {
    Applied& a = g_look;
    const int alpha = g_ghost ? 255 - g_seeThrough * 255 / 100 : 255;
    if (g_soaked) PED::SET_PED_WETNESS_ENABLED_THIS_FRAME(p);
    const bool again = now >= a.next;  // the game's scripts set these back: again twice a second
    if (again) a.next = now + 0.5;
    if (g_drunk != a.drunk || (g_drunk && again)) {
        PED::_SET_PED_DRUNKNESS(p, g_drunk ? TRUE : FALSE, float(g_drunk) / 100.f);
        a.drunk = g_drunk;
    }
    if (g_soaked != a.wet || (g_soaked && again)) {
        if (g_soaked) {
            PED::SET_PED_WETNESS_HEIGHT(p, 2.0f);
            PED::_SET_PED_WETNESS_AMOUNT(p, 1.0f);
        } else {
            PED::CLEAR_PED_WETNESS(p);
        }
        a.wet = g_soaked;
    }
    if (!noclip::active() && (alpha != a.alpha || (alpha != 255 && again))) {  // Noclip has its own see-through, and undoes it itself
        if (alpha == 255) ENTITY::RESET_ENTITY_ALPHA(p);
        else ENTITY::SET_ENTITY_ALPHA(p, alpha, FALSE);
        a.alpha = alpha;
    }
}
void lookUndo() {
    const Applied a = g_look;
    g_look = Applied{};
    g_look.ped = a.ped;
    if (!game::exists(a.ped)) return;
    if (a.drunk) PED::_SET_PED_DRUNKNESS(a.ped, FALSE, 0.f);
    if (a.wet) PED::CLEAR_PED_WETNESS(a.ped);
    if (a.alpha != 255 && !noclip::active()) ENTITY::RESET_ENTITY_ALPHA(a.ped);
}
void cleanUp() {
    const Ped p = game::me();
    if (!alive(p)) return util::notify("Can't clean up right now");
    PED::CLEAR_PED_BLOOD_DAMAGE(p);
    PED::CLEAR_PED_ENV_DIRT(p);
    PED::SET_PED_SWEAT(p, 0.f);
    if (!g_soaked) PED::CLEAR_PED_WETNESS(p);
    util::notify(g_soaked ? "Cleaned up (still wet: Soaked is on)" : "Cleaned up");
}
void ragdollNow() {
    const Ped p = game::me();
    if (!alive(p) || g_down.on) return;
    if (player::state().noRagdoll) return util::notify("Turn No Ragdoll off first");
    if (!PED::IS_PED_ON_FOOT(p)) return util::notify("Get out of the vehicle first");
    if (F.on || taken(p)) return util::notify("Can't fall over right now");
    g_down.on = true;
    g_down.ped = p;
    g_down.health = ENTITY::GET_ENTITY_HEALTH(p);
    g_down.from = util::now();
    g_down.again = g_down.from + 0.4;
    g_down.limp = g_down.from;
    shield(p, kRagdoll);
    PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    if (!goLimp(p)) { getUp(); return util::notify("Can't fall over right now"); }
    util::notify("%s to get up", ui::usingPad() ? ui::padButtonName(0x1000).c_str() : "Space");
}

void getUpNow() {  // from any fall
    const Ped p = game::me();
    if (!alive(p)) return;
    if (!PED::IS_PED_ON_FOOT(p) && !PED::IS_PED_RAGDOLL(p)) return util::notify("You're not on the ground");
    if (F.on || noclip::active() || freecam::active() || teleport::busy()) return util::notify("Can't get up right now");
    const double now = util::now();
    if (g_down.on) g_down.rise = true, g_down.riseAt = now, g_down.nudge = now + 0.35;
    standNow(p);
    g_stand.ped = p;
    g_stand.until = now + 1.5;
    g_stand.next = now + 0.35;
}
bool g_ragSteer = false;
int g_ragPush = 10;
float g_testX = 0, g_testY = 0;
void steerTick(const Ped& me, float dt) {
    if (!g_ragSteer || ui::isOpen() || !PED::IS_PED_RAGDOLL(me)) return;
    float x = g_testX, y = g_testY;
    if (!ui::textInputActive()) {
        x += (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
        y += (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
    }
    util::Pad pad{};
    if (util::padState(&pad)) x += float(pad.lx) / 32767.f, y += float(pad.ly) / 32767.f;
    x = std::clamp(x, -1.f, 1.f);
    y = std::clamp(y, -1.f, 1.f);
    if (len2(x, y) < 0.2f) return;
    const float yaw = CAM::GET_GAMEPLAY_CAM_ROT(2).z * (game::rotIsDegrees() ? 0.01745329252f : 1.f), k = float(g_ragPush) * dt;
    const float fx = -std::sin(yaw) * y + std::cos(yaw) * x, fy = std::cos(yaw) * y + std::sin(yaw) * x;
    ENTITY::APPLY_FORCE_TO_ENTITY(me, 1, vec(fx * k, fy * k, 0.f), vec(0.f, 0.f, 0.f), 0, FALSE, TRUE, TRUE, FALSE, TRUE);
}

// ---- the guns ----
enum Gun { kNone, kTeleport, kNuke, kDelete, kHeal };
bool g_tp = false, g_nuke = false, g_delete = false, g_heal = false;
int g_range = 300;
Entity g_lastHit;  // what the last shot met, for check()
Vector3 g_lastAt;
bool g_haveLast = false;
Gun gun() { return g_tp ? kTeleport : g_nuke ? kNuke : g_delete ? kDelete : g_heal ? kHeal : kNone; }
// One at a time: a shot does one thing.
void only(bool* on) {
    g_haveLast = false;
    if (!*on) return;
    for (bool* b : {&g_tp, &g_nuke, &g_delete, &g_heal}) if (b != on) *b = false;
}

// Where the crosshair's line lands, from beside you on (not a post behind you), through you and your own vehicle.
bool shotAt(const Ped& me, float range, Hit* out) {
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), c = game::coords(me);
    float t = std::max(0.f, (c.x - cam.x) * d.x + (c.y - cam.y) * d.y + (c.z - cam.z) * d.z);
    const Vehicle mine = game::vehicle();
    const float end = t + range;
    const Vector3 to = vec(cam.x + d.x * end, cam.y + d.y * end, cam.z + d.z * end);
    for (int i = 0; i < 6 && t < end; ++i) {
        if (!cast(vec(cam.x + d.x * t, cam.y + d.y * t, cam.z + d.z * t), to, mine.valid() ? mine : me, out)) return false;
        if (out->e != me && !(mine.valid() && out->e == mine)) return true;
        t = game::dist(cam, out->at) + 0.3f;
    }
    return false;
}

bool movingCar(const Entity& e) { return game::exists(e) && ENTITY::IS_ENTITY_A_VEHICLE(e) && ENTITY::GET_ENTITY_SPEED(e) > 1.f; }
// Where to stand for a shot that landed at h. Null: fine, else why not.
const char* standAt(const Ped& me, const Hit& h, Vector3* out) {
    if (movingCar(h.e)) return "Teleport Gun: that vehicle is moving";
    Vector3 feet = h.at;
    const bool someone = game::isPed(h.e);
    if (h.normal.z < 0.6f || someone) {  // a wall, a ceiling or a person: a step back from it, then the floor below
        float nx = h.normal.x, ny = h.normal.y, l = len2(nx, ny);
        if (l < 0.2f || someone) {
            const Vector3 c = game::coords(me);
            nx = c.x - h.at.x;
            ny = c.y - h.at.y;
            l = len2(nx, ny);
        }
        const float back = someone ? 0.9f : 0.6f, k = l > 0.01f ? back / l : 0.f;
        const Vector3 off = vec(h.at.x + nx * k, h.at.y + ny * k, h.at.z + (h.normal.z < -0.6f ? -0.3f : 0.1f));
        Hit floor;
        if (!cast(off, vec(off.x, off.y, off.z - 300.f), me, &floor) || floor.normal.z < 0.6f) return "Teleport Gun: nothing to stand on there";
        if (movingCar(floor.e)) return "Teleport Gun: that vehicle is moving";
        feet = floor.at;
    }
    for (const Vector3& side : {vec(1, 0, 0), vec(-1, 0, 0), vec(0, 1, 0), vec(0, -1, 0)}) {  // shoulders clear of the walls
        Hit wall;
        const Vector3 c = vec(feet.x, feet.y, feet.z + 1.f);
        if (!cast(c, vec(c.x + side.x * 0.4f, c.y + side.y * 0.4f, c.z), me, &wall)) continue;
        const float push = 0.4f - std::min(0.4f, game::dist(c, wall.at));
        feet.x -= side.x * push;
        feet.y -= side.y * push;
    }
    Hit roof;
    if (cast(vec(feet.x, feet.y, feet.z + 0.3f), vec(feet.x, feet.y, feet.z + 1.9f), me, &roof)) return "Teleport Gun: no room to stand there";
    *out = vec(feet.x, feet.y, feet.z + kFeet);
    return nullptr;
}
void teleportShot(const Ped& me, const Hit& h) {
    if (!PED::IS_PED_ON_FOOT(me)) return refuse("Teleport Gun: get out of the vehicle first");
    if (teleport::busy()) return;
    Vector3 to;
    if (const char* why = standAt(me, h, &to)) return refuse(why);
    bookmarks::rememberSpot();  // Undo Last Teleport brings you back
    game::teleport(me, to);
    ENTITY::SET_ENTITY_VELOCITY(me, vec(0, 0, 0));
}

void nukeShot(const Ped& me, const Hit& h) {
    const float d = game::dist(game::coords(me), h.at);
    if (d < 15.f) return refuse("Nuke Gun: too close to you (15 m)");
    // Bigger the farther away it is, so the edge of it stays away from you.
    const float size = std::clamp(d / 8.f, 2.f, 6.f), ring = std::clamp(d * 0.25f, 4.f, 10.f);
    const Vector3 c = vec(h.at.x + h.normal.x * 0.3f, h.at.y + h.normal.y * 0.3f, h.at.z + h.normal.z * 0.3f);
    FIRE::ADD_EXPLOSION(c, 2, size, TRUE, FALSE, 2.0f);
    for (int i = 0; i < 6; ++i) {
        const float a = 6.2831853f * float(i) / 6.f;
        FIRE::ADD_EXPLOSION(vec(c.x + ring * std::cos(a), c.y + ring * std::sin(a), c.z + 0.5f), 2, size * 0.5f, FALSE, FALSE, 0.f);
    }
}

// You, Jason or Lucia. With the other one's ped known, a copy of them you spawned can still be deleted.
bool lead(const Entity& e) {
    if (e == game::me() || e == game::basePed() || PED::IS_PED_A_PLAYER(e)) return true;
    const Ped other = PLAYER::VI_GET_SECONDARY_PLAYER_PED();
    return game::exists(other) ? e == other : game::leadOfModel(game::modelOf(e)) >= 0;
}
void deleteShot(const Ped& me, const Hit& h) {
    if (!game::exists(h.e)) return;  // the ground, a building: not a thing that can go
    Entity e = h.e;
    if (e == me || e == game::vehicle() || ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(e, me)) return;
    if (ENTITY::IS_ENTITY_A_PED(e)) {
        if (lead(e)) return refuse("Delete Gun: not Jason or Lucia");
    } else if (ENTITY::IS_ENTITY_A_VEHICLE(e)) {
        for (int seat = -1; seat < 8; ++seat) {
            const Ped in = VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, seat);
            if (game::exists(in) && lead(in)) return refuse("Delete Gun: Jason or Lucia is in there");
        }
    }
    if (game::deleteEntity(e) || !game::exists(h.e)) return;
    // The game's scripts hold on to some: out of sight and far below the map instead, where they clear it away themselves.
    const Vector3 c = game::coords(h.e);
    ENTITY::SET_ENTITY_VISIBLE(h.e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h.e, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(h.e, TRUE);
    game::teleport(h.e, vec(c.x, c.y, c.z - 150.f));
}

// The bullet still hurts, a moment after the shot is seen: their health is kept full for that moment, and one it killed is got up again.
struct Patient { Ped ped; int full; double from; bool raised; };
std::vector<Patient> g_patients;
void healShot(const Ped& me, const Hit& h, double now) {
    if (!game::isPed(h.e) || h.e == me) return;
    for (Patient& q : g_patients) if (q.ped == h.e) { q.from = now; q.raised = false; return; }
    if (g_patients.size() >= 16) return;
    g_patients.push_back({h.e, std::max(1, ENTITY::GET_ENTITY_MAX_HEALTH(h.e, FALSE)), now, false});
}
void patientsTick(double now) {
    for (size_t i = 0; i < g_patients.size();) {
        Patient& q = g_patients[i];
        if (!game::exists(q.ped) || now - q.from > 0.8) {
            if (game::exists(q.ped)) PED::CLEAR_PED_BLOOD_DAMAGE(q.ped);
            q = g_patients.back();
            g_patients.pop_back();
            continue;
        }
        const bool gone = engine::ped::isKilled(toHandle(q.ped));
        if (gone && !q.raised && now - q.from > 0.15) {
            q.raised = true;
            PED::RESURRECT_PED(q.ped);
            PED::REVIVE_INJURED_PED(q.ped);
            if (!PED::IS_PED_IN_ANY_VEHICLE(q.ped, FALSE, FALSE, FALSE)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(q.ped, FALSE, FALSE);
        }
        if ((!gone || q.raised) && ENTITY::GET_ENTITY_HEALTH(q.ped) < q.full) ENTITY::SET_ENTITY_HEALTH(q.ped, q.full, Entity{}, FALSE, FALSE);
        ++i;
    }
}

void fire(const Ped& me, double now) {
    const Gun g = gun();
    Hit h;
    g_haveLast = shotAt(me, g == kTeleport ? float(g_range) : 1000.f, &h);
    if (!g_haveLast) {
        if (g == kTeleport) refuse("Teleport Gun: nothing in range there");
        return;
    }
    g_lastHit = h.e;
    g_lastAt = h.at;
    if (g == kTeleport) teleportShot(me, h);
    else if (g == kNuke) nukeShot(me, h);
    else if (g == kDelete) deleteShot(me, h);
    else if (g == kHeal) healShot(me, h, now);
}
void gunTick(const Ped& me, double now) {
    static bool s_was = false;
    static double s_last = 0;
    const Gun g = gun();
    if (g == kNone) { s_was = false; return; }
    const bool shooting = PED::IS_PED_SHOOTING(me) != FALSE;
    // A new pull of the trigger, or an automatic one held down: then every so often, not every bullet.
    const double held = g == kNuke ? 1.0 : g == kTeleport ? 0.6 : 0.3, pulled = g == kNuke ? 0.5 : 0.1;
    const bool shot = shooting && now - s_last >= (s_was ? held : pulled);
    s_was = shooting;
    if (!shot || !engine::weapon::isGun(engine::weapon::held(toHandle(me)))) return;
    s_last = now;
    fire(me, now);
}

std::string place(const Ped& p) {
    const Vector3 at = game::coords(p), v = velocity(p);
    return util::fmt("at %.1f %.1f %.1f, %.1f m above ground, %s, moving %.1f along and %.1f up, can be damaged: %s", at.x, at.y, at.z,
                     ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p, TRUE), ENTITY::IS_ENTITY_IN_AIR(p) ? "in the air" : "not in the air",
                     len2(v.x, v.y), v.z, ENTITY::GET_ENTITY_CAN_BE_DAMAGED(p) ? "yes" : "no");
}
}  // namespace

int buildPlayerMenu() {
    const int id = ui::create("Player Extras");
    ui::get(id)
        .toggle("Jetpack", &g_jet, "Hold Space, or {X} on a pad, to rise, WASD or the left stick to fly the way the camera faces. Let go "
                "and you fall; the landing is soft.", [] { jetChanged(); })
        .noSave()
        .real("Jetpack Speed", &g_jetSpeed, 4.f, 25.f, 1.f, "%.0f m/s", "How fast it flies. It rises at about two thirds of this.")
        .integer("Drunk", &g_drunk, 0, 100, 10, "%d%%", "How drunk you are. 0 is sober.")
        .noSave()
        .toggle("Soaked", &g_soaked, "Dripping wet from head to toe, and dry again when you turn it off.")
        .noSave()
        .action("Clean Up", "Takes the blood, dirt, sweat and water off you.", [] { cleanUp(); })
        .toggle("Ghost Look", &g_ghost, "You're see-through. Everyone can still see and hurt you.")
        .noSave()
        .integer("See-Through Amount", &g_seeThrough, 10, 100, 10, "%d%%", "How see-through Ghost Look makes you. 100 is gone completely.")
        .action("Ragdoll Now", "Go limp where you stand. You can't be hurt until you're up again.", [] { ragdollNow(); })
        .exp()
        .action("Get Up", "Gets you back on your feet right away, from any fall.", [] { getUpNow(); })
        .integer("Ragdoll Time", &g_lieFor, 2, 60, 2, "%d s", "How long Ragdoll Now keeps you down if you don't get up yourself.")
        .toggle("Ragdoll Steering", &g_ragSteer, "While you're falling or lying limp, the left stick pushes you around.")
        .noSave()
        .integer("Steering Strength", &g_ragPush, 1, 30, 1, "%d", "How hard Ragdoll Steering pushes you.");
    return id;
}

int buildWeaponMenu() {
    const int id = ui::create("Gun Extras");
    ui::get(id)
        .toggle("Teleport Gun", &g_tp, "Shoot, and you stand where the shot lands. On foot only. Undo Last Teleport brings you back.", [] { only(&g_tp); })
        .noSave()
        .integer("Teleport Gun Range", &g_range, 50, 500, 50, "%d m", "The farthest a shot can take you.")
        .toggle("Nuke Gun", &g_nuke, "A huge blast where the shot lands. Nothing happens within 15 m of you.", [] { only(&g_nuke); })
        .noSave()
        .toggle("Delete Gun", &g_delete, "The vehicle, person or object you shoot is gone. Never Jason, Lucia or the vehicle you're in.", [] { only(&g_delete); })
        .noSave()
        .toggle("Heal Gun", &g_heal, "Whoever you shoot is back to full health, even if the shot killed them.", [] { only(&g_heal); })
        .noSave();
    return id;
}

void tick(double now) {
    static double s_last = 0;
    const float dt = float(std::clamp(now - s_last, 0.0, 0.1));
    s_last = now;
    const bool look = g_drunk || g_soaked || g_ghost || g_look.drunk || g_look.wet || g_look.alpha != 255;
    const bool fly = g_jet || F.on;
    if (!g_patients.empty()) patientsTick(now);
    if (!look && !fly && !g_down.on && !g_ragSteer && g_stand.until <= 0 && gun() == kNone) return;  // everything off: not one native
    const Ped me = game::me();
    if (!me.valid()) return;
    if (g_look.ped != me) { lookUndo(); g_look.ped = me; }  // you're someone else now: the one left behind is as before
    if (F.on && F.ped != me) flightEnd();
    if (g_down.on && g_down.ped != me) getUp();
    if (!alive(me)) { flightEnd(); getUp(); return; }
    if (g_stand.until > 0 && g_stand.ped != me) g_stand = Stand{};
    downTick(now);
    standTick(now);
    steerTick(me, dt);
    if (look) lookTick(me, now);
    if (fly) flightTick(me, now, dt);
    gunTick(me, now);
}

void off() {
    g_jet = g_soaked = g_ghost = g_testRise = g_ragSteer = false;
    g_tp = g_nuke = g_delete = g_heal = false;
    g_drunk = 0;
    setDown();
    getUp();
    lookUndo();
    g_patients.clear();
    g_haveLast = false;
}

// What the game itself says about an option, never our own switch.
bool check(const char* label, std::string* what) {
    const Ped me = game::me();
    if (!label || !what || !me.valid()) return false;
    const std::string l = label;
    if (l == "Ghost Look" || l == "See-Through Amount") {
        *what = util::fmt("alpha %d of 255", ENTITY::GET_ENTITY_ALPHA(me));
    } else if (l == "Drunk") {
        *what = util::fmt("drunkness %.2f, drunk: %s", PED::_GET_PED_DRUNKNESS(me), PED::_IS_PED_DRUNK(me) ? "yes" : "no");
    } else if (l == "Jetpack" || l == "Jetpack Speed" || l == "Teleport Gun") {
        *what = place(me);
    } else if (l == "Ragdoll Now") {
        *what = util::fmt("ragdoll: %s, health %d", PED::IS_PED_RAGDOLL(me) ? "yes" : "no", ENTITY::GET_ENTITY_HEALTH(me));
    } else if (l == "Clean Up") {
        *what = util::fmt("damage cleanliness %d (dirt, sweat and water can't be asked)", PED::_GET_PED_DAMAGE_CLEANLINESS(me));
    } else if (l == "Delete Gun" || l == "Heal Gun") {  // what the last shot met; before one, what you're aiming at
        const Entity e = g_haveLast ? g_lastHit : game::aimedEntity();
        if (!e.valid()) return false;
        if (!game::exists(e)) *what = "what was hit: the game has no such thing (any more)";
        else *what = util::fmt("what was hit exists, health %d of %d, dead: %s", ENTITY::GET_ENTITY_HEALTH(e), ENTITY::GET_ENTITY_MAX_HEALTH(e, FALSE),
                               ENTITY::IS_ENTITY_DEAD(e) ? "yes" : "no");
    } else if (l == "Nuke Gun") {
        if (!g_haveLast) return false;
        *what = util::fmt("explosion within 15 m of where the last shot landed: %s", FIRE::IS_EXPLOSION_IN_SPHERE(2, g_lastAt, 15.f) ? "yes" : "no");
    } else {
        return false;
    }
    return true;
}

void testRise(bool on) { g_testRise = on; }
void testUp(bool on) { g_testUp = on; }
void testPush(float x, float y) { g_testX = x; g_testY = y; }
void ragdollRows(bool** steer, int** push) { *steer = &g_ragSteer; *push = &g_ragPush; }
void testShot() {
    const Ped me = game::me();
    if (alive(me) && gun() != kNone) fire(me, util::now());
}
}  // namespace nocat::extrasp
