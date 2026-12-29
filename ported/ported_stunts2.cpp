// Drag wheelies in cars, and flips, loops and rolls in planes and helicopters.
//   Drag Wheelies   Vice Drag, Claus, b350909 (MIT): mod/drag.lua. Its side camera is left out.
//   Air Stunts      Vice Unleashed, Claus, 5d09133 (MIT): mod/stuntfly.lua, stunts.lua. Its air camera is left out.
// The wheelie that balances itself is in ported_drive.cpp with ported_stunts2_bike.inl. The sums are in ported_stunts2_math.inl, the licences in licenses/ported/stunts2.txt.
// Natives only: equal and opposite pushes at the two ends turn a vehicle about its middle without moving it. Nothing is hooked and no button is taken from the game.
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
namespace vehicles { bool drivetrainSupported(uint64_t model); }  // vehicles.cpp: a road vehicle
namespace nocat::extrasn2 { bool flyingUfo(); }

namespace nocat::ported_stunts2 {
namespace {
using V3 = Vector3;
V3 v3(float x, float y, float z) { return game::vec(x, y, z); }
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
#include "ported_stunts2_math.inl"

bool g_drag = false, g_air = false;
int g_dragLevel = 4, g_dragAngle = 14, g_airSpeed = 100;
bool* g_flyingCar = nullptr;  // the Flying Car row (extras_vehicle.cpp)
int g_pushes = 0;             // for the lab

struct In { bool pad = false; float lt = 0, rt = 0, lx = 0, ly = 0; bool a = false, lb = false; };
In readPad() {
    In in;
    util::Pad p{};
    if (ui::isOpen() || !util::padState(&p)) return in;
    in.pad = true;
    in.lt = p.leftTrigger / 255.f; in.rt = p.rightTrigger / 255.f;
    in.lx = std::clamp(p.lx / 32767.f, -1.f, 1.f); in.ly = std::clamp(p.ly / 32767.f, -1.f, 1.f);
    in.a = (p.buttons & 0x1000) != 0; in.lb = (p.buttons & 0x0100) != 0;
    return in;
}
bool otherMode() {  // something else moves you
    return noclip::active() || freecam::active() || spooner::active() || teleport::busy() || vautodrive::active() || extrasn2::flyingUfo() || (g_flyingCar && *g_flyingCar);
}
void findRow() {
    for (int m = 0, n = ui::menuCount(); m < n && !g_flyingCar; ++m) {
        if (ui::get(m).copies) continue;
        for (const ui::Item& i : ui::get(m).items) if ((i.label == "Flying Car" || i.key == "Flying Car") && i.b) { g_flyingCar = i.b; break; }
    }
}
// The time the game's world went on by. Scripts miss some of its frames; in the pause menu it stands.
struct Clock {
    int was = 0;
    bool has = false, runs = false;
    float step() {  // under 0: nothing to go by yet
        float ft = MISC::GET_FRAME_TIME();
        if (!(ft > 0.f) || ft > 1.f) ft = 1.f / 60;
        const int t = MISC::GET_GAME_TIMER();
        const float gone = float(t - was) / 1000.f;
        const bool had = has;
        was = t; has = true;
        if (!had) return -1;
        if (gone <= 0) return runs ? 0 : ft;
        runs = true;
        return gone > 1.6f * ft ? gone : ft;
    }
};
// Where it is, how it is turned and how fast it turns, frame by frame.
struct Motion {
    Clock clock;
    Axes o;
    Turn w;
    float vx = 0, vy = 0, vz = 0, dt = 0;
    bool has = false;
    void reset() { *this = Motion{}; }
    int read(const Vehicle& v, float speed) {  // 1 ready, 0 not this frame, -1 lost: start anew
        dt = clock.step();
        if (dt == 0) return 0;
        Axes n;
        if (!axesOf(game::coords(v), game::offset(v, 0, 1, 0), game::offset(v, 0, 0, 1), &n)) return 0;
        const V3 went = has ? sub(n.at, o.at) : v3(0, 0, 0);
        const bool lost = has && dot(went, went) > std::pow(6 + 2 * speed * std::max(dt, 0.f), 2.f);  // a teleport
        if (!has || lost || dt < 0 || dt > 0.25f) {
            o = n; w = Turn{}; vx = vy = vz = 0; has = true;
            return lost ? -1 : 0;
        }
        w = turned(o, n, dt);
        const float near_ = 1 - std::exp(-25 * dt);
        vx += (went.x / dt - vx) * near_; vy += (went.y / dt - vy) * near_; vz += (went.z / dt - vz) * near_;
        o = n;
        return 1;
    }
};
// Where a push is made is given along the world's axes, the push itself along the vehicle's own.
void pair(const Vehicle& v, const V3& along, float arm, const V3& push) {
    if (std::fabs(push.x) + std::fabs(push.z) < 1e-4f) return;
    const V3 at = v3(along.x * arm, along.y * arm, along.z * arm);
    ENTITY::APPLY_FORCE_TO_ENTITY(v, 1, push, at, 0, TRUE, TRUE, TRUE, FALSE, TRUE);
    ENTITY::APPLY_FORCE_TO_ENTITY(v, 1, v3(-push.x, 0, -push.z), v3(-at.x, -at.y, -at.z), 0, TRUE, TRUE, TRUE, FALSE, TRUE);
    ++g_pushes;
}
void middle(const Vehicle& v, const V3& push) { ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(v, 1, push, FALSE, FALSE, TRUE, FALSE); ++g_pushes; }

// ======== drag wheelies ========
Vehicle g_car;
bool g_isCar = false;
Pedals g_pedals;
Drag g_d;
Motion g_dm;
struct Steering { float want = 0, i = 0, bad = 0, rest = 0; bool on = false; } g_st;
float g_best = 0;
std::string g_said;
double g_saidUntil = 0;

bool carKind(const Vehicle& v) {
    const uint64_t key = game::modelOf(v);
    if (!vehicles::drivetrainSupported(key)) return false;
    const models::Model* m = models::find(models::VEHICLES, key);
    if (!m) return true;
    const std::string n = util::lower(m->name);
    return m->category.find("Motorcycle") == std::string::npos && n.rfind("blazer", 0) != 0 && n != "verus" && n != "blast";  // bikes and quads have their own
}
bool handbrake(const In& in) {  // as Launch Control asks for it (drivetrain.cpp)
    return in.a || ui::keyDown(VK_SPACE) || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_HANDBRAKE")) > 0.5f;
}
void dragDrop() { g_pedals.clear(); g_d.state = Drag::kIdle; g_d.nose = Nose{}; g_dm.reset(); g_st = Steering{}; }
// With its front up a car has nothing to steer with: the stick turns the nose (never against the game's own turning), and a push square to the way it goes
// brings that round to the nose, so it neither gains nor loses speed.
void steer(const Vehicle& v, float in) {
    Steering& s = g_st;
    const Axes& o = g_dm.o;
    const float dt = g_dm.dt, flat = std::hypot(o.F.x, o.F.y), speed = std::hypot(g_dm.vx, g_dm.vy);
    s.rest = std::max(0.f, s.rest - dt);
    if (g_d.state != Drag::kUp || g_d.air > 0 || s.rest > 0 || flat < 0.2f || speed < 1.5f) { s.on = false; return; }
    if (!s.on) s = Steering{0, 0, 0, 0, true};
    const float x = std::copysign(std::pow(std::clamp((std::fabs(in) - 0.12f) / 0.88f, 0.f, 1.f), 1.3f), in);
    const bool held = x != 0;
    s.want += (x * std::min(6.5f / std::max(speed, 3.f), 60 * kDeg) * std::min(1.f, g_d.t / 0.3f) - s.want) * (1 - std::exp(-dt / (held ? 0.12f : 0.25f)));
    if (!held && std::fabs(s.want) < 1 * kDeg) { s.on = false; return; }
    const float dir = (held ? x : s.want) > 0 ? 1.f : -1.f, turning = -g_dm.w.y / flat, slip = std::asin(std::clamp((o.F.x * g_dm.vy - o.F.y * g_dm.vx) / (flat * speed), -1.f, 1.f));
    const float roll = std::asin(std::clamp(-o.R.z, -1.f, 1.f));
    float e = s.want - turning;
    if (held && e * dir < 0) e = 0;  // the game turns it more than that by itself
    s.i = held ? std::clamp(s.i + 12 * e * dt, -5.f, 5.f) : 0.f;
    if (s.i * dir < 0) s.i = 0;
    if (e == 0) s.i *= std::max(0.f, 1 - 4 * dt);
    const auto fade = [](float a, float low, float high) { return std::clamp((high - a) / (high - low), 0.f, 1.f); };
    float alpha = std::clamp(7 * e + s.i, -9.f, 9.f);
    if (alpha * dir > 0) alpha *= fade(roll * dir, 10 * kDeg, 20 * kDeg) * fade(slip * dir, 12 * kDeg, 24 * kDeg);  // no spin, no fall
    const float most = 15 * dt, u = std::clamp(alpha * flat * dt / 1.5f, -most, most);
    s.bad = u * dir > 0.3f * dt && turning * dir < -0.35f ? s.bad + dt : std::max(0.f, s.bad - dt);
    if (s.bad > 0.5f) { s.on = false; s.rest = 3; return; }  // it turns the other way: the game's for three seconds
    pair(v, o.F, 1.3f, v3(u, 0, 0));
    if (slip * dir > 0 && s.want * dir > 0) {
        const float side = dir * std::min(3 * std::fabs(std::sin(slip)), std::fabs(s.want)) * speed * dt;
        middle(v, v3(side * g_dm.vy / speed, -side * g_dm.vx / speed, 0));
    }
}
void line(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {  // as ported_drive.cpp's
    using Line = void (*)(float, float, float, float, float, uint32_t);
    static const Line fn = [] { HMODULE m = GetModuleHandleW(L"ViceHook.dll"); return m ? reinterpret_cast<Line>(reinterpret_cast<void*>(GetProcAddress(m, "drawLine"))) : nullptr; }();
    if (fn) { fn(x1, y1, x2, y2, width, rgba); ui::noteDrew(); }
}
void dial(double now) {  // the Balance Dial of the bikes, for the car
    if (ui::hidden() || ui::isOpen()) return;
    const float cx = 0.61f, cy = 0.58f, r = 0.055f, asp = std::max(0.5f, ui::winAspect());
    if (g_d.state == Drag::kUp) {
        const auto at = [&](float b, float rad, float* x, float* y) { const float a = kPi * (1 - (b + 1) * 0.5f); *x = cx + std::cos(a) * rad / asp; *y = cy - std::sin(a) * rad; };
        const float half = g_d.green();
        float x1, y1, x2, y2;
        for (int i = 0; i < 24; ++i) {
            const float p = -1 + i / 12.f, q = p + 1 / 12.f;
            at(p, r, &x1, &y1); at(q, r, &x2, &y2);
            line(x1, y1, x2, y2, 0.006f, std::fabs((p + q) * 0.5f - g_d.spot) <= half ? 0x46D36BFFu : 0xFFFFFF50u);
        }
        at(g_d.needle, r * 0.35f, &x1, &y1); at(g_d.needle, r * 1.12f, &x2, &y2);
        line(x1, y1, x2, y2, 0.0045f, std::fabs(g_d.needle - g_d.spot) <= half ? 0xFFFFFFFFu : 0xFF5A4DFFu);
        ui::text(util::fmt("%.0f m", g_d.dist), cx, cy + 0.012f, 0.02f, 0xFFFFFFFFu, 1);
    } else if (now < g_saidUntil) ui::text(g_said, cx, cy, 0.024f, 0xFFFFFFFFu, 1);
}
void result(double now) {
    if (g_d.lasted < 0.8f || g_d.end == kOver) return;
    if (g_d.end == kTooFar) { g_said = "TOO FAR BACK"; g_saidUntil = now + 1.6; return; }
    if (g_d.dist < 1) return;
    const bool first = g_d.dist > g_best;
    if (first) g_best = g_d.dist;
    g_said = util::fmt(first ? "%.0f m  NEW BEST" : "%.0f m  best %.0f m", g_d.dist, g_best);
    g_saidUntil = now + 2.6;
}
void dragTick(double now, const In& in, const Vehicle& v) {
    if (!v.valid() || !game::exists(v) || (!in.pad && g_d.state == Drag::kIdle)) { if (g_car.valid()) { dragDrop(); g_car = Vehicle{}; } return dial(now); }
    if (!(v == g_car)) { dragDrop(); g_car = v; g_isCar = carKind(v); }
    if (!g_isCar) return;
    const float speed = ENTITY::GET_ENTITY_SPEED(v);
    if (!std::isfinite(speed)) return dragDrop();
    if (g_d.state == Drag::kIdle) {
        if (g_pedals.go(now, in.rt, in.lt, handbrake(in), speed)) {
            g_d.level = g_dragLevel; g_d.angle = std::clamp(g_dragAngle, 8, 25) * kDeg;
            g_d.start(float(std::fmod(now, 10.0)));
            g_dm.reset(); g_st = Steering{};
            g_saidUntil = 0;
        }
        return dial(now);
    }
    const int ok = g_dm.read(v, speed);
    if (ok < 0) { dragDrop(); return; }
    if (ok > 0) {
        const bool hand = handbrake(in);
        if (hand && speed < 1) { dragDrop(); return; }  // standing on the handbrake: Launch Control's again
        CarNow c;
        c.dt = g_dm.dt; c.speed = speed; c.w = g_dm.w;
        c.pitch = std::asin(std::clamp(g_dm.o.F.z, -1.f, 1.f)); c.roll = std::asin(std::clamp(-g_dm.o.R.z, -1.f, 1.f));
        c.air = yes(ENTITY::IS_ENTITY_IN_AIR(v)); c.all = yes(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(v));
        c.gas = in.rt; c.brake = std::max(in.lt, hand ? 0.7f : 0.f); c.back = std::fabs(in.ly) < 0.15f ? 0.f : -in.ly;
        const bool up = g_d.state == Drag::kUp;
        const float u = g_d.step(c);
        if (up && g_d.state != Drag::kUp) result(now);
        pair(v, g_dm.o.F, 1.3f, v3(0, 0, u));
        steer(v, in.lx);
    }
    dial(now);
}

// ======== stunts in the air ========
struct Kind { const char* name; bool heli; float weight, big; };
constexpr Kind kCraft[] = {
    {"buzzard", true, 1, 1}, {"cargobob", true, .6f, 3}, {"crake", true, .9f, 1}, {"maverick", true, 1, 1}, {"polmav", true, 1, 1}, {"seasparrow", true, 1, 1}, {"supervolito", true, 1, 1},
    {"swift", true, .9f, 1}, {"valkyrie", true, .75f, 1.5f}, {"volatus", true, .9f, 1}, {"216cstreamer", false, .65f, 3}, {"dodo", false, .9f, 1}, {"duster", false, 1, 1}, {"duster2", false, 1, 1},
    {"jet", false, .4f, 12}, {"jet2", false, .4f, 12}, {"lazer", false, 1, 1}, {"mallard", false, .85f, 1}, {"mammatus", false, .9f, 1}, {"nimbus", false, .65f, 3}, {"shamal", false, .65f, 3}};
Vehicle g_craft;
const Kind* g_kind = nullptr;
Stunt g_s;
Motion g_am;
bool g_wait = true;        // the button has to come up first
bool g_leaves = false;     // the game has said of this one that it is in the air
double g_slowAt = 0;
float g_fast = 0, g_high = 1000;

void airDrop() { g_s.on = false; g_am.reset(); g_wait = true; }
bool against(const Vehicle& v) {  // anything against a stunt beginning now?
    if (yes(ENTITY::IS_ENTITY_DEAD(v)) || (!yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) && !firstperson::on())) return true;
    if (game::nativeOk(0x7D0DA88AD501AD08ull) && yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE))) return true;
    const float h = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(v, FALSE);
    const bool says = yes(ENTITY::IS_ENTITY_IN_AIR(v));
    g_leaves = g_leaves || says;
    return !((says && h >= 3) || (!g_leaves && h >= 15));  // a wheel off the ground over a bump is no flight
}
void airTick(double now, const In& in, const Vehicle& v) {
    if (!(v == g_craft)) {
        airDrop();
        g_s = Stunt{};
        g_craft = v; g_kind = nullptr; g_leaves = false;
        if (v.valid() && game::exists(v))
            if (const models::Model* m = models::find(models::VEHICLES, game::modelOf(v)))
                for (const Kind& k : kCraft) if (util::lower(m->name) == k.name) g_kind = &k;
    }
    if (!g_kind || !v.valid() || !game::exists(v) || g_s.dead) { g_s.on = false; return; }
    if (!in.pad) g_wait = true;                    // the press that closed the menu is no stunt
    else if (!in.a) g_wait = false;
    const bool held = in.pad && in.a && !in.lb && !g_wait;
    if (!held && !g_s.on) { g_am.reset(); return; }  // the button is up: not one push, not one question
    if (now >= g_slowAt) { g_slowAt = now + 0.1; g_fast = ENTITY::GET_ENTITY_SPEED(v); g_high = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(v, FALSE); if (yes(ENTITY::IS_ENTITY_DEAD(v))) return airDrop(); }
    const int ok = g_am.read(v, g_fast);
    if (ok < 0) { g_s.on = false; return; }
    if (!ok) return;
    AirNow n;
    n.dt = g_am.dt; n.o = g_am.o; n.w = g_am.w; n.held = held; n.speed = g_fast; n.climb = g_am.vz; n.high = g_high;
    n.sx = stickOf(in.lx); n.sy = stickOf(-in.ly);
    n.hit = yes(ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(v));
    if (!g_s.on) {
        if ((n.sx == 0 && n.sy == 0) || against(v)) return;
        g_s.begin(Craft{g_kind->heli, g_kind->weight, g_kind->big}, n, std::clamp(g_airSpeed, 50, 150) / 100.f);
    }
    const bool was = g_s.hitWas;
    const AirDo go = g_s.step(n);
    if (n.hit && !was) g_wait = true;
    if (g_s.dead) util::log("stunts2: nothing turns a %s: no stunts in this one", g_kind->name);
    pair(v, g_am.o.F, kNoseArm, v3(0, 0, go.ends));
    pair(v, g_am.o.R, kSideArm, v3(0, 0, go.sides));
    if (go.lift > 0) middle(v, v3(0, 0, go.lift));
    if (go.spin) { ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v, go.turning); ++g_pushes; }
}

void on(const char* page, const char* after, const std::function<void(ui::Menu&)>& rows) {
    int m = -1;
    for (int i = 0, n = ui::menuCount(); i < n && m < 0; ++i) if (!ui::get(i).copies && ui::get(i).title == page) m = i;
    if (m < 0) return util::log("stunts2: no page called %s: its rows are left out", page);
    ui::Menu& p = ui::get(m);
    const size_t had = p.items.size();
    rows(p);
    for (size_t i = 0; i < had; ++i)
        if (p.items[i].label == after || p.items[i].key == after) { std::rotate(p.items.begin() + long(i) + 1, p.items.begin() + long(had), p.items.end()); break; }
}
}  // namespace

void off();
void install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    on("Stunts & Portals", "Spins", [](ui::Menu& m) {
        m.toggle("Drag Wheelies", &g_drag, "Stand still, hold brake and gas, then let the brake go. Balance with gas, brake and the left stick.").noSave()
            .integer("Drag Difficulty", &g_dragLevel, 1, 10, 1, "%d", "1 holds itself on the gas. 10 is all you.")
            .integer("Drag Angle", &g_dragAngle, 8, 25, 1, "%d\xC2\xB0", "How high the front rides. Above 20 the back bumper can scrape.");
    });
    on("Driving Extras", "No Flight Limits", [](ui::Menu& m) {
        m.toggle("Air Stunts", &g_air, "In a plane or helicopter, hold {A} and move the left stick: flips, loops and rolls.").noSave()
            .integer("Stunt Speed", &g_airSpeed, 50, 150, 10, "%d%%", "How fast Air Stunts turn you.");
    });
    findRow();
    util::onPluginUnload([] { off(); });
    util::log("stunts2: installed");
}
void tick(double now) {
    if (!g_drag && !g_air) { if (g_car.valid() || g_craft.valid()) { dragDrop(); airDrop(); g_car = g_craft = Vehicle{}; } return; }
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) { dragDrop(); airDrop(); g_car = g_craft = Vehicle{}; return; }
    static double s_find = 0;
    if (!g_flyingCar && now >= s_find) { s_find = now + 5; findRow(); }
    const In in = readPad();
    const Vehicle v = !otherMode() && game::driverSeat() && !yes(ENTITY::IS_ENTITY_DEAD(me)) ? game::vehicle() : Vehicle{};
    if (g_drag) dragTick(now, in, v); else if (g_car.valid()) { dragDrop(); g_car = Vehicle{}; }
    if (g_air) airTick(now, in, v); else if (g_craft.valid()) { airDrop(); g_craft = Vehicle{}; }
}
// Nothing in the game is set, only pushed: letting go is all there is to undo.
void off() {
    g_drag = g_air = false;
    dragDrop();
    airDrop();
    g_car = g_craft = Vehicle{};
    g_saidUntil = 0;
}
}  // namespace nocat::ported_stunts2
