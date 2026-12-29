// Things you feel and hear, and a switch that keeps your save as it is.
//   Feel Steps and Hits, Menu Rumble     leonida-viva, XAndromedaXR, 1152397 (MIT)                          ported_feel_rumble.inl
//   Better Focus                         NoAnnoy-Game-Tweaks (leonida-senses), ShaneMain, 2c440d7 (MIT)     ported_feel_focus.inl
//   Keep Music Playing, Headphones Back On   the same (seamless-radio), on KeepHeadphones, realdegrees (MIT)    radio.cpp, headphones.cpp
//   Get Up, Ragdoll Steering             RagdollControl, FunniMonki, f7c8491 (MIT)                          extras_player.cpp
//   Don't Save                           sandbox-mode, Mickstad, 35e9823 (MIT)                              ported_feel_save.inl, failsafe.cpp
// The licences are in licenses/ported/feel.txt.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

extern HMODULE g_module;
namespace failsafe {  // in src/
const char* nocatDontSave(bool on);
bool nocatDontSaving();
bool nocatDontLost();
int nocatDontDropped();
int nocatAutosave();
}
namespace nocat::radio { void carry(bool on); std::string carried(); }
namespace nocat::headphones { void backOn(double now, const Ped& me, bool free, bool on); std::string lastPair(); bool any(const Ped& me); bool set(const Ped& me, bool on); }
namespace nocat::extrasp { void testPush(float x, float y); void ragdollRows(bool** steer, int** push); }

namespace nocat::ported_feel {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool peek(uintptr_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
template <class T> T get(uintptr_t from) { T v{}; return peek(from, &v, sizeof v) ? v : T{}; }
template <class T> bool put(uintptr_t to, T v) {
    if (to < 0x10000 || (to >> 47)) return false;
    NC_TRY { *reinterpret_cast<volatile T*>(to) = v; return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        return g && get<uint32_t>(g + 0x3C) < 0x1000 && get<uint32_t>(g + get<uint32_t>(g + 0x3C) + 8) == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
}
bool cutscene() { constexpr uint64_t kPlaying = 0x5729033625EDA6F2ull; return game::nativeOk(kPlaying) && yes(vh::invoke<BOOL>(kPlaying)); }
bool inCar(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
struct Vh {
    int (*hook)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    BOOL (*unhook)(int) = nullptr;
};
const Vh& hooks() {
    static const Vh k = [] {
        Vh f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            f.hook = reinterpret_cast<decltype(f.hook)>(reinterpret_cast<void*>(GetProcAddress(m, "hookInstall")));
            f.unhook = reinterpret_cast<decltype(f.unhook)>(reinterpret_cast<void*>(GetProcAddress(m, "hookRemove")));
        }
        return f;
    }();
    return k;
}
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (!ui::get(i).copies && ui::get(i).title == title) return i; return -1; }
template <class F> void on(const char* page, const char* after, F&& rows) {  // after: the row they go under, "" for the top
    const int m = pageOf(page);
    if (m < 0) return util::log("feel: no page %s", page);
    ui::Menu& p = ui::get(m);
    const size_t had = p.items.size();
    rows(p);
    size_t to = *after ? had : 0;
    for (size_t i = 0; *after && i < had; ++i) if (p.items[i].label == after || p.items[i].key == after) { to = i + 1; break; }
    std::rotate(p.items.begin() + long(to), p.items.begin() + long(had), p.items.end());
}

#include "ported_feel_rumble.inl"
#include "ported_feel_focus.inl"
#include "ported_feel_save.inl"

bool g_carry = false, g_back = false, g_focusOn = false, g_backOn = false;
const bool* g_radioOff = nullptr;  // Radio Off's switch: no music into a car that's kept silent

// Everything changed in the game goes back. Don't Save stays: the holds outlast a reload, and the switch comes back with it.
void letGo() {
    if (g_focusOn) focusOut();
    g_focusOn = false;
}
}  // namespace

std::wstring nocatSaves() { return findSaves(); }  // for ported_qol_spot.inl
uint64_t nocatSavesNow(const std::wstring& dir, uint64_t* newest) {
    uint64_t sum = 1;
    int files = 0;
    if (!dir.empty()) fingerprint(dir, 0, &sum, &files);
    *newest = g_newest;
    return sum;
}

void install() {
    util::onPluginUnload(&letGo);
    on("Settings", "", [](ui::Menu& m) {
        m.toggle("Don't Save", &g_dont, "Nothing you do is saved, not by itself and not from the pause menu. Load your save before you turn this off.", [] { dontPicked(); }).noSave();
    });
    on("Player Extras", "Clean Up", [](ui::Menu& m) {
        m.toggle("Feel Steps and Hits", &g_steps, "Your controller shakes with your steps, landings, blasts and bullets that fly past.", [] {
                if (g_steps && !game::nativeOk(kShake)) { g_steps = false; util::notify("Feel Steps and Hits doesn't work in this game version"); }
            })
            .integer("Rumble Strength", &g_strength, 20, 200, 20, "%d%%", "How strong Feel Steps and Hits is.")
            .toggle("Menu Rumble", &g_ticks, "A light tick in your controller for each row you move to in this menu.", [] {
                if (g_ticks && !game::nativeOk(kShake)) { g_ticks = false; util::notify("Menu Rumble doesn't work in this game version"); }
            });
    });
    on("Health & Abilities", "Refill Focus", [](ui::Menu& m) {
        m.toggle("Better Focus", &g_better, "Focus runs at full speed while you explore, with no time limit, no grey picture and your music on. Fights, driving and aiming stay slow.", [] {
            if (g_better && !betterReady()) { g_better = false; util::notify("Better Focus doesn't work in this game version"); }
        });
    });
    on("Radio, Plate & Magnet", "Wear Headphones", [](ui::Menu& m) {
        m.toggle("Keep Music Playing", &g_carry, "The song in your headphones goes on in the car you get in, and the car's goes on in your headphones.")
            .toggle("Headphones Back On", &g_back, "Your own headphones go back on after a building, a scene or a ride took them off.");
        for (const ui::Item& i : m.items) if (i.b && (i.label == "Radio Off" || i.key == "Radio Off")) g_radioOff = i.b;
    });
    util::log("feel: installed");
}

void tick(double now) {
    static double s_last = 0;
    const float dt = s_last > 0 ? float(now - s_last) : 0.016f;
    s_last = now;
    if (g_againUntil >= 0) dontTick(now);
    if (g_dont) dontWatch(now);
    if (g_ticks) menuTick(now);
    radio::carry(g_carry && !(g_radioOff && *g_radioOff));
    const bool focus = g_better && betterReady();
    if (!focus && g_focusOn) { focusOut(); g_focusOn = false; }
    if (!g_back && g_backOn) { headphones::backOn(now, Ped{}, false, false); g_backOn = false; }
    if (!g_steps && !focus && !g_back) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) {  // no natives before you are in the world
        g_keep = g_run = g_music = false;
        g_f.ability[0] = g_f.ability[1] = 0;
        return;
    }
    if (focus) { g_focusOn = true; focusTick(now, me); }
    if (yes(ENTITY::IS_ENTITY_DEAD(me))) { g_step = Steps{}; return; }
    if (g_steps && !cutscene()) stepsTick(now, me, dt);
    if (g_back) {
        g_backOn = true;
        if (!cutscene() && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) && yes(CAM::IS_SCREEN_FADED_IN())) headphones::backOn(now, me, !inCar(me), true);
    }
}

// Turn Everything Off. Don't Save stays on: turning it off here would write what you did into your save.
void off() {
    g_steps = g_ticks = g_better = g_carry = g_back = false;
    radio::carry(false);
    headphones::backOn(util::now(), Ped{}, false, false);
    g_backOn = false;
    letGo();
    g_step = Steps{};
    if (g_dont) util::notify("Don't Save is still on");
}

}  // namespace nocat::ported_feel
