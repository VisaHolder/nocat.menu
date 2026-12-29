// Zombie World: where they appear. Included by ported_zworld.cpp. One at a time on the menu's worker, each takes the game about half a second.
struct Look { uint64_t key; bool sick; std::string name; bool told = false, banned = false; int bare = 0; };  // sick: an ordinary person, made to look it
std::vector<Look> g_looks;
constexpr const char* kNotThese[] = {"nud", "beach", "swim", "bikini", "strip", "topless", "fkk", "body", "pool", "surf"};
std::vector<Entity> g_cars;                // left in the road, ours
constexpr const char* kWrecks[] = {"stanier", "primo", "asterope2", "emperor", "intruder", "blista2", "baller2", "granger", "bison", "minivan"};
constexpr size_t kMostCars = 6;
bool g_busy = false;
bool g_creating = false;  // the game makes one of ours this moment: it is there already, and nobody knows it yet
Ped g_making;  // not in a list yet: whoever ends it takes them away too
double g_pause = 0, g_carNext = 0, g_survNext = 0, g_roomsNext = 0;
int g_atStart = 0;  // how many the start has put in the street: the first ones near before you, the next farther on, the rest around
int g_fails = 0, g_herd = 0, g_herdLeft = 0;
Vector3 g_herdAt{}, g_lastAt{};
int g_arrive = 0;  // you came here in one jump: so many still to be put along the road
bool g_moveUp = false;                              // recycle wants some of those behind you before you
double g_fast = -1e9, g_hold = 0, g_arriveTill = 0;  // when you last went fast; until when the far ones wait to be put near you
void resetSpawn() { g_busy = false; g_pause = g_carNext = g_survNext = g_roomsNext = 0; g_fails = g_herd = g_herdLeft = g_atStart = 0; g_turn = 0; g_arrive = 0; g_moveUp = false; g_fast = -1e9; g_hold = g_arriveTill = 0; g_lastAt = Vector3{}; }

// Never "ag_beuz_m_01": a naked giant of more than two metres. The other two dress themselves at random, now and then in nothing: dressed() looks.
void loadLooks() {  // worker fiber: once, kept until it ends
    for (const char* name : {"ag_beuz_m_00", "ag_beuz_f_00"}) if (const uint64_t k = util::modelKey(name); game::loadModel(k, 4000)) g_looks.push_back({k, false, name});
    const int want = g_looks.empty() ? 6 : 2;  // people of the street: the survivors, and zombies only where neither of the two loads
    std::vector<const models::Model*> street;
    for (const models::Model& m : models::list(models::PEDS)) {
        if (m.state < 0 || !m.key || m.name.rfind("a_", 0) || (m.category != "Ambient Male" && m.category != "Ambient Female")) continue;
        if (std::any_of(std::begin(kNotThese), std::end(kNotThese), [&](const char* w) { return m.name.find(w) != std::string::npos; })) continue;
        street.push_back(&m);
    }
    for (int i = 0, got = 0; i < 12 && got < want && !street.empty(); ++i) {
        const size_t at = size_t(rand()) % street.size();
        const uint64_t key = street[at]->key;
        const std::string name = street[at]->name;
        if (game::loadModel(key, 1500)) g_looks.push_back({key, true, name}), ++got;
        street.erase(street.begin() + long(at));
    }
}
Look* lookOf(uint64_t key) { for (Look& l : g_looks) if (l.key == key) return &l; return nullptr; }
uint64_t pick(bool sick) {
    std::vector<uint64_t> k;
    for (const Look& l : g_looks) if (l.sick == sick && !l.banned) { k.push_back(l.key); if (l.name == "ag_beuz_m_00") k.push_back(l.key), k.push_back(l.key); }  // the one with the most faces
    if (k.empty()) for (const Look& l : g_looks) if (!l.banned) k.push_back(l.key);
    return k.empty() ? 0 : k[size_t(rand()) % k.size()];
}
// 1: something is worn on the legs. 0: nothing is. -1: the game doesn't say.
int dressed(const Ped& p, std::string* what) {
    std::vector<metaped::Worn> on_;
    if (!metaped::worn(p, &on_) || on_.empty()) return -1;
    int yes_ = 0;
    for (const metaped::Worn& w : on_) {
        const std::string n = metaped::name(w.cat);
        if (what) *what += (what->empty() ? "" : " ") + n;
        for (const char* k : {"pants", "shorts", "skirts", "dress", "costume", "cycling"}) if (const size_t l = strlen(k); n.size() >= l && !n.compare(n.size() - l, l, k)) yes_ = 1;
    }
    return yes_;
}
bool fits(const Ped& p, uint32_t epoch) {  // worker fiber: still out of sight. As tall as a person, and dressed
    Look* l = lookOf(game::modelOf(p));
    if (!l) return true;
    int ok = -1;
    std::string what;
    for (int i = 0; i < 12 && ok < 0; ++i) { WAIT(i ? 40 : 0); if (epoch != g_epoch || !game::exists(p)) return false; what.clear(); ok = dressed(p, &what); }
    l = lookOf(game::modelOf(p));
    if (!l) return false;
    const int head = PED::GET_PED_BONE_INDEX(p, int(util::joaat("skel_head")));
    const float up = head < 0 ? 0.f : vh::invoke<Vector3>(0xCB97E35A7D305AF1ull, p, head).z - game::coords(p).z;  // about 0.65 on a person; the giant 1 and more
    if (!l->told) l->told = true, util::log("zworld: %s %s: head %.2f m above its middle, wears: %s", l->sick ? "street person" : "zombie", l->name.c_str(), up, what.empty() ? "unknown" : what.c_str());
    if (up > 0.95f && up < 5.f) { l->banned = true; util::log("zworld: %s is too tall, not used", l->name.c_str()); return false; }
    if (ok == 1 || (ok < 0 && l->sick)) { l->bare = 0; return true; }
    ++g_count.bare;
    if (++l->bare == 12) l->banned = true, util::log("zworld: %s never comes dressed (last: %s), not used", l->name.c_str(), what.empty() ? "unknown" : what.c_str());
    return false;
}

// ---- in buildings ----
struct Room { int id = 0, want = 0; Vector3 at{}; std::vector<Vector3> floor; double tried = -1e9; float away = 0; };
std::vector<Room> g_rooms;
void roomsBack() { g_rooms.clear(); }
struct RoomPool { uint64_t data; uint32_t stride, room; uint64_t more[3], flags; uint32_t mask, pad; };  // where the interior natives look (extras_vision.cpp)
std::vector<Room> roomsNear(const Vector3& you, float within, size_t most) {
    std::vector<Room> out;
    uintptr_t at = 0;
    RoomPool p{};
    if (!base() || !peek(base() + 0x9E576C8, &at, sizeof at) || at < 0x10000 || !peek(at, &p, sizeof p)) return out;
    if (p.data < 0x10000 || p.flags < 0x10000 || !p.mask || p.stride < 0x138 || p.stride > 0x4000 || !p.room || p.room > 65536) return out;
    static std::vector<uint32_t> f;
    f.resize(p.room);
    if (!peek(p.flags, f.data(), f.size() * 4)) return out;
    for (uint32_t i = 0; i < p.room; ++i) {
        float v[4];
        if ((f[i] & p.mask) != p.mask || !peek(p.data + uint64_t(i) * p.stride + 0x20, v, sizeof v)) continue;
        if (!std::isfinite(v[0] + v[1] + v[2]) || (v[0] == 0.f && v[1] == 0.f)) continue;
        Room r;
        r.id = int(i << 8 | ((f[i] >> 24) & 0x7F)), r.at = game::vec(v[0], v[1], v[2]), r.away = game::dist(r.at, you);
        if (r.id > 0 && r.away <= within) out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const Room& a, const Room& b) { return a.away < b.away; });
    if (out.size() > most) out.resize(most);
    return out;
}
void roomsTick(double now, const Vector3& you) {
    if (now < g_roomsNext && g_roomsNext - now < 5.0) return;
    g_roomsNext = now + 2.0;
    for (const Room& r : roomsNear(you, 60.f, 4)) if (std::none_of(g_rooms.begin(), g_rooms.end(), [&](const Room& o) { return o.id == r.id; })) g_rooms.push_back(r);
    for (Room& r : g_rooms) r.away = game::dist(r.at, you);
    g_rooms.erase(std::remove_if(g_rooms.begin(), g_rooms.end(), [](const Room& r) { return r.away > 130.f; }), g_rooms.end());
    std::sort(g_rooms.begin(), g_rooms.end(), [](const Room& a, const Room& b) { return a.away < b.away; });
    if (g_rooms.size() > 12) g_rooms.resize(12);
}
bool floorUnder(const Vector3& from, float* z) {
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!yes(MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(from, reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)))) return false;
    *z = found[0];
    return std::isfinite(*z) && *z <= from.z && from.z - *z < 6.f;
}
int roomOf(const Vector3& floor) { return INTERIOR::GET_INTERIOR_FROM_COLLISION(game::vec(floor.x, floor.y, floor.z + 0.5f)); }
bool firstFloor(const Room& r, Vector3* out) {
    for (float side : {0.f, 1.5f, 3.f, 5.f}) for (int k = 0; k < (side > 0.f ? 8 : 1); ++k) for (float up : {1.5f, 3.5f, 0.3f}) {
        const float a = 0.7853982f * float(k);
        const Vector3 p = game::vec(r.at.x + std::cos(a) * side, r.at.y + std::sin(a) * side, r.at.z + up);
        float z = 0.f;
        if (!floorUnder(p, &z) || roomOf(game::vec(p.x, p.y, z)) == 0) continue;
        *out = game::vec(p.x, p.y, z);
        return true;
    }
    return false;
}
// The floor of it: points of the same height that see each other, from one the game says is inside. Nothing on a counter, in a wall or behind a shut door.
void readRoom(int id, uint32_t epoch) {  // worker fiber
    Room r;
    for (Room& o : g_rooms) if (o.id == id) { o.tried = util::now(); r = o; }
    if (!r.id) return;
    Vector3 first;
    if (g_you.room == id) { float z; const Vector3 p = game::coords(game::me()); if (!floorUnder(p, &z)) return; first = game::vec(p.x, p.y, z); }
    else if (!firstFloor(r, &first)) return;
    const int inside = roomOf(first);
    std::vector<Vector3> floor = {first};
    for (int i = 0; i < 96 && floor.size() < 20 && (i < 48 || floor.size() < 5); ++i) {  // a crowded shop: again with smaller steps
        const bool tight = i >= 48;
        if (i % 6 == 5) { WAIT(0); if (epoch != g_epoch) return; }
        const Vector3 from = floor[size_t(rand()) % floor.size()], p = ring(from, tight ? 0.9f : 1.8f, tight ? 3.f : 6.f);
        float z = 0.f;
        if (!floorUnder(game::vec(p.x, p.y, first.z + 1.3f), &z) || std::fabs(z - first.z) > 0.3f) continue;
        const Vector3 at = game::vec(p.x, p.y, z);
        if (roomOf(at) != inside || std::any_of(floor.begin(), floor.end(), [&](const Vector3& o) { return flat(o, at) < (tight ? 0.9f : 1.3f); })) continue;
        if (game::ray(game::vec(from.x, from.y, from.z + 0.6f), game::vec(at.x, at.y, at.z + 0.6f), Entity{}, true, nullptr, nullptr) != 0) continue;
        bool room = true;  // and an arm's length to every side
        for (int k = 0; k < 4 && room; ++k) room = game::ray(game::vec(at.x, at.y, at.z + 0.9f), game::vec(at.x + (k == 0 ? 0.45f : k == 1 ? -0.45f : 0.f), at.y + (k == 2 ? 0.45f : k == 3 ? -0.45f : 0.f), at.z + 0.9f), Entity{}, true, nullptr, nullptr) == 0;
        if (room) floor.push_back(at);
    }
    for (Room& o : g_rooms) if (o.id == id) {
        o.want = floor.size() < 3 ? int(floor.size()) : std::clamp(int(floor.size()) / 3, 2, 6);
        o.floor = floor;
    }
}
const Vector3* roomSpot(int room) {
    for (const Room& r : g_rooms) if (r.id == room && !r.floor.empty()) return &r.floor[size_t(rand()) % r.floor.size()];
    return nullptr;
}
int inRoom(int id) { int n = 0; for (const Dead& z : g_z) n += z.room == id; return n; }  // the fallen count: a shop you cleared stays clear while you're near
bool placeInside(const Room& r, Vector3* out) {
    for (int i = 0; i < 24; ++i) {
        const Vector3 at = r.floor[size_t(rand()) % r.floor.size()];
        if (game::dist(at, g_you.at) < (i >= 12 ? 1.8f : g_dark ? 3.f : 5.f) || (!g_dark && visible(at))) continue;
        if (std::any_of(g_z.begin(), g_z.end(), [&](const Dead& z) { return game::exists(z.p) && game::dist(game::coords(z.p), at) < 1.6f; })) continue;
        *out = at;
        return true;
    }
    return false;
}

// ---- in the street ----
bool pavement(const Vector3& at, Vector3* out) {
    alignas(16) float s[4] = {};
    if (!yes(PATHFIND::GET_SAFE_COORD_FOR_PED(at, TRUE, reinterpret_cast<Any>(s), 0)) || !std::isfinite(s[0] + s[1] + s[2])) return false;
    *out = game::vec(s[0], s[1], s[2]);
    return true;
}
bool road(const Vector3& at, Vector3* out, float* heading) {
    alignas(16) float s[4] = {}, h[4] = {};
    if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(at, reinterpret_cast<Any>(s), reinterpret_cast<Any>(h), 1, 3.0f, FALSE)) || !std::isfinite(s[0] + s[1] + s[2] + h[0])) return false;
    *out = game::vec(s[0], s[1], s[2]);
    *heading = h[0];
    return true;
}
float lookYaw() { const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2); return game::rotIsDegrees() ? r.z / 57.2957795f : r.z; }
Vector3 along(const Vector3& from, float yaw, float d) { return game::vec(from.x - std::sin(yaw) * d, from.y + std::cos(yaw) * d, from.z); }
float aside(const Vector3& you, const Vector3& at, float yaw) { const float a = std::atan2(-(at.x - you.x), at.y - you.y) - yaw; return std::fabs(std::remainder(a, 6.2831853f)); }  // how far from straight ahead
bool openTo(const Vector3& you, const Vector3& at) { return clearWay(game::vec(you.x, you.y, you.z + 0.8f), game::vec(at.x, at.y, at.z + 1.2f)); }
struct Way { float yaw, speed; };
Way heading_() {  // where you look on foot, where you go in a car
    const float speed = ENTITY::GET_ENTITY_SPEED(game::mover());
    return {speed > 7.f ? game::heading(game::mover()) : lookYaw(), speed};
}
int inFront(const Vector3& you, float yaw, float within) {
    int n = 0;
    for (const Dead& z : g_z) if (!z.down && !z.room && game::exists(z.p)) { const Vector3 at = game::coords(z.p); n += flat(at, you) < within && aside(you, at, yaw) < 0.9f; }
    return n;
}
int nearBy(float from, float to, float yaw, float within) {  // in the street, so far from you and so far aside of that way
    int n = 0;
    for (const Dead& z : g_z) if (!z.down && !z.room && game::exists(z.p)) { const Vector3 at = game::coords(z.p); const float d = flat(at, g_you.at); n += d >= from && d < to && (within > 3.2f || aside(g_you.at, at, yaw) < within); }
    return n;
}
float inSight() { return g_moodKind == kDeadCity && g_fog == 0 ? 50.f : 62.f; }  // nearer than this nobody appears where you can see it
// You drove or jumped somewhere else: the same ones are put near you there. Quicker than taking them away and making new ones, half a second each.
void travel(double now) {
    const bool jump = g_lastAt.x != 0.f && flat(g_lastAt, g_you.at) > 150.f;
    g_lastAt = g_you.at;
    if (g_city) { g_arrive = 0; return; }  // it has its own way
    const float speed = g_you.speed;
    const bool stopped = speed < 8.f && now - g_fast < 6.0 && now >= g_fast;
    if (speed > 12.f) g_fast = now, g_hold = std::max(g_hold, now + 2.5), g_arrive = 0;
    if (jump || stopped) g_fast = -1e9, g_arrive = 20, g_arriveTill = now + 10.0, g_hold = now + 6.0, g_pause = 0, g_herdLeft = 0;
    if (g_arrive > 0 && (now > g_arriveTill || g_arriveTill - now > 60.0)) g_arrive = 0;
}
bool onTheWay(const Dead& z, float d, double now) { return !g_city && now < g_hold && g_hold - now < 60.0 && !z.down && !z.room && !z.horde && (g_arrive > 0 || d < 300.f); }
size_t farthest(const Way& w) {  // of those who may be put elsewhere: far, and not in your sight
    size_t worst = g_z.size();
    float most = 60.f;
    for (size_t i = 0; i < g_z.size(); ++i) {
        const Dead& z = g_z[i];
        if (z.room || z.down || z.horde || !game::exists(z.p)) continue;
        const Vector3 at = game::coords(z.p);
        const float d = flat(at, g_you.at);
        float x, y;
        if (d <= most || (z.mind >= kLook && d < 135.f) || (d < 135.f && (aside(g_you.at, at, w.yaw) < 1.3f || game::worldToScreen(at, &x, &y)))) continue;
        if (dead(z.p) || yes(ENTITY::IS_ENTITY_ATTACHED(z.p))) continue;
        most = d, worst = i;
    }
    return worst;
}
void recycle(double now) {  // you went on or turned round: the farthest behind you are wanted before you
    if (living() < budget()) return;
    const Way w = heading_();
    const int before = inFront(g_you.at, w.yaw, g_city ? 55.f : 120.f);
    if (before >= (w.speed > 12.f ? budget() / 2 : budget() / 3)) return;
    // You stand before a wall, or nobody finds a place there: rarer each time, until you move or turn.
    static Vector3 s_at{};
    static float s_yaw = 0;
    static double s_next = 0, s_wait = 0;
    static int s_had = 0;
    if (flat(s_at, g_you.at) > 25.f || std::cos(w.yaw - s_yaw) < 0.6f || before > s_had) s_wait = s_next = 0;
    if (now < s_next && s_next - now < 100.0) return;
    s_at = g_you.at, s_yaw = w.yaw, s_had = before;
    s_wait = std::clamp(s_wait * 1.6, 1.0, 60.0), s_next = now + s_wait;
    g_moveUp = true;
}
constexpr float kInSight = 62.f;  // nearer than this nobody appears where you can see it
// Mostly down the street before you, else around. Behind the black screen they may stand in plain sight, and the first ones do.
// A place on the road you're on or nearest to, so many metres along it (yaw: which of its two ways) and aside of its lane. It follows the bends.
bool lane(const Vector3& from, float yaw, float ahead, float side, Vector3* out) {
    Vector3 n, q;
    float h = 0, hq = 0, z = 0;
    if (!road(from, &n, &h) || flat(n, from) > 45.f) return false;
    if (std::cos(h - yaw) < 0.f) h += 3.14159265f;
    const auto onLine = [](const Vector3& p, const Vector3& o, float way) { return along(o, way, (p.x - o.x) * -std::sin(way) + (p.y - o.y) * std::cos(way)); };
    Vector3 p = along(onLine(from, n, h), h, ahead);
    if (road(p, &q, &hq) && flat(q, p) < 45.f) {
        if (std::cos(hq - h) < 0.f) hq += 3.14159265f;
        if (std::cos(hq - h) > 0.8f) p = onLine(p, q, hq), h = hq;
    }
    p.x += std::cos(h) * side, p.y += std::sin(h) * side;
    if (!floorUnder(game::vec(p.x, p.y, p.z + 2.f), &z) && !floorUnder(game::vec(p.x, p.y, p.z + 5.f), &z)) return false;  // from just above: a road can have a bridge over it
    *out = game::vec(p.x, p.y, z);
    return true;
}
bool openCam(const Vector3& at) { return clearWay(CAM::GET_GAMEPLAY_CAM_COORD(), game::vec(at.x, at.y, at.z + 1.2f)); }
bool place(Vector3* out, uint32_t epoch, bool survivor = false) {  // worker fiber: it waits. False too when it ended meanwhile
    if (g_city) return cityPlace(out, epoch, survivor);
    const Vector3 you = game::coords(game::me());
    const Way w = heading_();
    const bool driving = w.speed > 12.f, first = g_dark && !survivor && g_atStart < 20, near_ = first && g_atStart < 10;
    const float extra = driving ? 40.f : 0.f;
    const bool front = !survivor && (g_dark ? first : rnd(0.f, 1.f) < 0.75f);
    const float from = g_dark ? (near_ ? 18.f : first ? 45.f : 30.f) : 42.f + extra, to = g_dark ? (near_ ? 45.f : first ? 75.f : 95.f) : 112.f + extra;
    struct Timed {
        double from = msNow();
        void stop() { const double ms = msNow() - from; g_place.sum += ms, ++g_place.n, g_place.worst = std::max(g_place.worst, ms); }
        ~Timed() { stop(); }
    } time;
    const auto taken = [](const Vector3& at) { return std::any_of(g_z.begin(), g_z.end(), [&](const Dead& z) { return game::exists(z.p) && game::dist(game::coords(z.p), at) < 1.4f; }); };
    // You've just come: twelve near you at your sides and back, four down the street before you where the fog hides them
    const int close_ = nearBy(0.f, 50.f, w.yaw, 4.f), ahead = nearBy(50.f, 95.f, w.yaw, 0.8f);
    for (int i = 0; !survivor && !g_dark && !driving && g_arrive > 0 && !g_you.room && i < 10; ++i) {
        if (i && i % 2 == 0) { time.stop(); WAIT(0); time.from = msNow(); if (epoch != g_epoch) return false; }
        const bool on_ = ahead < 4 && ahead * 3 <= close_;
        const float t = on_ ? rnd(inSight() + 2.f, 85.f) : rnd(24.f, 44.f), yaw = w.yaw + (on_ ? rnd(-0.5f, 0.5f) : (rand() % 2 ? 1.f : -1.f) * rnd(1.f, 3.1f));
        const Vector3 ask = along(you, yaw, t);
        Vector3 at;
        if (i % 2 == 0 ? !lane(you, on_ ? w.yaw : w.yaw + 3.14159265f, t, rnd(-7.f, 7.f), &at) : !pavement(ask, &at) && !spot(you, std::atan2(ask.y - you.y, ask.x - you.x), t, 5.f, &at)) continue;
        const float d = flat(at, you);
        if (d < 20.f || d > (on_ ? 92.f : 48.f) || std::fabs(at.z - you.z) > 10.f || taken(at) || roomOf(at) != 0) continue;
        if ((d < inSight() && visible(at)) || (i < 7 && !openTo(you, at))) continue;
        *out = at;
        return true;
    }
    // Along the road: at the start two of three the way you look and one behind you, all in plain sight; later out of sight or far enough; ahead of your car
    for (int i = 0; !survivor && !g_you.room && i < (first ? 24 : 8); ++i) {
        if (i && i % 2 == 0) { time.stop(); WAIT(0); time.from = msNow(); if (epoch != g_epoch) return false; }
        const bool back = driving ? false : first ? g_atStart % 3 == 2 : rnd(0.f, 1.f) < 0.5f;
        const float t = driving ? rnd(55.f + w.speed, 95.f + w.speed * 1.5f) : first ? (g_atStart == 0 ? rnd(17.f, 22.f) : near_ ? rnd(18.f, 42.f) : rnd(45.f, 72.f)) : g_dark ? rnd(25.f, 95.f) : back ? rnd(22.f, 60.f) : g_arrive > 0 ? rnd(60.f, 85.f) : rnd(60.f, 110.f);
        const float wide = std::min(8.f, t * 0.28f);
        Vector3 at;
        if (!lane(you, w.yaw + (back ? 3.14159265f : 0.f), t, rnd(-wide, wide), &at)) continue;
        const float d = flat(at, you);
        if (d < (driving ? 55.f : 16.f) || d > (near_ ? 48.f : first ? 80.f : 150.f) || std::fabs(at.z - you.z) > 20.f || taken(at) || roomOf(at) != 0) continue;
        if (first && (!openTo(you, at) || (i < 16 && !openCam(at)))) continue;
        if (!g_dark && d < (driving ? inSight() + 10.f : 60.f) && visible(at)) continue;
        *out = at;
        return true;
    }
    for (int i = 0; i < 8; ++i) {  // no road here, or nothing free on it
        if (i % 2 == 0) { time.stop(); WAIT(0); time.from = msNow(); if (epoch != g_epoch) return false; }
        const float yaw = w.yaw + (front ? rnd(-0.75f, 0.75f) : rnd(-3.14159f, 3.14159f));
        Vector3 at, ask = along(you, yaw, rnd(from, to));
        if (i < 5 && g_herdLeft > 0 && flat(g_herdAt, you) > from && flat(g_herdAt, you) < to) ask = ring(g_herdAt, 1.6f, 5.f);
        if (!pavement(ask, &at) && !spot(you, std::atan2(ask.y - you.y, ask.x - you.x), flat(ask, you), 5.f, &at)) continue;
        const float d = flat(at, you);
        if (d < from - 1.f || d > to + 15.f || std::fabs(at.z - you.z) > 20.f || taken(at) || roomOf(at) != 0) continue;
        if (!g_dark && d < kInSight + extra && visible(at)) continue;
        if (first && i < 6 && !openTo(you, at)) continue;
        *out = at;
        return true;
    }
    return false;
}
void failed() { g_pause = util::now() + std::min(1.0 + g_fails, 10.0); ++g_fails; }
Ped person(uint64_t key, const Vector3& at, float heading) {
    Ped p;
    if (!key || !game::loadModel(key, 3000)) return Ped{};
    g_creating = true;  // it waits some frames in there
    const bool ok = game::createHelperPed(key, at, heading, &p) && game::exists(p);
    if (ok) g_making = p;
    g_creating = false;
    if (!ok) return Ped{};
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    g_making = p;
    return p;
}
bool late(const Ped& p, uint32_t epoch) { if (epoch == g_epoch) return false; gone(p); return true; }
void makeOne(uint32_t epoch) {  // worker fiber: a zombie, first for the building you're nearest to
    const Ped me = game::me();
    if (!game::exists(me)) return;
    g_you.at = game::coords(me);
    g_you.room = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
    if (!g_city) roomsTick(util::now(), g_you.at);
    Vector3 at;
    int room = 0;
    for (size_t i = 0; i < g_rooms.size() && !room; ++i) {
        const int id = g_rooms[i].id;
        if (g_rooms[i].away > 55.f && id != g_you.room) continue;
        if (g_rooms[i].floor.empty() && util::now() - g_rooms[i].tried > 5.0) { readRoom(id, epoch); if (epoch != g_epoch) return; }
        if (i >= g_rooms.size() || g_rooms[i].id != id) break;  // the list changed while it waited
        if (!g_rooms[i].floor.empty() && inRoom(id) < g_rooms[i].want && placeInside(g_rooms[i], &at)) room = id;
    }
    if (!room && !place(&at, epoch)) { if (epoch != g_epoch) return; g_pause = util::now() + 0.3; if (g_dark) g_atStart += 2; return; }  // no room for one there: farther out
    const bool sick = false;  // only the game's own zombies: made-up passers-by still looked like passers-by
    Dead z;
    // At the start they have their backs to you, more or less: nobody is after you as the picture comes.
    const float back = faceTo(game::coords(me), at) + rnd(-0.9f, 0.9f);
    z.p = person(pick(sick), room ? game::vec(at.x, at.y, at.z + 0.1f) : at, g_dark ? back : rnd(0.f, 6.28f));
    if (!z.p.valid()) return failed();
    if (late(z.p, epoch)) return;
    ENTITY::SET_ENTITY_VISIBLE(z.p, FALSE);
    const bool good = fits(z.p, epoch);
    if (late(z.p, epoch)) return;
    if (!good || !game::exists(z.p)) { gone(z.p); return; }  // the next one comes in the next moment
    if (!g_dark && !room && game::dist(at, game::coords(me)) < 45.f && visible(at)) { gone(z.p); ++g_count.popped; return; }  // you turned round meanwhile
    ENTITY::SET_ENTITY_VISIBLE(z.p, TRUE);
    g_fails = 0;
    ++g_count.made;
    const uint64_t key = game::modelOf(z.p);
    for (const Look& l : g_looks) if (l.key == key && l.sick) { PED::APPLY_PED_DAMAGE_PACK(z.p, util::joaat("BigHitByVehicle"), 0.f, 1.f); PED::APPLY_PED_DAMAGE_PACK(z.p, util::joaat("Explosion_Large"), 0.f, 1.f); }  // blood, and dirt and soot over the skin
    AUDIO::STOP_PED_SPEAKING(z.p, TRUE);
    if (!g_walk) nocat::feud::join(z.p, nocat::feud::kZombies, 0, false);
    harmless(z.p);
    z.room = room;
    z.runner = rnd(0.f, 1.f) < kRunners[std::clamp(g_run, 0, 2)];
    attackReady(z.p, z.runner);
    z.patience = rnd(12.f, 20.f);
    if (room) z.herd = -room;
    else if (g_herdLeft-- > 0) z.herd = g_herd;
    else z.herd = ++g_herd, g_herdAt = at, g_herdLeft = 1 + rand() % 3;  // one to three more keep to this one
    const double now = util::now();
    z.since = now;
    idle(z, game::coords(z.p), now);
    if (g_dark && !room) ++g_atStart;
    if (!g_dark && !room && g_arrive > 0) {  // you've just come: they walk in to the road near you, not to you
        --g_arrive;
        const float d = flat(at, g_you.at);
        if (Vector3 to; d > 50.f && !g_city && lane(g_you.at, faceTo(g_you.at, at), rnd(26.f, 42.f), rnd(-6.f, 6.f), &to)) head(z, game::coords(z.p), to, now);
    }
    g_z.push_back(z);
    g_making = Ped{};
}
void putAt(const Entity& e, const Vector3& at, float heading);  // ported_zworld_return.inl
void moveUp(uint32_t epoch) {  // worker fiber
    const bool come = g_arrive > 0;
    const int most = come ? 20 : heading_().speed > 12.f ? 6 : 1;
    for (int i = 0, bad = 0; i < most && bad < 3; ++i) {
        if (i) { WAIT(0); if (epoch != g_epoch) return; }
        const Ped me = game::me();
        if (!game::exists(me) || (come && g_arrive <= 0)) return;
        g_you.at = game::coords(me);
        const Way w = heading_();
        if (come && nearBy(0.f, 50.f, w.yaw, 4.f) >= std::min(12, budget() / 2) && nearBy(50.f, 95.f, w.yaw, 0.8f) >= 4) { g_arrive = 0; return; }
        const size_t k = farthest(w);
        if (k >= g_z.size()) return;
        const Ped p = g_z[k].p;
        Vector3 at;
        if (!place(&at, epoch)) { if (epoch != g_epoch) return; ++bad; g_pause = util::now() + 0.3; continue; }
        const Vector3 you = game::coords(game::me());
        if (flat(at, you) < inSight() && visible(at)) { ++bad; continue; }  // you turned round meanwhile
        const auto z = std::find_if(g_z.begin(), g_z.end(), [&](const Dead& o) { return o.p == p; });  // the list may have changed
        if (z == g_z.end() || z->down || !game::exists(p)) continue;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
        const Vector3 there = game::vec(at.x, at.y, at.z + 1.f);
        putAt(p, there, rnd(0.f, 6.28f));
        ++g_count.moved;
        const double now = util::now();
        idle(*z, there, now);
        if (Vector3 to; come && flat(at, you) > 50.f && lane(you, faceTo(you, at), rnd(26.f, 42.f), rnd(-6.f, 6.f), &to)) head(*z, there, to, now);
    }
}
void makeSurvivor(uint32_t epoch) {
    Vector3 at;
    if (!place(&at, epoch, true)) return;
    const Ped p = person(pick(true), at, rnd(0.f, 6.28f));
    if (!p.valid()) return failed();
    if (late(p, epoch)) return;
    engine::ped::stripLaw(toHandle(p));  // reports nobody
    nocat::feud::join(p, nocat::feud::kZombies, 1, true);  // feud.h gives them a gun and the nearest zombie
    TASK::TASK_WANDER_STANDARD(p, 10.f, 10);
    g_surv_.push_back({p});
    g_making = Ped{};
}
void makeCar(uint32_t epoch) {  // left where it stood, doors open; one in four burnt out
    if (g_city) return;  // nobody drove there
    const Vector3 you = game::coords(game::me());
    Vector3 at;
    float heading = 0;
    if (!road(ring(you, g_dark ? 60.f : 70.f, g_dark ? 110.f : 130.f), &at, &heading) || flat(at, you) < 55.f || flat(at, you) > 150.f || (!g_dark && visible(at))) return;
    static Entity s_cars[512];
    const int n = std::clamp(nocatAll(1, s_cars, int(std::size(s_cars))), 0, int(std::size(s_cars)));
    for (int i = 0; i < n; ++i) if (game::exists(s_cars[i]) && game::dist(game::coords(s_cars[i]), at) < 9.f) return;
    const uint64_t key = util::modelKey(kWrecks[size_t(rand()) % std::size(kWrecks)]);
    Vehicle v;
    if (!game::loadModel(key, 3000)) return failed();
    const bool ok = game::createVehicle(key, game::vec(at.x, at.y, at.z + 0.5f), heading + rnd(-0.7f, 0.7f), &v) && game::exists(v);
    game::releaseModel(key);
    if (!ok) return failed();
    if (late(v, epoch)) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE);
    g_cars.push_back(v);
    if (rand() % 4 == 0 && flat(at, you) > 45.f) { g_you.boom = util::now() + 6.0; VEHICLE::EXPLODE_VEHICLE(v, FALSE, TRUE, Entity{}); }  // without sound or flash, and nobody comes for it
    else {
        for (int d = 0; d < 2; ++d) if (d == 0 || rand() % 2) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);
        constexpr uint64_t kHazards = 0x88638E3B8C6873BAull;
        if (rand() % 3 == 0 && game::nativeOk(kHazards)) vh::invoke<void>(kHazards, v, BOOL(TRUE));  // one in three still blinks
    }
}
void spawnTick(double now, const Ped& me) {
    if (!g_city) roomsTick(now, g_you.at);
    if (g_busy || now < g_pause || jobs::queued() || world::nocatKeepsClear()) return;
    const int n = living();
    if (ui::isOpen() && n * 2 > budget() && !g_testing) return;  // the menu would say it's working all the time
    int bodies = int(g_z.size()) - n;
    const bool more = n < budget() && bodies < 40;
    for (size_t i = g_cars.size(); i-- > 0;) {
        const bool there = game::exists(g_cars[i]), yours = there && (g_cars[i] == game::vehicle() || g_cars[i] == PLAYER::GET_PLAYERS_LAST_VEHICLE());
        if (there && !yours && flat(game::coords(g_cars[i]), g_you.at) < 220.f) continue;
        if (there && !yours) gone(g_cars[i]);  // one you took is yours from now on
        g_cars.erase(g_cars.begin() + long(i));
    }
    if (g_survNext <= 0) g_survNext = now + rnd(240.f, 600.f);  // rare: met by chance
    const bool car = !g_city && g_cars.size() < kMostCars && now >= g_carNext, surv = g_surv && !g_walk && g_surv_.size() < size_t(kSurvivorsMost) && now >= g_survNext && n > budget() / 2;
    const bool move = (g_moveUp || g_arrive > 0) && !g_you.room && farthest(heading_()) < g_z.size();
    g_moveUp = false;
    if (!move && !more && !car && !surv) return;
    const int what = move ? 3 : surv ? 2 : car && n > budget() / 2 ? 1 : more ? 0 : 1;
    if (what == 1) g_carNext = now + 6.0;
    if (what == 2) g_survNext = now + rnd(420.f, 900.f);
    const uint32_t epoch = g_epoch;
    (void)me;
    g_busy = true;
    if (!jobs::post("Zombies", [what, epoch] {
            struct Done { uint32_t e; ~Done() { if (e == g_epoch) g_busy = false; } } done{epoch};
            if (epoch != g_epoch || !game::exists(game::me())) return;
            if (what == 0) makeOne(epoch); else if (what == 1) makeCar(epoch); else if (what == 3) moveUp(epoch); else makeSurvivor(epoch);
        })) g_busy = false, g_pause = now + 1.0;
}
