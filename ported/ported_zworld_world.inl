// Zombie World: what is taken away, and how each thing comes back. Included by ported_zworld.cpp.

// ---- the black screen, and standing still behind it ----
struct Fade {
    static constexpr uint32_t kOurs = 0x5D3A7720u;
    bool wanted = false;
    double since = 0;
    void out(int ms) { if (!std::exchange(wanted, true)) since = util::now(), CAM::_0xF9D89F596FC8A650(int(kOurs), ms, 0, 0, 0, FALSE, 0, 0); }
    void in(int ms) { if (std::exchange(wanted, false)) CAM::_0x4CEEDCC24AA10604(int(kOurs), ms, 0); }
    static bool black() { return yes(CAM::IS_SCREEN_FADED_OUT()); }
} g_fade;
void coverControls() {
    static const char* const k[] = {"INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_ENTER", "INPUT_ATTACK", "INPUT_AIM", "INPUT_JUMP", "INPUT_DUCK", "INPUT_VEH_EXIT", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE", "INPUT_VEH_MOVE_LR",
                                    "INPUT_VEH_ATTACK", "INPUT_VEH_AIM", "INPUT_PHONE", "INPUT_CONTEXT", "INPUT_SPECIAL_ABILITY", "INPUT_DETONATE"};
    for (const char* c : k) for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, util::joaat(c), TRUE);
}
struct Held { Entity e; Vector3 speed; };
Held g_held{};
void hold() {
    const Entity e = game::mover();
    if (g_held.e.valid() || !game::exists(e) || noclip::active() || freecam::active() || spooner::active()) return;
    g_held = Held{e, going(e)};
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
}
void letGo() {
    const Held h = std::exchange(g_held, Held{});
    if (!game::exists(h.e)) return;
    if (h.e == game::me() && player::state().freeze) return;
    ENTITY::FREEZE_ENTITY_POSITION(h.e, FALSE);
    if (h.e == game::vehicle() && std::hypot(h.speed.x, h.speed.y) > 3.f) ENTITY::SET_ENTITY_VELOCITY(h.e, h.speed);
}

// ---- the area loads again: the game looks somewhere else for a moment, then back ----
bool g_focused = false;
void focusBack() {
    if (!std::exchange(g_focused, false)) return;
    STREAMING::NEW_LOAD_SCENE_STOP();
    STREAMING::CLEAR_FOCUS();
}
bool reload(uint32_t epoch, float from, float to, bool away = true) {  // worker fiber; false: it ended meanwhile
    const Entity e = game::mover();
    const Vector3 here = game::coords(e);
    g_focused = true;
    step(from, "Loading the area");
    if (away && INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()) == 0) {  // indoors the room would go from under your feet
        STREAMING::SET_FOCUS_POS_AND_VEL(game::vec(here.x + (here.x > 0.f ? -1800.f : 1800.f), here.y, here.z + 30.f), Vector3{});
        for (int i = 0; i < 9; ++i) { WAIT(100); if (epoch != g_epoch) return false; step(from + (to - from) * 0.4f * float(i + 1) / 9.f); }
    }
    STREAMING::SET_FOCUS_POS_AND_VEL(here, Vector3{});
    STREAMING::NEW_LOAD_SCENE_START_SPHERE(here, 100.f, 0);
    for (int i = 0; i < 30; ++i) {
        STREAMING::REQUEST_COLLISION_AT_COORD(here);
        WAIT(100);
        if (epoch != g_epoch) return false;
        step(from + (to - from) * (0.4f + 0.5f * float(i + 1) / 30.f));
        if (i >= 5 && yes(STREAMING::IS_LOAD_SCENE_LOADED())) break;
    }
    focusBack();
    for (int i = 0; i < 50 && game::exists(e) && !yes(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e)); ++i) { WAIT(100); if (epoch != g_epoch) return false; }
    step(to);
    return true;
}

// ---- the game's saves: one before it starts, none while it is on ----
bool askForSave() {
    constexpr uint64_t kAsk = 0xC558FB942845F764ull;  // the game's own "save now"
    if (!game::nativeOk(kAsk) || failsafe::nocatDontSaving() || failsafe::savesHeld() || failsafe::nocatAutosave() != 0) return false;
    const bool ok = yes(vh::invoke<BOOL>(kAsk));
    util::log("zworld: asked the game for a save first: %s", ok ? "yes" : "it refused");
    return ok;
}

// ---- time, weather, lights ----
struct Sky { int hour, minute; const char* weather; };
constexpr Sky kSkies[] = {{20, 35, "am_veryfoggy"}, {18, 15, "am_haze"}, {14, 0, "am_overcast"}, {21, 30, "am_clear"}};
constexpr const char* kFogs[] = {"am_veryfoggy", "am_misty", "am_overcast"};  // the fog is part of the game's weathers: there is no switch for it alone
struct Mood { bool on = false, sky = false, owned = false; int hour = 0, minute = 0, second = 0; uint32_t was = 0; double lostAt = -1e9, freshAt = 0, look = 0, setAt = 0; const Sky* now = nullptr; const char* weather = nullptr; Vector3 at{}; int again = 0, fresh = 0; bool jumped = false; int atHour = 0, atMinute = 0; double calm = 0; int put = 0; bool yourHour = false, yourSky = false, ran = true; } g_mood;  // yourHour, yourSky: you picked another one meanwhile, it stays
uint32_t g_stockTo = 0, g_skyTo = 0;  // what it was changing to: goes on changing to it afterwards
float g_stockPart = 0;
uint32_t g_stockSky = 0;  // the weather over you as you asked for it
uint32_t g_skyWas = 0;    // that one again: held for a few of the game's hours, then the game goes on from it
double g_skyAt = 0, g_skyFree = 0;
constexpr double kSkyHeld = 240.0;
// The game keeps a plan of its weather and jumps to what that has for the hour at once, unless the one that was there is held for a while.
struct SkyState { uint32_t from = 0, to = 0; float part = 1.f; };  // part: how much of "to" is there
SkyState skyState() {
    SkyState s;
    s.from = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), s.to = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    alignas(16) uint32_t from[4] = {}, to[4] = {};
    alignas(16) float part[4] = {};
    if (!game::nativeOk(0xCBD0EB0DF539864Dull)) return s;
    MISC::GET_CURR_WEATHER_STATE(reinterpret_cast<Any>(from), reinterpret_cast<Any>(to), reinterpret_cast<Any>(part));
    if (from[0] == s.from && to[0] == s.to && part[0] >= 0.f && part[0] <= 1.f) s.part = part[0];
    return s;
}
std::string skySays() { const SkyState s = skyState(); return s.from == s.to ? util::fmt("%08X%s", s.to, weather::nocatHeld() ? ", held" : ", NOT held") : util::fmt("%08X to %08X, %.0f%%%s", s.from, s.to, s.part * 100.f, weather::nocatHeld() ? ", held" : ", NOT held"); }
bool skyFull() {  // the mood's weather is all there, not only on its way
    if (!g_mood.weather) return true;
    const uint32_t want = util::joaat(g_mood.weather);
    const SkyState s = skyState();
    return weather::nocatHeld() && s.to == want && (s.from == want || s.part >= 0.97f);
}
uint32_t skyOver(uint32_t* goesTo, float* there) {  // between two of them: the one that's more there
    if (const uint32_t kept = weather::nocatKept()) return kept;  // the one from before the last time (or the zombie city), still held
    const uint32_t next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(), prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME();
    alignas(16) uint32_t from[4] = {}, to[4] = {};
    alignas(16) float part[4] = {};
    if (!prev || prev == next || !game::nativeOk(0xCBD0EB0DF539864Dull)) return next;
    MISC::GET_CURR_WEATHER_STATE(reinterpret_cast<Any>(from), reinterpret_cast<Any>(to), reinterpret_cast<Any>(part));
    if (from[0] != prev || to[0] != next || !(part[0] >= 0.f && part[0] <= 1.f)) return next;
    util::log("zworld: the weather was changing: %08X to %08X, %d%%", prev, next, int(part[0] * 100.f));
    if (part[0] < 0.5f) *goesTo = next, *there = part[0];
    return part[0] < 0.5f ? prev : next;
}
void skyGive(float seconds) {
    const double now = util::now();
    if (g_mood.owned || !g_mood.was) { weather::stormCalm(std::max(seconds, 0.5f)); g_skyWas = 0, g_skyFree = 0, g_skyAt = now + seconds + 1.0; return; }  // yours from the menu
    weather::nocatKeepSky(g_skyWas = g_mood.was, seconds);
    g_skyAt = now + seconds + 1.5, g_skyFree = now + kSkyHeld, g_skyTo = g_stockTo;
    util::log("zworld: the weather from before again (%08X)", g_skyWas);
}
void skyTick(double now) {
    if (g_skyAt <= 0) return;
    if (!weather::storming()) { g_skyAt = 0, g_skyWas = 0; return; }  // you picked one
    const bool theirs = weatherfix::missionNow() == 1 || cutscene();
    if (now < g_skyAt && !theirs) return;
    if (g_skyWas && weather::nocatTaken(g_skyWas)) { g_skyAt = 0, g_skyWas = 0; return; }  // a Hurricane has it, and gives it back
    if (g_skyWas && g_skyTo && !theirs && now < g_skyFree) {  // it was changing as you left: it goes on changing
        const float seconds = 45.f * (1.f - std::clamp(g_stockPart, 0.f, 1.f));
        util::log("zworld: the weather goes on changing to %08X, as it did", g_skyTo);
        weather::nocatKeepSky(g_skyWas = std::exchange(g_skyTo, 0u), seconds);
        g_skyAt = now + seconds + 1.5;
        return;
    }
    if (g_skyWas && !theirs && now < g_skyFree) { weather::stormLook(); g_skyAt = g_skyFree; return; }
    g_skyAt = 0, g_skyWas = 0;
    weather::stormDone();
    util::log("zworld: the weather goes on by itself");
}
// The lights: the city far away by the game's own switch, everything near by darkcity.
bool g_dimmed = false, g_darkAgain = false;
void lightsOut() {
    if (g_city) return;  // its lamps stay on
    g_dimmed = true;
    GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(g_lights != 2 || nocat::extrasv::cityDark() ? TRUE : FALSE);
#ifdef ZWORLD_DARKCITY
    static const int kModes[] = {2, 1, 0};
    nocat::darkcity::want(kModes[std::clamp(g_lights, 0, 2)]);
#endif
}
void lightsBack() {
    if (!std::exchange(g_dimmed, false)) return;
    GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(nocat::extrasv::cityDark() ? TRUE : FALSE);
#ifdef ZWORLD_DARKCITY
    nocat::darkcity::off();
#endif
}
bool skyMine() { return g_mood.sky && g_mood.weather && weather::storming() && !weather::nocatTaken(util::joaat(g_mood.weather)); }
void moodBack(bool black = false, bool theirs = false) {  // theirs: a mission, a scene or a loaded save has its own hour and sky; ours only lets go
    if (!std::exchange(g_mood.on, false)) return;
    if (!theirs) CLOCK::SET_CLOCK_TIME(g_mood.hour, g_mood.minute, g_mood.second, FALSE);  // the hour you came with, whichever you picked meanwhile
    if (theirs || g_mood.ran) world::clockBack();  // else it stood before, and still does
    if (!skyMine()) return;  // the one you picked stays, as it would without us
    if (theirs) return weather::stormDone();
    skyGive(black ? 0.f : 3.f);
}
// Once a second. The game puts its own sky back in another part of the map and after a teleport: ours is asked for again, there and every 500 m.
void skyHold(double now) {
    if (!g_mood.sky || !g_mood.weather) return;
    if (weather::nocatTaken(util::joaat(g_mood.weather))) {
        if (!std::exchange(g_mood.yourSky, true)) util::log("zworld: another weather was picked: that one stays");
        return;
    }
    const bool free_ = std::exchange(g_mood.yourSky, false) || !weather::storming();  // Back to Normal Weather, or the Hurricane is over: ours again
    static Vector3 s_last{};
    const Vector3 you = game::coords(game::me());
    if (game::dist(you, std::exchange(s_last, you)) > 130.f) g_mood.jumped = g_darkAgain = true;  // in a second: a teleport
    if (!free_ && now - g_mood.setAt < (g_mood.jumped ? 1.5 : 4.0) || teleport::busy()) return;
    // A second change on top takes the fog away while every native still names ours: so the fog is asked for again now and then. The same picture, nobody sees it.
    if (g_mood.freshAt <= 0 || g_mood.freshAt < g_mood.setAt) g_mood.freshAt = g_mood.setAt;
    if (!free_ && !g_mood.jumped && g_moodKind == kDeadCity && g_fog < 2 && now - g_mood.freshAt > 10.0 && skyFull()) { g_mood.freshAt = now, ++g_mood.fresh; return weather::nocatSkyNow(g_mood.weather); }
    const uint32_t next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    const bool jumped = std::exchange(g_mood.jumped, false), moved = jumped || game::dist(you, g_mood.at) > 500.f, lost = free_ || !skyFull();
    if (!moved && !lost) return;
    if (++g_mood.again <= 12) util::log("zworld: the sky again (%s): the game had %08X (%s)", moved ? "you're somewhere else" : "it was changed", next, skySays().c_str());
    const bool twice = lost && now - std::exchange(g_mood.lostAt, lost ? now : g_mood.lostAt) < 15.0;  // going over to it slowly didn't do
    g_mood.setAt = now, g_mood.at = you;
    if (jumped || free_ || twice) weather::nocatSkyNow(g_mood.weather);  // the clouds at once too
    else weather::stormStep(g_mood.weather, 3.f);
    g_mood.look = now + 4.0;
}
struct Try { const char* weather; int hour, minute; };  // the lab tries others
int g_stockHour[3] = {};  // the clock as it was when you asked for it, and whether it ran
bool g_clockRan = true;
// The clock stands still, set once. It's only touched again when it isn't where it was left.
bool skySettle(uint32_t epoch) {  // behind the black screen, worker fiber: not before the weather is all there. false: it is over
    if (g_city || !g_mood.sky || g_mood.yourSky) return true;
    double set = util::now();
    for (int i = 0; i < 45 && !skyFull(); ++i) {
        WAIT(100);
        if (epoch != g_epoch) return false;
        if (util::now() - set > 0.8) set = util::now(), util::log("zworld: the weather isn't there yet (%s): set again", skySays().c_str()), weather::nocatSkyNow(g_mood.weather);
    }
    util::log("zworld: the weather %s: %s", skyFull() ? "is there" : "did NOT come", skySays().c_str());
    g_mood.setAt = util::now();
    return true;
}
void clockTo(int hour, int minute) {
    g_mood.atHour = hour, g_mood.atMinute = minute, g_mood.calm = util::now() + 1.0;
    CLOCK::SET_CLOCK_TIME(hour, minute, 0, FALSE);
    CLOCK::PAUSE_CLOCK(TRUE, FALSE);
}
void clockTick(double now) {
    if (g_state != kOn || loading() || loadingScreen() || teleport::busy() || now - g_diedAt < 20.0 || now - g_switchAt < 15.0 || yes(CAM::IS_SCREEN_FADED_OUT()) || yes(CAM::IS_SCREEN_FADING_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) g_mood.calm = now + 4.0;
    const int m = CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES(), at = g_mood.atHour * 60 + g_mood.atMinute, d = std::abs(m - at), off_ = std::min(d, 1440 - d);
    if (!off_) return;
    if (off_ > 3 && now >= g_mood.calm) {  // you picked another hour, or a City Look did: it's held there. A nap, a death, a trip or another character isn't that
        g_mood.yourHour = off_ > 3 && g_mood.now && std::abs(m - (g_mood.now->hour * 60 + g_mood.now->minute)) > 3;
        util::log("zworld: the clock was set to %02d:%02d: it stands there now", m / 60, m % 60);
        g_mood.atHour = m / 60, g_mood.atMinute = m % 60;
        CLOCK::PAUSE_CLOCK(TRUE, FALSE);
        return;
    }
    if (++g_mood.put <= 12) util::log("zworld: the clock had gone on to %02d:%02d: back to %02d:%02d", m / 60, m % 60, g_mood.atHour, g_mood.atMinute);
    CLOCK::SET_CLOCK_TIME(g_mood.atHour, g_mood.atMinute, 0, FALSE);
    CLOCK::PAUSE_CLOCK(TRUE, FALSE);
}
void mood(const Try* other = nullptr) {
    if (g_city) return cityNight();
    if (!g_mood.on) {
        skyTick(1e18);
        g_mood = {};
        g_mood.on = true, g_mood.owned = weather::owned() && !weather::nocatKept(), g_mood.was = g_stockSky ? g_stockSky : MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        g_mood.hour = g_stockHour[0], g_mood.minute = g_stockHour[1], g_mood.second = g_stockHour[2], g_mood.ran = g_clockRan;
    }
    if (g_moodKind < 0 || g_moodKind >= int(std::size(kSkies))) {  // Leave It: your own hour and sky. The clock stands all the same
        if (g_mood.sky && skyMine()) skyGive(3.f);
        g_mood.sky = false, g_mood.yourHour = false, g_mood.now = &kSkies[0];
        return clockTo(g_mood.hour, g_mood.minute);
    }
    const Sky& s = kSkies[g_moodKind];
    g_mood.sky = true;
    g_skyAt = 0, g_skyWas = 0;
    const uint32_t had = g_mood.weather ? util::joaat(g_mood.weather) : 0;
    g_mood.now = &s, g_mood.yourHour = false;
    clockTo(other ? other->hour : s.hour, other ? other->minute : s.minute);
    if (g_mood.sky) {
        g_mood.weather = other ? other->weather : g_moodKind == kDeadCity ? kFogs[std::clamp(g_fog, 0, 2)] : s.weather, g_mood.setAt = util::now(), g_mood.at = game::coords(game::me());
        g_mood.yourSky = weather::storming() && !weather::nocatKept() && weather::nocatTaken(had);  // a Hurricane keeps the sky; any other weather makes room for the mood you just chose
        if (g_mood.yourSky) util::log("zworld: a storm of yours has the sky: it stays");
        else if (g_dark) weather::nocatSkyNow(g_mood.weather);  // at once, with the clouds, whatever it was changing to
        else weather::stormStep(g_mood.weather, 2.f);  // it remembers the weather before, yours or the game's
        g_mood.look = util::now() + 4.0;
    }
}
void trafficCap(float x) { constexpr uint64_t kCap = 0x5500241FDEFFE663ull; if (game::nativeOk(kCap)) vh::invoke<void>(kCap, x); }  // _SET_VEHICLE_DENSITY_MULTIPLIER_CAP: it stays (ported_chaos.cpp)
bool g_police = false;
bool yourCar(const Entity& v);  // ported_zworld_return.inl
// Nobody reports you, meanwhile and for a few seconds after: the natives of Fair Self-Defense (ported_people_fair.inl), which asks for its own again each second.
constexpr uint64_t kNoReports = 0x69669A8B7D0EE1EDull, kNoWitnesses = 0xB59B3DEC8EFBB72Bull, kNoReaction = 0x7B8DBF7F6AEE79EDull;
double g_calmUntil = 0;
void reports(const Ped& me, bool off) {
    if (!game::exists(me)) return;
    for (const uint64_t n : {kNoReports, kNoWitnesses, kNoReaction}) if (game::nativeOk(n) && (off || n != kNoReports || !*nocat::ported::quiet())) vh::invoke<void>(n, me, BOOL(off ? TRUE : FALSE));
}
void calmTick(double now);
std::vector<Ped> g_folk;  // who else has them: your bodyguards and survivors
// Stars that come past us all the same (another mod, a script of the game): seen at the next tick, gone with it, and the heat after them.
bool g_took = false, g_heatAsk = false, g_heatBusy = false;
int g_heatIs = 0, g_heatWas = 0, g_feedTop = 0;  // the heat's level now, and as it began; the last message at the side of the screen
double g_heatAt = 0, g_feedTill = 0, g_blockLook = 0;
Ped g_blocked;  // on whom our "no wanted level" stands, the way the game's own scripts ask for it: a list, so nobody else's call takes it off
constexpr uint64_t kBlock = 0xB6D3463D3684A7C8ull, kIsBlocked = 0x607BEC74A4846816ull, kFeedState = 0x333B03B7D4BE2E66ull, kFeedDown = 0x028F05B3DB4CB0FAull;
void unblock() {
    const Ped was = std::exchange(g_blocked, Ped{});
    if (was.valid() && game::exists(was)) vh::invoke<void>(kBlock, was, BOOL(FALSE));
    g_blockLook = util::now() + 2.0;
}
void feedTick(bool down) {  // the messages at the side ("Crime reported" is one, kind 11): how far they are, or the new ones off again
    if (!game::nativeOk(kFeedState) || !game::nativeOk(kFeedDown)) return;
    static double s_far = 0;  // late in a session their numbers are high: a long look now and then, only after something gave you stars
    const double t = util::now();
    const bool far_ = down && (t >= s_far || s_far - t > 1.0);
    if (far_) s_far = t + 0.4;
    int top = g_feedTop;
    for (int id = g_feedTop + 1, none = 0; none < (far_ ? 3000 : 12); ++id) {
        const int is = vh::invoke<int>(kFeedState, 11, id);
        none = is ? 0 : none + 1;
        if (!is) continue;
        if (down && is != 6) vh::invoke<void>(kFeedDown, 11, id);
        top = id;
    }
    if (!down) g_feedTop = top;
}
int heatNow() { const std::string s = heat::levelText(); return s == "..." ? g_heatIs : std::atoi(s.c_str()); }  // "-": none
void heatTick(double now) {  // the game's own clear, and the search for the records it doesn't count (heat.cpp). UI fiber
    if (g_heatBusy && now - g_heatAt > 90.0) g_heatBusy = false;
    if (!g_heatAsk || g_heatBusy) return;
    g_heatAsk = false, g_heatBusy = true, g_heatAt = now;
    heat::clearAsync([](int cleared, int top, bool final) {
        if (!final) return;
        g_heatBusy = false, g_heatIs = 0;
        if (cleared > 0) util::log("zworld: police heat cleared: %d records, level %d", cleared, top);
    }, 1);
}
Ped g_hushed;  // who has them: after a change of character that isn't you any more
void letBe(const Ped& p) {  // somebody you were: nothing of ours stays on them
    if (!game::exists(p)) return;
    for (const uint64_t n : {kNoReports, kNoWitnesses, kNoReaction}) if (game::nativeOk(n)) vh::invoke<void>(n, p, BOOL(FALSE));
    PLAYER::SET_POLICE_IGNORE_PLAYER(p, FALSE);
    PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(p, FALSE);
}
void hush(const Ped& me) {
    if (g_hushed.valid() && !(g_hushed == me)) letBe(g_hushed);
    g_hushed = me;
    reports(me, true);
}
void unhush() {
    const Ped was = std::exchange(g_hushed, Ped{}), me = game::me();
    if (was.valid() && !(was == me)) letBe(was);
    if (was.valid()) reports(me, false);
    for (const Ped& p : std::exchange(g_folk, {}))
        if (game::exists(p)) for (const uint64_t n : {kNoReports, kNoWitnesses, kNoReaction}) if (game::nativeOk(n)) vh::invoke<void>(n, p, BOOL(FALSE));
}
void hushFolk(const Ped& p) {  // those who fight at your side: nobody tells on them either
    if (!game::exists(p) || std::find(g_folk.begin(), g_folk.end(), p) != g_folk.end()) return;
    if (g_folk.size() > 24) g_folk.erase(std::remove_if(g_folk.begin(), g_folk.end(), [](const Ped& f) { return !game::exists(f); }), g_folk.end());
    g_folk.push_back(p);
    for (const uint64_t n : {kNoReports, kNoWitnesses, kNoReaction}) if (game::nativeOk(n)) vh::invoke<void>(n, p, BOOL(TRUE));
}
// No crime of yours: the game makes no wanted level for you at all, which is where "Crime reported" comes from. From the first moment of the loading screen
// to six seconds after the end, and for as long as another mode asks for it.
bool lawHeld() { return (g_state != kOff && !g_given) || !g_quietFor.empty(); }
void forgetCrimes(const Ped& me) {  // the reports the game has of you, dropped unseen: its scripts do it after clearing the level
    constexpr uint64_t kForget = 0xA69A47FF7FACE4E7ull;  // VI_CLEAR_REPORTED_CRIMES (you, 0 the police here, not read, not read)
    if (game::nativeOk(kForget)) vh::invoke<void>(kForget, me, 0, BOOL(FALSE), BOOL(FALSE));
}
void lawTick(double now) {  // four times a second; 1e18: now
    static double s_next = 0, s_all = 0;
    const bool held = lawHeld(), at_once = now > 1e17;
    if (at_once) now = util::now();
    else heatTick(now);
    const Ped me = game::me();
    const bool want = held || g_calmUntil > 0;
    if (g_blocked.valid() && (!want || !(g_blocked == me))) unblock();
    if (!want) {
        if (g_blockLook > 0 && now > g_blockLook) {
            g_blockLook = 0;
            if (!player::state().neverWanted && !*nocat::ported::quiet() && game::exists(me) && game::nativeOk(kIsBlocked) && yes(vh::invoke<BOOL>(kIsBlocked, me))) util::log("zworld: something still keeps you from getting stars (not ours any more)");
        }
        return;
    }
    if (!game::exists(me)) return;
    if (at_once) g_heatIs = g_heatWas = heatNow(), g_feedTop = 0, feedTick(false);
    else {
        if (!g_blocked.valid() && game::nativeOk(kBlock)) vh::invoke<void>(kBlock, me, BOOL(TRUE)), g_blocked = me;
        PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, TRUE);  // each tick: something takes this one off again
        if (now < g_feedTill && g_feedTill - now < 5.0) feedTick(true);
        if (const int level = PLAYER::GET_PLAYER_WANTED_LEVEL(me); level > 0) {
            if (now >= g_feedTill) util::log("zworld: something gave you %d stars: taken back", level), feedTick(true);
            g_feedTill = now + 3.0, g_took = g_heatAsk = true;
            PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
            forgetCrimes(me);
        }
    }
    if (!at_once && now < s_next && s_next - now < 1.0) return;
    s_next = now + 0.25;
    if (!at_once && now >= g_feedTill) feedTick(false);
    if (!held && weatherfix::missionNow() == 1) return calmTick(1e18);  // a mission has begun: what it gives you is its own
    hush(me);  // held by the game until it's taken back; asked again because other rows (Fair Self-Defense, Never Wanted) take it back
    PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, TRUE);
    const bool all = at_once || now >= s_all || s_all - now > 3.0;
    if (all) s_all = now + 1.0;
    if (all && !at_once && !g_heatBusy && (g_heatIs = heatNow()) > g_heatWas) g_took = g_heatAsk = true;  // a heat you didn't bring
    if (g_state == kOff) { if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me); return; }
    if (all || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0) noPolice(me);
    if (all) PLAYER::SET_POLICE_IGNORE_PLAYER(me, TRUE), PED::SET_CREATE_RANDOM_COPS(FALSE);
}
void calmTick(double now) {
    if (g_calmUntil <= 0 || now < g_calmUntil) return;
    g_calmUntil = 0;
    if (lawHeld()) return;  // somebody asks for it again already
    const Ped me = game::me();
    if (game::exists(me)) {
        forgetCrimes(me);
        if (!player::state().neverWanted && !*nocat::ported::quiet()) PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, FALSE);
    }
    unhush();
}
void calmAfter(double seconds) {
    const Ped me = game::me();
    if (seconds <= 0) unhush();  // a mission that has begun keeps what it gives you
    else if (game::exists(me)) PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me), forgetCrimes(me), hush(me), PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, TRUE);
    g_calmUntil = seconds > 0 ? util::now() + seconds : 0;
}
void policeAgain() {
    if (!std::exchange(g_police, false)) return;
    trafficCap(1.f);
    policeBack();
    const Ped me = game::me();
    if (game::exists(me) && !player::state().policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(me, FALSE);
    world::copsBack();
}
void hushTick(double now, const Ped& me) {  // four times a second: no cars of the game's, far lights off, the hour and the sky
    (void)me;
    static double s_next = 0;
    if (now < s_next && s_next - now < 1.0) return;
    s_next = now + 0.25;
    g_police = true;
    trafficCap(g_yours[0] ? 1.f : 0.f);
    if (g_dimmed && g_lights != 2 && !loading() && std::exchange(g_darkAgain, false)) GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(TRUE);  // once more after a journey
    if (!g_mood.on || !g_mood.now) return;
    clockTick(now);
    static double s_sky = 0;
    if (now >= s_sky || s_sky - now > 3.0) s_sky = now + 1.0, skyHold(now);
    if (g_mood.look > 0 && now > g_mood.look) g_mood.look = 0, weather::stormLook();
}

void vanish(const Entity& e);
// ---- people a script holds (clerks, guards, street events) and people indoors: out of sight, not gone ----
constexpr uint64_t kIsFrozen = 0xA848BFF0F7C2B682ull;
struct Hidden { Entity e; bool ped, froze, script; int shown = 0; bool below = false; Vector3 at{}; };  // script: held by one, so it may have something to offer you
std::vector<Hidden> g_hidden;
void vanish(const Entity& e) {
    ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
}
void hide(const Entity& e, bool ped, bool script) {
    for (Hidden& h : g_hidden) {
        if (!(h.e == e)) continue;
        if (!yes(ENTITY::IS_ENTITY_VISIBLE(e))) return;
        vanish(e);  // its script showed it again
        ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
        if (ped) AUDIO::STOP_PED_SPEAKING(e, TRUE);
        if (!ped || PED::GET_VEHICLE_PED_IS_USING(Ped(e), FALSE).valid() || ++h.shown < 2) return;  // one that keeps coming: out of the room, until the end
        if (!h.below) h.at = game::coords(e), util::log("zworld: somebody hidden is shown again and again: moved under the floor");
        h.below = true;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, game::vec(h.at.x, h.at.y, h.at.z - 25.f), FALSE, FALSE, FALSE, 0.f);
        return;
    }
    if (g_hidden.size() >= 96) g_hidden.erase(std::remove_if(g_hidden.begin(), g_hidden.end(), [](const Hidden& h) { return !game::exists(h.e); }), g_hidden.end());
    if (g_hidden.size() >= 96 || !yes(ENTITY::IS_ENTITY_VISIBLE(e)) || !game::nativeOk(kIsFrozen)) return;  // hidden already: its script wants that
    const bool frozen = yes(vh::invoke<BOOL>(kIsFrozen, e));
    if (!frozen) ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    vanish(e);
    if (ped) AUDIO::STOP_PED_SPEAKING(e, TRUE);
    g_hidden.push_back({e, ped, !frozen, script});
    ++g_count.hid;
}
void show(const Hidden& h) {
    if (!game::exists(h.e)) return;
    if (h.below && !PED::GET_VEHICLE_PED_IS_USING(Ped(h.e), FALSE).valid()) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(h.e, h.at, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_COLLISION(h.e, TRUE, TRUE, FALSE);
    if (h.froze) ENTITY::FREEZE_ENTITY_POSITION(h.e, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(h.e, TRUE);
    if (h.ped) AUDIO::STOP_PED_SPEAKING(h.e, FALSE);
}
void showAll() {
    for (const Hidden& h : g_hidden) show(h);
    g_hidden.clear();
}

// ---- passers-by: some are kept, frozen and out of the world, so that the game thinks its streets are full ----
// The game asks for its density anew each frame and a plugin misses some of them: taking everybody away only made it send new ones without end.
struct Parked { Ped p; Vector3 at; };
std::vector<Parked> g_parked;
constexpr size_t kLeastParked = 45, kMostParked = 110;
size_t g_parkMost = kLeastParked;  // grows while the game keeps sending more: how many it wants depends on the place
int g_over = 0;                    // on foot and taken away in this round: there was no room to keep them
bool parked(const Entity& e) { for (const Parked& p : g_parked) if (p.p == e) return true; return false; }
bool park(const Ped& e) {
    if (g_parked.size() >= g_parkMost) return false;
    const Vector3 at = game::coords(e);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e, TRUE);
    vanish(e);
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, game::vec(at.x, at.y, at.z - 25.f), FALSE, FALSE, FALSE, 0.f);  // no aim finds them there
    AUDIO::STOP_PED_SPEAKING(e, TRUE);
    g_parked.push_back({e, at});
    ++g_count.parked;
    return true;
}
void release(const Parked& k) {  // gone, or if the game keeps them: somebody in the street again, as they were
    if (!game::exists(k.p)) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(k.p, k.at, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_COLLISION(k.p, TRUE, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(k.p, FALSE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(k.p, FALSE);
    AUDIO::STOP_PED_SPEAKING(k.p, FALSE);
    gone(k.p);
    if (!game::exists(k.p)) return;
    ENTITY::SET_ENTITY_VISIBLE(k.p, TRUE);
    Entity ref = k.p;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void parkTick(const Vector3& you) {  // they come along under the street: left behind they'd no longer count, and the game would send as many again
    int moves = 0;
    for (size_t i = g_parked.size(); i-- > 0;) {
        Parked& k = g_parked[i];
        if (!game::exists(k.p)) { g_parked.erase(g_parked.begin() + long(i)); continue; }
        if (yes(ENTITY::IS_ENTITY_VISIBLE(k.p))) vanish(k.p);
        if (flat(k.at, you) < 60.f || moves >= 12) continue;
        ++moves;
        k.at = ring(you, 8.f, 35.f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(k.p, game::vec(k.at.x, k.at.y, k.at.z - 25.f), FALSE, FALSE, FALSE, 0.f);
    }
}
void unpark() { g_parkMost = kLeastParked; g_over = 0; for (const Parked& p : g_parked) release(p); g_parked.clear(); }  // the game sends its own again

// ---- the sweep: everybody loaded is looked at about once a second, a few a tick ----
std::vector<Entity> g_left;  // traffic that lost its driver and stays as it is, for the game to tidy
Entity g_sweep[1024];
int g_sweepN = 0, g_sweepAt = 0;
double g_sweepNext = 0;
bool ours(const Entity& e) {
    for (const Dead& z : g_z) if (z.p == e) return true;
    for (const Survivor& s : g_surv_) if (s.p == e) return true;
    return false;
}
bool spared(const Vehicle& v) {
    return yourCar(v) || v == game::vehicle() || v == PLAYER::GET_PLAYERS_LAST_VEHICLE() || game::spawnedByKerosene(v) || vsaved::nocatYours(v, 20.0) || nocat::powershare::theirs(v);
}
void driverless(const Vehicle& v) {
    g_left.erase(std::remove_if(g_left.begin(), g_left.end(), [](const Entity& e) { return !game::exists(e); }), g_left.end());
    if (g_dark || g_left.size() >= 6 || game::dist(game::coords(v), game::coords(game::me())) < 25.f || ENTITY::GET_ENTITY_SPEED(v) > 6.f) return gone(v);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE);
    VEHICLE::SET_VEHICLE_DOOR_OPEN(v, 0, FALSE, FALSE);
    g_left.push_back(v);
}
bool inYourGroup(const Ped& e) {  // passers-by who walk together are a group too: theirs
    if (!yes(PED::IS_PED_IN_GROUP(e, FALSE))) return false;
    const Entity g = PED::GET_PED_GROUP_INDEX(game::me());
    return g.valid() && yes(PED::IS_PED_GROUP_MEMBER(e, g, FALSE));
}
// Who is left alone is asked again after a few seconds, not twice a second: animals, story characters, people held out of sight. They only get more.
std::unordered_map<uint64_t, double> g_alone;
// The zombie city has zombies of its own: they stand and sway at its corners, and its map sends a new one for each that goes: they are
// never taken away (thousands were, for nothing, in a minute). ported_zworld_own.inl sets them walking.
bool cityDead(const Entity& e) {
    if (!g_city) return false;
    const uint64_t m = game::modelOf(e);
    return m == 0xCF33E8150110E5C8ull || m == 0xFBC06C02C6060292ull;  // the second is ag_beuz_m_00, the game's own zombie
}
bool sweepOne(const Ped& e) {  // true: left alone
    const Ped me = game::me();
    if (e == me || !game::exists(e) || ours(e) || parked(e)) return false;
    if (cityDead(e)) return true;
    for (const Hidden& h : g_hidden) if (h.e == e) { hide(e, true, h.script); return false; }
    if ( game::spawnedByKerosene(e) || game::leadOf(e) >= 0 || bodyguards::isBodyguard(e) || nocat::powershare::theirs(e)) return true;
    if (!yes(PED::IS_PED_HUMAN(e)) || yes(PED::IS_PED_A_PLAYER(e)) || game::leadOfModel(game::modelOf(e)) >= 0 || inYourGroup(e)) return true;
    const Vehicle v = PED::GET_VEHICLE_PED_IS_USING(e, FALSE), mine = game::vehicle();
    if (v.valid() && v == mine) return false;
    if (game::streetEntity(e)) {
        if (dead(e) && !g_dark) return true;
        if (!v.valid() && INTERIOR::GET_INTERIOR_FROM_ENTITY(e) != 0) return hide(e, true, false), false;  // staff and guests: the game wouldn't send them again while you're there
        if (v.valid() && game::exists(v) && !spared(v) && !game::streetEntity(v)) { hide(v, false, true); hide(e, true, true); return false; }  // a delivery, a story car: never deleted
        if (g_yours[v.valid() ? 0 : 1]) return false;  // you wanted traffic, or people
        const bool drives = v.valid() && game::exists(v) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == e && !spared(v);
        if (v.valid() || !park(e)) gone(e), ++g_count.removed, v.valid() ? ++g_count.driven : ++g_over;
        if (drives) driverless(v);
        return false;
    }
    const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(e);
    if (pc.valid() && PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc)) { ++g_count.story; return true; }  // somebody of the story: never touched
    if (v.valid() && game::exists(v) && !spared(v)) hide(v, false, true);
    hide(e, true, true);
    return false;
}
void sweepTick(double now, int most, double ms) {  // at most about so many ms of it a tick: taking somebody away can cost 0.7
    const double from = msNow();
    if (g_sweepAt >= g_sweepN) {
        if (now < g_sweepNext && g_sweepNext - now < 2.0) return;
        g_sweepNext = now + 0.5;
        if (g_over > 3 && g_parked.size() >= g_parkMost) g_parkMost = std::min(kMostParked, g_parkMost + 15);
        g_over = 0;
        if (g_yours[1] && !g_parked.empty()) unpark();
        parkTick(game::coords(game::me()));
        g_sweepN = std::clamp(nocatAll(0, g_sweep, int(std::size(g_sweep))), 0, int(std::size(g_sweep)));
        g_sweepAt = 0;
    }
    if (g_alone.size() > 600) g_alone.clear();
    for (int k = 0; k < most && g_sweepAt < g_sweepN && msNow() - from < ms; ++k) {
        const Entity e = g_sweep[g_sweepAt++];
        double& until = g_alone[e.a * 0x9E3779B97F4A7C15ull ^ e.b];
        if (until - now > 0.0 && until - now < 10.0) continue;
        until = sweepOne(e) ? now + rnd(3.f, 5.f) : 0.0;
    }
}
void sweepNow() { g_sweepN = g_sweepAt = 0; g_sweepNext = 0; g_alone.clear(); sweepTick(util::now(), int(std::size(g_sweep)), 1e9); }  // behind the black screen
