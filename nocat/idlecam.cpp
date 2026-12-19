// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Camera > No AFK Camera: the game's slow cinematic view after a while without input never starts.
// The camera director asks whether a cinematic view is allowed before it starts one (0x04167360): not while a script holds it at "no".
#include "main.h"
#include "natives.h"
#include "core.h"
#include "engine.h"
#include <cmath>
#include "fastmem.h"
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
static uint32_t controlHash(const char* s) {  // joaat
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; return h + (h << 15);
}
void idleCamTick(double now) {
    static bool s_held = false;
    if (!g_noIdleCam) { if (s_held) { s_held = false; allowAgain(); } return; }
    static double s_next = 0;  // the game keeps the "no": ten times a second is plenty
    if (now < s_next) return;
    s_next = now + 0.1;
    // Only while you're really driving (gas, brake or steering in the last 3 s) is the cinematic view you choose yourself allowed.
    // Hands off in a moving car, Auto Drive included, counts as away. If the game doesn't know these controls, it's simply always held.
    static double s_drove = -100;
    static const uint32_t s_pedals[] = {controlHash("INPUT_VEH_ACCELERATE"), controlHash("INPUT_VEH_BRAKE"), controlHash("INPUT_VEH_MOVE_LR")};
    for (uint32_t c : s_pedals)
        if (std::fabs(vh::invoke<float>(0xACD84A9C13C36472ull, 0, c)) > 0.1f) s_drove = now;  // PAD::GET_CONTROL_NORMAL
    const engine::Handle me = engine::world::player();
    if (!me.valid()) return;
    if (engine::ped::inAnyVehicle(me) && engine::entity::speed(me) > 1.f && now - s_drove < 3.0) { if (s_held) { s_held = false; allowAgain(); } return; }
    vh::invoke<void>(0xD505EC79F6B13A40ull, FALSE, FALSE);  // CAMERA::_FORCE_CINEMATIC_CAM_RENDERING: held at "no"
    s_held = true;
}
}  // namespace nocat
