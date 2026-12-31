// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Every ped, vehicle or object the game has loaded, read straight from its pools: a flag and a type byte each, nothing copied.
// Pool layout and the handle maker's role: ViceHook's worldGetAll (MIT) and VISE (MIT). Build 1.0.2.1 only; else ViceHook's own.
//
// The game's references. A native takes a reference, not an address, and the game keeps those in a table of fixed size (1850). A thing keeps its place in it
// until it is deleted, and with no place left the game ends itself (int3 at +0xD3BBEF). So whatever lists things here stops while a quarter is free, the
// nearest things come first, and nothing the menu makes takes the last eighth (nocatRefsRoom).
#include "seh.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "main.h"
#include "natives.h"
namespace {
constexpr int kThings = 8192;
constexpr uint32_t kBuild = 1794606036u;
constexpr uint64_t kPool[] = {0xABB6918, 0xABBE8C8, 0xABBE2E8}, kHandleOf = 0x2A6520;  // as ViceHook.log prints them (ped_pool, vehicle_pool, object_pool, entity_handle)
constexpr uint64_t kRefTable = 0x98F84A0, kRefStop = 0xD3BBEF;  // the table of references (+0xC its size, +0x10 places in use; only read) and the int3 for a full one
constexpr int kBlindMost[] = {256, 128, 300, 256};               // when the table can't be read: at most so many of a kind at once
struct Header { uint64_t storage; uint32_t stride, capacity, used, reserved; uint64_t pages, freeHead, slots; uint32_t mask, pad; };
bool handle(uint64_t fn, uint64_t entity, Entity* out, int mode) {  // mode 0: the reference it has; 2: a new one if it has none
    alignas(16) uint64_t h[2] = {};
    NC_TRY { reinterpret_cast<void (*)(uint64_t, uint64_t*, int)>(fn)(entity, h, mode); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    for (uint64_t c : h) if (c == 0 || c == ~0ull || uint32_t(c) == 0xFFFFFFFFu || (c >> 32) == 0xFFFFFFFFu) return false;
    out->a = h[0]; out->b = h[1];
    return true;
}
int walk(uint64_t base, int kind, uint64_t* found, int cap) {  // the entities' addresses; -1 when it can't be read
    NC_TRY {
        const uint64_t at = *reinterpret_cast<const uint64_t*>(base + kPool[kind]);
        if (!at) return -1;
        const Header h = *reinterpret_cast<const Header*>(at);
        if (h.storage < 0x10000 || h.slots < 0x10000 || h.stride < 0x40 || h.stride > 0x4000 || !h.capacity || h.capacity > 65536 || !h.mask) return -1;
        const uint32_t* slots = reinterpret_cast<const uint32_t*>(h.slots);
        int n = 0;
        for (uint32_t i = 0; i < h.capacity && n < cap; ++i) {
            if ((slots[i] & h.mask) != h.mask) continue;
            const uint64_t e = h.storage + uint64_t(i) * h.stride;
            if (kind == 0 && *reinterpret_cast<const uint8_t*>(e + 0x30) != 3) continue;
            found[n++] = e;
        }
        return n;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// Where a thing is, without a reference: metres from the corner of its cell of 32 m; a thing on something else has no cell.
struct Raw { uint64_t e; float x, y, z, d; };
bool place(uint64_t e, Raw* r) {
    const int16_t cx = *reinterpret_cast<const int16_t*>(e + 0x7C), cy = *reinterpret_cast<const int16_t*>(e + 0x7E);
    if (cx == -32768 || cy == -32768) return false;
    r->x = float(cx) * 32.f + *reinterpret_cast<const float*>(e + 0x70), r->y = float(cy) * 32.f + *reinterpret_cast<const float*>(e + 0x74), r->z = *reinterpret_cast<const float*>(e + 0x78);
    return std::isfinite(r->x) && std::isfinite(r->y) && std::isfinite(r->z);
}
int g_right = 0, g_wrong = 0;  // the places read so, held against the game's own answer
bool placesRight() { return g_wrong < 6 || g_right > g_wrong * 3; }
long g_made[5];  // references that came with: people, vehicles, objects, pickups, the game's own nearby lists
}  // namespace
extern "C" int nocatRefs(int* size) {  // places in use; -1: can't be read
    static uint64_t s_base = 0;
    static int s_known = 0;
    *size = 0;
    if (!s_known) {
        s_base = reinterpret_cast<uint64_t>(getGameBase()), s_known = -1;
        if (s_base && getGameVersion() == kBuild) { NC_TRY { if (*reinterpret_cast<const uint8_t*>(s_base + kRefStop) == 0xCC) s_known = 1; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {} }
    }
    if (s_known < 0) return -1;
    NC_TRY {
        const uint64_t p = *reinterpret_cast<const volatile uint64_t*>(s_base + kRefTable);
        if (p < 0x10000 || p >= (1ull << 47) || (p & 7)) return -1;
        const uint32_t cap = *reinterpret_cast<const volatile uint32_t*>(p + 0x0C), used = *reinterpret_cast<const volatile uint32_t*>(p + 0x10);
        if (cap < 256 || cap > 65536 || used > cap) return -1;
        *size = int(cap);
        return int(used);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
extern "C" int nocatRefsRoom(int keep) {  // how many more may be taken so that 1/keep of the table stays free; -1: it can't be read
    int size;
    const int used = nocatRefs(&size);
    return used < 0 ? -1 : (std::max)(0, size - used - size / keep);
}
extern "C" void nocatRefsBy(long out[5]) { for (int i = 0; i < 5; ++i) out[i] = g_made[i]; }
extern "C" void nocatRefsNear(int before) { int size; const int now = nocatRefs(&size); if (before >= 0 && now > before) g_made[4] += now - before; }
extern "C" void nocatRefsSaid(int kind) {  // seldom: a list was cut short
    static uint64_t s_next = 0;
    const uint64_t now = GetTickCount64();
    if (now < s_next) return;
    s_next = now + 10000;
    int size;
    const int used = nocatRefs(&size);
    char b[160];
    snprintf(b, sizeof(b), "[nocat] references: %d of the game's %d in use: the list of %s was cut short", used, size, kind == 0 ? "people" : kind == 1 ? "vehicles" : kind == 2 ? "objects" : "pickups");
    logLine(b);
}
// Those within r metres of a place, the nearest first; r <= 0: all of them. How many, or -1: this can't be read here.
extern "C" int nocatNearAll(int kind, const Vector3* at, float r, Entity* out, int cap) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || getGameVersion() != kBuild || kind < 0 || kind > 2 || cap <= 0) return -1;
    static uint64_t found[kThings];
    static Raw raw[kThings];
    const int n = walk(base, kind, found, kThings);
    if (n < 0) return -1;
    int m = 0;
    const bool trust = placesRight();
    NC_TRY {
        for (int i = 0; i < n; ++i) {
            Raw q{found[i], 0, 0, 0, 0};
            if (trust && place(found[i], &q)) {
                q.d = std::sqrt((q.x - at->x) * (q.x - at->x) + (q.y - at->y) * (q.y - at->y) + (q.z - at->z) * (q.z - at->z));
                if (r > 0 && q.d > r) continue;
            } else q.d = 1e6f;  // on something else, or not known: after the others
            raw[m++] = q;
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    std::sort(raw, raw + m, [](const Raw& a, const Raw& b) { return a.d < b.d; });
    int size, made = 0;
    const int before = nocatRefs(&size);
    int blind = 0;
    for (int i = 0; i < m && made < cap; ++i) {
        const int used = nocatRefs(&size);
        const bool room = used < 0 ? blind < kBlindMost[kind] : size - used > size / 4;
        static bool s_makes = false;  // should even the plain question make one
        if (s_makes && !room) { nocatRefsSaid(kind); break; }
        if (!handle(base + kHandleOf, raw[i].e, &out[made], 0)) {  // it has none yet
            if (kind != 2) continue;
            if (!room) { nocatRefsSaid(kind); continue; }
            ++blind;
            if (!handle(base + kHandleOf, raw[i].e, &out[made], 2)) continue;
        }
        else if (used >= 0 && !s_makes && nocatRefs(&size) > used) s_makes = true, logLine("[nocat] references: asking for one makes one");
        if (raw[i].d < 1e5f && g_right + g_wrong < 200) {
            const Vector3 c = ENTITY::GET_ENTITY_COORDS(out[made], FALSE);
            const float off = std::fabs(c.x - raw[i].x) + std::fabs(c.y - raw[i].y) + std::fabs(c.z - raw[i].z);
            if (c.x || c.y || c.z) ++(off < 4.f ? g_right : g_wrong);
        }
        ++made;
    }
    const int after = nocatRefs(&size);
    if (before >= 0 && after > before) g_made[kind] += after - before;
    return made;
}
extern "C" bool nocatRefsWho(int all[3], int with[3]) {  // people, vehicles, objects: loaded, and those of them with a reference
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || getGameVersion() != kBuild) return false;
    static uint64_t found[kThings];
    for (int k = 0; k < 3; ++k) {
        all[k] = walk(base, k, found, kThings), with[k] = 0;
        Entity e;
        for (int i = 0; i < all[k]; ++i) with[k] += handle(base + kHandleOf, found[i], &e, 0);
    }
    return true;
}
extern "C" int nocatObjectsWhere(const Vector3* at, int bands[6], int* cap) {  // the objects loaded: within 30 m, 100, 300, 1000, further, on something else; how many there can be
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    for (int i = 0; i < 6; ++i) bands[i] = 0;
    *cap = 0;
    if (!base || getGameVersion() != kBuild) return -1;
    static uint64_t found[kThings];
    const int n = walk(base, 2, found, kThings);
    NC_TRY {
        if (n > 0) *cap = int(reinterpret_cast<const Header*>(*reinterpret_cast<const uint64_t*>(base + kPool[2]))->capacity);
        for (int i = 0; i < n; ++i) {
            Raw q{found[i], 0, 0, 0, 0};
            if (!place(found[i], &q)) { ++bands[5]; continue; }
            const float d = std::sqrt((q.x - at->x) * (q.x - at->x) + (q.y - at->y) * (q.y - at->y) + (q.z - at->z) * (q.z - at->z));
            ++bands[d < 30 ? 0 : d < 100 ? 1 : d < 300 ? 2 : d < 1000 ? 3 : 4];
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return n;
}
extern "C" void nocatPlaces(int* right, int* wrong) { *right = g_right, *wrong = g_wrong; }
extern "C" int nocatWorldAll(int kind, Entity* out, int cap) {  // what every list of the menu goes through (kerosene.h: worldGetAll)
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
    if (kind >= 0 && kind <= 2 && cap > 0) if (const int n = nocatNearAll(kind, &at, 0.f, out, cap); n >= 0) return n;
    int size;
    const int before = nocatRefs(&size), room = before < 0 ? kBlindMost[kind & 3] : (std::max)(0, size - before - size / 4);
    if (cap > room) cap = room, nocatRefsSaid(kind);
    if (cap <= 0) return 0;
    const int n = worldGetAll(kind, out, cap), after = nocatRefs(&size);
    if (before >= 0 && after > before) g_made[kind & 3] += after - before;
    return n < cap ? n : cap;
}
extern "C" int nocatAll(int kind, Entity* out, int cap) { return nocatWorldAll(kind, out, cap); }
