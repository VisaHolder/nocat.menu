// Pedestrian Density, Busy and Packed. Included by ported_people.cpp.
// The game takes a lower number of people from a mod, not a higher one. So these put in people of their own who look like the ones walking there, and a
// few cars. Nobody appears where you'd see it close by; whoever is far behind you goes again. The game has room for about 120 people made by mods and
// missions: guards, zombies and battles come first, and the crowd gets smaller for them.
namespace crowd {
struct Level { int people, cars; };
constexpr Level kLevels[] = {{0, 0}, {30, 6}, {80, 12}};
constexpr const char* kCars[] = {"stanier", "primo", "asterope2", "emperor", "intruder", "blista2", "baller2", "granger", "bison", "minivan"};
constexpr const char* kAnyone = "a_m_y_aa_tourist_casual_mixed_mid_00";  // when nobody is around to look like
constexpr float kPeopleNear = 10.f, kPeopleFar = 40.f, kCarsNear = 35.f, kCarsFar = 90.f;
constexpr float kHidden = 25.f;   // nobody appears closer than this where you can see it
constexpr float kGone = 120.f;    // from here on they're taken away again
constexpr float kTooFast = 20.f;  // m/s: they'd be behind you before they're there
constexpr int kRoom = 100;        // most people all of our menu's features have in the world while the crowd is there
struct Walker { Ped p; double dead = 0; };
struct Ride { Vehicle car; Ped driver; };
std::vector<Walker> g_people;
std::vector<Ride> g_cars;
std::vector<uint64_t> g_looks;  // models of the people who walk here
std::vector<Ped> g_locals;      // the game's own people on foot near you
uint32_t g_round = 0;           // goes up when all of them are taken away: what's still being made then goes too
bool g_busy = false, g_testing = false;
int g_turn = 0, g_others = 0;
double g_pause = 0, g_next = 0;
int g_fails = 0;

float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool seen(const Vector3& at) { float x, y; return game::worldToScreen(at, &x, &y); }
bool mine(const Entity& e) {
    for (const Walker& w : g_people) if (w.p == e) return true;
    for (const Ride& r : g_cars) if (r.car == e || r.driver == e) return true;
    return false;
}
int bodies() { return int(g_people.size() + g_cars.size()); }  // a driver in each car
void letGo(Entity e) {  // the game's from now on, like any other on the street
    Entity ref = e;
    if (game::exists(e)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void remove(const Walker& w) { if (w.p == game::me() || bodyguards::isBodyguard(w.p)) return; nocat::modes::gone(w.p); letGo(w.p); }  // letGo: see below
void remove(const Ride& r) {
    if (r.car.valid() && r.car == game::vehicle()) {  // you sit in it: it's yours to keep driving
        letGo(r.car);
        if (game::exists(r.driver)) letGo(r.driver);
        return;
    }
    nocat::modes::gone(r.driver);
    nocat::modes::gone(r.car);
    letGo(r.driver);
    letGo(r.car);  // one the game still keeps goes by itself, also after an unload
}
void clear() {
    ++g_round;
    std::vector<Walker> people;
    std::vector<Ride> cars;
    people.swap(g_people);
    cars.swap(g_cars);
    for (const Walker& w : people) remove(w);
    for (const Ride& r : cars) remove(r);
    g_locals.clear();
    g_pause = 0;
    g_fails = 0;
}

Vector3 ring(const Vector3& c, float from, float to) {
    const float a = rnd(0.f, 6.2831853f), r = rnd(from, to);
    return v3(c.x + std::sin(a) * r, c.y + std::cos(a) * r, c.z);
}
bool pavement(const Vector3& at, Vector3* out) {
    alignas(16) float s[4] = {};
    if (!yes(PATHFIND::GET_SAFE_COORD_FOR_PED(at, TRUE, reinterpret_cast<Any>(s), 0)) || !std::isfinite(s[0] + s[1] + s[2])) return false;
    *out = v3(s[0], s[1], s[2]);
    return true;
}
bool road(const Vector3& at, Vector3* out, float* heading) {
    alignas(16) float s[4] = {}, h[4] = {};
    if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(at, reinterpret_cast<Any>(s), reinterpret_cast<Any>(h), 1, 3.0f, FALSE)) || !std::isfinite(s[0] + s[1] + s[2] + h[0])) return false;
    *out = v3(s[0], s[1], s[2]);
    *heading = h[0];
    return true;
}
bool freeRoad(const Vector3& at) {
    static Entity s_cars[512];
    const int n = std::clamp(nocatAll(1, s_cars, int(std::size(s_cars))), 0, int(std::size(s_cars)));
    for (int i = 0; i < n; ++i) if (game::exists(s_cars[i]) && game::dist(game::coords(s_cars[i]), at) < 8.f) return false;
    return true;
}
void failed() {  // the game has no room now
    g_pause = util::now() + std::min(1.0 + g_fails, 8.0);
    ++g_fails;
}
// The rest up to finish() runs on the worker fiber: each one takes the game about half a second.
Ped someone(const Vector3& at, float heading) {
    const uint64_t key = g_looks.empty() ? util::modelKey(kAnyone) : g_looks[size_t(rand()) % g_looks.size()];
    Ped p;
    if (!game::modelIsPed(key) || !game::loadModel(key, 3000)) return Ped{};
    const bool ok = game::createHelperPed(key, at, heading, &p) && game::exists(p);
    game::releaseModel(key);
    if (!ok) return Ped{};
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);  // or the game tidies them away
    return p;
}
void addPerson(uint32_t round) {
    const Vector3 you = game::coords(game::me());
    Vector3 at;
    if (!pavement(ring(you, kPeopleNear, kPeopleFar), &at)) {  // no pavement, as on a beach: next to somebody who walks there
        if (g_locals.empty()) return;
        const Ped w = g_locals[size_t(rand()) % g_locals.size()];
        if (!game::exists(w)) return;
        at = ring(game::coords(w), 1.f, 2.f);
    }
    const float d = flat(at, you);
    if (d < kPeopleNear || d > kPeopleFar + 10.f || (d < kHidden && seen(at))) return;
    const Ped p = someone(at, rnd(0.f, 6.28f));
    if (!p.valid()) return failed();
    if (round != g_round) return nocat::modes::gone(p);
    g_fails = 0;
    TASK::TASK_WANDER_STANDARD(p, 10.f, 10);
    g_people.push_back({p});
}
void addCar(uint32_t round) {
    const Vector3 you = game::coords(game::me());
    Vector3 at;
    float heading = 0;
    if (!road(ring(you, kCarsNear, kCarsFar), &at, &heading) || flat(at, you) < kCarsNear || flat(at, you) > kCarsFar + 10.f || !freeRoad(at)) return;
    const uint64_t key = util::modelKey(kCars[size_t(rand()) % std::size(kCars)]);
    if (!game::modelIsVehicle(key) || !game::loadModel(key, 3000)) return failed();
    Ride r;
    const bool ok = game::createVehicle(key, v3(at.x, at.y, at.z + 0.5f), heading, &r.car) && game::exists(r.car);
    game::releaseModel(key);
    if (!ok) return failed();
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(r.car, TRUE, TRUE);
    if (round == g_round) r.driver = someone(v3(at.x, at.y, at.z + 2.f), heading);
    if (!r.driver.valid() || round != g_round || !game::exists(r.car)) {  // no car without a driver in the middle of the road
        nocat::modes::gone(r.driver);
        nocat::modes::gone(r.car);
        if (round == g_round) failed();
        return;
    }
    g_fails = 0;
    PED::SET_PED_INTO_VEHICLE(r.driver, r.car, -1);
    VEHICLE::SET_VEHICLE_ENGINE_ON(r.car, TRUE, TRUE, FALSE);
    TASK::TASK_VEHICLE_DRIVE_WANDER(r.driver, r.car, 12.f, 0x104087, FALSE);  // drives like the game's own traffic
    g_cars.push_back(r);
}

void look(const Ped& me) {  // twice a second: who walks here, who's too far away to keep, how many others of ours there are
    const Vector3 you = game::coords(me);
    const auto off_ = [&](const Entity& e) { return game::dist(game::coords(e), you) > kGone; };
    for (size_t i = g_people.size(); i-- > 0;) {
        Walker& w = g_people[i];
        if (!game::exists(w.p) || w.p == me || bodyguards::isBodyguard(w.p)) { g_people.erase(g_people.begin() + long(i)); continue; }  // gone, you, or one of your guards now
        if (!w.dead && dead(w.p)) w.dead = util::now();
        const bool old = w.dead && util::now() - w.dead > 30 && !seen(game::coords(w.p));
        if (!old && !off_(w.p)) continue;
        remove(w);
        g_people.erase(g_people.begin() + long(i));
    }
    for (size_t i = g_cars.size(); i-- > 0;) {
        const Ride r = g_cars[i];
        const bool car = game::exists(r.car), driver = game::exists(r.driver);
        if (car && r.car == game::vehicle()) {  // you took it: an ordinary car from now on, and whoever drove it walks
            letGo(r.car);
            if (driver && !(r.driver == me)) g_people.push_back({r.driver});
        } else if (car && driver && !off_(r.car)) continue;
        else remove(r);
        g_cars.erase(g_cars.begin() + long(i));
    }
    g_locals.clear();
    g_others = 0;
    static Entity s_all[1024];
    const int n = std::clamp(nocatAll(0, s_all, int(std::size(s_all))), 0, int(std::size(s_all)));
    for (int i = 0; i < n; ++i) {
        const Ped p = s_all[i];
        if (p == me || !game::exists(p) || mine(p)) continue;
        if (game::spawnedByKerosene(p)) { ++g_others; continue; }
        if (g_locals.size() >= 40 || game::dist(game::coords(p), you) > 60.f || inCar(p) || !stranger(p) || cop(p) || dead(p)) continue;
        g_locals.push_back(p);
        const uint64_t key = game::modelOf(p);
        const char body = wearlook::bodyOf(key);
        if (g_looks.size() >= 24 || body == 'k' || body == 'i' || std::find(g_looks.begin(), g_looks.end(), key) != g_looks.end()) continue;
        for (const models::Model& m : models::list(models::PEDS)) {  // names with a_ are people on the street: no police, nobody of the story
            if (m.key != key) continue;
            if (!m.name.rfind("a_", 0) && m.name.find("nud") == std::string::npos) g_looks.push_back(key);
            break;
        }
    }
}
void trim(const Ped& me, int people, int cars) {  // fewer wanted, or something else needs the room: the farthest go, first the ones you don't see
    const Vector3 you = game::coords(me);
    while (int(g_cars.size()) > cars) { const Ride r = g_cars.back(); g_cars.pop_back(); remove(r); }
    if (int(g_people.size()) <= people) return;
    const auto rank = [&](const Walker& w) { const Vector3 at = game::coords(w.p); return game::dist(at, you) + (seen(at) ? 0.f : 1000.f); };
    std::vector<std::pair<float, Walker>> all;
    for (const Walker& w : g_people) all.push_back({rank(w), w});
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g_people.clear();
    for (size_t i = 0; i < all.size(); ++i) if (int(i) < people) g_people.push_back(all[i].second); else remove(all[i].second);
}
void tick(double now, const Ped& me) {
    const int level = std::clamp(world::nocatCrowd(), 0, 2);
    if (!level && !bodies()) { if (!g_looks.empty()) g_looks.clear(); return; }
    if (nocat::modes::loading() || teleport::busy()) return;
    if (!level || storyTime()) { if (bodies() || g_busy) clear(); return; }
    if (now >= g_next || g_next - now > 1.0) {
        g_next = now + 0.5;
        look(me);
        const int room = std::max(0, kRoom - g_others), cars = world::nocatTraffic() ? std::min(kLevels[level].cars, room / 6) : 0;
        trim(me, std::min(kLevels[level].people, room - cars), cars);
    }
    if (ui::isOpen() && !g_testing) return;  // the menu would say it's working all the time
    if (g_busy || now < g_pause || jobs::queued() || dead(me) || ENTITY::GET_ENTITY_SPEED(game::mover()) > kTooFast) return;
    const int room = std::max(0, kRoom - g_others), cars = world::nocatTraffic() ? std::min(kLevels[level].cars, room / 6) : 0;
    const bool morePeople = int(g_people.size()) < std::min(kLevels[level].people, room - cars), moreCars = int(g_cars.size()) < cars;
    if (!morePeople && !moreCars) return;
    const bool car = moreCars && (!morePeople || ++g_turn % 5 == 0);  // a car after every four people
    const uint32_t round = g_round;
    g_busy = true;
    if (!jobs::post("Street", [car, round] {
            struct Done { ~Done() { g_busy = false; } } done;
            if (round != g_round || !game::exists(game::me())) return;
            if (car) addCar(round); else addPerson(round);
        })) g_busy = false, g_pause = now + 1.0;
}
}  // namespace crowd
