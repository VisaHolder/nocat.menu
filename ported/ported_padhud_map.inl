// No Minimap Lag: leaverets-qol by leaveret, e9ae0ff (MIT), src/responsive_minimap.cpp. The game turns the minimap with a slow spring;
// with a spring of zero its own code goes straight to the place. Only the minimap's one call is turned: north-up maps and
// directions a mission holds stay as they are.
constexpr uint32_t kMapSpringAt = 0xA822FB, kMapSpring = 0x548EE10;
constexpr uint8_t kMapSpringIs[] = {0x48, 0x8D, 0x4E, 0x30, 0xC6, 0x44, 0x24, 0x20, 0x01, 0xE8, 0x07, 0xCB, 0xA0, 0x04, 0xC5, 0xFA, 0x11, 0x86, 0x88, 0x00, 0x00, 0x00};
bool g_mapQuick = false;
std::atomic<bool> g_mapStock{false};  // the lab: ours looks on and changes nothing
std::atomic<int> g_mapInside{0};
std::atomic<uint32_t> g_mapTurns{0};
std::atomic<float> g_mapTarget{0}, g_mapIs{0}, g_mapWas{0};  // where it should point, where it does, the game's own spring
using Spring = float (*)(void*, float, float, float, uint8_t);
float onMapSpring(void* spring, float target, float constant, float damping, uint8_t real) {
    ++g_mapInside;
    const bool ours = !g_mapStock && std::isfinite(constant) && constant > 1e-6f;
    const float v = reinterpret_cast<Spring>(base() + kMapSpring)(spring, target, ours ? 0.f : constant, damping, real);
    g_mapWas = constant;
    g_mapTarget = target;
    g_mapIs = v;
    if (ours) ++g_mapTurns;
    --g_mapInside;
    return v;
}
Call g_mapCall = {0xA82304, kMapSpring, kMapSpringIs, kMapSpringAt, int(sizeof kMapSpringIs), reinterpret_cast<void*>(&onMapSpring), nullptr, false};
bool mapIn() {
    constexpr uint8_t kStart[] = {0x56, 0x53, 0x48, 0x81, 0xEC, 0xB8, 0x00, 0x00, 0x00};
    return codeIs(kMapSpring, kStart, sizeof kStart) && callIn(g_mapCall);
}
