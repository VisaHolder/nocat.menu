// What the rescue makes and looks at: its people and vehicles, roads, landing places. Part of ported_rescue.cpp (RealDeath, src/world).
constexpr float kPi = 3.14159265f;
void say(const std::string& s) { util::log("rescue: %s", s.c_str()); }
Vector3 at(const Entity& e) { return game::coords(e); }
float dist(const Vector3& a, const Vector3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
float headingTo(const Vector3& from, const Vector3& to) { return std::atan2(from.x - to.x, to.y - from.y); }
Vector3 beside(const Vector3& from, float heading, float right, float forward, float up = 0) {
    const float s = std::sin(heading), c = std::cos(heading);
    return game::vec(from.x + c * right - s * forward, from.y + s * right + c * forward, from.z + up);
}
bool dead(const Entity& e) { return yes(ENTITY::IS_ENTITY_DEAD(e)); }
bool seated(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
float speed(const Entity& e) { return ENTITY::GET_ENTITY_SPEED(e); }
bool inView(const Entity& e) { return yes(ENTITY::IS_ENTITY_ON_SCREEN(e)) && !yes(ENTITY::IS_ENTITY_OCCLUDED(e)); }
int seats(const Vehicle& v) { const int n = vh::invoke<int>(0x00C5E83C65A878C9ull, game::modelOf(v)); return n > 0 && n < 32 ? n : 4; }
float behindCamera() { const Vector3 f = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)); return std::atan2(f.x, -f.y); }
void place(const Entity& e, const Vector3& to, float heading) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, to, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(e, heading);
}

// ---- people and vehicles: made by the menu's worker, watched here until each is gone ----
struct Thing { uint32_t id = 0; bool car = false, prop = false, here = false, unwanted = false; uint64_t model = 0, since = 0; Entity e; };
std::vector<Thing> g_things;
std::vector<Entity> g_made;  // everything made since the last call for help (the lab counts what is left)
uint32_t g_lastId = 0;
Thing* thing(uint32_t id) { for (Thing& t : g_things) if (t.id == id) return &t; return nullptr; }
void drop(uint32_t id) { g_things.erase(std::remove_if(g_things.begin(), g_things.end(), [id](const Thing& t) { return t.id == id; }), g_things.end()); }
Entity entity(uint32_t id) { const Thing* t = thing(id); return t && t->here && !t->unwanted ? t->e : Entity{}; }
bool coming(uint32_t id) { const Thing* t = thing(id); return t && !t->here && !t->unwanted; }
void unwant(uint32_t id) { if (Thing* t = thing(id)) t->unwanted = true, t->since = g_now; }
void make(uint32_t id, Vector3 where, float heading) {  // worker fiber: it waits
    const Thing* t = thing(id);
    if (!t) return;
    if (t->unwanted) return drop(id);
    const uint64_t model = t->model;
    const bool car = t->car, prop = t->prop;
    bool ok = game::loadModel(model, 8000);
    Entity e;
    if (t = thing(id); ok && t && !t->unwanted) {
        if (prop) { Object o; ok = game::createObject(model, where, &o) && game::exists(o); e = o; if (ok) ENTITY::SET_ENTITY_HEADING(e, heading); }
        else ok = (car ? game::createVehicle(model, where, heading, &e) : game::createHelperPed(model, where, heading, &e)) && game::exists(e);
    }
    game::releaseModel(model);
    if (e.valid() && g_made.size() < 64) g_made.push_back(e);
    Thing* now = thing(id);
    if (!ok || !now || now->unwanted) {
        if (e.valid()) modes::gone(e);
        if (!ok) say(util::fmt("a %s didn't arrive", car ? "vehicle" : prop ? "stretcher" : "person"));
        return drop(id);
    }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    now->e = e;
    now->here = true;
    now->since = g_now;
}
uint32_t spawn(bool car, uint64_t model, const Vector3& where, float heading, bool prop = false) {  // 0: refused
    if (!game::modelValid(model)) { say(util::fmt("the game doesn't know this %s", car ? "vehicle" : prop ? "stretcher" : "person")); return 0; }
    Thing t;
    t.id = ++g_lastId;
    t.car = car;
    t.prop = prop;
    t.model = model;
    t.since = g_now;
    g_things.push_back(t);
    const uint32_t id = t.id;
    if (!jobs::post(car ? "Calling help" : prop ? "Fetching the stretcher" : "Calling the medics", [id, where, heading] { make(id, where, heading); })) { drop(id); return 0; }
    return id;
}
bool occupied(const Vehicle& v) {
    for (int s = -1; s < 8; ++s) if (Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s)).valid()) return true;
    return false;
}
void thingsTick() {
    for (size_t i = g_things.size(); i-- > 0;) {
        Thing& t = g_things[i];
        if (!t.here) {
            if (!t.unwanted && g_now - t.since > 30000) t.unwanted = true, say("nothing came in 30 s");  // its job takes it out
            continue;
        }
        const bool there = game::exists(t.e);
        if (there && !t.unwanted) continue;
        if (there && t.car && (t.e == game::vehicle() || (occupied(t.e) && g_now - t.since < 3000))) continue;  // whoever sits in it first
        if (there) modes::gone(t.e);
        g_things.erase(g_things.begin() + long(i));
    }
}
void allNow() {  // the menu goes away: nothing can wait
    for (int pass = 0; pass < 2; ++pass)
        for (Thing& t : g_things) {
            if (!t.here || t.car != (pass == 1) || !game::exists(t.e)) continue;
            Entity e = t.e;
            if (t.e == game::vehicle() || !game::deleteEntity(e)) { e = t.e; ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&e)); }
        }
    g_things.clear();
}

struct Bounds { Vector3 low{}, high{}; };
bool bounds(const Entity& e, Bounds* b) {  // false: not known, or nothing sane
    alignas(16) float lo[8] = {}, hi[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, game::modelOf(e), reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));
    for (int i = 0; i < 3; ++i) if (!(hi[i] - lo[i] >= 0.05f && hi[i] - lo[i] <= 40.f)) return false;
    b->low = game::vec(lo[0], lo[1], lo[2]);
    b->high = game::vec(hi[0], hi[1], hi[2]);
    return true;
}

// ---- the mark on the map ----
struct Mark {
    int blip = 0;
    Vector3 was{};
    void show(const Vector3& p) {
        if (blip && dist(was, p) < 0.5f) return;
        if (blip) HUD::SET_BLIP_COORDS(blip, p);
        else blip = MAP::BLIP_ADD_FOR_COORDS(0x1857A152u, p);
        was = p;
    }
    void hide() {
        if (!blip) return;
        alignas(16) int cell[4] = {blip};
        HUD::REMOVE_BLIP(reinterpret_cast<Any>(cell));
        blip = 0;
    }
};

// ---- roads ----
struct Road { bool ok = false; Vector3 p{}; float heading = 0; };
Road road(const float* p, const float* h) {
    Road r;
    r.ok = std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]) && std::isfinite(h[0]);
    r.p = game::vec(p[0], p[1], p[2]);
    r.heading = h[0];
    return r;
}
Road roadTowards(const Vector3& from, const Vector3& to) {
    alignas(16) float p[4] = {}, h[4] = {};
    if (!yes(vh::invoke<BOOL>(0x9F9D0EB5D053DCA5ull, from, to, 1, reinterpret_cast<Any>(p), reinterpret_cast<Any>(h), uint64_t(0), 1))) return Road{};
    return road(p, h);
}
Road nearestRoad(const Vector3& to) {
    alignas(16) float p[4] = {}, h[4] = {};
    if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(to, reinterpret_cast<Any>(p), reinterpret_cast<Any>(h), 1, 3.0f, FALSE))) return Road{};
    return road(p, h);
}
bool roadWithin(const Vector3& from, float within) {
    for (int i = -1; i < 8; ++i) {
        const Road r = roadTowards(i < 0 ? from : beside(from, float(i) * kPi / 4, 0, within * 0.7f), from);
        if (r.ok && std::fabs(r.p.z - from.z) <= 20.f && flat(r.p, from) <= within) return true;
    }
    return false;
}
Road hiddenRoad(const Vector3& around, float away, float highest, bool onlyBehind = false) {  // behind your camera first
    constexpr float step = kPi / 8;
    const float behind = behindCamera();
    const auto search = [&](int first, int last) {
        Road spare;
        for (const float reach : {away, away * 1.25f, away * 0.8f})
            for (int i = first; i < last; ++i) {
                Road r = roadTowards(beside(around, behind + float((i + 1) / 2) * (i % 2 ? step : -step), 0, reach), around);
                if (!r.ok || std::fabs(r.p.z - around.z) > highest) continue;
                const float real = flat(r.p, around);
                if (real < away * 0.6f || real > away * 1.8f) continue;
                const float facing = std::cos(r.heading - headingTo(r.p, around));
                if (facing > 0.5f) return r;
                if (facing < 0) r.heading += kPi;
                if (!spare.ok) spare = r;
            }
        return spare;
    };
    const Road r = search(0, 8);
    return r.ok || onlyBehind ? r : search(8, 16);
}

// ---- where a helicopter can land ----
int g_noAnswer = 0;  // questions the game left open
bool ray(const Vector3& from, const Vector3& to, bool* hit, Vector3* end) {  // false: the game didn't answer
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, Entity{}, 4);
    alignas(16) uint64_t did[2] = {}, normal[2] = {}, ent[2] = {};
    alignas(16) float e[4] = {};
    if (!h || vh::invoke<uint32_t>(0xAEF704E212175383ull, h, did, e, normal, ent, FALSE) != 2) { ++g_noAnswer; return false; }
    *hit = (did[0] & 0xFF) != 0;
    *end = game::vec(e[0], e[1], e[2]);
    return true;
}
bool below(const Vector3& p, float* z) {
    bool hit = false;
    Vector3 end;
    if (!ray(game::vec(p.x, p.y, p.z + 40.f), game::vec(p.x, p.y, p.z - 12.f), &hit, &end) || !hit) return false;
    *z = end.z;
    return true;
}
bool freeBetween(const Vector3& from, const Vector3& to) { bool hit = false; Vector3 end; return ray(from, to, &hit, &end) && !hit; }
int judge(Vector3& spot, float highest) {  // 0 fine, 1 too high or low, 2 water, 3 something in the way
    constexpr float skids = 3, rotor = 8, underSkids = 0.5f, underRotor = 1.4f, waist = 1.5f;
    float z = 0;
    if (!below(spot, &z) || std::fabs(z - spot.z) > highest) return 1;
    spot.z = z;
    if (!modes::dry(spot, z)) return 2;
    const auto even = [&](const Vector3& p, float bump) { float b = 0; return below(p, &b) && std::fabs(b - spot.z) < bump; };
    for (int i = 0; i < 8; ++i) {
        const float turn = float(i) * kPi / 4;
        const Vector3 tip = beside(spot, turn, 0, rotor);
        if (!even(beside(spot, turn, 0, skids), underSkids) || !even(tip, underRotor) ||
            !freeBetween(game::vec(spot.x, spot.y, spot.z + waist), game::vec(tip.x, tip.y, tip.z + underRotor + waist))) return 3;
    }
    return 0;
}
// Can someone walk there in a straight line: ground without a step or water, and nothing at knee or chest height. The last `spare` metres aren't looked at.
bool wayClear(const Vector3& from, const Vector3& to, float spare) {
    const float reach = flat(from, to), way = headingTo(from, to);
    bool hit = false;
    Vector3 end;
    float z = 0;
    for (float d = 0.8f; d <= reach - spare; d += 0.8f) {
        const Vector3 p = beside(from, way, 0, d);
        const float top = d < 1 ? from.z + 1.2f : z + 1.2f;
        if (!ray(game::vec(p.x, p.y, top), game::vec(p.x, p.y, top - 3.f), &hit, &end) || !hit) return false;
        if (d > 1 && (std::fabs(end.z - z) > 0.45f || !modes::dry(p, end.z))) return false;
        if (d > 1) {
            const Vector3 was = beside(from, way, 0, d - 0.8f);
            for (const float up : {0.5f, 1.3f}) if (!freeBetween(game::vec(was.x, was.y, z + up), game::vec(p.x, p.y, end.z + up))) return false;
        }
        z = end.z;
    }
    return true;
}
// One place a frame, so that the game answers every question; a place with a question left open is asked again. Close by first, then further off:
// a yard, a car park, a roof. Best is one the medics can walk to you from.
class LandingSearch {
public:
    void start(const Vector3& around) {
        *this = LandingSearch{};
        around_ = around;
        running = true;
    }
    void tick() {
        if (!running) return;
        constexpr float kAway[] = {16, 22, 28, 34, 40, 52, 66, 82, 100, 120};
        constexpr int kNear = 5, kTurns = 12, kAll = 10 * kTurns;
        ++frames_;
        if (!checkWay_ && ((at_ >= kNear * kTurns && fine_) || at_ >= kAll)) return end(first_, false);  // none with a clear way close by, or none at all
        const int before = g_noAnswer;
        if (checkWay_) {
            const bool way = wayClear(around_, spot_, 5.f);
            if (again(before)) return;
            checkWay_ = false;
            if (way) return end(spot_, true);
            if (!fine_++) first_ = spot_;
            if (fine_ >= 8) return end(first_, false);
            ++at_;
        } else {
            spot_ = beside(around_, float(at_ % kTurns) * kPi / 6, 0, kAway[at_ / kTurns]);
            const int g = judge(spot_, at_ < kNear * kTurns ? 6.f : 30.f);
            if (again(before)) return;
            ++seen_[g];
            if (!g && at_ >= kNear * kTurns) return end(spot_, false);
            if (!g) { checkWay_ = true; return; }
            ++at_;
        }
    }
    std::string told() const {
        return util::fmt("%d fine, %d too high or low, %d in water, %d blocked, %d not answered (%d questions open in all, %d frames)", seen_[0], seen_[1], seen_[2], seen_[3], silent_, open_, frames_);
    }
    bool running = false, found = false, way = false;
    Vector3 place{};

private:
    bool again(int before) {  // the game left a question open: the same place next frame, three times at most
        if (g_noAnswer == before) { tries_ = 0; return false; }
        open_ += g_noAnswer - before;
        if (++tries_ < 4) return true;
        tries_ = 0;
        ++silent_;
        if (std::exchange(checkWay_, false) && !fine_++) first_ = spot_;  // it can land there, only the way isn't known
        ++at_;
        return true;
    }
    void end(const Vector3& p, bool clear) {
        running = false;
        found = clear || seen_[0] > 0;
        way = clear;
        place = p;
    }
    Vector3 around_{}, spot_{}, first_{};
    int at_ = 0, fine_ = 0, seen_[4] = {}, silent_ = 0, open_ = 0, tries_ = 0, frames_ = 0;
    bool checkWay_ = false;
};
Vector3 hiddenSky(const Vector3& to, float away, float height) {
    const float behind = behindCamera();
    for (const float up : {height, height * 1.5f, height * 2})
        for (const float turn : {0.f, 0.5f, -0.5f, 1.f, -1.f}) {
            const Vector3 p = beside(to, behind + turn, 0, away, up);
            if (freeBetween(game::vec(to.x, to.y, to.z + height), p)) return p;
        }
    return beside(to, behind, 0, away, height * 2);
}

// ---- tasks ----
bool walkTo(const Ped& p, const Vector3& to, float pace) {
    struct alignas(16) { uint64_t before = 0; unsigned char task[0x88]{}; } walk;  // the game reads the place at an even 16
    const auto put = [&](size_t o, auto v) { std::memcpy(walk.task + o, &v, sizeof v); };
    constexpr float anyHeading = 40000.f;
    put(0x08, to.x); put(0x0C, to.y); put(0x10, to.z);
    put(0x18, pace);
    put(0x20, int32_t(-1));
    put(0x24, 1.f);
    put(0x2C, anyHeading);
    put(0x58, anyHeading);
    vh::invoke<void>(0xB1BB46ECEA2C5862ull, p, reinterpret_cast<Any>(&walk.task[0]));
    return true;
}
void calm(const Ped& p) {  // on your side, and nothing around scares them off
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    if (const Hash g = PED::GET_PED_RELATIONSHIP_GROUP_HASH(game::me())) {
        PED::SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH(p, g);
        PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, g);
    }
    if (!seated(p)) ENTITY::PLACE_ENTITY_ON_GROUND_PROPERLY(p, FALSE);
}
