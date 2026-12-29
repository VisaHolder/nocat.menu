// ======== Vehicle Lock-On (viceredline, paulohenriquekavasouza, 1241987, MIT) ========
// The vehicle nearest to where you look goes into the place where the game keeps the target of a vehicle's missiles, so its own reticle locks it and its
// own missiles follow it. The game clears that place each frame in a turret; the two instructions that do are switched off while there's a target.
// Left out of the source: its Ridgway part (it rewrites a weapon's data), its locked tone and its camera patch (never switched on there either).
bool g_lock = false;
constexpr uint64_t kLazer = 0x6C0088BE0B1440A1ull, kApc = 0x3E44C05A19E2EBBDull;
constexpr float kRange = 1000.f, kEnter = 0.55f, kLeave = 0.70f, kLeaveNear = 0.85f, kHoldNear = 60.f, kApcRange = 250.f, kApcLeave = 300.f;
struct Patch { uint32_t rva; uint8_t off[8], on[8]; };
const Patch kLockPatch[2] = {
    {0x7C7E38, {0xE9, 0xB3, 0x3D, 0xD6, 0x02, 0xC6, 0x06, 0x01}, {0xE9, 0xB3, 0x3D, 0xD6, 0x02, 0x0F, 0x1F, 0x00}},  // "the lock doesn't suit this vehicle": not said
    {0x7C8A28, {0x48, 0x89, 0xD9, 0xE8, 0x30, 0x2A, 0x81, 0x04}, {0xE9, 0x6D, 0x01, 0x00, 0x00, 0x0F, 0x1F, 0x00}},  // the target thrown away: skipped
};
bool g_patched = false;
uint32_t g_lockMine = 0;     // the short handle we put there
bool g_lockLook = false;     // the "don't turn the camera to it" bit is ours
uintptr_t g_locked = 0;      // the vehicle, in the game's memory
bool g_lockBroken = false;   // the code isn't what's expected: off for this session
bool codeIs(uint32_t rva, const uint8_t (&want)[8]) { uint8_t now[8]; return base() && peek(base() + rva, now, 8) && !memcmp(now, want, 8); }
bool lockReady() {
    static const uint8_t kInfo[8] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D};
    if (g_lockBroken || !base()) return false;
    if (g_patched) return true;
    for (const Patch& p : kLockPatch) if (!codeIs(p.rva, p.off)) return util::log("Vehicle Lock-On: off, the game's code at 0x%X isn't what's expected", p.rva), false;
    if (!codeIs(0x4DA6540, kInfo)) return util::log("Vehicle Lock-On: off, the game's code at 0x4DA6540 isn't what's expected"), false;
    return true;
}
bool store8(uint32_t rva, const uint8_t (&bytes)[8]) {  // one aligned write, so no half an instruction is ever there
    void* at = reinterpret_cast<void*>(base() + rva);
    DWORD old = 0;
    if (!VirtualProtect(at, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    LONG64 v;
    memcpy(&v, bytes, 8);
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(at), v);
    VirtualProtect(at, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 8);
    return true;
}
bool lockPatches(bool on) {
    if (on == g_patched) return true;
    for (const Patch& p : kLockPatch) {
        if (codeIs(p.rva, on ? p.on : p.off)) continue;
        if (codeIs(p.rva, on ? p.off : p.on) && store8(p.rva, on ? p.on : p.off)) continue;
        util::log("Vehicle Lock-On: the game's code at 0x%X can't be %s", p.rva, on ? "changed" : "put back");
        g_lockBroken = true;
        if (on) for (const Patch& q : kLockPatch) if (codeIs(q.rva, q.on)) store8(q.rva, q.off);
        if (on) return false;
    }
    g_patched = on;
    return true;
}
uintptr_t lockPlace() {  // the record of what you target
    const uintptr_t ped = get<uintptr_t>(base() + 0xAB56E38);
    const uint32_t id = ped ? get<uint32_t>(ped + 0x9C) : 0;
    if (!id) return 0;
    uintptr_t info = 0;
    NC_TRY { info = reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + 0x4DA6540)(id); } NC_EXCEPT(0) { return 0; }
    return info ? get<uintptr_t>(info + 0x10C8) : 0;
}
void lockBack() {
    g_locked = 0;
    if (g_lockMine) {
        if (const uintptr_t o = lockPlace(); o && get<uint32_t>(o + 0xFC0) == g_lockMine) {
            put<uint32_t>(o + 0xFC0, kNobody);
            put<uint8_t>(o + 0x1010, 0);
            if (g_lockLook) put<uint8_t>(o + 0x106E, uint8_t(get<uint8_t>(o + 0x106E) & ~2));
        }
        g_lockMine = 0;
        g_lockLook = false;
    }
    lockPatches(false);
}
bool lockGive(uint32_t handle) {
    const uintptr_t o = lockPlace();
    uint8_t look = 0;
    if (!o || !peek(o + 0x106E, &look, 1) || !lockPatches(true)) return false;
    if (!put<uint32_t>(o + 0xFC0, handle) || !put<uint8_t>(o + 0x1010, 1)) return false;
    if (!(look & 2)) { put<uint8_t>(o + 0x106E, uint8_t(look | 2)); g_lockLook = true; }
    g_lockMine = handle;
    return true;
}
Entity scriptHandle(uintptr_t entity) {  // as pools.cpp makes them
    Entity e{};
    alignas(16) uint64_t h[2] = {};
    NC_TRY { reinterpret_cast<void (*)(uintptr_t, uint64_t*, int)>(base() + 0x2A6520)(entity, h, 0); } NC_EXCEPT(0) { return e; }
    e.a = h[0];
    e.b = h[1];
    return e;
}
Entity fromCells(const uint64_t* c) { Entity e{}; e.a = c[0]; e.b = c[1]; return e; }
struct Spot { float edge, off; };  // 0 the middle of the screen, 1 its edge; and the way from the middle in half screen heights
bool spotOf(const Vector3& at, const Vector3& from, Spot* s) {
    alignas(16) float x[4] = {}, y[4] = {};
    if (game::dist(at, from) > kRange || !yes(GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(at, reinterpret_cast<Any>(x), reinterpret_cast<Any>(y)))) return false;
    if (!(x[0] >= 0.f && x[0] <= 1.f && y[0] >= 0.f && y[0] <= 1.f)) return false;
    const float dx = (x[0] - 0.5f) * 2.f, dy = (y[0] - 0.5f) * 2.f;
    s->edge = std::max(std::fabs(dx), std::fabs(dy));
    s->off = std::sqrt(dx * dx * (16.f / 9.f) * (16.f / 9.f) + dy * dy);
    return true;
}
// Two rays, 0.5 m and 1.3 m above its middle; one that gets there is enough. A person or a vehicle right beside it doesn't hide it.
bool inSight(const Entity& e, const Vector3& at, const Vehicle& mine) {
    const Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD();
    for (const float up : {0.5f, 1.3f}) {
        const Vector3 to = game::vec(at.x, at.y, at.z + up);
        const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, 511, mine, 7);
        alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
        if (!h || vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2) continue;  // GET_SHAPE_TEST_RESULT
        if (!(hit[0] & 0xFF)) return true;
        float p[3];
        memcpy(p, end, 12);
        const float gap = game::dist(game::vec(p[0], p[1], p[2]), to);
        if (gap < 1.f) return true;
        const Entity o = fromCells(ent);
        if (!game::exists(o)) continue;
        if (yes(ENTITY::IS_ENTITY_A_PED(o)) || (yes(ENTITY::IS_ENTITY_A_VEHICLE(o)) && (o == e || gap < 6.f))) return true;
    }
    return false;
}
bool manned(const Entity& v) { return VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v) > 0 || game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1)); }
struct Mark { uintptr_t at; Vector3 pos; bool moving; float score; };
std::vector<Mark> g_marks;
int g_lockSeen = 0;  // vehicles looked at in the last search
bool vehiclePlace(uintptr_t v, Vector3* out) {
    Packed p;
    if (!peek(v + 0x70, &p, sizeof p)) return false;
    *out = unpack(p);
    return std::isfinite(out->x) && std::isfinite(out->y) && std::isfinite(out->z);
}
uintptr_t lockSearch(double now, const Pool& pool, const Vehicle& car, const Vector3& at, bool apc) {
    static std::vector<Vector3> s_last;
    static double s_was = 0, s_rivalAt = 0;
    static uintptr_t s_rival = 0;
    static int s_lost = 0;
    bool near_ = false;
    const float dt = float(now - s_was);
    const bool fresh = dt > 0.f && dt < 1.f && s_last.size() == pool.cap;
    s_was = now;
    if (s_last.size() != pool.cap) s_last.assign(pool.cap, Vector3{});
    float fov = CAM::GET_GAMEPLAY_CAM_FOV();
    if (!(fov > 10.f && fov < 120.f)) fov = 50.f;
    const float tanHalf = std::tan(fov * 0.5f * 0.0174533f);
    Entity aimed{};  // what the game itself has nearest to your aim: in a turret that's where you really look
    if (apc) {
        alignas(16) uint64_t c[4] = {};
        if (yes(PLAYER::_GET_PLAYER_FREE_AIM_CLOSEST_ENTITY(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(c)))) aimed = fromCells(c);
        if (!game::exists(aimed) || !yes(ENTITY::IS_ENTITY_A_VEHICLE(aimed))) aimed = Entity{};
    }
    const Vector3 aimedAt = aimed.valid() ? game::coords(aimed) : Vector3{};
    static std::vector<uint32_t> s_flags;
    s_flags.assign(pool.cap, 0);
    if (!peek(pool.flags, s_flags.data(), size_t(pool.cap) * 4)) return 0;
    g_marks.clear();
    g_lockSeen = 0;
    for (uint32_t i = 0; i < pool.cap; ++i) {
        if ((s_flags[i] & pool.mask) != pool.mask) continue;
        const uintptr_t v = pool.store + uintptr_t(i) * pool.stride;
        Vector3 pos;
        if (!vehiclePlace(v, &pos)) continue;
        ++g_lockSeen;
        const Vector3 before = s_last[i];
        s_last[i] = pos;
        const float d = game::dist(pos, at);
        near_ = near_ || d < 15.f;
        if (d > kRange || d < 0.5f) continue;  // too far, or your own
        const bool known = fresh && (before.x != 0.f || before.y != 0.f), held = v == g_locked;
        const bool picked = aimed.valid() && game::dist(pos, aimedAt) < 0.5f && scriptHandle(v) == aimed;
        Spot s;
        if (!spotOf(pos, at, &s) || s.edge > (picked ? 0.80f : held ? (apc && d < kHoldNear ? kLeaveNear : kLeave) : kEnter)) continue;
        if (apc && d > (held ? kApcLeave : kApcRange)) continue;
        float score = s.off / std::max(2.5f / (std::max(d, 1.f) * tanHalf), 0.04f) + 5.f * d / kRange;
        if (apc && known) {  // one that comes at you is a threat
            const float closing = ((pos.x - before.x) * (at.x - pos.x) + (pos.y - before.y) * (at.y - pos.y) + (pos.z - before.z) * (at.z - pos.z)) / (dt * d);
            if (closing > 0.f) score *= 1.f - 0.3f * std::min(closing / 20.f, 1.f);
        }
        if (picked) score *= 0.35f;
        if (held) score *= 0.5f;
        g_marks.push_back({v, pos, known && game::dist(pos, before) > 1.5f * dt, score});
    }
    s_lost = near_ ? 0 : s_lost + 1;  // your own vehicle has to be among them, or the places are read wrong
    if (s_lost >= 10) {
        s_lost = 0;
        g_lockBroken = true;
        util::log("Vehicle Lock-On: off, your own vehicle isn't in the game's list (%d in it)", g_lockSeen);
        util::notify("Vehicle Lock-On doesn't work in this game version");
        return 0;
    }
    std::sort(g_marks.begin(), g_marks.end(), [](const Mark& a, const Mark& b) { return a.score < b.score; });
    // The best that has someone in it, isn't wrecked and is in sight. The one that's locked is looked at too, to know whether it may stay.
    uintptr_t pick = 0;
    bool heldGood = false, heldKnown = std::none_of(g_marks.begin(), g_marks.end(), [](const Mark& m) { return m.at == g_locked; });
    int tested = 0;
    for (const Mark& m : g_marks) {
        if ((pick && heldKnown) || tested >= 8) break;
        const Entity e = scriptHandle(m.at);
        const bool held = m.at == g_locked;
        if (held) heldKnown = true;
        if (!e.valid() || !game::exists(e) || e == car || !(m.moving || manned(e)) || ENTITY::GET_ENTITY_HEALTH(e) < 10) continue;
        ++tested;
        if (!inSight(e, m.pos, car)) continue;
        if (held) heldGood = true;
        if (!pick) pick = m.at;
    }
    if (g_locked && pick && pick != g_locked && heldGood) {  // a rival has to be better for 0.3 s
        if (s_rival != pick) s_rival = pick, s_rivalAt = now;
        if (now - s_rivalAt < 0.3) return g_locked;
    }
    s_rival = 0;
    return pick;
}
void lockTick(double now, const Ped& me, bool there) {
    static double s_scan = 0, s_model = 0;
    static uint64_t s_what = 0;
    static Vehicle s_car;
    if (!g_lock || g_lockBroken) { if (g_lockMine || g_patched) lockBack(); if (g_lockBroken) g_lock = false; return; }
    const Vehicle car = there && !cutscene() && inCar(me) ? game::vehicle() : Vehicle{};
    if (!car.valid() || !game::exists(car)) { if (g_lockMine || g_patched) lockBack(); s_car = Vehicle{}; return; }
    if (!(car == s_car)) {
        s_car = car;
        s_what = game::modelOf(car);
        if ((s_what == kLazer || s_what == kApc) && !lockReady()) { g_lock = false; util::notify("Vehicle Lock-On doesn't work in this game version"); return; }
    }
    if (s_what != kLazer && s_what != kApc) { if (g_lockMine || g_patched) lockBack(); return; }
    const bool apc = s_what == kApc;
    const Vector3 at = game::coords(car);
    Pool pool;
    if (!poolAt(kVehicles, &pool)) return lockBack();
    if (now >= s_scan || now < s_scan - 5) {
        s_scan = now + 0.2;
        g_locked = lockSearch(now, pool, car, at, apc);
    }
    if (g_locked) {  // between searches: still there, in one piece and in view
        Vector3 pos;
        Spot s;
        const uint32_t h = shortHandle(pool, g_locked);
        const Entity e = h != kNobody ? scriptHandle(g_locked) : Entity{};
        const bool good = e.valid() && game::exists(e) && ENTITY::GET_ENTITY_HEALTH(e) >= 10 && vehiclePlace(g_locked, &pos) && spotOf(pos, at, &s) &&
                          s.edge <= (apc && game::dist(pos, at) < kHoldNear ? kLeaveNear : kLeave) && (!apc || game::dist(pos, at) <= kApcLeave);
        if (good && lockGive(h)) return;
    }
    if (g_lockMine || g_patched) lockBack();
    g_locked = 0;
}
