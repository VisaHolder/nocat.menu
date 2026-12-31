// The skybase: a car of yours that stands up there when the base closes (made by the menu, or flown up). Not the show cars, not the helicopter on the pad, and not
// the car you came from, which has a way of its own (carAlong). The floor goes, so it would fall 800 m, or be put away by the game once you are far from it.
// So it is taken along frozen and unseen 40 m under you, as the car you came from is, and set down beside you as soon as you stand on firm ground,
// or on the nearest street when there is no room for it where you are.
// Included by ported_skybase.cpp after the cars.
//   parkedTake()       before you leave and before the pieces go
//   parkedTick(now)    every frame, wherever you are
//   parkedLoose()      the menu is being unloaded: at once
extern "C" int nocatNearAll(int kind, const Vector3* at, float r, Entity* out, int cap);  // pools.cpp
struct Parked { Vehicle v; bool seen = true; double since = 0; };
std::vector<Parked> g_parked;
double g_parkedNext = 0;
bool parkedHas(const Vehicle& v) { return std::any_of(g_parked.begin(), g_parked.end(), [&](const Parked& p) { return p.v == v; }); }
void parkedUnder(const Vehicle& v) { const Vector3 you = game::coords(game::me()); ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, game::vec(you.x, you.y, you.z - 40.f), FALSE, FALSE, FALSE, -1.0f); }
bool stayOn();  // ported_skybase_stays.inl
void stayCars(double now, bool all);
void parkedTake() {
    if (stayOn()) return stayCars(util::now(), true);  // the base stays, and they stay on it
    if (!g_on || g_made.empty() || friends()) return;  // with others in the game a car up there may be somebody else's
    Entity all[24];
    const int n = nocatNearAll(1, &g_base, 60.f, all, 24);
    for (int i = 0; i < n; ++i) {
        const Vehicle v = all[i];
        if (!game::exists(v) || g_parked.size() >= 8 || v == game::vehicle() || v == g_car || v == g_carLeft || v == g_heli.v || showCar(v) || showMarked(v) || parkedHas(v)) continue;
        if (std::find(g_flown.begin(), g_flown.end(), v) != g_flown.end() || !inRoom(toRoom(game::coords(v)))) continue;
        g_parked.push_back({v, bool(yes(ENTITY::IS_ENTITY_VISIBLE(v))), util::now()});
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
        ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
        parkedUnder(v);
        util::log("skybase: a car of yours stood up there: it comes down with you");
    }
}
void parkedDown(const Parked& p, const Vector3& at, float heading) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p.v, at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(p.v, heading);
    ENTITY::SET_ENTITY_COLLISION(p.v, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(p.v, p.seen);
    ENTITY::FREEZE_ENTITY_POSITION(p.v, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(p.v, Vector3{});
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(p.v, TRUE, 0, FALSE);
}
bool parkedSpot(const Vehicle& v, Vector3* at) {  // level, nothing between you and it, no other car on it
    const Ped me = game::me();
    const Vector3 you = game::coords(me);
    const std::vector<Vehicle> cars = game::nearbyVehicles(25.f, 24);
    for (const float r : {5.f, 7.5f, 10.f, 13.f}) for (int k = 0; k < 8; ++k) {
        const float a = game::heading(me) + float(k) * 0.785398f;
        Vector3 c = v3(you.x - std::sin(a) * r, you.y + std::cos(a) * r, you.z);
        float z = 0;
        if (!game::groundZ(v3(c.x, c.y, you.z + 1.5f), &z) || std::fabs(z - (you.z - 1.f)) > 1.2f) continue;
        bool free_ = true;
        for (const Vehicle& o : cars) free_ = free_ && (o == v || parkedHas(o) || game::dist(game::coords(o), c) > 5.5f);
        for (const float side : {-1.2f, 0.f, 1.2f}) free_ = free_ && game::ray(v3(you.x, you.y, you.z + 0.3f), v3(c.x - std::sin(a) * 2.5f + std::cos(a) * side, c.y + std::cos(a) * 2.5f + std::sin(a) * side, z + 1.f), me, false, nullptr, nullptr) != 1;
        if (free_) return *at = v3(c.x, c.y, z + 1.f), true;
    }
    return false;
}
bool parkedStreet(const Vehicle& v, Vector3* at, float* heading) {  // no room beside you (a roof, a terrace, the water): the edge of the nearest street, up to 150 m off
    if (!game::nativeOk(0x34DBCCABDC3002B3ull)) return false;
    const Vector3 you = game::coords(game::me());
    const std::vector<Vehicle> cars = game::nearbyVehicles(170.f, 96);
    float best = 150.f;
    bool found = false;
    for (const float height : {you.z, you.z - 40.f, you.z - 80.f, you.z - 120.f, 5.f, 15.f, 30.f}) {  // from high up the street is out of the game's reach: asked lower and lower
        if (height > you.z + 10.f) continue;
        alignas(16) float pos[8] = {}, h[4] = {};
        if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(v3(you.x, you.y, height), reinterpret_cast<Any>(pos), reinterpret_cast<Any>(h), 1, 3.0f, FALSE))) continue;
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) || !std::isfinite(h[0]) || std::hypot(pos[0] - you.x, pos[1] - you.y) > 150.f) continue;
        const float a = std::fabs(h[0]) > 6.3f ? h[0] * 0.0174533f : h[0];
        STREAMING::REQUEST_COLLISION_AT_COORD(v3(pos[0], pos[1], pos[2]));
        for (const float side : {3.f, 0.f}) for (const float along : {0.f, 7.f, -7.f, 14.f, -14.f, 21.f, -21.f}) {
            const float x = pos[0] - std::sin(a) * along + std::cos(a) * side, y = pos[1] + std::cos(a) * along + std::sin(a) * side, far_ = std::hypot(x - you.x, y - you.y);
            float z = 0;
            if (far_ >= best || !game::groundZ(v3(x, y, pos[2] + 2.f), &z) || std::fabs(z - pos[2]) > 1.5f) continue;  // its ground is there, and it is the street's
            const Vector3 c = v3(x, y, z + 1.f);
            if (game::dist(c, you) < 4.f || std::any_of(cars.begin(), cars.end(), [&](const Vehicle& o) { return !(o == v) && !parkedHas(o) && game::dist(game::coords(o), c) < 6.f; })) continue;
            best = far_, *at = c, *heading = a, found = true;
        }
    }
    return found;
}
void parkedTick(double now) {
    static double s_closed = 0;  // since when the base is closed and a car waits
    static bool s_said = false;
    if (g_parked.empty()) { s_closed = 0, s_said = false; return; }
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const Vector3 you = game::coords(me);
    for (size_t i = g_parked.size(); i-- > 0;) {
        const Parked& p = g_parked[i];
        if (!game::exists(p.v)) { util::log("skybase: a car on its way down is gone after %.0f s", now - p.since); g_parked.erase(g_parked.begin() + long(i)); }
        else if (game::dist(you, game::coords(p.v)) > 120.f) parkedUnder(p.v);
    }
    if (g_on || g_going) s_closed = 0, s_said = false;
    if (g_parked.empty() || g_on || g_going || (now < g_parkedNext && g_parkedNext - now < 3.0)) return;
    g_parkedNext = now + 1.0;
    if (s_closed <= 0) s_closed = now;
    if (!alive(me) || teleport::busy() || loadingScreen() || cutscene() || noclip::active() || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return;
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(me)), swims = yes(PED::IS_PED_SWIMMING(me)), drives = game::vehicle().valid(), ground = yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me));
    const Parked p = g_parked.back();
    Vector3 at;
    float heading = game::heading(me);
    const bool beside = !air && !swims && !drives && ground && parkedSpot(p.v, &at);
    if (!beside) {  // a few seconds for a place beside you, then the street: it never stays unseen for want of one
        if (now - s_closed < 6.0) return;
        const bool street = parkedStreet(p.v, &at, &heading);
        if (!std::exchange(s_said, true)) util::log("skybase: no place beside you for the car (in the air %d, swimming %d, driving %d, ground loaded %d, you at %.0f, %.0f, %.0f); a street near %d", air, swims, drives, ground, you.x, you.y, you.z, street);
        if (!street) return;  // none within 150 m: again in a second, wherever you are then
    }
    g_parked.pop_back();
    parkedDown(p, at, heading);
    const float away = std::hypot(at.x - you.x, at.y - you.y);
    util::log("skybase: the car that stood up there is %s, %.1f m away", beside ? "beside you" : "on the street", away);
    if (beside) util::notify("The car you left in the Skybase is here beside you");
    else util::notify("The car you left in the Skybase is on the street, %.0f m from you", away);
}
void parkedLoose() {
    for (const Parked& p : g_parked) if (game::exists(p.v)) { Vector3 at = game::coords(game::me()); float h = game::heading(game::me()); if (!parkedSpot(p.v, &at)) parkedStreet(p.v, &at, &h); parkedDown(p, at, h); }
    g_parked.clear();
}
