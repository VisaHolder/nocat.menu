// Full Map Zoom and Open Map Flat. leaverets-qol by leaveret, 682802b (MIT), src/map_zoom.cpp and map_zoom.h, changed: ViceHook's
// hooks instead of its own, all three or none, and what the map had before comes back.
constexpr uint32_t kMapView = 0x22C74E0, kMapZoom = 0x22C7270, kMapTilt = 0x22C6EA0;  // each picture; a new zoom; 2D to 3D and back
constexpr uint32_t kMapFar = 0xACA625, kMapManager = 0x74FC260, kMapOpen = 0x22C9148;
constexpr uint8_t kMapViewIs[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x70, 0xC5, 0x78, 0x29, 0x44, 0x24, 0x60, 0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x50};
constexpr uint8_t kMapZoomIs[] = {0x56, 0x53, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x30, 0x44, 0x89, 0xC3};
constexpr uint8_t kMapTiltIs[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68};
constexpr uint8_t kMapFarIs[] = {0xC6, 0x44, 0x24, 0x28, 0x00, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x60, 0xEA, 0x46, 0xC5, 0xF8, 0x77};
constexpr uint8_t kMapOpenIs[] = {0x8A, 0x87, 0x84, 0x04, 0x00, 0x00, 0x88, 0x86, 0x6D, 0x04, 0x00, 0x00};
constexpr int kFarAt = 9, kFlatAt = 0x484;             // the number in kMapFar's code; the manager's "opens in 2D"
constexpr float kFarStock = 30000.f, kFarOurs = 500000.f;  // how far the map's camera sees, m
constexpr int kCamView = 0x1C0, kCamMax = 0x3A0, kCamMin = 0x3A4, kCamZone = 0x3C8, kCamInside = 0x3CC, kCamMaxInside = 0x3D0, kCam2D = 0x46D;
constexpr float kMin = 0.015f, kMax = 25.f, kMaxInside = 13.f;  // the game's own: 0.04, 1.2 and 6.5

constexpr bool kMapZoomWorks = false;  // ViceHook refuses the hook on kMapView: no row until that is solved
bool g_zoomOn = false, g_flatOn = false;
bool g_zoomIn = false;                  // the hooks are in
std::atomic<bool> g_zoomLive{false};
using MapView = void (*)(uintptr_t);
using MapZoom = void (*)(uintptr_t, float, uint8_t, uint8_t, uint8_t);
using MapTilt = void (*)(uintptr_t, uint8_t, void*, float*, float*, float*, uint32_t*);
MapView g_mapView = nullptr;
MapZoom g_mapZoom = nullptr;
MapTilt g_mapTilt = nullptr;
// The map's camera and the limits it came with. Only its own thread writes these while the hooks are in.
struct Limits { float min, max, inside, zone; };
uintptr_t g_mapCam = 0;
Limits g_mapStock{};
bool g_mapChanged = false;
__thread bool t_inZoom = false;

bool zoomFine(float v) { return std::isfinite(v) && v > 0.0001f && v < 100000.f; }
float& camF(uintptr_t cam, int at) { return *reinterpret_cast<float*>(cam + at); }
bool camOk(uintptr_t cam) { return cam >= 0x10000 && !(cam & 7); }
void mapLearn(uintptr_t cam) {  // inside a guard
    if (cam == g_mapCam || *reinterpret_cast<const uintptr_t*>(cam + kCamView) < 0x10000) return;
    const Limits l{camF(cam, kCamMin), camF(cam, kCamMax), camF(cam, kCamMaxInside), camF(cam, kCamZone)};
    if (!zoomFine(l.min) || !zoomFine(l.max)) return;
    g_mapStock = {l.min, l.max, zoomFine(l.inside) ? l.inside : l.max, zoomFine(l.zone) ? l.zone : l.max};
    g_mapCam = cam;
    g_mapChanged = false;
}
void mapWrite(uintptr_t cam, const Limits& l) { camF(cam, kCamMin) = l.min; camF(cam, kCamMax) = l.max; camF(cam, kCamMaxInside) = l.inside; camF(cam, kCamZone) = l.zone; }
Limits mapOurs() { return {kMin, kMax, kMaxInside, std::max(g_mapStock.zone, kMax)}; }
void mapSet(uintptr_t cam) {  // inside a guard: our limits, or the game's again
    if (cam != g_mapCam) return;
    if (g_zoomLive) { mapWrite(cam, mapOurs()); g_mapChanged = true; }
    else if (g_mapChanged) { mapWrite(cam, g_mapStock); g_mapChanged = false; }
}
void mapHold(uintptr_t cam, bool learn) {
    if (!camOk(cam)) return;
    NC_TRY { if (learn) mapLearn(cam); if (!learn || !t_inZoom) mapSet(cam); } NC_EXCEPT(0) {}
}
bool mapLend(uintptr_t cam, bool zone) {  // the game's own limits for a moment, so the 3D tilt stays as it is
    if (!camOk(cam)) return false;
    NC_TRY {
        mapLearn(cam);
        if (cam != g_mapCam || !g_zoomLive) return false;
        camF(cam, kCamMin) = g_mapStock.min;
        camF(cam, kCamMax) = g_mapStock.max;
        if (zone) camF(cam, kCamZone) = g_mapStock.zone;
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}
void onMapView(uintptr_t cam) {
    const Inside in;
    mapHold(cam, true);
    g_mapView(cam);
}
void onMapZoom(uintptr_t cam, float zoom, uint8_t tilt, uint8_t clampByPlace, uint8_t keep) {
    const Inside in;
    const bool lent = mapLend(cam, false), before = t_inZoom;
    t_inZoom = true;
    g_mapZoom(cam, zoom, tilt, lent ? 0 : clampByPlace, keep);
    t_inZoom = before;
    if (lent) mapHold(cam, false);
}
bool turnsTo3D(uintptr_t cam, uint8_t mode) { return mode == 1 && g_zoomLive && camOk(cam) && !get<uint8_t>(cam + kCam2D) && !get<uint8_t>(cam + kCamInside); }
void onMapTilt(uintptr_t cam, uint8_t mode, void* place, float* zoom, float* heading, float* pitch, uint32_t* interior) {
    const Inside in;
    g_mapTilt(cam, mode, place, zoom, heading, pitch, interior);  // with our limits: the zoom isn't cut to the game's
    if (!zoom || !pitch || !turnsTo3D(cam, mode) || !mapLend(cam, true)) return;
    const float kept = *zoom;  // and with the game's: the tilt is worked out as always
    g_mapTilt(cam, mode, place, zoom, heading, pitch, interior);
    mapHold(cam, false);
    *zoom = kept;
}
Front g_mapFront[] = {
    {kMapView, kMapViewIs, sizeof kMapViewIs, reinterpret_cast<void*>(&onMapView), reinterpret_cast<void**>(&g_mapView), 0},
    {kMapZoom, kMapZoomIs, sizeof kMapZoomIs, reinterpret_cast<void*>(&onMapZoom), reinterpret_cast<void**>(&g_mapZoom), 0},
    {kMapTilt, kMapTiltIs, sizeof kMapTiltIs, reinterpret_cast<void*>(&onMapTilt), reinterpret_cast<void**>(&g_mapTilt), 0},
};
bool farWrite(float from, float to) {
    const uintptr_t at = base() + kMapFar + kFarAt;
    DWORD old = 0;
    if (get<float>(at) != from || !VirtualProtect(reinterpret_cast<void*>(at), 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    const bool ok = put(at, to);
    VirtualProtect(reinterpret_cast<void*>(at), 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 4);
    return ok;
}
bool zoomPut() {
    if (!codeIs(kMapFar, kMapFarIs, sizeof kMapFarIs)) return util::log("screen: the map's view distance isn't where it's expected"), false;
    g_mapCam = 0;
    if (!putIn(g_mapFront, int(std::size(g_mapFront)))) return false;
    if (!farWrite(kFarStock, kFarOurs)) return takeOut(g_mapFront, int(std::size(g_mapFront))), false;
    g_zoomLive = g_zoomIn = true;
    return true;
}
void zoomOff() {
    if (!g_zoomIn) return;
    g_zoomLive = false;
    farWrite(kFarOurs, kFarStock);
    takeOut(g_mapFront, int(std::size(g_mapFront)));
    NC_TRY {  // a map camera that still has our limits
        if (g_mapChanged && camOk(g_mapCam) && camF(g_mapCam, kCamMin) == kMin && camF(g_mapCam, kCamMax) == kMax && camF(g_mapCam, kCamMaxInside) == kMaxInside) mapWrite(g_mapCam, g_mapStock);
    } NC_EXCEPT(0) {}
    g_mapChanged = false;
    g_mapCam = 0;
    g_zoomIn = false;
}

// ---- Open Map Flat: the game remembers how the map was last looked at and opens it that way ----
bool g_flatMine = false;
uint8_t g_flatWas = 0;
double g_flatNext = 0;
uintptr_t flatPlace() {
    const uintptr_t m = base() ? get<uintptr_t>(base() + kMapManager) : 0;
    return m > 0x10000 && !(m & 7) ? m + kFlatAt : 0;
}
void flatOff() {
    if (!g_flatMine) return;
    g_flatMine = false;
    if (const uintptr_t p = flatPlace(); p && get<uint8_t>(p) == 1) put<uint8_t>(p, g_flatWas);
}
void flatTick(double now) {
    if (!g_flatOn) return flatOff();
    if (now < g_flatNext) return;
    g_flatNext = now + 0.2;
    static const bool ready = codeIs(kMapOpen, kMapOpenIs, sizeof kMapOpenIs);
    if (!ready) return sorry(&g_flatOn, "Open Map Flat");
    uint8_t v = 0;
    const uintptr_t p = flatPlace();
    if (!p || !peek(p, &v, 1) || v > 1) return;  // no map yet
    if (!g_flatMine) { g_flatWas = v; g_flatMine = true; }
    if (!v) put<uint8_t>(p, 1);
}
