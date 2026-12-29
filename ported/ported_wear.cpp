// What you wear stays on, the police stay out of hideouts, locked doors open, and armed vehicles lock on.
//   Keep Hat and Glasses            Keep-Hat-And-Glasses-GTA-VI, Yuskay0, 0e83b65 (MIT)                       ported_wear_head.inl
//   Hat, Mask and Glasses Together  Wear-Hat-Mask-Glasses-Together-GTA-VI, Yuskay0, 988f40b (MIT)             ported_wear_head.inl
//   Jacket Back After Armour        auto-jacket-restore, kAly, 3bd29dd (MIT)                                  ported_wear_head.inl
//   No Police in Hideouts           pengvin-no-raid-cops, ShaneMain, 38653da (MIT)                            ported_wear_raid.inl
//   Unlock Doors                    unlock-doors, JamesCicada, e2bc5c4 (MIT); door notes: VISE, letilav0, cc9230f (MIT)   ported_wear_doors.inl
//   Vehicle Lock-On                 viceredline, paulohenriquekavasouza, 1241987 (MIT)                        ported_wear_lock.inl
// The licences are in licenses/ported/wear.txt.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

extern HMODULE g_module;
namespace nocat::ported { bool* quiet(); }                        // No Crime Reports
namespace nocat::modes { const char* current(); }          // ported_modes.cpp: the game mode that runs, nullptr without one

namespace nocat::ported_wear {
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

// The game's lists of people, vehicles and objects. A short handle is a place in one plus its count of uses.
constexpr uint32_t kPeople = 0xABB6918, kVehicles = 0xABBE8C8, kObjects = 0xABBE2E8, kNobody = 0x1FFFF;
struct Pool { uintptr_t store = 0, flags = 0; uint32_t stride = 0, cap = 0, mask = 0; };
bool poolAt(uint32_t rva, Pool* p) {
    const uintptr_t h = base() ? get<uintptr_t>(base() + rva) : 0;
    if (!h) return false;
    p->store = get<uintptr_t>(h);
    p->stride = get<uint32_t>(h + 8);
    p->cap = get<uint32_t>(h + 0xC);
    p->flags = get<uintptr_t>(h + 0x28);
    p->mask = get<uint32_t>(h + 0x30);
    return p->store > 0x10000 && p->flags > 0x10000 && p->stride >= 0x80 && p->stride <= 0x4000 && p->cap && p->cap <= kNobody && p->mask;
}
uint32_t shortHandle(const Pool& p, uintptr_t entity) {  // kNobody: it isn't in there
    if (entity < p.store || (entity - p.store) % p.stride) return kNobody;
    const uintptr_t i = (entity - p.store) / p.stride;
    if (i >= p.cap) return kNobody;
    const uint32_t f = get<uint32_t>(p.flags + i * 4);
    return (f & p.mask) == p.mask ? uint32_t(i) | (f & 0x07FE0000u) : kNobody;
}
struct Packed { float x, y, z; int16_t bx, by; };  // an entity's place, at +0x70: x and y are a 32 m block and the place in it
Vector3 unpack(const Packed& p) { return game::vec(p.x + float(p.bx) * 32.f, p.y + float(p.by) * 32.f, p.z); }

struct Vh {
    int (*hook)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    BOOL (*unhook)(int) = nullptr;
    int (*prompt)(const char*) = nullptr;
    int (*promptFor)(const char*, uint32_t) = nullptr;
    BOOL (*pressed)(int) = nullptr;
    BOOL (*shown)(int) = nullptr;
    void (*drop)(int) = nullptr;
};
const Vh& hooks() {
    static const Vh k = [] {
        Vh f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            const auto find = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
            find(f.hook, "hookInstall");
            find(f.unhook, "hookRemove");
            find(f.prompt, "hudPrompt");
            find(f.promptFor, "hudPromptFor");
            find(f.pressed, "hudPromptPressed");
            find(f.shown, "hudPromptShown");
            find(f.drop, "hudPromptDelete");
        }
        return f;
    }();
    return k;
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (!ui::get(m).copies && ui::get(m).title == title) return m; return -1; }
template <class F> void on(const char* page, F&& rows) {
    if (const int m = pageOf(page); m >= 0) rows(ui::get(m));
    else util::log("ported_wear: no page %s", page);
}
ui::Item* rowOf(const char* page, const char* label) {
    if (const int m = pageOf(page); m >= 0) for (ui::Item& i : ui::get(m).items) if (i.label == label || i.key == label) return &i;
    return nullptr;
}
bool rowOn(const char* page, const char* label) { const ui::Item* i = rowOf(page, label); return i && i->b && *i->b; }

#include "ported_wear_head.inl"
#include "ported_wear_raid.inl"
#include "ported_wear_doors.inl"
#include "ported_wear_lock.inl"

// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGo() {
    hatBack();
    togetherBack();
    jacketForget();
    raidBack("switched off");
    doorsBack();
    lockBack();
}
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    on("Wardrobe", [](ui::Menu& m) {
        m.toggle("Keep Hat and Glasses", &g_keepHat, "Your hat and glasses stay on when you're hit or fall. You can still take them off yourself.", [] { hatChanged(); })
            .toggle("Hat, Mask and Glasses Together", &g_together, "A hat, a mask, glasses and headphones no longer take each other off. Put them on as usual. What you wear is saved with your game.", [] { togetherChanged(); })
            .toggle("Jacket Back After Armour", &g_jacket, "The jacket that came off for your armour goes back on when you take the armour off.", [] {
                jacketForget();
                std::string why;
                if (g_jacket && !metaped::canWear(&why)) { g_jacket = false; util::notify("Jacket Back After Armour doesn't work in this game version"); }
            });
    });
    on("Wanted Level", [](ui::Menu& m) {
        m.toggle("No Police in Hideouts", &g_raid, "No stars while you're in a gang's hideout, and for 10 seconds after. Come without stars: the ones you bring along stay.", [] {
            if (g_raid && !raidReady()) { g_raid = false; util::notify("No Police in Hideouts doesn't work in this game version"); }
            if (!g_raid) raidBack("switched off");
        });
    });
    on("World", [](ui::Menu& m) {
        m.toggle("Unlock Doors", &g_doors, "Stand at a locked door and press the button the game shows. It's locked again when a mission starts or you turn this off.", [] {
            if (g_doors && !doorsReady()) { g_doors = false; util::notify("Unlock Doors doesn't work in this game version"); }
            if (!g_doors) doorsBack();
        });
    });
    on("Vehicle", [](ui::Menu& m) {
        m.toggle("Vehicle Lock-On", &g_lock, "In the Lazer jet and the police APC, missiles lock on to the vehicle you look at. Someone has to be in it.", [] {
            if (g_lock && !lockReady()) { g_lock = false; util::notify("Vehicle Lock-On doesn't work in this game version"); }
            if (!g_lock) lockBack();
        });
    });
}

void tick(double now) {
    if (!(g_keepHat || g_together || g_jacket || g_raid || g_doors || g_lock || g_hooked || !g_cleared.empty() || g_raidArmed || !g_doorSaved.empty() || g_lockMine)) return;
    const Ped me = game::me();
    const bool there = me.valid() && game::exists(me);
    hatTick(now, me, there);
    togetherTick(now, there);
    raidTick(now, me, there);
    doorsTick(now, me, there);
    lockTick(now, me, there);
    if (there) jacketTick(now, me);
}

void off() {
    g_keepHat = g_together = g_jacket = g_raid = g_doors = g_lock = false;
    letGo();
}

bool together() { return g_together; }  // wardrobe.cpp: putting on a mask or glasses takes no hat off then

}  // namespace nocat::ported_wear
