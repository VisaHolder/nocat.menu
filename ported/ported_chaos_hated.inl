// ==== Whole City Hates You: the people around you, and the ones around them, come after you ====
// Everyone Hates You, SH1V3R718 (MIT), 45296bb.
namespace hated {
namespace {
bool g_want = false, g_on = false;
int g_most = 50, g_crowd = 3, g_traffic = 2;
bool g_drivers = true, g_police = true, g_storm = true;
constexpr float kRange = 1000.f, kCarSpeed = 40.f;  // m, m/s
constexpr double kLevels[] = {0, 20, 50, 90};
constexpr double kDriversAt = 15, kPoliceAt = 30;  // s: all at once was over in 4 seconds downtown, under a bus
constexpr int kAlwaysFight = 7, kAlwaysFlee = 8, kCharge = 16, kFightArmed = 23, kNoFlee = 43, kLeaveCars = 75, kEndlessClips = 107, kUseCar = 116;  // combat attributes of 1.0.2.1
constexpr int kDriveFlags = 0x80300;  // off road when avoiding, oncoming traffic, shortcuts; no stop for lights, cars or people
const char* const kLevelText[] = {"The whole block knows.", "Someone shared your address.", "Even your mom is on her way."};
const char* const kTaunts[] = {"There! Get them!", "Give me back my charger!", "You put pineapple on the pizza!", "We know you're the one who snores!",
                               "They never returned the shopping cart!", "You spoiled the ending!", "You replied \"k\" to my essay!", "They park across two spots!",
                               "You've owed me 5 bucks since 2013!", "Run them over!", "Save some for me!"};
struct Hater { Ped ped; Vehicle car; double next = 0, asked = -99, routed = -99; float stuck = 0, x = 0, y = 0; bool onFoot = false, driving = false; };
std::vector<Hater> g_all;
Ped g_me;
double g_time = 0, g_scan = 0, g_drive = 0, g_taunt = 0;
int g_level = 0, g_cars = 0, g_best = -1, g_stars = 0;
bool driversNow() { return g_drivers && g_time >= kDriversAt; }
bool g_weather = false, g_starred = false;
Hash g_weatherWas = 0;
std::string g_banner;
double g_bannerUntil = 0;

std::wstring file() { return util::dataDir() + L"wholecity.ini"; }
int best() {
    if (g_best < 0) { util::Ini ini; ini.load(file()); g_best = std::max(0, ini.geti("best_seconds", 0)); }
    return g_best;
}
// A thunderstorm, and the game's own weather again. Only when nobody chose a weather in the menu.
bool forced() { uint32_t persist = 0, other = 0; vh::invoke<void>(0x0A2C87B322A9F541ull, &persist, &other); return persist != 0; }
void storm(bool on) {
    if (on) {
        if (g_weather || !g_storm || weather::owned()) return;
        g_weatherWas = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        MISC::SET_WEATHER_TYPE(util::joaat("am_thunder"), TRUE, TRUE, FALSE, 0.f, 2, FALSE);
        g_weather = true;
    } else if (g_weather) {
        g_weather = false;
        if (weather::owned()) return;  // chosen in the menu meanwhile: that one stays
        MISC::CLEAR_OVERRIDE_WEATHER();
        MISC::CLEAR_WEATHER_TYPE_PERSIST();
        for (Hash h : {g_weatherWas, MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()})  // as weather.cpp lets go of one: set the cycle's way
            if (h && forced()) MISC::SET_WEATHER_TYPE(h, TRUE, FALSE, FALSE, 0.f, FALSE, FALSE);
    }
}
void trait(const Ped& p, int id, bool on) { PED::SET_PED_COMBAT_ATTRIBUTES(p, id, on ? TRUE : FALSE); }
void enrage(const Ped& p) {
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    trait(p, kAlwaysFlee, false);
    for (int id : {kAlwaysFight, kNoFlee, kFightArmed, kCharge, kLeaveCars, kUseCar, kEndlessClips}) trait(p, id, true);
    PED::SET_PED_COMBAT_ABILITY(p, 2);
}
Vehicle vehicleOf(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) ? Vehicle(PED::GET_VEHICLE_PED_IS_USING(p, FALSE)) : Vehicle{}; }
void calmDown(const Ped& p) {
    if (!alive(p)) return;
    for (int id : {kAlwaysFight, kNoFlee, kEndlessClips}) trait(p, id, false);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
    PED::SET_PED_KEEP_TASK(p, FALSE);
    const Vehicle v = vehicleOf(p);
    if (game::exists(v) && driverOf(v) == p) TASK::TASK_VEHICLE_DRIVE_WANDER(p, v, 12.f, 0x104083u, FALSE);
    else TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
}
// On foot: fight. Behind a wheel: drive() takes over.
void keepAngry(Hater& h, const Ped& target) {
    h.next = g_time + 1.0 + rnd(0.f, 0.5f);
    if (h.driving) return;
    const Vehicle v = vehicleOf(h.ped);
    if (driversNow() && !h.onFoot && game::exists(v) && driverOf(v) == h.ped) {
        h.car = v; h.driving = true; h.routed = -99; h.stuck = 0;
        return;
    }
    const bool fleeing = yes(PED::IS_PED_FLEEING(h.ped));
    if (fleeing || (!yes(PED::IS_PED_IN_COMBAT(h.ped, target)) && !yes(PED::IS_PED_IN_MELEE_COMBAT(h.ped)))) {
        enrage(h.ped);
        TASK::TASK_COMBAT_PED(h.ped, target, 0u, 16, 0, 0);
        h.next += 1.5;
    }
}
void scan(const Ped& me) {
    const Vector3 c = game::coords(me);
    for (size_t i = 0; i < g_all.size();) {
        if (g_time >= g_all[i].next) {
            if (!alive(g_all[i].ped)) { g_all.erase(g_all.begin() + long(i)); continue; }
            keepAngry(g_all[i], me);
        }
        ++i;
    }
    std::vector<std::pair<double, Ped>> askers;
    for (const Hater& h : g_all) if (g_time - h.asked > 4) askers.push_back({h.asked, h.ped});
    std::sort(askers.begin(), askers.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const Ped partner = vh::invoke<Ped>(0xDA47D31E9BE29968ull);  // _GET_PARTNER_PED
    int recruits = 0;
    auto take = [&](const Ped& p) {
        if (int(g_all.size()) >= g_most || recruits >= 40 || p == partner || !stranger(p, me) || !yes(PED::IS_PED_HUMAN(p))) return;
        if (!driversNow() && yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE))) return;
        if (std::any_of(g_all.begin(), g_all.end(), [&](const Hater& h) { return h.ped == p; })) return;
        const Vector3 at = game::coords(p);
        if (game::dist(at, c) > kRange) return;
        Hater h;
        h.ped = p; h.x = at.x; h.y = at.y;
        ++recruits;
        enrage(p);
        keepAngry(h, me);
        g_all.push_back(h);
    };
    auto around = [&](const Ped& who) {
        for (const Ped& p : game::pedsNear(who, 32)) take(p);
        if (driversNow()) for (const Vehicle& v : game::vehiclesNear(who, 32)) take(driverOf(v));
    };
    around(me);
    for (size_t i = 0; i < askers.size() && i < 8 && int(g_all.size()) < g_most; ++i) {  // the ones around the haters: the anger spreads outwards
        for (Hater& h : g_all) if (h.ped == askers[i].second) h.asked = g_time;
        if (game::exists(askers[i].second)) around(askers[i].second);
    }
    g_cars = int(std::count_if(g_all.begin(), g_all.end(), [](const Hater& h) { return h.driving; }));
}
// Far cars take the roads, close ones aim through you.
void drive(const Ped& me, float step) {
    const Vector3 p = game::coords(me), v = speedVector(me);
    for (Hater& h : g_all) {
        if (!h.driving) continue;
        if (!alive(h.ped) || !game::exists(h.car) || vehicleOf(h.ped) != h.car) { h.driving = false; h.next = 0; continue; }
        const Vector3 at = game::coords(h.car);
        const float mx = at.x - h.x, my = at.y - h.y;
        h.stuck = mx * mx + my * my < 0.25f ? h.stuck + step : 0.f;
        h.x = at.x; h.y = at.y;
        if (h.stuck > 4.f) {  // wedged against something: out, and on foot
            h.driving = false; h.onFoot = true; h.next = 0;
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(h.ped, FALSE, FALSE);
            continue;
        }
        float dx = p.x - at.x, dy = p.y - at.y;
        const float away = std::sqrt(dx * dx + dy * dy);
        if (away < 80.f) {
            const float lead = std::min(away / kCarSpeed, 1.5f);  // a moving target is led, and 15 m past it aimed at: no braking before the hit
            dx += v.x * lead; dy += v.y * lead;
            const float n = std::max(std::sqrt(dx * dx + dy * dy), 0.1f);
            TASK::TASK_VEHICLE_DRIVE_STRAIGHT_TO_POINT(h.ped, h.car, game::vec(at.x + dx + dx / n * 15.f, at.y + dy + dy / n * 15.f, p.z), kCarSpeed, 2.f, 0u, FALSE);
            h.routed = -99;
        } else if (g_time - h.routed > 3) {
            h.routed = g_time;
            TASK::TASK_VEHICLE_DRIVE_TO_COORD(h.ped, h.car, p, kCarSpeed, 0, 0u, kDriveFlags, 5.f, 60.f);
        }
    }
}
}  // namespace

void stop(const char* why) {
    if (!g_on) return;
    g_on = g_want = false;
    for (const Hater& h : g_all) calmDown(h.ped);
    g_all.clear();
    g_cars = 0;
    trafficCap(1.f);
    storm(false);
    const Ped me = game::me();
    if (g_police && !::player::state().neverWanted && game::exists(me)) {  // the stars you had before
        if (yes(ENTITY::IS_ENTITY_DEAD(me))) PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);  // the game ends the chase itself
        else if (g_stars <= 0) ::player::nocatClearStars();
        else { PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me); PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, g_stars); }
    }
    ended();
    if (why) util::notify("The city calms down: %s", why);
}
void start() {
    if (::player::state().everyoneIgnore) { g_want = false; return util::notify("Turn Everyone Ignores You off first"); }
    if (!begin("Whole City Hates You", stop)) { g_want = false; return; }
    g_on = true;
    g_me = game::me();
    g_all.clear();
    g_time = 0; g_level = 0; g_scan = 99; g_drive = 0; g_taunt = 6; g_cars = 0; g_bannerUntil = 0;
    best();
    trafficCap(float(std::max(1, g_traffic)));
    storm(true);
    g_stars = PLAYER::GET_PLAYER_WANTED_LEVEL(g_me);
    g_starred = false;
    say("Everyone saw what you did.", 4);
}
bool any() { return g_on || g_bannerUntil > util::now(); }
void toggle() { if (g_want) start(); else stop("you stopped it"); }
void tick(double now, float dt, const Ped& me) {
    if (now < g_bannerUntil && !g_on && !ui::hidden()) bar(g_banner, ui::accent());
    if (!g_on) return;
    if (me != g_me) return stop("you switched character");
    if (yes(ENTITY::IS_ENTITY_DEAD(me))) {
        const int lasted = int(g_time);
        g_banner = "You lasted " + clock(lasted);
        if (lasted > best()) {
            g_best = lasted;
            util::Ini ini;
            ini.seti("best_seconds", lasted);
            ini.saveSoon(file(), "# Whole City Hates You: your best time");
            g_banner += "   New record";
        }
        g_bannerUntil = now + 8;
        return stop(nullptr);
    }
    g_time += dt;
    if (g_level + 1 < int(sizeof(kLevels) / sizeof(*kLevels)) && g_time >= kLevels[g_level + 1]) {
        say(kLevelText[g_level++], 4);
        g_taunt = g_time + 7;
    } else if (g_time >= g_taunt) {
        g_taunt = g_time + whole(7, 12);
        if (!g_all.empty()) say(kTaunts[size_t(rand()) % (sizeof(kTaunts) / sizeof(*kTaunts))], 3);
    }
    if (g_police && !g_starred && g_time >= kPoliceAt && !::player::state().neverWanted) {
        g_starred = true;
        PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, 5);
        say("The police are in on it too.", 4);
    }
    if ((g_scan += dt) >= 0.5) { g_scan = 0; scan(me); }
    if ((g_drive += dt) >= 0.3) { drive(me, float(g_drive)); g_drive = 0; }
    PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(float(g_crowd));
    VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(float(g_traffic));
    if (!ui::hidden()) bar(util::fmt("%s    %d after you    %d in cars    Best %s", clock(g_time).c_str(), int(g_all.size()), g_cars, clock(best()).c_str()), kRed);
}
int build() {
    const int id = ui::create("Whole City Hates You");
    ui::get(id)
        .toggle("Start", &g_want, "Everyone in the streets around you attacks until you go down. Off calms them all again.", toggle).noSave()
        .info("Best Time", "The longest you lasted.", [] { return clock(best()); })
        .integer("People After You", &g_most, 10, 120, 10, "%d", "The most at once. Fewer runs smoother.")
        .toggle("Drivers Too", &g_drivers, "Drivers join after 15 seconds and try to run you over.")
        .toggle("Five Stars", &g_police, "The police join after 30 seconds. Your own stars are put back after.")
        .toggle("Thunderstorm", &g_storm, "A storm while it lasts. The game's own weather comes back after.")
        .integer("Fuller Streets", &g_crowd, 1, 3, 1, "%dx", "How many more people the game puts in the streets.")
        .integer("Fuller Roads", &g_traffic, 1, 3, 1, "%dx", "How much more traffic there is.");
    return id;
}
}  // namespace hated
