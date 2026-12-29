// Real Snow: white ground, roofs, cars and plants, falling flakes, and footprints and tyre tracks as a switch of its own.
//   gta6trainer (src/snow*.cpp, src/snow*.hpp), the gta6master contributors, 87144f5 (MIT). The licence is in licenses/ported/snow.txt.
// The game has no snow. This draws it into the game's Direct3D 12 frame, before the game's own lighting, so shadows and lamps fall on it.
// What it needs in the frame is found while it is on: four functions of the runtime and one pointer are hooked then, and none when it is
// off. It draws in command lists of its own; the game's are only watched. When a hook, a shader or the picture itself isn't there, it
// goes off by itself and says so. The copied parts are in the ported_snow_*.inl files beside this one.
#define WIDL_EXPLICIT_AGGREGATE_RETURNS  // as Microsoft's compiler returns a struct from a COM method
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

extern HMODULE g_module;  // main.cpp

namespace nocat::ported_flight { bool pictureIdle(); }  // the UFO's picture has let go of the graphics functions
namespace nocat::ported_snow {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base_address() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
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
void say_log(const std::string& line) { util::log("%s", line.c_str()); }
namespace fault_guard {
template <class F> bool guarded(F&& f, std::uint32_t* code = nullptr) noexcept {
    NC_TRY { f(); return true; } NC_EXCEPT(0) { if (code) *code = std::uint32_t(GetExceptionCode()); return false; }
    return false;
}
}  // namespace fault_guard
}  // namespace

#include "ported_snow_tracks.inl"
#include "ported_snow_shaders.inl"
#include "ported_snow_render.inl"
#include "ported_snow_contacts.inl"

namespace {
// ---- no rain while it snows (src/snow_rain.cpp) ----
// The weather (0xE5F880, once a frame) looks its rain up by name, and from that come the drops, their sound and the wet streets. Told
// that there is none, it ends the rain by itself: nothing is written into the weather or given back to it.
constexpr uintptr_t kLookup = 0x00E5FB90, kQuestion = 0x00E5F8B6;
constexpr uint8_t kLookupBytes[51] = {
    0x8B, 0x15, 0xC6, 0x00, 0x01, 0x09, 0xB8, 0xFF, 0xFF, 0xFF, 0xFF, 0x48, 0x85, 0xD2, 0x74, 0x1E, 0x4C,
    0x8B, 0x0D, 0xB9, 0x00, 0x01, 0x09, 0x45, 0x31, 0xC0, 0x41, 0x39, 0x09, 0x74, 0x10, 0x49, 0xFF, 0xC0,
    0x49, 0x81, 0xC1, 0x40, 0x02, 0x00, 0x00, 0x4C, 0x39, 0xC2, 0x75, 0xEC, 0xC3, 0x44, 0x89, 0xC0, 0xC3};
constexpr uint8_t kQuestionBytes[12] = {0xB9, 0x3D, 0x72, 0x47, 0xE9, 0xE8, 0xD0, 0x02, 0x00, 0x00, 0x89, 0xC6};  // mov ecx, the rain; call it; mov esi, eax
constexpr uint32_t kRainEffect = 0xE947723D;
using Lookup = int32_t (*)(uint32_t);
void* g_lookup = nullptr;
std::atomic<int> g_inLookup{0};
std::atomic<unsigned> g_refused{0};
int g_rainHook = 0;
int32_t rainLookup(uint32_t name) {
    if (name == kRainEffect) { g_refused.fetch_add(1, std::memory_order_relaxed); return -1; }
    g_inLookup.fetch_add(1);
    const int32_t index = reinterpret_cast<Lookup>(g_lookup)(name);
    g_inLookup.fetch_sub(1);
    return index;
}
void rainOut() {
    if (g_rainHook) return;
    const uintptr_t b = base_address();
    uint8_t q[sizeof kQuestionBytes];
    if (b && hookFns().hook && peek(b + kQuestion, q, sizeof q) && !memcmp(q, kQuestionBytes, sizeof q))
        g_rainHook = hookFns().hook(g_module, reinterpret_cast<void*>(b + kLookup), reinterpret_cast<void*>(&rainLookup), &g_lookup, kLookupBytes, int(sizeof kLookupBytes));
    g_refused = 0;
    util::log("real snow: %s", g_rainHook ? "no rain while it snows" : "the rain's code isn't the expected one, so it can rain while it snows");
}
void rainBack() {
    if (!g_rainHook) return;
    if (!yes(hookFns().unhook(g_rainHook))) util::log("real snow: the rain's hook could not be taken out");
    g_rainHook = 0;
    util::log("real snow: it may rain again (it was asked for %u times)", g_refused.load());
}

// ---- the camera for it (src/snow.cpp) ----
bool g_on = false, g_tracksOn = true;
int g_falling = 80, g_ground = 100;
unsigned g_frame = 0, g_roofWait = 0;
int g_roofProbe = 0;
bool g_roofed = false, g_inside = false, g_insideSeen = false, g_tracking = false;
uint64_t g_insideSince = 0;
bool finite(const Vector3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
void roof(const Vector3& cam, const Ped& me) {  // something above the camera within 25 m: a bridge, a porch, the car's roof
    if (g_roofProbe) {
        alignas(16) uint64_t hit[2] = {}, at[2] = {}, normal[2] = {}, entity[2] = {};
        const uint32_t state = vh::invoke<uint32_t>(0xAEF704E212175383ull, g_roofProbe, hit, at, normal, entity, FALSE);
        if (state != 2 && ++g_roofWait < 8) return;
        g_roofProbe = 0;
        if (state == 2) g_roofed = (hit[0] & 0xFF) != 0;
        return;
    }
    if (g_frame % 10) return;
    g_roofWait = 0;
    g_roofProbe = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(game::vec(cam.x, cam.y, cam.z + 0.1f), game::vec(cam.x, cam.y, cam.z + 25.f), 31, me, 0);
}
void inside(const Ped& me) {  // the game's interiors reach over porches and gardens, so one only counts below a roof, and once it has lasted
    const bool seen = INTERIOR::GET_INTERIOR_FROM_ENTITY(me) != 0 && g_roofed;
    const uint64_t now = GetTickCount64();
    if (seen != g_insideSeen) g_insideSeen = seen, g_insideSince = now;
    if (seen != g_inside && now - g_insideSince >= 700) g_inside = seen;
}
bool camera(const Ped& me) {
    ++g_frame;
    const Vector3 at = CAM::GET_FINAL_RENDERED_CAM_COORD(), rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    float fov = CAM::GET_FINAL_RENDERED_CAM_FOV();
    const float nearPlane = CAM::_0x5C1AA3DF0CD60C71();
    if (!std::isfinite(nearPlane) || nearPlane <= 0.f || nearPlane > 5.f || !finite(at) || !finite(rot) || !std::isfinite(fov) || fov <= 0.f) return false;
    if (fov > 3.1f) fov *= 0.01745329252f;  // degrees
    roof(at, me);
    if (g_frame % 10 == 5) inside(me);
    // radians: x pitch, y roll, z yaw; yaw 0 looks along +Y
    const float sp = std::sin(rot.x), cp = std::cos(rot.x), sr = std::sin(rot.y), cr = std::cos(rot.y), sy = std::sin(rot.z), cy = std::cos(rot.z);
    const float right[3] = {cy, sy, 0.f}, up[3] = {sy * sp, -cy * sp, cp};
    snow_render::Camera c{};
    c.position[0] = at.x, c.position[1] = at.y, c.position[2] = at.z;
    c.forward[0] = -sy * cp, c.forward[1] = cy * cp, c.forward[2] = sp;
    for (int i = 0; i < 3; ++i) c.right[i] = right[i] * cr - up[i] * sr, c.up[i] = up[i] * cr + right[i] * sr;
    c.tan_y = std::tan(std::clamp(fov, 0.02f, 2.6f) * 0.5f);
    c.near_plane = nearPlane;
    c.outdoors = g_inside ? 0.f : 1.f;
    c.shelter = g_roofed ? 7.f : 0.f;
    snow_render::set_camera(c);
    if (g_tracksOn && !snow_contacts::stopped()) g_tracking = true, snow_contacts::tick(c.position, c.forward, float(g_falling) / 100.f);
    return true;
}
bool works() {
    for (uint64_t n : {0x13D4BE90ACAD1FDAull, 0x7A22D9359FD97A42ull, 0xE1AF7095FB508868ull, 0x5C1AA3DF0CD60C71ull, 0xA89B909E4BE89767ull, 0x5CE1AA79C886F927ull, 0xAEF704E212175383ull})
        if (!game::nativeOk(n)) return false;
    return hookFns().hook && hookFns().unhook && GetModuleHandleW(L"d3d12.dll");
}
void tracksOff(bool forgetMarks) {
    if (!g_tracking) return;
    g_tracking = false;
    snow_contacts::reset();
    if (forgetMarks) snow_render::set_tracks({});
}
void letGo() {  // the plugin goes: everything out now, not over the next frames
    g_on = false;
    rainBack();
    for (int i = 0; i < 200 && g_inLookup.load() > 0; ++i) Sleep(1);
    if (snow_render::stop_now()) return;
    HMODULE self = nullptr;  // something of it can still run: its code stays where it is
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(reinterpret_cast<void*>(&letGo)), &self);
    util::log("real snow: it couldn't be taken out completely, so this menu's code stays in memory");
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    const int page = ui::create("Real Snow", "nocat_snow");
    ui::get(page).toggle("Real Snow", &g_on, "Snow falls and streets, roofs, cars and plants turn white. It only looks slippery, and it costs some frame rate.", [] {
            if (!g_on) return;
            if (!works()) { g_on = false; return util::notify("Real Snow doesn't work with this game version"); }
            if (snow_render::idle()) util::notify("Getting the snow ready. This takes a few seconds");
        }).noSave().exp()
        .integer("Snowfall", &g_falling, 10, 100, 10, "%d%%", "How many flakes fall.")
        .integer("Snow on the Ground", &g_ground, 10, 100, 10, "%d%%", "How thick the white cover is.")
        .toggle("Footprints and Tracks", &g_tracksOn, "Feet and tyres leave marks in the snow near you. New snow fills them again.", [] {
            if (g_tracksOn && snow_contacts::stopped()) g_tracksOn = false, util::notify("Footprints don't work with this game version");
        }).exp();
    if (const int m = pageOf("Time & Weather"); m >= 0) ui::get(m).link("Real Snow", page, "White streets and falling flakes, with footprints if you like.");
    else util::log("ported_snow: no page Time & Weather");
}

void tick(double) {
    if (!g_on && snow_render::idle()) return;
    static uint32_t s_timer = 0;
    static uint64_t s_moved = 0;
    const Ped me = game::me();
    const bool there = me.valid() && game::exists(me);
    const uint32_t timer = there ? uint32_t(MISC::GET_GAME_TIMER()) : s_timer;
    const uint64_t now = GetTickCount64();
    if (timer != s_timer) s_timer = timer, s_moved = now;
    const bool running = there && now - s_moved < 250 && !yes(CAM::IS_SCREEN_FADED_OUT()) && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    if (g_on && snow_render::idle()) {
        if (!running || !ported_flight::pictureIdle()) return;  // wait for a picture to look for, and for the UFO's to let go
        snow_render::start(&say_log);
    }
    bool snowing = g_on && there;
    if (snowing) camera(me);
    if (!g_tracksOn || !g_on) tracksOff(g_on);
    if (g_tracksOn && snow_contacts::stopped()) g_tracksOn = false, util::notify("Footprints and Tracks stopped: they didn't work here. The snow stays");
    snow_render::set_amounts(snowing ? float(g_falling) / 100.f : 0.f, snowing ? float(g_ground) / 100.f : 0.f);
    if (!snow_render::step(running)) {
        g_on = false;
        util::notify("Real Snow is off again: %s", snow_render::why());
    } else if (g_on && snow_render::drawing()) rainOut();
    if (!g_on && snow_render::melted()) rainBack(), snow_render::stop();  // the last of it is gone, so the game's functions are left alone again
}

bool day(int falling, int ground) {  // Snow Day and White Christmas
    if (!works()) { util::notify("Real Snow doesn't work with this game version"); return false; }
    if (!g_on && snow_render::idle()) util::notify("Getting the snow ready. This takes a few seconds");
    g_falling = falling, g_ground = ground;
    return g_on = true;
}
bool isOn() { return g_on; }
void off() { g_on = false; }  // it melts within three seconds, and then its hooks go

}  // namespace nocat::ported_snow
