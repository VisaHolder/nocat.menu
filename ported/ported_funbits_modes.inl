// ==== Speed Bomb (speed_bomb.cpp) ====
namespace bomb {
bool g_want = false, g_on = false, g_armed = false, g_record = false;
int g_limit = 80, g_fuse = 4, g_best = -1;  // km/h, s, s
Vehicle g_car, g_asked;                     // with the bomb; the one g_why is about
const char* g_why = nullptr;
double g_lasted = 0, g_left = 0, g_resultTill = 0, g_checkAt = 0, g_askAt = 0;

std::wstring file() { return util::dataDir() + L"speedbomb.ini"; }
void load() {
    if (g_best >= 0) return;
    util::Ini ini;
    ini.load(file());
    g_best = std::max(0, ini.geti("best", 0));
}
// Your own cars and the blast: with one of them close by there is none, and those further off are held and unhurt until it is over.
constexpr float kTooClose = 15.f, kShielded = 60.f;
struct Shield { Vehicle v; int proofs; bool frozen, hurt; };
std::vector<Shield> g_shields;
double g_boomAt = 0, g_safeTill = 0;
bool g_live = false;  // God Mode was on at the bang
std::vector<Vehicle> ownNear(float within) {  // around the bomb, wherever you are
    static Entity all[1024];
    std::vector<Vehicle> out;
    const Vector3 at = game::coords(g_car);
    for (int i = 0, n = std::clamp(nocatAll(1, all, 1024), 0, 1024); i < n; ++i)
        if (const Vehicle v = all[i]; v != g_car && game::exists(v) && game::dist(game::coords(v), at) < within && yours(v, 5.0)) out.push_back(v);
    return out;
}
void shield() {
    for (const Vehicle& v : ownNear(kShielded)) {
        if (std::any_of(g_shields.begin(), g_shields.end(), [&](const Shield& s) { return s.v == v; })) continue;
        const Shield s{v, int(ENTITY::GET_ENTITY_PROOFS(v)), yes(ENTITY::_IS_ENTITY_FROZEN(v)), yes(ENTITY::GET_ENTITY_CAN_BE_DAMAGED(v))};
        g_shields.push_back(s);
        ENTITY::SET_ENTITY_PROOFS(v, s.proofs | 0x9F, FALSE);  // every kind
        ENTITY::SET_ENTITY_CAN_BE_DAMAGED(v, FALSE);
        if (v != game::vehicle()) ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    }
}
void unshield() {
    for (const Shield& s : g_shields) {
        if (!game::exists(s.v)) continue;
        if (!s.frozen) ENTITY::FREEZE_ENTITY_POSITION(s.v, FALSE);
        ENTITY::SET_ENTITY_PROOFS(s.v, s.proofs, FALSE);
        ENTITY::SET_ENTITY_CAN_BE_DAMAGED(s.v, s.hurt);
    }
    g_shields.clear();
    g_boomAt = g_safeTill = 0;
    g_live = false;
}
void unhurt(const Ped& me) { ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE); ENTITY::SET_ENTITY_CAN_BE_DAMAGED(me, FALSE); }
bool any() { return g_on || g_checkAt > 0 || g_resultTill > 0 || g_safeTill > 0; }
void stop(const char* why) {
    if (g_on) {
        ended();
        if (why) util::notify("Speed Bomb is over: %s", why);
    }
    if (g_boomAt > 0) unshield();  // no bang after all
    g_on = g_want = g_armed = false;
}
void start() {
    if (g_on) return;
    if (!begin("Speed Bomb", stop)) { g_want = false; return; }
    load();
    g_on = true;
    g_armed = false;
    g_asked = Vehicle{};
    g_resultTill = 0;
}
void toggle() { if (g_want) start(); else stop(nullptr); }
void explode(double now) {  // asked every frame until it is done
    if (g_boomAt > 0 && now < g_boomAt) return;
    if (yours(g_car, 0.0)) return stop("this car is one of yours now, so the bomb is out");  // saved in My Garage on the way
    if (!ownNear(kTooClose).empty()) return stop("one of your own cars is too close, so the bomb is out");
    shield();
    if (!g_boomAt) { g_boomAt = now + 0.2; return; }  // the game needs a few frames until they are safe
    g_boomAt = 0;
    g_safeTill = now + 8;  // what burns nearby can go off later
    const Ped me = game::me();
    g_live = player::state().god;
    if (g_live) {  // the bang of a car kills whoever sits in it, God Mode or not: out of it first
        unhurt(me);
        if (game::vehicle() == g_car) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    }
    util::log("speed bomb: boom, God Mode %d, %zu of your own cars near", g_live, g_shields.size());
    ENTITY::SET_ENTITY_INVINCIBLE(g_car, FALSE);  // Indestructible doesn't help
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(g_car, TRUE);
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_DAMAGE(g_car, FALSE);
    VEHICLE::SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE(g_car, TRUE);
    VEHICLE::EXPLODE_VEHICLE(g_car, TRUE, FALSE, Entity{});
    g_checkAt = now + 0.5;
    g_record = int(g_lasted) > g_best;
    if (g_record) {
        g_best = int(g_lasted);
        {
            util::Ini ini;
            ini.seti("best", g_best);
            ini.saveSoon(file(), "# Speed Bomb: your longest drive, in seconds");
        }
    }
    g_resultTill = now + 6;
    stop(nullptr);
}
void wait(double now, const Vehicle& v) {
    if (!v.valid()) return bar("Speed Bomb    Get in a vehicle", ui::accent());
    if (v != g_asked || now >= g_askAt) {
        g_asked = v;
        g_askAt = now + 3;
        g_why = isTrain(game::modelOf(v)) ? "Not on a train" : kept(v);
    }
    if (g_why) return bar(std::string("Speed Bomb    ") + g_why, ui::accent());
    if (kmh(v) < float(g_limit) || !game::driverSeat()) return bar("Speed Bomb    Drive " + speedText(float(g_limit)) + " to arm it", ui::accent());
    g_car = v;
    g_lasted = 0;
    g_left = g_fuse;
    g_armed = true;
}
void tick(double now, double dt, const Ped& me) {
    if (g_safeTill > 0) {
        if (g_live && player::state().god) unhurt(me);
        if (const Vehicle in = game::vehicle(); in.valid())
            for (const Shield& s : g_shields) if (s.v == in && !s.frozen && yes(ENTITY::_IS_ENTITY_FROZEN(in))) ENTITY::FREEZE_ENTITY_POSITION(in, FALSE);  // you want to drive it
        if (now >= g_safeTill) unshield();
    }
    if (g_checkAt > 0 && now >= g_checkAt) {  // some cars take the order and stand there whole
        g_checkAt = 0;
        if (game::exists(g_car) && !yes(ENTITY::IS_ENTITY_DEAD(g_car))) FIRE::ADD_EXPLOSION(game::coords(g_car), 7, 1.f, TRUE, FALSE, 1.f);
    }
    if (!g_on) {
        if (now >= g_resultTill) g_resultTill = 0;
        else if (!ui::hidden()) bar(util::fmt("%s    You lasted %s    Best %s", g_record ? "New record" : "Boom", clock(g_lasted).c_str(), clock(g_best).c_str()), g_record ? ui::accent() : kRed);
        return;
    }
    if (!alive(me)) return stop("you died");
    const Vehicle in = game::vehicle();
    if (!g_armed) return wait(now, in);
    if (!game::exists(g_car)) { if (g_boomAt > 0) unshield(); g_armed = false; return; }  // the game took it away
    if (yes(ENTITY::IS_ENTITY_DEAD(g_car))) return stop("the car is a wreck");
    if (g_boomAt > 0) return explode(now);
    const bool inside = in == g_car;
    const float speed = kmh(g_car);
    const bool slow = !inside || speed < float(g_limit);
    g_lasted += dt;
    g_left = slow ? g_left - dt : std::min(double(g_fuse), g_left + dt * 0.5);  // it comes back while you are fast enough
    if (g_left <= 0) return explode(now);
    if (ui::hidden()) return;
    const std::string big = !inside ? util::fmt("Get back in  %.1f", g_left) : slow ? util::fmt("Faster!  %.1f", g_left) : speedText(speed);
    bar(big + "    " + clock(g_lasted) + (g_best > 0 ? "    Best " + clock(g_best) : ""), slow ? kRed : ui::accent());
}
}  // namespace bomb

// ==== Ride Swap (ride_swap.cpp) ====
namespace ride {
bool g_want = false, g_on = false, g_busy = false;
int g_every = 20, g_missed = 0;  // s; swaps in a row that didn't work
double g_left = 0, g_askAt = 0, g_lookAt = 0;
uint32_t g_run = 0;     // another one: a swap still on its way isn't wanted any more
Vehicle g_ride, g_new, g_old;  // the car it gave you last; the one being made, unseen until you sit in it; the one it stands in for
Vehicle g_asked;
const char* g_why = nullptr;

bool any() { return g_on || g_ride.valid() || g_new.valid(); }
void show(const Vehicle& v, bool on) {
    ENTITY::SET_ENTITY_VISIBLE(v, on ? TRUE : FALSE);
    ENTITY::SET_ENTITY_COLLISION(v, on, on, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(v, on ? FALSE : TRUE);
    if (on) PHYSICS::ACTIVATE_PHYSICS(v);
}
void settle() {  // stopped in the middle of a swap: no unseen car stays behind
    if (!g_new.valid()) return;
    if (game::exists(g_new)) {
        if (game::vehicle() == g_new) {
            show(g_new, true);
            g_ride = g_new;
            takeAway(g_old, "Ride Swap stopped halfway, you sit in the new one");
        } else takeAway(g_new, "Ride Swap stopped, the new one isn't needed", true);
    }
    g_new = Vehicle{};
}
void stop(const char* why) {
    if (g_on) {
        ended();
        ++g_run;
        if (why) util::notify("Ride Swap is over: %s", why);
    }
    g_on = g_want = false;
}
void start() {
    if (g_on) return;
    if (!begin("Ride Swap", stop)) { g_want = false; return; }
    g_on = true;
    g_left = g_every;
    g_missed = 0;
    g_asked = Vehicle{};
}
void toggle() { if (g_want) start(); else stop(nullptr); }

const char* mayGo(const Vehicle& v) {
    if (const char* why = kept(v)) return why;
    if (!onRoad(game::modelOf(v))) return "Only cars, trucks and motorbikes are swapped";
    if (yes(ENTITY::IS_ENTITY_ATTACHED(v)) || yes(vh::invoke<BOOL>(0xC427798F0A4DD78Dull, v))) return "Not with a trailer";  // IS_VEHICLE_ATTACHED_TO_TRAILER
    return nullptr;
}
int seatsOf(uint64_t key) { const int n = vh::invoke<int>(0x00C5E83C65A878C9ull, key); return n > 0 && n < 32 ? n : 2; }
uint64_t pick(uint64_t was, int people) {
    static const char* const kKinds[] = {"Super", "Sports", "Muscle", "Sports Classics", "Coupes & Sedans", "SUVs & Pickups", "Off-Road", "Motorcycles & Bicycles"};
    for (int i = 0; i < 40; ++i) {
        const char* kind = kKinds[size_t(rand()) % std::size(kKinds)];
        std::vector<uint64_t> keys;
        for (const models::Model& m : models::list(models::VEHICLES)) if (m.category == kind && m.state >= 0 && m.key && m.setup.empty()) keys.push_back(m.key);
        if (keys.empty()) continue;
        const uint64_t key = keys[size_t(rand()) % keys.size()];
        if (vsaved::nocatOwnModel(key)) continue;  // it would count as yours, and stay for good
        if (key != was && game::modelIsVehicle(key) && onRoad(key) && seatsOf(key) >= people) return key;
    }
    return 0;
}
struct Rider { Ped ped; int seat; };
std::vector<Rider> riders(const Vehicle& v) {
    std::vector<Rider> out;
    for (int s = 0, n = seatsOf(game::modelOf(v)) - 1; s < n; ++s) {
        const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s);
        if (game::exists(p)) out.push_back({p, s});
    }
    return out;
}
// Worker fiber. True: you sit in another car, in the old one's place and at its speed, and the old one is gone.
bool swap(uint32_t run) {
    const Vehicle old = game::vehicle();
    if (!game::exists(old) || !game::driverSeat() || mayGo(old)) return false;
    int people = 1;
    for (const Rider& r : riders(old)) people = std::max(people, r.seat + 2);
    const uint64_t was = game::modelOf(old), key = pick(was, people);
    if (!key || !game::loadModel(key, 6000)) return false;
    auto still = [&] { return run == g_run && g_on && game::exists(old) && game::vehicle() == old && game::driverSeat() && !mayGo(old); };
    Vehicle fresh;
    bool made = false;
    if (still()) {
        const Vector3 at = game::coords(old);
        made = game::createVehicle(key, game::vec(at.x, at.y, at.z + 6.f), game::heading(old), &fresh) && game::exists(fresh);
    }
    game::releaseModel(key);
    if (!made) return false;
    g_new = fresh;
    g_old = old;
    show(fresh, false);
    if (vnokey::enabled()) vnokey::watch(fresh);
    if (vtrackers::enabled()) vtrackers::watch(fresh, false);
    if (!still()) { settle(); return false; }

    const Ped me = game::me();
    const float lift = vehicles::baseHeight(fresh) - vehicles::baseHeight(old) + 0.08f;
    Vector3 at = game::coords(old), rot = ENTITY::GET_ENTITY_ROTATION(old, 2), vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, old, FALSE);  // GET_ENTITY_SPEED_VECTOR, in the world
    auto put = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(fresh, game::vec(at.x, at.y, at.z + lift), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_ROTATION(fresh, rot, 2, TRUE);
    };
    put();
    PED::SET_PED_INTO_VEHICLE(me, fresh, -1);
    for (int i = 0; i < 60 && game::exists(fresh) && game::vehicle() != fresh; ++i) {
        WAIT(0);
        if (!game::exists(old)) continue;
        at = game::coords(old), rot = ENTITY::GET_ENTITY_ROTATION(old, 2);
        put();
    }
    if (!g_new.valid() || !game::exists(fresh)) return false;  // off() was here
    if (game::vehicle() != fresh) {
        settle();
        if (game::exists(old) && alive(me)) PED::SET_PED_INTO_VEHICLE(me, old, -1);
        return false;
    }
    if (game::exists(old) && kept(old, 0.0)) {  // it became yours meanwhile: back into it, and the new one goes
        PED::SET_PED_INTO_VEHICLE(me, old, -1);
        for (int i = 0; i < 60 && game::exists(old) && game::vehicle() != old; ++i) WAIT(0);
        if (game::vehicle() == fresh) { show(fresh, true); g_ride = fresh; }  // both stay
        else takeAway(fresh, "the old one is yours now", true);
        g_new = Vehicle{};
        return false;
    }
    if (game::exists(old)) {
        for (const Rider& r : riders(old)) PED::SET_PED_INTO_VEHICLE(r.ped, fresh, r.seat);
        ENTITY::SET_ENTITY_VISIBLE(old, FALSE);
        ENTITY::SET_ENTITY_COLLISION(old, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(old, TRUE);
        util::log("funbits: a car goes: Ride Swap put another one in its place");
        gone(old);  // asked again until it is
    }
    put();
    show(fresh, true);
    g_ride = fresh;
    g_new = Vehicle{};
    VEHICLE::SET_VEHICLE_ENGINE_ON(fresh, TRUE, TRUE, FALSE);
    const float speed = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z), h = game::heading(fresh);
    const float ahead = -std::sin(h) * vel.x + std::cos(h) * vel.y;
    if (std::isfinite(speed) && speed > 1.f && speed < 200.f)
        for (int i = 0; i < 3 && game::exists(fresh); ++i) {  // it was held still: the first push can be lost
            if (ENTITY::GET_ENTITY_SPEED(fresh) < speed * 0.9f) {
                if (ahead > speed * 0.9f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(fresh, ahead, FALSE);  // the wheels turn with it
                ENTITY::SET_ENTITY_VELOCITY(fresh, vel);
            }
            WAIT(0);
        }
    return true;
}
void ask() {
    if (g_busy) return;
    const uint32_t run = g_run;
    g_busy = jobs::post("Ride Swap", [run] {
        const bool did = run == g_run && g_on && swap(run);
        g_missed = did ? 0 : g_missed + 1;
        g_busy = false;
    });
}
// The car it gave you that you walked away from: gone once you drive another one or are far off. One you saved, or in a mission: left alone.
void leftBehind(double now, const Vehicle& in) {
    if (!g_ride.valid() || g_busy || now < g_lookAt) return;
    g_lookAt = now + 1;
    if (!game::exists(g_ride) || weatherfix::missionNow() == 1) { g_ride = Vehicle{}; return; }
    if (in == g_ride) return;
    for (int s = -1; s < 8; ++s) if (game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(g_ride, s))) return;
    if (in.valid() || game::dist(game::coords(g_ride), game::coords(game::me())) > 80.f) { takeAway(g_ride, "you left it behind"); g_ride = Vehicle{}; }
}
void tick(double now, double dt, const Ped& me) {
    const Vehicle in = game::vehicle();
    leftBehind(now, in);
    if (!g_on) return;
    if (!alive(me)) return stop("you died");
    if (noclip::active() || freecam::active() || spooner::active()) return;
    if (!in.valid()) {
        g_left = g_every;
        if (!ui::hidden()) bar("Ride Swap    Get in a car", ui::accent());
        return;
    }
    if (g_busy) return;
    if (in != g_asked || now >= g_askAt) {
        g_asked = in;
        g_askAt = now + 3;
        g_why = game::driverSeat() ? mayGo(in) : "Take the wheel";
    }
    if (g_why) {
        g_left = g_every;
        if (!ui::hidden()) bar(std::string("Ride Swap    ") + g_why, ui::accent());
        return;
    }
    if (g_missed >= 3) return stop("no new car came three times in a row");
    g_left -= dt;
    if (g_left <= 0) { g_left = g_every; return ask(); }
    if (!ui::hidden()) bar(util::fmt("Ride Swap    New car in %d", int(g_left) + 1), g_left < 5 ? kRed : ui::accent());
}
}  // namespace ride
