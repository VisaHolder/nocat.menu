// What the game shows and how: the pause map, its own health and money display, scopes, and its sound when you're in another window.
//   Full Map Zoom, Open Map Flat   leaverets-qol, leaveret, 682802b (MIT)          ported_screen_map.inl
//   Always Show                    KeepMyHUD, neocromicon, 17d7d12 (MIT)           ported_screen_show.inl
//     its clock, compass,
//     weapon and car    leaverets-qol, leaveret, e9ae0ff (MIT)            ported_screen_show.inl
//   Scopes in Third Person         NoForcedScope, Peron4TheWin, 3228c8b (MIT)      ported_screen_scope.inl
//   Mute When Tabbed Out           leaverets-qol, leaveret, 682802b (MIT)          ported_screen_mute.inl
//   Faster Start                   faster-startup, Zlizz3R, 8607726 (MIT)          skiptitle.cpp
// The licences are in licenses/ported/screen.txt. The switches only say what is wanted; tick() puts the changes in and takes them out.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

extern HMODULE g_module;
namespace nocat { std::string fasterStartLab(bool* ok); }  // skiptitle.cpp

namespace nocat::ported_screen {
namespace {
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
        const uint32_t pe = g ? get<uint32_t>(g + 0x3C) : 0;
        return pe && pe < 0x1000 && get<uint32_t>(g + pe + 8) == KEROSENE_GAME_BUILD && get<uint32_t>(g + pe + 0x50) >= 0xB06D000 ? g : uintptr_t(0);
    }();
    return b;
}
bool codeIs(uint32_t rva, const uint8_t* want, int n) {
    uint8_t b[32] = {};
    return base() && n <= int(sizeof b) && peek(base() + rva, b, size_t(n)) && memcmp(b, want, size_t(n)) == 0;
}

// A function of the game that ours stands in front of. ViceHook puts the jump in and takes it out again.
struct Front { uint32_t rva; const uint8_t* is; int n; void* ours; void** was; int id; };
std::atomic<int> g_inside{0};  // game threads in ours
struct Inside { Inside() { ++g_inside; } ~Inside() { --g_inside; } };
template <class T> T viceHook(const char* name) {
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    return m ? reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}
void takeOut(Front* f, int n) {
    static const auto unhook = viceHook<BOOL (*)(int)>("hookRemove");
    for (int i = 0; i < n; ++i) if (f[i].id && unhook) { unhook(f[i].id); f[i].id = 0; }
}
bool putIn(Front* f, int n) {  // all of them or none
    static const auto hook = viceHook<int (*)(HMODULE, void*, void*, void**, const void*, int)>("hookInstall");
    if (!base() || !hook) return false;
    for (int i = 0; i < n; ++i) if (!codeIs(f[i].rva, f[i].is, f[i].n)) return util::log("screen: the code at 0x%X isn't what's expected", f[i].rva), false;
    for (int i = 0; i < n; ++i) {
        f[i].id = hook(g_module, reinterpret_cast<void*>(base() + f[i].rva), f[i].ours, f[i].was, f[i].is, f[i].n);
        if (f[i].id) continue;
        const DWORD error = GetLastError();
        void* again = nullptr;
        const int id = hook(g_module, reinterpret_cast<void*>(base() + f[i].rva), f[i].ours, &again, nullptr, 0);  // the same without the byte check, for the log
        util::log("screen: the routine at 0x%X can't be hooked (module %p, error %lu, without the check: %d)", f[i].rva, static_cast<void*>(g_module), error, id);
        if (id) { *f[i].was = again; f[i].id = id; continue; }
        takeOut(f, n);
        return false;
    }
    return true;
}
void sorry(bool* row, const char* name) { *row = false; util::notify("%s doesn't work in this game version", name); }

#include "ported_screen_map.inl"
#include "ported_screen_show.inl"
#include "ported_screen_scope.inl"
#include "ported_screen_mute.inl"

int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (!ui::get(m).copies && ui::get(m).title == title) return m; return -1; }
// New rows right behind the one called `row`; at the end of the page when it isn't there.
template <class F> void behind(const char* page, const char* row, F&& rows) {
    const int p = pageOf(page);
    if (p < 0) return util::log("screen: no page %s", page);
    std::vector<ui::Item>& all = ui::get(p).items;
    const size_t n = all.size();
    rows(ui::get(p));
    for (size_t i = 0; i < n && i + 1 < all.size(); ++i) if (all[i].label == row || all[i].key == row) {
        std::rotate(all.begin() + long(i) + 1, all.begin() + long(n), all.end());
        return;
    }
}
void letGo() {  // everything back in the game; the switches stay as they are
    zoomOff();
    flatOff();
    showOff();
    scopeOff();
    muteOff();
    for (int i = 0; i < 50 && g_inside > 0; ++i) Sleep(1);
}
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    const int show = ui::create("Always Show");
    ui::get(show)
        .toggle("Health", &g_show[kHealth], "Your health stays on screen.")
        .toggle("Stamina", &g_show[kStamina], "Your stamina stays on screen.")
        .toggle("Focus", &g_show[kFocus], "Your focus stays on screen.")
        .toggle("Cash", &g_show[kCash], "The cash you carry stays on screen.")
        .toggle("Bank", &g_show[kBank], "Your bank balance stays on screen.")
        .list("Clock", &g_clock, {"Off", "By the Minimap", "In the Corner"}, "The time of day stays on screen.")
        .toggle("Compass", &g_compass, "The compass stays at the top of the screen.")
        .toggle("Weapon and Ammo", &g_gunInfo, "The gun you hold and its ammo stay on screen.")
        .toggle("Vehicle Info", &g_carInfo, "Your vehicle's name, fuel and damage stay on screen.");
    behind("Visuals", "Minimap Zoom in a Vehicle", [show](ui::Menu& m) {
        if (kMapZoomWorks) m.toggle("Full Map Zoom", &g_zoomOn, "Zoom the pause map all the way out, or right down to one street.");
        m.toggle("Open Map Flat", &g_flatOn, "The pause map opens seen from straight above. You can still switch it to 3D.")
            .link("Always Show", show, "Keep your health, money, clock, compass, gun or car on screen.");
    });
    behind("Gun Extras", "Fast Reloads", [](ui::Menu& m) {
        m.toggle("Scopes in Third Person", &g_scopeOn, "Long-range scopes aim over the shoulder. Press the right stick to look through the scope.");
    });
    muteLoad();
    behind("Settings", "Faster Start", [](ui::Menu& m) {
        m.toggle("Mute When Tabbed Out", &g_muteOn, "No game sound while another window is in front.", [] { muteSave(); });
    });
}

void tick(double now) {
    if (g_zoomOn != g_zoomIn) { if (!g_zoomOn) zoomOff(); else if (!zoomPut()) sorry(&g_zoomOn, "Full Map Zoom"); }
    if (g_flatOn || g_flatMine) flatTick(now);
    if (const int want = showWanted(); want != g_showBits) {
        if (!want) showOff();
        else if (!showPut(want)) { showNone(); util::notify("Always Show doesn't work in this game version"); }
    }
    moreTick(now);
    if (g_scopeOn || g_scopeMine || g_search.on) scopeTick(now);  // (a search under way too: switched off, it's dropped)
    if (g_muteOn && !g_muteRuns) muteStart();
    else if (!g_muteOn && g_muteRuns && !g_muteLeft) muteOff();
}

void off() {
    g_zoomOn = g_flatOn = g_scopeOn = false;
    showNone();
    if (g_muteOn) { g_muteOn = false; muteSave(); }
    letGo();
}

}  // namespace nocat::ported_screen
