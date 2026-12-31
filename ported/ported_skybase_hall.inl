// The skybase: the hall itself, borrowed. Included by ported_skybase_room.inl. hallClear switches off what would stand in the way (the sets of kHallSets, the
// pieces of kHallHides, the cars the game parks there: unseen, never deleted) and remembers how each was; hallBack puts exactly that back. Nothing of it is saved by the game, and nothing else of the world is touched.
struct Hall { int id = 0; bool pinned = false, hidden = false; std::vector<uint32_t> was; std::vector<Vehicle> parked; } g_hall;  // was: the sets that were on
bool showOwn(const Vehicle& v);  // one of our show cars
void parkedAway() {  // whatever stands parked in the hall and is not ours; asked again now and then, the game may put another one there
    for (const Vehicle& v : game::nearbyVehicles(70.f, 60)) {
        if (!game::exists(v) || showOwn(v) || game::spawnedByKerosene(v) || std::find(g_hall.parked.begin(), g_hall.parked.end(), v) != g_hall.parked.end()) continue;
        const Vector3 r = toRoom(game::coords(v));
        if (r.z < -0.5f || r.z > 9.f || std::fabs(r.x) > 45.f || std::fabs(r.y) > 35.f || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1).valid()) continue;
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
        ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
        g_hall.parked.push_back(v);
    }
}
// The hall's own picture is a dark one, for a party. ViceHook holds the exposure a little higher while you are in it; night vision and the like use the same
// setting, so ours steps back when it reads something else there, and comes again when the game's own value is back.
struct Bright { bool held = false; float was = 0, is = 0, by = 0; double next = 0, at = 0, odd = 0; } g_bright;
float g_brighter[2] = {kOwn ? 0.85f : 0.6f, kOwn ? 0.55f : 0.3f};  // by night, by day
struct TimeVar { BOOL (*get)(uint32_t, float*) = nullptr; BOOL (*set)(uint32_t, float) = nullptr; void (*clear)(uint32_t) = nullptr; };
const TimeVar& timeVar() {
    static const TimeVar k = [] {
        TimeVar t;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            t.get = reinterpret_cast<BOOL (*)(uint32_t, float*)>(reinterpret_cast<void*>(GetProcAddress(m, "timecycleVarGet")));
            t.set = reinterpret_cast<BOOL (*)(uint32_t, float)>(reinterpret_cast<void*>(GetProcAddress(m, "timecycleVarSet")));
            t.clear = reinterpret_cast<void (*)(uint32_t)>(reinterpret_cast<void*>(GetProcAddress(m, "timecycleVarClear")));
        }
        return t;
    }();
    return k;
}
void brightOff() {
    if (!std::exchange(g_bright.held, false)) return;
    float is = 0;
    const uint32_t var = util::joaat("postfx_exposure");
    if (!yes(timeVar().get(var, &is)) || std::fabs(is - g_bright.is) < 0.25f || std::fabs(is - g_bright.was) < 0.05f) timeVar().clear(var);
}
void brightTick(double now, bool in) {  // it comes and goes within a second or so, never as a jump
    const TimeVar& t = timeVar();
    if (!t.get || !t.set || !t.clear) return;
    const float to = in ? g_brighter[g_byDay ? 1 : 0] : 0.f;
    if (!g_bright.held && to == 0.f) return;
    if (now < g_bright.next && g_bright.next - now < 2.0) return;
    const uint32_t var = util::joaat("postfx_exposure");
    float is = 0;
    if (!yes(t.get(var, &is)) || !std::isfinite(is)) return;
    if (!g_bright.held) {
        if (std::fabs(is) > 2.5f) { g_bright.next = now + 1.0; return; }  // held by something else, or a place with a picture of its own
        g_bright.was = is, g_bright.by = 0, g_bright.at = now;
        util::log("skybase: the picture's exposure is %.2f, ours %+.2f on top", is, to);
    } else if (std::fabs(is - g_bright.is) > 0.25f && std::fabs(is - g_bright.was) > 0.05f) {  // read too early in a frame it is the game's own value; anything else, for a while, is somebody else's
        if (!g_bright.odd) g_bright.odd = now;
        if (now - g_bright.odd > 0.4) { g_bright.held = false, g_bright.odd = 0, g_bright.next = now + 1.0; return; }
    } else g_bright.odd = 0;
    const float most = 1.3f * float(std::clamp(now - g_bright.at, 0.0, 0.1));
    g_bright.at = now, g_bright.next = now + 0.015;
    if (g_bright.held && g_bright.by == to) { if (to == 0.f) brightOff(); g_bright.next = now + 0.2; return; }
    g_bright.by += std::clamp(to - g_bright.by, -most, most);
    if (yes(t.set(var, g_bright.was + g_bright.by))) g_bright.is = g_bright.was + g_bright.by, g_bright.held = true;
}
int g_lampMost = kOwn ? 60 : 30;  // the game draws only so many of them at a time: those by the eye, and before it, come first
const std::vector<BaseLamp>& loungeLamps();
void lampsTick(const Vector3& r) {  // the warm light of kBaseLamps
    static const bool ok = game::nativeOk(0xF206D80B2D261FB3ull);
    if (!ok) return;
    const Vector3 eye = toRoom(CAM::GET_FINAL_RENDERED_CAM_COORD());
    const bool inside = std::fabs(eye.x) < 60.f && std::fabs(eye.y) < 60.f && std::fabs(eye.z - r.z) < 20.f;
    const Vector3 at = inside ? eye : r;
    static std::vector<std::pair<float, const BaseLamp*>> s_near;
    s_near.clear();
    static const size_t s_all = kOwn ? std::size(kOwnLamps) + loungeLamps().size() : std::size(kBaseLamps);
    static std::vector<BaseLamp> s_down(s_all);
    for (size_t li = 0; li < s_all; ++li) {
        const BaseLamp& of = !kOwn ? kBaseLamps[li] : li < std::size(kOwnLamps) ? kOwnLamps[li] : loungeLamps()[li - std::size(kOwnLamps)];
        BaseLamp& l = s_down[li];
        l = of;
        if (l.z > 20.f) l.z += kRoofZ - kTowerRoof;
        if (std::fabs(l.z - at.z) > 14.f || (g_byDay ? l.day : l.night) <= 0.f) continue;
        const Vector3 w = toWorld(v3(l.x, l.y, l.z));
        float d = std::hypot(l.x - at.x, l.y - at.y) + 1.5f * std::fabs(l.z - at.z), x, y;
        if (d > 60.f) continue;
        if (d > l.range && !game::worldToScreen(w, &x, &y)) d += 14.f;  // behind you
        s_near.push_back({d, &l});
    }
    const size_t n = std::min(s_near.size(), size_t(std::max(1, g_lampMost)));
    std::partial_sort(s_near.begin(), s_near.begin() + ptrdiff_t(n), s_near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < n; ++i) { const BaseLamp& l = *s_near[i].second; beam(toWorld(v3(l.x, l.y, l.z)), l.r, l.g, l.b, l.range, (g_byDay ? l.day : l.night) * g_lampTimes); }
}
void lightTick(double now) {
    if (!g_hall.hidden && kRealHall) return brightOff();
    const Vector3 r = toRoom(game::coords(game::me()));
    const bool near_ = std::fabs(r.x) < 60.f && std::fabs(r.y) < 60.f && r.z > -3.f && r.z < 60.f;
    brightTick(now, near_ && inHall(r));
    if (near_ && beamsOn()) lampsTick(r);
}
// Three fibers of our own beside the menu's: the menu's waits now and then in the middle of its frame, and a lamp not drawn in a frame is dark in it.
double g_lightsAt = -9, g_sideAt[2] = {-9, -9};
bool lightsOwn() { return util::now() - g_lightsAt < 0.5; }
std::function<void()> g_side[2];  // done beside the worker, while the screen is black
bool aside(std::function<void()> f, int which = 0) { if (g_side[which] || util::now() - g_sideAt[which] > 0.5) return false; g_side[which] = std::move(f); return true; }
void hallTick(double now) {  // you are in the base
    static double s_next = 0;
    if (!g_hall.hidden || (now < s_next && s_next - now < 3.0)) return;
    s_next = now + 1.5;
    parkedAway();
}
void hallBack() {
    brightOff();
    for (const Vehicle& v : g_hall.parked) if (game::exists(v)) ENTITY::SET_ENTITY_COLLISION(v, TRUE, TRUE, FALSE), ENTITY::SET_ENTITY_VISIBLE(v, TRUE), ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
    if (!g_hall.parked.empty()) util::log("skybase: %zu parked cars are seen again", g_hall.parked.size());
    if (g_hall.hidden) for (const HallHide& h : kHallHides) vh::invoke<void>(0x8909DEC5C0C7567Aull, toWorld(v3(h.x, h.y, h.z)), 1.0f, util::modelKey(h.name), FALSE);
    for (const uint32_t k : g_hall.was) INTERIOR::ACTIVATE_INTERIOR_ENTITY_SET(g_hall.id, int(k), 0, TRUE);
    if (g_hall.pinned) INTERIOR::UNPIN_INTERIOR(g_hall.id);
    if (g_hall.id) util::log("skybase: the hall is as it was: %zu sets on again", g_hall.was.size());
    g_hall = {};
}
void setsOff() { for (const uint32_t k : kHallSets) if (yes(INTERIOR::IS_INTERIOR_ENTITY_SET_ACTIVE(g_hall.id, int(k)))) g_hall.was.push_back(k), INTERIOR::DEACTIVATE_INTERIOR_ENTITY_SET(g_hall.id, int(k), TRUE); }
void hallAhead() {  // you are still where you were: the hall begins to load, already without its sets
    hallBack();
    const int id = INTERIOR::GET_INTERIOR_AT_COORDS(toWorld(v3(kStandX, kStandY, 1.02f)));
    if (!id || !yes(INTERIOR::IS_VALID_INTERIOR(id))) { util::log("skybase: the hall is not known from here"); return; }
    g_hall.id = id, g_hall.pinned = true;
    setsOff();
    INTERIOR::PIN_INTERIOR_IN_MEMORY(id);
}
bool hallClear(const std::function<bool(float)>& step) {  // worker fiber, you are in it
    if (!g_hall.pinned) hallBack();
    int id = 0;
    const double from = util::now();
    for (; util::now() - from < 12.0; pause(0.03)) {
        if (!step(0.05f)) return false;
        const Vector3 to = toWorld(v3(kStandX, kStandY, 1.02f));
        STREAMING::REQUEST_COLLISION_AT_COORD(to);
        if (game::dist(game::coords(game::me()), to) > 1.5f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), to, FALSE, FALSE, FALSE, -1.0f);  // you may stand on the roof above it
        id = INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me());
        if (!id) id = INTERIOR::GET_INTERIOR_AT_COORDS(toWorld(v3(kStandX, kStandY, 1.02f)));
        if (id && yes(INTERIOR::IS_INTERIOR_READY(id))) break;
        id = 0;
    }
    if (!id) return false;
    if (g_hall.id != id) g_hall.was.clear(), g_hall.pinned = false;
    g_hall.id = id;
    setsOff();
    for (const HallHide& h : kHallHides) vh::invoke<void>(0x04C3BBD9F967B74Cull, toWorld(v3(h.x, h.y, h.z)), 1.0f, util::modelKey(h.name), FALSE, FALSE);
    g_hall.hidden = true;
    parkedAway();
    util::log("skybase: the hall was there after %.1f s; %zu sets off, %zu pieces hidden, %zu parked cars not seen", util::now() - from, g_hall.was.size(), std::size(kHallHides), g_hall.parked.size());
    return true;
}
