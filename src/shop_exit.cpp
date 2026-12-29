// Barber Here's exit (shop_exit.h). What it does: Kerosene PR #446 by Denni (d2a7229, src/barber/sync_hook.cpp, MIT).
// How it gets into the game: the stub of Kerosene PR #442 by Infiexe (c912291, src/skin.cpp, MIT) in place of SafetyHook.
#include "kerosene.h"
#include "shop_exit.h"

#if defined(_WIN32) && defined(NOCAT_SEH)
#include <tlhelp32.h>
#include <atomic>
#include <cstring>
#include <initializer_list>

namespace barberSync {
namespace {
constexpr uintptr_t kSync = 0x5557E0;  // FUN_1405557E0(component, u32): applies a pending placement to the entity
using SyncFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);

std::atomic<uint64_t> g_entity{0};
std::atomic<bool> g_armed{false};
std::atomic<bool> g_replaced{false};

// The stub stays in the game for good and calls through cb, so the plugin can be unloaded and loaded again: a new copy
// finds it by its address, kept in the process environment.
constexpr uint64_t kMagic = 0x314558455041434Eull;  // "NCAPEXE1"
constexpr const char* kEnv = "NOCAT_SHOP_EXIT_HOOK1";
struct Hook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;    // SyncFn, or null: straight to the game's routine
    volatile LONG busy;   // threads that may be in our code
    uint32_t installed;
    uint32_t len;         // bytes of the game's routine that moved
    uint64_t tramp;       // address of trampCode
    RUNTIME_FUNCTION rf;
    uint8_t unwind[8];
    uint8_t stub[0x50];
    uint8_t trampCode[0x40];
};
Hook* g_hook = nullptr;

uint64_t detour(uint64_t c, uint64_t a2, uint64_t a3, uint64_t a4) {
    const uint64_t e = g_entity.load();
    if (g_armed.load() && c && e && (*reinterpret_cast<const uint64_t*>(c + 8) & ~0xFull) == e) {
        float cx, cy, ex, ey;
        uint32_t cs, es;
        std::memcpy(&cx, reinterpret_cast<const void*>(c + 0x70), 4);
        std::memcpy(&cy, reinterpret_cast<const void*>(c + 0x74), 4);
        std::memcpy(&cs, reinterpret_cast<const void*>(c + 0x7C), 4);
        std::memcpy(&ex, reinterpret_cast<const void*>(e + 0x70), 4);
        std::memcpy(&ey, reinterpret_cast<const void*>(e + 0x74), 4);
        std::memcpy(&es, reinterpret_cast<const void*>(e + 0x7C), 4);
        const float dx = cx - ex, dy = cy - ey;
        if (cs != es || dx * dx + dy * dy > 25.0f) {  // a target in another sector or more than 5 m away: the exit warp
            // left out as a whole, so Jason stays like Lucia (whose exit has none); another target set him down in the air
            g_replaced = true;
            return 0;
        }
    }
    return reinterpret_cast<SyncFn>(g_hook->tramp)(c, a2, a3, a4);
}

// How long one instruction is, of the few a routine starts with and that run anywhere: push, sub rsp, a move between
// registers, a register kept on the stack. 0: another one.
int plain(const uint8_t* p) {
    int i = 0;
    const bool rex = (p[0] & 0xF0) == 0x40;
    if (rex) ++i;
    if (p[i] >= 0x50 && p[i] <= 0x57) return i + 1;
    if (rex && (p[0] & 8) && p[i] == 0x83 && p[i + 1] == 0xEC) return i + 3;
    if (rex && (p[0] & 8) && p[i] == 0x81 && p[i + 1] == 0xEC) return i + 6;
    if ((p[i] == 0x89 || p[i] == 0x8B) && p[i + 1] >= 0xC0) return i + 2;
    int m = 0;  // where the ModRM byte of a store is
    if (p[i] == 0x89) m = i + 1;
    else if (p[i] == 0x0F && (p[i + 1] == 0x29 || p[i + 1] == 0x11)) m = i + 2;
    else if (!rex && p[0] == 0xC5 && (p[2] == 0x29 || p[2] == 0x11)) m = 3;
    if (!m || (p[m] & 7) != 4 || p[m + 1] != 0x24) return 0;  // [rsp + n] only
    const int mod = p[m] >> 6;
    return mod == 0 ? m + 2 : mod == 1 ? m + 3 : mod == 2 ? m + 6 : 0;
}
constexpr int kJump = 14, kMost = 32;
int startLen(const uint8_t* code) {
    int n = 0;
    while (n < kJump) {
        const int k = plain(code + n);
        if (!k) return 0;
        n += k;
    }
    return n <= kMost ? n : 0;
}
bool codeAt(uint64_t at, uint8_t* out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
void jumpTo(const Hook* h, uint8_t* out) {  // jmp [rip+0] to the stub, then nops
    std::memset(out, 0x90, kMost);
    out[0] = 0xFF, out[1] = 0x25, out[2] = out[3] = out[4] = out[5] = 0;
    const uint64_t to = reinterpret_cast<uint64_t>(h->stub);
    std::memcpy(out + 6, &to, 8);
}
Hook* find(uint64_t target) {
    char v[40] = {};
    if (!GetEnvironmentVariableA(kEnv, v, sizeof v)) return nullptr;
    const uint64_t a = strtoull(v, nullptr, 16);
    uint64_t head[2] = {};
    if (!a || !codeAt(a, reinterpret_cast<uint8_t*>(head), sizeof head) || head[0] != kMagic || head[1] != target) return nullptr;
    return reinterpret_cast<Hook*>(a);
}
Hook* make(uint64_t target, const uint8_t* code, int len) {
    auto* h = static_cast<Hook*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!h) return nullptr;
    std::memset(h, 0, sizeof *h);
    h->magic = kMagic, h->target = target, h->len = uint32_t(len);
    uint8_t* t = h->trampCode;
    std::memcpy(t, code, size_t(len));
    t += len;
    const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
    std::memcpy(t, jmp, 6);
    const uint64_t back = target + uint64_t(len);
    std::memcpy(t + 6, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->trampCode);
    // sub rsp,28h; lock inc [busy]; mov rax,[cb]; if set: call rax; lock dec [busy]; add rsp,28h; ret.
    // If not: lock dec [busy]; add rsp,28h; jmp [tramp]. The four arguments go through untouched, and so does the result.
    uint8_t* p = h->stub;
    auto put = [&p](std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; };
    auto rel = [&p](const volatile void* to) {
        const int32_t r = int32_t(reinterpret_cast<intptr_t>(const_cast<const void*>(to)) - reinterpret_cast<intptr_t>(p + 4));
        std::memcpy(p, &r, 4);
        p += 4;
    };
    put({0x48, 0x83, 0xEC, 0x28, 0xF0, 0xFF, 0x05}), rel(&h->busy);
    put({0x48, 0x8B, 0x05}), rel(&h->cb);
    put({0x48, 0x85, 0xC0, 0x74, 0x0E});
    put({0xFF, 0xD0, 0xF0, 0xFF, 0x0D}), rel(&h->busy);
    put({0x48, 0x83, 0xC4, 0x28, 0xC3});
    put({0xF0, 0xFF, 0x0D}), rel(&h->busy);
    put({0x48, 0x83, 0xC4, 0x28, 0xFF, 0x25}), rel(&h->tramp);
    const uint8_t uw[8] = {0x01, 0x04, 0x01, 0x00, 0x04, 0x42, 0x00, 0x00};  // sub rsp,28h
    std::memcpy(h->unwind, uw, sizeof uw);
    const uint64_t at = reinterpret_cast<uint64_t>(h);
    h->rf.BeginAddress = DWORD(reinterpret_cast<uint64_t>(h->stub) - at);
    h->rf.EndAddress = DWORD(reinterpret_cast<uint64_t>(p) - at);
    h->rf.UnwindData = DWORD(reinterpret_cast<uint64_t>(h->unwind) - at);
    FlushInstructionCache(GetCurrentProcess(), h, 0x1000);
    RtlAddFunctionTable(&h->rf, 1, at);
    SetEnvironmentVariableA(kEnv, util::fmt("%llx", (unsigned long long)at).c_str());
    return h;
}
// Writes the jump while every other thread is held, and only if none of them is inside the bytes it replaces. Nothing
// in the held part allocates or takes a lock. *again: a thread was in there, try again.
bool write(uint64_t target, const uint8_t* bytes, size_t len, bool* again) {
    static HANDLE th[2048];
    static bool held[2048];
    int count = 0;
    *again = false;
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    THREADENTRY32 te = {};
    te.dwSize = sizeof te;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
        if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && count < 2048)
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[count++] = h;
    CloseHandle(snap);
    for (int i = 0; i < count; ++i) held[i] = SuspendThread(th[i]) != DWORD(-1);
    for (int i = 0; i < count && !*again; ++i) {
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (held[i] && GetThreadContext(th[i], &c) && c.Rip > target && c.Rip < target + len) *again = true;
    }
    bool done = false;
    DWORD old = 0;
    if (!*again && VirtualProtect(reinterpret_cast<void*>(target), len, PAGE_EXECUTE_READWRITE, &old)) {
        std::memcpy(reinterpret_cast<void*>(target), bytes, len);
        VirtualProtect(reinterpret_cast<void*>(target), len, old, &old);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(target), len);
        done = true;
    }
    for (int i = 0; i < count; ++i) {
        if (held[i]) ResumeThread(th[i]);
        CloseHandle(th[i]);
    }
    return done;
}
}  // namespace

bool install(uintptr_t gameBase) {
    if (g_hook) return true;
    if (!gameBase || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    const uint64_t target = gameBase + kSync;
    uint8_t code[kMost + 16] = {}, jmp[kMost];
    if (!codeAt(target, code, sizeof code)) return false;
    Hook* h = find(target);
    if (h && h->installed) {
        jumpTo(h, jmp);
        if (h->len < uint32_t(kJump) || h->len > uint32_t(kMost) || std::memcmp(code, jmp, h->len)) return false;  // something else changed it since
    } else {
        const int len = startLen(code);
        if (!len) return util::log("shop exit: the game's routine doesn't start as expected: left alone"), false;
        if (!h || h->len != uint32_t(len) || std::memcmp(h->trampCode, code, size_t(len))) h = make(target, code, len);
        if (!h) return false;
        jumpTo(h, jmp);
        bool done = false, again = true;
        for (int i = 0; i < 20 && !done && again; ++i) {
            if (i) Sleep(1);
            done = write(target, jmp, size_t(len), &again);
        }
        if (!done) return false;
        h->installed = 1;
    }
    g_hook = h;
    InterlockedExchangePointer(&h->cb, reinterpret_cast<void*>(&detour));
    util::log("shop exit: hooked at game+%llX (%u bytes moved)", (unsigned long long)kSync, h->len);
    return true;
}
void arm(uint64_t playerEntity) { g_entity = playerEntity; g_replaced = false; g_armed = playerEntity != 0; }
void disarm() { g_armed = false; }
bool takeReplaced() { return g_replaced.exchange(false); }
void shutdown() {
    Hook* const h = g_hook;
    if (!h) return;
    g_armed = false;
    InterlockedCompareExchangePointer(&h->cb, nullptr, reinterpret_cast<void*>(&detour));
    for (int i = 0; i < 2000 && h->busy > 0; ++i) Sleep(1);
    Sleep(1);  // the last one is out of our code by now, on its way back through the stub
}
}  // namespace barberSync
#else
namespace barberSync {
bool install(uintptr_t) { return false; }
void arm(uint64_t) {}
void disarm() {}
bool takeReplaced() { return false; }
void shutdown() {}
}  // namespace barberSync
#endif
