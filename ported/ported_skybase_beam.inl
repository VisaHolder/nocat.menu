// The base's drawn lights. The game's scripts, ours among them, run in some four of five frames, and a light one draws is there for one frame: in the fifth the room went dark.
// So the script only says which lights there are. The game's own step that hands each frame's lights over to the picture runs in every frame, and there we add them.
struct Beam { alignas(16) float at[4]; int r, g, b; float range, power; };
constexpr uint32_t kBeamHand = 0x54C1C20, kBeamAdd = 0x3C34BC0;
constexpr uint8_t kBeamHandIs[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x8D, 0x0D, 0x91, 0x8C, 0x2F, 0x03, 0xE8};
constexpr uint8_t kBeamAddIs[] = {0x56, 0x57, 0x48, 0x81, 0xEC, 0x58, 0x04, 0x00, 0x00, 0xC5, 0xF8, 0x29, 0xB4, 0x24, 0x40, 0x04, 0x00, 0x00, 0xC5, 0xF9, 0x6E, 0xCA, 0xC4, 0xE2};
constexpr int kBeamMost = 64;
Beam g_beams[2][kBeamMost];  // [0] is the script's, [1] the one the game's step reads, under the lock
int g_beamCount[2] = {0, 0}, g_beamHook = 0;
SRWLOCK g_beamLock = SRWLOCK_INIT;
std::atomic<uint64_t> g_beamAt{0};
std::atomic<int> g_beamInside{0}, g_beamFrames{0};
void (*g_beamWas)() = nullptr;
bool g_beamPass = false;  // the script is naming them now
constexpr bool g_beamWant = true;
void beamHand() {
    ++g_beamInside;
    g_beamWas();  // first: it puts the finished list away for the picture and begins the next one, ours go into that
    if (GetTickCount64() - g_beamAt < 5000 && TryAcquireSRWLockShared(&g_beamLock)) {
        const auto add = reinterpret_cast<void (*)(const float*, int, int, int, float, float)>(reinterpret_cast<uintptr_t>(getGameBase()) + kBeamAdd);
        NC_TRY { for (int i = 0; i < g_beamCount[1]; ++i) { const Beam& b = g_beams[1][i]; add(b.at, b.r, b.g, b.b, b.range, b.power); } } NC_EXCEPT(1) { g_beamCount[1] = 0; }
        ReleaseSRWLockShared(&g_beamLock);
        ++g_beamFrames;
    }
    --g_beamInside;
}
void beamsOut() {
    if (!g_beamHook) return;
    if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) if (const auto off = reinterpret_cast<BOOL (*)(int)>(reinterpret_cast<void*>(GetProcAddress(m, "hookRemove")))) off(g_beamHook);
    g_beamHook = 0;
    for (int i = 0; i < 50 && g_beamInside > 0; ++i) Sleep(1);
}
bool beamsIn() {  // once; false: this build of the game isn't known, or something else stands there. Then the lamps of the table give the light
    static bool s_tried = false;
    if (g_beamHook || std::exchange(s_tried, true)) return g_beamHook != 0;
    const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
    const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    if (!g || !m || uint32_t(getGameVersion()) != KEROSENE_GAME_BUILD) return false;
    bool same = false;
    NC_TRY { same = !std::memcmp(reinterpret_cast<const void*>(g + kBeamHand), kBeamHandIs, sizeof kBeamHandIs) && !std::memcmp(reinterpret_cast<const void*>(g + kBeamAdd), kBeamAddIs, sizeof kBeamAddIs); } NC_EXCEPT(1) { same = false; }
    const auto hook = reinterpret_cast<int (*)(HMODULE, void*, void*, void**, const void*, int)>(reinterpret_cast<void*>(GetProcAddress(m, "hookInstall")));
    if (same && hook) g_beamHook = hook(g_module, reinterpret_cast<void*>(g + kBeamHand), reinterpret_cast<void*>(&beamHand), reinterpret_cast<void**>(&g_beamWas), kBeamHandIs, int(sizeof kBeamHandIs));
    if (g_beamHook) util::onPluginUnload(&beamsOut);
    util::log("skybase: the lights are added in every frame: %d (the code is as known: %d)", g_beamHook, same);
    return g_beamHook != 0;
}
bool beamsOn() { return g_beamWant && g_beamHook; }
void beam(const Vector3& at, int r, int g, int b, float range, float power) {
    if (!g_beamPass || !beamsOn()) { GRAPHICS::DRAW_LIGHT_WITH_RANGE(at, r, g, b, range, power); return; }
    if (g_beamCount[0] < kBeamMost) g_beams[0][g_beamCount[0]++] = {{at.x, at.y, at.z, 0.f}, r, g, b, range, power};
}
void beamsStart() { g_beamPass = true, g_beamCount[0] = 0; }
void beamsDone() {
    g_beamPass = false;
    AcquireSRWLockExclusive(&g_beamLock);
    std::copy_n(g_beams[0], g_beamCount[0], g_beams[1]), g_beamCount[1] = g_beamCount[0];
    ReleaseSRWLockExclusive(&g_beamLock);
    g_beamAt = GetTickCount64();
}
void beamsNone() { if (g_beamAt) beamsStart(), beamsDone(), g_beamAt = 0; }
