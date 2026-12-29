// Fireworks, orbital strike and Launch Everything Up. Copied from Riptide (src/fun.cpp, commit 985b8b1, MIT, see licenses/ported/play.txt).
// #included by ported_play.cpp.
namespace show {
namespace {
constexpr uint64_t kTaskKnockedOut = 0xF5B6A5D706FBD80Full;   // (ped, float, BOOL permanently)
constexpr uint64_t kActivatePhysics = 0x0F1DF8CF8EFCEE52ull;  // (entity)
constexpr uint64_t kSetEntityDynamic = 0x09931CBB0403BB8Cull; // (entity, BOOL)

double g_now = 0;
float frand(float a, float b) { return a + (b - a) * float(rand()) / float(RAND_MAX); }
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 add(Vector3 a, Vector3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
Vector3 sub(Vector3 a, Vector3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
Vector3 mul(Vector3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
float len(Vector3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
float len2d(Vector3 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
Vector3 unit(Vector3 a) { const float l = len(a); return l > 1e-4f ? mul(a, 1.f / l) : v3(0, 0, 1); }
engine::Vec3 ev(Vector3 v) { return engine::Vec3{v.x, v.y, v.z}; }

float groundAt(float x, float y, float hint) {
    float z = 0;
    if (game::groundZ(v3(x, y, hint + 50.f), &z) && std::fabs(z - hint) < 120.f) return z;
    return hint - 1.0f;  // unknown ground (not streamed): about your feet
}
Vector3 myFeet() {
    const Vector3 p = game::coords(game::me());
    return v3(p.x, p.y, groundAt(p.x, p.y, p.z));
}

void boom(Vector3 at, int type, float size, bool audible, float shake, bool harmful = true) {
    FIRE::ADD_EXPLOSION(at, type, harmful ? size : 0.f, audible ? TRUE : FALSE, FALSE, shake);
}
// A visual-only puff (no damage, no sound): trails, funnels and sparks.
void puff(Vector3 at, int type, float size) { FIRE::ADD_EXPLOSION(at, type, size, FALSE, FALSE, 0.f); }

// The centre of the screen, as a point in the world (what you aim at), up to 300 m.
bool aimPoint(Vector3* out) {
    const Vector3 from = CAM::GET_FINAL_RENDERED_CAM_COORD();
    const Vector3 d = game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    const Vector3 to = add(from, mul(d, 300.f));
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t st = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);
    if (st != 2 || !(hit[0] & 0xFF)) return false;
    memcpy(out, end, sizeof(Vector3));
    return true;
}
// Strikes: the spot you aim at, or with the sky in the middle of the screen, the ground 80 m ahead that way.
bool strikePoint(Vector3* out) {
    if (aimPoint(out)) return true;
    const Vector3 d = game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    const float l = std::sqrt(d.x * d.x + d.y * d.y);
    if (l < 0.05f) return false;
    const Vector3 me = game::coords(game::me());
    const float x = me.x + d.x / l * 80.f, y = me.y + d.y / l * 80.f;
    *out = v3(x, y, groundAt(x, y, me.z));
    return true;
}
bool waypointPoint(Vector3* out) {
    engine::Vec3 w;
    if (!engine::world::waypoint(&w)) return false;
    *out = v3(w.x, w.y, groundAt(w.x, w.y, w.z != 0.f ? w.z : game::coords(game::me()).z));
    return true;
}

// A ped that may be knocked out (TASK_KNOCKED_OUT): a person, on foot and alive. On 2026-12-08 the black hole
// knocked out swamp animals (birds) every frame and the call faulted inside the game (0xC0000005 in
// TASK_KNOCKED_OUT), which froze it for 20 s and then crashed it, twice; with animals skipped, 2.5 minutes in the
// same place logged 148 animals skipped and no fault. Riders (possibly low-detail "dummy" drivers) and corpses are
// skipped too, to be safe: riders move with their car, and limp corpses are still pushed.
bool knockable(const Entity& p) {
    return PED::IS_PED_HUMAN(p) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) && !ENTITY::IS_ENTITY_DEAD(p);
}


// ---- loose bodies: a ped is knocked out before it can be moved; a vehicle is woken ----------------------
struct Loose { Entity e; bool ped; double until, knocked; Vector3 vel{}; bool toss = false; };  // toss: goes flying as soon as it is limp
std::vector<Loose> g_loose;
// Knock a ped out: at most once a second each (a black hole asks every frame), and only a knockable one.
void knockOut(Loose& l, double now, bool clearFirst) {
    if (now - l.knocked < 1.0) return;
    l.knocked = now;
    if (!knockable(l.e)) return;
    if (clearFirst) TASK::CLEAR_PED_TASKS_IMMEDIATELY(l.e, FALSE, FALSE);
    vh::invoke<void>(kTaskKnockedOut, l.e, 1.0f, FALSE);
}
Loose* loosen(const Entity& e, double now, double secs) {
    for (Loose& l : g_loose)
        if (l.e == e) { l.until = std::max(l.until, now + secs); return &l; }
    const bool ped = ENTITY::IS_ENTITY_A_PED(e) != FALSE;
    if (g_loose.size() >= 160) return nullptr;  // enough moving at once
    g_loose.push_back({e, ped, now + secs, -10.0});
    Loose& l = g_loose.back();
    if (ped) {
        PED::SET_PED_CAN_RAGDOLL(e, TRUE);
        if (!PED::IS_PED_RAGDOLL(e)) knockOut(l, now, true);
    } else {
        vh::invoke<void>(kSetEntityDynamic, e, TRUE);
        vh::invoke<void>(kActivatePhysics, e);
    }
    return &l;
}
// Push: the velocity is applied once the body is free to move (a ped: ragdolled). Riders aren't pushed (their car
// is) and neither is a ped still on its feet.
void push(const Entity& e, Vector3 vel, double now, double holdSecs = 2.0) {
    const bool ped = ENTITY::IS_ENTITY_A_PED(e) != FALSE;
    if (ped && PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE)) return;
    Loose* l = loosen(e, now, holdSecs);
    if (!l) return;
    if (ped && !PED::IS_PED_RAGDOLL(e)) {
        knockOut(*l, now, false);
        l->vel = vel, l->toss = true;  // one push was lost here: nobody is limp in the same moment
        return;
    }
    if (!ped) vh::invoke<void>(kActivatePhysics, e);
    ENTITY::SET_ENTITY_VELOCITY(e, vel);
}
void tickLoose(double now) {
    g_loose.erase(std::remove_if(g_loose.begin(), g_loose.end(), [&](const Loose& l) { return now > l.until || !game::exists(l.e); }),
                  g_loose.end());
    for (Loose& l : g_loose) if (l.toss && yes(PED::IS_PED_RAGDOLL(l.e))) l.toss = false, ENTITY::SET_ENTITY_VELOCITY(l.e, l.vel);
}

std::vector<Entity> around(Vector3 c, float r, int maxPeds, int maxVehs) {
    std::vector<Entity> out;
    const Vector3 me = game::coords(game::me());
    const float reach = r + len2d(sub(c, me));
    for (const Ped& p : game::nearbyPeds(reach, maxPeds))
        if (fair(p) && len(sub(game::coords(p), c)) <= r) out.push_back(p);
    for (const Vehicle& v : game::nearbyVehicles(reach, maxVehs))
        if (fair(v) && len(sub(game::coords(v), c)) <= r) out.push_back(v);
    return out;
}

bool g_shake = true, g_keepSafe = true, g_glow = false;

// ---- orbital strike: a beam out of the sky (lightning and flashes coming down), then rings of blasts ---------
struct Orbital { Vector3 at; double start; int stage; double nextFx; int bolts; };
std::vector<Orbital> g_orbitals;
void tickOrbitals(double now) {
    for (size_t i = 0; i < g_orbitals.size();) {
        Orbital& o = g_orbitals[i];
        const double t = now - o.start;
        if (o.stage == 0) {
            // The beam: three lightning strikes on the spot, white flashes running down from 80 m to the ground,
            // and a cold light on the spot that brightens until it hits.
            const float u = std::min(1.f, float(t / 0.9));
            GRAPHICS::DRAW_LIGHT_WITH_RANGE(add(o.at, v3(0, 0, 3.f)), 170, 215, 255, 35.f, 8.f + 52.f * u);
            if (o.bolts < 3 && t >= o.bolts * 0.3) {
                MISC::_FORCE_LIGHTNING_FLASH_AT_COORDS(o.at);
                ++o.bolts;
            }
            if (now >= o.nextFx) {
                puff(add(o.at, v3(frand(-0.6f, 0.6f), frand(-0.6f, 0.6f), 76.f * (1.f - u) + 4.f)), 12, 0.35f);
                o.nextFx = now + 0.045;
            }
        }
        if (o.stage == 0 && t >= 0.9) {
            boom(o.at, 7, 3.0f, true, g_shake ? 1.5f : 0.f);
            o.stage = 1;
        } else if (o.stage == 1 && t >= 1.15) {
            for (int k = 0; k < 8; ++k) {
                const float a = float(k) * 0.7854f;
                boom(add(o.at, v3(std::cos(a) * 7.f, std::sin(a) * 7.f, 0.4f)), 4, 1.2f, k % 3 == 0, 0.f);
            }
            o.stage = 2;
        } else if (o.stage == 2 && t >= 1.45) {
            for (int k = 0; k < 12; ++k) {
                const float a = float(k) * 0.5236f + 0.26f;
                boom(add(o.at, v3(std::cos(a) * 14.f, std::sin(a) * 14.f, 0.4f)), 4, 1.0f, k % 4 == 0, 0.f);
            }
            o.stage = 3;
        } else if (o.stage == 3 && t >= 2.4) {
            g_orbitals.erase(g_orbitals.begin() + long(i));
            continue;
        }
        ++i;
    }
}
void drawOrbitals(double now) {
    for (const Orbital& o : g_orbitals) {
        const float t = float(now - o.start);
        const float a = t < 0.9f ? t / 0.9f : std::max(0.f, 1.f - (t - 0.9f) / 1.2f);
        const uint32_t al = uint32_t(std::clamp(a, 0.f, 1.f) * 255.f);
        const Vector3 top = add(o.at, v3(0, 0, 400.f));
        const float d = std::max(10.f, len(sub(o.at, CAM::GET_FINAL_RENDERED_CAM_COORD())));
        const float w = std::clamp(1400.f / d, 3.f, 30.f) * (t < 0.9f ? 0.4f + 0.6f * a : 1.f);
        hitbox::drawLine3(ev(top), ev(o.at), 0x6FD8FF00 | (al * 2 / 5), w * 2.2f);
        hitbox::drawLine3(ev(top), ev(o.at), 0xC8F4FF00 | al, w);
        hitbox::drawLine3(ev(top), ev(o.at), 0xFFFFFF00 | al, std::max(1.5f, w * 0.3f));
    }
}

void launchAll(double now) {
    int n = 0;
    for (const Entity& e : around(game::coords(game::me()), 40.f, 40, 24)) {
        push(e, v3(frand(-2.f, 2.f), frand(-2.f, 2.f), frand(26.f, 34.f)), now, 2.0);
        ++n;
    }
    util::notify(n == 1 ? "1 thing launched" : "%d things launched", n);
}

// ---- fireworks ---------------------------------------------------------------------------------------------
bool g_fireworks = false;
struct Rocket { Vector3 base; float height; double start, nextTrail; uint32_t colour; bool burst; };
std::vector<Rocket> g_rockets;
struct Spark { Vector3 at, vel; double start; uint32_t colour; };
std::vector<Spark> g_sparks;
// A burst in the world: its colour lighting up everything round it, and two rings of sparkling flashes.
struct Burst { Vector3 at; uint32_t colour; double start; int rings; };
std::vector<Burst> g_bursts;
double g_nextRocket = 0;
const uint32_t kSparkCols[] = {0xFF4060FF, 0x40FF80FF, 0x50A0FFFF, 0xFFE040FF, 0xFF60E0FF, 0xFFFFFFFF, 0xFF9030FF};

// Rockets go up 55-90 m out in front of the camera, so the bursts (24-40 m up) are in view.
void fireRocket(double now) {
    const Vector3 me = myFeet();
    const Vector3 fwd = game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    const float a = std::atan2(fwd.y, fwd.x) + frand(-0.6f, 0.6f), r = frand(55.f, 90.f);
    Rocket k;
    k.base = v3(me.x + std::cos(a) * r, me.y + std::sin(a) * r, me.z);
    k.base.z = groundAt(k.base.x, k.base.y, me.z);
    k.height = frand(24.f, 40.f);
    k.start = now;
    k.nextTrail = now;
    k.colour = kSparkCols[size_t(rand()) % (sizeof(kSparkCols) / sizeof(kSparkCols[0]))];
    k.burst = false;
    g_rockets.push_back(k);
}

void tickFireworks(double now) {
    if (g_fireworks && now >= g_nextRocket) {
        fireRocket(now);
        g_nextRocket = now + frand(0.5f, 1.3f);
    }
    for (size_t i = 0; i < g_rockets.size();) {
        Rocket& k = g_rockets[i];
        const float t = float(now - k.start), rise = 1.4f;
        const float h = std::min(1.f, t / rise) * k.height;
        const Vector3 head = add(k.base, v3(0, 0, h));
        if (t < rise && now >= k.nextTrail) {
            puff(head, 12, 0.08f);
            k.nextTrail = now + 0.12;
        }
        if (t >= rise && !k.burst) {
            k.burst = true;
            puff(head, 12, 0.6f);
            FIRE::ADD_EXPLOSION(head, 12, 0.f, TRUE, FALSE, 0.f);  // the bang (no damage)
            for (int s = 0; s < 48; ++s) {
                const float az = frand(0.f, 6.2831853f), el = frand(-1.2f, 1.2f), sp = frand(13.f, 20.f);
                g_sparks.push_back({head, v3(std::cos(az) * std::cos(el) * sp, std::sin(az) * std::cos(el) * sp, std::sin(el) * sp), now, k.colour});
            }
            for (int s = 0; s < 4; ++s) puff(add(head, v3(frand(-5.f, 5.f), frand(-5.f, 5.f), frand(-4.f, 4.f))), 12, 0.25f);
            g_bursts.push_back({head, k.colour, now, 0});
        }
        if (t > rise + 0.1f) { g_rockets.erase(g_rockets.begin() + long(i)); continue; }
        ++i;
    }
    for (size_t i = 0; i < g_bursts.size();) {
        Burst& b = g_bursts[i];
        const float t = float(now - b.start);
        if (t > 1.6f) {
            g_bursts.erase(g_bursts.begin() + long(i));
            continue;
        }
        const float fade = 1.f - t / 1.6f;
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(b.at, int(b.colour >> 24), int((b.colour >> 16) & 0xFF), int((b.colour >> 8) & 0xFF), 95.f,
                                        150.f * fade * fade);
        const float ringAt[2] = {0.1f, 0.28f}, ringR[2] = {6.f, 11.f};
        const int ringN[2] = {8, 10};
        while (b.rings < 2 && t >= ringAt[b.rings]) {
            const int r = b.rings;
            for (int s = 0; s < ringN[r]; ++s) {
                const float az = frand(0.f, 6.2831853f), el = frand(-0.9f, 0.9f);
                puff(add(b.at, v3(std::cos(az) * std::cos(el) * ringR[r], std::sin(az) * std::cos(el) * ringR[r],
                                  std::sin(el) * ringR[r] - 1.5f * float(r))), 12, 0.12f);
            }
            ++b.rings;
        }
        ++i;
    }
    g_sparks.erase(std::remove_if(g_sparks.begin(), g_sparks.end(), [&](const Spark& s) { return now - s.start > 1.6; }), g_sparks.end());
    if (g_sparks.size() > 600) g_sparks.erase(g_sparks.begin(), g_sparks.begin() + long(g_sparks.size() - 600));
}

// Rocket trails and coloured sparks, drawn over the picture.
void drawFireworks(double now) {
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
    for (const Rocket& k : g_rockets) {
        const float t = float(now - k.start);
        if (t >= 1.4f) continue;
        const Vector3 head = add(k.base, v3(0, 0, std::min(1.f, t / 1.4f) * k.height));
        hitbox::drawLine3(ev(sub(head, v3(0, 0, 4.f))), ev(head), (k.colour & 0xFFFFFF00) | 0x90, 3.f);
    }
    for (const Spark& s : g_sparks) {
        const float t = float(now - s.start);
        const float drag = 1.f - std::min(0.7f, t * 0.45f);
        const Vector3 p = add(s.at, add(mul(s.vel, t * drag), v3(0, 0, -4.9f * t * t * 0.5f)));
        const Vector3 q = sub(p, mul(s.vel, 0.06f));
        const float fade = std::max(0.f, 1.f - t / 1.6f);
        const float d = std::max(5.f, len(sub(p, cam)));
        hitbox::drawLine3(ev(q), ev(p), (s.colour & 0xFFFFFF00) | uint32_t(fade * 255.f), std::clamp(700.f / d, 2.f, 7.f));
    }
}

}  // namespace
void strike(bool waypoint) {
    Vector3 at;
    if (!(waypoint ? waypointPoint(&at) : strikePoint(&at))) return util::notify(waypoint ? "Set a waypoint first" : "Look at the ground where it should hit");
    if (g_orbitals.size() < 8) g_orbitals.push_back({at, g_now, 0, 0.0, 0});
}
void launch() { launchAll(g_now); }
bool* fireworks() { return &g_fireworks; }
bool* sparks() { return &g_glow; }
void tick(double now) {
    g_now = now;
    if (!g_fireworks && g_orbitals.empty() && g_rockets.empty() && g_bursts.empty() && g_sparks.empty() && g_loose.empty()) return;
    if (!game::exists(game::me())) return;
    tickLoose(now);
    if (g_keepSafe) {  // a blast of yours about to land near you: you can't be hurt or knocked down meanwhile
        const Vector3 me = game::coords(game::me());
        for (const Orbital& o : g_orbitals)
            if (len(sub(o.at, me)) < 50.f) { strength::guardFor(1200); break; }
    }
    tickOrbitals(now);
    tickFireworks(now);
    if (ui::hidden()) return;
    drawOrbitals(now);
    if (g_glow) drawFireworks(now);
}
void stop() {
    g_fireworks = false;
    g_orbitals.clear();
    g_rockets.clear();
    g_sparks.clear();
    g_bursts.clear();
    g_loose.clear();
}
}  // namespace show
