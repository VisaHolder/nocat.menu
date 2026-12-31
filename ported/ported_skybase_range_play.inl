// The skybase: the gun range and the helipad. Included by ported_skybase.cpp after the shops; what they are built of is in ported_skybase_range.inl.
//   The range: three targets turn to you and away again, two slide along behind them; a minute, points, your best run in a file of the menu's own. While you
//   stand at it nothing you fire is used up, nobody can be hurt and no stars come; all of that ends as you step away.
//   The pad: a Volatus, a new one each time, stored nowhere. Flown away with it the skybase ends as it does after a jump, and the way back is kept.
void clean();
void savesBack();
bool nearBy(const Vector3& p);
void rangeGone();

// ---- what is made here ----
constexpr int kTargets = 5, kSliders = 2, kOwnFirst = 1;  // the ring of lights, then the targets
constexpr Model kRing = {"prop_am_light_helipad_rig_03a", {-6.604f, -7.481f, -0.008f}, {6.605f, 7.481f, 0.039f}},
    kManTarget = {"prop_am_range_target_01b", {-0.336f, -0.017f, -0.847f}, {0.335f, 0.000f, 0.033f}}, kRoundTarget = {"prop_am_range_target_01c", {-0.306f, -0.012f, -0.616f}, {0.306f, 0.000f, 0.027f}};
struct Target {
    float y = 0, turn = 0;       // along the row; 0 its edge to you, 1 its face
    bool up = false;             // it should show its face
    double until = 0, from = 0;  // up until then; not up again before
    float shownY = 99, shownTurn = 99;
};
struct Own { const Model* m; uint64_t key; Object o; char state; };  // state: 0 not made yet, 1 made, 2 given up
struct Range {
    int epoch = -1;
    std::vector<Own> own;
    Target t[kTargets];
    bool busy = false, day = false, here = false;
    double from = 0, next = 0;
    // while you are at it
    Ped who;
    std::vector<Gun> guns;
    int stars = -1;
    bool noStars = false;
    double again = 0;
    // a round
    int phase = 0, score = 0, hits = 0;  // phase: 0 none, 1 get ready, 2 on
    double at = 0, shot = 0, turnNext = 0, slid = 0;
    int last = 0;
    double lastAt = -9;
} g_range;
int g_best = -1;
constexpr double kRound = 60.0, kReady = 3.0;
constexpr float kLong2 = 1.95f;  // how far a slider goes to each side
std::wstring rangeFile() { return util::dataDir() + L"skybase_range.ini"; }
int best() {
    if (g_best < 0) { util::Ini ini; g_best = ini.load(rangeFile()) ? std::max(0, ini.geti("best", 0)) : 0; }
    return g_best;
}
bool slides(int i) { return i >= kTargets - kSliders; }
const Model& targetModel(int i) { return slides(i) ? kRoundTarget : kManTarget; }
float rowX(int i) { return slides(i) ? kFarX : kNearX; }
constexpr float kHang = kLaneTop - 0.035f;  // straight from the ceiling
bool unseen(const Vector3& world) { float x = 9, y = 9; return !game::worldToScreen(world, &x, &y) || x < -0.15f || x > 1.15f || y < -0.15f || y > 1.15f; }  // nothing appears while you look at it
void showTarget(int i, bool always = false) {  // where it hangs and how far it is turned; only when that changed
    Target& t = g_range.t[i];
    if (g_range.own.size() != size_t(kOwnFirst + kTargets)) return;
    const Own& o = g_range.own[size_t(kOwnFirst + i)];
    if (o.state != 1 || !game::exists(o.o)) return;
    if (always || std::fabs(t.y - t.shownY) > 0.004f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o.o, siteToWorld(kAtRange, v3(rowX(i), t.y, kHang)), FALSE, FALSE, FALSE, -1.0f), t.shownY = t.y;
    if (always || std::fabs(t.turn - t.shownTurn) > 0.01f) ENTITY::SET_ENTITY_ROTATION(o.o, v3(0, 0, std::remainder(g_yaw + kSites[kAtRange].yaw + 90.f * t.turn, 360.f) * (game::rotIsDegrees() ? 1.f : kDeg)), 2, TRUE), t.shownTurn = t.turn;
}
void ringLight() {  // brighter by day, as the room's own lights
    if (g_range.own.empty() || g_range.own[0].state != 1 || !game::exists(g_range.own[0].o)) return;
    g_range.day = g_byDay;
    colour(g_range.own[0].o, 255, 248, 240), strength(g_range.own[0].o, g_byDay ? 900.f : 85.f);
}
void ownJob() {  // worker fiber, half a second at most
    Range& r = g_range;
    const int epoch = r.epoch;
    const auto here = [&] { return epoch == r.epoch && epoch == g_epoch && g_on && !g_going && !g_leaving && !flying(); };
    for (const double end = util::now() + 0.5; util::now() < end && here();) {
        size_t i = 0;
        const auto place = [&](size_t k) { const int t = int(k) - kOwnFirst; return t < 0 ? siteToWorld(kAtPad, v3(kPadX, 0, 0.026f)) : siteToWorld(kAtRange, v3(rowX(t), r.t[t].y, kHang + (r.own[k].m->lo.z + r.own[k].m->hi.z) / 2)); };
        while (i < r.own.size() && (r.own[i].state || !modelIn(r.own[i].key) || (util::now() - r.from < 40.0 && !unseen(place(i))))) ++i;
        if (i >= r.own.size()) break;
        if (!scriptRoom(2) && !g_restDone) break;  // the hall is still being made: a moment later
        if (!scriptRoom(2)) { for (Own& o : r.own) if (!o.state) o.state = 2; util::log("skybase: the range: the game has no more places"); break; }
        const Model& m = *r.own[i].m;
        const int t = int(i) - kOwnFirst;
        Object o;
        const bool ok = put(m, place(i), v3(0, 0, kSites[t < 0 ? kAtPad : kAtRange].yaw + g_yaw), &o, nullptr);
        if (!here()) { if (ok) gone(o); break; }
        r.own[i].state = ok ? 1 : 2, r.own[i].o = o;
        if (!ok) { util::log("skybase: the range: %s was not made", m.name); continue; }
        if (i == 0) ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE), ringLight();
        if (t >= 0) r.t[t].shownY = r.t[t].shownTurn = 99.f, showTarget(t, true);
    }
    r.busy = false;
}
void ownModelsGo() { for (const Own& o : g_range.own) game::releaseModel(o.key); }
void ownTick(double now) {  // asks for what isn't there yet, waits for nothing
    Range& r = g_range;
    if (r.epoch != g_epoch) {
        rangeGone();  // of a room that is gone: nothing of it stays
        r.epoch = g_epoch, r.from = now;
        for (int i = 0; i < kTargets; ++i) r.t[i] = Target{}, r.t[i].y = kLaneY + (slides(i) ? (i & 1 ? 1.0f : -1.0f) : (float(i) - 1.f) * 1.6f);
        r.own.clear();
        const auto one = [&](const Model& m) { const uint64_t key = util::modelKey(m.name); const bool known = game::modelValid(key); if (!known) util::log("skybase: %s: the game doesn't know it", m.name); r.own.push_back({&m, key, Object{}, char(known ? 0 : 2)}); };
        one(kRing);
        if (!kOwn) for (int i = 0; i < kTargets; ++i) one(targetModel(i));  // our own building has no range
    }
    if (r.day != g_byDay) ringLight();
    if (r.busy || now < r.next) return;
    r.next = now + 0.2;
    bool open_ = false, ready = false;
    for (Own& o : r.own) if (!o.state) { open_ = true; if (modelIn(o.key)) ready = true; else if (now - r.from > 60.0) o.state = 2, util::log("skybase: %s did not come", o.m->name); }
    if (!open_ || !ready || jobs::queued()) { if (!open_ && r.from > 0) ownModelsGo(), r.from = -1; return; }
    r.busy = true;
    if (!jobs::post("The gun range", [] { ownJob(); })) r.busy = false;
}

// ---- while you are at it ----
void harmless() {  // everybody up here
    for (const Ped& p : game::nearbyPeds(70.f, 48)) {
        if (p == game::me() || !game::exists(p) || !nearBy(game::coords(p))) continue;
        ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE), ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    }
}
void deckIn(const Ped& me) {
    Range& r = g_range;
    r.here = true, r.who = me, r.again = 0;
    r.guns = gunsOn(me);
    r.stars = PLAYER::GET_MAX_WANTED_LEVEL();
    const int now = PLAYER::GET_PLAYER_WANTED_LEVEL(me);
    PLAYER::SET_MAX_WANTED_LEVEL(std::clamp(now, 0, std::max(0, r.stars)));  // no more than you came with
    if ((r.noStars = now <= 0)) PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, TRUE);
}
void gunsAsBefore(const Ped& p, const std::vector<Gun>& had, bool wait) {  // what was used up. Only ever adds. wait: worker fiber, a weapon that is gone too
    if (wait) {
        const std::vector<uint32_t> is = weapons::carriedList(p);
        int n = 0;
        for (const Gun& g : had) if (std::find(is.begin(), is.end(), g.w) == is.end()) ++n, weapons::giveTo(p, g.w);
        if (n) pause(0.2), util::log("skybase: the range: %d thrown weapons given back", n);
    }
    for (const Gun& g : had) if (g.type && g.ammo > 0 && WEAPON::GET_PED_AMMO_BY_TYPE(p, g.type) < g.ammo) WEAPON::SET_PED_AMMO_BY_TYPE(p, g.type, g.ammo, 0);
}
void roundOver(const char* why) {
    Range& r = g_range;
    if (!r.phase) return;
    const bool counted = r.phase == 2;
    r.phase = 0;
    for (Target& t : r.t) t.up = false;
    if (!counted) return;
    const int was = best();
    if (r.score > was) {
        g_best = r.score;
        util::Ini ini;
        ini.seti("best", g_best);
        ini.saveSoon(rangeFile(), "# The gun range in the skybase: your best run\n");
    }
    util::log("skybase: the range: %s: %d points, %d hits, the best before %d", why, r.score, r.hits, was);
    util::notify(r.score > was ? "Gun range: %d points, %d hits. Your best run" : "Gun range: %d points, %d hits", r.score, r.hits);
}
void deckOut() {
    Range& r = g_range;
    if (!std::exchange(r.here, false)) return;
    roundOver("you stepped away");
    const Ped p = r.who;
    if (r.stars >= 0) PLAYER::SET_MAX_WANTED_LEVEL(r.stars);
    r.stars = -1;
    if (std::exchange(r.noStars, false)) PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(game::exists(p) ? p : game::me(), player::state().neverWanted ? TRUE : FALSE);
    if (!game::exists(p)) return;
    WEAPON::SET_PED_INFINITE_AMMO_CLIP(p, FALSE);  // No Reload of the menu says it again by itself
    if (!alive(p)) return;
    const std::vector<Gun> had = std::exchange(r.guns, {});
    gunsAsBefore(p, had, false);
    const std::vector<uint32_t> is = weapons::carriedList(p);
    if (!g_cancel && std::any_of(had.begin(), had.end(), [&](const Gun& g) { return std::find(is.begin(), is.end(), g.w) == is.end(); }))
        jobs::post("What you threw", [p, had] { if (alive(p) && p == game::me()) gunsAsBefore(p, had, true); });
}

// ---- a round ----
bool struck(const Vector3& from, const Vector3& dir, int* which, float* off) {  // the first target on that line, all in the range's measure; off: from its middle
    float near_ = 1e9f;
    *which = -1;
    for (int i = 0; i < kTargets; ++i) {
        const Target& t = g_range.t[i];
        if (!t.up || t.turn < 0.7f || g_range.own.size() <= size_t(kOwnFirst + i) || g_range.own[size_t(kOwnFirst + i)].state != 1 || std::fabs(dir.x) < 0.01f) continue;
        const float s = (rowX(i) - from.x) / dir.x, y = from.y + dir.y * s - t.y, z = from.z + dir.z * s - kHang;
        const Model& m = targetModel(i);
        if (s <= 0.f || s >= near_ || y < m.lo.x - 0.04f || y > m.hi.x + 0.04f || z < m.lo.z - 0.04f || z > m.hi.z + 0.04f) continue;
        near_ = s, *which = i, *off = std::hypot(y, z - (slides(i) ? -0.29f : -0.52f));  // the ring in the middle of each picture
    }
    return *which >= 0;
}
void hit(double now, int i, float off) {
    Range& r = g_range;
    Target& t = r.t[i];
    const int points = (slides(i) ? 30 : 10) * (off < 0.10f ? 2 : 1);
    r.score += points, ++r.hits;
    t.up = false, t.from = now + (slides(i) ? 1.4 : 0.5);
    r.last = points, r.lastAt = now;
}
void shotsTick(double now, const Ped& me) {
    Range& r = g_range;
    int which = -1;
    float off = 9;
    if (now >= r.shot && yes(PED::IS_PED_SHOOTING(me))) {
        r.shot = now + 0.05;
        const Vector3 at = CAM::GET_GAMEPLAY_CAM_COORD(), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), a = roomToSite(kAtRange, toRoom(at)), b = roomToSite(kAtRange, toRoom(v3(at.x + d.x, at.y + d.y, at.z + d.z)));
        if (struck(a, v3(b.x - a.x, b.y - a.y, b.z - a.z), &which, &off)) {
            hit(now, which, off);
        }
    }
    for (int i = 0; i < kTargets; ++i) {  // a pellet, or a bullet that strayed onto one
        if (r.own.size() <= size_t(kOwnFirst + i) || r.own[size_t(kOwnFirst + i)].state != 1) continue;
        const Object& o = r.own[size_t(kOwnFirst + i)].o;
        if (!game::exists(o) || !yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(o, me, TRUE, FALSE))) continue;
        ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(o);
        if (!r.t[i].up || r.t[i].turn < 0.7f) continue;  // turned away, or counted already: this one is forgotten
        hit(now, i, 9.f);
    }
}
bool rangeStart(std::string* why) {
    Range& r = g_range;
    if (r.phase) return true;
    int there = 0;
    for (size_t i = kOwnFirst; i < r.own.size(); ++i) there += r.own[i].state == 1;
    if (there < 3) { *why = "The targets are not there yet"; return false; }
    if (r.guns.empty()) { *why = "Take a gun first: the shop is next door"; return false; }
    r.phase = 1, r.at = util::now() + kReady, r.score = r.hits = 0, r.shot = r.turnNext = 0, r.lastAt = -9;
    for (int i = 0; i < kTargets; ++i) r.t[i].up = false, r.t[i].from = 0;
    return true;
}
void targetsTick(double now) {
    Range& r = g_range;
    const float dt = float(std::clamp(now - std::exchange(r.slid, now), 0.0, 0.1));
    const double t = now - r.at;  // of the round
    if (r.phase == 1 && t >= 0) r.phase = 2, r.turnNext = now;
    if (r.phase == 2 && t >= kRound) roundOver("time is up");
    if (r.phase == 2) {
        const double how = t / kRound;  // it gets quicker
        for (int i = 0; i < kTargets; ++i) {
            Target& x = r.t[i];
            if (slides(i)) { if (!x.up && now >= x.from) x.up = true; }
            else if (x.up && now >= x.until) x.up = false, x.from = now + 0.4;
        }
        if (now >= r.turnNext) {
            r.turnNext = now + 1.05 - 0.5 * how;
            std::vector<int> can;
            for (int i = 0; i < kTargets - kSliders; ++i) if (!r.t[i].up && now >= r.t[i].from && r.t[i].turn < 0.05f) can.push_back(i);
            if (!can.empty()) {
                Target& x = r.t[can[size_t(rand()) % can.size()]];
                x.up = true, x.until = now + 2.3 - 1.0 * how;
            }
        }
        for (int i = kTargets - kSliders; i < kTargets; ++i) {  // one to the left while the other goes to the right
            const double a = t * (0.75 + 0.35 * how) + (i & 1 ? 0.55 : 3.69);
            r.t[i].y = std::clamp(kLaneY + kLong2 * float(std::sin(a)), r.t[i].y - 6.f * dt, r.t[i].y + 6.f * dt);
        }
    }
    for (int i = 0; i < kTargets; ++i) {
        Target& x = r.t[i];
        const float to = x.up ? 1.f : 0.f;
        if (x.turn != to) x.turn = to > x.turn ? std::min(to, x.turn + dt / 0.16f) : std::max(to, x.turn - dt / 0.12f);
        showTarget(i);
    }
}
void roundText(double now) {
    if (ui::hidden() || ui::isOpen()) return;
    const Range& r = g_range;
    const float k = big();
    if (r.phase == 1) return tell(2, util::fmt("%d", std::max(1, int(std::ceil(r.at - now)))), 0.5f, 0.10f, 54.f * k, 0xF2F2F0FFu, 1);
    if (r.phase != 2) return;
    const int left = std::max(0, int(std::ceil(kRound - (now - r.at))));
    tell(2, util::fmt("%d", r.score), 0.5f, 0.075f, 54.f * k, 0xF2F2F0FFu, 1);
    tell(1, util::fmt("%d:%02d", left / 60, left % 60), 0.5f, 0.075f + 42.f * k / 1080.f, 24.f * k, 0xF2F2F0FFu, 1);
    if (best() > 0) tell(1, i18n::tr("Best") + util::fmt(" %d", best()), 0.5f, 0.075f + 68.f * k / 1080.f, 18.f * k, 0xF2F2F0B0u, 1);
    if (const float a = 1.f - float(now - r.lastAt) / 0.8f; a > 0.f) tell(1, util::fmt("+%d", r.last), 0.5f + pxOf((14.f + 16.f * float(util::fmt("%d", r.score).size())) * k), 0.078f, 26.f * k, fade(0xF2F2F0FFu, std::min(1.f, a * 2.f)), 0);
}
bool rangeSpot(double now, const Vector3& at) {  // from spots(): true while a button of the range is what you see
    Range& r = g_range;
    if (!r.here || !onDeck(at) || game::vehicle().valid()) return false;
    const bool running = r.phase != 0;
    if (running && roomToSite(kAtRange, at).x < kLineX + 2.2f) return false;  // the button is the game's again while you shoot; a step back shows how to end it
    g_spot = running ? 7 : 6;
    if (!spotTick(now, g_spot, running ? "End the round" : "Start the gun range")) return true;
    if (running) { roundOver("ended"); return true; }
    std::string why;
    if (!rangeStart(&why)) util::notify("%s", i18n::tr(why.c_str()).c_str());
    return true;
}
void deckTick(double now, const Ped& me, const Vector3& at) {
    Range& r = g_range;
    if (const Vector3 here = roomToSite(kAtRange, at); here.x < 12.f && here.x > -30.f)  // the ceiling's line of light, on the targets too: whether you stand there or not
        for (const float x : {-3.0f, kNearX + 1.8f, kFarX + 1.8f}) GRAPHICS::DRAW_LIGHT_WITH_RANGE(siteToWorld(kAtRange, v3(x, kLaneY, 2.4f)), 255, 226, 198, 7.f, x > -4.f ? 6.f : 14.f);
    if (r.here && (!(r.who == me) || !onDeck(at))) deckOut();
    if (!r.here && onDeck(at) && !g_giving) deckIn(me);
    if (r.here && now >= r.again) {
        r.again = now + 0.5;
        WEAPON::SET_PED_INFINITE_AMMO_CLIP(me, TRUE);
        for (const Gun& g : r.guns) if (g.type && g.ammo > 0 && WEAPON::GET_PED_AMMO_BY_TYPE(me, g.type) < g.ammo) WEAPON::SET_PED_AMMO_BY_TYPE(me, g.type, g.ammo, 0);  // what no magazine holds
        harmless();
    }
    targetsTick(now);
    if (r.phase == 2) shotsTick(now, me);
    if (r.here) roundText(now);
}

// ---- the helicopter ----
// The Volatus: the largest of the game's six (12 m of rotor, 14.7 m long, six seats behind closed doors, wheels), and the one the city keeps for its "Ultra-Luxe"
// finds. How fast each of the six is, only the running game says (lab: skybase_helis). The others only when it doesn't come.
constexpr const char* kHelis[] = {"volatus", "swift", "supervolito", "maverick"};
constexpr float kHeliZ = 1.80f, kHeliBack = 0.92f, kHeliYaw = kSites[kAtPad].yaw;  // its middle above the pad on its wheels; its tail is longer than its nose
struct Heli {
    Vehicle v;
    int which = 0, epoch = -1, fixes = 0;
    double asked = 0, since = 0, next = 0;
    bool busy = false, loose = false, used = false, done = false;
} g_heli;
std::vector<Vehicle> g_flown;  // the ones you left with: the game's to tidy up, and ours to take away once you're far from them
double g_inAt = -99;           // when you last sat in it, or in anything else up here
void heliPlace(bool frozen) {
    ENTITY::FREEZE_ENTITY_POSITION(g_heli.v, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_heli.v, siteToWorld(kAtPad, v3(kPadX, kHeliBack, kHeliZ)), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(g_heli.v, v3(0, 0, std::remainder(g_yaw + kHeliYaw, 360.f) * (game::rotIsDegrees() ? 1.f : kDeg)), 2, TRUE);
    if (!frozen) ENTITY::FREEZE_ENTITY_POSITION(g_heli.v, FALSE), VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(g_heli.v, TRUE, 0, FALSE);
    g_heli.loose = !frozen, g_heli.since = util::now();
}
void heliJob() {  // worker fiber, its model is in
    Heli& h = g_heli;
    const int epoch = h.epoch;
    const uint64_t key = util::modelKey(kHelis[h.which]);
    const auto here = [&] { return epoch == g_epoch && g_on && !g_going && !g_leaving && !flying(); };
    Vehicle v;
    if (here() && scriptRoom(2)) {
        const bool ok = game::createVehicle(key, siteToWorld(kAtPad, v3(kPadX, kHeliBack, kHeliZ + 0.1f)), facing(kHeliYaw), &v) && game::exists(v);
        if (ok && !here()) gone(v);
        else if (ok) carClean(v, kHelis[h.which]), h.v = v, heliPlace(true), h.since = util::now(), util::log("skybase: the pad: a %s", kHelis[h.which]);
        else ++h.which, h.asked = 0, util::log("skybase: the pad: no helicopter was made");
    } else if (here()) h.done = true, util::log("skybase: the pad stays empty: the game has no more places");
    game::releaseModel(key);
    h.busy = false;
}
bool stayPadTaken();  // ported_skybase_stays.inl
void heliTick(double now, const Ped& me, const Vehicle& in) {
    Heli& h = g_heli;
    if (h.busy || now < h.next) return;
    h.next = now + 0.25;
    if (h.epoch != g_epoch) h = Heli{}, h.epoch = g_epoch;
    if (!h.v.valid()) {
        if (h.done || h.which >= int(std::size(kHelis)) || stayPadTaken()) return;
        const uint64_t key = util::modelKey(kHelis[h.which]);
        if (h.asked <= 0) h.asked = now;
        if (!game::modelValid(key) || now - h.asked > 60.0) { game::releaseModel(key), util::log("skybase: the pad: %s did not come", kHelis[h.which]), ++h.which, h.asked = 0; return; }
        if (!modelIn(key) || jobs::queued() || (now - h.asked < 40.0 && !unseen(siteToWorld(kAtPad, v3(kPadX, 0, 1.5f))))) return;
        h.busy = true;
        if (!jobs::post("The helicopter", [] { heliJob(); })) h.busy = false;
        return;
    }
    if (!game::exists(h.v)) { h.v = Vehicle{}, h.done = true; return; }  // a new one is there the next time
    if (in == h.v) { h.used = true; if (!h.loose) ENTITY::FREEZE_ENTITY_POSITION(h.v, FALSE), h.loose = true; return; }
    const Vector3 r = roomToSite(kAtPad, toRoom(game::coords(h.v)));
    if (h.used) { if (r.z < -60.f && game::dist(game::coords(me), game::coords(h.v)) > 80.f) gone(h.v), h.v = Vehicle{}, h.done = true; return; }  // you got out up here, and it fell
    if (!roofIn()) { if (h.loose) heliPlace(true); return; }  // while you are inside the roof isn't there: it waits, held, until it is
    if (!h.loose) { if (now - h.since > 1.0) heliPlace(h.fixes > 2 && game::dist(game::coords(me), game::coords(h.v)) > 7.f); return; }
    if (std::hypot(r.x - kPadX, r.y - kHeliBack) > 1.5f || r.z < 0.8f || r.z > 3.f) ++h.fixes, util::log("skybase: the helicopter stood at %.1f, %.1f, %.1f: put back", r.x, r.y, r.z), heliPlace(true);
}
void handOver(const Vehicle& v) {  // from now on a helicopter as any other in the city: nothing holds it, nothing keeps it
    g_flown.push_back(v);
    Entity ref = v;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
}
void flownTick(double now) {
    static double s_next = 0;
    if (g_flown.empty() || (now < s_next && s_next - now < 3.0)) return;
    s_next = now + 1.0;
    for (size_t i = g_flown.size(); i-- > 0;) {
        const Vehicle v = g_flown[i];
        if (game::exists(v)) {
            if (v == game::vehicle() || g_on || g_going || v == g_car || v == g_thaw.v || game::dist(game::coords(game::me()), game::coords(v)) < 250.f) continue;
            gone(v);
        }
        g_flown.erase(g_flown.begin() + long(i));
    }
}
void rangeGone() {  // from clean(), and whenever the room itself goes
    deckOut();
    for (Own& o : g_range.own) if (o.state == 1) gone(o.o);
    ownModelsGo();
    const bool busy = g_range.busy, making = g_heli.busy;
    g_range = Range{}, g_range.busy = busy;
    if (g_heli.v.valid() && game::exists(g_heli.v)) { if (game::vehicle() == g_heli.v) handOver(g_heli.v); else gone(g_heli.v); }
    g_heli = Heli{}, g_heli.busy = making;
    g_inAt = -99;
}
void flewOff() {  // as after a jump (landed()): everything as in any other minute of the game, but the way back is kept
    const Vector3 at = game::coords(game::me());
    util::log("skybase: flown off, at %.0f, %.0f, %.0f", at.x, at.y, at.z);
    padBack();
    clean();
    carToPlace();
    savesBack();
    g_guns.clear();
    g_fly = Fly{};
    g_on = g_leaving = g_died = g_down.on = false;
    ended();
    g_after = {true, util::now() + kKept};
    util::notify(g_car.valid() || g_thaw.key ? "Back From the Jump on the Fun page takes you to your car" : "Back From the Jump on the Fun page takes you to where you were");
}
bool showFlies();  // ported_skybase_cars.inl: you are on the way down in one of the cars, which has its own end
void rangeTick(double now) {  // from step(), every frame, in the skybase or not
    flownTick(now);
    if (!g_on) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (g_fly.on) { if (g_made.empty()) rangeGone(); return; }  // out of sight above you
    if (g_going || g_leaving || g_down.on) return deckOut();
    const Vector3 at = game::coords(me);
    if (!alive(me)) { deckOut(), g_inAt = -99; return; }
    if (loadingScreen() || cutscene() || teleport::busy() || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return deckOut();
    const bool free_ = noclip::active() || freecam::active() || spooner::active();
    const Vehicle in = game::vehicle();
    if (in.valid()) {
        g_inAt = free_ ? -99 : now;
        const float along = std::hypot(at.x - g_base.x, at.y - g_base.y), up = std::fabs(at.z - g_base.z);
        float x = 9, y = 9;
        const bool seen = game::worldToScreen(g_base, &x, &y) && x > -0.1f && x < 1.1f && y > -0.1f && y < 1.1f;
        if (!free_ && !showFlies() && (along > 270.f || up > 180.f || (!seen && (along > 160.f || up > 120.f)))) return flewOff();
    } else if (now - g_inAt < 5.0 && !free_ && !nearBy(at) && yes(ENTITY::IS_ENTITY_IN_AIR(me))) {  // out of it in the air: as over the edge, with a parachute
        g_inAt = -99;
        deckOut();
        return jump(me);
    }
    ownTick(now);
    deckTick(now, me, toRoom(at));
    heliTick(now, me, in);
}
