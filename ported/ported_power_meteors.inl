// Real meteors: burning rocks out of the sky. #included by ported_power.cpp, which names where they come from.
namespace meteors {
double g_now = 0;
float frand(float a, float b) { return a + (b - a) * float(rand()) / float(RAND_MAX); }
float len2d(Vector3 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
float groundAt(float x, float y, float hint) {
    float z = 0;
    if (game::groundZ(v3(x, y, hint + 50.f), &z) && std::fabs(z - hint) < 120.f) return z;
    return hint - 1.0f;  // unknown ground (not streamed): about your feet
}
void boom(Vector3 at, int type, float size, bool audible, float shake, bool harmful = true) {
    FIRE::ADD_EXPLOSION(at, type, harmful ? size : 0.f, audible ? TRUE : FALSE, FALSE, shake);
}
// A visual-only puff (no damage, no sound): trails, funnels and sparks.
void puff(Vector3 at, int type, float size) { FIRE::ADD_EXPLOSION(at, type, size, FALSE, FALSE, 0.f); }

// The centre of the screen, as a point in the world (what you aim at), up to 300 m.
bool aimPoint(Vector3* out) {
    const Vector3 from = CAM::GET_FINAL_RENDERED_CAM_COORD();
    return ray(from, add(from, mul(game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2)), 300.f)), -1, game::me(), nullptr, out);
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

// ---- props: rocks and stones from the game's own map, spawned and moved here -----------------------------
// The game's object models have no known names, only 64-bit keys. These were found in game (2026-12-08, Mount
// Kalaga, with the lab's objscan and objrow) and load anywhere on the map. A prop is created on the job fiber
// (making one waits for the game), frozen with its collision off, and moved every frame from tick.
constexpr uint64_t kBoulder = 0xF06F52240DD65668ull;    // grey boulder, 3.4 x 3.2 x 2.6 m
constexpr uint64_t kRock = 0x67C2B2AEF843637Aull;       // rock, 1.9 x 2.1 x 1.4 m
constexpr uint64_t kRockSmall = 0xC7B89D52D6468238ull;  // rock, 1.7 x 1.6 x 1.1 m
constexpr uint64_t kSlab = 0x7B353D7B208D714Bull;       // flat rock, 2.2 x 2.3 x 1.0 m
struct PropReq { int id; uint64_t model; Vector3 at; bool fire; };
std::vector<PropReq> g_propQueue;
std::map<int, Object> g_propReady;  // id -> its object (an invalid one: the game refused it)
std::set<int> g_propDropped;        // ids given up while their job was under way
std::vector<Object> g_props;        // every prop alive, so reset() removes them all
int g_nextPropId = 1, g_propGen = 0;
bool g_propJob = false, g_propFailTold = false;

// Nothing stays hanging in the sky when the plugin is loaded anew: clearProps() runs before it goes (ported_power.cpp, letGo).
int requestProp(uint64_t model, Vector3 at, bool fire) {
    const int id = g_nextPropId++;
    g_propQueue.push_back({id, model, at, fire});
    return id;
}
void removeProp(Object& o) {
    if (game::exists(o)) {
        FIRE::STOP_ENTITY_FIRE(o, FALSE, FALSE);
        game::deleteEntity(o);
    }
    if (o.valid()) g_props.erase(std::remove(g_props.begin(), g_props.end(), o), g_props.end());
    o = Object{};
}
// 0: not made yet; 1: *out is the prop (now the caller's); -1: the game refused it.
int takeProp(int id, Object* out) {
    auto it = g_propReady.find(id);
    if (it == g_propReady.end()) return 0;
    *out = it->second;
    g_propReady.erase(it);
    return game::exists(*out) ? 1 : -1;
}
void dropProp(int& id) {
    if (!id) return;
    Object o;
    const int r = takeProp(id, &o);
    if (r == 1) {
        removeProp(o);
    } else if (r == 0) {
        auto q = std::find_if(g_propQueue.begin(), g_propQueue.end(), [&](const PropReq& p) { return p.id == id; });
        if (q != g_propQueue.end()) g_propQueue.erase(q);
        else g_propDropped.insert(id);  // its job is under way: the job deletes it
    }
    id = 0;
}
// Hands this frame's requests to one job (they're made one after another, a few frames each).
void pumpProps() {
    if (g_propJob || g_propQueue.empty()) return;
    std::vector<PropReq> batch;
    batch.swap(g_propQueue);
    g_propJob = true;
    const int gen = g_propGen;
    const bool taken = jobs::post("Meteors", [batch, gen] {
        for (const PropReq& r : batch) {
            const bool wanted = gen == g_propGen && !g_propDropped.count(r.id);
            Object o;
            const bool ok = wanted && game::loadModel(r.model, 3000) && game::createObject(r.model, r.at, &o) && game::exists(o);
            if (ok) {
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o, TRUE, TRUE);
                ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
                ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
                ENTITY::SET_ENTITY_LOD_DIST(o, 1500);  // seen from far away as it comes in
                if (r.fire) FIRE::START_ENTITY_FIRE(o, 1.0f, 0, 0);
            } else if (wanted && !g_propFailTold) {
                g_propFailTold = true;
                util::log("ported_power: rock 0x%016llX wasn't created (effects go on without it)", (unsigned long long)r.model);
            }
            if (gen != g_propGen || g_propDropped.count(r.id)) {  // given up meanwhile
                g_propDropped.erase(r.id);
                if (ok) {
                    FIRE::STOP_ENTITY_FIRE(o, FALSE, FALSE);
                    game::deleteEntity(o);
                }
                continue;
            }
            if (ok) {
                g_props.push_back(o);
            }
            g_propReady[r.id] = ok ? o : Object{};
        }
        g_propJob = false;
    });
    if (!taken) g_propJob = false;
}
void clearProps() {
    ++g_propGen;  // a job under way deletes what it still makes
    g_propQueue.clear();
    g_propDropped.clear();
    g_propReady.clear();  // all of them are in g_props too
    for (Object& o : g_props)
        if (game::exists(o)) {
            FIRE::STOP_ENTITY_FIRE(o, FALSE, FALSE);
            game::deleteEntity(o);
        }
    g_props.clear();
}
// Move a prop; rot in degrees (the game wants radians in this build: game::rotIsDegrees).
void placeProp(const Object& o, Vector3 at, Vector3 rotDeg) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, at, FALSE, FALSE, FALSE, 0.f);
    const float k = game::rotIsDegrees() ? 1.f : 0.01745329252f;
    ENTITY::SET_ENTITY_ROTATION(o, v3(rotDeg.x * k, rotDeg.y * k, rotDeg.z * k), 2, FALSE);
}
Vector3 randomSpin(float most) { return v3(frand(-most, most), frand(-most, most), frand(-most, most)); }
// How far below the ground a prop's origin goes so that `buried` of its height is underground (its bottom is origin + mn.z).
float sinkFor(uint64_t model, float buried) {
    alignas(16) float mn[8] = {}, mx[8] = {};
    nativeInit(0x2FAB58182347222Aull);  // GET_MODEL_DIMENSIONS, asked with the whole 64-bit key
    nativePush64(model);
    nativePush64(reinterpret_cast<uint64_t>(mn));
    nativePush64(reinterpret_cast<uint64_t>(mx));
    nativeCall();
    if (!(mx[2] > mn[2]) || mx[2] - mn[2] > 20.f) return 0.5f;
    return mn[2] + buried * (mx[2] - mn[2]);
}

// Rocks left in their craters (Rocks Stay After Impact): their fire goes out after 6 s (every fire uses the game's
// particle systems, of which there are only 512), and they're removed after 30 s, the last 12 kept.
struct Debris { Object o; double until, fireOut; };
std::vector<Debris> g_debris;
void tickDebris(double now) {
    for (size_t i = 0; i < g_debris.size();) {
        Debris& d = g_debris[i];
        if (now > d.until || g_debris.size() > 12 || !game::exists(d.o)) {
            removeProp(d.o);
            g_debris.erase(g_debris.begin() + long(i));
            continue;
        }
        if (d.fireOut > 0 && now > d.fireOut) {
            FIRE::STOP_ENTITY_FIRE(d.o, FALSE, FALSE);
            d.fireOut = 0;
        }
        ++i;
    }
}

bool probe(Vector3 a, Vector3 b, Vector3* hitAt) { return ray(a, b, -1, game::me(), nullptr, hitAt); }

// ---- meteors ------------------------------------------------------------------------------------------
bool& g_shower = *::sandbox::nocatMeteor();  // the switch on both pages
int g_rate = 2;          // per minute, by kRates
int g_area = 120;        // m around you
int g_safe = 2;          // by kSafe: how close to you they may land
int g_size = 1;          // 0 small, 1 large, 2 huge
bool g_hurt = true, g_trail = true, g_glow = true, g_shake = true, g_fires = false, g_rocksStay = true;
bool g_keepSafe = true;  // your own strikes can't hurt you or knock you down
const std::vector<std::string> kRateNames = {"6 a Minute", "15 a Minute", "30 a Minute", "60 a Minute", "120 a Minute"};
const float kRates[] = {6.f, 15.f, 30.f, 60.f, 120.f};
const std::vector<std::string> kSafeNames = {"None", "10 m", "25 m", "50 m"};
const float kSafe[] = {0.f, 10.f, 25.f, 50.f};
const std::vector<std::string> kSizeNames = {"Small", "Large", "Huge"};

struct Meteor {
    Vector3 from, to, dir, head, last;
    float speed, flight;  // m/s, seconds
    double start, nextTrail, nextSmoke;  // seconds; the trail's next fireball and smoke, in metres travelled
    int size;
    bool harmful;
    int rocks = 0;       // the first is the meteor; a huge one has three more flying with it
    int req[4] = {};     // prop requests not yet answered
    Object rock[4];
    uint64_t model[4] = {};
    Vector3 off[4], rot[4], spin[4];  // place relative to the head; degrees; degrees a second
};
std::vector<Meteor> g_meteors;
double g_nextMeteor = 0;
int g_trailBudget = 0;  // trail puffs still allowed this frame
int g_meteorCount = 0;

// A meteor onto `target`. They come in shallow (20-32 degrees below the horizon) from 230-290 m away, so they
// streak across your view rather than drop out of the sky above the screen. `inView`: it comes from beyond the
// target, as seen from the camera, so the whole flight is in front of you. Each one is a real rock from the
// game's map, burning, that moves along the path every frame.
void launchMeteor(Vector3 target, int size, bool harmful, double now, float delay = 0.f, bool inView = false) {
    if (g_meteors.size() >= 40) return;
    float az = frand(0.f, 6.2831853f);
    if (inView) {
        const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
        // From beyond the target and off to one side, so it crosses your view with its tail showing.
        const float side = (rand() % 2 ? 1.f : -1.f) * frand(0.45f, 1.0f);
        az = std::atan2(target.y - cam.y, target.x - cam.x) + side;
    }
    const float flat = frand(1.6f, 2.8f);  // horizontal metres per metre of fall
    const float path = frand(230.f, 290.f);
    const Vector3 dir = unit(v3(-std::cos(az) * flat, -std::sin(az) * flat, -1.f));  // from the az side, travelling away from it
    Meteor m;
    m.to = target;
    m.from = sub(target, mul(dir, path));
    m.head = m.last = m.from;
    m.dir = dir;
    m.speed = frand(70.f, 90.f);  // slow enough to watch the rock come in
    m.flight = path / m.speed;
    m.start = now + delay;
    m.nextTrail = m.nextSmoke = 0.0;  // metres travelled
    m.size = std::clamp(size, 0, 2);
    m.harmful = harmful;
    const Vector3 side = unit(v3(-dir.y, dir.x, 0.f)), up = v3(0, 0, 1);
    m.rocks = m.size == 2 ? 4 : 1;
    m.model[0] = m.size == 0 ? kRock : kBoulder;
    m.model[1] = kRock;
    m.model[2] = kRockSmall;
    m.model[3] = kSlab;
    m.off[1] = add(add(mul(side, 4.5f), mul(up, 1.0f)), mul(dir, -3.0f));
    m.off[2] = add(add(mul(side, -4.0f), mul(up, -0.5f)), mul(dir, -4.5f));
    m.off[3] = add(add(mul(side, 0.8f), mul(up, 3.0f)), mul(dir, -6.0f));
    for (int k = 0; k < m.rocks; ++k) {
        m.rot[k] = v3(frand(0.f, 360.f), frand(0.f, 360.f), frand(0.f, 360.f));
        m.spin[k] = randomSpin(k == 0 ? 160.f : 260.f);
        m.req[k] = requestProp(m.model[k], add(m.from, m.off[k]), k == 0);  // escorts: smoking rocks, no fire of their own
    }
    g_meteors.push_back(m);
    ++g_meteorCount;
    nocat::powershare::event(nocat::powershare::kMeteor, m.from, int(dir.x * 10000.f), int(dir.y * 10000.f), int(dir.z * 10000.f), int(m.speed * 10.f), m.size | int(path * 10.f) << 2, m.start);
}

void impact(Meteor& m, double now) {
    const Vector3 p = m.to;
    const float shake = g_shake ? (m.size == 2 ? 1.2f : m.size == 1 ? 0.6f : 0.25f) : 0.f;
    // Types seen in game (2026-12-08): 4 a big rocket fireball, 7 a car bomb's blast with flying debris and sparks;
    // 2 and 8 hardly show.
    switch (m.size) {
        case 0: boom(p, 4, 0.7f, true, shake, m.harmful); break;
        case 1:
            boom(p, 7, 1.4f, true, shake, m.harmful);
            puff(add(p, v3(0, 0, 1.5f)), 4, 0.5f);
            break;
        default:
            boom(p, 7, 2.4f, true, shake, m.harmful);
            for (int i = 0; i < 6; ++i) {
                const float a = float(i) * 1.0472f + frand(0.f, 0.4f), r = frand(5.f, 9.f);
                boom(add(p, v3(std::cos(a) * r, std::sin(a) * r, 0.5f)), 4, 1.0f, i % 2 == 0, 0.f, m.harmful);
            }
            break;
    }
    if (g_fires && m.harmful) FIRE::START_SCRIPT_FIRE(p, 25.0f, 0, 1.0f, 0);
    // The rocks: into the crater (and scattered round it), or gone in the blast.
    const Vector3 me = game::coords(game::me());
    for (int k = 0; k < m.rocks; ++k) {
        dropProp(m.req[k]);
        if (!game::exists(m.rock[k])) continue;
        Vector3 at = p;
        if (k > 0) {  // a huge meteor's escorts land round the crater, where they flew beside it
            at.x += m.off[k].x;
            at.y += m.off[k].y;
            at.z = groundAt(at.x, at.y, p.z);
        }
        if (g_rocksStay && len2d(sub(at, me)) > 4.5f) {
            at.z -= sinkFor(m.model[k], 0.3f);
            placeProp(m.rock[k], at, m.rot[k]);
            ENTITY::SET_ENTITY_COLLISION(m.rock[k], TRUE, TRUE, FALSE);
            if (!m.harmful) FIRE::STOP_ENTITY_FIRE(m.rock[k], FALSE, FALSE);
            g_debris.push_back({m.rock[k], now + 30.0, m.harmful ? now + 6.0 : 0.0});
            m.rock[k] = Object{};
        } else {
            removeProp(m.rock[k]);
        }
    }
}

Vector3 meteorTarget() {
    const Vector3 me = game::coords(game::me());
    const float safe = kSafe[std::clamp(g_safe, 0, 3)];
    const float area = std::max(float(g_area), safe + 15.f);
    for (int tries = 0; tries < 8; ++tries) {
        const float a = frand(0.f, 6.2831853f), r = std::sqrt(frand(0.f, 1.f)) * area;
        if (r < safe) continue;
        const float x = me.x + std::cos(a) * r, y = me.y + std::sin(a) * r;
        return v3(x, y, groundAt(x, y, me.z));
    }
    const float a = frand(0.f, 6.2831853f), r = safe + 5.f;
    const float x = me.x + std::cos(a) * r, y = me.y + std::sin(a) * r;
    return v3(x, y, groundAt(x, y, me.z));
}

void tickMeteors(double now, float dt) {
    g_trailBudget = 4;
    if (g_shower && game::exists(game::me())) {
        if (g_nextMeteor == 0) g_nextMeteor = now + 0.5;
        if (now >= g_nextMeteor) {
            launchMeteor(meteorTarget(), g_size, g_hurt, now, 0.f, rand() % 10 < 6);
            const float mean = 60.f / kRates[std::clamp(g_rate, 0, 4)];
            g_nextMeteor = now + mean * frand(0.4f, 1.6f);
        }
    } else {
        g_nextMeteor = 0;
    }
    for (size_t i = 0; i < g_meteors.size();) {
        Meteor& m = g_meteors[i];
        for (int k = 0; k < m.rocks; ++k) {  // rocks arriving from the job
            if (!m.req[k]) continue;
            Object o;
            const int r = takeProp(m.req[k], &o);
            if (r == 0) continue;
            m.req[k] = 0;
            if (r == 1) {
                m.rock[k] = o;
                placeProp(o, add(m.head, m.off[k]), m.rot[k]);
            }
        }
        if (now < m.start) { ++i; continue; }
        const float t = float(now - m.start);
        m.head = add(m.from, mul(m.dir, m.speed * std::min(t, m.flight)));
        // Something in the way before the target (a building, a tree, a hill, a car): it hits that instead.
        Vector3 hitAt;
        bool hit = t >= m.flight;
        if (!hit && len(sub(m.head, m.to)) > 4.f && probe(m.last, add(m.head, mul(m.dir, 1.5f)), &hitAt)) {
            m.to = hitAt;
            hit = true;
        }
        if (hit) {
            impact(m, now);
            g_meteors.erase(g_meteors.begin() + long(i));
            continue;
        }
        m.last = m.head;
        for (int k = 0; k < m.rocks; ++k) {
            if (!game::exists(m.rock[k])) continue;
            m.rot[k] = add(m.rot[k], mul(m.spin[k], dt));
            placeProp(m.rock[k], add(m.head, m.off[k]), m.rot[k]);
        }
        // Its glow: a light just behind the rock, on the rock's back and on everything below it as it comes in.
        if (g_glow) {
            const float range = m.size == 2 ? 45.f : m.size == 1 ? 34.f : 24.f;
            GRAPHICS::DRAW_LIGHT_WITH_RANGE(sub(m.head, mul(m.dir, 3.f)), 255, 120, 40, range, m.size == 2 ? 40.f : 28.f);
        }
        // The trail (in the world, so it records): a fireball every few metres right behind the rock, and smoke
        // further back. At most a few new fireballs a frame across all meteors, so a storm can't use up the game's
        // explosions and leave impacts without their blasts.
        const float above = m.head.z - m.to.z;
        const float travelled = m.speed * t;
        if (g_trail && above > 8.f && travelled >= m.nextTrail && g_trailBudget > 0) {
            // A touch ahead of the rock's centre: by the time the fireball shows, the rock is in it.
            puff(add(m.head, mul(m.dir, 0.6f)), 0, m.size == 2 ? 0.42f : m.size == 1 ? 0.32f : 0.22f);
            m.nextTrail = travelled + (m.size == 2 ? 3.2f : 4.0f);
            --g_trailBudget;
        }
        if (g_trail && above > 14.f && travelled >= m.nextSmoke && g_trailBudget > 0) {
            puff(sub(m.head, mul(m.dir, 8.f)), 14, m.size == 2 ? 0.5f : 0.35f);
            m.nextSmoke = travelled + 12.f;
            --g_trailBudget;
        }
        ++i;
    }
}

// ---- strikes from the menu ------------------------------------------------------------------------------
void meteorOn(const char* what, bool (*where)(Vector3*), int count, float spread) {
    Vector3 at;
    if (!where(&at)) return util::notify(where == waypointPoint ? "Set a waypoint first" : "Look at the ground where it should hit");
    for (int i = 0; i < count; ++i) {
        Vector3 p = at;
        if (i > 0) {
            const float a = frand(0.f, 6.2831853f), r = std::sqrt(frand(0.f, 1.f)) * spread;
            p.x += std::cos(a) * r;
            p.y += std::sin(a) * r;
            p.z = groundAt(p.x, p.y, at.z);
        }
        launchMeteor(p, i == 0 ? std::max(g_size, 1) : g_size, g_hurt, g_now, i == 0 ? 0.f : frand(0.2f, 4.f), true);
    }
    util::notify("%s incoming", what);
}

// ---- Keep Me Safe: while one comes down near you, you can't be hurt or knocked over ----
double g_safeUntil = 0;
Ped g_safeMe;
void safeOff() {
    if (g_safeMe.valid() && game::exists(g_safeMe)) {
        if (!player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(g_safeMe, FALSE);
        if (!player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(g_safeMe, TRUE);
    }
    g_safeMe = Ped{};
}
void safeTick(const Ped& me, double now) {
    if (g_keepSafe) {
        const Vector3 at = game::coords(me);
        for (const Meteor& m : g_meteors)
            if ((now + 0.6 >= m.start + m.flight && len(sub(m.to, at)) < 45.f) || (now >= m.start && len(sub(m.head, at)) < 50.f)) g_safeUntil = now + 1.2;
    }
    if (g_safeMe.valid() && (now > g_safeUntil || !(g_safeMe == me))) safeOff();
    if (now <= g_safeUntil && !g_safeMe.valid()) {
        g_safeMe = me;
        ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE);
        PED::SET_PED_CAN_RAGDOLL(me, FALSE);
    }
}
void tick(const Ped& me, double now, float dt) {
    g_now = now;
    if (!g_shower && g_meteors.empty() && g_debris.empty() && g_propQueue.empty() && !g_safeMe.valid()) { g_nextMeteor = 0; return; }
    safeTick(me, now);
    tickMeteors(now, dt);
    tickDebris(now);
    pumpProps();
}
void back() {
    g_meteors.clear();
    g_debris.clear();
    clearProps();
    safeOff();
    g_safeUntil = g_nextMeteor = 0;
}
}  // namespace meteors
