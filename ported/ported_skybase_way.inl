// The skybase: the way there and back. Included by ported_skybase.cpp. The black screen, a stay at the hospital, the car you came in and your guns, as the
// zombie city handles them (ported_zplace.cpp, ours).
// The black screen is the game's own fade, one for each name that asks for it: only the one who asked can take it back. So ours always goes again
// (at the latest by tick), and another's, as the game's at the hospital, is waited for and never cut short (Down).
extern double g_from;  // ported_skybase_room.inl: when the room was begun
struct Fade {
    static constexpr uint32_t kOurs = 0x5B3C1E47u;
    bool wanted = false, told = false;
    double since = 0, beat = 0, gone = 0, next = 0, last = 0;  // beat: the job behind it was still at work; last: how long the latest one took
    void light(int ms) { CAM::_0x4CEEDCC24AA10604(int(kOurs), ms, 0); }
    void out() { if (!std::exchange(wanted, true)) since = beat = util::now(), gone = 0, CAM::_0xF9D89F596FC8A650(int(kOurs), 350, 0, 0, 0, FALSE, 0, 0); }
    double lifts = 0;  // since when our own black goes away again
    bool veil = false;
    double covered = 0;  // ours is drawn since then, the game's still there too: the overlay needs a moment to show
    void cover() { if (wanted && !std::exchange(veil, true)) lifts = 0, covered = util::now(); }  // the game's picture again, under a black of our own: behind its own black the game finishes no props
    void draw(double now) {
        if (!veil) return;
        if (covered > 0 && now - covered > 0.3) covered = 0, wanted ? light(0) : void();
        if (!wanted && !lifts) lifts = now;
        const double a = lifts > 0 ? 1.0 - (now - lifts) / 0.6 : 1.0;
        if (a <= 0) { veil = false, lifts = 0; return; }
        ui::rect(0, 0, 1, 1, uint32_t(255 * a));
    }
    void in() {
        if (!std::exchange(wanted, false)) return;
        light(600), covered = 0;
        gone = util::now(), next = gone + 1.5, last = gone - since, told = false;
        util::log("skybase: the screen was black for %.1f s", last);
    }
    double ticked = 0;
    void tick(double now) {
        if (const double stood = now - std::exchange(ticked, now); wanted && stood > 1.0 && stood < 3600.0) {  // the pause menu: nothing of ours ran, so none of our clocks did
            since += stood, beat += stood, g_from += stood;
            util::log("skybase: everything stood still for %.1f s behind the black: not counted", stood);
        }
        draw(now);
        if (wanted && (now - beat > 6.0 || now - since > 40.0)) util::log("skybase: the screen was black too long (%.1f s, last sign of work %.1f s ago): the picture again, and stopped", now - since, std::max(0.0, now - beat)), g_cancel = true, in();
        if (wanted || gone <= 0 || now < next) return;
        next = now + 2.0;
        const bool black = yes(CAM::IS_SCREEN_FADED_OUT());
        if (black && now - gone < 60.0) {  // somebody else's, then
            light(0);
            if (!std::exchange(told, true)) util::log("skybase: still black %.1f s after ours went: a scene %d, a loading screen %d, a switch %d, you alive %d", now - gone, yes(AUDIO::_0x5729033625EDA6F2()), yes(vh::invoke<BOOL>(0x6F9A64F38E2B40A7ull)), yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()), alive(game::me()));
            return;
        }
        if (told) util::log("skybase: %s %.1f s after ours went", black ? "STILL black" : "the picture is there", now - gone);
        gone = 0;
    }
} g_fade;
void beat(double more) { g_fade.beat = std::max(g_fade.beat, util::now() + more); }  // more: what comes next doesn't say so for so long
void dark() {  // black before anything jumps
    g_fade.out();
    for (const double end = util::now() + 1.5; util::now() < end && !yes(CAM::IS_SCREEN_FADED_OUT());) pause(0.03);
}
bool cutscene() { constexpr uint64_t k = 0x5729033625EDA6F2ull; return game::nativeOk(k) && yes(vh::invoke<BOOL>(k)); }
bool loadingScreen() { constexpr uint64_t k = 0x6F9A64F38E2B40A7ull; return game::nativeOk(k) && yes(vh::invoke<BOOL>(k)); }
// You went down. The game takes you to a hospital, shows you there for some seconds, goes black again and plays a scene of its own; only after that is
// it done with you. Taking you away before that scene left the screen black. Seen from step(), waited for in undo().
struct Down {
    bool on = false, scene = false;
    double at = 0, up = 0;
    void tick(double now, const Ped& me) {
        if (!alive(me)) { on = true, scene = false, at = now, up = 0; return; }
        if (!on) return;
        const bool playing = cutscene(), frozen = yes(ENTITY::_IS_ENTITY_FROZEN(me));
        if (playing && !std::exchange(scene, true)) util::log("skybase: the game's scene at the hospital, %.1f s after you went down: it is left alone", now - at);
        if (playing || loading() || loadingScreen() || yes(CAM::IS_SCREEN_FADING_OUT())) up = 0;
        else if (up <= 0) up = now;
        const Vector3 p = game::coords(me);
        const bool here = nearBy(p);  // somebody got you up again right there
        const double need = here ? 2.0 : scene ? 1.5 : frozen ? 20.0 : 8.0;
        if ((up > 0 && now - up > need) || now - at > 90.0) {
            util::log("skybase: up again %.1f s after you went down (%s)", now - at, here ? "in the room" : scene ? "the scene is over" : up > 0 ? "no scene came" : "waited long enough");
            on = false;
        }
    }
} g_down;
// Far from you the game puts a car away and makes it anew when you come back: another handle, and whatever knew the old one has lost it. So your car comes
// along: frozen, unseen and touching nothing, 40 m under you. Its place at home is where it stood, to the centimetre.
void loosen(const Vehicle& v) {
    ENTITY::SET_ENTITY_COLLISION(v, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(v, g_carSeen);
    ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
}
void carAlong() {  // in the same frame as you, and again whenever you have got far from it
    if (!g_car.valid() || !game::exists(g_car) || game::vehicle() == g_car) return;
    const Vector3 you = game::coords(game::me());
    if (g_carAlong && game::dist(you, game::coords(g_car)) < 120.f) return;
    if (!g_carAlong) {
        if (game::dist(you, g_carAt) < 200.f) return;  // you haven't gone anywhere
        g_carAlong = true, g_carSeen = yes(ENTITY::IS_ENTITY_VISIBLE(g_car));
        ENTITY::SET_ENTITY_VISIBLE(g_car, FALSE);
        ENTITY::SET_ENTITY_COLLISION(g_car, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(g_car, TRUE);
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_car, game::vec(you.x, you.y, you.z - 40.f), FALSE, FALSE, FALSE, -1.0f);
}
void carToPlace() {  // still frozen: its ground may not be there yet
    if (!std::exchange(g_carAlong, false) || !game::exists(g_car)) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_car, g_carAt, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(g_car, g_carTurn, 2, TRUE);
    g_thaw = {g_car, g_carAt, g_carKey, g_carHeading, g_carIs};
}
// What differs between two notes of a car. The nitrous part is not his: Unlimited Nitrous puts it on as you sit in it and takes it off as you get out.
std::string partsDiffer(const std::string& was, const std::string& is) {
    const std::vector<std::string> a = util::split(was, '|'), b = util::split(is, '|');
    if (a.size() < 8 || b.size() < 8) return was.empty() ? "" : "its parts could not be read";
    const auto nitrous = [](const std::string& p) { return p == "587B20F4" || p == "1B6F6504"; };
    const auto list = [](const std::string& s) { std::vector<std::string> v; for (const std::string& x : util::split(s, ',')) if (!util::trim(x).empty()) v.push_back(util::trim(x)); return v; };
    std::string out;
    int n = 0;
    const auto add = [&](const std::string& t) { if (++n <= 10) out += (out.empty() ? "" : ", ") + t; };
    if (a[3] != b[3]) add("kit " + a[3] + " is " + b[3]);
    const std::vector<std::string> sa = list(a[6]), sb = list(b[6]), pa = list(a[7]), pb = list(b[7]);
    for (const std::string& x : sa) {
        const size_t k = x.find(':');
        if (k == std::string::npos || std::find(sb.begin(), sb.end(), x) != sb.end()) continue;
        std::string now = "nothing";
        for (const std::string& y : sb) if (y.compare(0, k + 1, x, 0, k + 1) == 0) now = y.substr(k + 1);
        if (!nitrous(x.substr(k + 1)) && !nitrous(now)) add("slot " + x.substr(0, k) + ": " + x.substr(k + 1) + " is " + now);
    }
    for (const std::string& x : pa) if (!nitrous(x) && std::find(pb.begin(), pb.end(), x) == pb.end()) add("part " + x + " is missing");
    return n > 10 ? out + util::fmt(" and %d more", n - 10) : out;
}
std::string noPreset(const std::string& note) {  // for a car that stands there: only what is missing, its version is on already
    std::string out;
    const std::vector<std::string> f = util::split(note, '|');
    for (size_t i = 0; i < f.size(); ++i) out += (i ? "|" : "") + (i == 4 ? std::string("00000000") : f[i]);
    return out;
}
Vehicle carThere(const Vector3& at, uint64_t key);
void letCarGo() {
    Entity ref = std::exchange(g_carLeft, Vehicle{});
    if (game::exists(ref)) ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void freeCar() {
    const Vehicle v = std::exchange(g_car, Vehicle{});
    if (!std::exchange(g_carHeld, false) || !game::exists(v)) return;
    if (!(g_carLeft == v)) letCarGo();
    g_carLeft = v;
}
Vehicle carThere(const Vector3& at, uint64_t key) {  // the same car under a new handle
    for (const Vehicle& v : game::nearbyVehicles(60.f, 64)) if (game::modelOf(v) == key && game::dist(game::coords(v), at) < 3.f) return v;
    return Vehicle{};
}
void showSwap(const Vehicle& old, const Vehicle& now);  // ported_skybase_cars.inl
// A car we made is nobody's stolen car: no tracker (a part some factory presets bring, trackers.cpp), no alarm, no key asked for. Its looks stay. Also when the
// menu's own No Trackers is off: that one is for cars you spawn. It does not become yours by this: nothing here is about owning.
void carClean(const Vehicle& v, const char* name) {
    if (!v.valid() || !game::exists(v)) return;
    VEHICLE::SET_VEHICLE_IS_STOLEN(v, FALSE);
    VEHICLE::SET_VEHICLE_ALARM(v, FALSE);
    if (vnokey::supported()) vnokey::unlock(v);
    const bool was = std::exchange(vtrackers::enabled(), true);
    vtrackers::watch(v, true, name);  // off now, looked for again after 1.5 and 5 s
    vtrackers::enabled() = was;
}
void carHome() {  // at home again, behind the black: your car stands where you left it, as you left it. Worker fiber
    if (!g_car.valid()) return;
    Vehicle same{};
    for (const double end = util::now() + 1.0;; pause(0.1)) {
        if (game::exists(g_car)) { same = g_car; break; }
        if (same = carThere(g_carAt, g_carKey); same.valid() || util::now() > end) break;
    }
    if (same.valid()) {
        for (const double end = util::now() + 3.0; util::now() < end && !yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(same));) pause(0.05);
        if (g_thaw.key) loosen(same), g_thaw = {};
        const bool other = !(same == g_car);
        if (other) {  // the menu goes on with it as the car it made
            for (Entity& e : const_cast<std::vector<Entity>&>(game::nocatMade())) if (e == g_car) e = same;
            showSwap(g_car, same);
            g_car = same, g_carHeld = false;
        }
        std::string differs = partsDiffer(g_carIs, vsaved::nocatNote(same));
        util::log("skybase: your car is there%s, %.2f m from its place; parts and colours: %s", other ? ", under a new handle" : "", game::dist(game::coords(same), g_carAt), differs.empty() ? "as they were" : differs.c_str());
        if (differs.empty() || g_carIs.empty()) return;
        beat(6.0);
        vsaved::nocatFit(same, noPreset(g_carIs));
        pause(0.3);
        differs = partsDiffer(g_carIs, vsaved::nocatNote(same));
        return util::log("skybase: put back on it: %s", differs.empty() ? "everything" : ("not all: " + differs).c_str());
    }
    g_thaw = {};
    if (g_carIs.empty() || vsaved::nocatOwnModel(g_carKey)) {  // never two of a registered one
        util::log("skybase: your car is gone%s", g_carIs.empty() ? "" : ": it is one of your registered cars");
        return util::notify("Your car is gone%s", g_carIs.empty() ? "" : ": get it back from your garage");
    }
    Vehicle v;
    const bool ok = game::loadModel(g_carKey, 4000) && game::createVehicle(g_carKey, g_carAt, g_carHeading, &v) && game::exists(v);
    game::releaseModel(g_carKey);
    if (ok) vsaved::nocatFit(v, g_carIs), showSwap(g_car, v), g_car = v, g_carHeld = false;
    util::log("skybase: the game had taken your car away: %s", ok ? "it stands there again, built from what it was" : "it could not be made again");
    if (!ok) util::notify("Your car is gone");
}
bool inCar() { return yes(PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE)); }
bool onFoot() {  // out of whatever you sit in. Clearing your tasks does not do it for you, only for others: so one way after the other. Worker fiber
    const Vehicle v = game::vehicle();
    if (!v.valid() && !inCar()) return true;
    const double t0 = util::now();
    static const char* const k[] = {"put beside it", "told to be out at once", "told to get out", "tasks cleared"};
    for (int i = 0; i < 4; ++i) {
        const Ped me = game::me();
        if (i == 0) game::teleport(me, game::exists(v) ? game::offset(v, -1.9f, 0.2f, 0.3f) : game::coords(me));
        else if (i < 3) TASK::TASK_LEAVE_ANY_VEHICLE(me, 0, i == 1 ? 16 : 0);
        else TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
        for (const double end = util::now() + (i == 2 ? 3.5 : 0.8); util::now() < end && inCar();) pause(0.05);
        if (inCar()) continue;
        for (const double end = util::now() + 0.5; util::now() < end && game::vehicle().valid();) pause(0.05);
        util::log("skybase: out of the vehicle after %.1f s: %s", util::now() - t0, k[i]);
        return true;
    }
    util::log("skybase: you did not get out of the vehicle in %.1f s", util::now() - t0);
    return false;
}
std::vector<Gun> gunsOn(const Ped& p) {
    std::vector<Gun> out;
    for (const uint32_t w : weapons::carriedList(p)) { const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w); out.push_back({w, type, type ? WEAPON::GET_PED_AMMO_BY_TYPE(p, type) : 0}); }
    return out;
}
void gunsBack() {  // what the hospital kept. Only ever adds
    const std::vector<Gun> had = std::exchange(g_guns, {});
    const Ped me = game::me();
    const std::vector<uint32_t> now = weapons::carriedList(me);
    int n = 0;
    for (const Gun& g : had) if (std::find(now.begin(), now.end(), g.w) == now.end()) ++n, weapons::giveTo(me, g.w);
    if (n) pause(0.2);
    for (const Gun& g : had) if (g.type && g.ammo > 0 && WEAPON::GET_PED_AMMO_BY_TYPE(me, g.type) < g.ammo) WEAPON::SET_PED_AMMO_BY_TYPE(me, g.type, g.ammo, 0);
    if (n) util::log("skybase: %d of %zu guns were missing after you went down and are back", n, had.size());
}
