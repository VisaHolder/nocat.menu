// Horn and tuning features taken over from other open mods. Full licence texts: licenses/ported/tune.txt. All MIT.
//   Custom Horn: CustomHorn, FunniMonki, 0d5ded4 (ported_tune_horn.inl)
//   Performance numbers in the Mod Shop: Real Garages VI, korpsicle, d68de87 (ported_tune_numbers.inl). Its Condition and No Mirrors are in modshop.inl
//   Dyno: Maze Dyno, maze179, 93dab93, 336164b, 1047691 (ported_tune_dyno.inl: the sums; ported_tune_dynopage.inl)
//   Weight, Gear Length, Brake Balance: Maze Speedworks, maze179, 993f7fe (ported_tune_weight.inl; the balance in ported_drive.cpp)
#include "kerosene.h"
#include "drivetrain.h"
#include "drivetrain_car.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
extern HMODULE g_module;  // main.cpp
namespace vshop {
int64_t readSlot(const Vehicle& v, uint32_t slot);
bool nocatPerfPage();  // modshop.inl: the Mod Shop is open where a part changes how the car drives
}
namespace nocat::ported_tune {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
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
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (ui::get(i).title == title) return i; return -1; }
void addAfter(ui::Menu& m, const char* label, const std::function<void(ui::Menu&)>& add) {  // new rows right under one we have
    const size_t had = m.items.size();
    add(m);
    for (size_t i = 0; i < had; ++i)
        if (m.items[i].label == label) { std::rotate(m.items.begin() + long(i) + 1, m.items.begin() + long(had), m.items.end()); return; }
    util::log("tune: no row %s on %s: the new rows are at its end", label, m.title.c_str());
}
float panelX(float w) { return ui::menuX() + ui::menuWidth() * 0.5f > 0.5f ? ui::PX(60) : 1.f - w - ui::PX(60); }  // the side the menu isn't on
uint32_t solid(uint32_t c) { return (c & 0xFFFFFF00u) | std::max(c & 0xFFu, 0xD8u); }  // readable over the game too
#include "ported_tune_dyno.inl"
#include "ported_tune_horn.inl"
#include "ported_tune_weight.inl"
#include "ported_tune_numbers.inl"
#include "ported_tune_dynopage.inl"
void letGo() {  // before the plugin goes: natives work, nothing may wait
    hornOff();
    weightOff();
    dynoOff();
    numbersUnhook();
}
}  // namespace

void install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    util::onPluginUnload(&letGo);
    hornRows();
    weightRows();
    dynoRows();
    util::log("tune: installed");
}
void tick(double now) {
    static double s_last = 0;
    const float dt = s_last > 0 ? float(std::clamp(now - s_last, 0.0, 0.1)) : 0.f;
    s_last = now;
    hornPageTick();
    if (!game::exists(game::me())) {  // no natives before you are in the world. A car we changed stays noted: if it is still there afterwards (a switch) it gets its own back
        hornSilent(); sampleStop();
        dynoOff();
        return;
    }
    hornTick(now);
    weightTick(now);
    numbersTick(now, dt);
    dynoTick(now);
}
void off() {
    hornOff();
    weightOff();
    dynoOff();
}
}  // namespace nocat::ported_tune
