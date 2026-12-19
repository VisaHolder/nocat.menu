// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// A look at the game's registers in the middle of one of its routines (Drivetrain & Sound's wheel, dashboard and exhaust
// readings). Kerosene uses SafetyHook for this; this is our own small one, so nothing has to be downloaded to build.
// prepare() only builds a hook. install() writes every prepared jump in one go, with the game's other threads held for a
// moment; restore() puts the game's bytes back the same way. Both on the script thread. Closing a hook takes effect at once.
#pragma once
#include <windows.h>
#include <cstdint>
namespace nocat::mid {
struct Vec { float f32[8]; };
struct Context {  // what the handler gets, and may change: the registers as they were (rsp: to look at only)
    Vec xmm0, xmm1, xmm2, xmm3, xmm4, xmm5, xmm6, xmm7, xmm8, xmm9, xmm10, xmm11, xmm12, xmm13, xmm14, xmm15;
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rdi, rsi, rbp, rbx, rdx, rcx, rax, rflags;
};
using Handler = void (*)(Context&);
struct Site;
class Hook {
    Site* s = nullptr;
public:
    Hook() = default;
    explicit Hook(Site* site) : s(site) {}
    Hook(Hook&& o) noexcept : s(o.s) { o.s = nullptr; }
    Hook& operator=(Hook&& o) noexcept { if (this != &o) { reset(); s = o.s; o.s = nullptr; } return *this; }
    Hook(const Hook&) = delete;
    ~Hook() { reset(); }
    explicit operator bool() const { return s != nullptr; }
    void reset();  // the handler is never called again once this returns; the jump stays, harmless, until restore()
};
Hook prepare(uintptr_t at, Handler handler);  // an empty Hook: the code there is of a kind this doesn't take
bool waiting();                               // prepared, not installed yet
int install();                                // the threads held, 0 nothing to do, below 0 it didn't work (-2: try again)
int restore();                                // the same, for the hooks that were reset
}  // namespace nocat::mid
