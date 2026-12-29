// Load Where You Saved. When the game writes a save, where you are goes into our own file (save_spots.ini). When a save is loaded, the
// spot that belongs to it (same character, same game date and time, same cash) is found and you're put there. The save itself is never touched.
struct Spot {
    int lead = -1, day = 0, month = 0, year = 0, minute = 0, wanted = 0, hp = 0, most = 0;
    int64_t cash = 0;
    Vector3 at{}, carAt{};
    float deg = 0, carDeg = 0;
    bool drove = false, mission = false;
    std::string car;          // the car you were in, as My Garage writes one
    Vehicle live{};
    double when = 0;          // our clock
    uint64_t wrote = 0;       // Windows' clock
};
bool g_spotOn = true;
std::deque<Spot> g_seen;      // the last 20 seconds
std::vector<Spot> g_spots;    // what's in the file, newest last
constexpr size_t kMostSpots = 60;
double g_seenNext = 0, g_filesNext = 0, g_goneSince = -1, g_hereSince = -1, g_ranAt = -100;
uint64_t g_files = 0;
std::wstring g_dir;
bool g_dirAsked = false, g_ran = false, g_busySpot = false, g_loaded = false;
int g_wait = 0;               // 1: a save was just loaded and its spot isn't looked for yet; 2: it is known, and a mission may still begin
constexpr double kWatch = 4.0;  // so long nothing may begin before you're moved
Spot g_goal;                  // 2: the spot
Vector3 g_loadedAt{};         // 2: where the game put you
double g_due = 0;             // 2: then you're moved
bool missionRuns() {
    return weatherfix::missionNow() == 1;
}
Spot g_first;                 // the first look at the loaded game
std::string g_spotSaid = "nothing loaded";

std::wstring spotPath() { return util::dataDir() + L"save_spots.ini"; }
uint64_t windowsNow() { FILETIME f; GetSystemTimeAsFileTime(&f); return uint64_t(f.dwHighDateTime) << 32 | f.dwLowDateTime; }
int64_t cashNow() {
    static const auto f = reinterpret_cast<int64_t (*)(int)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "moneyGet")));
    return f ? f(0) : -1;
}
std::string spotText(const Spot& s) {
    return util::fmt("%d;%d;%d;%d;%d;%lld;%.3f,%.3f,%.3f,%.4f;%d;%d;%d;%d;%d;%.3f,%.3f,%.3f,%.4f;", s.lead, s.day, s.month, s.year, s.minute, (long long)s.cash, s.at.x, s.at.y, s.at.z, s.deg,
                     s.hp, s.most, s.wanted, int(s.drove), int(s.mission), s.carAt.x, s.carAt.y, s.carAt.z, s.carDeg) + s.car;
}
bool spotRead(const std::string& t, Spot* s) {
    long long cash = 0;
    int drove = 0, mission = 0, end = 0;
    if (sscanf(t.c_str(), "%d;%d;%d;%d;%d;%lld;%f,%f,%f,%f;%d;%d;%d;%d;%d;%f,%f,%f,%f;%n", &s->lead, &s->day, &s->month, &s->year, &s->minute, &cash, &s->at.x, &s->at.y, &s->at.z, &s->deg,
               &s->hp, &s->most, &s->wanted, &drove, &mission, &s->carAt.x, &s->carAt.y, &s->carAt.z, &s->carDeg, &end) < 19 || !end) return false;
    s->cash = cash, s->drove = drove != 0, s->mission = mission != 0, s->car = t.substr(size_t(end));
    return std::isfinite(s->at.x) && std::isfinite(s->at.y) && std::isfinite(s->at.z);
}
void spotsLoad() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(spotPath());
    for (int i = 1, n = std::min(int(kMostSpots), ini.geti("count", 0)); i <= n; ++i) { Spot s; if (spotRead(ini.get(util::fmt("spot.%d", i)), &s)) g_spots.push_back(s); }
}
void spotsSave() {
    util::Ini ini;
    ini.seti("count", int(g_spots.size()));
    for (size_t i = 0; i < g_spots.size(); ++i) ini.set(util::fmt("spot.%d", int(i) + 1), spotText(g_spots[i]));
    ini.save(spotPath(), "# nocat.menu: where you were each time the game saved (Quality of Life > Load Where You Saved). Your saves aren't in here.\n");
}
Spot look(const Ped& me, double now) {
    Spot s;
    s.lead = game::lead();
    s.day = CLOCK::GET_CLOCK_DAY_OF_MONTH(), s.month = CLOCK::GET_CLOCK_MONTH(), s.year = CLOCK::GET_CLOCK_YEAR();
    s.minute = CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES();
    s.cash = cashNow();
    s.at = game::coords(me), s.deg = game::heading(me);
    const bool ufo = extrasn2::flyingUfo();
    if (ufo) {  // its hidden helicopter is no car of yours, and you'd start in mid-air: the ground or the sea below instead, or no spot at all
        float z = 0;
        bool low = game::groundZ(s.at, &z);
        alignas(16) float sea[4] = {};
        if (yes(WATER::GET_WATER_HEIGHT(s.at, reinterpret_cast<Any>(sea))) && std::isfinite(sea[0]) && sea[0] < s.at.z && (!low || sea[0] > z)) z = sea[0], low = true;
        if (low) s.at.z = z + 1.f; else s.lead = -1;
    }
    s.hp = ENTITY::GET_ENTITY_HEALTH(me), s.most = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
    s.wanted = PLAYER::GET_PLAYER_WANTED_LEVEL(me);
    s.mission = weatherfix::missionNow() == 1;
    if (!ufo && yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) {
        const Vehicle v = game::vehicle();
        if (game::exists(v)) s.live = v, s.drove = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me, s.carAt = game::coords(v), s.carDeg = game::heading(v);
    }
    s.when = now, s.wrote = windowsNow();
    return s;
}
void keepSpot(Spot s, const char* how) {
    if (s.lead < 0) return util::log("qol: a save while you're someone else: no spot kept");
    if (s.drove && game::exists(s.live)) s.car = vsaved::nocatCarText(s.live);
    spotsLoad();
    g_spots.erase(std::remove_if(g_spots.begin(), g_spots.end(), [&](const Spot& o) { return o.lead == s.lead && o.day == s.day && o.month == s.month && o.year == s.year && o.minute == s.minute; }), g_spots.end());
    g_spots.push_back(s);
    if (g_spots.size() > kMostSpots) g_spots.erase(g_spots.begin());
    spotsSave();
    util::log("qol: saved (%s): %s at %.1f %.1f %.1f, %02d:%02d on %d-%d, cash %lld%s%s", how, s.lead == 1 ? "Jason" : "Lucia", s.at.x, s.at.y, s.at.z, s.minute / 60, s.minute % 60, s.month, s.day,
              (long long)s.cash, s.car.empty() ? "" : ", in a car", s.mission ? ", in a mission" : "");
}
const Spot* spotFor(const Spot& f) {
    const Spot* best = nullptr;
    for (const Spot& s : g_spots)
        if (s.lead == f.lead && s.day == f.day && s.month == f.month && s.year == f.year && s.cash == f.cash && f.minute - s.minute >= -1 && f.minute - s.minute <= 12 && (!best || std::abs(f.minute - s.minute) <= std::abs(f.minute - best->minute))) best = &s;
    return best;
}
bool spotLate(const char* when) {  // a mission or a scene has begun: it has the say now
    if (!missionRuns() && !cutscene() && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return false;
    g_spotSaid = "a mission began";
    util::log("qol: a mission began %s: you stay where it wants you", when);
    return true;
}
void spotGo(Spot s) {  // worker fiber
    if (spotLate("before you were moved")) return;
    const Ped me = game::me();
    const float away = game::dist(game::coords(me), s.at);
    std::string car;
    if (away > 3.f) {
        teleport::Request r;
        r.to = s.at, r.mode = teleport::Mode::Exact, r.label = "where you saved", r.heading = true, r.headingRad = s.deg, r.remember = false, r.quiet = true;
        const teleport::Result done = teleport::land(r);
        if (!done.ok) { g_spotSaid = "couldn't get there"; return util::log("qol: the spot of this save couldn't be reached, you stay where the game put you"); }
    }
    if (spotLate("as you were moved")) return;
    if (!s.car.empty()) vsaved::nocatCarBack(s.car, s.carAt, s.carDeg, s.drove, &car);
    const Ped now = game::me();
    if (s.hp > 0 && s.most == ENTITY::GET_ENTITY_MAX_HEALTH(now, FALSE)) ENTITY::SET_ENTITY_HEALTH(now, std::max(s.hp, s.most / 5), Entity{}, FALSE, FALSE);
    if (s.wanted > 0 && PLAYER::GET_PLAYER_WANTED_LEVEL(now) < s.wanted) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(now, s.wanted);
    g_spotSaid = "put back";
    util::log("qol: put back where this save was made: %.1f %.1f %.1f (%.0f m away), wanted %d%s%s", s.at.x, s.at.y, s.at.z, away, s.wanted, car.empty() ? "" : ", car: ", car.c_str());
}
void spotPicked() { g_seen.clear(); g_wait = 0; g_files = 0; }

void spotTick(double now, const Ped& me, bool here) {
    if (!g_spotOn) return;
    static bool s_first = true;
    if (s_first && here) s_first = false, g_wait = 1, g_first = Spot{};  // the game just started: the menu only begins once you're in the world
    if (!here) { if (g_goneSince < 0) g_goneSince = now; g_hereSince = -1; g_seen.clear(); return; }
    if (g_goneSince >= 0) {  // a save was loaded, or the game just started
        if (now - g_goneSince > 1.0) g_wait = 1, g_first = Spot{};
        g_goneSince = -1;
    }
    if (g_hereSince < 0) g_hereSince = now;
    const bool free = yes(CAM::IS_SCREEN_FADED_IN()) && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) && !cutscene() && !yes(ENTITY::IS_ENTITY_DEAD(me));
    if (g_wait == 2) {
        const auto stop = [](const char* why) { g_wait = 0; g_spotSaid = why; util::log("qol: %s: you stay where you are", why); };
        if (missionRuns() || cutscene() || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return stop("a mission began");
        if (yes(ENTITY::IS_ENTITY_DEAD(me)) || game::dist(game::coords(me), g_loadedAt) > 25.f || now - g_hereSince > 60.0) return stop("you're on your way already");
        if (!free) { g_due = std::max(g_due, now + 1.5); return; }  // a black screen: a mission may be behind it
        if (now < g_due || jobs::busy()) return;
        g_wait = 0;
        g_busySpot = true;
        if (!jobs::post("Where you saved", [c = g_goal] { spotGo(c); g_busySpot = false; })) g_busySpot = false;
        return;
    }
    if (g_wait) {
        if (g_first.lead < 0 && cashNow() >= 0) g_first = look(me, now);
        if (now - g_hereSince > 60.0) { g_wait = 0; g_spotSaid = "gave up"; return; }
        if (!free || g_first.lead < 0 || jobs::busy() || now - g_hereSince < 1.0) return;
        g_wait = 0;
        spotsLoad();
        const Spot* s = spotFor(g_first);
        util::log("qol: loaded: %s at %.1f %.1f %.1f, %02d:%02d on %d-%d, cash %lld, mission %d: %s", g_first.lead == 1 ? "Jason" : "Lucia", g_first.at.x, g_first.at.y, g_first.at.z, g_first.minute / 60, g_first.minute % 60,
                  g_first.month, g_first.day, (long long)g_first.cash, weatherfix::missionNow(), s ? "its spot is known" : "no spot of this save");
        g_spotSaid = s ? "known" : "not known";
        if (!s || s->mission || missionRuns()) return;  // in a mission the game's own checkpoint is where you belong
        g_wait = 2, g_goal = *s, g_loadedAt = game::coords(me), g_due = now + kWatch;  // some missions begin a moment after the load
        return;
    }
    if (g_busySpot || now < g_seenNext) return;
    g_seenNext = now + 0.5;
    if (!free) return;
    g_seen.push_back(look(me, now));
    while (g_seen.size() > 40) g_seen.pop_front();
    const bool runs = failsafe::nocatAutosave() == 1;
    if (runs && !g_ran) g_ranAt = now;
    g_ran = runs;
    if (now < g_filesNext) return;
    g_filesNext = now + 2.0;
    if (!g_dirAsked) g_dirAsked = true, g_dir = nocat::ported_feel::nocatSaves();
    if (g_dir.empty()) return;
    uint64_t newest = 0;
    const uint64_t sum = nocat::ported_feel::nocatSavesNow(g_dir, &newest);
    const bool wrote = g_files && sum != g_files;
    g_files = sum;
    if (!wrote || g_seen.empty()) return;
    const Spot* pick = nullptr;  // where you were as it was written, or when it began
    for (const Spot& s : g_seen) if (now - g_ranAt < 20.0 ? std::fabs(s.when - g_ranAt) < 0.6 : s.wrote <= newest) pick = &s;
    keepSpot(pick ? *pick : g_seen.back(), now - g_ranAt < 20.0 ? "by itself" : "by you");
}

