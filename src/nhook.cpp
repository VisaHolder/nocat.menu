// Kerosene - a hook on one of the game's own script natives, by the address of its handler (build 1.0.2.1).
//
// A feature's stub runs instead of the handler and calls the original through a trampoline (the shop menus: which items are for sale,
// their names, their prices...). The handler's first bytes are checked for the one shape these handlers have; anything else is left
// alone. detach and Kerosene's unloading put the game's bytes back. Script thread only.
#include "kerosene.h"

#ifdef NOCAT_SEH
#include <windows.h>

namespace nhook {
namespace {
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p > 0x00007FFFFFFFFFFFull || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(mi.Protect & 0xEE))
            return false;
    return true;
}
// The two shapes these handlers start with; every byte up to the first jump is position independent.
//   push rsi; sub rsp, NN; cmp dword [rcx+10h], 0; mov rsi, rcx                      (12 bytes, then js rel32)
//   push rsi; push rdi; sub rsp, NN; cmp dword [rcx+10h], 0; mov rsi, rcx            (13 bytes, then js rel8)
//   push rsi; push rdi; push rbx; sub rsp, NN; cmp ...; mov rsi, rcx                 (14 bytes, 5A40EA054C33F259)
// In general: one to four one-byte pushes (rsi, rdi, rbx, rbp), then exactly those three instructions, then the js.
int prologue(const uint8_t* p) {
    int i = 0;
    while (i < 4 && (p[i] == 0x56 || p[i] == 0x57 || p[i] == 0x53 || p[i] == 0x55)) ++i;
    if (!i) return 0;
    if (p[i] == 0x48 && p[i + 1] == 0x81 && p[i + 2] == 0xEC) i += 7;  // sub rsp, imm32
    else if (p[i] == 0x48 && p[i + 1] == 0x83 && p[i + 2] == 0xEC) i += 4;  // sub rsp, imm8
    else return 0;
    if (!(p[i] == 0x83 && p[i + 1] == 0x79 && p[i + 2] == 0x10 && p[i + 3] == 0x00)) return 0;  // cmp dword [rcx+10h], 0
    i += 4;
    if (!(p[i] == 0x48 && p[i + 1] == 0x89 && p[i + 2] == 0xCE)) return 0;  // mov rsi, rcx
    i += 3;
    if (!(p[i] == 0x78 || (p[i] == 0x0F && p[i + 1] == 0x88))) return 0;  // js
    return i >= 12 && i <= 16 ? i : 0;
}
bool patch(uint8_t* at, const uint8_t* bytes, size_t n) {
    DWORD old = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}
struct Hook { uint32_t rva = 0; uint8_t* at = nullptr; uint8_t saved[16] = {}; int stolen = 0; bool on = false; };
constexpr int kMax = 24;
Hook g_hooks[kMax];
uint8_t* g_tramp = nullptr;
}  // namespace
// *original: what the stub calls to run the game's handler. True: the stub is in (or was already).
bool attach(uint32_t rva, void (*stub)(void*), void (**original)(void*)) {
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    if (!base || getGameVersion() != KEROSENE_GAME_BUILD || !stub || !original) return false;
    int slot = -1;
    for (int i = 0; i < kMax; ++i) {
        if (g_hooks[i].on && g_hooks[i].rva == rva) return true;  // already there
        if (slot < 0 && !g_hooks[i].on) slot = i;
    }
    if (slot < 0) return false;
    if (!g_tramp) g_tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_tramp) return false;
    Hook& h = g_hooks[slot];
    h.rva = rva;
    h.at = const_cast<uint8_t*>(base) + rva;
    if (!readable(reinterpret_cast<uint64_t>(h.at), 24)) return false;
    h.stolen = prologue(h.at);
    if (!h.stolen) {
        util::log("nhook: game+0x%X doesn't start as a native handler does: left alone", rva);
        return false;
    }
    memcpy(h.saved, h.at, 16);
    uint8_t* t = g_tramp + slot * 48;
    memcpy(t, h.at, size_t(h.stolen));
    const uint8_t jmp[] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(t + h.stolen, jmp, 6);
    const uint64_t back = reinterpret_cast<uint64_t>(h.at) + uint64_t(h.stolen);
    memcpy(t + h.stolen + 6, &back, 8);
    FlushInstructionCache(GetCurrentProcess(), t, 48);
    *original = reinterpret_cast<void (*)(void*)>(t);
    uint8_t in[16] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0, 0x90, 0x90, 0x90, 0x90};
    const uint64_t to = reinterpret_cast<uint64_t>(stub);
    memcpy(in + 2, &to, 8);
    if (!patch(h.at, in, size_t(h.stolen))) return false;
    h.on = true;
    util::log("nhook: game+0x%X goes through Kerosene now (%d bytes moved)", rva, h.stolen);
    return true;
}
void detach(uint32_t rva) {
    for (Hook& h : g_hooks)
        if (h.on && h.rva == rva && patch(h.at, h.saved, size_t(h.stolen))) {
            h.on = false;
            util::log("nhook: game+0x%X is the game's own again", rva);
        }
}

// Unloading: the game's bytes back, whatever else happens (no natives).
void shutdown() {
    for (Hook& h : g_hooks)
        if (h.on && patch(h.at, h.saved, size_t(h.stolen))) h.on = false;
}
}  // namespace nhook
#else
namespace nhook {
bool attach(uint32_t, void (*)(void*), void (**)(void*)) { return false; }
void detach(uint32_t) {}
void shutdown() {}
}  // namespace nhook
#endif
