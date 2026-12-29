// The air behind and in front of a running jet. #included by ported_stunts.cpp, which names where it comes from (JetBlast, Kainey).
// Nothing but one look at the car list a second happens while no jet is running near you.
struct Cone { float side, height, back, radius, range; };  // side > 0: the left wing
struct Engines { uint64_t model; int n; Cone out[4]; int ns; Cone in[4]; };
constexpr Engines kJets[] = {  // placed in game by Kainey
    {0x719E595BD68E4625ull, 4, {{14.f, -7.f, -7.75f, 1.25f, 40.f}, {23.f, -6.25f, .75f, 1.25f, 32.f}, {-23.f, -6.25f, .75f, 1.25f, 32.f}, {-14.f, -7.f, -7.75f, 1.25f, 40.f}},  // jet
     4, {{-14.f, -7.25f, -11.5f, 1.25f, 24.f}, {-22.75f, -6.75f, -3.f, 1.25f, 32.f}, {14.f, -7.25f, -11.5f, 1.25f, 24.f}, {22.75f, -6.75f, -3.f, 1.25f, 32.f}}},
    {0xC4B9356855245200ull, 2, {{7.5f, -1.25f, -3.f, 1.25f, 26.f}, {-7.5f, -1.25f, -3.f, 1.25f, 26.f}}, 2, {{7.25f, -1.5f, -7.f, 1.25f, 16.f}, {-7.25f, -1.5f, -7.f, 1.25f, 16.f}}},  // jet2
    {0x6C0088BE0B1440A1ull, 1, {{0, .25f, 6.25f, .5f, 22.f}}, 1, {{0, -.5f, -4.f, .5f, 10.f}}},  // lazer
    {0xA12D0ADFB58E0BC1ull, 2, {{1.5f, .75f, 4.75f, .5f, 10.f}, {-1.5f, .75f, 4.75f, .5f, 10.f}}, 2, {{1.75f, .75f, 2.f, .5f, 10.f}, {-1.75f, .75f, 2.f, .5f, 10.f}}},  // shamal
    {0xE083106878133705ull, 2, {{1.5f, 1.f, 6.75f, .5f, 10.f}, {-1.5f, 1.f, 6.75f, .5f, 10.f}}, 2, {{-1.5f, 1.f, 2.75f, .5f, 10.f}, {1.5f, 1.f, 2.75f, .5f, 10.f}}},  // nimbus
};
constexpr uint64_t kLazer = 0x6C0088BE0B1440A1ull;
int g_jet = 0;  // 0 off, 1 light, 2 strong, 3 wild
constexpr float kBlast[] = {1.f, 3.f, 6.f, 20.f}, kSuck[] = {0.f, 1.5f, 3.f, 10.f};
struct Flow { Entity jet; Vector3 at, dir; float gas, radius, range; bool intake; };
struct Flyer { Entity e; float x = 0, y = 0; double pushed = -10; };
struct Jets {
    std::vector<Entity> running, cars, people, things;
    std::vector<Flow> flows;
    std::vector<Flyer> flyers;
    std::vector<std::pair<Entity, double>> woken;
    double look = 0, lists = 0, objects = 0, step = 0;
} g_j;

const Engines* enginesOf(uint64_t model) { for (const Engines& e : kJets) if (e.model == model) return &e; return nullptr; }
Vector3 speedOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }
bool good(const Vector3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

void addJet(const Entity& jet) {
    const uint64_t model = game::modelOf(jet);
    const Engines* e = enginesOf(model);
    if (!e || !yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, jet))) return;
    const Vector3 p = game::coords(jet), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(jet), v = speedOf(jet);
    const float flat = std::hypot(f.x, f.y);
    if (!good(p) || !good(f) || flat < 0.1f || v.x * f.x + v.y * f.y + v.z * f.z < -0.3f) return;  // backing up: nothing
    const float idle = model == kLazer ? 0.25f : 975.f, full = model == kLazer ? 1.f : 6500.f, rpm = VEHICLE::GET_VEHICLE_ENVEFF_SCALE(jet);  // the engine's revs, whatever its name says
    const float gas = !std::isfinite(rpm) || rpm <= idle * 1.02f ? 0.f : std::min(1.f, (rpm - idle) / (full - idle));
    if (gas <= 0.f) return;  // at idle: the game as it is
    const Vector3 side = v3(-f.y / flat, f.x / flat, 0), up = v3(-(f.z * side.y), f.z * side.x, f.x * side.y - f.y * side.x);
    const auto place = [&](const Cone& k, bool intake) {
        g_j.flows.push_back({jet, v3(p.x + side.x * k.side + up.x * k.height - f.x * k.back, p.y + side.y * k.side + up.y * k.height - f.y * k.back, p.z + up.z * k.height - f.z * k.back), f, gas, k.radius, k.range, intake});
    };
    for (int i = 0; i < e->n; ++i) place(e->out[i], false);
    for (int i = 0; i < e->ns; ++i) place(e->in[i], true);
}
// What one engine blows at a place. False outside its cone.
bool flowAt(const Flow& c, const Vector3& p, float power, Vector3* push) {
    if (c.intake || power <= 1.f) return false;
    const Vector3& f = c.dir;
    const float rx = p.x - c.at.x, ry = p.y - c.at.y, rz = p.z - c.at.z, behind = -(rx * f.x + ry * f.y + rz * f.z);
    if (behind < 0.f || behind > c.range) return false;
    const float off2 = rx * rx + ry * ry + rz * rz - behind * behind, width = c.radius + behind * 0.25f, core = c.radius * 0.3f;  // it widens going back
    if (off2 > width * width) return false;
    const float edge = std::clamp((std::sqrt(std::max(0.f, off2)) - core) / (width - core), 0.f, 1.f);
    const float a = (power - 1.f) * c.gas * 10.f * (1.f - 0.7f * behind / c.range) * (1.f - 0.7f * edge);
    *push = v3(-f.x * a, -f.y * a, -f.z * a);
    const float flat = std::hypot(f.x, f.y);
    if (flat > 0.1f) {  // and outwards, along the lines of the cone
        const float left = (ry * f.x - rx * f.y) / flat, out = std::copysign(std::clamp((std::fabs(left) - core) / (width - core), 0.f, 1.f), left);
        push->x += -f.y / flat * out * 0.25f * a;
        push->y += f.x / flat * out * 0.25f * a;
    }
    return true;
}
bool blow(const Entity& e, Vector3* push, const Flow** by) {
    *by = nullptr;
    const Vector3 p = game::coords(e);
    if (!good(p)) return false;
    for (const Flow& c : g_j.flows) if (c.jet == e) return false;
    for (const Flow& c : g_j.flows) {
        if (!c.intake) { if (flowAt(c, p, kBlast[g_jet], push)) { *by = &c; return true; } continue; }
        const float rx = p.x - c.at.x, ry = p.y - c.at.y, rz = p.z - c.at.z, front = rx * c.dir.x + ry * c.dir.y + rz * c.dir.z;
        if (front <= 0.f || front > c.range) continue;
        const float d = std::sqrt(rx * rx + ry * ry + rz * rz), wide = c.radius + front * 0.25f;
        if (d * d - front * front > wide * wide || d < 1.f) continue;
        const float a = kSuck[g_jet] * c.gas * 10.f * (1.f - 0.7f * front / c.range);
        *push = v3(-rx / d * a, -ry / d * a, -rz / d * a + a * 0.25f);
        return true;
    }
    return false;
}
// The flow at four corners of the thing: uneven pushes turn it round and tip it over.
void turn(const Entity& e, const Flow* by, float halfW, float halfL, float height, float dt) {
    if (!by) return;
    const Vector3 at = game::coords(e), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    const float flat = std::hypot(f.x, f.y);
    if (!(flat > 0.1f)) return;
    const float s0 = -f.x / flat, c0 = f.y / flat;
    float tx = 0, ty = 0, tz = 0;
    for (int k = 0; k < 4; ++k) {
        const float side = k & 1 ? halfW : -halfW, along = k & 2 ? halfL : -halfL, x = c0 * side - s0 * along, y = s0 * side + c0 * along;
        Vector3 p;
        if (!flowAt(*by, v3(at.x + x, at.y + y, at.z + height), kBlast[g_jet], &p)) continue;
        tx += y * p.z - height * p.y;
        ty += height * p.x - x * p.z;
        tz += x * p.y - y * p.x;
    }
    if (std::fabs(tx) + std::fabs(ty) + std::fabs(tz) < 0.1f) return;
    const Vector3 w = vh::invoke<Vector3>(0x9749C5EA51F1FB46ull, e);  // GET_ENTITY_ROTATION_VELOCITY
    if (!good(w)) return;
    const float gain = 2.f / std::max(1.f, (halfW * halfW + halfL * halfL) / 2.f) / 4.f * dt;
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(e, v3(std::clamp(w.x + tx * gain, -4.f, 4.f), std::clamp(w.y + ty * gain, -4.f, 4.f), std::clamp(w.z + tz * gain, -4.f, 4.f)));
}
void shove(const Entity& e, const Vector3& a, float dt) { ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(e, 1, v3(a.x * dt, a.y * dt, a.z * dt), FALSE, FALSE, TRUE, FALSE); }
bool knockDown(const Ped& p) {
    if (yes(PED::IS_PED_RAGDOLL(p))) return true;
    alignas(16) uint32_t ask[32] = {0x4349E22Bu, 1000, 2000};  // relax. Whoever the game lets nobody knock over stays on their feet
    return game::nativeOk(0x54B629567F80CD9Aull) && yes(vh::invoke<BOOL>(0x54B629567F80CD9Aull, p, ask));
}
void fly(const Ped& p, const Vector3& a, float dt, double now) {  // a limp body loses its speed when nothing pushes it, so it is kept here
    auto it = std::find_if(g_j.flyers.begin(), g_j.flyers.end(), [&p](const Flyer& f) { return f.e == p; });
    if (it == g_j.flyers.end()) { if (g_j.flyers.size() >= 64) return; g_j.flyers.push_back({p}); it = g_j.flyers.end() - 1; }
    const Vector3 v = speedOf(p);
    if (!good(v)) return;
    if (now - it->pushed > 0.2) it->x = v.x, it->y = v.y;
    it->x = it->x * (1.f - 0.8f * dt) + a.x * dt;
    it->y = it->y * (1.f - 0.8f * dt) + a.y * dt;
    it->pushed = now;
    ENTITY::SET_ENTITY_VELOCITY(p, v3(it->x, it->y, v.z + a.z * dt));
}
void coast(float dt, double now) {
    for (Flyer& f : g_j.flyers) {
        if (now - f.pushed < 0.04 || now - f.pushed > 1.5) continue;
        if (!game::exists(f.e) || !yes(PED::IS_PED_RAGDOLL(f.e))) { f.pushed = -10; continue; }
        f.x *= 1.f - dt; f.y *= 1.f - dt;
        ENTITY::SET_ENTITY_VELOCITY(f.e, v3(f.x, f.y, speedOf(f.e).z));
    }
    g_j.flyers.erase(std::remove_if(g_j.flyers.begin(), g_j.flyers.end(), [now](const Flyer& f) { return now - f.pushed > 1.5; }), g_j.flyers.end());
}
void wakeOnce(const Entity& e, const Vector3& a, double now) {
    for (const auto& w : g_j.woken) if (w.first == e) return;
    g_j.woken.emplace_back(e, now + 5);
    PHYSICS::ACTIVATE_PHYSICS(e);  // what the game holds fixed stays fixed
    const float len = std::hypot(a.x, a.y);
    if (len > 0.01f) ENTITY::SET_ENTITY_VELOCITY(e, v3(a.x / len * 2.f, a.y / len * 2.f, 1.f));
}
bool missions(const Entity& e) { return yes(ENTITY::IS_ENTITY_A_MISSION_ENTITY(e)) && !game::spawnedByKerosene(e); }
void around(int kind, std::vector<Entity>* out, const Ped& me, const Vehicle& mine) {  // what is close enough to a jet to feel it
    static Entity all[4096];
    out->clear();
    for (int i = 0, n = std::clamp(nocatAll(kind, all, 4096), 0, 4096); i < n && out->size() < 96; ++i) {
        const Entity& e = all[i];
        if (e == me || e == mine || !game::exists(e)) continue;
        const Vector3 p = game::coords(e);
        if (std::none_of(g_j.flows.begin(), g_j.flows.end(), [&p](const Flow& c) { return game::dist(p, c.at) < c.range + 5.f; }) || missions(e)) continue;
        if (kind == 0 && (yes(PED::IS_PED_A_PLAYER(e)) || bodyguards::isBodyguard(e) || game::leadOf(e) >= 0)) continue;
        if (kind == 2 && yes(ENTITY::IS_ENTITY_ATTACHED(e))) continue;
        out->push_back(e);
    }
}
void jetTick(const Ped& me, double now) {
    if (g_jet <= 0) { if (g_j.look != 0) g_j = Jets{}; return; }
    if (now >= g_j.look) {
        g_j.look = now + 1.0;
        g_j.running.clear();
        static Entity all[1024];
        const Vector3 at = game::coords(me);
        for (int i = 0, n = std::clamp(nocatAll(1, all, 1024), 0, 1024); i < n; ++i)
            if (enginesOf(game::modelOf(all[i])) && game::exists(all[i]) && game::dist(game::coords(all[i]), at) < 200.f) g_j.running.push_back(all[i]);
    }
    if ((g_j.running.empty() && g_j.flyers.empty()) || now - g_j.step < 0.05) return;
    const float dt = float(std::min(0.2, now - g_j.step));
    g_j.step = now;
    g_j.flows.clear();
    for (const Entity& j : g_j.running) if (game::exists(j) && g_j.flows.size() < 32) addJet(j);
    coast(dt, now);
    if (g_j.flows.empty()) return;
    const Vehicle mine = game::vehicle();
    if (now >= g_j.lists) { g_j.lists = now + 0.3; around(1, &g_j.cars, me, mine); around(0, &g_j.people, me, mine); }
    if (now >= g_j.objects) { g_j.objects = now + 1.0; around(2, &g_j.things, me, mine); }
    g_j.woken.erase(std::remove_if(g_j.woken.begin(), g_j.woken.end(), [now](const auto& w) { return now > w.second; }), g_j.woken.end());
    Vector3 a;
    const Flow* by = nullptr;
    for (const Entity& c : g_j.cars) if (game::exists(c) && blow(c, &a, &by)) { shove(c, a, dt); turn(c, by, 0.9f, 2.2f, 0.6f, dt); }
    for (const Entity& p : g_j.people) if (game::exists(p) && !yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) && blow(p, &a, &by) && knockDown(p)) { fly(p, a, dt, now); turn(p, by, 0.3f, 0.3f, 0.4f, dt); }
    for (const Entity& o : g_j.things) if (game::exists(o) && blow(o, &a, &by)) { wakeOnce(o, a, now); shove(o, a, dt); turn(o, by, 0.5f, 0.5f, 0.3f, dt); }
    if (noclip::active() || teleport::busy()) return;
    if (game::exists(mine)) { if (blow(mine, &a, &by)) { shove(mine, a, dt); turn(mine, by, 0.9f, 2.2f, 0.6f, dt); } }
    else if (!player::state().noRagdoll && blow(me, &a, &by) && knockDown(me)) { fly(me, a, dt, now); turn(me, by, 0.3f, 0.3f, 0.4f, dt); }
}
