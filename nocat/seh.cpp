// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
#include "seh.h"
namespace seh {
__thread Frame* Frame::top = nullptr;
__thread DWORD Frame::code = 0;
__attribute__((noinline, noipa)) bool armed() { asm volatile("" ::: "memory"); return true; }
namespace {
__attribute__((noinline, noreturn)) void land(Frame* f) { __builtin_longjmp(f->jump, 1); }
LONG CALLBACK handler(EXCEPTION_POINTERS* e) {
    const DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c != EXCEPTION_ACCESS_VIOLATION && c != EXCEPTION_ILLEGAL_INSTRUCTION && c != EXCEPTION_INT_DIVIDE_BY_ZERO && c != EXCEPTION_IN_PAGE_ERROR &&
        c != EXCEPTION_PRIV_INSTRUCTION && c != EXCEPTION_DATATYPE_MISALIGNMENT && c != EXCEPTION_ARRAY_BOUNDS_EXCEEDED)
        return EXCEPTION_CONTINUE_SEARCH;
    Frame* f = Frame::top;
    if (!f) return EXCEPTION_CONTINUE_SEARCH;
    Frame::top = f->outer;  // a fault inside __except goes to the next one out
    Frame::code = c;
    CONTEXT* x = e->ContextRecord;
    x->Rsp = ((x->Rsp - 256) & ~DWORD64(15)) - 8;  // as after a call
    x->Rcx = DWORD64(f);
    x->Rip = DWORD64(&land);
    return EXCEPTION_CONTINUE_EXECUTION;
}
struct Install { void* h = AddVectoredExceptionHandler(0, handler); ~Install() { if (h) RemoveVectoredExceptionHandler(h); } } g_install;
}  // namespace
}  // namespace seh
