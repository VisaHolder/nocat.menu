// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Camera FOV: a wider (or narrower) view on foot, in cars and in first person. From Riptide (MIT), src/camfov.cpp.
//
// How (game build 1.0.2.1 only; the same place ChuangHoward902's gta6-fov-wheel (MIT) changes it):
//   Every camera frame the game builds is copied by one function, which stores the frame's field of view (degrees,
//   vertical) with `vmovss [rcx+0x50], xmm0` at RVA 0x53AFAC5. The frame that is drawn is a global the getter at
//   RVA 0x53D3CD0 reads (`vmovss xmm0, [rip+disp]; ret`), so its address is known. This points that one store at
//   a stub of its own (a page near the game, never freed): when the frame being written is the drawn one, the stub
//   multiplies the value by the menu's number and caps it at 150 degrees; any other frame is stored as it was.
//   The menu sets the number every frame (third or first person, eased so a change never jumps).
// What keeps it from hurting anything:
//   - nothing changes until a row is moved off 100%;
//   - the build stamp, image size, the store's 5 bytes and the getter's bytes are checked first; anything else
//     (another FOV mod there, another build) leaves the game alone and says why;
//   - the 5 bytes are swapped in one 16-byte atomic write, and put back the same way on Off, Unload and reload.
#include "kerosene.h"
#include "seh.h"

namespace nocat::camfov {
namespace {
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint64_t kStoreRva = 0x053AFAC5;   // vmovss [rcx+50h], xmm0
constexpr uint64_t kGetterRva = 0x053D3CD0;  // vmovss xmm0, [rip+disp]; ret: the drawn frame's FOV
const uint8_t kStore[5] = {0xC5, 0xFA, 0x11, 0x41, 0x50};

int g_third = 100, g_first = 100;   // %
bool g_keepAim = true;              // aiming keeps the game's own zoom
float g_cur = 1.f;                  // the number in force now (eased)

int g_state = 0;                    // 0 not checked, 1 usable, -1 not usable
std::string g_why;
uint64_t g_base = 0, g_finalFrame = 0;
uint8_t* g_stub = nullptr;
bool g_patched = false;
uint8_t g_orig16[16] = {}, g_new16[16] = {};
float g_lastFov = 0.f;

bool peek(uint64_t p, void* out, size_t n) {
    NC_TRY {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } NC_EXCEPT(0) {
        return false;
    }
    return false;
}

bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != KEROSENE_GAME_BUILD || size != kImageSize) {
        g_why = util::fmt("needs game build 1.0.2.1 (this one is %08X)", stamp);
        return false;
    }
    uint8_t st[5] = {};
    if (!peek(g_base + kStoreRva, st, 5) || memcmp(st, kStore, 5) != 0) {
        g_why = st[0] == 0xE9 ? "another FOV mod already changed the game's camera (gta6-fov-wheel?)" : "the game's camera code isn't the expected one";
        util::log("camfov: locked: the store's bytes are %02X %02X %02X %02X %02X", st[0], st[1], st[2], st[3], st[4]);
        return false;
    }
    uint8_t g[9] = {};
    if (!peek(g_base + kGetterRva, g, 9) || g[0] != 0xC5 || g[1] != 0xFA || g[2] != 0x10 || g[3] != 0x05 || g[8] != 0xC3) {
        g_why = "the game's camera getter isn't the expected one";
        util::log("camfov: locked: the getter's bytes don't match");
        return false;
    }
    int32_t disp = 0;
    memcpy(&disp, g + 4, 4);
    const uint64_t fovGlobal = g_base + kGetterRva + 8 + int64_t(disp);
    g_finalFrame = fovGlobal - 0x50;
    if ((g_base + kStoreRva) / 16 != (g_base + kStoreRva + 4) / 16) {
        g_why = "the camera code straddles two blocks";
        return false;
    }
    g_state = 1;
    util::log("camfov: bound (drawn frame at %llX)", (unsigned long long)g_finalFrame);
    return true;
}

uint8_t* allocNear(uint64_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uint64_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const uint64_t lo = at > 0x7FF00000ull ? at - 0x7FF00000ull : gran, hi = at + 0x7FF00000ull;
    for (uint64_t d = gran; d < 0x7FF00000ull; d += gran) {
        for (int sgn = 0; sgn < 2; ++sgn) {
            const uint64_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) return static_cast<uint8_t*>(p);
        }
    }
    return nullptr;
}

// The stub. Data: +0x80 the drawn frame's address, +0x88 the multiplier, +0x8C the cap (degrees).
//   pushfq; push rax; mov rax,[rip+..]; cmp rcx,rax; jne skip; vmulss xmm0,xmm0,[rip+..]; vminss xmm0,xmm0,[rip+..]
//   skip: pop rax; popfq; vmovss [rcx+50h],xmm0; jmp [rip+0]; dq back
constexpr size_t kFrameOff = 0x80, kMulOff = 0x88, kCapOff = 0x8C;
bool buildStub() {
    if (g_stub) return true;
    g_stub = allocNear(g_base + kStoreRva);
    if (!g_stub) return false;
    uint8_t* p = g_stub;
    auto put = [&](std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; };
    auto rel = [&](size_t dataOff) {  // disp32 to g_stub+dataOff from the end of this 4-byte field
        const int32_t d = int32_t(int64_t(dataOff) - int64_t((p - g_stub) + 4));
        memcpy(p, &d, 4);
        p += 4;
    };
    put({0x9C, 0x50});                // pushfq; push rax
    put({0x48, 0x8B, 0x05}); rel(kFrameOff);  // mov rax, [frame]
    put({0x48, 0x39, 0xC1});          // cmp rcx, rax
    put({0x75, 16});                  // jne skip (two 8-byte instructions)
    put({0xC5, 0xFA, 0x59, 0x05}); rel(kMulOff);  // vmulss xmm0, xmm0, [mul]
    put({0xC5, 0xFA, 0x5D, 0x05}); rel(kCapOff);  // vminss xmm0, xmm0, [cap]
    put({0x58, 0x9D});                // skip: pop rax; popfq
    put({0xC5, 0xFA, 0x11, 0x41, 0x50});  // the game's own store
    put({0xFF, 0x25, 0x00, 0x00, 0x00, 0x00});
    const uint64_t back = g_base + kStoreRva + 5;
    memcpy(p, &back, 8);
    memcpy(g_stub + kFrameOff, &g_finalFrame, 8);
    const float one = 1.f, cap = 150.f;
    memcpy(g_stub + kMulOff, &one, 4);
    memcpy(g_stub + kCapOff, &cap, 4);
    FlushInstructionCache(GetCurrentProcess(), g_stub, 0x100);
    return true;
}

bool swap16(const uint8_t* from, const uint8_t* to) {
    const uint64_t block = (g_base + kStoreRva) & ~15ull;
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(block), 16, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    NC_TRY {
        alignas(16) unsigned long long was[2];
        unsigned long long lo = 0, hi = 0;
        memcpy(was, from, 16);
        memcpy(&lo, to, 8);
        memcpy(&hi, to + 8, 8);
        __asm__ __volatile__("lock cmpxchg16b %1" : "=@ccz"(ok), "+m"(*reinterpret_cast<volatile __int128*>(block)), "+a"(was[0]), "+d"(was[1]) : "b"(lo), "c"(hi) : "memory");
    } NC_EXCEPT(0) {
        ok = false;
    }
    DWORD tmp = 0;
    VirtualProtect(reinterpret_cast<void*>(block), 16, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(block), 16);
    return ok;
}

bool patch() {
    if (g_patched) return true;
    if (!check()) return false;
    if (!buildStub()) { g_why = "no memory near the game for the stub"; g_state = -1; return false; }
    const uint64_t block = (g_base + kStoreRva) & ~15ull;
    const size_t at = size_t(g_base + kStoreRva - block);
    if (!peek(block, g_orig16, 16)) return false;
    memcpy(g_new16, g_orig16, 16);
    const int64_t rel = int64_t(reinterpret_cast<uint64_t>(g_stub)) - int64_t(g_base + kStoreRva + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) { g_why = "the stub is out of reach"; g_state = -1; return false; }
    g_new16[at] = 0xE9;
    const int32_t r = int32_t(rel);
    memcpy(g_new16 + at + 1, &r, 4);
    if (!swap16(g_orig16, g_new16)) { g_why = "the game's code can't be changed"; g_state = -1; return false; }
    g_patched = true;
    util::log("camfov: on (stub %p)", g_stub);
    return true;
}

void unpatch() {
    if (!g_patched) return;
    if (swap16(g_new16, g_orig16)) g_patched = false;
    util::log("camfov: game code put back%s", g_patched ? " FAILED" : "");
}

void setMul(float k) {
    if (!g_stub) return;
    *reinterpret_cast<volatile float*>(g_stub + kMulOff) = k;
}

bool firstPerson() {
    const int m = firstperson::mode();
    if (m >= 0) return m == 2;
    return CAM::IS_FIRST_PERSON_CAMERA_ACTIVE(FALSE, FALSE, FALSE) != FALSE;
}

float target() {
    if (g_keepAim && PLAYER::IS_PLAYER_FREE_AIMING(game::player())) return 1.f;
    return float(firstPerson() ? g_first : g_third) / 100.f;
}
bool wanted() { return g_third != 100 || g_first != 100; }

}  // namespace

// After a hot reload the copy before this one puts the game's code back a moment after this one starts: up to 10 seconds
// for that, before a changed store counts as another mod's.
bool reloading(double now) {
    static const double until = now + 10.0;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    uint8_t op = 0;
    return now < until && base && peek(base + kStoreRva, &op, 1) && op == 0xE9;
}

void tick(double) {
    static double last = util::now();
    const double now = util::now();
    const float dt = float(std::clamp(now - last, 0.0, 0.1));
    last = now;
    if (!wanted()) {
        if (g_patched) {
            g_cur += (1.f - g_cur) * std::min(1.f, dt * 8.f);
            if (std::fabs(g_cur - 1.f) < 0.01f) { g_cur = 1.f; setMul(1.f); unpatch(); }
            else setMul(g_cur);
        }
        return;
    }
    if (g_state < 0) return;
    if (g_state == 0 && reloading(now)) return;
    if (!g_patched && !patch()) {
        util::notify("Camera FOV can't run: %s", g_why.c_str());
        return;
    }
    g_cur += (target() - g_cur) * std::min(1.f, dt * 6.f);
    setMul(g_cur);
    g_lastFov = CAM::GET_FINAL_RENDERED_CAM_FOV();
}

void shutdown() {
    unpatch();
}

void rows(ui::Menu& m) {
    m.integer("Field of View", &g_third, 40, 250, 5, "%d%%", "How much you see, on foot and in anything you drive or fly. 100% is the game's own, higher is wider.")
        .integer("First Person Field of View", &g_first, 40, 250, 5, "%d%%", "The same for first person.")
        .toggle("Keep Aim Zoom", &g_keepAim, "Aiming goes back to the game's own view, so guns feel as they always do.");
}

}  // namespace nocat::camfov
