// Eject Nearby Drivers, Restrain Nearest, People's Walk Speed, Police Delay, Extinguish Fires, Freeze Map Fog, Clear Waypoint, No Speed Limit.
// Included by ported_fight.cpp.

// ---- the people near you ----
enum class Who { Street, Mission, Spared };  // anyone; a story mission's or a scene's own; you, your guards, the leads, children, animals, the dead
Who whoIs(const Ped& p) {
    if (!game::exists(p) || p == game::me() || p == game::basePed() || p == otherLead() || guarded(p)) return Who::Spared;
    if (!engine::ped::isHuman(toHandle(p)) || engine::ped::isKilled(toHandle(p))) return Who::Spared;
    const Vehicle mine = game::vehicle();
    if (mine.valid() && inCar(p) && Entity(PED::GET_VEHICLE_PED_IS_USING(p, FALSE)) == mine) return Who::Spared;
    const uint64_t model = game::modelOf(p);
    const char body = wearlook::bodyOf(model);
    if (body == 'k' || body == 'i' || game::leadOfModel(model) >= 0) return Who::Spared;
    return game::streetEntity(p) ? Who::Street : Who::Mission;
}
int ejectDrivers(float reach) {
    static Entity s_cars[512];
    const Vector3 at = game::coords(game::me());
    const int n = std::min(nocatAll(1, s_cars, int(std::size(s_cars))), int(std::size(s_cars)));
    int out = 0;
    for (int i = 0; i < n; ++i) {
        const Vehicle v = s_cars[i];
        if (!game::exists(v) || v == game::vehicle() || game::dist(game::coords(v), at) > reach) continue;
        const Ped driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
        if (whoIs(driver) != Who::Street) continue;
        TASK::TASK_LEAVE_VEHICLE(driver, v, 0, Entity{}, 0, 0);
        ++out;
    }
    return out;
}
int g_reach = 30;  // metres
void ejectNow() {
    if (!game::nativeOk(0x5B6F41FD2C24319Eull)) return util::notify("Eject Nearby Drivers doesn't work in this game version");
    util::notify("Drivers getting out: %d", ejectDrivers(float(g_reach)));
}

std::vector<Ped> g_restrained;
void release(const Ped& p) {
    if (!game::exists(p)) return;
    PED::SET_ENABLE_HANDCUFFS(p, FALSE, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
}
void releaseAll() {
    for (const Ped& p : g_restrained) release(p);
    g_restrained.clear();
}
Ped restrainNearest(double now) {
    for (const Near& n : around(now)) {
        if (n.d > 14.f) break;
        if (std::find(g_restrained.begin(), g_restrained.end(), n.p) != g_restrained.end() || whoIs(n.p) != Who::Street || inCar(n.p)) continue;
        if (!wearlook::bodyOf(game::modelOf(n.p))) continue;  // a body the data doesn't know could be a child's
        TASK::TASK_HANDS_UP(n.p, 60000, game::me(), -1, 0);
        PED::SET_ENABLE_HANDCUFFS(n.p, TRUE, TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(n.p, TRUE);
        g_restrained.push_back(n.p);
        return n.p;
    }
    return Ped{};
}
void restrainNow() {
    if (!game::nativeOk(0x2A9ABD0520E5074Aull)) return util::notify("Restrain Nearest doesn't work in this game version");
    if (!restrainNearest(util::now()).valid()) return util::notify("Nobody to restrain within 14 m");
    util::notify("Restrained. Free Restrained lets them go");
}
void freeNow() {
    const int n = int(g_restrained.size());
    releaseAll();
    if (n) util::notify("%d freed", n); else util::notify("Nobody is restrained");
}

std::vector<Ped> g_paced;
float g_pace = 1.f;  // 1: everyone's own
double g_nextPace = 0;
void ownPace(const Ped& p) { if (game::exists(p)) vh::invoke<void>(0xA61F8F084BE6748Aull, p); }  // CLEAR_PED_MOVE_RATE_OVERRIDE
void paceBack() {
    for (const Ped& p : g_paced) ownPace(p);
    g_paced.clear();
    g_nextPace = 0;
}
bool paceSet() { return std::fabs(g_pace - 1.f) > 0.001f; }
bool havePace() { return game::nativeOk(0x5AF5C62EF7A407F0ull) && game::nativeOk(0xA61F8F084BE6748Aull); }
void paceTick(double now, const Ped& me) {
    if (!paceSet()) {
        if (!g_paced.empty()) paceBack();
        return;
    }
    if ((now < g_nextPace && g_nextPace - now < 2.0) || !havePace()) return;
    g_nextPace = now + 1.0;
    const Vector3 at = game::coords(me);
    for (size_t i = g_paced.size(); i-- > 0;) {
        const Ped p = g_paced[i];
        if (game::exists(p) && game::dist(game::coords(p), at) <= 80.f && !guarded(p) && !(p == me)) continue;
        ownPace(p);
        g_paced.erase(g_paced.begin() + std::ptrdiff_t(i));
    }
    for (const Near& n : around(now)) {
        if (n.d > 60.f || g_paced.size() >= 128) break;
        if (std::find(g_paced.begin(), g_paced.end(), n.p) == g_paced.end() && whoIs(n.p) == Who::Street) g_paced.push_back(n.p);
    }
    for (const Ped& p : g_paced) PED::SET_PED_MOVE_RATE_OVERRIDE(p, g_pace);
}

// ---- Police Delay: the game's crime report settings, in milliseconds ----
// The shortest and the longest time a witness takes to report a crime, and the age at which a crime isn't reported any more, which has to stay above
// them. Written only while the two instructions that read them are this build's.
const std::vector<std::string> kDelayNames{"Normal", "10 s", "30 s", "1 min", "2 min", "5 min"};
constexpr int kDelays[] = {0, 10000, 30000, 60000, 120000, 300000};
constexpr uint32_t kTooOld = 0x7F03280, kShortest = 0x7F0328C, kLongest = 0x7F03290;  // three int32 in the game's image
constexpr Code kReaders[] = {{0x5BDC37B, {0xC5, 0xFA, 0x7E, 0x05, 0x09, 0x6F, 0x32, 0x02}}, {0x193FF9B, {0x3B, 0x05, 0xDF, 0x32, 0x5C, 0x06, 0x0F, 0x86}}};
struct Times { int32_t tooOld = 0, shortest = 0, longest = 0; };
bool same(const Times& a, const Times& b) { return a.tooOld == b.tooOld && a.shortest == b.shortest && a.longest == b.longest; }
int g_delay = 0;
double g_nextDelay = 0;
bool g_delayHeld = false;  // our times are in the settings...
Times g_ownTimes, g_ourTimes;  // ...these were the game's own, and these are ours
bool poke(uint32_t at, int32_t v) {
    NC_TRY { *reinterpret_cast<volatile int32_t*>(base() + at) = v; return true; } NC_EXCEPT(0) { return false; }
    return false;
}
bool delayReady() {
    static const bool ok = codeIs(kReaders, "Police Delay");
    return ok;
}
bool readTimes(Times* t) { return base() && peek(base() + kTooOld, &t->tooOld, 4) && peek(base() + kShortest, &t->shortest, 4) && peek(base() + kLongest, &t->longest, 4); }
// In an order that never has the shortest above the longest, or a crime too old before anybody could report it.
void writeTimes(const Times& t, bool longer) {
    const bool ok = longer ? poke(kTooOld, t.tooOld) && poke(kLongest, t.longest) && poke(kShortest, t.shortest) : poke(kShortest, t.shortest) && poke(kLongest, t.longest) && poke(kTooOld, t.tooOld);
    util::log("police delay: a witness reports after %d to %d ms, not at all after %d ms%s", t.shortest, t.longest, t.tooOld, ok ? "" : " (not written)");
}
void delayBack() {
    Times now;
    if (g_delayHeld && readTimes(&now) && same(now, g_ourTimes)) writeTimes(g_ownTimes, g_ownTimes.longest > now.longest);
    g_delayHeld = false;
}
void holdDelay() {
    const int ms = kDelays[std::clamp(g_delay, 0, 5)];
    if (!ms) return delayBack();
    Times now;
    if (!delayReady() || !readTimes(&now)) return;
    const Times own = g_delayHeld && same(now, g_ourTimes) ? g_ownTimes : now;  // others than ours: the game (re)read its settings
    if (own.tooOld <= 0 || own.shortest < 0 || own.longest < own.shortest || own.longest > 3600000) return;  // not read yet
    Times want;  // up to a fifth more, 10 s at most, and 5 s left before the crime is too old
    want.shortest = ms;
    want.longest = ms + std::min(ms / 5, 10000);
    want.tooOld = std::max(own.tooOld, want.longest + 5000);
    if (!same(now, want)) writeTimes(want, want.longest > now.longest);
    g_ownTimes = own;
    g_ourTimes = want;
    g_delayHeld = true;
}
void delayTick(double now) {
    if (!g_delay && !g_delayHeld) return;
    if (now < g_nextDelay && g_nextDelay - now < 1.0) return;
    g_nextDelay = now + 0.5;
    holdDelay();
}

// ---- Extinguish Nearby Fires ----
constexpr float kFireReach = 50.f;
int putOutFires() {  // -1: the game doesn't have what it needs
    for (const uint64_t n : {0x31DA83C1E4283C8Eull, 0x3BF3E1677C6F8AE2ull, 0x42BDE8F724C70DB8ull}) if (!game::nativeOk(n)) return -1;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    int burning = 0;
    const auto putOut = [&](const Entity& e) {
        if (!game::exists(e) || game::dist(game::coords(e), at) > kFireReach || !yes(FIRE::IS_ENTITY_ON_FIRE(e))) return;
        FIRE::STOP_ENTITY_FIRE(e, TRUE, TRUE);
        ++burning;
    };
    static Entity s_all[1024];
    for (int kind = 0; kind < 2; ++kind) {
        const int n = std::min(nocatAll(kind, s_all, int(std::size(s_all))), int(std::size(s_all)));
        for (int i = 0; i < n; ++i) putOut(s_all[i]);
    }
    putOut(me);
    putOut(game::vehicle());
    FIRE::STOP_FIRE_IN_RANGE(at, kFireReach);
    return burning;
}

// ---- Freeze Map Fog ----
// No native reads it, so it goes back to what the game starts with, and is set again every 2 s in case a script sets it.
constexpr Hash kFogMap = 0x36548962u;
bool g_holdFog = false, g_fogHeld = false;
double g_nextFog = 0;
void fogBack() {
    if (g_fogHeld) MAP::_SET_MINIMAP_FOW_SHOULD_UPDATE(TRUE, kFogMap);
    g_fogHeld = false;
}
void fogTick(double now) {
    if (!g_holdFog) return fogBack();
    if ((now < g_nextFog && g_nextFog - now < 3.0) || !game::nativeOk(0x0815AC2C9CD55EF4ull)) return;
    g_nextFog = now + 2.0;
    MAP::_SET_MINIMAP_FOW_SHOULD_UPDATE(FALSE, kFogMap);
    g_fogHeld = true;
}

// ---- No Speed Limit ----
// It begins where the vehicle's own speed ends and adds a little each second from there (speedpush decides), as far as the rows say. Only speed along
// the way it faces is added, so a slide stays the driver's. Letting go, braking, steering hard or sliding ends the push. The game's physics hold a
// vehicle at 150 m/s, a plane at 250. From 100 m/s on SET_ENTITY_MAX_SPEED moves that away, and -1 gives the model's own back.
constexpr float kExtra[] = {0.25f, 0.5f, 0.75f, 1.f, 1.5f, 2.f, 3.f, 0.f};  // 0: no limit
const std::vector<std::string> kExtraNames{"+25%", "+50%", "+75%", "+100%", "+150%", "+200%", "+300%", "No Limit"};
constexpr float kStop = 1000.f;     // m/s: no further, whatever is picked
constexpr float kLiftFrom = 100.f;  // m/s: the game's own limit goes from here on
constexpr float kPressed = 0.12f;   // a plane's brake
constexpr uint64_t kIsPlane = 0x535078529427C5E3ull, kIsHeli = 0x6241EB3F464A92E9ull, kIsTrain = 0x3E120E8B03F73707ull, kIsBicycle = 0xD7CA5AE9D45F5198ull, kMaxSpeed = 0x92685101D5F8B3BFull,
                   kOwnTop = 0x6EAD60F401AD0CBBull;
enum class Kind { Road, Boat, Plane, Heli, Bicycle, Train };
struct Drive {  // the vehicle you drive
    Vehicle v;
    Kind kind = Kind::Road;
    speedpush::Push push;
    float own = 0.f;    // its own top speed by the game's number, m/s; 0: it has none
    float steer = 0.f;  // 0 straight ... 1 all the way, smoothed
    int ownMs = -1, liftMs = -1;
};
bool g_noLimit = false;
int g_extra = 1, g_extraAir = 7, g_driveMs = -1;
float g_gain = 3.f;  // m/s each second
Drive g_drive;
Vehicle g_lifted;  // the vehicle whose limit is out of the way
bool haveSpeed() {
    static const bool ok = [] {
        for (const uint64_t n : {kIsPlane, kIsHeli, kIsTrain, kIsBicycle, kMaxSpeed, kOwnTop}) if (!game::nativeOk(n)) return false;
        return true;
    }();
    return ok;
}
Kind kindOf(const Vehicle& v) {
    const uint64_t key = game::modelOf(v);
    const auto is = [key](uint64_t native) { return (vh::invoke<uint64_t>(native, key) & 0xFF) != 0; };
    return is(kIsPlane) ? Kind::Plane : is(kIsHeli) ? Kind::Heli : is(kIsTrain) ? Kind::Train : is(kIsBicycle) ? Kind::Bicycle : game::modelIsBoat(key) ? Kind::Boat : Kind::Road;
}
float ownTop(const Vehicle& v, Kind kind) {
    if (kind != Kind::Road) return 0.f;  // boats and planes all have 100 there, helicopters and bicycles nothing useful
    const float top = vh::invoke<float>(kOwnTop, v);
    return std::isfinite(top) && top >= 15.f && top <= 300.f ? top : 0.f;
}
void limitBack() {
    if (!g_lifted.valid()) return;
    if (game::exists(g_lifted)) vh::invoke<void>(kMaxSpeed, g_lifted, -1.f);
    g_lifted = Vehicle();
}
bool due(int* last, int ms, int every) {
    if (*last >= 0 && ms >= *last && ms - *last < every) return false;
    *last = ms;
    return true;
}
void speedTick() {
    if (!g_noLimit && !g_lifted.valid() && !g_drive.v.valid()) return;
    const Vehicle v = g_noLimit && haveSpeed() ? game::vehicle() : Vehicle();
    if (g_lifted.valid() && !(g_lifted == v)) limitBack();  // switched off, or you left it
    if (!v.valid()) {
        if (g_drive.v.valid()) g_drive = Drive();
        g_driveMs = -1;
        return;
    }
    const int ms = MISC::GET_GAME_TIMER();
    const int step = g_driveMs < 0 ? 0 : ms - g_driveMs;
    g_driveMs = ms;
    if (step == 0) return;  // paused (the timer stands): it goes on afterwards
    Drive& d = g_drive;
    if (!(d.v == v)) {
        d = Drive();
        d.v = v;
        d.kind = kindOf(v);
    }
    if (due(&d.ownMs, ms, 1000)) d.own = ownTop(v, d.kind);
    const bool plane = d.kind == Kind::Plane, heli = d.kind == Kind::Heli, boat = d.kind == Kind::Boat;
    // A step over 0.25 s is a load: it begins again after it.
    const bool may = step > 0 && step <= 250 && d.kind != Kind::Train && !noclip::active() && !teleport::busy() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == game::me();
    const float dt = std::min(0.1f, float(std::max(0, step)) / 1000.f);

    util::Pad pad{};
    const bool padOk = util::padFollow(&pad), typing = ui::textInputActive();
    // A helicopter goes where it leans: the left stick, or Numpad 8 when that isn't moving through the menu.
    const bool gas = heli ? (padOk && pad.ly > 22000) || (!typing && !ui::isOpen() && ui::keyDown(VK_NUMPAD8)) : (padOk && pad.rightTrigger > 225) || (!typing && ui::keyDown('W'));
    bool brake = !heli && ((padOk && pad.leftTrigger > 64) || (!typing && ui::keyDown('S')));
    if (plane) {
        static const Hash s_down = util::joaat("INPUT_VEH_PLANE_THROTTLE_DOWN");
        brake = brake || (padOk && pad.leftTrigger / 255.f > kPressed) || PAD::GET_CONTROL_UNBOUND_NORMAL(0, s_down) > kPressed;
    }
    const bool keys = !typing && (ui::keyDown('A') || ui::keyDown('D'));
    const float turn = keys ? 1.f : padOk ? std::min(1.f, std::fabs(float(pad.lx)) / 32767.f) : 0.f;
    d.steer += (turn - d.steer) * std::min(1.f, dt / 0.12f);  // a tap on A or D is a small correction

    const Vector3 vel = velocityOf(v), fwd = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    const float all = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z), ahead = vel.x * fwd.x + vel.y * fwd.y + vel.z * fwd.z;
    // Not in a slide or a spin (14 degrees off, a plane pulling hard 26), nor a helicopter that mostly climbs or falls.
    const bool straight = heli ? std::hypot(vel.x, vel.y) > 0.7f * all : ahead > (plane ? 0.9f : 0.97f) * all;
    speedpush::In in;
    in.now = double(ms) / 1000.0;
    in.dt = dt;
    in.speed = heli ? all : ahead;
    in.gas = may && gas && !brake && straight;
    in.air = plane || heli;
    in.grip = in.air || boat || !yes(ENTITY::IS_ENTITY_IN_AIR(v));  // a boat skips over the waves
    in.steer = in.air ? 0.f : d.steer;                               // aircraft turn by banking: their speed stays
    in.fair = heli ? std::fabs(vel.z) < 0.2f * all                   // a boat runs with its bow up
                   : std::fabs(fwd.z) < (plane ? 0.17f : boat ? 0.25f : 0.06f) && d.steer < 0.25f;
    in.own = d.own;
    in.least = plane ? 35.f : heli ? 25.f : boat || d.kind == Kind::Bicycle ? 8.f : 40.f;
    in.gain = std::clamp(g_gain, 1.f, 50.f);
    in.extra = kExtra[std::clamp(in.air ? g_extraAir : g_extra, 0, 7)];
    in.stop = kStop;
    const float to = speedpush::step(&d.push, in);
    if (may && std::max(to, in.speed) >= kLiftFrom && due(&d.liftMs, ms, 250)) {
        vh::invoke<void>(kMaxSpeed, v, kStop);
        g_lifted = v;
    }
    if (to <= 0.f || all < 0.1f) return;
    const float add = to - in.speed, times = to / all;  // sideways speed stays as it is
    ENTITY::SET_ENTITY_VELOCITY(v, heli ? v3(vel.x * times, vel.y * times, vel.z * times) : v3(vel.x + fwd.x * add, vel.y + fwd.y * add, vel.z + fwd.z * add));
}
