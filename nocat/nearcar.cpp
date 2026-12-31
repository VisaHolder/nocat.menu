// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Walk up to a car, or sit in one, and the edge of the screen says what you can do: put it back on its wheels, unlock it, take its tracker off. One key does it.
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <string>
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::extrasn2 { bool flyingUfo(); }
namespace nocat::skybase { bool showCar(const Vehicle& v); }
namespace nativeWardrobe { bool nocatShopUp(); }
namespace ui { void hudPrompt(const std::string& keys, const std::string& what); }
namespace nocat::nearcar {
namespace {
bool g_on = true, g_auto = false;
int g_key = 0;
const char* const kNames[] = {"U", "F11", "K", "J", "H"};
const int kKeys[] = {'U', VK_F11, 'K', 'J', 'H'};
enum What { kNothing, kFlip, kUnlock, kTracker };
const char* const kText[] = {"", "Flip Vehicle Upright", "Unlock Vehicle", "Remove Tracker"};  // a row of the menu: named as its rows are
Vehicle g_car;
What g_what = kNothing;
bool upsideDown(const Vehicle& v) { return game::offset(v, 0.f, 0.f, 1.f).z - game::coords(v).z < 0.35f && ENTITY::GET_ENTITY_SPEED(v) < 3.f; }
What wanted(const Vehicle& v, bool inside) {
    if (upsideDown(v)) return kFlip;
    if (!inside && VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS(v) >= 2) return kUnlock;
    return vtrackers::look(v).item ? kTracker : kNothing;
}
void act(const Vehicle& v, What w) {
    if (w == kFlip) {
        const Vector3 at = game::coords(v);
        const float h = game::heading(v);
        game::teleport(v, game::vec(at.x, at.y, at.z + 0.8f));
        ENTITY::SET_ENTITY_ROTATION(v, game::vec(0.f, 0.f, game::rotIsDegrees() ? h * 57.29578f : h), 2, TRUE);
        util::notify("Back on its wheels");
    } else if (w == kUnlock) {
        util::notify(vnokey::unlock(v) ? "Unlocked: no key needed" : "The game wouldn't unlock it");
    } else if (w == kTracker) {
        vtrackers::watch(v, false, std::string(), true);  // it says itself how it went
    }
}
bool held() {
    if (ui::keyDown(kKeys[std::clamp(g_key, 0, 4)])) return true;
    util::Pad p{};
    return util::padState(&p) && (p.buttons & 0x0100) && (p.buttons & 0x0008);  // LB + D-pad right
}
}  // namespace
int padCombo() { return g_on && g_what != kNothing ? 0x0100 | 0x0008 : 0; }  // while something is offered, its buttons are kept from the game (ui.cpp)
bool padTaken(int combo) { return g_on && combo == (0x0100 | 0x0008); }
void tick(double now) {
    static double s_next = 0;
    static bool s_was = false;
    static Vehicle s_done;  // Do It By Itself: once for a car
    if (!g_on) { g_what = kNothing; return; }
    if (ui::isOpen() || ui::textInputActive() || noclip::active() || freecam::active() || spooner::active() || extrasn2::flyingUfo()) { g_what = kNothing; s_was = true; return; }
    if (now >= s_next) {
        s_next = now + 0.25;
        const Ped me = game::me();
        Vehicle v = game::vehicle();
        const bool inside = game::exists(v);
        if (!inside) {
            static Entity all[512];
            const Vector3 c = game::coords(me);
            const int n = std::clamp(nocatAll(1, all, 512), 0, 512);
            float best = 4.f;
            v = Vehicle{};
            for (int i = 0; i < n; ++i) {
                if (!game::exists(all[i]) || skybase::showCar(all[i])) continue;
                const float d = game::dist(game::coords(all[i]), c);
                if (d < best && !PED::IS_PED_IN_ANY_VEHICLE(me, TRUE, FALSE, FALSE)) best = d, v = all[i];
            }
        }
        if (!inside && game::exists(v) && (ENTITY::GET_ENTITY_SPEED(v) > 2.f || game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1)))) v = Vehicle{};  // somebody is driving it
        g_car = v;
        g_what = game::exists(v) ? wanted(v, inside) : kNothing;
        if (g_auto && inside && g_what != kNothing && !(s_done == v)) { s_done = v; act(v, g_what); }
        else if (g_auto && !inside && g_what == kUnlock) act(v, g_what);
    }
    const bool down = held();
    if (down && !s_was && g_what != kNothing && game::exists(g_car)) { act(g_car, g_what); g_what = kNothing; s_next = now + 1.0; }
    s_was = down;
    if (g_what == kNothing || ui::hidden()) return;
    util::Pad p{};
    const bool pad = util::padState(&p) && ui::padHints();
    static const char* const kPad[] = {"LB + D-PAD RIGHT", "L1 + D-PAD RIGHT", "L + D-PAD RIGHT"};
    const std::string key = pad ? kPad[std::clamp(util::padFamily(), 0, 2)] : kNames[std::clamp(g_key, 0, 4)], text = kText[g_what];
    if (!nativeWardrobe::nocatShopUp()) ui::hudPrompt(key, text);
}
void rows(ui::Menu& m) {
    m.toggle("Car Prompts", &g_on, "Next to a car or in it, the edge of the screen offers what it needs: flip it over, unlock it or remove its tracker.")
        .list("Car Prompt Key", &g_key, {"U", "F11", "K", "J", "H"}, "The key that does it. On a controller it's LB and {Right} together.")
        .toggle("Car Prompts by Themselves", &g_auto, "Doesn't ask: locked cars next to you unlock, and a car you get into is flipped over or loses its tracker.");
}
}  // namespace nocat::nearcar
