// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The Coil Shocker (the game's taser) called Portal Gun, on the weapon wheel and everywhere else the game writes its name. The game has no
// call for that, so its own text is found in memory, once, on a thread of its own, and changed in place: the same length, put back when off.
#include "seh.h"
#include "kerosene.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>
namespace nocat::gunname {
void set(bool portal);
int places();  // -1: still looking
namespace {
constexpr char kOld[] = "Coil Shocker", kNew[] = "Portal Gun  ";
static_assert(sizeof kOld == sizeof kNew, "the same room");
constexpr size_t kLen = sizeof kOld - 1;
struct Place { uintptr_t at; bool wide, upper; };
std::vector<Place> g_places;
std::atomic<int> g_state{0};  // 0 not looked yet, 1 looking, 2 done
std::atomic<bool> g_want{false};

char form(const char* s, size_t i, bool upper) { return upper ? char(std::toupper(static_cast<unsigned char>(s[i]))) : s[i]; }
bool same(const uint8_t* p, const char* s, bool wide, bool upper) {
    for (size_t i = 0; i < kLen; ++i) if (wide ? p[i * 2] != uint8_t(form(s, i, upper)) || p[i * 2 + 1] : p[i] != uint8_t(form(s, i, upper))) return false;
    return true;
}
void write(const Place& p, const char* from, const char* to) {
    NC_TRY {
        uint8_t* b = reinterpret_cast<uint8_t*>(p.at);
        if (!same(b, from, p.wide, p.upper)) return;  // something else is there now
        for (size_t i = 0; i < kLen; ++i) b[p.wide ? i * 2 : i] = uint8_t(form(to, i, p.upper));
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { }
}
void apply() { for (const Place& p : g_places) write(p, g_want ? kOld : kNew, g_want ? kNew : kOld); }
// One stretch of memory: every "Coil Shocker" in it. 'S' is rare enough after "Coil " to look for the capital C first.
void lookIn(const uint8_t* p, size_t n, std::vector<Place>* out) {
    NC_TRY {
        const uint8_t* end = p + n - kLen * 2;
        for (const uint8_t* c = p; c < end && out->size() < 64;) {
            c = static_cast<const uint8_t*>(memchr(c, 'C', size_t(end - c)));
            if (!c) break;
            for (int k = 0; k < 4; ++k) if (same(c, kOld, k & 1, k & 2)) { out->push_back({reinterpret_cast<uintptr_t>(c), bool(k & 1), bool(k & 2)}); break; }
            ++c;
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { }
}
void look() {
    const auto t0 = util::now();
    std::vector<Place> found;
    size_t mb = 0;
    MEMORY_BASIC_INFORMATION mi;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&kOld), &self);
    const uintptr_t mine = reinterpret_cast<uintptr_t>(found.data());
    (void)mine;
    for (uintptr_t at = 0x10000; at < 0x10000000000ull && VirtualQuery(reinterpret_cast<void*>(at), &mi, sizeof mi); at = reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize) {
        if (mi.State != MEM_COMMIT || mi.Protect != PAGE_READWRITE || mi.AllocationBase == self || mi.Type == MEM_IMAGE || mi.RegionSize < 64) continue;
        for (size_t o = 0; o < mi.RegionSize; o += 1 << 20) lookIn(static_cast<const uint8_t*>(mi.BaseAddress) + o, std::min<size_t>((1 << 20) + 64, mi.RegionSize - o), &found);
        mb += mi.RegionSize >> 20;
    }
    util::log("gun name: \"%s\" found in %zu places (%zu MB looked through in %.1f s)", kOld, found.size(), mb, util::now() - t0);
    for (const Place& p : found) util::log("gun name: at %p, %s%s", reinterpret_cast<void*>(p.at), p.wide ? "wide" : "plain", p.upper ? ", capitals" : "");
    g_places.swap(found);
    g_state = 2;
    apply();
}
}  // namespace
void set(bool portal) {
    if (g_want == portal && g_state != 0) return;
    g_want = portal;
    if (g_state == 2) apply();
    else if (portal && g_state == 0) { g_state = 1; std::thread([] {  // the plugin stays loaded until it's done
            HMODULE self = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&kOld), &self);
            look();
            if (self) FreeLibraryAndExitThread(self, 0);
        }).detach(); }
}
int places() { return g_state == 2 ? int(g_places.size()) : -1; }
}  // namespace nocat::gunname
