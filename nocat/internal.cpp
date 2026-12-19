// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Draw in Game Frame. ViceHook 0.14.2 and later can draw the whole overlay (every plugin's rectangles, text, pictures
// and masks) into the game's own frame instead of in its see-through window: [overlay] in_frame=1 in ViceHook.ini. It
// goes back to the window by itself when no frame is seen for 2 s or the frame can't be drawn on. So nothing is drawn
// here: this only keeps that line, and tells which of the two is in use. ViceHook reads it once, at the game's start.
// The line is the only copy of the setting (none in nocat's settings.ini), so one set by hand isn't overwritten.
#include "internal.h"

#include <windows.h>

#include "main.h"

namespace internal {
namespace {

HMODULE hook() { return GetModuleHandleW(L"ViceHook.dll"); }

std::wstring iniPath() {  // beside ViceHook.dll; empty if that can't be told
    HMODULE m = hook();
    std::wstring p(32768, L'\0');
    const DWORD n = m ? GetModuleFileNameW(m, &p[0], DWORD(p.size())) : 0;
    if (!n || n >= p.size()) return {};
    p.resize(n);
    const size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : p.substr(0, slash + 1) + L"ViceHook.ini";
}

bool read() {
    const std::wstring ini = iniPath();
    return !ini.empty() && GetPrivateProfileIntW(L"overlay", L"in_frame", 0, ini.c_str()) != 0;
}

const bool g_atStart = read();  // this DLL loads after ViceHook read the line: what this session runs with

}  // namespace

bool supported() { return getHookVersion() >= 0x000E02; }  // 0.14.0 and 0.14.1 have the line, but it doesn't work there

bool on() { return read(); }

bool set(bool want) {
    const std::wstring ini = iniPath();
    if (ini.empty()) return false;
    if (read() != want && !WritePrivateProfileStringW(L"overlay", L"in_frame", want ? L"1" : L"0", ini.c_str())) return false;
    return read() == want;
}

int overlayWindow() {
    int seen = -1;
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"ViceHookOverlay", nullptr)) != nullptr;) {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId()) continue;
        if (IsWindowVisible(h)) return 1;
        seen = 0;
    }
    return seen;
}

std::string status() {
    if (!supported()) return "Needs ViceHook 0.14.2 or later";
    const bool want = read();
    if (want != g_atStart) return want ? "On from the next game start" : "Off from the next game start";
    if (!want) return "Off: drawn in a window over the game";
    using Seen = BOOL (*)();
    const auto seen = reinterpret_cast<Seen>(reinterpret_cast<void*>(GetProcAddress(hook(), "presentSeen")));
    if (overlayWindow() == 1) return "On, but the window is in use (ViceHook.log says why)";
    return seen && seen() ? "On: drawn in the game's frame" : "On: waiting for the game's frames";
}

}  // namespace internal
