// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// ViceHook's memRead and memWrite ask Windows about the whole region on every call: up to a third of a millisecond in the game's big heaps.
// These ask about the one page (half a microsecond) and copy under our own guard; anything unsure still goes to ViceHook's.
#pragma once
#include "seh.h"
#include "kerosene.h"
#include <cstring>
namespace nocat::fastmem {
inline bool here(const void* p, size_t n) {
    const uint64_t a = reinterpret_cast<uint64_t>(p);
    if (a < 0x10000 || !n || a + n < a || a >> 47) return false;
    for (uint64_t q = a & ~0xFFFull; q < a + n; q += 0x1000) if (!util::resident(q)) return false;
    return true;
}
__attribute__((noinline)) inline bool copy(void* to, const void* from, size_t n) {
    NC_TRY { memcpy(to, from, n); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return false;
}
inline bool read(const void* from, void* out, size_t n) { return here(from, n) ? copy(out, from, n) : (::memRead(from, out, n) & 0xFF) != 0; }
inline bool write(void* to, const void* in, size_t n) { return here(to, n) ? copy(to, in, n) : (::memWrite(to, in, n) & 0xFF) != 0; }
}  // namespace nocat::fastmem
#define memRead nocat::fastmem::read
#define memWrite nocat::fastmem::write
