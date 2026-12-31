// The skybase: the seven cars downstairs. Included by ported_skybase.cpp after the range. What they are is a table: ported_skybase_cars_data.inl; where they
// stand: kOwnSpots "car0" to "car6" (ported_skybase_own_places.inl, included before this).
// Real vehicles, made anew behind the black and dressed with the menu's own part functions. Each comes to rest on its springs once and is held as it stands,
// until you get in, the game's own way: from then on it is a car like any other, and nothing of ours touches it. Its place stays empty until your next visit.
// Left up there it goes with the room; driven off the edge it goes when it is empty and far away. No garage and no list of the menu gets one.
// Hooks: showAsk() and showIn() in enter(), showTick(now) and showDrove(now, me) in step(), showGone() in clean().
#include "ported_skybase_cars_data.inl"
}
}
namespace vshop { uint32_t slotOf(uint32_t item); int64_t readSlot(const Vehicle& v, uint32_t slot); std::string partName(uint32_t item); std::string slotName(uint32_t slot); std::vector<uint32_t> nocatAll(uint32_t slot); }
namespace nocat::ported_stance { bool nocatShow(const Vehicle& v, const float (&wheels)[2][6]); }
namespace nocat::extrasn { bool nocatSign(const Vehicle& v, const char* text); }
namespace nocat::neon { bool colour(const Vehicle& v, int r, int g, int b); bool state(const Vehicle& v, std::string* what); }
namespace nocat::skybase {
namespace {
constexpr uint32_t kShowNeonSlot = 0xE709E2D2u, kShowNeon = 0x9A2FFC41u, kShowLow[2] = {0x5DABD1FEu, 0xD2BA6A19u};
constexpr uint32_t kAsNew[] = {0x0BAF33D1u, 0x008B11DBu, 0xF9C270BBu, 0x1DFB7DD6u, 0x94B4B4BCu, 0x94DD81F3u, 0x1296D630u};  // the seven "restored" parts of the Condition page
constexpr uint32_t kBare[] = {0x8C570222u /* tracker */, 0xE646752Cu /* diffuser */, 0xE7A4B1F5u /* front and */, 0x8D48FD33u /* rear bumper: some come with one off another car, in another colour */, 0x805D8F10u, 0x46268FEEu, 0xCA4AD6F8u, 0x22C10B34u, 0xD1588A4Au, 0xFA976E8Fu, 0xB341236Fu, 0xAE6293FDu, 0x574AC2CDu, 0x6AE72F96u, 0xD450D996u, 0x15C4CA9Bu, 0x4FDCEC19u, 0xDD63A61Fu, 0x37F76518u};  // wraps, stickers and the three colours over the rims paint a car from the street may bring
struct Show {
    Vehicle v;
    float z = 0, pitch = 0, roll = 0;  // how it came to rest
    double seat = 0;              // let down again until then
    bool solid = false;           // it can be bumped into: not before the hall's own cars are out of the way
    bool loose = false;           // on its own springs, handbrake on: only while you are near
    bool held = false;            // come to rest, and held just so
    bool taken = false;           // you got in: hands off
    double opening = 0;           // you are at its door since then: let go already
    double freed = 0;             // let go for you, and not taken yet: when
    Vector3 was{};                // where it was when it was let down
    bool in = false, bad = false, still = false, sign = false, under = false, bike = false;  // under: the light on the floor is drawn; bike: it has no neons of its own
};
std::vector<ShowCar> g_showCars(std::begin(kShowCars), std::end(kShowCars));
Show g_shows[kShowCount];
std::vector<Vehicle> g_showOut;  // driven away: cars like any other, cleared up when empty and far away
constexpr const char* kShowSpots[] = {"car2", "car5", "car3", "car1", "car0", "car4", "car6"};  // in the table's order: the purple one is what you see first, the lowrider and the muscle car have the longest way, the bike the least room
static_assert(sizeof kShowSpots / sizeof *kShowSpots == size_t(kShowCount), "a place for each");
void showPlaces() {
    for (int i = 0; i < kShowCount; ++i) for (const OwnSpot& o : kOwnSpots) if (!strcmp(o.name, kShowSpots[i])) g_showCars[size_t(i)].x = o.x, g_showCars[size_t(i)].y = o.y, g_showCars[size_t(i)].turn = o.yaw;
}
struct ShowStage { bool own = false; Vector3 at{}; float yaw = 0; } g_showStage;  // the lab can stage them elsewhere
int g_showEpoch = 0;
bool g_showBusy = false;
double g_showNext = 0, g_showAsked = 0;
Vector3 showWorld(float x, float y, float z) {
    if (!g_showStage.own) return toWorld(v3(x, y, z));
    const Vector3 r = spin(v3(x, y, z), v3(0, 0, g_showStage.yaw));
    return v3(g_showStage.at.x + r.x, g_showStage.at.y + r.y, g_showStage.at.z + r.z);
}
float showYaw(const ShowCar& c) { return std::remainder((g_showStage.own ? g_showStage.yaw : g_yaw) + c.turn, 360.f); }
bool showModel(int i) { const uint64_t k = util::modelKey(g_showCars[size_t(i)].model); return !g_shows[i].bad && (g_shows[i].in = g_shows[i].in || modelIn(k)); }
bool showHall() { return true; }
void showAsk() {  // the models, as early as can be
    if (!showHall()) return;
    if (!g_showStage.own) showPlaces();
    g_showAsked = util::now();
    for (const Vehicle& v : g_showOut) if (!(v == g_car) && !(v == game::vehicle())) gone(v);  // from the last time: its place is filled again
    g_showOut.erase(std::remove_if(g_showOut.begin(), g_showOut.end(), [](const Vehicle& v) { return !(v == g_car) && !(v == game::vehicle()); }), g_showOut.end());
    for (int i = 0; i < kShowCount; ++i) if (!g_shows[i].v.valid()) showModel(i);
    vshop::nocatAll(kShowLow[0]);
}
bool showHas(const Vehicle& v, uint32_t item) { const uint32_t slot = vshop::slotOf(item); return slot && vshop::readSlot(v, slot) == int64_t(item); }
bool showSet(uint32_t slot) {  // a set of tyres, a finish, a tint: the game spreads it over other slots and leaves its own empty
    for (const uint32_t s : {0x90C4FF07u, 0x1B060A0Cu, 0x8FA5BFC6u, 0xD2D6ADDCu}) if (s == slot) return true;
    return false;
}
// One part, three ways, one after the other with a moment between them: as the shops do it; by the game's own add, which asks nothing; and that with the
// old part taken off first. True: nothing was left to do.
bool showFit(const Vehicle& v, uint32_t item, int way) {
    if (showHas(v, item)) return true;
    const uint32_t slot = vshop::slotOf(item);
    if (way && slot && vshop::readSlot(v, slot) == 0 && showSet(slot)) return true;
    if (!slot) return way == 0 ? util::log("skybase: show cars: %08X is no part", item), true : true;
    if (way == 0) return ::addVehiclePart(v, item), false;
    if (way == 2) { if (const int64_t was = vshop::readSlot(v, slot); was > 0) ::removeVehiclePart(v, uint32_t(was)), WAIT(0); }
    vmods::Info info;
    uint64_t def = 0;
    if (vmods::inspect(v, &info) && vmods::findItems(&item, 1, &def) && def) vmods::addPart(info, def);
    return false;
}
uint32_t showStep(uint32_t slot, int cm) {  // "Height 12": 12 cm lower, 30 and more: higher (modshop.inl)
    const int want = cm < 0 ? 30 - cm : cm;
    if (!want) return 0;
    uint32_t best = 0;
    int near_ = 99;
    for (const uint32_t p : vshop::nocatAll(slot)) {
        const std::string n = vshop::partName(p);
        const size_t at = n.find_last_of(' ');
        const int is = at == std::string::npos ? 0 : atoi(n.c_str() + at);
        if (is > 0 && is <= want && (is > 30) == (want > 30) && want - is < near_) near_ = want - is, best = p;
    }
    return best;
}
uint32_t showPaint(const ShowPaint& p) {  // the nearest colour of that slot; the rims' are not in the paint list, so those are asked one by one, once
    if (const vmods::PaintItem* n = vmods::nearestPaint(p.slot, p.r, p.g, p.b)) return n->item;
    static std::map<uint32_t, std::vector<vmods::PaintItem>> s_all;
    std::vector<vmods::PaintItem>& all = s_all[p.slot];
    if (all.empty()) for (const uint32_t item : vshop::nocatAll(p.slot)) { vmods::PaintItem x; if (vmods::itemColour(item, &x.r, &x.g, &x.b) && x.r + x.g + x.b > 0) x.item = item, all.push_back(x); }
    uint32_t best = 0;
    int least = 1 << 30;
    for (const auto& x : all) if (const int d = (x.r - p.r) * (x.r - p.r) + (x.g - p.g) * (x.g - p.g) + (x.b - p.b) * (x.b - p.b); d < least) least = d, best = x.item;
    return best;
}
std::vector<uint32_t> showParts(const ShowCar& c) {
    std::vector<uint32_t> all(std::begin(kAsNew), std::end(kAsNew));
    for (const uint32_t p : c.parts) if (p) all.push_back(p);
    for (const ShowPaint& p : c.paint) {
        if (!p.slot) continue;
        if (const uint32_t n = showPaint(p)) all.push_back(n);
        if (p.slot == kPaintRims) for (const uint32_t s : {0x8AC08784u, 0x5DEA4CACu, 0x838441F1u}) if (const uint32_t n = showPaint({s, p.r, p.g, p.b})) all.push_back(n);  // each part of the rim by itself
    }
    for (int a = 0; a < 2; ++a) if (const uint32_t p = showStep(kShowLow[a], c.low[a])) all.push_back(p);
    if (c.neon[0] + c.neon[1] + c.neon[2]) all.push_back(kShowNeon);
    return all;
}
void showGuard(const Vehicle& v) {  // until somebody gets in
    ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(v, FALSE);
    VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(v, FALSE);
    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, FALSE);
}
void showOpen(const Vehicle& v) {  // the game's own way in, with its own prompt: a car nobody misses
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 1);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED_FOR_ALL_PLAYERS(v, FALSE);
    VEHICLE::SET_VEHICLE_IS_CONSIDERED_BY_PLAYER(v, TRUE);
    VEHICLE::SET_VEHICLE_UNDRIVEABLE(v, FALSE);
    VEHICLE::SET_VEHICLE_IS_STOLEN(v, FALSE);
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(v, FALSE);
}
// The game's own mark on cars that are not to become yours (its scripts put it on borrowed ones): a garage asks for it before it takes a car, the shops before
// they register one, and both then refuse in their own words. So none of these is ever stored, and there is never a second one.
constexpr int kNotToKeep = 0x34482059, kGamesOwn = 0x45EEBD7D;  // the second: the number the game gives a car that is yours
bool showMarked(const Vehicle& v) { return yes(DECORATOR::DECOR_EXIST_ON(v, kNotToKeep)) && yes(DECORATOR::DECOR_GET_BOOL(v, kNotToKeep)); }
bool showMark(const Vehicle& v) {
    if (!showMarked(v)) DECORATOR::DECOR_SET_BOOL(v, kNotToKeep, TRUE);
    return showMarked(v);
}
void showTaken(int i) {  // yours to drive
    Show& s = g_shows[i];
    ENTITY::FREEZE_ENTITY_POSITION(s.v, FALSE);
    ENTITY::SET_ENTITY_COLLISION(s.v, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(s.v, FALSE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(s.v, TRUE);
    VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(s.v, TRUE);
    VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(s.v, TRUE);
    VEHICLE::SET_VEHICLE_HANDBRAKE(s.v, FALSE);
    VEHICLE::SET_VEHICLE_LIGHTS(s.v, 0);
    PHYSICS::ACTIVATE_PHYSICS(s.v);
    VEHICLE::SET_VEHICLE_ENGINE_ON(s.v, TRUE, TRUE, FALSE);  // it was switched off by a script, so it is switched on by one, as the game's own scripts do
    carClean(s.v, g_showCars[size_t(i)].model);
    s.taken = s.solid = true, s.held = s.loose = s.under = false;
    util::log("skybase: show car %s is yours to drive; no garage takes it: %s", g_showCars[size_t(i)].plate, showMark(s.v) ? "marked" : "NOT MARKED");
}
void showLights(int i) {
    const ShowCar& c = g_showCars[size_t(i)];
    const Vehicle v = g_shows[i].v;
    const bool neon_ = c.neon[0] + c.neon[1] + c.neon[2] > 0;
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE);
    VEHICLE::SET_VEHICLE_LIGHTS(v, c.lights || neon_ ? 2 : 1);
    if (neon_) g_shows[i].bike = !neon::colour(v, c.neon[0], c.neon[1], c.neon[2]), g_shows[i].under = g_shows[i].bike || !g_showStage.own;
}
void showPut(int i) {  // to the centimetre where it belongs, and still
    const ShowCar& c = g_showCars[size_t(i)];
    Show& s = g_shows[i];
    const float k = game::rotIsDegrees() ? 1.f : kDeg;
    ENTITY::FREEZE_ENTITY_POSITION(s.v, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(s.v, showWorld(c.x, c.y, s.z), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(s.v, v3(s.pitch * k, s.roll * k, showYaw(c) * k), 2, TRUE);
}
void showHubs(int i, float (&hub)[4]) {  // its wheels' middles over the plate; only right while it is drawn
    static const char* const kBones[] = {"wheel_lf", "wheel_rf", "wheel_lr", "wheel_rr"};
    const ShowCar& c = g_showCars[size_t(i)];
    const float zero = showWorld(c.x, c.y, 0).z;
    for (int k = 0; k < 4; ++k) {
        const int b = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(g_shows[i].v, int(util::joaat(kBones[k])));
        hub[k] = b < 0 ? 0.f : ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(g_shows[i].v, b).z - zero;
    }
}
void showDown(const Vehicle& v) {  // onto its springs
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, TRUE, 0, FALSE);
    PHYSICS::ACTIVATE_PHYSICS(v);
    VEHICLE::SET_VEHICLE_HANDBRAKE(v, TRUE);
}
double g_showMade = 0;    // when the last of them was put there
bool g_showLoose = true;  // the lab tries without
// The game lets the springs of a car you are far from go, and a frozen one never finds them again: its wheels then hang through the floor. So each time you come
// near it is let down on its springs, handbrake on, and once it has come to rest it is held just as it stands. It never goes "back to where it belongs": a
// table that is a few cm off its real rest made that a nudge every other second.
void showStand(int i, double now) {  // from the watch, twice a second
    Show& s = g_shows[i];
    const ShowCar& c = g_showCars[size_t(i)];
    const Vector3 at = game::coords(s.v);
    const float far_ = game::dist(game::coords(game::me()), at);
    const bool want = g_showLoose && far_ < (s.loose || s.held ? 34.f : 28.f);
    if (!want) {
        if (s.loose || s.held) s.loose = s.held = false, ENTITY::FREEZE_ENTITY_POSITION(s.v, TRUE);
        return;
    }
    if (!s.solid) ENTITY::SET_ENTITY_COLLISION(s.v, TRUE, TRUE, FALSE), s.solid = true;
    if (s.held) return;
    if (!s.loose) { s.was = at, s.loose = true, s.seat = now + 1.6; showDown(s.v); return; }
    if (at.z < showWorld(c.x, c.y, 0).z - 0.4f) {  // no floor under it yet
        util::log("skybase: show car %s found no floor", c.plate);
        showPut(i), s.loose = false;
        return;
    }
    if (now < s.seat || (ENTITY::GET_ENTITY_SPEED(s.v) > 0.02f && now < s.seat + 4.0)) return;
    ENTITY::FREEZE_ENTITY_POSITION(s.v, TRUE);
    s.held = true, s.loose = false;
    util::log("skybase: show car %s stands, %.3f m from where it was let down, %.3f m over the floor", c.plate, game::dist(at, s.was), at.z - showWorld(c.x, c.y, 0).z);
}
void showSwap(const Vehicle& old, const Vehicle& now) {  // from carHome(): the game put one of them away and it stands there under a new handle; still not to be kept
    for (Vehicle& v : g_showOut) if (v == old) { v = now, showMark(now), carClean(now, "show car, made anew"); return; }
}
Vehicle showDoor() {  // the one whose door you are at
    const Ped me = game::me();
    const Entity e = PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE);
    return e.valid() && game::exists(e) ? Vehicle(e) : Vehicle{};
}
void showDoors(double now) {  // every frame: let go as you reach for the door, wholly yours once you are in
    const Vehicle in = game::vehicle(), door = in.valid() ? Vehicle{} : showDoor();
    for (int i = 0; i < kShowCount; ++i) {
        Show& s = g_shows[i];
        if (!s.still || s.taken || !s.v.valid()) continue;
        if (in == s.v) { showTaken(i); continue; }
        if (door.valid() && door == s.v) {
            if (!s.opening) s.opening = now, s.held = false, s.loose = true, ENTITY::FREEZE_ENTITY_POSITION(s.v, FALSE), VEHICLE::SET_VEHICLE_HANDBRAKE(s.v, TRUE);
            s.freed = now;
        } else if (s.opening && now - s.freed > 1.0) s.opening = 0, s.seat = now + 1.0;  // you thought better of it: held again where it stands
    }
}
void showOutTick(double now) {  // the ones driven away
    static double s_next = 0;
    if (g_showOut.empty() || (now < s_next && s_next - now < 3.0)) return;
    s_next = now + 1.0;
    const Vehicle in = game::vehicle();
    const Vector3 you = game::coords(game::me());
    g_showOut.erase(std::remove_if(g_showOut.begin(), g_showOut.end(), [&](const Vehicle& v) {
        if (!game::exists(v)) return true;
        showMark(v);
        if (v == in || v == g_car || v == g_carLeft || game::dist(you, game::coords(v)) < 250.f || game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1))) return false;
        util::log("skybase: a show car left behind is cleared away, %.0f m off", game::dist(you, game::coords(v)));
        gone(v);
        return true;
    }), g_showOut.end());
}
int showMake(int epoch = g_showEpoch) {  // worker fiber: all whose model is in, together. About 4 s. epoch: of the visit it is for
    const auto off_ = [&] { return epoch != g_showEpoch || g_cancel; };
    std::vector<int> now_;
    for (int i = 0; i < kShowCount && !off_(); ++i) {
        Show& s = g_shows[i];
        if (s.v.valid() || s.bad || !showModel(i) || !scriptRoom(1)) continue;
        const ShowCar& c = g_showCars[size_t(i)];
        const uint64_t key = util::modelKey(c.model);
        beat(14.0);
        Vehicle v;
        const bool ok = game::createVehicle(key, showWorld(c.x, c.y, 0.75f), std::remainder(showYaw(c) * kDeg, 6.2831853f), &v) && game::exists(v);
        game::releaseModel(key);
        if (!ok) { s.bad = true; util::log("skybase: show cars: %s was not made", c.model); continue; }
        if (off_()) { gone(v); break; }
        s = Show{}, s.v = v, s.in = true, s.z = c.rest[0], s.pitch = c.rest[1], s.roll = !strcmp(c.model, "carbonrs") ? -15.f : 0.f;  // on its stand
        ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
        showPut(i), showGuard(v), showOpen(v);
        now_.push_back(i);
    }
    if (now_.empty() || off_()) return 0;
    for (const double end = util::now() + 5.0; vshop::nocatAll(kShowLow[0]).empty() && util::now() < end && !off_();) pause(0.05);  // the game's part list is read once a session
    pause(0.1);
    const auto each = [&](auto f) { for (const int i : now_) if (!off_() && game::exists(g_shows[i].v)) f(i, g_shows[i], g_showCars[size_t(i)]); };
    each([&](int, Show& s, const ShowCar& c) {
        const std::vector<uint32_t> want = showParts(c);
        for (const uint32_t slot : kBare) {
            if (std::any_of(want.begin(), want.end(), [&](uint32_t p) { return vshop::slotOf(p) == slot; })) continue;
            if (const int64_t is = vshop::readSlot(s.v, slot); is > 0) {
                ::removeVehiclePart(s.v, uint32_t(is));
                if (slot == 0xE7A4B1F5u || slot == 0x8D48FD33u) util::log("skybase: show cars: %s came with %s: off", c.model, vshop::partName(uint32_t(is)).c_str());
            }
        }
        uint32_t on[600];
        const int n = std::clamp(::getVehicleParts(s.v, on, 600), 0, 600);
        for (int k = 0; k < n; ++k) for (const char* w : {"Damaged", "Replacement Part", "Rust", "Door ", "Style "})  // a door or a wing from the scrapyard, in another colour, as street cars have them
            if (vshop::partName(on[k]).rfind(w, 0) == 0 && std::find(want.begin(), want.end(), on[k]) == want.end()) { ::removeVehiclePart(s.v, on[k]); break; }
        for (const uint32_t p : want) showFit(s.v, p, 0);
        WAIT(0);
    });
    bool again = true;
    for (int way = 0; way < 3 && again; ++way) {  // what came off with another part goes on again
        pause(0.3);
        again = false;
        each([&](int, Show& s, const ShowCar& c) {
            for (const uint32_t p : showParts(c)) if (!showFit(s.v, p, way)) again = true, util::log("skybase: show cars: %s: %s %08X again, way %d", c.model, vshop::partName(p).c_str(), p, way);
        });
    }
    pause(0.35);
    each([&](int, Show& s, const ShowCar& c) {
        if (std::memcmp(c.wheels[0], kStockWheel, sizeof kStockWheel) || std::memcmp(c.wheels[1], kStockWheel, sizeof kStockWheel))
            if (!nocat::ported_stance::nocatShow(s.v, c.wheels)) util::log("skybase: show cars: the wheels of %s can't be set", c.model);
        VEHICLE::SET_VEHICLE_DIRT_LEVEL(s.v, c.dirt);
    });
    int n = 0;
    each([&](int i, Show& s, const ShowCar&) { showPut(i), showGuard(s.v), showOpen(s.v), showMark(s.v), carClean(s.v, g_showCars[size_t(i)].model), showLights(i), s.still = true, ++n; });
    g_showMade = util::now();
    return n;
}
void stayShowPut();  // ported_skybase_stays.inl
void showIn() {  // worker fiber, behind the black, the floor holds: at most 6 s for the models, then they stand before you see them
    if (!showHall()) return;
    const double t0 = util::now();
    const int epoch = g_showEpoch;
    const auto all = [] { bool ok = true; for (int i = 0; i < kShowCount; ++i) ok = (g_shows[i].bad || showModel(i)) && ok; return ok; };
    while (!all() && util::now() - t0 < 6.0 && !g_cancel) pause(0.05);
    if (g_cancel || !g_on || epoch != g_showEpoch) return;  // the way up came to nothing meanwhile
    g_showBusy = true;
    const int n = showMake(epoch);
    stayShowPut();
    g_showBusy = false;
    util::log("skybase: %d of %d show cars after %.1f s", n, kShowCount, util::now() - t0);
}
struct Drove { bool on = false; double from = 0, down = 0; Vehicle car{}; } g_drove;  // off the edge in one of them; car: kept whole until you stand
// The booster: from the last metres of the lane to the lip of the ramp a car you drive is pushed along its own nose, and on for a moment in the air. Only
// forwards, only straight along the ramp, never with your foot on the brake. As Horn Boost does it: the speed alone, so nothing can turn the car over.
constexpr float kBoostFrom = -6.f, kBoostPush = 26.f, kBoostRamp = 26.f, kBoostAir = 42.f;  // where it begins; m/s each second; up to so many m/s on the ramp, and past the lip
constexpr OwnArea rampArea() { for (const OwnArea& a : kOwnAreas) if (std::string_view(a.name) == "ramp") return a; return {"", 0, 0, 0, 0, 0}; }
constexpr OwnArea kRamp = rampArea();
static_assert(kRamp.x0 < kRamp.x1 && kRamp.x1 < kBoostFrom, "the ramp runs to -x");
struct Boost {
    double last = 0, began = 0, lip = 0, shown = 0;  // last: pushed; lip: left the ramp; shown: the game's own nitrous look is on since
    float foot = 0, off = 0, up = 0, roll = 0, high = 0;  // speed at the foot and at the lip, its climb there, the most it leaned, the highest point
    Vector3 at{};                                          // of the lip
} g_boost;
constexpr uint64_t kLookLoad = 0xD4042B270C1FC6CDull, kLookPlay = 0x4750A74C6472A2B3ull, kLookStop = 0x0A91EC79125A3413ull;  // as on the Effects page (extras_fun.cpp)
void boostLook(bool on, double now) {
    static const bool ok = game::nativeOk(kLookLoad) && game::nativeOk(kLookPlay) && game::nativeOk(kLookStop);
    static const uint32_t look = util::joaat("Vehicle_NitrousBoost");
    if (!ok || on == (g_boost.shown > 0)) return;
    if (on) vh::invoke<void>(kLookPlay, look), g_boost.shown = now;
    else vh::invoke<void>(kLookStop, look), g_boost.shown = 0;
}
void boostTick(double now, const Ped& me) {  // every frame
    static double s_was = 0;
    const float dt = float(std::clamp(now - std::exchange(s_was, now), 0.0, 0.05));
    if (g_boost.shown && (now - g_boost.last > 0.5 || now - g_boost.shown > 4.0)) boostLook(false, now);
    const Vehicle car = game::vehicle();
    if (!car.valid() || !alive(me) || g_showStage.own || !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == me)) return;
    const Vector3 w = game::coords(car), r = toRoom(w), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car), nose = spin(f, v3(0, 0, -g_yaw));
    if (g_boost.lip && now - g_boost.lip < 30.0) g_boost.high = std::max(g_boost.high, r.z);
    if (r.x > kBoostFrom || r.x < kRamp.x0 - 45.f || r.z < -0.6f || r.y < kRamp.y0 - 4.f || r.y > kRamp.y1 + 4.f) return;
    if (r.x > kBoostFrom - 3.f && game::nativeOk(kLookLoad)) vh::invoke<void>(kLookLoad, util::joaat("Vehicle_NitrousBoost"));
    const bool past = r.x < kRamp.x0 - 2.4f;  // its back wheels have left the lip
    const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, car, FALSE), side = spin(v3(0, 1, 0), v3(0, 0, g_yaw));
    const float level = std::hypot(nose.x, nose.y), along = v.x * f.x + v.y * f.y + v.z * f.z;
    if (!past) {
        if (r.x < kRamp.x1 && !g_boost.foot) g_boost.foot = along;
        const Vector3 right = toRoom(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, v3(1, 0, 0)));
        g_boost.roll = std::max(g_boost.roll, std::fabs(std::asin(std::clamp(right.z - toRoom(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, Vector3{})).z, -1.f, 1.f))) / kDeg);
        g_boost.lip = 0;
    } else if (!g_boost.lip) {
        if (now - g_boost.last > 0.6) return;  // it never was on the ramp
        g_boost.lip = now, g_boost.off = along, g_boost.up = std::asin(std::clamp(nose.z, -1.f, 1.f)) / kDeg, g_boost.at = w, g_boost.high = r.z;
        ENTITY::SET_ENTITY_ANGULAR_VELOCITY(car, Vector3{});  // the ramp's curve goes on turning it: that would be a somersault
        util::log("skybase: off the ramp at %.1f m/s, %.0f degrees up, y %.1f; %.1f m/s at its foot, leaned %.0f degrees at most", along, g_boost.up, r.y, g_boost.foot, g_boost.roll);
    }
    if (past ? now - g_boost.lip > 0.9 : r.y < kRamp.y0 - 0.2f || r.y > kRamp.y1 + 0.2f || level < 0.5f || -nose.x / level < 0.97f || along < 1.f || yes(ENTITY::IS_ENTITY_IN_AIR(car))) return;
    if (std::max(PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_BRAKE")), PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_CAR_BRAKE"))) > 0.15f || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_HANDBRAKE")) > 0.5f) return;
    if (now - g_boost.last > 1.0) {
        g_boost = Boost{0, now, 0, g_boost.shown};
        util::log("skybase: the booster has you at x %.1f, %.1f m/s", r.x, along);
        if (ui::usingPad()) PAD::SET_CONTROL_SHAKE(0, 700, 160);
    }
    g_boost.last = now;
    boostLook(true, now);
    const float push = std::clamp((past ? kBoostAir : kBoostRamp) - along, 0.f, kBoostPush * dt);
    const float drift = past ? 0.f : (v.x * side.x + v.y * side.y) * std::min(1.f, 2.5f * dt);  // and off the sideways part a little: straight up it
    ENTITY::SET_ENTITY_VELOCITY(car, v3(v.x + f.x * push - side.x * drift, v.y + f.y * push - side.y * drift, v.z + f.z * push));
}
void boostLamps() {  // light running along the floor to the ramp, faster towards it
    if (g_showStage.own || toRoom(game::coords(game::me())).x < kRamp.x0 - 5.f || toRoom(game::coords(game::me())).z > 4.f) return;
    const float mid = (kRamp.y0 + kRamp.y1) / 2;
    const double t = util::now() * (g_boost.last && util::now() - g_boost.last < 0.6 ? 2.4 : 0.8);
    for (int k = 0; k < 3; ++k) {
        const float p = float(std::fmod(t + k / 3.0, 1.0)), x = kBoostFrom + (kRamp.x1 - kBoostFrom) * p * (0.4f + 0.6f * p);
        beam(toWorld(v3(x, mid, 0.35f)), 255, 70, 190, 3.2f, 900.f * std::sin(p * 3.1416f));
    }
}
void showWhole(const Vehicle& v);
void stayShowNote();  // ported_skybase_stays.inl
void showGone() {
    stayShowNote();
    showWhole(Vehicle{});
    boostLook(false, 0);
    g_drove = Drove{};
    ++g_showEpoch;
    for (int i = 0; i < kShowCount; ++i) {
        if (const Show& s = g_shows[i]; s.taken && game::exists(s.v) && (s.v == game::vehicle() || !nearBy(game::coords(s.v)))) g_showOut.push_back(s.v);  // out in the world
        else if (s.v.valid()) gone(s.v);
        else if (g_shows[i].in) game::releaseModel(util::modelKey(g_showCars[size_t(i)].model));
        g_shows[i] = Show{};
    }
}
float g_showLamp[2] = {4500.f, 800.f};  // how strong: the lamps of a plate, the glow under a car
float g_showGlow[4] = {6.f, 0.55f, 4.f, 1.f};  // the glow: how many lights along the car, how high, how far, and how many rows. From inside the car it spreads over the floor, low down it is a spot
void showLamps() {  // the light of its plate, from two corners so that both its sides are lit: the three plates next to you, the game draws only so many lights
    static const bool ok = game::nativeOk(0xF206D80B2D261FB3ull);
    if (!ok) return;
    const Vector3 you = game::coords(game::me());
    float far_[kShowCount];
    for (int i = 0; i < kShowCount; ++i) far_[i] = g_shows[i].still ? game::dist(you, showWorld(g_showCars[size_t(i)].x, g_showCars[size_t(i)].y, 1.f)) : 999.f;
    for (int i = 0; i < kShowCount; ++i) {
        const ShowCar& c = g_showCars[size_t(i)];
        if (far_[i] > 32.f) continue;
        const auto at = [&](float right, float ahead, float up) { const Vector3 r = spin(v3(right, ahead, 0), v3(0, 0, c.turn)); return showWorld(c.x + r.x, c.y + r.y, up); };
        const bool next = std::count_if(far_, far_ + kShowCount, [&](float d) { return d < far_[i]; }) < 3;
        if (c.lamp[0] && next && g_showLamp[0] > 0) for (const float k : {-1.f, 1.f}) beam(at(-2.6f * k, 2.9f * k, 2.5f), c.lamp[0], c.lamp[1], c.lamp[2], 8.f, g_showLamp[0] * (g_byDay ? 1.6f : 1.f));
        if (!g_shows[i].under || g_showLamp[1] <= 0) continue;
        const int m = !next ? 2 : g_shows[i].bike ? 3 : std::max(2, int(g_showGlow[0]));
        const float half = g_shows[i].bike ? 0.5f : 1.45f;
        const bool one = g_shows[i].bike || !next || g_showGlow[3] < 2.f;
        for (const float side : {-0.5f, 0.5f}) {
            if (side > 0 && one) break;
            for (int k = 0; k < m; ++k) beam(at(one ? 0.f : side, half * (2.f * k / (m - 1) - 1.f), g_showGlow[1]), c.neon[0], c.neon[1], c.neon[2], g_showGlow[2], g_showLamp[1]);
        }
    }
}
void showStaysClean(double now) {  // the game calls it stolen once you sit in it, and a workshop may bring a tracker back: looked at once a second
    static double s_next = 0;
    if (now < s_next && s_next - now < 3.0) return;
    s_next = now + 1.0;
    const Vehicle in = game::vehicle();
    if (!in.valid() || !game::exists(in) || !showMarked(in)) return;
    if (vtrackers::status(in) == "Fitted") { util::log("skybase: a show car got a tracker: off again"), carClean(in, "show car"); return; }
    if (yes(VEHICLE::IS_VEHICLE_STOLEN(in))) VEHICLE::SET_VEHICLE_IS_STOLEN(in, FALSE), util::log("skybase: the game called a show car stolen: cleared, now %d", yes(VEHICLE::IS_VEHICLE_STOLEN(in)));
}
void showTick(double now) {  // from step(), every frame
    showStaysClean(now);
    showOutTick(now);
    if (g_boost.shown && !g_on) boostLook(false, now);
    if (!g_on && !g_showStage.own) return;
    if (g_fly.on) { if (g_made.empty()) showGone(); return; }  // out of sight above you
    if (!lightsOwn()) showLamps(), boostLamps();  // else from the fiber of the lights, which misses no frame
    showDoors(now);
    boostTick(now, game::me());
    if (g_showBusy) return;
    if (now < g_showNext && g_showNext - now < 3.0) return;
    g_showNext = now + 0.5;
    if (g_leaving) return;
    for (int i = 0; i < kShowCount; ++i) {  // nothing is made anew while you are up here: an empty place stays empty
        Show& s = g_shows[i];
        const ShowCar& c = g_showCars[size_t(i)];
        if (!s.v.valid()) continue;
        if (!game::exists(s.v)) { s = Show{}, s.bad = true; util::log("skybase: show car %s is gone", c.plate); continue; }
        if (s.still) showMark(s.v);
        if (!s.still || s.taken) continue;
        if (!s.opening) showStand(i, now), showLights(i);
        if (!s.sign && c.sign) s.sign = nocat::extrasn::nocatSign(s.v, c.sign);  // the plate can be written once the car is drawn
    }
}
// Off the edge in one of them, or in any other car. You and the car are kept from harm on the way down and for a moment after; get out in the air and it is a jump like any
// other. Once you are down the room goes, as after a jump, and "Back From the Jump" still knows where you were.
void jump(const Ped& me);
void landed(const char* how);
bool showFlies() { return g_drove.on; }
void showWhole(const Vehicle& v) {  // the car you fly in takes no harm until you are kept from harm no longer: from 800 m onto a beach it would burn with you in it
    if (g_drove.car == v) return;
    const auto keep = [](const Vehicle& c, bool on) {  // invincible alone keeps no bumper on
        if (!c.valid() || !game::exists(c)) return;
        ENTITY::SET_ENTITY_INVINCIBLE(c, on);
        VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(c, !on);
        VEHICLE::SET_VEHICLE_CAN_BREAK(c, !on);
        VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(c, !on);
    };
    keep(g_drove.car, false);
    g_drove.car = v;
    keep(v, true);
}
void showLevel(const Vehicle& v) {  // left alone it comes down on its wheels; with the stick you still turn it as you like
    for (const char* c : {"INPUT_VEH_MOVE_LR", "INPUT_VEH_MOVE_UD", "INPUT_VEH_CAR_TURN_LR"}) if (std::fabs(PAD::GET_CONTROL_NORMAL(0, util::joaat(c))) > 0.25f) return;
    const Vector3 o = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, Vector3{}), t = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, v3(0, 0, 1)), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    const Vector3 up = v3(t.x - o.x, t.y - o.y, t.z - o.z);
    Vector3 w = v3(up.y * 1.8f, -up.x * 1.8f, 0);  // about up x the sky, so that the two meet
    if (up.z < 0) { const float n = std::max(0.05f, std::hypot(w.x, w.y)); w = n > 0.3f ? v3(w.x / n * 1.8f, w.y / n * 1.8f, 0) : v3(f.x * 1.8f, f.y * 1.8f, 0); }  // on its back: over its side
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v, w);
}
bool showDrove(double now, const Ped& me) {  // from step(), every frame; true: nothing else is to look after you
    const Vehicle in = game::vehicle();
    if (!g_drove.on) {
        if (!in.valid() || g_going || g_leaving || g_fly.on || !alive(me)) return false;
        const auto is = [m = game::modelOf(in)](uint64_t n) { return game::nativeOk(n) && yes(vh::invoke<BOOL>(n, m)); };
        if (is(0x535078529427C5E3ull) || is(0x6241EB3F464A92E9ull)) return false;  // a plane, a helicopter: they fly on their own (rangeTick)
        const bool shot = g_boost.lip && now - g_boost.lip < 5.0;  // off the ramp, whatever you drive: kept from harm from the lip on
        if (!shot && toRoom(game::coords(me)).z > -3.f) return false;
        g_drove = Drove{true, now, 0};
        showWhole(in);
        g_fly = Fly{};
        g_fly.p = me, g_fly.from = now, shield(me, true);
        util::log("skybase: off the edge in a car, at %.1f, %.1f", toRoom(game::coords(me)).x, toRoom(game::coords(me)).y);
    }
    const auto over = [](const char* how) { showWhole(Vehicle{}); g_drove = Drove{}; landed(how); return true; };
    if (!(me == g_fly.p)) return over("another character");
    if (teleport::busy()) return true;
    if (inRoom(toRoom(game::coords(me)))) {  // taken back up by something else of the menu
        showWhole(Vehicle{}), g_drove = Drove{}, shield(me, false), g_fly = Fly{};
        return false;
    }
    if (!alive(me)) return over("you went down");
    const bool air = now - g_drove.from < 45.0 && in.valid() ? yes(ENTITY::IS_ENTITY_IN_AIR(in)) && !yes(ENTITY::IS_ENTITY_IN_WATER(in)) : yes(ENTITY::IS_ENTITY_IN_AIR(me));
    if (!air && in.valid() && !g_drove.down && now - g_drove.from < 1.5) return true;  // the game has not noticed yet that you fly
    if (air && !in.valid() && !g_drove.down) {  // you bailed out; or a leave that is already running put you out of it: then that one looks after you
        showWhole(Vehicle{}), g_drove = Drove{}, shield(me, false);
        if (g_going || g_leaving) { g_fly = Fly{}; return false; }
        jump(me);
        return true;
    }
    if (air && !g_drove.down) { if (now - g_drove.from > 1.0) showLevel(in); return true; }
    if (!g_drove.down) g_drove.down = now, util::log("skybase: down after %.1f s, the car at %.0f of 1000", now - g_drove.from, in.valid() ? VEHICLE::GET_VEHICLE_ENGINE_HEALTH(in) : 0.f), g_boost.lip ? util::log("skybase: %.0f m from the lip, %.1f m up at the highest", std::hypot(game::coords(me).x - g_boost.at.x, game::coords(me).y - g_boost.at.y), g_boost.high) : void();
    return now - g_drove.down < 3.0 ? true : over("came down in a car");
}
}
bool showCar(const Vehicle& v) {  // for nearcar.cpp: nothing of ours is offered at one of these; for mygarage.inl: it is never saved
    return v.valid() && (std::any_of(std::begin(g_shows), std::end(g_shows), [&](const Show& s) { return s.v.valid() && s.v == v; }) || std::find(g_showOut.begin(), g_showOut.end(), v) != g_showOut.end());
}
namespace {
