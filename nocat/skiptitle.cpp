// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Settings > Faster Start: straight into your save. The account screen goes on by itself, the camera flight before you may move
// is left out, and so are the two pauses behind the loading picture.
// Copied and changed from Faster Startup by Zlizz3R, https://github.com/Zlizz3R/faster-startup, 8607726 (MIT; the licence is in
// licenses/ported/screen.txt). Not taken: its loader files, its shader and NVIDIA parts, and the key press it sends through Windows:
// the "controller disconnected" question behind that gets its answer in the game instead.
// The hooks have to be in before the account screen is over, so they go in from a thread of ours that starts with the plugin
// (in the logs we have the plugin loads about 3 s into the game and its scripts run about 27 s later). In a game that's already
// running (Reload Plugins) nothing is hooked. Every step is written to the log with its time.
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "main.h"
#include "seh.h"
#include "core.h"
#include "version.h"

extern HMODULE g_module;
namespace nocat {
namespace {
constexpr uint32_t kUpdate = 0x27ED280;   // the account screen, called every frame while it is shown
constexpr uint32_t kPlayer = 0x27ED730;   // the signed-in player of the main controller, or 0
constexpr uint32_t kReady = 0x41E8C0;     // has the player's device said a word? (devices, which)
constexpr uint32_t kLost = 0x2642FEA;     // where "controller disconnected" asks that, until the answer is yes
constexpr uint32_t kScenes = 0x3C19150;   // MISC::_GET_ALL_RESPAWN_ANIM_SCENES_FOR_TYPE
constexpr uint32_t kCreate = 0x4BF3120;   // ANIMSCENE::CREATE_ANIM_SCENE
constexpr uint32_t kLoadingFn = 0x4F862D0, kLoading = 0x7453ED0;  // is the loading picture up?
constexpr uint32_t kManager = 0xA9ECAC8;  // all scenes: a table of { id, scene }
constexpr uint32_t kCurrent = 0x8002EDC;  // the id of the cutscene that is playing
constexpr uint32_t kLoadScene = 0x9DD7D40;  // the surroundings being loaded: +0xD busy
constexpr uint32_t kClock = 0xA943768;    // the clock the game's scripts wait by, in ms: now, ?, one frame ago
constexpr uint32_t kYou = 0xAB56E38;      // the player's character, 0 before the world is there
constexpr uint32_t kGoOn = 0x3CCAF19B;    // what the button sets on the account screen
constexpr int kSignal = 0x18, kShown = 0x48, kPicker = 0x80;             // that screen's own fields
constexpr int kDevice = 0x50, kDevices = 5, kWord = 0x18, kWhich = 0x190;  // a device: { asked at, ..., last word at }
constexpr int kSceneName = 0x5C, kSceneLength = 0x480;
constexpr uint8_t kUpdateIs[] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x80, 0xB9, 0x80, 0x00, 0x00, 0x00, 0x01};
constexpr uint8_t kPlayerIs[] = {0x48, 0x83, 0xEC, 0x28, 0xE8};
constexpr uint8_t kReadyIs[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE};
constexpr uint8_t kLostIs[] = {0x89, 0xC1, 0xB0, 0x02, 0x84, 0xC9, 0x75};
constexpr uint8_t kScenesIs[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE};
constexpr uint8_t kCreateIs[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE};
constexpr uint8_t kLoadingIs[] = {0x83, 0x3D, 0xF9, 0xDB, 0x4C, 0x02, 0x00, 0x0F, 0x95, 0xC0, 0xC3};  // cmp [kLoading], 0; setne al; ret
constexpr wchar_t kDone[] = L"NOCAT_GAME_STARTED";  // set for this run of the game once the world was there

struct Call { uint64_t* args; uint64_t* result; int32_t count, spare; };  // a command of the game's scripts
using Update = void (*)(void*);
using Player = uint64_t (*)();
using Ready = bool (*)(uint8_t*, int32_t);
using Command = void (*)(Call*);
Update g_update = nullptr;
Player g_player = nullptr;
Ready g_ready = nullptr;
Command g_scenes = nullptr, g_create = nullptr;
struct Hook { const char* what; uint32_t rva; const uint8_t* is; int n; void* ours; void** was; int id; };

uintptr_t g_base = 0;
bool g_on = false;                        // the row, as it was when the game started
std::atomic<int> g_state{0};              // 0 not ready, 1 the hooks are in, 2 only the times are written, -1 nothing to do
std::atomic<bool> g_passed{false};        // the account screen
std::atomic<bool> g_playing{false};       // the world is there
std::atomic<int> g_inside{0};             // game threads in the functions below
struct Inside { Inside() { ++g_inside; } ~Inside() { --g_inside; } };
double g_tPlugin = 0, g_tHooks = 0, g_tScreen = 0, g_tPassed = 0, g_tScript = 0, g_tFlight = 0, g_tWorld = 0;  // s into the game

double since() {  // seconds since the game's program started
    FILETIME made, a, b, c, now;
    if (!GetProcessTimes(GetCurrentProcess(), &made, &a, &b, &c)) return 0;
    GetSystemTimeAsFileTime(&now);
    const auto n = [](const FILETIME& f) { return int64_t(uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime); };
    return double(n(now) - n(made)) / 1e7;
}
void step(double* t, const char* what) {
    *t = since();
    util::log("faster start: %6.2f s: %s", *t, what);
}
bool peek(uint32_t rva, void* out, size_t n) {
    NC_TRY { memcpy(out, reinterpret_cast<const void*>(g_base + rva), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
template <class T> T at(uint32_t rva) { T v{}; return peek(rva, &v, sizeof v) ? v : T{}; }
bool is(uint32_t rva, const uint8_t* want, int n) {
    uint8_t b[16] = {};
    return n <= int(sizeof b) && peek(rva, b, size_t(n)) && memcmp(b, want, size_t(n)) == 0;
}
bool loading() { return at<uint32_t>(kLoading) != 0; }

// ---- the account screen: once the player is signed in it gets the signal the button would give ----
bool passScreen(uint8_t* screen) {
    NC_TRY {
        uint32_t signal = 0;
        memcpy(&signal, screen + kSignal, sizeof signal);
        if (!(screen[kShown] & 1) || signal != 0 || (screen[kPicker] & 1)) return false;  // not there yet, busy, or you are choosing an account
        if (g_player() == 0) return false;
        memcpy(screen + kSignal, &kGoOn, sizeof kGoOn);
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}
void onUpdate(void* self) {
    const Inside in;
    g_update(self);
    if (g_passed || !self) return;
    if (!g_tScreen) step(&g_tScreen, "the account screen is up");
    if (!passScreen(static_cast<uint8_t*>(self))) return;
    g_passed = true;  // only once: whoever comes back here later wants to choose
    step(&g_tPassed, "the account screen is passed");
}
// Before that the game idles for almost two seconds until some device has said a word: it's told so at once.
bool aWord(uint8_t* devices, int32_t who) {
    NC_TRY {
        const int32_t* which = nullptr;
        memcpy(&which, devices + kWhich, sizeof which);
        if (!which || *which < 0 || *which >= kDevices) return false;
        memcpy(devices + *which * kDevice + kWord, devices + who * kDevice, 4);  // "just now"
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}
bool onReady(uint8_t* devices, int32_t who) {
    const uintptr_t from = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    const Inside in;
    if (g_ready(devices, who)) return true;
    if (g_passed) return !g_playing && from == g_base + kLost;  // nobody has touched anything yet: no "controller disconnected" before the world is there
    if (!devices || who < 0 || who >= kDevices || !aWord(devices, who)) return false;
    return g_ready(devices, who);
}

// ---- the camera flight: its scene is told that it lasts no time at all. Only while a save is loading ----
bool g_opening = false;    // the script is choosing how you come back into the world
uint32_t g_names[8] = {};  // the scenes it made for that
int g_count = 0;
bool g_hurry = false;      // the flight is left out, the loading picture still up
int g_steps = 0;           // how often the clock was put forward
bool g_busy = false;       // the surroundings are being loaded
int g_quietFrames = 0;
uint32_t g_clockWas = 0;

void onScenes(Call* c) {  // "which opening scenes are there for this place?"
    const Inside in;
    if (!g_opening && loading()) { g_opening = true; g_count = 0; }
    g_scenes(c);
}
uint32_t firstArg(const Call* c) {
    NC_TRY { return c && c->args && c->count >= 1 ? uint32_t(c->args[0]) : 0; } NC_EXCEPT(0) { return 0; }
    return 0;
}
void onCreate(Call* c) {
    const Inside in;
    if (g_opening && g_count < 8 && loading()) if (const uint32_t name = firstArg(c)) g_names[g_count++] = name;
    g_create(c);
}
uint8_t* sceneOf(uint32_t id) {  // inside a guard
    const uint64_t m = *reinterpret_cast<const uint64_t*>(g_base + kManager);
    if (!m) return nullptr;
    const uint32_t groups = *reinterpret_cast<const uint32_t*>(m + 8);
    const uint8_t* g = *reinterpret_cast<const uint8_t* const*>(m + 16);
    for (uint32_t i = 0; g && i < groups && i < 4096; ++i, g += 0x110)
        for (int k = 0; k < 16; ++k)
            if (g[k] < 0x80 && *reinterpret_cast<const uint32_t*>(g + 16 + k * 16) == id) return *reinterpret_cast<uint8_t* const*>(g + 24 + k * 16);
    return nullptr;
}
bool shorten() {  // true once it is done
    NC_TRY {
        const uint32_t id = *reinterpret_cast<const uint32_t*>(g_base + kCurrent);
        uint8_t* const s = id ? sceneOf(id) : nullptr;
        if (!s) return false;
        uint32_t name = 0;
        float length = 0;
        memcpy(&name, s + kSceneName, 4);
        memcpy(&length, s + kSceneLength, 4);
        bool ours = false;
        for (int i = 0; i < g_count; ++i) ours = ours || g_names[i] == name;
        if (!ours || !(length > 0.5f && length < 60.f)) return false;
        const float none = 0.001f;
        memcpy(s + kSceneLength, &none, 4);
        return true;
    } NC_EXCEPT(0) { g_opening = false; return false; }
    return false;
}
// The two pauses: once the surroundings are there the game still waits two seconds, first for the flight that is left out and
// then again for you. Both only look at one of the game's clocks, so it is put forward.
bool forward() {
    NC_TRY {
        uint32_t* const clock = reinterpret_cast<uint32_t*>(g_base + kClock);
        const uint32_t now = clock[0], last = clock[2];
        const bool ticks = now > 1000 && now - last < 5000 && g_clockWas && now - g_clockWas < 5000;  // it runs, and by frames
        if (!ticks) return false;
        clock[0] = now + 2100;
        clock[2] = last + 2100;
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}
void hurry() {
    if (at<uint8_t>(kLoadScene + 0xD) & 1) { g_busy = true; g_quietFrames = 0; return; }
    if (!g_busy || ++g_quietFrames < 4) return;  // the game starts its pause a frame or two after the surroundings are there
    g_busy = false;
    double t = 0;
    if (forward()) step(&t, g_steps++ ? "the second pause is left out" : "the first pause is left out");
    else util::log("faster start: a pause stays, the game's clock isn't what's expected");
}

Hook g_hooks[] = {
    {"the account screen", kUpdate, kUpdateIs, sizeof kUpdateIs, reinterpret_cast<void*>(&onUpdate), reinterpret_cast<void**>(&g_update), 0},
    {"the first word of a device", kReady, kReadyIs, sizeof kReadyIs, reinterpret_cast<void*>(&onReady), reinterpret_cast<void**>(&g_ready), 0},
    {"the opening scenes", kScenes, kScenesIs, sizeof kScenesIs, reinterpret_cast<void*>(&onScenes), reinterpret_cast<void**>(&g_scenes), 0},
    {"a new scene", kCreate, kCreateIs, sizeof kCreateIs, reinterpret_cast<void*>(&onCreate), reinterpret_cast<void**>(&g_create), 0},
};
template <class T> T hookFn(const char* name) {
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    return m ? reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}
std::string bytes(uint32_t rva) {
    uint8_t b[8] = {};
    if (!peek(rva, b, sizeof b)) return "?";
    char s[32];
    snprintf(s, sizeof s, "%02X %02X %02X %02X %02X %02X %02X %02X", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
    return s;
}
bool putIn(int from, int to) {
    static const auto hook = hookFn<int (*)(HMODULE, void*, void*, void**, const void*, int)>("hookInstall");
    bool all = hook != nullptr;
    for (int i = from; i < to && all; ++i) {
        Hook& h = g_hooks[i];
        const std::string was = bytes(h.rva);
        h.id = hook(g_module, reinterpret_cast<void*>(g_base + h.rva), h.ours, h.was, h.is, h.n);
        util::log("faster start: %s at 0x%X: %s > %s%s", h.what, h.rva, was.c_str(), bytes(h.rva).c_str(), h.id ? "" : ", not hooked");
        all = h.id != 0;
    }
    return all;
}
void takeOut(int from, int to) {
    static const auto unhook = hookFn<BOOL (*)(int)>("hookRemove");
    for (int i = from; i < to; ++i) {
        Hook& h = g_hooks[i];
        if (!h.id || !unhook) continue;
        unhook(h.id);
        h.id = 0;
        util::log("faster start: %s at 0x%X is the game's own again: %s", h.what, h.rva, bytes(h.rva).c_str());
    }
}
int prepare() {
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    const uint32_t pe = g_base ? at<uint32_t>(0x3C) : 0;
    if (!pe || pe > 0x1000 || at<uint32_t>(pe + 8) != KEROSENE_GAME_BUILD || at<uint32_t>(pe + 0x50) < 0xB06D000) return util::log("faster start: off, another version of the game"), -1;
    if (!is(kLoadingFn, kLoadingIs, sizeof kLoadingIs)) return util::log("faster start: off, the loading picture isn't where it's expected"), -1;
    if (GetEnvironmentVariableW(kDone, nullptr, 0) || at<uint64_t>(kYou)) return g_on ? util::log("faster start: too late, the game is already running: nothing is changed until the next start") : void(), -1;
    if (!g_on) return 2;
    bool any = false;
    if (is(kPlayer, kPlayerIs, sizeof kPlayerIs) && is(kLost, kLostIs, sizeof kLostIs)) {
        g_player = reinterpret_cast<Player>(g_base + kPlayer);
        if (putIn(0, 2)) any = true;
        else takeOut(0, 2);
    }
    if (!any) util::log("faster start: the account screen stays");
    if (putIn(2, 4)) any = true;
    else { takeOut(2, 4); util::log("faster start: the camera flight and the pauses stay"); }
    if (!any) return -1;
    step(&g_tHooks, "the hooks are in");
    return 1;
}
std::atomic<bool> g_threadOver{true};
DWORD WINAPI starter(void*) {
    g_state = prepare();
    g_threadOver = true;
    return 0;
}

void frame() {
    static double ran = 0;
    if (!g_tScript) step(&g_tScript, loading() ? "scripts run, the loading picture is still up" : "scripts run, the loading picture is gone already");
    ran = since() - g_tScript;
    if (!g_playing && ran > 1 && !loading() && at<uint64_t>(kYou)) {  // (the account screen has no loading picture either)
        g_playing = true;
        SetEnvironmentVariableW(kDone, L"1");
        step(&g_tWorld, "the world is there");
        if (g_state == 1) {
            util::log("faster start: plugin %.2f, hooks %.2f, account screen %.2f, passed %.2f, scripts %.2f, flight left out %.2f, %d pauses left out, world %.2f s (0: it never came to that)",
                      g_tPlugin, g_tHooks, g_tScreen, g_tPassed, g_tScript, g_tFlight, g_steps, g_tWorld);
            takeOut(0, 2);  // done with the account screen
        }
    }
    if (g_state != 1) return;
    if (g_opening || g_hurry) {
        if (!loading()) g_opening = g_hurry = false;
        else {
            if (g_opening && shorten()) {
                g_opening = false;
                g_hurry = true;
                g_steps = 0;
                g_busy = false;
                step(&g_tFlight, "the camera flight is left out");
            }
            if (g_hurry && g_steps < 2) hurry();
        }
    }
    g_clockWas = at<uint32_t>(kClock);
}
void script() {
    for (;;) {
        WAIT(0);
        if (g_state > 0 && !(g_state == 2 && g_playing)) frame();
    }
}
void letGo() {  // before a reload: the game's own bytes, and nobody left in here
    g_state = -1;
    g_passed = g_playing = true;
    g_opening = g_hurry = false;
    for (int i = 0; i < 100 && !g_threadOver; ++i) Sleep(1);
    takeOut(0, 4);
    for (int i = 0; i < 50 && g_inside > 0; ++i) Sleep(1);
}
}  // namespace

void skipTitle() {  // from DllMain: plain Windows calls only
    const std::wstring ini = util::dataDir() + L"settings.ini";
    if (FILE* f = _wfopen(ini.c_str(), L"rb")) {
        char line[512];
        while (fgets(line, sizeof line, f)) if (strncmp(line, "skip_title=", 11) == 0) g_on = atoi(line + 11) != 0;
        fclose(f);
    }
    if (!g_on) return;
    step(&g_tPlugin, g_on ? "the plugin loads, Faster Start is on" : "the plugin loads, Faster Start is off");
    if (const auto add = hookFn<void (*)(HMODULE, void (*)())>("unloadHandlerRegister")) add(g_module, &letGo);
    g_threadOver = false;
    if (const HANDLE t = CreateThread(nullptr, 0, &starter, nullptr, 0, nullptr)) CloseHandle(t);  // runs once DllMain is over
    else g_threadOver = true;
    scriptRegister(g_module, &script);
}

}  // namespace nocat
