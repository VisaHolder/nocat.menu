// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// __try / __except for g++: a bad read or write inside __try jumps to its __except instead of ending the game.
// The handler is asked last, so the emulation layer's own page handling always comes first; C++ exceptions pass by.
#pragma once
#include <windows.h>
namespace seh {
struct Frame {
    void* jump[5];
    Frame* outer;
    static __thread Frame* top;
    static __thread DWORD code;
    Frame() : outer(top) { top = this; }
    ~Frame() { if (top == this) top = outer; }
    Frame(const Frame&) = delete;
};
bool armed();
inline DWORD lastCode() { return Frame::code; }
}  // namespace seh


#undef GetExceptionCode
// armed() is a real call, so the compiler keeps every variable where __except can find it.
#define NC_TRY if (seh::Frame sehFrame_; __builtin_setjmp(sehFrame_.jump) == 0 && seh::armed())
#define NC_EXCEPT(filter) else if ((void)(filter), true)
#define GetExceptionCode() seh::lastCode()
