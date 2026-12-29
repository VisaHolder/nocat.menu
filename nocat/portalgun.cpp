// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The Portal Gun: aim any gun (the taser too) and shoot. The first shot opens the blue portal where you aim, the second the purple one, and
// from then on each shot moves the older one. Walls, floors and ceilings. Whatever goes in comes out of the other with its speed, turned the
// way that one faces, and falls don't hurt while it's on. UI fiber; nothing waits.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nocat::powershare { bool theirs(const Entity& e); }
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people, 1 vehicles
namespace player { void launch(const Ped& p, Vector3 v); void steady(const Ped& p, bool on); }  // in src/: Super Jump's flight, from any speed
namespace nocat::portalfx { bool oval(int which, const Vector3& at, const Vector3& right, const Vector3& up, float halfWide, float halfHigh); void hide(int which); void tick(double now); }
namespace nocat { void lookAt(float heading, float pitch); float cameraHeading(); float cameraPitch(); bool aiming(); float frameTime(float wall); }  // aimcam.cpp
namespace nocat::gunname { void set(bool portal); }  // gunname.cpp
namespace nocat::portalgun {
bool* on();
bool* any();
void changed();
void clear();
void tick(double now);
void off();
std::string state();
void testPlace(int which, const Vector3& at, const Vector3& n);
int testPassed();

namespace {
using game::vec;
constexpr float kWide = 1.35f, kHigh = 1.45f;  // half of it: you fit with room to spare
constexpr float kTop = 90.f;             // m/s: faster and the world doesn't load in time
constexpr uint32_t kGun = 0xF591E1D5u;  // the Coil Shocker, the game's taser: renamed and made the Portal Gun
bool g_on = false, g_any = false;
int g_next = 0, g_passed = 0, g_mine = 0;  // who went through: anybody, you
float g_in = 0, g_out = 0;                 // your speed into the last one and out of it
Vector3 g_back{};                          // where you came out last, and until when falling out of the world takes you back there
double g_backUntil = 0, g_void = 0;
double g_shotAt = 0, g_soon = 0, g_safe = 0;
bool g_held = false;

Vector3 add(const Vector3& a, const Vector3& b, float k = 1.f) { return vec(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
Vector3 sub(const Vector3& a, const Vector3& b) { return add(a, b, -1.f); }
float dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(const Vector3& a) { return std::sqrt(dot(a, a)); }
Vector3 cross(const Vector3& a, const Vector3& b) { return vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
Vector3 unit(const Vector3& a) { const float l = len(a); return l > 1e-5f ? vec(a.x / l, a.y / l, a.z / l) : vec(0, 0, 1); }
bool yes(BOOL b) { return (b & 0xFF) != 0; }
bool busy() { return noclip::active() || freecam::active() || spooner::active() || teleport::busy() || player::state().freeze; }

struct Door { bool on = false; Vector3 at{}, n{}, r{}, u{}; bool floor = false, roof = false; } g_door[2];
struct Thing { Entity e; Vector3 was{}, v{}; bool have = false, inside = false; };  // inside: it has to leave a door before that one takes it again
Thing g_me;
std::vector<Thing> g_near;
double g_look = 0;

bool ray(const Vector3& from, const Vector3& to, const Entity& ignore, Vector3* at, Vector3* normal, Entity* hitOn) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, ignore, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, n[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, n, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return false;  // GET_SHAPE_TEST_RESULT
    std::memcpy(at, end, sizeof(Vector3));
    std::memcpy(normal, n, sizeof(Vector3));
    hitOn->a = ent[0];
    hitOn->b = ent[1];
    return std::isfinite(at->x + at->y + at->z + normal->x + normal->y + normal->z) && len(*normal) > 0.5f;
}
void open(int which, Vector3 at, const Vector3& normal, const Vector3& look) {
    Door d;
    d.on = true;
    d.n = unit(normal);
    d.floor = d.n.z > 0.7f;
    d.roof = d.n.z < -0.7f;
    Vector3 up = d.floor || d.roof ? look : vec(0, 0, 1);
    up = sub(up, vec(d.n.x * dot(up, d.n), d.n.y * dot(up, d.n), d.n.z * dot(up, d.n)));
    d.u = len(up) > 0.05f ? unit(up) : unit(cross(d.n, vec(1, 0, 0)));
    d.r = cross(d.u, d.n);
    if (!d.floor && !d.roof) {  // on a wall its lower edge stands on the floor when that's near
        Vector3 g, gn;
        Entity on;
        const Vector3 from = add(at, d.n, 0.3f);
        if (ray(from, add(from, vec(0, 0, -kHigh)), game::me(), &g, &gn, &on)) at.z += kHigh - (from.z - g.z);
    }
    d.at = add(at, d.n, 0.06f);
    g_door[which] = d;
    portalfx::oval(2 + which, d.at, d.r, d.u, kWide, kHigh);
}
// Aiming and the trigger: by the shot itself, or by the button when the weapon's shot isn't seen (the taser).
uint32_t held(const Ped& p) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, out, 0, FALSE);  // GET_CURRENT_PED_WEAPON
    return uint32_t(out[0]);
}
bool shot(double now, const Ped& me) {
    if (!g_any && held(me) != kGun) { g_held = false; return false; }
    if (ui::textInputActive() || !nocat::aiming()) { g_held = false; return false; }
    util::Pad pad{};
    const bool menu = ui::isOpen();  // then only a real shot counts: the buttons may be the menu's
    const int by = yes(PED::IS_PED_SHOOTING(me)) ? 1 : menu ? 0 : PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_ATTACK")) > 0.5f ? 2 : ui::padReading(&pad) && pad.rightTrigger > 120 ? 3 : ui::keyDown(VK_LBUTTON) ? 4 : 0;
    const bool down = by != 0;
    if (down) g_shotAt = now;
    static double s_last = -9;  // the taser's own shot comes a moment after the trigger: the same one
    const bool first = down && !g_held && now - s_last > 0.6;
    if (first) {
        s_last = now;
        static const char* const kBy[] = {"", "the gun", "the attack button", "the trigger", "the mouse"};
        util::log("portal gun: a shot, seen by %s", kBy[by]);
    }
    if (down) g_held = true;
    else if (now - g_shotAt > 0.3) g_held = false;  // an automatic gun held down is one shot
    return first;
}
void place(const Ped& me) {
    const float yaw = nocat::cameraHeading(), pitch = nocat::cameraPitch();
    const Vector3 look = vec(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)), cam = CAM::GET_GAMEPLAY_CAM_COORD();
    const float behind = std::max(0.f, dot(sub(game::coords(me), cam), look));  // past you: the camera is behind your shoulder
    Vector3 at, n;
    Entity on;
    Vector3 from = add(cam, look, behind);
    Entity skip = me;
    for (int k = 0;; ++k) {  // past people and cars, to what's behind them
        if (k == 12 || !ray(from, add(cam, look, 400.f), skip, &at, &n, &on)) return util::notify("Portal Gun: too far away");
        if (!game::exists(on) || (!yes(ENTITY::IS_ENTITY_A_PED(on)) && !yes(ENTITY::IS_ENTITY_A_VEHICLE(on)))) break;
        from = add(at, look, 0.05f);
        skip = on;
    }
    if (dot(n, look) > 0.f) n = vec(-n.x, -n.y, -n.z);
    const Door& other = g_door[1 - g_next];
    if (other.on && game::dist(other.at, at) < kHigh * 1.6f && dot(other.n, unit(n)) > 0.5f) return util::notify("Too close to the other portal");
    open(g_next, at, n, look);
    util::log("portal gun: %s portal at %.1f %.1f %.1f, facing %.2f %.2f %.2f", g_next ? "purple" : "blue", at.x, at.y, at.z, n.x, n.y, n.z);
    g_next = 1 - g_next;
}

Vector3 through(const Vector3& w, const Door& in, const Door& out) {  // a direction or a speed, from one door's side to the other's
    const float a = dot(w, in.r), b = dot(w, in.u), c = dot(w, in.n);
    return add(add(vec(out.r.x * -a, out.r.y * -a, out.r.z * -a), out.u, b), out.n, -c);
}
float headingOf(const Vector3& f) { return std::atan2(-f.x, f.y); }
// Whether something is in a door now, going in. big: a vehicle.
bool enters(const Door& d, const Vector3& at, const Vector3& v, float dt, bool big, bool* near_) {
    const Vector3 rel = sub(at, d.at);
    const float a = std::fabs(dot(rel, d.r)), b = std::fabs(dot(rel, d.u)), c = dot(rel, d.n), speed = dot(v, d.n);
    const float side = big ? 1.4f : 0.f, deep = (big ? 2.6f : d.floor ? 1.25f : d.roof ? 1.2f : 0.85f) + std::max(0.f, -speed) * dt * 1.5f;
    *near_ = a < kWide + side + 0.25f && b < kHigh + side + 0.25f && c > -1.2f && c < deep + 0.5f;
    if (a > kWide * 0.9f + side || b > kHigh * 0.95f + side || c < -1.2f || c > deep) return false;
    return d.floor ? speed < 1.f : speed < (big ? -1.f : -0.3f);
}
void pass(Thing& t, const Door& in, const Door& out, bool mine) {
    const bool car = yes(ENTITY::IS_ENTITY_A_VEHICLE(t.e));
    const Vector3 rel = sub(t.was, in.at);
    float a = std::clamp(-dot(rel, in.r), -kWide * 0.4f, kWide * 0.4f), b = std::clamp(dot(rel, in.u), -kHigh * 0.4f, kHigh * 0.4f);
    if (!out.floor && !out.roof) b = car ? -kHigh + 0.8f : -kHigh + 1.08f;  // on your feet at its lower edge
    const float clear = car ? 2.8f : out.floor ? 1.2f : out.roof ? 1.15f : 0.8f;
    const Vector3 spot = add(add(add(out.at, out.r, a), out.u, b), out.n, clear);
    Vector3 v = through(t.v, in, out);
    const float least = out.floor ? (car ? 7.f : 5.5f) : out.roof ? 1.f : 1.5f, got = dot(v, out.n);
    if (got < least) v = add(v, out.n, least - got);  // out of a floor you always clear the edge
    Vector3 to = spot;
    if (!car && !out.floor && !out.roof && got > 5.f) {  // fast out of a wall: thrown clear of the ground, so you fly instead of landing on the spot
        to.z += 0.7f;
        v.z = std::max(v.z, 2.5f + got * 0.12f);
    }
    if (len(v) > kTop) v = vec(v.x * kTop / len(v), v.y * kTop / len(v), v.z * kTop / len(v));
    const float h0 = game::heading(t.e);
    Vector3 f = through(vec(-std::sin(h0), std::cos(h0), 0.f), in, out);
    const float flat = std::sqrt(f.x * f.x + f.y * f.y);
    const bool turnedOut = !out.floor && !out.roof && (in.floor || in.roof);
    const float h = turnedOut ? headingOf(out.n) : flat > 0.3f ? headingOf(f) : out.floor || out.roof ? h0 : headingOf(out.n);  // out of a wall from a floor: your back to the wall
    {   // nothing between the door and where you come out: else nearer to the door
        Vector3 hitAt, hitN;
        Entity hitOn;
        const Vector3 from = add(vec(out.at.x, out.at.y, out.at.z), out.n, 0.15f), way = unit(sub(to, from));
        const float reach = game::dist(from, to);
        if (ray(from, add(to, way, car ? 1.5f : 0.45f), t.e, &hitAt, &hitN, &hitOn)) {
            const float room = std::max(0.f, game::dist(from, hitAt) - (car ? 1.5f : 0.45f));
            if (room < reach) to = add(from, way, room);
        }
        if (!out.floor && !out.roof) {  // and never with your feet under the ground
            Vector3 g;
            if (ray(add(to, vec(0, 0, 1), 0.6f), add(to, vec(0, 0, -1), 1.1f), t.e, &g, &hitN, &hitOn) && to.z < g.z + (car ? 0.6f : 1.02f)) to.z = g.z + (car ? 0.6f : 1.02f);
        }
    }
    if (mine) {  // the camera turns as you do
        const float yaw = nocat::cameraHeading(), pitch = nocat::cameraPitch();
        const Vector3 c = through(vec(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)), in, out);
        const float cf = std::sqrt(c.x * c.x + c.y * c.y);
        if (turnedOut) nocat::lookAt(h, 0.f);
        else nocat::lookAt(cf > 0.35f ? headingOf(c) : h, std::clamp(cf > 0.35f ? std::asin(std::clamp(c.z, -1.f, 1.f)) : 0.f, -0.6f, 0.5f));
    }
    ++g_passed;
    if (mine) {
        ++g_mine;
        g_in = len(t.v);
        g_out = len(v);
        g_back = to;
        g_backUntil = util::now() + 12;
        g_void = 0;
    }
    if (mine && game::dist(to, t.was) > 220.f) {  // nothing is loaded there yet: the menu's own teleport holds you until it is
        teleport::Request r;
        r.to = to;
        r.mode = teleport::Mode::Exact;
        r.heading = true;
        r.headingRad = h;
        r.remember = false;
        r.quiet = true;
        r.fall = true;
        teleport::go(r);
    } else {
        // Moved and turned in one go, keeping what they're doing: ending the fall first costs the speed.
        if (mine && !car) player::steady(t.e, true);
        vh::invoke<void>(0xA3DF0FC3F6E71CA9ull, t.e, to, h, TRUE, TRUE, -1.f);  // SET_ENTITY_COORDS_AND_HEADING_NO_OFFSET
        if (!car) PED::SET_PED_DESIRED_HEADING(t.e, h);
        ENTITY::SET_ENTITY_VELOCITY(t.e, v);
        if (mine && !car && (len(v) > 5.f || out.floor || out.roof)) player::launch(game::me(), v);
    }
    t.was = to;
    t.v = v;
    t.have = false;
    t.inside = true;
}
void follow(Thing& t, float dt, bool mine) {
    const Vector3 c = game::coords(t.e), was = t.was;
    const bool had = t.have;
    if (t.have && dt > 0.f && game::dist(c, t.was) < std::max(1.2f, 110.f * dt)) {  // farther is a teleport, not speed
        const Vector3 v = vec((c.x - t.was.x) / dt, (c.y - t.was.y) / dt, (c.z - t.was.z) / dt);
        // what it had before something solid stopped it still counts for a frame
        t.v = len(v) >= len(t.v) * 0.6f ? v : vec(t.v.x * 0.5f + v.x * 0.5f, t.v.y * 0.5f + v.y * 0.5f, t.v.z * 0.5f + v.z * 0.5f);
    } else {
        t.v = vec(0, 0, 0);
    }
    t.was = c;
    t.have = true;
    const bool big = yes(ENTITY::IS_ENTITY_A_VEHICLE(t.e));
    bool any = false;
    for (int i = 0; i < 2; ++i) {
        bool close = false;
        const Door& d = g_door[i];
        const bool front = d.floor || d.roof || !had || dot(sub(was, d.at), d.n) > -0.2f;  // a wall's portal has one side
        const bool in = front && enters(d, c, t.v, dt, big, &close);
        any |= close;
        if (in && !t.inside) return pass(t, g_door[i], g_door[1 - i], mine);
    }
    if (!any) t.inside = false;
}
void others(double now, float dt, const Entity& mover, const Ped& me) {  // people and cars near a door
    if (now >= g_look) {
        g_look = now + 0.25;
        static Entity all[1024];
        std::vector<Thing> found;
        for (int kind = 0; kind < 2; ++kind) {
            const int n = std::clamp(nocatAll(kind, all, 1024), 0, 1024);
            for (int i = 0; i < n && found.size() < 16; ++i) {
                if (all[i] == mover || all[i] == me || !game::exists(all[i]) || nocat::powershare::theirs(all[i])) continue;
                const Vector3 c = game::coords(all[i]);
                if (game::dist(c, g_door[0].at) > 9.f && game::dist(c, g_door[1].at) > 9.f) continue;
                if (!kind && yes(PED::IS_PED_IN_ANY_VEHICLE(all[i], FALSE, FALSE, FALSE))) continue;
                Thing t;
                t.e = all[i];
                for (const Thing& o : g_near) if (o.e == t.e) t = o;
                found.push_back(t);
            }
        }
        g_near.swap(found);
    }
    for (Thing& t : g_near) if (game::exists(t.e)) follow(t, dt, false);
}
// Nothing at all under you, half a second long, after a portal: you fell through the world. Back to where you came out.
void rescue(double now, const Entity& mover) {
    if (now > g_backUntil || g_me.v.z > -3.f) { g_void = 0; return; }
    const Vector3 c = game::coords(mover);
    Vector3 at, n;
    Entity on;
    if (c.z > g_back.z - 4.f || ray(c, add(c, vec(0, 0, -1), 1500.f), mover, &at, &n, &on)) { g_void = 0; return; }
    if (g_void == 0) g_void = now;
    if (now - g_void < 0.5) return;
    g_void = 0;
    util::log("portal gun: fell out of the world at %.1f %.1f %.1f, back to the portal", c.x, c.y, c.z);
    player::launch(game::me(), vec(0, 0, 0));
    game::teleport(mover, g_back);
    ENTITY::SET_ENTITY_VELOCITY(mover, vec(0, 0, 0));
    g_me.have = false;
}
Ped g_softPed;
void soft(const Ped& me, bool on_) {  // long falls don't hurt, and you stay in control: a body gone limp forgets which way it faces
    if (g_softPed.valid() && (!on_ || g_softPed != me)) {  // off, or somebody else is you now: the one who had it gives it back
        if (game::exists(g_softPed)) {
            if (!player::state().noRagdoll) player::steady(g_softPed, false);
            if (!player::state().god) ENTITY::SET_ENTITY_CAN_BE_DAMAGED(g_softPed, TRUE);
        }
        g_softPed = Ped{};
    }
    if (!on_) return;
    g_softPed = me;  // every frame: a landing or God Mode switched off takes it away
    player::steady(me, true);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(me, FALSE);
}
}  // namespace

bool* on() { return &g_on; }
bool* any() { return &g_any; }
void clear() {
    g_door[0] = g_door[1] = Door{};
    portalfx::hide(2);
    portalfx::hide(3);
    g_next = 0;
    g_near.clear();
}
void changed() {
    gunname::set(g_on);
    if (g_on) { weapons::giveMe(kGun); util::notify("Portal Gun: aim and shoot"); }
    else off();
}
void off() {
    g_on = false;
    gunname::set(false);
    soft(game::me(), false);
    clear();
}
void tick(double now) {
    static double s_last = 0;
    const double wall = now - s_last;
    s_last = now;
    if (!g_on) return;
    const float dt = nocat::frameTime(float(std::clamp(wall, 0.0, 0.1)));  // the game's time: right in slow motion too
    if (wall > 0.1) {  // a hitch: what was covered meanwhile isn't a speed
        g_me.have = false;
        for (Thing& t : g_near) t.have = false;
    }
    const Ped me = game::me();
    if (!game::exists(me) || yes(ENTITY::IS_ENTITY_DEAD(me))) { g_me = Thing{}; soft(me, false); return; }
    static Ped s_who;
    if (s_who.valid() && s_who != me) weapons::giveMe(kGun);  // you're somebody else now
    s_who = me;
    portalfx::tick(now);
    if (busy()) { g_me.have = false; return; }
    if (shot(now, me)) place(me);
    const Entity mover = game::mover();
    if (!(g_me.e == mover)) { g_me = Thing{}; g_me.e = mover; }
    if (g_me.v.z < -3.f) g_safe = now + 1.5;
    soft(me, now < g_safe);
    if (!g_door[0].on || !g_door[1].on || !game::exists(mover)) { g_me.have = false; return; }
    follow(g_me, dt, true);
    rescue(now, mover);
    others(now, dt, mover, me);
}
std::string state() { return util::fmt("blue %s, purple %s, next %s, %d went through", g_door[0].on ? "open" : "shut", g_door[1].on ? "open" : "shut", g_next ? "purple" : "blue", g_passed); }
void testPlace(int which, const Vector3& at, const Vector3& n) { open(which, at, n, vec(0, 1, 0)); }
// In your hands now, while it's on: it never runs out and never needs a reload (weapons.cpp). Only this gun.
bool holding() { return g_on && game::exists(game::me()) && held(game::me()) == kGun; }
int testPassed() { return g_mine; }
void testSpeed(float* in, float* out) { *in = g_in; *out = g_out; }
bool testDoor(int which, Vector3* at, Vector3* n) { *at = g_door[which].at; *n = g_door[which].n; return g_door[which].on; }
}  // namespace nocat::portalgun
