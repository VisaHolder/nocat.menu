// The metal saucer around "Fly a UFO": what ported_flight_render.inl needs from the game every frame, and when it runs at all. Part of
// ported_flight.cpp. The camera and the clock check are ported_snow.cpp's. While no saucer flies, nothing is hooked.
namespace {
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
struct HookFns {
    int (*hook)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    BOOL (*unhook)(int) = nullptr;
};
const HookFns& hookFns() {
    static const HookFns k = [] {
        HookFns f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            f.hook = reinterpret_cast<decltype(f.hook)>(reinterpret_cast<void*>(GetProcAddress(m, "hookInstall")));
            f.unhook = reinterpret_cast<decltype(f.unhook)>(reinterpret_cast<void*>(GetProcAddress(m, "hookRemove")));
        }
        return f;
    }();
    return k;
}
namespace fault_guard {
template <class F> bool guarded(F&& f) noexcept {
    NC_TRY { f(); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
}  // namespace fault_guard
}  // namespace

#include "ported_flight_shader.inl"
#include "ported_flight_render.inl"

namespace {
void sayLog(const std::string& line) { util::log("%s", line.c_str()); }
bool flagged(BOOL b) { return (b & 0xFF) != 0; }
double g_asked = -100;    // when a saucer last wanted to be drawn
double g_retry = 0;       // after it didn't work
bool g_plain = false;     // the lab: the game's ship alone, and nothing hooked
bool g_steady = false;    // the lab: no light show, for pictures that can be compared
// The camera is the one of the last picture. The ship's place then was either the one it has now or the one before: whichever moves more
// evenly before the camera is the right one.
struct Pose { float at[3] = {}, x[3] = {}, y[3] = {}, z[3] = {}; bool good = false; };
struct { Entity who; Pose before; float was[2][2] = {}, shake[2] = {}; int seen = 0; bool now = false; } g_pair;

bool saucerWorks() {
    static const bool k = [] {
        for (uint64_t n : {0x13D4BE90ACAD1FDAull, 0x7A22D9359FD97A42ull, 0xE1AF7095FB508868ull, 0x5C1AA3DF0CD60C71ull}) if (!game::nativeOk(n)) return false;  // the camera's
        return true;
    }();
    return k && hookFns().hook && hookFns().unhook && GetModuleHandleW(L"d3d12.dll");
}
bool cameraNow(saucer_render::Camera* c) {
    const Vector3 at = CAM::GET_FINAL_RENDERED_CAM_COORD(), rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    float fov = CAM::GET_FINAL_RENDERED_CAM_FOV();
    const float nearPlane = CAM::_0x5C1AA3DF0CD60C71();
    if (!std::isfinite(nearPlane) || nearPlane <= 0.f || nearPlane > 5.f || !std::isfinite(at.x + at.y + at.z + rot.x + rot.y + rot.z + fov) || fov <= 0.f) return false;
    if (fov > 3.1f) fov *= 0.01745329252f;  // degrees
    const float sp = std::sin(rot.x), cp = std::cos(rot.x), sr = std::sin(rot.y), cr = std::cos(rot.y), sy = std::sin(rot.z), cy = std::cos(rot.z);
    const float right[3] = {cy, sy, 0.f}, up[3] = {sy * sp, -cy * sp, cp};
    c->position[0] = at.x, c->position[1] = at.y, c->position[2] = at.z;
    c->forward[0] = -sy * cp, c->forward[1] = cy * cp, c->forward[2] = sp;
    for (int i = 0; i < 3; ++i) c->right[i] = right[i] * cr - up[i] * sr, c->up[i] = up[i] * cr + right[i] * sr;
    c->tan_y = std::tan(std::clamp(fov, 0.02f, 2.6f) * 0.5f);
    c->near_plane = nearPlane;
    return true;
}
Pose poseOf(const Entity& e) {
    Pose p;
    const Vector3 m = game::coords(e), at = game::offset(e, 0.f, 0.f, -0.6f), to[3] = {game::offset(e, 10.f, 0.f, 0.f), game::offset(e, 0.f, 10.f, 0.f), game::offset(e, 0.f, 0.f, 10.f)};
    p.at[0] = at.x, p.at[1] = at.y, p.at[2] = at.z;
    float* const axes[3] = {p.x, p.y, p.z};
    p.good = std::isfinite(at.x + at.y + at.z);
    for (int i = 0; i < 3; ++i) {
        const float x = to[i].x - m.x, y = to[i].y - m.y, z = to[i].z - m.z, l = std::sqrt(x * x + y * y + z * z);
        if (!(l > 9.f && l < 11.f)) p.good = false;
        axes[i][0] = x / l, axes[i][1] = y / l, axes[i][2] = z / l;
    }
    return p;
}
float away(const Pose& p, const saucer_render::Camera& c) { return std::sqrt((p.at[0] - c.position[0]) * (p.at[0] - c.position[0]) + (p.at[1] - c.position[1]) * (p.at[1] - c.position[1]) + (p.at[2] - c.position[2]) * (p.at[2] - c.position[2])); }

void saucerLetGo() {  // the plugin goes: everything out now, not over the next frames
    if (saucer_render::stop_now()) return;
    HMODULE self = nullptr;  // something of it can still run: its code stays where it is
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(reinterpret_cast<void*>(&saucerLetGo)), &self);
    util::log("ufo picture: it couldn't be taken out completely, so this menu's code stays in memory");
}
void saucerTick(double t) {
    const bool wanted = t - g_asked < 0.15;
    if (!wanted) saucer_render::set_shown(false);
    if (saucer_render::idle()) {
        // Real Snow works at the same places in the frame, and only one can: the snow goes first.
        if (!wanted || t < g_retry || ported_snow::isOn() || !ported_snow::snow_render::idle() || !saucerWorks()) return;
        saucer_render::start(&sayLog);
    }
    static uint32_t s_timer = 0;
    static uint64_t s_moved = 0;
    const uint32_t timer = uint32_t(MISC::GET_GAME_TIMER());
    const uint64_t now = GetTickCount64();
    if (timer != s_timer) s_timer = timer, s_moved = now;
    const bool running = now - s_moved < 250 && !flagged(CAM::IS_SCREEN_FADED_OUT()) && !flagged(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    if (ported_snow::isOn() || t - g_asked > 3.0) saucer_render::stop();
    if (!saucer_render::step(running)) {
        g_retry = t + 60.0;
        util::log("ufo picture: not possible now (%s): the game's own ship stays", saucer_render::why());
    }
}
}  // namespace

// extras_fun.cpp, every frame while the UFO flies: draw it here. It shows from the next frames on; saucerSeen says when the game's ship can go.
void saucer(const Entity& e, const SaucerLook& look) {
    const double t = util::now();
    if (g_plain) { g_asked = -100; return saucer_render::set_shown(false); }
    g_asked = t;
    if (saucer_render::idle()) return saucer_render::set_shown(false);
    saucer_render::Camera c{};
    const Pose p = poseOf(e);
    if (!p.good || !cameraNow(&c)) return saucer_render::set_shown(false);
    if (!(g_pair.who == e)) g_pair = {}, g_pair.who = e;
    const Pose& old = g_pair.before.good ? g_pair.before : p;
    const float d[2] = {away(old, c), away(p, c)};
    if (std::fabs(d[1] - g_pair.was[1][0]) > 25.f) g_pair.seen = 0;  // put somewhere else, or another camera
    if (++g_pair.seen > 3) {
        for (int i = 0; i < 2; ++i) g_pair.shake[i] = g_pair.shake[i] * 0.97f + std::fabs(d[i] - 2.f * g_pair.was[i][0] + g_pair.was[i][1]) * 0.03f;
        const float mine = g_pair.shake[g_pair.now], other = g_pair.shake[!g_pair.now];
        if (g_pair.seen > 60 && mine > 0.02f && other < mine * 0.6f) g_pair.now = !g_pair.now, g_pair.seen = 4;
    }
    for (int i = 0; i < 2; ++i) g_pair.was[i][1] = g_pair.was[i][0], g_pair.was[i][0] = d[i];
    const Pose& at = g_pair.now ? p : old;
    saucer_render::Ship s{};
    memcpy(s.at, at.at, sizeof s.at); memcpy(s.x, at.x, sizeof s.x); memcpy(s.y, at.y, sizeof s.y); memcpy(s.z, at.z, sizeof s.z);
    SaucerLook show = look;
    if (g_steady) show = {{0.78f, 0.88f, 1.f}, 1.f, 0.f, false, look.beam};
    memcpy(s.colour, show.colour, sizeof s.colour);
    s.lamps = show.lamps; s.step = show.step; s.wild = show.wild ? 1.f : 0.f; s.glow = 1.f; s.beam = show.beam ? 1.f : 0.f;
    const float hour = float(CLOCK::GET_CLOCK_HOURS()) + float(CLOCK::GET_CLOCK_MINUTES()) / 60.f, turn = 3.14159265f * std::clamp((hour - 6.f) / 14.f, 0.f, 1.f);
    s.day = std::clamp(std::min(hour - 5.5f, 20.3f - hour), 0.f, 1.f);
    float sun[3] = {std::cos(turn), -0.45f, std::max(std::sin(turn), 0.25f)};  // GUESS: east in the morning, south at noon
    if (s.day <= 0.f) sun[0] = 0.2f, sun[1] = -0.3f, sun[2] = 0.9f;
    const float l = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
    for (int i = 0; i < 3; ++i) s.sun[i] = sun[i] / l;
    saucer_render::set(c, s);
    saucer_render::set_shown(d[1] > 4.f && !ported_snow::isOn());  // not from inside it
    g_pair.before = p;
}
void saucerSoon() { saucer_render::set_shown(false); g_asked = util::now() + 2.0; }  // one is being made: getting ready takes a second
bool saucerSeen() { return saucer_render::drawing() && saucer_render::seen() > 0.99f; }
