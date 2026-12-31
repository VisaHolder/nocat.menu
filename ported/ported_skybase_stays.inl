// The skybase stays once it is up. Once you have been up, its solid outside stays in the sky until you switch it
// off: floor, outer walls, rails, columns, roof, ramp, and what of the look is seen from outside. The inside is made again behind the black when you come back.
// Only this file knows about it; g_on goes on meaning "you are up there", and while you are down the game saves as ever.
//
// Room comes first. The game ends itself when its list of things of scripts (400) or its table of references (1850) is full. So the outside is made and kept only
// while kStayLow places are free for the game and the street, and it goes away by itself for a mission, a scene or another mode, and comes back after it.
//
// Hooked in at: roomGone (stayKeep), build (stayTake), parkedTake (stayCars), showGone and showIn (where you put the show cars), heliTick (the pad is taken),
// enter (the way in from the roof, stayUp), step (stayTick), row, soon, off, rows and label.
constexpr int kStayLow = 64 + 60, kStayBack = kStayLow + 20, kStayLooks = 20;  // places left free: in reserve and for a busy street; more before it comes back; more again for what is only looks
constexpr int kStayRefsLow = 60, kStayRefsBack = 350;         // references over the eighth that is never ours
constexpr size_t kStayCars = 8;
struct StayPiece { Piece p; int kind = 0, is = 0; bool ours = true; Object o; uint64_t holder[4] = {}; double since = 0; };  // kind: 1 solid, 2 look, 3 only while you are near, 4 that too, and only with room to spare. is: 0 not there, 1 there, 2 on its way, 3 given up for a while
struct StayCar { Vehicle v; Vector3 at{}, turn{}; float heading = 0; uint64_t key = 0; std::string is; bool seen = true, hidden = false; };
struct StayShow { bool set = false; Vector3 at{}, turn{}; };
struct Stay {
    double twinNot = 0;           // no second panels before that
    bool close = true;            // you are near: its walls stand too, behind the stone
    bool on = false, away = false, screen = false, had = false, near_ = false, busy = false, loaded = false;
    bool door = false;            // you came by air and go in from the roof
    bool ground_ = false;
    std::string why;              // why it is away
    Vector3 ground{};             // the last firm ground you stood on down there: the way back when you came by air
    float groundHeading = 0;
    double awayAt = 0, clear = 0, lookNext = 0, carsNext = 0, saveNext = 0, lostAt = 0;
    int lost = 0, made = 0;       // pieces the game took away; pieces made again
    std::vector<StayPiece> all;
    std::vector<StayCar> cars;
    StayShow show[kShowCount];
} g_stay;

int stayPart(const Piece& p) {  // 1: solid and outside; 2: looks, seen from outside; 0: goes with the inside
    if (p.part < kOwnFromPart || p.unseen) return 0;
    const char* n = model(p.part).name;
    const Vector3& m = p.mid;
    const auto is = [&](const char* s) { return strstr(n, s) != nullptr; };
    if (p.solid) {
        if (is("code_block_5x5")) {
            if (m.z < 0.35f || m.z > 8.8f || (m.y > -2.6f && m.y < -2.4f && m.z > 4.5f && m.z < 5.3f && std::fabs(m.x) < 21.f)) return 1;  // floor, roof, the upper floor's edge
            return m.y < -12.4f ? 1 : std::fabs(m.x) > 21.4f ? 3 : 0;  // the back wall always: the stone before it is seen from outside only
        }
        if (is("railing_sidemount")) return m.z < 1.f;
        return is("racing_ramp") || is("column_04");
    }
    if (is("stone_panels_core") && m.y < -13.3f && m.z > 5.f && std::fabs(m.x) < 14.5f) return 0;  // left out: the dark wall behind is the band of the long side
    if (is("stone_panels_core") && ((m.y < -13.3f && m.y > -13.39f) || (std::fabs(m.x) > 22.47f && std::fabs(m.x) < 22.495f))) return 4;  // the second of each two
    if (is("stone_panels_core")) return m.y < -13.39f || std::fabs(m.x) > 22.495f || (m.x > 22.f && m.x < 22.06f && m.y > 3.f) ? 2 : 0;  // the outer one of each two; and the wall by the portals
    if (is("light_strip_01b")) return m.y > -1.1f ? 2 : 0;
    if (is("beam_04a")) return m.y > 14.6f ? 2 : 0;
    if (is("sn35_mod2b") || is("marble_panel") || is("prefab_am_fakeint") || is("ringlight")) return 2;
    if (is("int_hng_2") || is("helipad_rig")) return 2;
    return 0;
}
int stayRank(const char* n) {  // when places are short the first ones stand: what is big first
    const char* const order[] = {"int_hng_2", "stone_panels", "light_strip", "sn35_mod2b", "marble_panel", "fakeint", "helipad_rig", "ringlight"};
    int i = 0;
    while (i < int(std::size(order)) && !strstr(n, order[i])) ++i;
    return i;
}
bool stayOn() { return g_stay.on; }
int stayFree() { const ScriptPool s = scriptPool(); return s.size ? s.size - s.used : 0; }  // can't be read: never
bool stayRoom(int more, bool back) { return stayFree() - more >= (back ? kStayBack : kStayLow) && nocatRefsRoom(8) - more >= (back ? kStayRefsBack : kStayRefsLow); }
constexpr float kStayFar = 1750.f, kStayFarBack = 1600.f;  // from there nothing of it is drawn (stayFar): it does not stand
float stayOff_() { return game::dist(game::coords(game::me()), g_base); }
bool stayOver() {
    return stayOff_() > (g_stay.away ? kStayFarBack : kStayFar);
}
bool stayPutDown() {  // a teleport is at work: it stands again once the street has settled
    return teleport::busy();
}
int stayCount(int kind) { return int(std::count_if(g_stay.all.begin(), g_stay.all.end(), [&](const StayPiece& s) { return s.kind == kind; })); }
int stayThere(int kind = 0) { int n = 0; for (const StayPiece& s : g_stay.all) n += s.is == 1 && (!kind || s.kind == kind) && game::exists(s.o); return n; }
bool stayLasts(const Object& o) { return game::exists(o) && !game::streetEntity(o); }
bool stayUpon(const Vector3& r) { return r.x > kRamp.x0 - 1.f && r.x < 23.5f && r.y > -14.5f && r.y < 15.f && r.z > -1.f && r.z < kRoofZ + 6.f; }  // in the base's measure
void stayFar(const Object& o) { ENTITY::SET_ENTITY_LOD_DIST(o, 1500); }  // seen from the street 800 m below
bool stayOuter(int piece) { return g_stay.on && piece >= 0 && size_t(piece) < g_plan.size() && stayPart(g_plan[size_t(piece)]); }
void stayAway(const char* why);
void stayWitness(bool seen) {  // one piece stays when it is away, unseen: gone after a loading screen means another game was loaded
    if (g_stay.all.empty() || g_stay.all[0].is != 1 || !game::exists(g_stay.all[0].o)) return;
    ENTITY::SET_ENTITY_VISIBLE(g_stay.all[0].o, seen);
    ENTITY::SET_ENTITY_COLLISION(g_stay.all[0].o, seen, seen, FALSE);
}
void stayList() {  // from the plan, the solid ones first
    if (!g_stay.all.empty()) return;
    for (const int kind : {1, 2, 3, 4}) for (const Piece& p : g_plan) if (stayPart(p) == kind) { StayPiece s; s.p = p, s.kind = kind; g_stay.all.push_back(s); }
    for (size_t k = 0; k < std::size(kOwnModels); ++k) if (!strcmp(kOwnModels[k].name, "int_hng_2_gfa_floor_01"))  // six big ones for the many tiles of the lower floor
        for (int i = 0; i < 6; ++i) {
            StayPiece s;
            s.p = Piece{}, s.kind = 2, s.p.part = kOwnFromPart + int(k), s.p.mid = v3(float(i / 2 - 1) * 13.f, i % 2 ? 4.6f : -4.7f, -0.036f + 0.002f * float(i)), s.p.look = kPlain, s.p.solid = false;
            g_stay.all.push_back(s);
        }
    const auto extra = [](const char* name, int kind, const Vector3& mid, const Vector3& turn, bool solid) {  // not in the room's plan: gone again when you are in
        for (size_t k = 0; k < std::size(kOwnModels); ++k) if (!strcmp(kOwnModels[k].name, name)) {
            StayPiece s;
            s.p = Piece{}, s.kind = kind, s.p.part = kOwnFromPart + int(k), s.p.mid = mid, s.p.turn = turn, s.p.look = kPlain, s.p.solid = solid;
            g_stay.all.push_back(s);
        }
    };
    for (const float x : {-9.96f, -4.98f}) extra("prop_am_code_block_5x5", 1, v3(x, -13.31f, 2.5f), v3(90.f, 0, 0), true);  // behind the barber and the tattooist the room's own two are unseen; 2 cm off theirs: not taken for them
    for (const float x : {-11.5f, 11.5f}) for (const float z : {4.78f, 9.35f}) extra("prop_am_light_strip_01b", 2, v3(x, -13.65f, z), v3(0, 0, 180.f), false);  // light lines under and over the band
    std::stable_sort(g_stay.all.begin(), g_stay.all.end(), [](const StayPiece& a, const StayPiece& b) { return a.kind != b.kind ? a.kind < b.kind : a.kind == 2 && stayRank(model(a.p.part).name) < stayRank(model(b.p.part).name); });
}
bool stayWants(const StayPiece& s) { return s.kind < 3 || (g_stay.close && (s.kind == 3 || util::now() >= g_stay.twinNot)); }
int stayWanted() { int n = 0; for (const StayPiece& s : g_stay.all) n += stayWants(s); return n; }
bool stayLamps();
int stayIndex(const StayPiece& s) {  // where it is in the plan of now
    for (size_t i = 0; i < g_plan.size(); ++i) if (g_plan[i].part == s.p.part && game::dist(g_plan[i].mid, s.p.mid) < 0.001f && game::dist(g_plan[i].turn, s.p.turn) < 0.01f) return int(i);
    return -1;
}
void stayKeep() {  // before the room goes: the outside is not part of it any more
    if (!g_stay.on || g_made.empty() || g_plan.empty()) return;
    stayList();
    std::vector<int> of(g_plan.size(), -1);
    for (size_t k = 0; k < g_stay.all.size(); ++k) if (const int i = g_stay.all[k].is == 1 && game::exists(g_stay.all[k].o) ? -1 : stayIndex(g_stay.all[k]); i >= 0) of[size_t(i)] = int(k);
    int n = 0;
    for (size_t k = 0; k < g_made.size();) {
        const Made m = g_made[k];
        const int to = m.piece >= 0 && size_t(m.piece) < of.size() ? of[size_t(m.piece)] : -1;
        if (to < 0 || !game::exists(m.o)) { ++k; continue; }
        StayPiece& s = g_stay.all[size_t(to)];
        s.o = m.o, s.is = 1, s.ours = !m.lent, ++n;
        stayFar(s.o);
        for (size_t q = 0; q < g_lending.size();) if (int(g_lending[q].piece) == m.piece) g_lending[q] = g_lending.back(), g_lending.pop_back(); else ++q;
        g_made[k] = g_made.back(), g_made.pop_back();
    }
    g_stay.away = false, g_stay.why.clear(), g_stay.clear = 0, g_stay.close = true;
    g_typesKeep = true, g_stayLamps = &stayLamps;
    util::log("skybase: its outside stays: %d of %zu pieces", n, g_stay.all.size());
    if (stayThere(1) * 2 < stayCount(1)) stayAway("landing");  // most of it went before you were put down: it comes back when the street has settled
}
void stayTake() {  // you are up there again: what stands already is the room's, and its looks are handed back to the game as all looks are
    if (g_stay.all.empty() || g_state.size() != g_plan.size()) return;
    stayWitness(true);
    int n = 0;
    for (StayPiece& s : g_stay.all) {
        if (s.is == 2) vspawn::nocatObjectDrop(s.holder);
        const int i = s.is == 1 && game::exists(s.o) ? stayIndex(s) : -1;
        if (i >= 0 && !g_state[size_t(i)]) {
            Made m;
            m.o = s.o, m.piece = i;
            g_made.push_back(m), g_state[size_t(i)] = 1, ++n;
            if (!s.p.solid) g_lending.push_back({size_t(i), s.o, util::now() + 0.3});
        } else if (s.is == 1 && game::exists(s.o)) gone(s.o);
        s.is = 0, s.ours = true, s.o = Object{};
    }
    if (n) util::log("skybase: %d pieces stood there already", n);
}
bool stayMade(StayPiece& s, const Object& o) {
    float d = 0;
    settle(o, model(s.p.part), toWorld(s.p.mid), v3(s.p.turn.x, s.p.turn.y, s.p.turn.z + g_yaw), &d);
    dress(o, s.p.look, s.p.solid);
    if (s.p.tint) vh::invoke<void>(0xACDB2FCC68E25FFAull, o, int(s.p.tint));
    stayFar(o);
    s.o = o, s.is = 1, s.ours = true, ++g_stay.made;
    return d < 0.5f;
}
void stayMake(double now) {  // what is missing, a few at a time, solid ones first
    if (g_stay.lost > 300 && game::dist(game::coords(game::me()), g_base) > 1200.f) return;  // the game takes them out there again and again: when you come nearer
    int ways = 0;
    for (StayPiece& s : g_stay.all) if (s.is == 2) {
        Object o;
        const int r = vspawn::nocatObjectPoll(s.holder, &o);
        if (r > 0) game::nocatObjectMade(o), stayMade(s, o);
        else if (r < 0 || now - s.since > 12.0) { if (!r) vspawn::nocatObjectDrop(s.holder); s.is = 3, s.since = now; }
        else ++ways;
    }
    bool open = false;
    for (StayPiece& s : g_stay.all) {
        if (s.is == 3 && now - s.since > 20.0) s.is = 0;
        if (s.is || !stayWants(s)) continue;
        if (s.kind == 4 && !stayRoom(ways + 5, false)) break;  // the last ones in the list
        open = true;
        if (ways >= 8 || !stayRoom(ways + 1 + (s.kind == 2 ? kStayLooks : 0), false)) break;
        const Model& m = model(s.p.part);
        const uint64_t key = util::modelKey(m.name);
        if (!modelIn(key) && !(typeOf(m.name) >= 0 && game::modelValid(key))) continue;  // parts of an interior never say they are in: the game loads them as it makes the piece
        const Vector3 c = v3((m.lo.x + m.hi.x) / 2, (m.lo.y + m.hi.y) / 2, (m.lo.z + m.hi.z) / 2), w = spin(c, v3(s.p.turn.x, s.p.turn.y, s.p.turn.z + g_yaw)), mid = toWorld(s.p.mid);
        s.since = now;
        if (vspawn::nocatObjectBegin(key, v3(mid.x - w.x, mid.y - w.y, mid.z - w.z), s.holder)) s.is = 2, ++ways;
        else s.is = 3;
    }
    static bool s_open = false;
    if (std::exchange(s_open, open || ways) && !s_open) {  // whole again: the models are the game's to keep or not
        for (const StayPiece& s : g_stay.all) game::releaseModel(util::modelKey(model(s.p.part).name));
        util::log("skybase: its outside is whole: %d of %zu pieces", stayThere(), g_stay.all.size());
    }
}
void stayLook(double now) {  // twice a second: what the game took away, and what is not ours yet
    if (now < g_stay.lookNext && g_stay.lookNext - now < 3.0) return;
    g_stay.lookNext = now + 0.5;
    const float off_ = game::dist(game::coords(game::me()), g_base);
    g_stay.close = off_ < (g_stay.close ? 600.f : 450.f);
    int n = 0;
    for (StayPiece& s : g_stay.all) {
        if (s.is != 1) continue;
        if (!game::exists(s.o)) { s.is = 0, s.ours = true, n += stayWants(s); continue; }
        if (!stayWants(s) && s.ours) { gone(s.o), s.is = 0, s.o = Object{}; continue; }
        if (s.ours || !stayRoom(1 + (s.kind == 2 ? kStayLooks : 0), false)) continue;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(s.o, TRUE, TRUE);
        s.ours = true;
    }
    if (!n) return;
    g_stay.lost += n, g_stay.lostAt = now;
    util::log("skybase: %d pieces of its outside had gone, %.0f m from you", n, game::dist(game::coords(game::me()), g_base));
}
bool stayLamps() {  // from the lights' fiber, every frame: the big lamps of the hall, seen from outside
    if (!g_stay.on || g_stay.away || g_stay.all.empty() || g_on || !beamsOn() || game::dist(CAM::GET_FINAL_RENDERED_CAM_COORD(), g_base) > 1500.f) return false;
    const bool day = dayNow();
    beamsStart();
    for (const auto& l : kOwnLamps) if (l.range >= 9.f) {
        float range = l.range;
        if (l.z > 0.f && std::fabs(l.x) < 22.f) range = std::min(range, std::min(l.y + 13.1f, l.z > 5.f && l.y < 0.f ? 22.2f - std::fabs(l.x) : 99.f));  // these lamps shine through walls: not as far as the outer stone, its grooves would light up
        if (range > 2.f) beam(toWorld(v3(l.x, l.y, l.z)), l.r, l.g, l.b, range, (day ? l.day : l.night) * g_lampTimes);
    }
    beamsDone();
    return true;
}
void stayDrop(bool witness) {  // its pieces go
    for (size_t i = 0; i < g_stay.all.size(); ++i) {
        StayPiece& s = g_stay.all[i];
        if (s.is == 2) vspawn::nocatObjectDrop(s.holder);
        if (s.is == 1 && game::exists(s.o)) {
            if (witness && !i && s.ours) continue;
            if (s.ours) gone(s.o); else g_toTake.push_back(s.o);
        }
        s.is = 0, s.ours = true, s.o = Object{};
    }
    if (witness) stayWitness(false);
}
// ---- what you left up there ----
void stayHold(const Vehicle& v, bool seen) {
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    ENTITY::SET_ENTITY_COLLISION(v, seen, seen, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(v, seen);
}
void stayLoose(const StayCar& c) {
    if (!game::exists(c.v)) return;
    ENTITY::SET_ENTITY_COLLISION(c.v, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(c.v, c.seen);
    ENTITY::FREEZE_ENTITY_POSITION(c.v, FALSE);
}
bool stayCarHas(const Vehicle& v) { return std::any_of(g_stay.cars.begin(), g_stay.cars.end(), [&](const StayCar& c) { return c.v == v; }); }
void stayCars(double now, bool all) {  // a car of yours that stands there is held just so, and noted. all: you are leaving, whatever it does
    if (!all && now < g_stay.carsNext && g_stay.carsNext - now < 3.0) return;
    g_stay.carsNext = now + 1.0;
    if (friends()) return;
    Entity near_[24];
    const int n = nocatNearAll(1, &g_base, 60.f, near_, 24);
    for (int i = 0; i < n; ++i) {
        const Vehicle v = near_[i];
        if (!game::exists(v) || v == game::vehicle() || v == g_car || v == g_carLeft || v == g_heli.v || showCar(v) || showMarked(v) || parkedHas(v) || stayCarHas(v)) continue;
        const Vector3 at = game::coords(v);
        if (!stayUpon(toRoom(at)) || (!all && (ENTITY::GET_ENTITY_SPEED(v) > 0.3f || yes(ENTITY::IS_ENTITY_IN_AIR(v))))) continue;
        if (g_stay.cars.size() >= kStayCars) { util::log("skybase: more than %zu cars up there: this one is not looked after", kStayCars); continue; }
        if (game::streetEntity(v)) { if (!scriptRoom(1)) continue; ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE); }
        StayCar c;
        c.v = v, c.at = at, c.turn = ENTITY::GET_ENTITY_ROTATION(v, 2), c.heading = game::heading(v), c.key = game::modelOf(v), c.is = vsaved::nocatNote(v), c.seen = yes(ENTITY::IS_ENTITY_VISIBLE(v));
        g_flown.erase(std::remove(g_flown.begin(), g_flown.end(), v), g_flown.end());  // a helicopter you left with and brought back
        ENTITY::SET_ENTITY_VELOCITY(v, Vector3{});
        stayHold(v, c.seen);
        g_stay.cars.push_back(c);
        util::log("skybase: a car of yours stays up there");
    }
}
bool stayCarMake(StayCar& c) {  // worker fiber: the game had put it away, so it is built again from its note, held where it stood
    if (game::exists(c.v)) return true;
    if (const Vehicle v = carThere(c.at, c.key); v.valid()) return c.v = v, stayHold(v, c.seen && !c.hidden), true;
    if (c.is.empty() || vsaved::nocatOwnModel(c.key)) return false;  // never two of a registered one
    Vehicle v;
    const bool ok = scriptRoom(1) && game::loadModel(c.key, 4000) && game::createVehicle(c.key, c.at, c.heading, &v) && game::exists(v);
    game::releaseModel(c.key);
    if (!ok) return false;
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    vsaved::nocatFit(v, c.is);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, c.at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_ROTATION(v, c.turn, 2, TRUE);
    c.v = v, stayHold(v, c.seen && !c.hidden);
    util::log("skybase: the car you left up there had been put away by the game and stands there again");
    return true;
}
void stayCarsMissing() {  // near enough to be seen: in its place again before you are there
    if (g_stay.busy || g_stay.away || game::dist(game::coords(game::me()), g_base) > 350.f) return;
    if (std::none_of(g_stay.cars.begin(), g_stay.cars.end(), [](const StayCar& c) { return !game::exists(c.v); })) return;
    g_stay.busy = jobs::post("Your car", [] {
        for (size_t i = g_stay.cars.size(); i-- > 0;) {
            StayCar c = g_stay.cars[i];
            const bool ok = stayCarMake(c);  // the list may be another one after it
            if (i >= g_stay.cars.size() || game::dist(g_stay.cars[i].at, c.at) > 0.01f) { if (ok && !stayCarHas(c.v)) stayLoose(c); break; }
            if (ok) g_stay.cars[i] = c;
            else if (vsaved::nocatOwnModel(c.key)) util::notify("The game has put away the car you left in the Skybase: get it back from your garage"), g_stay.cars.erase(g_stay.cars.begin() + long(i));
        }
        g_stay.busy = false;
    });
}
void stayCarsDown() {  // the base is switched off: they come to you, the way of ported_skybase_parked.inl. Worker fiber
    std::vector<StayCar> cars = std::exchange(g_stay.cars, {});
    for (StayCar& c : cars) {
        if (!stayCarMake(c)) { util::notify("A car you left in the Skybase could not be brought down%s", vsaved::nocatOwnModel(c.key) ? ": get it back from your garage" : ""); continue; }
        stayHold(c.v, false);
        g_parked.push_back({c.v, c.seen, util::now()});
        parkedUnder(c.v);
    }
}
void stayShowNote() {  // before the show cars go: where you put them
    if (!g_stay.on) return;
    for (int i = 0; i < kShowCount; ++i) {
        const Show& s = g_shows[i];
        StayShow& n = g_stay.show[i];
        if (!s.v.valid() || !s.taken) continue;  // where it was, or where it was the last time
        n = StayShow{};
        if (!game::exists(s.v) || s.v == game::vehicle()) continue;
        const Vector3 at = game::coords(s.v), r = toRoom(at);
        if (inHall(r) && !yes(ENTITY::IS_ENTITY_IN_AIR(s.v)) && std::hypot(r.x - kStandX, r.y - kStandY) > 3.5f) n = {true, at, ENTITY::GET_ENTITY_ROTATION(s.v, 2)};
    }
}
void stayShowPut() {  // after they were made
    for (int i = 0; i < kShowCount; ++i) if (const StayShow& n = g_stay.show[i]; n.set && g_shows[i].v.valid() && game::exists(g_shows[i].v)) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_shows[i].v, n.at, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_ROTATION(g_shows[i].v, n.turn, 2, TRUE);
    }
}
bool stayPadTaken() {
    Entity v[4];
    const Vector3 pad = toWorld(v3(9.f, 0.f, kPadZ + 1.f));
    return nocatNearAll(1, &pad, 7.f, v, 4) > 0;
}
int stayMarkIds(int* out, int cap, uint32_t style = 0);  // 0: every style of a mission's mark
void stayUp() {  // you are in, still behind the black: from now on it stays
    int id;
    g_stay.on = scriptPool().size > 0 && stayMarkIds(&id, 1) >= 0 && weatherfix::missionNow() >= 0;  // nor where the game does not say that a mission runs  // where the list can't be read it goes as it always did
    g_stay.door = false;
    for (StayCar& c : g_stay.cars) if (c.hidden = false; stayCarMake(c)) stayLoose(c);
    g_stay.cars.clear();
}
// ---- while you are down ----
void stayOff() {  // switched off: from any fiber
    if (!g_stay.on && g_stay.all.empty()) return;
    g_stay.on = false;
    if (!g_on) savesBack();
    if (g_on || g_going) return;  // the ordinary way out takes everything; what it does not know of goes when it is over
    stayDrop(false), g_stay.all.clear();
    if (g_stay.cars.empty() || !jobs::post("Your cars", [] { stayCarsDown(); g_stay = Stay{}; })) stayCarsDown(), g_stay = Stay{};
}
void stayOffNow() {  // the menu is being unloaded: nothing may wait
    stayDrop(false);
    for (const StayCar& c : g_stay.cars) if (game::exists(c.v)) stayHold(c.v, false), g_parked.push_back({c.v, c.seen, util::now()});  // parkedLoose() puts them down
    g_stay = Stay{};
    typesFree(), g_stayLamps = nullptr;
}
constexpr float kStayStart = 200.f, kStayStartBack = 280.f;  // metres from a mission's mark, over the ground: away, and back
constexpr uint32_t kMissionStyle = 0x63B83205u;  // blip_style_mission: the parent of every style a mission's mark can have
int stayStyleOf(uint32_t style, uint32_t root) {  // does it go back to that one, as the game groups its styles? A style the game's table doesn't have counts as one; -1: the table can't be read. Only inside NC_TRY
    const uint64_t base = uint64_t(getGameBase());
    const uint64_t first = *reinterpret_cast<const volatile uint64_t*>(base + 0x999AA00);
    const uint32_t count = *reinterpret_cast<const volatile uint16_t*>(base + 0x999AA08);
    if (first < 0x10000 || first >= (1ull << 47) || count < 100) return -1;
    for (int up = 0; up < 16; ++up) {
        if (style == root) return 1;
        if (!style) return 0;
        uint32_t lo = 0, hi = count;
        while (lo < hi) { const uint32_t mid = (lo + hi) / 2; *reinterpret_cast<const volatile uint32_t*>(first + 0x28ull * mid) < style ? lo = mid + 1 : hi = mid; }
        if (lo == count || *reinterpret_cast<const volatile uint32_t*>(first + 0x28ull * lo) != style) return 1;
        style = *reinterpret_cast<const volatile uint32_t*>(first + 0x28ull * lo + 8);
    }
    return 1;
}
int stayMarkIds(int* out, int cap, uint32_t style) {  // the marks where a mission can be started; -1: can't be read
    if (uint32_t(getGameVersion()) != 1794606036u) return -1;
    const uint64_t base = uint64_t(getGameBase());
    const auto good = [](uint64_t p) { return p >= 0x10000 && p < (1ull << 47); };
    int n = 0;
    NC_TRY {
        if (stayStyleOf(kMissionStyle, kMissionStyle) < 0 || stayStyleOf(0x3010C163u, kMissionStyle) != 1 || stayStyleOf(0xFF09764Cu, kMissionStyle) != 0) return -1;  // a mission's and a store's: the table is what we take it for
        const uint64_t list = base ? *reinterpret_cast<const volatile uint64_t*>(base + 0x7BC6828) : 0;
        if (!good(list)) return -1;
        const uint64_t first = *reinterpret_cast<const volatile uint64_t*>(list), words = *reinterpret_cast<const volatile uint64_t*>(list + 0x28);
        const uint32_t size = *reinterpret_cast<const volatile uint32_t*>(list + 8), fit = *reinterpret_cast<const volatile uint32_t*>(list + 0xC), inUse = *reinterpret_cast<const volatile uint32_t*>(list + 0x30);
        if (!good(first) || !good(words) || size < 0x150 || size > 0x1000 || !fit || fit > 0x4000 || !inUse) return -1;
        for (uint32_t i = 0; i < fit && n < cap; ++i) {
            if ((*reinterpret_cast<const volatile uint32_t*>(words + 4ull * i) & inUse) != inUse) continue;
            const uint64_t b = first + uint64_t(i) * size;
            if (*reinterpret_cast<const volatile uint8_t*>(b + 0x14A)) continue;
            const uint32_t main_ = *reinterpret_cast<const volatile uint32_t*>(b + 0x88), more = *reinterpret_cast<const volatile uint32_t*>(b + 0x44);
            bool is = style ? main_ == style : main_ && stayStyleOf(main_, kMissionStyle) == 1;
            const uint64_t styles = *reinterpret_cast<const volatile uint64_t*>(b + 0x48);  // a script can add one to a mark that is there already
            for (uint32_t k = 0; !style && !is && k < more && k < 16 && good(styles); ++k) if (const uint32_t h = *reinterpret_cast<const volatile uint32_t*>(styles + 4ull * k)) is = stayStyleOf(h, kMissionStyle) == 1;
            if (!is) continue;
            out[n++] = *reinterpret_cast<const volatile int*>(b + 0x140);
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return n;
}
std::vector<Vector3> g_stayMarks;
bool g_stayMarksKnown = false;
void stayMarks(double now) {  // twice a second
    static double s_next = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.5;
    int ids[128];
    const int n = game::nativeOk(0x684259FCDFE3CE68ull) ? stayMarkIds(ids, 128) : -1;
    g_stayMarks.clear(), g_stayMarksKnown = n >= 0;
    for (int i = 0; i < n; ++i) if (const Vector3 at = vh::invoke<Vector3>(0x684259FCDFE3CE68ull, ids[i]); at.x || at.y) g_stayMarks.push_back(at);
}
float stayToStart(const Vector3& at) { float best = 1e9f; for (const Vector3& m : g_stayMarks) best = std::min(best, float(std::hypot(m.x - at.x, m.y - at.y))); return best; }
struct StayStart { Vector3 at{}; bool on = false; double goneAt = 0; } g_stayStart;  // the mark it is away for. The game takes it off the map as the mission's start begins, seconds before it says that one runs
constexpr double kStartHold = 60.0, kStartHoldNear = 300.0;  // so long it stays away after the mark went: wherever the start takes you, and as long as you are still there
bool stayNearStart() {  // every frame, or a jump of yours right onto one would be too fast for it
    stayMarks(util::now());
    if (!g_stayMarksKnown) return true;
    const double now = util::now();
    const Vector3 me = game::coords(game::me());
    const float far_ = g_stay.away ? kStayStartBack : kStayStart;
    const Vector3* next = nullptr;
    float best = far_;
    for (const Vector3& m : g_stayMarks) if (const float d = std::hypot(m.x - me.x, m.y - me.y); d < best) best = d, next = &m;
    if (next) return g_stayStart = {*next, true, 0}, true;
    if (!g_stayStart.on) return false;
    for (const Vector3& m : g_stayMarks) if (std::hypot(m.x - g_stayStart.at.x, m.y - g_stayStart.at.y) < 1.f) return g_stayStart = {}, false;  // still on the map: you went away from it
    if (!g_stayStart.goneAt || g_stayStart.goneAt > now) g_stayStart.goneAt = now, util::log("skybase: the mission's mark is gone, %.0f m from you: it stays away for now", std::hypot(g_stayStart.at.x - me.x, g_stayStart.at.y - me.y));
    const double since = now - g_stayStart.goneAt;
    if (since < kStartHold || (since < kStartHoldNear && std::hypot(g_stayStart.at.x - me.x, g_stayStart.at.y - me.y) < kStayStartBack)) return true;
    if (since < 600.0 && !yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) && !freecam::active()) return true;  // the start's own scene is no cutscene to the game's word for one: seen by its camera
    return g_stayStart = {}, false;
}
const char* stayNo() {  // it has to go away for that
    if (weatherfix::missionNow() == 1 || g_missionTest) return g_stayStart = {}, "a mission";
    if (cutscene()) return "a scene";
    if (stayNearStart()) return "a mission start";
    if (friends()) return "multiplayer";
    if (ported_zworld::on() || zplace::on() || ported_survive::on() || (current() && !g_on)) return "another mode";
    return nullptr;
}
void stayAway(const char* why) {
    g_stay.away = true, g_stay.why = why, g_stay.awayAt = util::now(), g_stay.clear = 0;
    stayDrop(true);
    for (StayCar& c : g_stay.cars) if (c.hidden = true; game::exists(c.v)) stayHold(c.v, false);  // held in the air, unseen: it falls nowhere
    util::log("skybase: away for %s; %d places free, %d references", why, stayFree(), nocatRefsRoom(8));
    if (g_stay.why == "far" || g_stay.why == "landing") return;  // nobody sees it from there
    if (g_stay.why == "a scene") return;  // at the hospital too: said only when it was long
    if (g_stay.why == "a mission start") {  // said twice at most: you may pass many of them
        static int s_said = 0;
        if (s_said++ < 2) util::notify("A mission can start near here: the Skybase is away until you are farther off");
        return;
    }
    if (g_stay.why == "room") util::notify("The game needs the room: the Skybase is away for now and comes back by itself");
    else util::notify("The Skybase is away during %s. It comes back after it", i18n::tr(why).c_str());
}
void stayBackAgain() {
    const bool say_ = g_stay.why != "far" && g_stay.why != "landing" && (g_stay.why != "a scene" && g_stay.why != "a mission start") || util::now() - g_stay.awayAt > 20.0;
    g_stay.away = false, g_stay.why.clear();
    stayWitness(true);
    for (StayCar& c : g_stay.cars) if (c.hidden = false; game::exists(c.v)) stayHold(c.v, c.seen);
    util::log("skybase: back in the sky after %.0f s", util::now() - g_stay.awayAt);
    if (say_) util::notify("The Skybase is back in the sky");
}
void stayDoorJob() {  // worker fiber: in from the roof, the way back is to the last ground you stood on
    std::string why;
    onFoot();
    g_stay.door = true;
    if (!enter(&why, g_offs)) refuse(why.empty() ? "it did not work" : why);
    g_stay.door = false;
}
void stayTick(double now) {  // from step(), every frame
    if (!g_stay.on) {
        if (!g_stay.all.empty() && !g_on && !g_going) stayOff();
        if (g_typesKeep && g_stay.all.empty() && !g_on && !g_going && g_made.empty()) typesFree();  // nothing stands: the interiors are let go
        return;
    }
    if (!g_made.empty() || g_going) return;  // you are in, or on the way
    const Ped me = game::me();
    if (loadingScreen() && !teleport::busy()) {
        if (!std::exchange(g_stay.screen, true)) {
            if (!g_stay.away) stayAway("landing");  // a whole part of the world comes in: not beside it
            g_stay.had = stayThere() > 0;
        }
        return;
    }
    if (!game::exists(me) || g_stay.all.empty()) return;
    if (std::exchange(g_stay.loaded, false) | (std::exchange(g_stay.screen, false) && g_stay.had && !stayThere())) {  // none is left: another game was loaded
        g_stay = Stay{}, savesBack();
        util::log("skybase: a save was loaded: it is off");
        return util::notify("A save was loaded, so the Skybase is off. Go up again from the Fun page");
    }
    const Vector3 at = game::coords(me), r = toRoom(at);
    const bool here = stayUpon(r), air = yes(ENTITY::IS_ENTITY_IN_AIR(me));
    // no save while you stand on it, or right by it: you would wake up in the empty sky
    if (const bool near_ = !g_on && nearBy(at); near_ || g_stay.near_) {
        if (!near_) g_stay.near_ = false, savesBack();
        else if (now >= g_stay.saveNext || g_stay.saveNext - now > 1.0) {
            g_stay.saveNext = now + 0.25, g_stay.near_ = true;
            if (!failsafe::nocatWorldHeld()) if (const char* no = savesHold(); !no || !*no) g_ownSave = true;
        }
    }
    if (!g_on && !air && std::fabs(r.z) > 150.f && alive(me) && !yes(PED::IS_PED_SWIMMING(me)) && !yes(ENTITY::IS_ENTITY_IN_WATER(me))) g_stay.ground = at, g_stay.groundHeading = game::heading(me), g_stay.ground_ = true;
    if (!g_stay.away && !stayRoom(0, false) && stayThere(4)) {  // short of room: the second panels go before anything else does
        for (StayPiece& s : g_stay.all) if (s.kind == 4 && s.is == 1) { if (game::exists(s.o)) { if (s.ours) gone(s.o); else g_toTake.push_back(s.o); } s.is = 0, s.ours = true, s.o = Object{}; }
        g_stay.twinNot = now + 120.0;
        return;
    }
    const char* no = stayNo();
    if (!no && stayOver()) no = "far";
    if (!no && stayPutDown()) no = "landing";
    if (!no && !g_stay.away && !stayRoom(0, false)) no = "room";
    if (g_stay.away) {
        if (no) { g_stay.clear = 0; return; }
        if (!stayRoom(stayCount(1), true) || !alive(me)) { g_stay.clear = 0; return; }
        if (!g_stay.clear) g_stay.clear = now;
        if (now - g_stay.clear > 8.0) stayBackAgain();
        return;
    }
    if (no && !here && !strcmp(no, "room") && stayFree() >= 100 && stayThere(2)) {  // short of room: the looks first
        for (StayPiece& s : g_stay.all) if (s.kind == 2 && s.is == 1 && s.ours && game::exists(s.o)) gone(s.o), s.is = 3, s.since = now;
        return;
    }
    if (no && !here) return stayAway(no);  // never from under your feet
    if (no && here && !strcmp(no, "room")) for (StayPiece& s : g_stay.all) if (s.kind == 2 && s.is == 1 && s.ours && game::exists(s.o)) gone(s.o), s.is = 3, s.since = now;
    stayLook(now), stayMake(now);
    for (size_t i = g_stay.cars.size(); i-- > 0;) if (g_stay.cars[i].v == game::vehicle()) stayLoose(g_stay.cars[i]), g_stay.cars.erase(g_stay.cars.begin() + long(i));  // you drive or fly it again
    if (game::dist(at, g_base) < 200.f) stayCars(now, false);
    stayCarsMissing();
    static bool s_shown = false;
    const Vehicle in = game::vehicle();
    const bool can = here && !g_on && !air && g_stay.ground_ && alive(me) && !teleport::busy() && !cutscene() && !blocked() && !noclip::active() && !freecam::active() && !spooner::active() && !yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) && (!in.valid() || ENTITY::GET_ENTITY_SPEED(in) < 0.5f);
    if (!can) { if (std::exchange(s_shown, false)) spotTick(now, 0, ""); return; }
    s_shown = true;
    if (!spotTick(now, 9, "Go Into the Skybase")) return;
    s_shown = false, padBack();
    if (!jobs::post("Skybase", [] { stayDoorJob(); })) refuse("the menu is busy: try again in a moment");
}
