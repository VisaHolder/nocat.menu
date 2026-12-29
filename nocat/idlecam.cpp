// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Camera > No AFK Camera: the game's slow cinematic view after a while without input never starts.
// The camera director asks whether a cinematic view is allowed before it starts one (0x04167360): not while a script holds it at "no".
#include "main.h"
#include "natives.h"
#include "core.h"
#include "engine.h"
#include <cmath>
#include <cstring>
#include <string>
#include "fastmem.h"
#include "midhook.h"
#include <atomic>
namespace nocat {
bool g_noIdleCam = true;  // on unless you turn it off
bool idleCamera() { return vh::invoke<BOOL>(0xCE552407408387F8ull) != FALSE; }  // CAMERA::IS_CINEMATIC_CAM_RENDERING: any cinematic view
// The game keeps "no" until it's taken back: the one bit that call sets (director +0x3F6, 0x40), cleared when the setting goes off.
static void allowAgain() {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || getGameVersion() != 1794606036u) return;
    uint64_t director = 0;
    uint8_t flags = 0;
    if (!memRead(reinterpret_cast<void*>(base + 0x98C1478), &director, 8) || !director || !memRead(reinterpret_cast<void*>(director + 0x3F6), &flags, 1)) return;
    if (flags & 0x40) { flags &= uint8_t(~0x40); memWrite(reinterpret_cast<void*>(director + 0x3F6), &flags, 1); }
}
// The game can wipe that bit itself, and a call ten times a second leaves it a gap. After a while without input one frame is enough
// for the view to start. So while the view is held at "no" the bit is also set right where the director reads it, every frame.
static std::atomic<bool> g_hold{false};
static std::atomic<bool> g_oldWay{false};  // only the test sets it
static std::atomic<uint32_t> g_wiped{0};  // how often it was found wiped
static mid::Hook g_hook, g_wipeHook;
static void directorAsks(mid::Context& v) {  // 0x04167F35, just before the director reads its marks: rcx is the director
    if (!g_hold.load(std::memory_order_relaxed) || g_oldWay.load(std::memory_order_relaxed)) return;
    uint8_t* const f = reinterpret_cast<uint8_t*>(v.rcx + 0x3F6);
    if ((f[0] & 0x40) && !(f[1] & 1)) return;
    f[0] |= 0x40, f[1] &= uint8_t(~1);
    g_wiped.fetch_add(1, std::memory_order_relaxed);
}
// 0x041687A0, the game's own "take it back": it only touches three bytes of the director. While the view is held off it gets an empty one,
// so the mark isn't gone for the rest of that frame either.
static void wipeAsked(mid::Context& v) {
    static uint8_t s_nobody[0x400];
    if (!g_hold.load(std::memory_order_relaxed) || g_oldWay.load(std::memory_order_relaxed)) return;
    v.rcx = reinterpret_cast<uint64_t>(s_nobody);
    g_wiped.fetch_add(1, std::memory_order_relaxed);
}
static void takeOut() {
    g_hold = false;
    if (!g_hook && !g_wipeHook) return;
    g_hook.reset();
    g_wipeHook.reset();
    mid::restore();
}
static void putIn() {
    static bool s_tried = false;
    static int s_failed = 0;
    if (!s_tried) {
        s_tried = true;
        const uintptr_t at = reinterpret_cast<uintptr_t>(getGameBase()) + 0x4167F35;
        static const uint8_t want[] = {0x48, 0x8B, 0x15, 0xFC, 0xEE, 0x9E, 0x06, 0x48, 0x89, 0xCE};
        uint8_t is[sizeof want] = {};
        if (getGameVersion() == 1794606036u && getGameBase() && memRead(reinterpret_cast<void*>(at), is, sizeof is) && !memcmp(is, want, sizeof is) && util::onPluginUnload(takeOut)) {
            g_hook = mid::prepare(at, directorAsks);
            const uintptr_t wipe = reinterpret_cast<uintptr_t>(getGameBase()) + 0x41687A0;
            static const uint8_t is2[] = {0x80, 0xA1, 0xF6, 0x03, 0x00, 0x00, 0x9F};
            if (memRead(reinterpret_cast<void*>(wipe), is, sizeof is2) && !memcmp(is, is2, sizeof is2)) g_wipeHook = mid::prepare(wipe, wipeAsked);
        }
        util::log("no afk camera: %s", g_hook && g_wipeHook ? "held where the game decides, nothing takes it back" : g_hook ? "held where the game decides" : "held by the game's own call only");
    }
    if (g_hook && s_failed < 5 && mid::waiting() && mid::install() < 0) ++s_failed;
}
static uint32_t controlHash(const char* s) {  // joaat
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; return h + (h << 15);
}
void idleCamTick(double now) {
    static bool s_held = false;
    if (!g_noIdleCam) { g_hold = false; if (s_held) { s_held = false; allowAgain(); } return; }
    static double s_next = 0;  // the game keeps the "no": ten times a second is plenty
    if (now < s_next) return;
    s_next = now + 0.1;
    putIn();
    // Only while you're really driving (gas, brake or steering in the last 3 s) is the cinematic view you choose yourself allowed.
    // Hands off in a moving car, Auto Drive included, counts as away. If the game doesn't know these controls, it's simply always held.
    static double s_drove = -100;
    static const uint32_t s_pedals[] = {controlHash("INPUT_VEH_ACCELERATE"), controlHash("INPUT_VEH_BRAKE"), controlHash("INPUT_VEH_MOVE_LR")};
    for (uint32_t c : s_pedals)
        if (std::fabs(vh::invoke<float>(0xACD84A9C13C36472ull, 0, c)) > 0.1f) s_drove = now;  // PAD::GET_CONTROL_NORMAL
    const engine::Handle me = engine::world::player();
    if (!me.valid()) return;
    if (engine::ped::inAnyVehicle(me) && engine::entity::speed(me) > 1.f && now - s_drove < 3.0) { g_hold = false; if (s_held) { s_held = false; allowAgain(); } return; }
    vh::invoke<void>(0xD505EC79F6B13A40ull, FALSE, FALSE);  // CAMERA::_FORCE_CINEMATIC_CAM_RENDERING: held at "no"
    s_held = true;
    g_hold = true;
    static bool s_was = false;  // it must not be up now: said in the log if it is, with what the director says
    const bool up = idleCamera();
    if (up != s_was) {
        uint64_t director = 0; uint32_t f = 0;
        const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
        if (base && getGameVersion() == 1794606036u && memRead(reinterpret_cast<void*>(base + 0x98C1478), &director, 8) && director) memRead(reinterpret_cast<void*>(director + 0x3F6), &f, 4);
        util::log("no afk camera: a cinematic view %s while it's held off, marks %08X, wiped %u times", up ? "came up" : "went", f, g_wiped.load());
        s_was = up;
    }
}
}  // namespace nocat
