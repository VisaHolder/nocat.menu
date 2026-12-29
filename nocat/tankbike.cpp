// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Tank Mode, Traffic Plow and Bumper Cars on motorbikes, quads and bicycles. A car's body touches the other car and its driver stays in. A bike meets it
// with its front wheel, which the game's touch question may not count, and its rider flies off in that same frame, so there was no driver any more to push for.
//   A hit   the bike or its rider touches the other car, or will by the next frame (half a metre ahead at least)
//   Seated  while one of the three is on, the seatbelt of extras_more.cpp holds the rider, and lets go again after
#include "kerosene.h"
#include "tankbike.h"
#include <vector>
namespace nocat::tankbike {
bool is(const Vehicle& v);                                             // open, with a rider on it
Vehicle driven(const Vehicle& v, bool driving, double now);            // the vehicle that pushes: a bike still does a moment after its rider was thrown
bool fresh(const Vehicle& bike, const Vehicle& other, double now);     // it is hit now and has not been pushed for this hit
void thrown(const Vehicle& other, double now);                         // it has been pushed
void keep(const Vehicle& v, double now);                               // hold the rider of this one for now
bool holds();                                                          // extras_more.cpp: the seatbelt is wanted
void off();
namespace {
constexpr uint64_t kBike = 0xDEDA33888CCE42E0ull, kBicycle = 0xD7CA5AE9D45F5198ull, kSize = 0x2FAB58182347222Aull, kVelocity = 0x95BE623A0D24F67Eull;  // IS_THIS_MODEL_A_BIKE, _BICYCLE, GET_MODEL_DIMENSIONS, GET_ENTITY_SPEED_VECTOR in the world
constexpr double kStill = 0.35, kHold = 1.0, kApart = 0.5;  // s: still pushes after the throw; the belt after the last ride; apart this long and it's a new hit
Vehicle g_bike;
double g_rode = -100, g_held = -100, g_last = 0;
float g_dt = 0.033f;
struct Met { Vehicle car; double at; };
std::vector<Met> g_met;
bool yes(BOOL b) { return (b & 0xFF) != 0; }
bool sizeOf(uint64_t model, Box* out) {
    static std::vector<std::pair<uint64_t, Box>> s_known;
    for (const auto& k : s_known) if (k.first == model) { *out = k.second; return true; }
    alignas(16) float mn[8] = {}, mx[8] = {};
    if (game::nativeOk(kSize)) vh::invoke<void>(kSize, model, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    Box b;
    bool good = true;
    for (int i = 0; i < 3; ++i) {
        b.lo[i] = mn[i], b.hi[i] = mx[i];
        good = good && std::isfinite(mn[i]) && std::isfinite(mx[i]) && mx[i] - mn[i] > 0.3f && mx[i] - mn[i] < 40.f;
    }
    if (!good) b = {{-0.95f, -2.3f, -0.7f}, {0.95f, 2.3f, 0.9f}};  // a usual car, when the game gives no size
    if (s_known.size() >= 64) s_known.clear();
    s_known.emplace_back(model, b);
    *out = b;
    return true;
}
bool meets(const Vehicle& bike, const Vehicle& other) {
    if (yes(ENTITY::IS_ENTITY_TOUCHING_ENTITY(bike, other)) || yes(ENTITY::IS_ENTITY_TOUCHING_ENTITY(game::me(), other))) return true;
    const Vector3 a = game::coords(bike), o = game::coords(other);
    if (game::dist(a, o) > 18.f) return false;
    const Vector3 v = vh::invoke<Vector3>(kVelocity, bike, FALSE), u = vh::invoke<Vector3>(kVelocity, other, FALSE);
    const float x = v.x - u.x, y = v.y - u.y, closing = std::hypot(x, y);
    if (!std::isfinite(closing) || closing < 3.f || closing > 200.f) return false;  // slower than that, only a real touch
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(bike);
    Box mine, box;
    sizeOf(game::modelOf(bike), &mine);
    sizeOf(game::modelOf(other), &box);
    const float straight = std::min(1.f, std::fabs((f.x * x + f.y * y) / closing)), half = std::max(mine.hi[1], 0.7f), side = 0.35f;
    const float reach = half * straight + side * std::sqrt(1.f - straight * straight) + ahead(closing, g_dt);
    const Vector3 from = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(other, a);
    const Vector3 to = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(other, game::vec(a.x + x / closing * reach, a.y + y / closing * reach, a.z));
    const float p[3] = {from.x, from.y, from.z}, q[3] = {to.x, to.y, to.z};
    return crosses(p, q, box, side * 0.6f);
}
}  // namespace

bool is(const Vehicle& v) {
    static Vehicle s_of;
    static bool s_is = false;
    if (v == s_of) return s_is;
    if (!game::exists(v)) return false;
    s_of = v;
    const uint64_t model = game::modelOf(v);
    s_is = (game::nativeOk(kBike) && yes(vh::invoke<BOOL>(kBike, model))) || (game::nativeOk(kBicycle) && yes(vh::invoke<BOOL>(kBicycle, model)));
    if (const models::Model* m = s_is ? nullptr : models::find(models::VEHICLES, model)) s_is = m->category == "Motorcycles & Bicycles" || m->name == "verus" || m->name == "blazer4";  // the quads
    return s_is;
}
void keep(const Vehicle& v, double now) { if (is(v)) g_held = now; }
bool holds() { return util::now() - g_held < kHold; }

Vehicle driven(const Vehicle& v, bool driving, double now) {
    g_dt = std::clamp(float(now - g_last), 0.005f, 0.1f);
    g_last = now;
    if (driving) {
        if (!is(v)) { g_bike = Vehicle{}; return v; }
        g_bike = v;
        g_rode = now;
        keep(v, now);
        return v;
    }
    if (!g_bike.valid()) return Vehicle{};
    if (now - g_rode > kStill || !game::exists(g_bike) || yes(PED::IS_PED_JUMPING_OUT_OF_VEHICLE(game::me()))) { g_bike = Vehicle{}; return Vehicle{}; }
    return g_bike;
}
bool fresh(const Vehicle& bike, const Vehicle& other, double now) {
    g_met.erase(std::remove_if(g_met.begin(), g_met.end(), [now](const Met& m) { return now - m.at > kApart; }), g_met.end());
    if (!meets(bike, other)) return false;
    for (Met& m : g_met) if (m.car == other) { m.at = now; return false; }
    return true;
}
void thrown(const Vehicle& other, double now) {
    PHYSICS::ACTIVATE_PHYSICS(other);  // a parked one sleeps until it is touched, and this may be a frame before that
    g_met.push_back({other, now});
}
void off() {
    g_bike = Vehicle{};
    g_met.clear();
    g_rode = g_held = -100;
}
}  // namespace nocat::tankbike
