// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Every ped or vehicle the game has loaded, read straight from its pools: a flag and a type byte each, nothing copied.
// Pool layout and the handle maker's role: ViceHook's worldGetAll (MIT) and VISE (MIT). Build 1.0.2.1 only; else ViceHook's own.
#include "seh.h"
#include <cstdint>
#include "main.h"
namespace {
constexpr uint32_t kBuild = 1794606036u;
constexpr uint64_t kPool[] = {0xABB6918, 0xABBE8C8}, kHandleOf = 0x2A6520;  // as ViceHook.log prints them (ped_pool, vehicle_pool, entity_handle)
struct Header { uint64_t storage; uint32_t stride, capacity, used, reserved; uint64_t pages, freeHead, slots; uint32_t mask, pad; };
bool handle(uint64_t fn, uint64_t entity, Entity* out) {
    alignas(16) uint64_t h[2] = {};
    NC_TRY { reinterpret_cast<void (*)(uint64_t, uint64_t*, int)>(fn)(entity, h, 0); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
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
}  // namespace
extern "C" int nocatAll(int kind, Entity* out, int cap) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    static uint64_t found[2048];
    const int n = base && getGameVersion() == kBuild && (kind == 0 || kind == 1) ? walk(base, kind, found, cap < 2048 ? cap : 2048) : -1;
    if (n < 0) return worldGetAll(kind, out, cap);
    int made = 0;
    for (int i = 0; i < n; ++i) if (handle(base + kHandleOf, found[i], &out[made])) ++made;
    return made;
}
