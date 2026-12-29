// Three ways to look: into the corners while driving, from the chest, and from a drone. All MIT, licences in licenses/ported/views.txt.
//   Look Into Corners   DriveView, netscaper-74 and contributors, d60cfa8           github.com/netscaper-74/DriveView      ported_views_math.inl, _hook.inl
//   Bodycam             XS-GTA6-PS5, XyraL, 41f57da, misc/bodycam.cpp               github.com/XyraL/XS-GTA6-PS5           this file, _math.inl
//   Fly a Drone         XS-GTA6-PS5, misc/drone.cpp; ViceFPV, Claus, 409d403        github.com/Claus-GS/ViceFPV            ported_views_drone.inl, _math.inl
// One hook for all three (ported_views_hook.inl), in from the first use on.
#include "kerosene.h"
#include "seh.h"
#include "../nocat/midhook.h"
#include <windows.h>
#include <emmintrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace nocat { float lookInput(); }  // aimcam.cpp
namespace nocat::gearhint { void bar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v); }
namespace nocat::modes { bool alive(const Ped& p); bool loading(); const char* blocked(); const char* current(); }  // ported_modes.cpp

namespace nocat::ported_views {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }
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
template <size_t N> bool sig(uintptr_t rva, const uint8_t (&want)[N]) {
    uint8_t got[N] = {};
    return base() && peek(base() + rva, got, N) && !memcmp(got, want, N);
}
// What a ray hits first, but not NOT_THIS. WHAT -1: people and vehicles too, 1: walls and ground. HOW 7: through glass, 4: not.
bool ray(const Vector3& from, const Vector3& to, const Entity& notThis, int what, int how, Vector3* at, Vector3* wall = nullptr) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, what, notThis, how);
    if (h <= 0) return false;
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return false;  // GET_SHAPE_TEST_RESULT
    std::memcpy(at, end, sizeof *at);
    if (wall) std::memcpy(wall, normal, sizeof *wall);
    return std::isfinite(at->x) && std::isfinite(at->y) && std::isfinite(at->z);
}
bool inFirst() { const int m = firstperson::mode(); return m >= 0 ? m == 2 : yes(CAM::IS_FIRST_PERSON_CAMERA_ACTIVE(FALSE, FALSE, FALSE)); }
bool cutscene() { constexpr uint64_t kPlaying = 0x5729033625EDA6F2ull; return game::nativeOk(kPlaying) && yes(vh::invoke<BOOL>(kPlaying)); }
bool gameCamera() {  // the picture is the game's own camera that follows you
    return (yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) || firstperson::on()) && !yes(CAM::IS_CINEMATIC_CAM_RENDERING()) && !yes(CAM::IS_SCREEN_FADED_OUT()) && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) &&
           !cutscene() && !modes::loading() && !noclip::active() && !freecam::active() && !spooner::active() && !teleport::busy();
}
}  // namespace

#include "ported_views_math.inl"
namespace {
using sums::Vec;
using sums::Axes;
#include "ported_views_hook.inl"
#include "ported_views_drone.inl"

bool g_corners = false, g_body = false;
int g_strength = 100;
bool g_leaving = false;

// ---- the corners: how you drive, once a frame (DriveView src/game.cpp look, fromOutside) ----
bool driftCamera() {  // it already swings the view round the car: only one of the two does that. Its switch, found by its row
    static bool* s_row = nullptr;
    static double s_next = 0;
    if (!s_row && util::now() >= s_next) {
        s_next = util::now() + 5;
        for (int m = 0; m < ui::menuCount() && !s_row; ++m) for (const ui::Item& i : ui::get(m).items) if (i.b && !i.ref && (i.label == "Drift Camera" || i.key == "Drift Camera")) s_row = i.b;
    }
    return s_row && *s_row;
}
sums::Drive look(const Ped& me, float dt, bool chest) {
    static Vehicle s_was;
    static float s_heading = 0, s_speed = 0, s_turning = 0, s_pushing = 0, s_away = 0;
    static sums::SteeringSign s_sign;
    static sums::Looking s_look;
    sums::Drive d;
    d.live = gameCamera();
    const Vehicle v = game::vehicle();
    if (!d.live || !game::exists(v) || !yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) { s_was = Vehicle{}; return d; }
    d.vehicle = true;
    d.first = chest || inFirst();
    d.busy = yes(CAM::IS_GAMEPLAY_CAM_LOOKING_BEHIND()) || yes(CAM::IS_AIM_CAM_ACTIVE()) || yes(PLAYER::IS_PLAYER_FREE_AIMING(game::player()));
    const int kind = vh::invoke<int>(0xB9A1D69F41F0839Eull, v);  // GET_VEHICLE_CLASS
    d.bike = kind == 8 || kind == 13;
    d.flying = kind == 15 || kind == 16;
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(v), s = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, v, FALSE);  // GET_ENTITY_SPEED_VECTOR, in the world
    d.speed = (f.x * s.x + f.y * s.y + f.z * s.z) * 3.6f;
    const float heading = std::atan2(f.y, f.x) * sums::kDeg;
    if (!std::isfinite(d.speed) || !std::isfinite(heading)) { d.live = false; return d; }
    if (!(v == s_was)) s_was = v, s_turning = s_pushing = s_away = 0, s_look = {};
    else if (dt > 0.0005f) {
        const float k = sums::share(dt, 0.09f);  // a crash or a respawn is not a corner
        s_turning += (std::clamp(std::remainder(heading - s_heading, 360.f) / dt, -200.f, 200.f) - s_turning) * k;
        s_pushing += (std::clamp((d.speed - s_speed) / 3.6f / dt, -14.f, 14.f) - s_pushing) * k;
    }
    s_heading = heading; s_speed = d.speed;
    d.turning = s_turning; d.pushing = s_pushing;
    if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me) {  // your own steering, never a taxi driver's
        alignas(16) uint64_t value[2] = {};
        if (yes(vh::invoke<BOOL>(0x2FB102F52A8CC950ull, v, 0x74D5E091u, value))) {  // TRY_GET_VEHICLE_CONTROL_INPUT_VALUE, "steering"
            float x = 0;
            memcpy(&x, value, 4);
            if (std::isfinite(x)) d.steer = std::clamp(x, -1.f, 1.f);
        }
        d.steer *= s_sign.learn(d.steer, d.turning, d.speed, dt);
    }
    const float glance = CAM::GET_GAMEPLAY_CAM_RELATIVE_HEADING();
    d.glance = std::isfinite(glance) ? glance * sums::kDeg : 0.f;
    if (!d.first) {
        d.looking = s_look.step(nocat::lookInput() > 0.05f, d.busy, d.glance, dt) || driftCamera();
        const float away = game::dist(CAM::GET_GAMEPLAY_CAM_COORD(), game::coords(v));
        s_away = !(away > 1.f && away < 25.f) ? 0.f : s_away > 0 ? s_away + (away - s_away) * sums::share(dt, 0.15f) : away;
        d.away = s_away;
    }
    return d;
}

// ---- the bodycam ----
sums::Chest g_chest;
uintptr_t g_on = 0;       // what it hangs on now, 0: it doesn't show
Entity g_onWhat;
double g_bodySince = 0;
const char* g_bones = "";  // the neck it found; "": none, then the picture doesn't sway
uintptr_t pedAt(const Ped& p) {  // the game's own way from a handle to the person (restricted.cpp, objectOf)
    static const uint8_t kIs[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F};
    static const bool s_ok = sig(0x526E340, kIs);
    if (!s_ok) return 0;
    Ped h = p;
    NC_TRY { return reinterpret_cast<uintptr_t (*)(const Entity*)>(base() + 0x526E340)(&h); } NC_EXCEPT(0) { return 0; }
    return 0;
}
void (*varClear())(uint32_t) { static const auto f = reinterpret_cast<void (*)(uint32_t)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "timecycleVarClear"))); return f; }
BOOL (*varSet())(uint32_t, float) { static const auto f = reinterpret_cast<BOOL (*)(uint32_t, float)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "timecycleVarSet"))); return f; }
bool g_lens = false;
void lens(bool on, double now) {  // the bent edges of a small wide lens; the middle, where you aim, stays where it is
    static double s_again = 0;
    if (!varSet() || !varClear() || (!on && !g_lens) || (on && g_lens && now < s_again)) return;
    s_again = now + 1;
    if (on) { varSet()(util::joaat("lens_dist_coeff"), 0.4f); varSet()(util::joaat("lens_dist_use_auto_scaling"), 1.f); }
    else for (const char* n : {"lens_dist_coeff", "lens_dist_use_auto_scaling"}) varClear()(util::joaat(n));
    g_lens = on;
}
Vec boneAt(const Ped& p, const char* name, const Vector3& mid) {  // z -99: there is none
    const Vector3 b = PED::GET_PED_BONE_COORDS(p, util::joaat(name), Vector3{});
    const float d = game::dist(b, mid);
    return std::isfinite(d) && d > 0.005f && d < 2.2f ? Vec{b.x, b.y, b.z} : Vec{0, 0, -99};
}
bool wantsBody(const Ped& me) { return g_body && !drone::g_on && modes::alive(me) && gameCamera(); }
void chest(const Ped& me, pic::Word& w, float dt, double now) {
    const Vehicle v = game::vehicle();
    const bool rides = game::exists(v) && yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE));
    const Entity on = rides ? Entity(v) : Entity(me);
    vmods::Info in;
    const uintptr_t at = rides ? (vmods::inspect(on, &in) ? uintptr_t(in.vehicle) : 0) : pedAt(me);
    pic::Pose p;
    Axes a;
    if (!at || !peek(at + pic::kEntityId, &w.id, 4) || !peek(at + 0x40, &p, sizeof p) || !pic::bodyAxes(p, &a)) { g_on = 0; return; }
    if (!(on == g_onWhat) || !g_on) g_chest = {}, g_onWhat = on, g_bodySince = g_on ? g_bodySince : now;
    g_on = at;
    const Vector3 mid = game::coords(me), own = game::coords(on);
    static int s_neck = 0;  // bodies differ in what their neck is called
    static const char* const kNeck[] = {"skel_neck_1", "skel_neck0", "skel_neck1", "skel_neck_0", "skel_neck", "skel_head"};
    Vec neck = boneAt(me, kNeck[s_neck], mid);
    for (int i = 0; i < 6 && neck.z < -90; ++i) neck = boneAt(me, kNeck[s_neck = i], mid);
    const Vec hips = boneAt(me, "skel_pelvis", mid);
    g_bones = neck.z > -90 && hips.z > -90 ? kNeck[s_neck] : "";
    const Vec place = neck.z > -90 && hips.z > -90 ? hips + (neck - hips) * 0.7f : Vec{mid.x, mid.y, mid.z + 0.35f};  // XS placeOnBody
    const Vec off = place - Vec{own.x, own.y, own.z};
    g_chest.step({sums::dot(off, a.r), sums::dot(off, a.f), sums::dot(off, a.u)}, dt);
    w.body = true;
    w.on = at;
    w.chest = g_chest.at; w.roll = g_chest.roll; w.pitch = g_chest.pitch;
    w.aims = yes(PLAYER::IS_PLAYER_FREE_AIMING(game::player())) || yes(CAM::IS_AIM_CAM_ACTIVE()) || yes(PED::IS_PED_SHOOTING(me));
    // How far away what the game's camera has in its middle is: the crosshair has to stay on that. From beside you on, not from behind you.
    const Vector3 eye = CAM::GET_GAMEPLAY_CAM_COORD(), r = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float k = game::rotIsDegrees() ? 1.f / sums::kDeg : 1.f;
    const Vec f = sums::axesOf({{}, r.x * k, r.z * k, 0}).f, e{eye.x, eye.y, eye.z};
    static float s_far = 60;
    if (w.aims) {
        const float skip = std::max(0.3f, sums::dot(Vec{mid.x, mid.y, mid.z} - e, f) + 1.f);  // past you and the gun in your hands
        Vector3 hit;
        const Vec from = e + f * skip, to = e + f * 150.f;
        const float is = ray(drone::at3(from), drone::at3(to), on, -1, 7, &hit) ? game::dist(hit, eye) : 150.f;
        s_far = 1.f / (1.f / s_far + (1.f / std::max(is, 1.f) - 1.f / s_far) * sums::share(dt, 0.04f));
    } else s_far = 60;
    w.far_ = s_far;
    w.ahead = 0.28f;
    if (!rides) {  // chest to a wall: not through it
        const Vec flat = sums::unit({f.x, f.y, 0});
        Vector3 hit;
        if (ray(drone::at3(place), drone::at3(place + flat * 0.45f), on, 1, 4, &hit)) w.ahead = std::clamp(sums::length(drone::of(hit) - place) - 0.17f, 0.f, 0.28f);
    }
}
// A dark strip with the red light, REC and the game's clock: the colours, the round corners and the way in of our other strips (hud:: in interface.inl), as large on every
// screen. Under where the game shows your health and the menu its messages.
void drawBody(double now) {
    if (!g_on || ui::hidden() || ui::isOpen()) return;
    static const auto s_poly = reinterpret_cast<void (*)(const float*, int, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "drawPoly")));
    constexpr float kX = 40, kY = 168, kHigh = 42, kIn = 16, kDot = 12, kText = 21;  // at 1080p
    const float py = 1.f / 1080.f, px = py / std::max(0.5f, ui::winAspect()), mid = (kY + kHigh / 2) * py;
    const auto round = [&](float x, float y, float w, float h, float r, uint32_t c) {
        if (!s_poly) return ui::rect(x * px, y * py, w * px, h * py, c);
        float p[64];
        for (int i = 0; i < 32; ++i) {  // 8 points on each corner
            const float t = (float(i / 8) + float(i % 8) / 7.f) * 1.5707963f;
            p[i * 2] = ((i / 8 == 1 || i / 8 == 2 ? x + r : x + w - r) + r * std::cos(t)) * px;
            p[i * 2 + 1] = ((i / 8 < 2 ? y + h - r : y + r) + r * std::sin(t)) * py;
        }
        s_poly(p, 32, c);
    };
    const float rec = ui::textWidth("REC", kText * py) / px, clock = ui::textWidth("00:00", kText * py) / px;
    round(kX, kY, kIn + kDot + 9 + rec + 16 + clock + kIn, kHigh, 10, 0x16161AFFu);
    if (std::fmod(now - g_bodySince, 1.2) < 0.7) round(kX + kIn, kY + (kHigh - kDot) / 2, kDot, kDot, kDot / 2, 0xFF4A3DFFu);
    ui::text("REC", (kX + kIn + kDot + 9) * px, mid, kText * py, 0xE6E6EAFFu, 0);
    ui::text(util::fmt("%02d:%02d", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES()), (kX + kIn + kDot + 9 + rec + 16) * px, mid, kText * py, 0xE6E6EAFFu, 0);
}

int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (!ui::get(m).copies && ui::get(m).title == title) return m; return -1; }
template <class F> void behind(const char* page, const char* row, F&& rows) {  // new rows right behind the one called ROW, else at the end
    const int p = pageOf(page);
    if (p < 0) return util::log("views: no page %s", page);
    std::vector<ui::Item>& all = ui::get(p).items;
    const size_t n = all.size();
    rows(ui::get(p));
    for (size_t i = 0; i < n; ++i) if (all[i].label == row || all[i].key == row) { std::rotate(all.begin() + long(i) + 1, all.begin() + long(n), all.end()); return; }
}
void letGo() {
    drone::stop();
    lens(false, 0);
    g_on = 0;
    pic::say({});
}
}  // namespace

void install() {
    util::onPluginUnload([] { g_leaving = true; letGo(); pic::takeOut(); });
    behind("Creator & Freecam", "Freecam FOV", [](ui::Menu& m) {
        m.toggle("Fly a Drone", &drone::g_want, "Fly a camera drone from where you stand. You stay there, safe, until you press {B}.").noSave()
            .integer("Drone Speed", &drone::g_top, 10, 50, 5, "%d m/s", "How fast it flies at most.")
            .toggle("Drone Explodes", &drone::g_boom, "It blows up when you fly it into something, and you're back.");
    });
    behind("Creator & Freecam", "Keep Aim Zoom", [](ui::Menu& m) {
        m.toggle("Look Into Corners", &g_corners, "While driving, the view turns into the corner, widens with speed and closes in when you brake.")
            .integer("Corner Strength", &g_strength, 25, 200, 25, "%d%%", "How far the view turns and widens.")
            .toggle("Bodycam", &g_body, "See the game through a camera on your chest, on foot and driving. You aim and shoot as always.");
    });
}

void tick(double) {
    static double s_last = util::now();
    static bool s_told = false, s_said = false;
    const double now = util::now();
    const float dt = float(std::clamp(now - s_last, 0.0, 0.1));
    s_last = now;
    const bool any = g_corners || g_body || drone::g_want || drone::g_on;
    if (g_leaving || (!any && !s_told && drone::g_padTill <= now)) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) { if (drone::g_on) drone::stop(); if (s_told) { lens(false, now); g_on = 0; pic::say({}); s_told = false; } return; }
    const bool hook = !any || pic::ready();
    if (!hook && pic::g_cant && (g_corners || g_body)) {
        g_corners = g_body = false;
        if (!s_said) { s_said = true; util::notify("Look Into Corners and Bodycam can't run on this game version"); }
    }
    if (hook && any) pic::hairTick();
    drone::tick(now, dt);  // (without the hook it still flies, only less smoothly)
    pic::Word w;
    w.at = pic::clock();
    peek(base() + pic::kGameMs, &w.ms, 4);
    const bool body = hook && wantsBody(me);
    if (body) chest(me, w, dt, now); else g_on = 0;
    lens(g_on != 0, now);
    w.corners = g_corners && !drone::g_on;
    w.strength = float(g_strength) / 100.f;
    if (w.corners) w.drive = look(me, dt, g_on != 0);
    w.drone = drone::g_on;
    w.fly = drone::g_d; w.sticks = drone::g_s;
    pic::say(w);  // once more after the last switch went off: the view eases back by itself
    s_told = any;
    drawBody(now);
    drone::draw();
}

void off() {
    g_corners = g_body = drone::g_want = drone::g_boom = false;
    letGo();
}

}  // namespace nocat::ported_views
