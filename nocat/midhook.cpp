// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
#include "midhook.h"
#include <tlhelp32.h>
#include <atomic>
#include <cstring>
#include <initializer_list>
namespace nocat::mid {
struct Site {
    uintptr_t at;
    uint8_t* stub;                  // [0] the handler, [8] how many threads are in it, then the code
    uint8_t was[16], jump[16];
    int len;
    std::atomic<int> state;         // 0 free, 1 prepared, 2 in place, 3 in place and closed
};
namespace {
Site g_sites[32];
SRWLOCK g_lock = SRWLOCK_INIT;      // the sound's own thread prepares its hooks, the script thread Surface Grip's. Taken before any thread is held
struct Hold { Hold() { AcquireSRWLockExclusive(&g_lock); } ~Hold() { ReleaseSRWLockExclusive(&g_lock); } };
uint8_t* g_page = nullptr;          // never freed: a thread may still be on its way through
size_t g_used = 0;
constexpr size_t kPage = 0x8000, kStub = 0x300;

// One instruction of the kinds these places have: its length, and where its rip-relative number is (0: none). 0: not one of them.
int decode(const uint8_t* p, int* rel) {
    *rel = 0;
    if (p[0] == 0xE8) return *rel = 1, 5;
    if (p[0] == 0x80 && (p[1] & 0xC0) == 0x80 && (p[1] & 7) != 4) return 7;  // and/or byte [reg+disp32], number
    int i;                           // where the ModRM byte is
    if (p[0] == 0xC5) {
        if (p[1] == 0xF8 && p[2] == 0x77) return 3;
        if ((p[2] >= 0x70 && p[2] <= 0x73) || p[2] == 0xC2 || (p[2] >= 0xC4 && p[2] <= 0xC6)) return 0;  // these carry a number after
        i = 3;
    } else if (p[0] == 0xC4) {
        if ((p[1] & 0x1F) != 2) return 0;
        i = 4;
    } else {
        i = (p[0] & 0xF0) == 0x40 ? 1 : 0;
        const uint8_t op = p[i];
        if (op != 0x89 && op != 0x8B && op != 0x8D && op != 0x85) return 0;
        ++i;
    }
    const int mod = p[i] >> 6, rm = p[i] & 7;
    int n = i + 1;
    if (mod == 3) return n;
    if (rm == 4) { if (mod == 0 && (p[n] & 7) == 5) return 0; ++n; }
    if (mod == 0 && rm == 5) return *rel = n, n + 4;
    return n + (mod == 1 ? 1 : mod == 2 ? 4 : 0);
}
bool near32(int64_t d) { return d >= INT32_MIN && d <= INT32_MAX; }
uint8_t* page(uintptr_t by) {        // free memory within reach of a 32-bit jump
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity, reach = 0x60000000;
    for (int down = 1; down >= 0; --down) {
        uintptr_t a = by & ~(step - 1);
        while (a > step && (down ? by - a : a - by) < reach) {
            MEMORY_BASIC_INFORMATION mi{};
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof mi)) break;
            const uintptr_t lo = reinterpret_cast<uintptr_t>(mi.BaseAddress), hi = lo + mi.RegionSize;
            if (mi.State == MEM_FREE) {
                const uintptr_t first = (lo + step - 1) & ~(step - 1), last = hi >= kPage ? (hi - kPage) & ~(step - 1) : 0;
                const uintptr_t want = down ? last : first;
                if (want >= lo && want + kPage <= hi && want > step)
                    if (void* m = VirtualAlloc(reinterpret_cast<void*>(want), kPage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return static_cast<uint8_t*>(m);
            }
            if (down) { if (lo <= step) break; a = (lo - 1) & ~(step - 1); }
            else a = (hi + step - 1) & ~(step - 1);
        }
    }
    return nullptr;
}
struct Out {
    uint8_t* p;
    void put(std::initializer_list<int> b) { for (int v : b) *p++ = uint8_t(v); }
    void num(int32_t v) { memcpy(p, &v, 4); p += 4; }
    void rip(const uint8_t* to) { num(int32_t(to - (p + 4))); }
    void ymm(int reg, bool save) {   // vmovdqu [rsp + 32 * reg], ymm, or back
        put({0xC5, reg < 8 ? 0xFE : 0x7E, save ? 0x7F : 0x6F, 0x84 | (reg & 7) << 3, 0x24});
        num(reg * 32);
    }
};
bool build(Site& s) {
    memset(s.stub, 0, 8);            // not the count: somebody may still be on the way out of it
    Out o{s.stub + 16};
    o.put({0x9C, 0x50, 0x51, 0x52, 0x53, 0x55, 0x56, 0x57, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57});  // pushfq, rax..r15
    o.put({0x48, 0x81, 0xEC}); o.num(512);                         // sub rsp, 512
    for (int i = 0; i < 16; ++i) o.ymm(i, true);
    o.put({0xF0, 0xFF, 0x05}); o.rip(s.stub + 8);                  // lock inc [threads]
    o.put({0x48, 0x8B, 0x05}); o.rip(s.stub);                      // mov rax, [handler]
    o.put({0x48, 0x89, 0xE3, 0x48, 0x89, 0xE1});                   // mov rbx, rsp; mov rcx, rsp
    o.put({0x48, 0x85, 0xC0, 0x74, 0x0E});                         // none: past the call
    o.put({0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xE4, 0xF0});       // its 32 bytes, rsp on 16
    o.put({0xFC, 0xC5, 0xF8, 0x77, 0xFF, 0xD0});                   // cld; vzeroupper; call rax
    o.put({0x48, 0x89, 0xDC});                                     // mov rsp, rbx
    o.put({0xF0, 0xFF, 0x0D}); o.rip(s.stub + 8);                  // lock dec [threads]
    for (int i = 0; i < 16; ++i) o.ymm(i, false);
    o.put({0x48, 0x81, 0xC4}); o.num(512);
    o.put({0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5F, 0x5E, 0x5D, 0x5B, 0x5A, 0x59, 0x58, 0x9D});
    const uint8_t* from = reinterpret_cast<const uint8_t*>(s.at);  // the game's own instructions, then back
    for (s.len = 0; s.len < 5;) {
        int rel;
        const int n = decode(from + s.len, &rel);
        if (!n || s.len + n > int(sizeof s.was)) return false;
        memcpy(o.p, from + s.len, size_t(n));
        if (rel) {
            int32_t v;
            memcpy(&v, o.p + rel, 4);
            const int64_t moved = int64_t(v) + (from + s.len - o.p);
            if (!near32(moved)) return false;
            v = int32_t(moved);
            memcpy(o.p + rel, &v, 4);
        }
        o.p += n;
        s.len += n;
    }
    const uint64_t back = s.at + s.len;
    o.put({0xFF, 0x25, 0, 0, 0, 0});
    memcpy(o.p, &back, 8);
    o.p += 8;
    if (o.p > s.stub + kStub) return false;
    const int64_t d = (s.stub + 16) - (from + 5);
    if (!near32(d)) return false;
    const int32_t d32 = int32_t(d);
    memcpy(s.was, from, size_t(s.len));
    memset(s.jump, 0x90, sizeof s.jump);
    s.jump[0] = 0xE9;
    memcpy(s.jump + 1, &d32, 4);
    FlushInstructionCache(GetCurrentProcess(), s.stub, kStub);
    return true;
}
// Writes while every other thread is held and none is inside the bytes that change. Nothing held may allocate or lock.
int write(int from, int to, bool in) {
    static HANDLE th[2048];
    static bool held[2048];
    bool any = false;
    for (const Site& s : g_sites) any |= s.state == from;
    if (!any) return 0;
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    int n = 0;
    bool all = true;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te)) do {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        if (n == 2048) { all = false; break; }
        if (const HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[n++] = h;
    } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    int r = all ? 0 : -1;
    for (int i = 0; i < n; ++i) held[i] = !r && SuspendThread(th[i]) != DWORD(-1);
    for (int i = 0; i < n && !r; ++i) {
        if (!held[i]) continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (!GetThreadContext(th[i], &c)) continue;
        for (const Site& s : g_sites) if (s.state == from && c.Rip > s.at && c.Rip < s.at + s.len) r = -2;
    }
    for (Site& s : g_sites) {
        if (r || s.state != from) continue;
        DWORD old, tmp;
        void* const p = reinterpret_cast<void*>(s.at);
        if (memcmp(p, in ? s.was : s.jump, size_t(s.len)) || !VirtualProtect(p, size_t(s.len), PAGE_EXECUTE_READWRITE, &old)) {
            s.state = in ? 0 : 3;    // somebody else changed it since: left alone
            if (in) r = -3;
            continue;
        }
        memcpy(p, in ? s.jump : s.was, size_t(s.len));
        VirtualProtect(p, size_t(s.len), old, &tmp);
        FlushInstructionCache(GetCurrentProcess(), p, size_t(s.len));
        s.state = to;
    }
    for (int i = 0; i < n; ++i) { if (held[i]) ResumeThread(th[i]); CloseHandle(th[i]); }
    return r ? r : n + 1;
}
int again(int from, int to, bool in) {
    const Hold hold;
    int r = -2;
    for (int i = 0; i < 20 && r == -2; ++i) { if (i) Sleep(1); r = write(from, to, in); }
    return r;
}
}  // namespace

Hook prepare(uintptr_t at, Handler handler) {
    const Hold hold;
    if (!g_page && !(g_page = page(at))) return {};
    for (Site& s : g_sites) {
        if (s.state) continue;
        if (!s.stub) {
            if (g_used + kStub > kPage) return {};
            s.stub = g_page + g_used;
            g_used += kStub;
        } else if (s.at != at) {
            continue;                // its stub is only written again for the same place
        }
        s.at = at;
        if (!build(s)) return {};
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(s.stub), LONG64(reinterpret_cast<uintptr_t>(handler)));
        s.state = 1;
        return Hook(&s);
    }
    return {};
}
void Hook::reset() {
    Site* const x = s;
    s = nullptr;
    if (!x) return;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(x->stub), 0);
    int one = 1, two = 2;
    if (!x->state.compare_exchange_strong(one, 0)) x->state.compare_exchange_strong(two, 3);
    for (int i = 0; i < 2000 && *reinterpret_cast<volatile LONG*>(x->stub + 8) > 0; ++i) Sleep(1);
}
bool waiting() { for (const Site& s : g_sites) if (s.state == 1) return true; return false; }
int install() { return again(1, 2, true); }
int restore() { return again(3, 0, false); }
}  // namespace nocat::mid
