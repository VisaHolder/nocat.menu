// Small things about the pad and the screen.
//   Feel the Bass       radio-haptics, davehornik, 172eb0e (MIT)                  ported_padhud_bass.inl
//   No Minimap Lag      leaverets-qol, leaveret, e9ae0ff (MIT)                    ported_padhud_map.inl
//   Compare Guns        WeaponCompare, JGtm, 6b5d995 (MIT)                        ported_padhud_guns.inl, ported_padhud_gundata.inc
// The licences are in licenses/ported/padhud.txt. The switches only say what is wanted; tick() puts the changes in and takes them out.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <string>
#include <vector>

extern HMODULE g_module;
namespace ui { void hudPrompt(const std::string& keys, const std::string& what); }  // interface.inl: buttons and what they do, at the right edge

namespace nocat::ported_padhud {
namespace {
bool peek(uintptr_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
template <class T> T get(uintptr_t from) { T v{}; return peek(from, &v, sizeof v) ? v : T{}; }
uintptr_t base() {  // 0: not the build these places were found in. Newer launchers run a longer copy of the same game
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        const uint32_t pe = g ? get<uint32_t>(g + 0x3C) : 0;
        return pe && pe < 0x1000 && get<uint32_t>(g + pe + 8) == KEROSENE_GAME_BUILD && get<uint32_t>(g + pe + 0x50) >= 0xB06D000 ? g : uintptr_t(0);
    }();
    return b;
}
bool codeIs(uint32_t rva, const uint8_t* want, int n) {
    uint8_t b[64] = {};
    return base() && n <= int(sizeof b) && peek(base() + rva, b, size_t(n)) && memcmp(b, want, size_t(n)) == 0;
}

// ---- one call of the game that goes to ours instead ----
// The function it calls stays as it is, so another hook on it (the launcher's own) is left alone and still runs.
struct Call { uint32_t at, target; const uint8_t* is; uint32_t isAt; int n; void* ours; uint8_t* stub; bool in; };
int32_t callsNow(const Call& c) { return get<int32_t>(base() + c.at + 1); }
int32_t theirs(const Call& c) { return int32_t(c.target - (c.at + 5)); }
int32_t toStub(const Call& c) { return int32_t(int64_t(reinterpret_cast<uintptr_t>(c.stub)) - int64_t(base() + c.at + 5)); }
bool turn(const Call& c, int32_t from, int32_t to) {  // the four bytes at once, never half: both calls lie inside one aligned 16
    const uintptr_t at = base() + c.at + 1, block = at & ~uintptr_t(15);
    DWORD old = 0, old2 = 0;
    if ((at & 15) > 12 || !VirtualProtect(reinterpret_cast<void*>(block), 16, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    NC_TRY {
        unsigned long long was[2], now[2];
        memcpy(was, reinterpret_cast<const void*>(block), 16);
        memcpy(now, was, 16);
        if (memcmp(reinterpret_cast<const uint8_t*>(was) + (at & 15), &from, 4) == 0) {
            memcpy(reinterpret_cast<uint8_t*>(now) + (at & 15), &to, 4);
            __asm__ __volatile__("lock cmpxchg16b %1" : "=@ccz"(ok), "+m"(*reinterpret_cast<volatile __int128*>(block)), "+a"(was[0]), "+d"(was[1]) : "b"(now[0]), "c"(now[1]) : "memory");
        }
    } NC_EXCEPT(0) { ok = false; }
    VirtualProtect(reinterpret_cast<void*>(block), 16, old, &old2);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(block), 16);
    return ok;
}
uint8_t* nearPage(uintptr_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t g = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    for (uintptr_t d = g; d < 0x70000000; d += g)
        for (const uintptr_t a : {(at + d) & ~(g - 1), at > d + g ? (at - d) & ~(g - 1) : uintptr_t(0)}) {
            MEMORY_BASIC_INFORMATION mi;
            if (!a || !VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof mi) || mi.State != MEM_FREE) continue;
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return static_cast<uint8_t*>(p);
        }
    return nullptr;
}
void stubTo(Call& c, uintptr_t to) { InterlockedExchange64(reinterpret_cast<volatile LONG64*>(c.stub + 8), LONG64(to)); }
bool callIn(Call& c) {
    if (c.in) return true;
    if (!base() || !codeIs(c.isAt, c.is, c.n)) return util::log("padhud: the code at 0x%X isn't what's expected (another mod there?)", c.at), false;
    if (!c.stub) {  // never given back: a thread could just be passing through it
        if (!(c.stub = nearPage(base() + c.at))) return util::log("padhud: no memory near the game"), false;
        constexpr uint8_t kJump[8] = {0xFF, 0x25, 0x02, 0, 0, 0, 0x90, 0x90};  // jmp [rip+2]: the address at +8
        memcpy(c.stub, kJump, 8);
    }
    stubTo(c, reinterpret_cast<uintptr_t>(c.ours));
    FlushInstructionCache(GetCurrentProcess(), c.stub, 16);
    c.in = turn(c, theirs(c), toStub(c));
    if (!c.in) util::log("padhud: the call at 0x%X could not be changed", c.at);
    return c.in;
}
void callOut(Call& c) {
    if (!c.in) return;
    stubTo(c, base() + c.target);  // whoever is on the way gets the game's own function
    if (!turn(c, toStub(c), theirs(c))) util::log("padhud: the call at 0x%X was changed by someone else; it goes straight through", c.at);
    c.in = false;
}

template <class T> T viceHook(const char* name) {
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    return m ? reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}

#include "ported_padhud_bass.inl"
#include "ported_padhud_map.inl"
#include "ported_padhud_guns.inl"

int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (!ui::get(m).copies && ui::get(m).title == title) return m; return -1; }
template <class F> void behind(const char* page, const char* row, F&& rows) {  // new rows right behind that one; at the end when it isn't there
    const int p = pageOf(page);
    if (p < 0) return util::log("padhud: no page %s", page);
    std::vector<ui::Item>& all = ui::get(p).items;
    const size_t n = all.size();
    rows(ui::get(p));
    for (size_t i = 0; i < n; ++i) if (all[i].label == row || all[i].key == row) {
        std::rotate(all.begin() + long(i) + 1, all.begin() + long(n), all.end());
        return;
    }
}
void letGo() {  // everything back in the game; the switches stay as they are
    guns::out();
    callOut(g_mapCall);
    bassOut();
    for (int i = 0; i < 100 && (g_bassInside > 0 || g_mapInside > 0 || guns::g_within > 0); ++i) Sleep(1);
    Sleep(10);  // the last few instructions on the way out
}
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    behind("Player Extras", "Menu Rumble", [](ui::Menu& m) {
        m.toggle("Feel the Bass", &g_bass, "Your PS5 controller plays the bass of the car radio in your hands.", [] { bassPicked(); }).quietRestore()
            .integer("Bass Strength", &g_bassStrength, 20, 200, 20, "%d%%", "How strong Feel the Bass is.");
    });
    behind("Visuals", "Minimap Zoom in a Vehicle", [](ui::Menu& m) {
        m.toggle("No Minimap Lag", &g_mapQuick, "The minimap turns with you at once instead of trailing behind.");
    });
    behind("Weapons", "Hide Carried Guns", [](ui::Menu& m) {
        m.toggle("Compare Guns", &guns::g_want, "Gun shops and the weapon wheel show whether a gun is better or worse than yours.");
    });
    util::log("padhud: installed");
}

void tick(double now) {
    bassTick(now);
    if (g_mapQuick != g_mapCall.in) {
        if (!g_mapQuick) callOut(g_mapCall);
        else if (!mapIn()) { g_mapQuick = false; util::notify("No Minimap Lag doesn't work in this game version"); }
    }
    guns::tick();
}

void off() {
    g_bass = g_mapQuick = guns::g_want = false;
    letGo();
}

}  // namespace nocat::ported_padhud
