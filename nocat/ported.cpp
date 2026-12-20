// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Features taken over from other open menus (all MIT, see licenses/Others-MIT.txt): turn signals that follow the GPS (AutoIndicators by LoronsoDev),
// radio volume (RadioVolume by LoronsoDev), the siren switch and the blocks to walk on water (ViceHook's menu by Ethan Aldrich), no witnesses (VISE by
// letilav0) and the skeletons through walls (Riptide by Dev-gu).
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
namespace nocat { bool loaded(const engine::Handle& h); bool bone(const engine::Handle& h, int tag, const engine::Vec3& origin, engine::Vec3* out); }
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::ported {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
bool poke(uintptr_t to, int v) {
    NC_TRY { *reinterpret_cast<volatile int*>(to) = v; return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
}

// ---- turn signals that follow the GPS ----
// The game marks every real junction of the route, and what kind of road each piece is: only those can signal, so a plain bend never does. The side comes
// from the route's own shape after the junction, gentler for motorway exits and forks. Read from the game's GPS slot, checked against its natives.
bool g_signals = false;
constexpr uint64_t kHasRoute = 0xA62271C0366ECBA9ull, kRouteCount = 0x5A9D873E78161EBAull, kRoutePoint = 0xD60E129B40A3CD50ull;
constexpr uintptr_t kGps = 0x7BC7E88, kSlots = 0x30, kSlotSize = 0x2FB90, kPoints = 0x90, kType = 0xF0A8, kFlags = 0x172B4;
constexpr int kCap = 2561, kLeft = 1, kRight = 0, kStraight = 2, kNone = -1, kMotorway = 1, kRamp = 2;
struct P { float x, y; };
struct Route { int n = 0; P pts[kCap]; int8_t type[kCap]; uint8_t flags[kCap]; };
bool norm(float& x, float& y) { const float l = std::sqrt(x * x + y * y); if (l < 1e-4f) return false; x /= l; y /= l; return true; }
float signedDeg(float ax, float ay, float bx, float by) { return float(std::atan2(ax * by - ay * bx, ax * bx + ay * by) * 180.0 / 3.14159265358979); }  // + left
bool hasRoute(int slot, int* count) {
    if (!yes(vh::invoke<BOOL>(kHasRoute, slot))) return false;
    *count = vh::invoke<int>(kRouteCount, slot);
    return *count >= 2;
}
int findSlot(int* count) {
    static int s_slot = -1;
    uint64_t mgr = 0;
    uint8_t mask = 0;
    if (!peek(base() + kGps, &mgr, 8) || mgr < 0x10000 || !peek(uintptr_t(mgr) + 0xC, &mask, 1)) return -1;  // only slots in use may be asked about
    if (s_slot >= 0 && (mask & (1 << s_slot)) && hasRoute(s_slot, count)) return s_slot;
    s_slot = -1;
    for (int s = 0; s < 8; ++s) if ((mask & (1 << s)) && hasRoute(s, count)) return s_slot = s;
    return -1;
}
bool readRoute(int slot, int count, Route& r) {
    alignas(16) static float raw[kCap * 4];
    uint64_t mgr = 0, arr = 0;
    int32_t have = 0;
    if (count > kCap || !peek(base() + kGps, &mgr, 8) || !peek(uintptr_t(mgr) + kSlots, &arr, 8) || arr < 0x10000) return false;
    const uintptr_t sd = uintptr_t(arr) + uintptr_t(slot) * kSlotSize + 0x10;
    if (!peek(sd, &have, 4) || have != count || !peek(sd + kPoints, raw, size_t(count) * 16) || !peek(sd + kType, r.type, size_t(count)) || !peek(sd + kFlags, r.flags, size_t(count))) return false;
    alignas(16) float out[4] = {};
    alignas(16) int32_t idx[4] = {};
    if (!yes(vh::invoke<BOOL>(kRoutePoint, slot, idx, out)) || std::fabs(out[0] - raw[0]) > 0.05f || std::fabs(out[1] - raw[1]) > 0.05f) return false;
    for (int i = 0; i < count; ++i) {
        r.pts[i] = {raw[i * 4], raw[i * 4 + 1]};
        if (!std::isfinite(r.pts[i].x) || !std::isfinite(r.pts[i].y)) return false;
    }
    r.n = count;
    return true;
}
int nodeAt(const P* pts, int n, int i, int dir, float m) {
    int k = i;
    for (float along = 0; along < m;) {
        const int nk = k + dir;
        if (nk < 0 || nk >= n) break;
        along += std::hypot(pts[nk].x - pts[k].x, pts[nk].y - pts[k].y);
        k = nk;
    }
    return k;
}
bool maneuver(const P* pts, int n, int i, float probe, float* deg) {  // where the route is `probe` metres after a junction, off the way it came in
    const int a = nodeAt(pts, n, i, -1, 30.f), b = nodeAt(pts, n, i, +1, probe);
    if (a == i || b == i) return false;
    float hx = pts[i].x - pts[a].x, hy = pts[i].y - pts[a].y;
    if (!norm(hx, hy)) return false;
    const float dx = pts[b].x - pts[i].x, dy = pts[b].y - pts[i].y, fwd = dx * hx + dy * hy, lat = hx * dy - hy * dx;
    *deg = float(std::atan2(lat, fwd > 0.1f ? fwd : 0.1f) * 180.0 / 3.14159265358979);
    return true;
}
int decide(const Route& r, int i0, float fx, float fy, float ahead) {
    if (i0 + 1 >= r.n) return kNone;
    float rx = r.pts[i0 + 1].x - r.pts[i0].x, ry = r.pts[i0 + 1].y - r.pts[i0].y, along = 0;
    if (!norm(rx, ry)) return kNone;
    for (int k = i0 + 1; k + 1 < r.n; ++k) {
        along += std::hypot(r.pts[k].x - r.pts[k - 1].x, r.pts[k].y - r.pts[k - 1].y);
        if (along > ahead) break;
        if (!(r.flags[k] & 1)) continue;  // not a junction
        const int in = r.type[k - 1], out = r.type[k + 1];
        const bool leaves = (in == kMotorway && out == kRamp) || (in == kRamp && out == kMotorway), fork = !leaves && in >= kMotorway && in <= kRamp && out >= kMotorway && out <= kRamp;
        float deg;
        if (maneuver(r.pts, r.n, k, leaves || fork ? 60.f : 40.f, &deg) && std::fabs(deg) >= (leaves ? 3.f : fork ? 8.f : 25.f)) return deg > 0 ? kLeft : kRight;
    }
    return std::fabs(signedDeg(fx, fy, rx, ry)) <= 15.f ? kStraight : kNone;
}
Vehicle g_litCar;
int g_lit = -1;
void signal(const Vehicle& v, int side) {
    if (side == g_lit && v == g_litCar) return;
    if (g_lit >= 0 && game::exists(g_litCar)) VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(g_litCar, g_lit, FALSE);
    g_lit = -1;
    g_litCar = Vehicle{};
    if (side < 0 || !game::exists(v)) return;
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, side, TRUE);
    g_lit = side;
    g_litCar = v;
}
void signalTick(double now) {
    static double s_next = 0;
    static int s_wait = kNone, s_times = 0;
    static Route s_route;
    if (!g_signals) { if (g_lit >= 0) signal(Vehicle{}, -1); return; }
    if (now < s_next) return;
    s_next = now + 0.2;
    const Vehicle v = game::vehicle();
    int count = 0, slot = -1;
    if (!base() || !game::exists(v) || !game::driverSeat() || (slot = findSlot(&count)) < 0) return signal(Vehicle{}, -1);
    const float speed = ENTITY::GET_ENTITY_SPEED(v);
    if (speed < 1.5f || !readRoute(slot, count, s_route)) return;  // standing: what's on stays on
    const Vector3 c = game::coords(v), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    float fx = f.x, fy = f.y, near_ = 1e30f;
    if (!norm(fx, fy)) return;
    int best = 0;
    for (int i = 0; i < s_route.n; ++i) {
        const float dx = s_route.pts[i].x - c.x, dy = s_route.pts[i].y - c.y, d = dx * dx + dy * dy;
        if (d < near_) near_ = d, best = i;
    }
    if (near_ > 3600.f) return signal(Vehicle{}, -1);
    const int d = decide(s_route, best, fx, fy, std::clamp(speed * 3.45f, 29.f, 138.f));
    if (d == kNone) return;
    s_times = d == s_wait ? s_times + 1 : 1;
    s_wait = d;
    if (s_times >= 2) signal(v, d == kStraight ? -1 : d);
}

// ---- radio volume ----
constexpr uintptr_t kVolume = 0x9F15E98;
int g_volume = 10;
bool g_volumeKeys = false, g_volumeRead = false;
bool volumeNow(int* v) { return base() && peek(base() + kVolume, v, 4) && *v >= 0 && *v <= 10; }
void volumeSet() {
    int v = 0;
    if (!volumeNow(&v)) return util::notify("The radio's volume can't be changed in this game build");
    if (v != g_volume) poke(base() + kVolume, g_volume);
}
void volumeTick(double now) {
    static double s_next = 0, s_key = 0;
    if (now >= s_next) { s_next = now + 0.5; int v = 0; if (volumeNow(&v)) g_volume = v, g_volumeRead = true; }  // the game's own settings may change it too
    if (!g_volumeKeys || !g_volumeRead || now < s_key || ui::textInputActive() || ui::isOpen()) return;
    const int by = int(ui::keyDown(VK_PRIOR)) - int(ui::keyDown(VK_NEXT));
    if (!by || !game::exists(game::vehicle())) return;
    s_key = now + 0.15;
    const int to = std::clamp(g_volume + by, 0, 10);
    if (to != g_volume) { g_volume = to; volumeSet(); }
    util::notify("Radio volume %d of 10", g_volume);
}

// ---- siren ----
int g_siren = 0;
void siren() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { g_siren = 0; return util::notify("Get in a vehicle first"); }
    VEHICLE::_0x1B9107B9A2DDFF65(v, g_siren > 0);
    VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, g_siren == 1);
}

// ---- nobody reports you ----
bool g_quiet = false;
Ped g_quietPed;
void quietTick(const Ped& me) {
    static double s_next = 0;
    const double now = util::now();
    if (g_quietPed.valid() && (!g_quiet || !(g_quietPed == me))) {
        if (game::exists(g_quietPed)) { vh::invoke<void>(0xC6E004E4798B2EC7ull, g_quietPed, FALSE); vh::invoke<void>(0x69669A8B7D0EE1EDull, g_quietPed, FALSE); }
        g_quietPed = Ped{};
        s_next = 0;
    }
    if (!g_quiet || now < s_next) return;
    s_next = now + 1.0;
    vh::invoke<void>(0xC6E004E4798B2EC7ull, me, TRUE);  // what you do adds no stars
    vh::invoke<void>(0x69669A8B7D0EE1EDull, me, TRUE);  // and no witness reports it
    g_quietPed = me;
}

// ---- walking on water: nine unseen 5 m blocks round you. The one you stand on never moves: moved, it carried you off ----
struct Block { Entity e; int cx = 0, cy = 0; bool placed = false; };
constexpr float kCell = 4.5f, kFeet = 1.f;
Block g_blocks[9];
float g_top = 0.5f, g_level = 0;
bool g_topKnown = false, g_over = false, g_making = false;
double g_retry = 0;
int cellOf(float c) { return int(std::floor(c / kCell + 0.5f)); }
void moveTo(Block& b, float x, float y, float z) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(b.e, v3(x, y, z), FALSE, FALSE, FALSE, 0.f); }
void putInCell(Block& b, int cx, int cy) { b.cx = cx, b.cy = cy, b.placed = true; moveTo(b, float(cx) * kCell, float(cy) * kCell, g_level - g_top); }
void blocksGone() {
    for (Block& b : g_blocks) { if (game::exists(b.e)) game::deleteEntity(b.e); b = Block{}; }
    g_over = false;
}
void makeBlocks() {
    g_making = true;
    if (!jobs::post("Solid Water", [] {
            const uint64_t key = util::modelKey("prop_am_code_block_5x5");
            const Vector3 c = game::coords(game::me());
            const bool ok = game::modelValid(key) && game::loadModel(key, 4000);
            for (Block& b : g_blocks) {
                if (!ok || game::exists(b.e)) continue;
                Object o;
                if (!game::createObject(key, v3(c.x, c.y, c.z - 50.f), &o) || !game::exists(o)) { g_retry = util::now() + 30; break; }
                ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
                ENTITY::SET_ENTITY_VISIBLE(o, FALSE);
                b = Block{};
                b.e = o;
            }
            if (ok) game::releaseModel(key); else g_retry = util::now() + 30;
            g_making = false;
        })) g_making = false;
}
}  // namespace
bool* quiet() { return &g_quiet; }
// Every frame while Solid Water is on and you're on foot; on = false takes the blocks away.
void waterTick(const Ped& p, bool on) {
    if (!on) { if (g_blocks[0].e.valid() || g_over) blocksGone(); return; }
    if (g_making) return;
    const Vector3 at = game::coords(p);
    alignas(16) uint64_t buf[2] = {};
    const bool water = yes(WATER::GET_WATER_HEIGHT_NO_WAVES(at, reinterpret_cast<Any>(buf)));
    float h = 0;
    memcpy(&h, buf, 4);
    if (!water || at.z <= h - 2.f || at.z >= h + 3.f) {
        if (g_over) for (Block& b : g_blocks) if (game::exists(b.e)) { b.placed = false; moveTo(b, at.x, at.y, at.z - 50.f); }
        g_over = false;
        return;
    }
    for (const Block& b : g_blocks) if (!game::exists(b.e)) { if (util::now() >= g_retry) makeBlocks(); return; }
    const auto again = [] { for (Block& b : g_blocks) if (b.placed) putInCell(b, b.cx, b.cy); };
    h += 0.3f;  // over the waves
    if (!g_over || std::fabs(h - g_level) > 0.5f) { g_level = h; again(); }
    g_over = true;
    const int px = cellOf(at.x), py = cellOf(at.y);
    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
        const int cx = px + dx, cy = py + dy;
        if (std::any_of(std::begin(g_blocks), std::end(g_blocks), [&](const Block& b) { return b.placed && b.cx == cx && b.cy == cy; })) continue;
        for (Block& b : g_blocks) if (!(b.placed && std::abs(b.cx - px) <= 1 && std::abs(b.cy - py) <= 1)) { putInCell(b, cx, cy); break; }
    }
    const bool swims = yes(PED::IS_PED_SWIMMING(p)), wet = yes(ENTITY::IS_ENTITY_IN_WATER(p));
    if (!g_topKnown && !swims && !wet && !yes(PED::IS_PED_FALLING(p)) && !yes(PED::IS_PED_JUMPING(p)) && ENTITY::GET_ENTITY_SPEED(p) < 0.5f) {  // how high a block stands, from your feet
        const float top = at.z - kFeet - (g_level - g_top);
        if (top >= 0.2f && top <= 1.f) { g_top = top; g_topKnown = true; again(); }
    }
    if (swims || (wet && at.z - kFeet < g_level - 0.8f)) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, v3(at.x, at.y, g_level + kFeet + 0.05f), FALSE, FALSE, FALSE, 0.f);
}
namespace {

// ---- skeletons through walls ----
bool g_bones = false;
int g_boneColour = 0, g_boneRange = 150;
enum Bone { B_PELVIS, B_SPINE0, B_SPINE2, B_SPINE3, B_NECK0, B_HEAD, B_LCLAV, B_LUARM, B_LFARM, B_LHAND, B_RCLAV, B_RUARM, B_RFARM, B_RHAND, B_LTHIGH, B_LCALF, B_LFOOT, B_LTOE, B_RTHIGH, B_RCALF, B_RFOOT, B_RTOE, B_COUNT };
const char* const kBoneNames[B_COUNT] = {"skel_pelvis", "skel_spine0", "skel_spine2", "skel_spine3", "skel_neck0", "skel_head", "skel_l_clavicle", "skel_l_upperarm", "skel_l_forearm", "skel_l_hand",
                                         "skel_r_clavicle", "skel_r_upperarm", "skel_r_forearm", "skel_r_hand", "skel_l_thigh", "skel_l_calf", "skel_l_foot", "skel_l_toe0", "skel_r_thigh", "skel_r_calf", "skel_r_foot", "skel_r_toe0"};
const int kSkeleton[][2] = {{B_PELVIS, B_SPINE0}, {B_SPINE0, B_SPINE2}, {B_SPINE2, B_SPINE3}, {B_SPINE3, B_NECK0}, {B_NECK0, B_HEAD}, {B_SPINE3, B_LCLAV}, {B_LCLAV, B_LUARM}, {B_LUARM, B_LFARM}, {B_LFARM, B_LHAND},
                            {B_SPINE3, B_RCLAV}, {B_RCLAV, B_RUARM}, {B_RUARM, B_RFARM}, {B_RFARM, B_RHAND}, {B_PELVIS, B_LTHIGH}, {B_LTHIGH, B_LCALF}, {B_LCALF, B_LFOOT}, {B_LFOOT, B_LTOE},
                            {B_PELVIS, B_RTHIGH}, {B_RTHIGH, B_RCALF}, {B_RCALF, B_RFOOT}, {B_RFOOT, B_RTOE}};
void boneLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    using Line = void (*)(float, float, float, float, float, uint32_t);
    static const Line fn = [] {
        HMODULE m = GetModuleHandleW(L"ViceHook.dll");
        return m ? reinterpret_cast<Line>(reinterpret_cast<void*>(GetProcAddress(m, "drawLine"))) : nullptr;
    }();
    if (fn) { fn(x1, y1, x2, y2, width, rgba); ui::noteDrew(); }
}
void boneTick(double now) {
    static std::vector<Entity> s_near;
    static double s_next = 0;
    static int s_id[B_COUNT] = {};
    if (!g_bones || ui::hidden()) return;
    if (!s_id[0]) for (int i = 0; i < B_COUNT; ++i) s_id[i] = int(util::joaat(kBoneNames[i]));
    const Vector3 me = game::coords(game::me());
    if (now >= s_next) {
        s_next = now + 0.25;
        static Entity all[1024];
        std::vector<std::pair<float, Entity>> f;
        const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
        for (int i = 0; i < n; ++i) {
            if (!game::exists(all[i]) || all[i] == game::me() || yes(ENTITY::IS_ENTITY_DEAD(all[i]))) continue;
            const float d = game::dist(game::coords(all[i]), me);
            if (d < float(g_boneRange)) f.push_back({d, all[i]});
        }
        std::sort(f.begin(), f.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        s_near.clear();
        for (size_t i = 0; i < f.size() && i < 120; ++i) s_near.push_back(f[i].second);
    }
    static const uint32_t kColours[] = {0xFFFFFFE0, 0xFF2D85E0, 0x35E0FFE0, 0x5CFF7AE0, 0xFF4040E0};
    int shown = 0;
    for (const Entity& p : s_near) {
        float sx, sy;
        if (shown >= 40) break;
        if (!game::exists(p) || !game::worldToScreen(game::coords(p), &sx, &sy)) continue;
        const engine::Handle h = toHandle(p);
        const engine::Vec3 at = engine::entity::position(h);
        if (!nocat::loaded(h) || sx < -0.05f || sx > 1.05f || sy < -0.1f || sy > 1.1f) continue;  // far away people exist without a body yet: the game faults when asked for their bones
        ++shown;
        bool have[B_COUNT];
        float x[B_COUNT], y[B_COUNT];
        for (int i = 0; i < B_COUNT; ++i) {
            engine::Vec3 b;
            have[i] = nocat::bone(h, s_id[i], at, &b) && game::worldToScreen(v3(b.x, b.y, b.z), &x[i], &y[i]);
        }
        for (const auto& s : kSkeleton) if (have[s[0]] && have[s[1]]) boneLine(x[s[0]], y[s[0]], x[s[1]], y[s[1]], 0.0016f, kColours[std::clamp(g_boneColour, 0, 4)]);
    }
}
}  // namespace

void vehicleRows(ui::Menu& m) {
    m.toggle("Turn Signals Follow the GPS", &g_signals, "Your indicator comes on before every turn of your route and goes off after it.")
        .list("Siren", &g_siren, {"Off", "Lights only", "Lights and sound"}, "For police cars and others that have one. Any other car: Vehicle Modifications > Police Siren first.", [] { siren(); })
        .noSave()
        .integer("Radio Volume", &g_volume, 0, 10, 1, "%d", "How loud the radio is, 0 to 10.", [] { volumeSet(); })
        .noSave()
        .toggle("Radio Volume Keys", &g_volumeKeys, "Page Up and Page Down change the radio's volume while you're in a car.");
}
void visionRows(ui::Menu& m) {
    m.toggle("Skeleton ESP", &g_bones, "The bones of everyone near you, through walls.")
        .list("Skeleton Colour", &g_boneColour, {"White", "Pink", "Blue", "Green", "Red"}, "What colour the bones are.")
        .integer("Skeleton Distance", &g_boneRange, 25, 300, 25, "%d m", "How far away you still see them. The 40 nearest people on screen are shown.");
}
void tick(double now) {
    signalTick(now);
    volumeTick(now);
    boneTick(now);
    if (g_quiet || g_quietPed.valid()) quietTick(game::me());
}
void off() {
    signal(Vehicle{}, -1);
    g_signals = g_bones = g_quiet = false;
    if (g_quietPed.valid()) quietTick(game::me());
    blocksGone();
}
}  // namespace nocat::ported
