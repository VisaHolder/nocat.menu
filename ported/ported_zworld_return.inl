// Zombie World: what you had when it began, and the way back to it. Included by ported_zworld.cpp. Nothing here takes anything from you: guns and
// ammo are only ever added, and your menu's own settings are never touched.
struct Gun { uint32_t w, type; int ammo; };
struct Stock {
    bool known = false, inCar = false, inAir = false, held = false, ran = true;
    int lead = -1, seat = -1, health = 0, stars = 0, most = 0, hour = 0, minute = 0, second = 0, day = 0;
    float heading = 0, carHeading = 0, armour = 0, engine = 0, body = 0, love = -1;
    int64_t cash = -1;
    Vector3 at{}, carAt{}, speed{};
    Vehicle car;
    uint64_t carKey = 0;
    std::string carIs;
    uint32_t hand = 0, sky = 0, skyTo = 0;  // skyTo: it was changing to that one
    float skyPart = 0;
    std::vector<Gun> guns;
} g_stock;
std::vector<Gun> g_atDeath;     // what you carried as you went down
int64_t g_cashAtDeath = -1;
std::vector<Gun> gunsOn(const Ped& p) {
    std::vector<Gun> out;
    if (!game::exists(p)) return out;
    for (const uint32_t w : weapons::carriedList(p)) {
        const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w);
        out.push_back({w, type, type ? WEAPON::GET_PED_AMMO_BY_TYPE(p, type) : 0});
    }
    return out;
}
int64_t cash() { int64_t n = -1; return wallet::read(&n) == wallet::Result::Ok ? n : -1; }
int clockSeconds() { return CLOCK::GET_CLOCK_HOURS() * 3600 + CLOCK::GET_CLOCK_MINUTES() * 60 + CLOCK::GET_CLOCK_SECONDS(); }
void takeStock() {  // before anything changes
    const Ped me = game::me();
    Stock s;
    s.known = true, s.lead = game::lead();
    s.at = game::coords(me), s.heading = game::heading(me);
    s.health = ENTITY::GET_ENTITY_HEALTH(me), s.armour = PED::VI_GET_PED_VITAL(me, 1);
    s.stars = PLAYER::GET_PLAYER_WANTED_LEVEL(me), s.most = PLAYER::GET_MAX_WANTED_LEVEL();
    s.hand = engine::weapon::held(toHandle(me)), s.guns = gunsOn(me), s.cash = cash();
    s.hour = CLOCK::GET_CLOCK_HOURS(), s.minute = CLOCK::GET_CLOCK_MINUTES(), s.second = CLOCK::GET_CLOCK_SECONDS(), s.day = CLOCK::GET_CLOCK_DAY_OF_MONTH();
    s.love = relation::current(), s.sky = skyOver(&s.skyTo, &s.skyPart);
    const Vehicle in = game::vehicle(), last = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    s.inCar = in.valid() && game::exists(in);
    s.car = s.inCar ? in : last.valid() && game::exists(last) && game::dist(game::coords(last), s.at) < 80.f ? last : Vehicle{};
    if (game::exists(s.car)) {
        s.carAt = game::coords(s.car), s.carHeading = game::heading(s.car), s.carKey = game::modelOf(s.car);
        s.engine = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(s.car), s.body = VEHICLE::GET_VEHICLE_BODY_HEALTH(s.car);
        if (s.inCar) for (int i = -1; i < 8 && s.seat < 0; ++i) if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(s.car, i) == me) { s.seat = i; break; }
        s.speed = going(s.car);
        s.inAir = s.inCar && yes(ENTITY::IS_ENTITY_IN_AIR(s.car));
    }
    g_stock = s;
    g_atDeath.clear();
}
std::vector<Entity> g_carsLate;  // street cars of yours from before: the game gets them back once you are 250 m away
void holdCar() {  // the game may not tidy it away while you're far from it
    Stock& s = g_stock;
    if (!game::exists(s.car)) return;
    s.carIs = vsaved::nocatNote(s.car);
    if (game::spawnedByKerosene(s.car)) return;  // the menu's own: it keeps those itself
    if (const auto k = std::find(g_carsLate.begin(), g_carsLate.end(), Entity(s.car)); k != g_carsLate.end()) g_carsLate.erase(k);  // still held from the last time
    else if (!game::streetEntity(s.car)) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(s.car, TRUE, TRUE);
    s.held = true;
}
void letCar(const Entity& car) {
    if (!game::exists(car) || game::spawnedByKerosene(car)) return;  // let go, one of the menu's would be lost to it
    Entity ref = car;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void freeCar() {  // not at once: the game would clear it away before your eyes
    if (!std::exchange(g_stock.held, false) || !game::exists(g_stock.car) || game::spawnedByKerosene(g_stock.car)) return;
    if (std::find(g_carsLate.begin(), g_carsLate.end(), Entity(g_stock.car)) != g_carsLate.end()) return;
    if (g_carsLate.size() >= 4) letCar(g_carsLate.front()), g_carsLate.erase(g_carsLate.begin());
    g_carsLate.push_back(g_stock.car);
}
void carsLateTick(double now) {  // once a second; 1e18: all of them now
    static double s_next = 0;
    if (g_carsLate.empty() || (now < s_next && s_next - now < 3.0)) return;
    const bool all = now > 1e17;
    if (!all) s_next = now + 1.0;
    if (!all && (zp::on() || g_state != kOff)) return;  // you are away, and come back to it
    const Vector3 you = game::coords(game::me());
    const Vehicle in = game::vehicle();
    for (size_t i = g_carsLate.size(); i-- > 0;) {
        const Entity e = g_carsLate[i];
        if (game::exists(e) && !all && (e == in || game::dist(game::coords(e), you) < 250.f)) continue;
        letCar(e);
        g_carsLate.erase(g_carsLate.begin() + long(i));
    }
}
bool yourCar(const Entity& v) { return (g_stock.known && g_stock.car.valid() && v == g_stock.car) || cityOwns(v); }

// Back what is missing, never less than you have now. Worker fiber.
int gunsBack(const std::vector<Gun>& had, const char* when) {
    const Ped me = game::me();
    if (!game::exists(me)) return 0;
    int gone_ = 0, topped = 0;
    std::vector<uint32_t> now = weapons::carriedList(me);
    for (const Gun& g : had) if (std::find(now.begin(), now.end(), g.w) == now.end()) ++gone_, weapons::giveTo(me, g.w);
    if (gone_) WAIT(200);
    for (const Gun& g : had) if (g.type && g.ammo > 0 && WEAPON::GET_PED_AMMO_BY_TYPE(me, g.type) < g.ammo) ++topped, WEAPON::SET_PED_AMMO_BY_TYPE(me, g.type, g.ammo, 0);
    if (gone_ || topped) util::log("zworld: %s: %d of %zu guns were missing and are back, ammo of %d filled up to what you had", when, gone_, had.size(), topped);
    return gone_;
}
void deathTick(bool down) {  // called while it's on: as you go down, and once you're up again
    static bool s_was = false;
    if (down && !s_was) g_atDeath = gunsOn(game::me()), g_cashAtDeath = cash();
    s_was = down;
}
void afterDeath() {  // two seconds after you're up again
    if (g_atDeath.empty() && g_cashAtDeath < 0) return;
    const int64_t was = std::exchange(g_cashAtDeath, -1), is = cash();
    if (was >= 0 && is >= 0 && is < was) util::log("zworld: the game took $%lld for the hospital, as it always does", (long long)(was - is));
    const std::vector<Gun> had = std::move(g_atDeath);
    g_atDeath.clear();
    if (!had.empty()) jobs::post("Your guns", [had] { gunsBack(had, "after you went down"); });
}

bool whole(const Vehicle& v) { return game::exists(v) && !yes(ENTITY::IS_ENTITY_DEAD(v)); }
void mend(const Vehicle& v) {
    VEHICLE::SET_VEHICLE_FIXED(v);
    VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
}
void putAt(const Entity& e, const Vector3& at, float heading) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, at, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(e, game::rotIsDegrees() ? heading * 57.2957795f : heading);
    ENTITY::SET_ENTITY_VELOCITY(e, Vector3{});
}
void outOfCar() {  // out of one that wasn't yours when it began: it stays where it is. Worker fiber
    const Vehicle v = game::vehicle();
    if (!v.valid() || (g_stock.inCar && v == g_stock.car)) return;
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);
    for (int i = 0; i < 20 && game::vehicle().valid(); ++i) WAIT(50);
}
// Your car whole again. One that can't be mended (burnt out) is built anew from what it was, once the wreck is gone: there are never two of them.
// One of your registered cars isn't: the game keeps that one and gives it back itself.
const char* carBack(uint32_t epoch) {
    Stock& s = g_stock;
    if (!s.car.valid() || !s.carKey) return "";
    const bool there = game::exists(s.car);
    if (there && !whole(s.car)) {
        mend(s.car);
        ENTITY::SET_ENTITY_HEALTH(s.car, std::max(1000, ENTITY::GET_ENTITY_MAX_HEALTH(s.car, FALSE)), Entity{}, FALSE, FALSE);
        for (int i = 0; i < 10 && !whole(s.car); ++i) { WAIT(50); if (epoch != g_epoch) return ""; }
        util::log("zworld: your car was wrecked: %s", whole(s.car) ? "mended" : "can't be mended");
    } else if (there && (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(s.car) < s.engine - 1.f || VEHICLE::GET_VEHICLE_BODY_HEALTH(s.car) < s.body - 1.f)) mend(s.car);
    if (whole(s.car)) return "";
    if (there && vsaved::nocatYours(s.car, 0.0)) return ". Your car burnt out: get it back from your garage";
    if (!there && s.carIs.empty()) return ". Your car is gone";
    if (!there && vsaved::nocatOwnModel(s.carKey)) return ". Your car is gone: get it back from your garage";
    if (there) gone(s.car);
    for (int i = 0; i < 20 && game::exists(s.car); ++i) { WAIT(50); if (epoch != g_epoch) return ""; }
    if (game::exists(s.car)) return ". Your car burnt out";
    Vehicle v;
    if (!game::loadModel(s.carKey, 4000)) return ". Your car burnt out";
    const bool ok = game::createVehicle(s.carKey, s.carAt, s.carHeading, &v) && game::exists(v);
    game::releaseModel(s.carKey);
    if (!ok) return ". Your car burnt out";
    s.car = v, s.held = false;  // made by the menu now, and kept by it
    vsaved::nocatFit(v, s.carIs);
    util::log("zworld: your car stands there again, built from what it was");
    return "";
}
void bodyBack() {  // health, armour, guns and what you held
    const Stock& s = g_stock;
    const Ped me = game::me();
    if (!s.known || !game::exists(me)) return;
    if (s.health > 0) ENTITY::SET_ENTITY_HEALTH(me, s.health, Entity{}, FALSE, FALSE);
    if (std::isfinite(s.armour) && s.armour >= 0.f) PED::VI_SET_PED_VITAL(me, s.armour, 1);
    gunsBack(s.guns, "at the end");
    if (s.hand && std::any_of(s.guns.begin(), s.guns.end(), [&](const Gun& g) { return g.w == s.hand; })) weapons::equip(me, s.hand);
    else if (const uint32_t fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me)) WEAPON::SET_CURRENT_PED_WEAPON(me, fists, TRUE, 0, FALSE, FALSE, 0);
}
// Where you were, as you were. Behind the loading screen, worker fiber. Its answer goes behind the closing words.
std::string takeBack(uint32_t epoch, bool* far_) {
    Stock& s = g_stock;
    const Ped me = game::me();
    *far_ = false;
    if (!s.known || !game::exists(me)) return "";
    if (freecam::active()) freecam::setActive(false);
    const float away = flat(game::coords(me), s.at);
    *far_ = away > 200.f;
    const std::string said = carBack(epoch);
    if (epoch != g_epoch) return said;
    const bool car = whole(s.car), driven = car && s.inCar;
    teleport::Request r;
    r.remember = false, r.quiet = true, r.label = "where you were", r.heading = true;
    r.mode = teleport::Mode::Exact;
    if (driven && game::vehicle() == s.car) r.to = s.carAt, r.headingRad = s.carHeading;
    else r.to = s.at, r.headingRad = s.heading;
    if (away > 2.f || std::fabs(game::coords(me).z - s.at.z) > 2.f) {
        teleport::land(r);
        if (epoch != g_epoch) return said;
    }
    if (car && (game::dist(game::coords(s.car), s.carAt) > 0.7f || !driven)) putAt(s.car, s.carAt, s.carHeading);
    if (driven && !(game::vehicle() == s.car)) {
        PED::SET_PED_INTO_VEHICLE(me, s.car, s.seat);
        for (int i = 0; i < 20 && !(game::vehicle() == s.car); ++i) { WAIT(50); if (epoch != g_epoch) return said; }
    }
    if (driven) putAt(s.car, s.carAt, s.carHeading);
    else if (!s.inCar) putAt(me, s.at, s.heading);
    if (driven && s.inAir) g_held = Held{s.car, s.speed};  // in a plane: it flies on as you're let go
    bodyBack();
    return said;
}
