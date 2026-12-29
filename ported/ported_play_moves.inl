// Your gun, swimming, teleports, hotels, things on the ground, a nap. #included by ported_play.cpp, which names where each comes from.

// ---- extra bullets while you hold fire (Skyline-Menu, weapons.cpp) ----
bool g_rapid = false;
int g_rapidRate = 20;
double g_lastShooting = -1, g_shotDebt = 0, g_lastFire = 0;
int g_extraShots = 0;  // for the tests
bool fireHeld() {
    if (ui::isOpen() || ui::textInputActive() || ui::capturingKey()) return false;
    util::Pad pad{};
    return ui::keyDown(VK_LBUTTON) || (util::padState(&pad) && pad.rightTrigger > 80) || yes(PAD::IS_CONTROL_PRESSED(0, util::joaat("INPUT_ATTACK")));
}
uint32_t weaponOf(const Ped& p) {
    alignas(16) uint64_t cell[2] = {};
    WEAPON::GET_CURRENT_PED_WEAPON(p, reinterpret_cast<Any>(cell), 0, TRUE);
    return uint32_t(cell[0]);
}
void rapidTick(const Ped& me, double now) {
    const bool shooting = yes(PED::IS_PED_SHOOTING(me));
    if (shooting) g_lastShooting = now;
    const double dt = std::clamp(now - g_lastFire, 0.0, 0.1);
    g_lastFire = now;
    if (!fireHeld() || now - g_lastShooting > 0.3 || inCar(me) || yes(PED::IS_PED_RELOADING(me))) { g_shotDebt = 0; return; }
    const uint32_t weapon = weaponOf(me);
    if (!weapon) return;
    g_shotDebt += dt * std::clamp(g_rapidRate, 5, 60);
    const int shots = int(g_shotDebt);
    if (!shots) return;
    g_shotDebt -= shots;
    const Vector3 hand = game::bone(me, int(util::joaat("skel_r_hand")));
    if (hand.x == 0.f && hand.y == 0.f && hand.z == 0.f) return;
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD(), dir = game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    Vector3 to;
    if (!game::rayHit(cam, plus(cam, dir, 500.f), -1, me, nullptr, &to, nullptr)) to = plus(hand, dir, 500.f);
    const float len = std::max(0.01f, game::dist(hand, to));
    const Vector3 from = v3(hand.x + (to.x - hand.x) / len * 0.5f, hand.y + (to.y - hand.y) / len * 0.5f, hand.z + (to.z - hand.z) / len * 0.5f);
    for (int i = 0; i < std::min(shots, 3); ++i, ++g_extraShots) MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, 100, TRUE, weapon, me, TRUE, -1.f, TRUE);
}

// ---- faster swimming (Skyline-Menu, movement.cpp): a push the way you swim, up and down too under water ----
float g_swim = 1.f;
void swimTick(const Ped& me) {
    if (g_swim <= 1.001f || !yes(PED::IS_PED_SWIMMING(me))) return;
    const Vector3 v = velocityOf(me);
    const bool under = yes(PED::IS_PED_SWIMMING_UNDER_WATER(me));
    const float s = under ? std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z) : std::hypot(v.x, v.y);
    if (!std::isfinite(s) || s < 0.4f || s > 40.f) return;
    const float force = std::min(40.f, (std::clamp(g_swim, 1.f, 5.f) - 1.f) * 2.5f);
    ENTITY::APPLY_FORCE_TO_ENTITY(me, 1, v3(v.x / s * force, v.y / s * force, under ? v.z / s * force : 0.f), v3(0, 0, 0), 0, FALSE, TRUE, TRUE, FALSE, TRUE);
}

// ---- a point on the map takes you there (VINCO 0.10.0, game_state.inc) ----
bool g_mapGo = false, g_mapWas = false, g_haveWay = false;
Vector3 g_way;
int g_wayTrips = 0;  // for the tests
void mapTick(double now) {
    static double s_next = 0;
    static int s_frame = -1;
    if (!g_mapGo) { g_mapWas = false; return; }
    if (!g_mapWas) {  // the point that's there already stays where it is
        g_mapWas = true;
        g_haveWay = yes(HUD::IS_WAYPOINT_ACTIVE());
        if (g_haveWay) g_way = MAP::_GET_WAYPOINT_COORDS();
        return;
    }
    if (now < s_next) return;
    s_next = now + 0.3;
    const int frame = MISC::GET_FRAME_COUNT();
    const bool running = frame != s_frame;
    s_frame = frame;
    if (!yes(HUD::IS_WAYPOINT_ACTIVE())) { g_haveWay = false; return; }
    const Vector3 w = MAP::_GET_WAYPOINT_COORDS();
    if (g_haveWay && std::fabs(w.x - g_way.x) < 2.f && std::fabs(w.y - g_way.y) < 2.f) return;
    if (nocat::ported_pins::ourStop(w)) { g_way = w; g_haveWay = true; return; }  // the tour or a route set it, not you
    if (!running || ui::isOpen() || teleport::busy() || yes(CAM::IS_SCREEN_FADED_OUT()) || weatherfix::missionNow() == 1) return;  // the map is still up, or it's no time for it
    g_way = w;
    g_haveWay = true;
    teleport::Request r;
    r.to = w;
    r.label = "the waypoint";
    if (teleport::go(r)) ++g_wayTrips;
}

// ---- one spot to go back to, car and all (Quick Teleport) ----
struct Spot { float x = 0, y = 0, z = 0, h = 0; };
Spot g_spot;
bool g_spotSet = false, g_spotLoaded = false, g_spotFix = true, g_spotBusy = false;
std::wstring spotFile() { return util::dataDir() + L"quick_spot.ini"; }
void spotLoad() {
    if (g_spotLoaded) return;
    g_spotLoaded = true;
    util::Ini ini;
    if (!ini.load(spotFile()) || !ini.geti("set", 0)) return;
    g_spot = {ini.getf("x", 0), ini.getf("y", 0), ini.getf("z", 0), ini.getf("heading", 0)};
    g_spotSet = std::isfinite(g_spot.x + g_spot.y + g_spot.z + g_spot.h);
}
void spotSave() {
    const Entity e = game::mover();
    if (!game::exists(e)) return;
    const Vector3 p = game::coords(e);
    g_spot = {p.x, p.y, p.z, game::heading(e)};
    g_spotSet = g_spotLoaded = true;
    util::Ini ini;
    ini.seti("set", 1);
    ini.setf("x", p.x);
    ini.setf("y", p.y);
    ini.setf("z", p.z);
    ini.setf("heading", g_spot.h);
    ini.saveSoon(spotFile(), "# Quick Spot: the place Go to Quick Spot takes you to\n");
    util::notify("Quick spot saved here");
}
void still(const Entity& e) {
    ENTITY::SET_ENTITY_VELOCITY(e, v3(0, 0, 0));
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(e, v3(0, 0, 0));
}
void spotGo() {
    spotLoad();
    if (!g_spotSet) return util::notify("Save a quick spot first");
    if (g_spotBusy || teleport::busy()) return;
    const Entity e = game::mover();
    if (!game::exists(e)) return;
    const Vector3 to = v3(g_spot.x, g_spot.y, g_spot.z);
    if (game::dist(game::coords(e), to) > 150.f) {  // far: the ground there has to load first
        teleport::Request r;
        r.to = to;
        r.mode = teleport::Mode::Exact;
        r.label = "your quick spot";
        r.heading = true;
        r.headingRad = g_spot.h;
        if (teleport::go(r) && g_spotFix && game::driverSeat()) VEHICLE::SET_VEHICLE_FIXED(game::vehicle());
        return;
    }
    g_spotBusy = true;
    if (!jobs::post("Quick Spot", [to] {
            const Entity e = game::mover();
            if (game::exists(e)) {
                bookmarks::rememberSpot();
                STREAMING::REQUEST_COLLISION_AT_COORD(to);
                for (int i = 0; i < 3; ++i) {  // the move, then a few frames held still while it settles; a hair above, so it lands on the road and not in it
                    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, v3(to.x, to.y, to.z + (e == game::me() ? 0.05f : 0.3f)), FALSE, FALSE, FALSE, 0.f);
                    ENTITY::SET_ENTITY_HEADING(e, g_spot.h);
                    still(e);
                    WAIT(0);
                }
                still(e);
                if (g_spotFix && !(e == game::me())) VEHICLE::SET_VEHICLE_FIXED(e);
            }
            g_spotBusy = false;
        })) g_spotBusy = false;
}
// ---- hotels: the door to the room and back (Sprint Indoors & Hotel Fast Travel, hotel_table.inl, hotels.inl, tick.inl, prompt.inl) ----
// Its landing on a car park, its car park lifts and its sky garage stops are left out.
struct Hotel {
    const char* name;
    std::vector<Spot> in, out;  // inside each way in, facing in; outside the room's door with your back to it, then the home's other ways out
    uint32_t stairs = 0;        // bit N: way out N is a stair door, asked at most every 30 s
    Spot down;                  // where going down lands
    bool hasRoom = false;
    Spot room;                  // where going up lands, if not outside the door
    std::vector<Spot> floors;   // going up asks which
    std::vector<const char*> floorNames;
    const char* upLabel = nullptr;  // a second place from the room's door
    Spot up;
    uint32_t away = 0;              // bit N: way out N isn't the room's (a gym): up is the lobby, the other the room
};
const std::vector<Hotel>& hotels() {
    static const std::vector<Hotel> k = [] {
        std::vector<Hotel> v(3);
        Hotel& a = v[0];
        a.name = "Bayside Apartments";
        a.in = {{-467.80f, 1232.26f, 3.85f, 1.5f}, {-481.69f, 1223.68f, 3.84f, 5.4f}, {-479.83f, 1234.00f, 3.84f, 3.9f}};
        a.out = {{-476.02f, 1231.23f, 8.05f, 2.3f}};
        a.down = {-465.72f, 1231.95f, 3.48f, 4.680f};
        Hotel& b = v[1];
        b.name = "The Y Hotel";
        b.in = {{1960.37f, 1573.00f, 4.54f, 6.1f}, {1893.18f, 1600.34f, 5.48f, 4.5f}, {1995.89f, 1580.97f, 4.54f, 1.6f}};
        b.out = {{1999.44f, 1585.73f, 25.72f, 3.2f}, {1902.62f, 1593.14f, 10.71f, 5.635f}, {1903.51f, 1582.33f, 10.71f, 1.864f}};
        b.down = {1960.37f, 1568.60f, 4.54f, 3.329f};
        b.hasRoom = true;
        b.room = {2000.33f, 1587.72f, 25.72f, 5.853f};
        b.upLabel = "Go to the gym";
        b.up = {1905.50f, 1582.65f, 10.71f, 4.521f};
        b.away = 0x6;
        Hotel& c = v[2];
        c.name = "Pegassi Residences";
        c.in = {{-27.55f, -939.14f, 9.67f, 5.1f}, {-26.77f, -941.51f, 9.67f, 5.288f}, {-22.24f, -956.90f, 9.67f, 5.151f}, {-30.29f, -930.51f, 9.67f, 5.057f},
                {-30.49f, -930.50f, 3.72f, 5.105f}, {-27.67f, -939.13f, 3.72f, 4.923f}, {-26.94f, -941.38f, 3.72f, 4.902f}, {-22.06f, -956.96f, 3.72f, 4.824f},
                {-16.85f, -936.19f, 35.28f, 4.864f}};
        c.out = {{-16.21f, -948.58f, 189.16f, 1.707f}, {-13.15f, -953.75f, 184.36f, 3.074f}, {-13.13f, -953.75f, 189.36f, 2.920f}, {-13.01f, -953.71f, 194.36f, 2.919f},
                 {-16.22f, -948.67f, 184.36f, 1.383f}, {-16.21f, -948.62f, 194.36f, 1.407f}, {-5.06f, -952.30f, 184.36f, 1.578f}, {-4.96f, -952.31f, 189.36f, 1.863f}};
        c.stairs = 0xE;
        c.down = {-32.55f, -941.93f, 9.61f, 2.050f};
        c.floors = {{-14.25f, -948.64f, 184.36f, 5.998f}, {-14.56f, -948.86f, 189.16f, 5.981f}, {-14.44f, -949.01f, 194.36f, 0.027f}};
        c.floorNames = {"Penthouse, lower floor", "Penthouse, middle floor", "Penthouse, upper floor"};
        return v;
    }();
    return k;
}
bool g_hotels = false;
constexpr float kSpotRadius = 2.f, kPi = 3.14159265f;
struct HotelState { bool in = false, out = false; double offered[2] = {-99, -99}, quiet = 0; };
struct Offer { int hotel = -1; bool toRoom = false, picking = false, away = false; double shown = 0, until = 0; };
HotelState g_hs[3];
Offer g_offer;
bool g_hotelsPrimed = false;
bool atSpot(const Vector3& p, const Spot& s, float r) {
    const float dx = p.x - s.x, dy = p.y - s.y, dz = p.z - s.z;
    return dx * dx + dy * dy <= r * r && dz > -2.5f && dz < 2.5f;
}
bool atAny(const Vector3& p, const std::vector<Spot>& v, float r) { return std::any_of(v.begin(), v.end(), [&](const Spot& s) { return atSpot(p, s, r); }); }
int facingSpot(const Vector3& p, float h, const std::vector<Spot>& v) {  // standing on it, turned within 70 degrees of the way it was saved
    for (size_t i = 0; i < v.size(); ++i) {
        float d = std::fmod(std::fabs(h - v[i].h), 2 * kPi);
        if (d > kPi) d = 2 * kPi - d;
        if (atSpot(p, v[i], kSpotRadius) && d <= 1.22f) return int(i);
    }
    return -1;
}
void hotelTravel(int hotel, const Spot& to, bool turn, bool toRoom, const char* where) {
    teleport::Request r;
    r.to = v3(to.x, to.y, to.z);
    r.mode = teleport::Mode::Exact;
    r.label = where;
    r.heading = true;
    r.headingRad = turn ? std::fmod(to.h + kPi, 2 * kPi) : to.h;  // a spot saved facing the door: you come out of it
    r.quiet = true;
    if (!teleport::go(r)) return;
    g_hs[hotel].out = toRoom;  // you stand on the far spot now: that mustn't ask again
    g_hs[hotel].in = !toRoom;
    g_offer = Offer{};
}
void hotelLine(const std::string& s, float y, float size, float alpha, uint32_t rgb = 0xFFFFFF00) {
    const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
    ui::text(s, 0.985f + 0.0009f, y + 0.0016f, size, a * 6 / 10, 2);
    ui::text(s, 0.985f, y, size, rgb | a, 2);
}
void hotelDraw(const Hotel& h, bool pad, double now) {
    if (ui::hidden()) return;
    const float a = std::min(1.f, float(now - g_offer.shown) / 0.3f) * std::min(1.f, float(g_offer.until - now) / 0.5f);
    float y = 0.60f;
    hotelLine(h.name, y, 0.024f, a);
    const auto row = [&](const char* padKey, const char* key, const char* what) { y += 0.034f; hotelLine(std::string(what) + "   [" + (pad ? padKey : key) + "]", y, 0.019f, a * 0.92f); };
    if (g_offer.picking) {
        const char* const kPad[] = {"D-pad Down", "D-pad Right", "D-pad Up"};
        const char* const kKey[] = {"Down", "Right", "Up"};
        for (size_t i = 0; i < h.floors.size() && i < 3; ++i) row(kPad[i], kKey[i], h.floorNames[i]);
        return;
    }
    if (g_offer.toRoom || g_offer.away) row("D-pad Right", "Right", "Go to the room");
    else row("D-pad Right", "Right", "Go to the lobby");
    if (g_offer.away) row("D-pad Up", "Up", "Go to the lobby");
    else if (!g_offer.toRoom && h.upLabel) row("D-pad Up", "Up", h.upLabel);
}
void hotelTick(const Ped& me, double now) {
    static uint32_t s_was = 0;
    if (!g_hotels) { g_hotelsPrimed = false; g_offer = Offer{}; return; }
    const std::vector<Hotel>& all = hotels();
    const Vector3 p = game::coords(me);
    const float head = game::heading(me);
    const bool can = !ui::isOpen() && !teleport::busy() && !inCar(me) && !noclip::active() && !freecam::active() && !yes(ENTITY::IS_ENTITY_DEAD(me));
    util::Pad pad{};
    const bool hasPad = util::padState(&pad);
    uint32_t keys = can && hasPad ? pad.buttons & 0xFFFFu : 0;
    if (can && !ui::textInputActive()) keys |= (ui::keyDown(VK_RIGHT) ? 8u : 0u) | (ui::keyDown(VK_UP) ? 1u : 0u) | (ui::keyDown(VK_DOWN) ? 2u : 0u);
    const uint32_t down = keys & ~s_was;
    s_was = keys;
    if (down & 0x8000) {  // Y: the game's own lift. Its floors are picked on the d-pad, so the prompt stays away for a while
        for (size_t i = 0; i < all.size(); ++i)
            if (atAny(p, all[i].in, kSpotRadius + 1.5f) || atAny(p, all[i].out, kSpotRadius + 1.5f)) { g_hs[i].quiet = now + 20; g_offer = Offer{}; }
    }
    for (size_t i = 0; i < all.size(); ++i) {
        const Hotel& h = all[i];
        HotelState& s = g_hs[i];
        if (s.quiet && now >= s.quiet) { s.quiet = 0; s.in = s.out = false; }
        if (std::fabs(p.x - h.down.x) > 200.f || std::fabs(p.y - h.down.y) > 200.f) { s.in = s.out = false; continue; }
        const int in = facingSpot(p, head, h.in), out = facingSpot(p, head, h.out);
        const bool fresh = g_hotelsPrimed && ((in >= 0 && !s.in) || (out >= 0 && !s.out));
        if (fresh && can && !s.quiet) {
            double& last = s.offered[in >= 0 ? 0 : 1];
            if (!(in < 0 && (h.stairs >> out & 1u)) || now - last >= 30) {
                last = now;
                g_offer = Offer{int(i), in >= 0, false, in < 0 && (h.away >> out & 1u) != 0, now, now + 0.5};
            }
        }
        s.in = in >= 0;
        s.out = out >= 0;
    }
    g_hotelsPrimed = true;
    if (g_offer.hotel < 0) return;
    const int id = g_offer.hotel;
    const Hotel& h = all[size_t(id)];
    const std::vector<Spot>& side = g_offer.toRoom ? h.in : h.out;
    if (g_offer.picking ? atAny(p, side, kSpotRadius + 1.5f) : facingSpot(p, head, side) >= 0) g_offer.until = now + 0.5;
    if (now >= g_offer.until || !can) { g_offer = Offer{}; return; }
    pads::keepFromGame();  // the d-pad is the phone's otherwise
    for (int k : {VK_RIGHT, VK_UP, VK_DOWN}) pads::blockKey(k);
    hotelDraw(h, hasPad && ui::padHints(), now);
    if (!(down & 0x200B)) return;
    if ((down & 0xB) && weatherfix::missionNow() == 1) { util::notify("Not during a mission"); g_offer = Offer{}; return; }
    if (g_offer.picking) {
        if (now - g_offer.shown < 0.25) return;  // the press that opened it
        const int pick = down & 2 ? 0 : down & 8 ? 1 : down & 1 ? 2 : -1;
        if (down & 0x2000) g_offer = Offer{};
        else if (pick >= 0 && pick < int(h.floors.size())) hotelTravel(id, h.floors[size_t(pick)], false, true, h.name);
        return;
    }
    if (down & 8) {
        if (!g_offer.toRoom && !g_offer.away) return hotelTravel(id, h.down, false, false, h.name);
        if (!h.floors.empty()) { g_offer.picking = true; g_offer.shown = now; g_offer.until = now + 0.5; return; }
        return hotelTravel(id, h.hasRoom ? h.room : h.out[0], !h.hasRoom, true, h.name);
    }
    if ((down & 1) && g_offer.away) return hotelTravel(id, h.down, false, false, h.name);
    if ((down & 1) && !g_offer.toRoom && h.upLabel) return hotelTravel(id, h.up, false, true, h.name);
}

// ---- cash, gold and gems on the ground (SunBurn, drop.cpp): ordinary things of the game's, to pick up as any other ----
struct Item { const char* name; const char* model; };
const Item kCashItems[] = {{"Roll of Cash", "prop_am_com_cash_roll_pocket_01a"}, {"Pile of Cash", "prop_am_com_cash_pile_pocket_01a"}, {"Money Clip", "prop_am_com_cash_clip_pocket_01b"},
                           {"Cash Envelope", "prop_am_com_cash_envelope_pocket_01a"}, {"Bag of Gems", "prop_am_com_gems_bagged_01a"}};
const Item kGoldItems[] = {{"Gold Bar", "prop_am_excon_gold_bar_01a"}, {"Gold Bracelet", "prop_am_excon_gold_bracelet_01a"}, {"Gold Chalice", "prop_am_excon_gold_chalice_01a"},
                           {"Gold Llama", "prop_am_excon_gold_llamafigurine_01a"}, {"Gold Mask", "prop_am_excon_gold_funeralmask_01a"}, {"Gold Necklace", "prop_am_excon_gold_necklace_01a"},
                           {"Gold Pendant", "prop_am_excon_gold_pendant_01a"}, {"Gem", "prop_am_excon_gem_01a"}, {"Gold Coins", "prop_am_ld_dis_goldcoin_01a"}, {"Gold Sun Disc", "prop_am_excon_gold_sundisc_01a"},
                           {"Gold Vessel", "prop_am_excon_gold_vessel_01a"}, {"Gold Cup", "prop_am_excon_gold_cup_01a"}, {"Gold Fish", "prop_am_excon_gold_fish_01a"}, {"Gold Snuff Box", "prop_am_excon_gold_snuffbox_01a"},
                           {"Gold Spoon", "prop_am_excon_gold_spoon_01a"}};
int g_cashItem = 0, g_goldItem = 0;
std::vector<Object> g_drops;
bool dropNow(const Item& it) {  // worker fiber
    const uint64_t key = util::modelKey(it.model);
    if (!game::modelValid(key) || !game::loadModel(key, 4000)) { util::notify("%s couldn't be loaded", it.name); return false; }
    const Ped me = game::me();
    Object o;
    bool ok = false;
    if (game::exists(me)) {
        Vector3 pos = game::offset(me, 0.f, 2.2f, 0.f);
        float gz = 0.f;
        pos.z = game::groundZ(pos, &gz) ? gz + 0.5f : pos.z + 0.5f;
        ok = game::createObject(key, pos, &o) && game::exists(o);
        if (ok) {
            if (g_drops.size() >= 256) g_drops.erase(g_drops.begin());
            g_drops.push_back(o);
            PHYSICS::ACTIVATE_PHYSICS(o);  // else it hangs there until something bumps into it
            OBJECT::_SET_OBJECT_KICKABLE(o, TRUE);
        }
    }
    game::releaseModel(key);
    if (!ok) util::notify("%s couldn't be put down here", it.name);
    return ok;
}
void drop(const Item& it) { jobs::post("Dropping", [&it] { dropNow(it); }); }
int dropsGone() {
    int n = 0;
    for (Object& o : g_drops) if (game::exists(o)) { game::deleteEntity(o); ++n; }
    g_drops.clear();
    return n;
}

// ---- sleep until another time (x3QoL, features.cpp): the clock goes forward inside a fade, nothing else changes ----
constexpr uint64_t kFadeOut = 0xF9D89F596FC8A650ull, kFadeIn = 0x4CEEDCC24AA10604ull;
constexpr uint32_t kFadeId = 0x78335130u, kFadeDefault = 0xE4DF46D5u;
constexpr int kFadeMs = 600;
constexpr int kNapHours[] = {7, 12, 19, 23};
enum class Nap { None, Out, Black, In };
Nap g_nap = Nap::None;
double g_napAt = 0;
int g_napTo = 0;
void fadeBack() { vh::invoke<void>(kFadeIn, kFadeId, kFadeMs, 0); }
void napStart() {
    const Ped me = game::me();
    if (g_nap != Nap::None || !game::exists(me)) return;
    if (weatherfix::missionNow() == 1) return util::notify("Not during a mission");
    if (inCar(me) || yes(PED::IS_PED_SWIMMING(me)) || yes(ENTITY::IS_ENTITY_IN_AIR(me)) || PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0)
        return util::notify("Stand still somewhere safe first");
    if (!game::nativeOk(kFadeOut) || !game::nativeOk(kFadeIn)) return util::notify("This game version has no fade to sleep behind");
    vh::invoke<void>(kFadeOut, kFadeId, kFadeMs, 0, 0, 0, uint64_t(0), kFadeDefault, 0);
    g_nap = Nap::Out;
    g_napAt = util::now();
}
void napTick(const Ped& me, double now) {
    if (g_nap == Nap::Out && (yes(CAM::IS_SCREEN_FADED_OUT()) || now - g_napAt > 2.5)) {
        CLOCK::ADVANCE_CLOCK_TIME_TO(kNapHours[g_napTo & 3], 0, 0);
        PED::_RESTORE_PED_STAMINA(me, 1.f);  // the game's own time skip does this too
        g_nap = Nap::Black;
        g_napAt = now;
    } else if (g_nap == Nap::Black && now - g_napAt > 0.4) {
        g_nap = Nap::In;
        g_napAt = now;
    } else if (g_nap == Nap::In) {
        fadeBack();  // only counts from the thread that asked for the fade: said again until the picture is back
        if ((now - g_napAt > 0.8 && yes(CAM::IS_SCREEN_FADED_IN())) || now - g_napAt > 20) g_nap = Nap::None;
    }
}
