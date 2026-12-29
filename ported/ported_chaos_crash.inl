// ==== Get Hit by Cars: traffic throws you, everything you hit on the way adds to the combo, and it is all worth points ====
// Crash for Cash, JCdaLord (MIT), ad0a789. Points only: its money, its investigation and its phone app aren't here.
namespace crash {
namespace {
bool g_want = false, g_on = false;
float g_launch = 1.f, g_steer = 9.f;  // how hard cars throw you (0: the game's own way), how well you steer in the air (0: not)
int g_bounces = 3;
constexpr float kMinCarSpeed = 3.f, kHitRadius = 7.f, kComboStep = 0.25f, kMaxCombo = 5.f;
constexpr double kComboWindow = 2.5;  // s after you stand up in which the next hit goes on with the combo
constexpr int kMostPoints = 5000;     // before the combo
constexpr int kBase = 150, kPerMph = 12, kPerMetre = 20, kPerHeight = 50, kPerInjury = 6, kPerSecond = 25;
enum Kind { kCar, kParked, kPed, kWall, kFloor, kAir, kWater, kAdrenaline, kKinds };
const std::vector<const char*> kNames[kKinds] = {
    {"Rear-ended", "Hood ornament", "Speed bump", "Roadkill", "Windshield kiss", "Bumper sticker", "Uninsured motorist", "Hit and stay", "Grille marks", "Right of way"},
    {"Parked car", "Dented a parked car", "Car alarm", "Bad parking", "Free bodywork"},
    {"Bowling", "Witness hit", "Group therapy", "Personal space", "Sorry, ma'am", "Shared injury"},
    {"Splat", "Wall inspection", "Architecture", "Hard stop", "Load-bearing face"},
    {"Face plant", "Pavement tasting", "Teeth optional", "Asphalt facial", "Hip replacement"},
    {"Frequent flyer", "Hang time", "No parachute", "Cleared for takeoff", "Bird strike"},
    {"Splash landing", "Wet settlement", "Free baptism"},
    {"ADRENALINE!", "CAN'T FEEL MY LEGS!", "WORTH IT!"}};
constexpr int kLimits[kKinds] = {0, 0, 0, 3, 3, 3, 1, 0};  // per fall, so stairs don't pay
struct Known { Vehicle car; float speed = 0, away = 0, vx = 0, vy = 0, x = 0, y = 0; double seen = 0; };
struct Touch { Entity e; double at; };
struct Tumble {
    bool on = false, pressed = false, moving = false;
    Vector3 from, last, velocity;
    float fromX = 0, fromY = 0, speed = 0, floor = 0, thrown = 0, thrownBefore = 0, top = 0, high = 0, air = 0, nextAir = 1, steer = 0;
    int health = 0, lost = 0, full = 0, hits = 1, bounces = 0, kinds[kKinds] = {};
    double started = 0, lastDown = 0, bounced = 0, slammed = 0, contact = 0, nameAt = 0;
    std::vector<Touch> touched;
    const char* name = "";
};
Tumble t;
std::vector<Known> g_recent;
float g_adrenaline = 0;  // full: the next car throws you much further
const char* g_lastName = "";
bool g_wasDown = false;
int g_lastHealth = -1;
int64_t g_score = 0, g_best = -1, g_bestRun = 0;
int g_bestCombo = 0;
struct Receipt { int64_t points = 0; const char* grade = ""; std::string line, detail; double until = 0; } g_receipt;
bool g_god = false, g_noRagdoll = false;  // on before the run

std::wstring file() { return util::dataDir() + L"hitbycars.ini"; }
void load() {
    if (g_best >= 0) return;
    util::Ini ini;
    ini.load(file());
    g_best = std::max(0, ini.geti("best_fall", 0));
    g_bestRun = std::max(0, ini.geti("best_run", 0));
    g_bestCombo = std::max(0, ini.geti("best_combo", 0));
}
void save() {
    util::Ini ini;
    ini.seti("best_fall", int(g_best));
    ini.seti("best_run", int(g_bestRun));
    ini.seti("best_combo", g_bestCombo);
    ini.saveSoon(file(), "# Get Hit by Cars: your best points and combo");
}
float flat(float x, float y) { return std::sqrt(x * x + y * y); }
void heal(const Ped& me, int to) { ENTITY::SET_ENTITY_HEALTH(me, to, Entity{}, FALSE, FALSE); }
// How fast each close, driven car was going: it slows down when it hits you, so the fastest speed of the last moment counts.
std::vector<Vehicle> watch(const Ped& me, const Vector3& c, double now) {
    std::vector<Vehicle> close;
    for (const Vehicle& v : game::vehiclesNear(me, 32)) {
        const Vector3 at = game::coords(v);
        const float away = game::dist(at, c);
        if (away > kHitRadius) continue;
        close.push_back(v);
        const float speed = ENTITY::GET_ENTITY_SPEED(v);
        const Ped driver = driverOf(v);
        if (speed < kMinCarSpeed || !game::exists(driver) || driver == me) continue;
        auto k = std::find_if(g_recent.begin(), g_recent.end(), [&](const Known& x) { return x.car == v; });
        if (k != g_recent.end() && speed < k->speed) { k->away = away; continue; }
        if (k == g_recent.end()) k = g_recent.insert(g_recent.end(), Known{});
        const Vector3 go = velocity(v);
        *k = Known{v, speed, away, go.x, go.y, at.x, at.y, now};
    }
    g_recent.erase(std::remove_if(g_recent.begin(), g_recent.end(), [&](const Known& k) { return now - k.seen > 0.6; }), g_recent.end());
    return close;
}
bool threat(Known* out) {
    const auto k = std::min_element(g_recent.begin(), g_recent.end(), [](const Known& a, const Known& b) { return a.away < b.away; });
    if (k == g_recent.end()) return false;
    *out = *k;
    return true;
}
const char* pick(Kind k) {
    const auto& list = kNames[k];
    const char* n = list[size_t(rand()) % list.size()];
    if (n == g_lastName) n = list[size_t(rand()) % list.size()];
    return g_lastName = n;
}
float multiplier() { return std::clamp(1.f + float(t.hits - 1) * kComboStep, 1.f, kMaxCombo); }
void hit(Kind k, double now) {
    if (kLimits[k] && t.kinds[k] + 1 > kLimits[k]) return;
    ++t.kinds[k];
    ++t.hits;
    t.name = pick(k);
    t.nameAt = now;
    g_adrenaline = std::min(1.f, g_adrenaline + 0.15f);
}
void push(const Ped& me, float x, float y, float z) {
    ENTITY::SET_ENTITY_VELOCITY(me, game::vec(x, y, z));
    t.moving = false;  // our own push is not a hit
}
// Throws you the way the car was going, and up. Never slower than the game did.
void launch(const Ped& me, const Known& by, const Vector3& c, bool full, double now) {
    if (g_launch <= 0.f) return;
    float dx = by.vx, dy = by.vy, n = flat(dx, dy);
    if (n < 1.f) { dx = c.x - by.x; dy = c.y - by.y; n = flat(dx, dy); }
    if (n < 0.01f) return;
    dx /= n; dy /= n;
    float power = g_launch;
    if (full) { power *= 1.6f; g_adrenaline = 0; t.name = pick(kAdrenaline); t.nameAt = now; }
    const Vector3 v = velocity(me);
    const float side = std::max(v.x * dx + v.y * dy, std::min(30.f, by.speed * 0.9f * power)), up = std::max(v.z, std::min(14.f, (4.f + by.speed * 0.3f) * power));
    stayDown(me, 1200);
    push(me, dx * side, dy * side, up);
}
// Where the left stick (or W A S D) points on the ground, as the camera sees it.
void stickWay(float* x, float* y) {
    const float right = std::clamp(g_hands.lx + keys('A', 'D'), -1.f, 1.f), ahead = std::clamp(g_hands.ly + keys('S', 'W'), -1.f, 1.f);
    *x = *y = 0;
    if (std::fabs(right) + std::fabs(ahead) < 0.2f) return;
    const float a = yawOf(CAM::GET_GAMEPLAY_CAM_ROT(2)), s = std::sin(a), co = std::cos(a);
    *x = -s * ahead + co * right;
    *y = co * ahead + s * right;
}
void steer(const Ped& me, float dt, const Vector3& v, double now) {
    float dx, dy;
    if (t.high > 1.2f) {  // in small steps instead of every frame, so the limbs keep flailing
        t.steer += dt;
        if (g_steer <= 0.f || t.steer < 0.12f) return;
        const float step = g_steer * std::min(t.steer, 0.25f);
        t.steer = 0;
        stickWay(&dx, &dy);
        if (dx == 0.f && dy == 0.f) return;
        float nx = v.x + dx * step, ny = v.y + dy * step;
        const float after = flat(nx, ny), limit = std::max(16.f, flat(v.x, v.y));
        if (after > limit) { nx *= limit / after; ny *= limit / after; }
        push(me, nx, ny, v.z);
    } else if (t.pressed && t.bounces > 0 && now - t.bounced > 0.4) {
        stickWay(&dx, &dy);
        --t.bounces;
        t.bounced = now;
        stayDown(me, 1200);
        push(me, v.x * 0.6f + dx * 6.f, v.y * 0.6f + dy * 6.f, 7.f);
    }
}
double& touchedAt(const Entity& e) {
    for (Touch& x : t.touched) if (x.e == e) return x.at;
    t.touched.push_back({e, -10});
    return t.touched.back().at;
}
void hitBy(const Ped& me, const Known& by, const Vector3& c, double now) {
    const bool full = g_adrenaline >= 1.f;  // filled by an earlier hit, not by this one
    hit(kCar, now);
    t.bounces = std::min(g_bounces, t.bounces + 1);
    t.speed = std::max(t.speed, by.speed);
    touchedAt(by.car) = now;
    launch(me, by, c, full, now);
}
// One frame on the floor or in the air: what did you just hit?
void fly(const Ped& me, const Vector3& c, float dt, double now) {
    const Vector3 v = velocity(me);
    const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    t.high = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(me, FALSE);
    if (t.high > 1.5f) {
        t.air += dt;
        if (t.air >= t.nextAir) { t.nextAir += 1.f; hit(kAir, now); }
    } else { t.air = 0; t.nextAir = 1; }
    for (const Vehicle& car : watch(me, c, now)) {
        if (!yes(ENTITY::IS_ENTITY_TOUCHING_ENTITY(me, car))) continue;
        double& at = touchedAt(car);
        const bool fresh = now - at > 1.0;
        at = now;
        if (!fresh) continue;
        t.contact = now;
        const auto k = std::find_if(g_recent.begin(), g_recent.end(), [&](const Known& x) { return x.car == car; });
        if (k != g_recent.end()) { const Known by = *k; return hitBy(me, by, c, now); }
        if (speed > 3.f) hit(kParked, now);
    }
    if (speed > 3.f)
        for (const Ped& p : game::pedsNear(me, 32)) {
            if (std::any_of(t.touched.begin(), t.touched.end(), [&](const Touch& x) { return x.e == p; }) || !yes(ENTITY::IS_ENTITY_TOUCHING_ENTITY(me, p))) continue;
            touchedAt(p) = now;
            t.contact = now;
            hit(kPed, now);
        }
    // A lot of speed lost at once, with no new car or person: the ground or a wall.
    const Vector3 before = t.velocity;
    const bool had = t.moving;
    t.velocity = v;
    t.moving = true;
    if (had && now - t.contact > 0.25 && now - t.slammed > 0.8) {
        if (v.z - before.z > 7.f) { t.slammed = now; hit(kFloor, now); }
        else if (flat(v.x - before.x, v.y - before.y) > 7.f) { t.slammed = now; hit(kWall, now); }
    }
    if (!t.kinds[kWater] && yes(ENTITY::IS_ENTITY_IN_WATER(me))) hit(kWater, now);
    steer(me, dt, v, now);
}
const char* grade(int64_t n) {
    return n >= 18000 ? "ACT OF GOD" : n >= 10000 ? "HUMAN PINBALL" : n >= 6000 ? "ORGAN SHUFFLE" : n >= 4000 ? "MEDICAL MIRACLE" : n >= 2500 ? "FULL BODY CAST"
         : n >= 1500 ? "SERIOUS WHIPLASH" : n >= 800 ? "MILD WHIPLASH" : "HURT FEELINGS";
}
void begun(const Ped& me, const Known& by, const Vector3& c, int health, double now) {
    t = Tumble{};
    t.on = true;
    t.from = t.last = c;
    t.fromX = c.x; t.fromY = c.y; t.top = c.z;
    t.speed = by.speed;
    t.started = t.lastDown = t.contact = t.bounced = t.nameAt = now;
    t.slammed = now - 1;
    t.health = g_lastHealth >= 0 ? g_lastHealth : health;
    t.full = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
    t.bounces = std::min(1, g_bounces);
    t.name = pick(kCar);
    t.touched.push_back({by.car, now});
    const bool full = g_adrenaline >= 1.f;
    g_adrenaline = std::min(1.f, g_adrenaline + 0.15f);
    launch(me, by, c, full, now);
}
void finish(const Ped& me, double now) {
    const float mph = t.speed * 2.237f, height = std::max(0.f, t.top - t.from.z), injury = t.full > 0 ? std::clamp(float(t.lost) / float(t.full) * 100.f, 0.f, 100.f) : 0.f;
    int64_t sum = kBase + int(mph * kPerMph) + int(t.thrown * kPerMetre) + int(height * kPerHeight) + int(injury * kPerInjury) + int(std::min(20.f, t.floor) * kPerSecond);
    sum = std::min<int64_t>(sum, kMostPoints);
    const float times = multiplier();
    sum += int64_t(double(sum) * double(times - 1.f));
    const bool combo = t.hits > std::max(1, g_bestCombo), record = sum > g_best;
    if (combo) g_bestCombo = t.hits;
    g_best = std::max(g_best, sum);
    g_score += sum;
    g_bestRun = std::max(g_bestRun, g_score);
    save();
    g_receipt = Receipt{sum, grade(sum),
                        combo ? util::fmt("%d hits, best combo yet", t.hits) : t.hits > 1 ? util::fmt("%d hits, x%.2f combo", t.hits, times) : util::fmt("Hit at %.0f mph", mph),
                        util::fmt("Thrown %.0f m    %.0f m high    %.0f mph%s", t.thrown, height, mph, record ? "    New best" : ""), now + 7};
    const int full = t.full;
    t = Tumble{};
    g_recent.clear();
    if (full > 0 && alive(me)) heal(me, full);
}
// One frame of a fall. True: it is over.
bool measure(const Ped& me, const Vector3& c, int health, bool down, bool inCar, float dt, double now) {
    if (game::dist(c, t.last) > 40.f) { t = Tumble{}; return true; }  // something moved you
    t.last = c;
    t.lost += std::max(0, t.health - health);
    t.health = health;
    if (down && health > 0 && float(health) < float(t.full) * 0.6f) { heal(me, t.full); t.health = t.full; }  // kept alive between hits, or the second car would always be the last
    t.pressed = g_hands.hit(kA) || (!ui::isOpen() && ui::keyPressed(VK_SPACE));
    if (down) {
        if (!g_wasDown) {  // hit again after standing up: the combo goes on
            t.fromX = c.x; t.fromY = c.y;
            t.thrownBefore = t.thrown;
            watch(me, c, now);
            Known by;
            if (threat(&by)) hitBy(me, by, c, now);
        }
        t.lastDown = now;
        t.floor += dt;
        t.top = std::max(t.top, c.z);
        t.thrown = std::max(t.thrown, t.thrownBefore + flat(c.x - t.fromX, c.y - t.fromY));
        fly(me, c, dt, now);
    } else {
        t.moving = false;
        watch(me, c, now);
    }
    if (inCar || now - t.lastDown > kComboWindow || now - t.started > 60) { finish(me, now); return true; }
    return false;
}
void draw(double now) {
    if (ui::hidden()) return;
    bar(util::fmt("Points %s    Best Fall %s    Best Combo %d", thousands(g_score).c_str(), thousands(g_best).c_str(), g_bestCombo), ui::accent());
    if (t.on) {
        const float pop = std::clamp(1.f - float(now - t.nameAt) / 0.25f, 0.f, 1.f);
        ui::text(t.name, 0.5f, 0.200f, 0.040f + 0.014f * pop, kText, 1);
        ui::text(util::fmt("x%.2f    %d %s", multiplier(), t.hits, t.hits == 1 ? "hit" : "hits"), 0.5f, 0.242f, 0.024f, ui::accent(), 1);
        const float w = ui::PX(260.f), h = ui::PY(6.f), x = 0.5f - w / 2, y = 0.266f;
        ui::rect(x, y, w, h, 0xFFFFFF30u);
        ui::rect(x, y, w * g_adrenaline, h, g_adrenaline >= 1.f ? kRed : ui::accent());
        if (t.bounces > 0) {
            const std::string b = ui::usingPad() ? ui::padButtonName(kA) : std::string("Space");
            ui::text(util::fmt("%s: Bounce (%d)", b.c_str(), t.bounces), 0.5f, 0.290f, 0.0165f, kSoft, 1);
        }
    } else if (now < g_receipt.until) {
        const float w = std::max(ui::PX(420.f), ui::textWidth(g_receipt.detail, 0.0165f) + ui::PX(40.f)), h = 0.135f, y = 0.125f;
        ui::rect(0.5f - w / 2, y, w, h, kDark);
        ui::rect(0.5f - w / 2, y, w, ui::PY(3.f), ui::accent());
        ui::text(g_receipt.grade, 0.5f, y + 0.024f, 0.0185f, ui::accent(), 1);
        ui::text(thousands(g_receipt.points), 0.5f, y + 0.060f, 0.042f, kText, 1);
        ui::text(g_receipt.line, 0.5f, y + 0.092f, 0.0175f, kText, 1);
        ui::text(g_receipt.detail, 0.5f, y + 0.115f, 0.0165f, kSoft, 1);
    }
}
}  // namespace

bool any() { return g_on; }
void stop(const char* why, bool giveBack) {
    if (!g_on) return;
    g_on = g_want = false;
    t = Tumble{};
    g_recent.clear();
    if (giveBack) {  // as they were; applyOffs has them put back at once
        const ::player::State before = ::player::state();
        if (g_god) ::player::state().god = true;
        if (g_noRagdoll) ::player::state().noRagdoll = true;
        ::player::applyOffs(before);
    }
    g_god = g_noRagdoll = false;
    if (!g_leaving) ::remember::hold(&::player::state().god, false), ::remember::hold(&::player::state().noRagdoll, false);
    ended();
    if (why) util::notify("%s points. Over: %s", thousands(g_score).c_str(), why);
}
void stopped(const char* why) { stop(why, true); }
void start() {
    if (!begin("Get Hit by Cars", stopped)) { g_want = false; return; }
    load();
    g_on = true;
    t = Tumble{};
    g_recent.clear();
    g_adrenaline = 0;
    g_score = 0;
    g_lastHealth = -1;
    g_wasDown = true;  // being on the floor already is not a new fall
    g_receipt = Receipt{};
    ::remember::hold(&::player::state().god, true);  // off for the run only: what's remembered stays on
    ::remember::hold(&::player::state().noRagdoll, true);
    const ::player::State before = ::player::state();
    g_god = before.god;
    g_noRagdoll = before.noRagdoll;
    ::player::state().god = ::player::state().noRagdoll = false;
    ::player::applyOffs(before);
    say(g_god || g_noRagdoll ? "Step into traffic. God Mode and No Ragdoll are off until you stop." : "Find a busy road and step into traffic.", 5);
}
void toggle() { if (g_want) start(); else stopped("you stopped it"); }
void tick(double now, float dt, const Ped& me) {
    if (!g_on) return;
    if (!t.on && g_adrenaline < 1.f) g_adrenaline = std::max(0.f, g_adrenaline - 0.01f * dt);
    if (!alive(me)) {
        if (t.on) say("Too far. That one doesn't count.", 4);
        t = Tumble{};
        g_recent.clear();
        g_lastHealth = -1;
        g_wasDown = true;
        return;
    }
    const Vector3 c = game::coords(me);
    int health = ENTITY::GET_ENTITY_HEALTH(me);
    const bool down = yes(PED::IS_PED_RAGDOLL(me)), inCar = yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, TRUE, FALSE));
    if (t.on) {
        if (measure(me, c, health, down, inCar, dt, now)) health = -1;
    } else if (inCar) g_recent.clear();
    else {
        watch(me, c, now);
        Known by;
        if (down && !g_wasDown && threat(&by)) begun(me, by, c, health, now);
    }
    g_wasDown = down;
    g_lastHealth = health;
    draw(now);
}
int build() {
    const int id = ui::create("Get Hit by Cars");
    ui::get(id)
        .toggle("Start", &g_want, "Step into traffic and let it throw you. God Mode and No Ragdoll go off for the run and come back after.", toggle).noSave()
        .info("Best Fall", "The most points for one fall.", [] { load(); return thousands(g_best); })
        .info("Best Run", "The most points between start and stop.", [] { load(); return thousands(g_bestRun); })
        .info("Best Combo", "The most things hit in one fall.", [] { load(); return std::to_string(g_bestCombo); })
        .real("Launch Power", &g_launch, 0.f, 2.f, 0.1f, "%.1fx", "How hard cars throw you. 0 is the game's own way.")
        .real("Air Steering", &g_steer, 0.f, 18.f, 1.f, "%.0f", "How well the left stick steers you while you fly. 0 is off.")
        .integer("Bounces", &g_bounces, 0, 5, 1, "%d", "How many you can save up. Each car gives one, A or Space uses it on the ground.");
    return id;
}
}  // namespace crash
