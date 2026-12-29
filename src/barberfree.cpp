// Kerosene - the shop menus opened where you stand (native_wardrobe.cpp) cost nothing: the prices, while one is open.
//
// The game's purchase takes the price from its item database, not from the script's own question about it, and a price list without an
// entry fails the purchase. So every cash amount in the database is set to 0 when a menu opens and put back when it closes (and when
// Kerosene unloads). Only the running game's memory changes. Game build 1.0.2.1 only (the callers check it).
//
// The database is at *(game+0xABB9AA8): a table at +0x30 (u16 count at +0x38) and a second at +0x48 (+0x50); an entry has 0x28 bytes:
// +0x18 its records, +0x20 u16 how many. A record has 0x30 bytes: +0x00 the currency, +0x10 its amounts, +0x18 u16 how many; an amount
// is {u32 7C407083, u32 the amount}.
#include "kerosene.h"

#ifdef NOCAT_SEH
#include <windows.h>

namespace barberfree {
namespace {
constexpr uint32_t kCash = 0xC96FEC6Bu, kAmountTag = 0x7C407083u;
constexpr uint32_t kDbRva = 0xABB9AA8u;
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000) return false;
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<const void*>(p), &m, sizeof(m)) || m.State != MEM_COMMIT) return false;
    if (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    return p + n <= reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize;
}
struct Saved { uint32_t* at; uint32_t was; };
constexpr int kSavedMax = 40000;
Saved g_saved[kSavedMax];
int g_savedCount = 0;
uint8_t* gameAt(uint32_t rva) { return static_cast<uint8_t*>(const_cast<void*>(getGameBase())) + rva; }
// Windows is asked once for each stretch of memory, not for each of the ~100,000 places (that took 2 to 3 s). Holds for one walk only.
uint64_t g_okFrom = 0, g_okTo = 0;
bool readableNear(uint64_t at, size_t size) {
    if (at >= g_okFrom && at + size <= g_okTo) return true;
    if (!readable(at, size)) return false;
    MEMORY_BASIC_INFORMATION m{};
    if (!VirtualQuery(reinterpret_cast<const void*>(at), &m, sizeof(m))) return false;
    g_okFrom = reinterpret_cast<uint64_t>(m.BaseAddress);
    g_okTo = g_okFrom + m.RegionSize;
    return true;
}
// Some of the mod shops' prices are under a second currency.
constexpr uint32_t kCash2 = 0x039094F0u;
bool g_bothCash = false;
int cashAmounts(const uint8_t* rec, uint32_t** out, int max) {
    if (!readableNear(uint64_t(rec), 0x1A)) return 0;
    const uint32_t currency = *reinterpret_cast<const uint32_t*>(rec);
    if (currency != kCash && !(g_bothCash && currency == kCash2)) return 0;
    const uint64_t arr = *reinterpret_cast<const uint64_t*>(rec + 0x10);
    const int count = *reinterpret_cast<const uint16_t*>(rec + 0x18);
    if (count <= 0 || count > max || !readableNear(arr, size_t(count) * 8)) return 0;
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (*reinterpret_cast<const uint32_t*>(arr + i * 8) == kAmountTag) out[n++] = reinterpret_cast<uint32_t*>(arr + i * 8 + 4);
    return n;
}
// every record of one table: cash amounts to 0 (saved first); returns how many
int zeroTable(uint64_t entries, uint32_t count) {
    int n = 0;
    NC_TRY {
        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t* e = reinterpret_cast<const uint8_t*>(entries + uint64_t(i) * 0x28);
            const uint64_t recs = *reinterpret_cast<const uint64_t*>(e + 0x18);
            const uint32_t rc = *reinterpret_cast<const uint16_t*>(e + 0x20);
            for (uint32_t r = 0; r < rc && g_savedCount < kSavedMax; ++r) {
                uint32_t* found[8];
                const int k = cashAmounts(reinterpret_cast<const uint8_t*>(recs + uint64_t(r) * 0x30), found, 8);
                for (int j = 0; j < k && g_savedCount < kSavedMax; ++j) {
                    if (*found[j] == 0) continue;
                    g_saved[g_savedCount++] = {found[j], *found[j]};
                    *found[j] = 0;
                    ++n;
                }
            }
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
int dbFreeOn() {
    if (g_savedCount) return 0;
    uint64_t db = 0;
    NC_TRY {
        db = *reinterpret_cast<const uint64_t*>(gameAt(kDbRva));
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    if (!readable(db, 0x58)) return -1;
    g_okFrom = g_okTo = 0;
    int n = 0;
    n += zeroTable(*reinterpret_cast<const uint64_t*>(db + 0x30), *reinterpret_cast<const uint16_t*>(db + 0x38));
    n += zeroTable(*reinterpret_cast<const uint64_t*>(db + 0x48), *reinterpret_cast<const uint16_t*>(db + 0x50));
    return n;
}
int dbFreeOff() {
    int n = 0;
    NC_TRY {
        for (int i = 0; i < g_savedCount; ++i) {
            if (*g_saved[i].at == 0) *g_saved[i].at = g_saved[i].was;
            ++n;
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_savedCount = 0;
    return n;
}
}  // namespace

// bothCash: the mod shops' second currency too. On when a menu opens, off when it's closed.
void freeOn(bool bothCash) {
    g_bothCash = bothCash;
    util::log("Shop menus: free: %d prices at 0 while the menu is open", dbFreeOn());
}
void freeOff() {
    if (g_savedCount) util::log("Shop menus: free: %d prices back", dbFreeOff());
}
void shutdown() { freeOff(); }
}  // namespace barberfree
#else
namespace barberfree {
void freeOn(bool) {}
void freeOff() {}
void shutdown() {}
}  // namespace barberfree
#endif
