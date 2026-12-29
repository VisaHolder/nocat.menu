// ==== Take Over Cars: stall, alarm, foot down, swerve, and one driven from afar ====
// Patchbay, abyssalcurse (MIT), 9e77586: its hacks on cars, the camera behind one, and the unseen driver. A hacked car is driven, not
// pushed: whoever sits at the wheel gets the orders. A car with nobody in it gets a driver who can't be seen, for as long as it takes.
// Never SET_VEHICLE_HANDBRAKE and its like on traffic: they close the game (Patchbay).
namespace cams { bool run(float dt); void draw(); }  // ported_chaos_cams.inl
namespace view {  // the one camera both the remote drive and the street cameras look through
namespace {
enum Mode { kNone, kDrive, kStreet };
Mode g_mode = kNone;
int g_cam = 0;
Vector3 g_at;
float g_pitch = 0, g_yaw = 0, g_look = 0;
Vehicle g_ride;
Ped g_frozen;
Vector3 rot(float pitch, float yaw) { const float k = game::rotIsDegrees() ? 57.2957795f : 1.f; return game::vec(pitch * k, 0.f, wrap(yaw) * k); }
void place() {
    CAM::SET_CAM_COORD(g_cam, g_at, FALSE);
    CAM::SET_CAM_ROT(g_cam, rot(g_pitch, g_yaw), 2, FALSE);
    STREAMING::SET_FOCUS_POS_AND_VEL(g_at, game::vec(0, 0, 0));  // the streets around the camera stay loaded
}
void close() {
    if (g_mode == kNone) return;
    CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 250, TRUE, FALSE, 0);
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    STREAMING::CLEAR_FOCUS();
    CAM::DESTROY_CAM(g_cam, FALSE);
    if (game::exists(g_frozen) && !::player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(g_frozen, FALSE);
    g_mode = kNone;
    g_cam = 0;
    g_ride = Vehicle{};
    g_frozen = Ped{};
}
bool open(Mode m, const Vector3& at, float pitch, float yaw) {
    close();
    if (const char* why = blocked()) { util::notify("%s", why); return false; }
    const int cam = CAM::CREATE_CAMERA_WITH_PARAMS(util::joaat("DEFAULT_SCRIPTED_CAMERA"), at, rot(pitch, yaw), 60.f, TRUE, 2);
    if (!cam || cam == -1) { util::notify("The game gives no camera right now"); return false; }
    g_cam = cam;
    g_mode = m;
    g_at = at; g_pitch = pitch; g_yaw = yaw; g_look = 0;
    CAM::SET_CAM_ACTIVE(cam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 250, TRUE, FALSE, 0);
    place();
    g_frozen = game::me();
    ENTITY::FREEZE_ENTITY_POSITION(g_frozen, TRUE);
    ui::close();
    return true;
}
void eye(Vector3* at, float* pitch, float* yaw) {
    if (g_mode != kNone) { *at = g_at; *pitch = g_pitch; *yaw = g_yaw; return; }
    const Vector3 r = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    *at = CAM::GET_FINAL_RENDERED_CAM_COORD();
    *pitch = pitchOf(r); *yaw = yawOf(r);
}
}  // namespace
}  // namespace view

namespace hacks {
namespace {
double g_clock = 0;  // s, stands while the game does
// ---- timed effects: step every frame, then finish once. undo: finish puts something back ----
struct Effect { double left; std::function<void(float)> step; std::function<void()> finish; std::function<bool()> done; };  // done: over before its time
std::vector<Effect> g_effects;
bool effect(double seconds, std::function<void(float)> step, std::function<void()> finish, std::function<bool()> done = nullptr) {
    if (g_effects.size() >= 400) return false;
    g_effects.push_back({seconds, std::move(step), std::move(finish), std::move(done)});
    return true;
}
void runEffects(float dt) {
    for (size_t i = g_effects.size(); i-- > 0;) {
        if (i >= g_effects.size()) continue;
        g_effects[i].left -= dt;
        const auto step = g_effects[i].step;  // a copy: it may add effects
        if (step) step(dt);
        if (i >= g_effects.size() || (g_effects[i].left > 0 && !(g_effects[i].done && g_effects[i].done()))) continue;
        const auto finish = g_effects[i].finish;
        g_effects.erase(g_effects.begin() + long(i));
        if (finish) finish();
    }
}
float speedOf(const Vehicle& v) { return ENTITY::GET_ENTITY_SPEED(v); }
void roll(const Vehicle& v, float mps) { VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, mps, FALSE); }
void power(const Vehicle& v, float times) { VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(v, std::max(0.f, times - 1.f)); }  // 0 is stock, 1 is twice the power (measured: 19.8, 19.9 and 26.1 m/s after 3 s)
void brake(const Ped& p, const Vehicle& v, int ms) { TASK::TASK_VEHICLE_TEMP_ACTION(p, v, 27, ms); }
bool missions(const Entity& e) { return !game::streetEntity(e); }  // IS_ENTITY_A_MISSION_ENTITY says yes to everybody on the street in this game
bool onWheels(const Vehicle& v) { return yes(VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(v)); }
bool inCar(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }

struct Job { Vehicle v; Ped ped; bool ghost = false, failed = false; float t = 0, turn = 0, want = 0, top = 0, from = 0, age = 0, best = 0, stood = 0, eased = 0, back = 0; double at = -99, braked = -99, rest = -99; };
using JobP = std::shared_ptr<Job>;
std::vector<JobP> g_jobs;       // what goes on per car
std::vector<Ped> g_ghosts;      // the unseen drivers
struct Stalled { Vehicle v; double till; };
std::vector<Stalled> g_stalled;
struct Settling { Vehicle v; std::shared_ptr<int> stage; };
std::vector<Settling> g_settling;
struct Rang { Vehicle v; double at; };
std::vector<Rang> g_rang;
std::vector<Ped> g_acting;      // who came to look at an alarm
double g_stallCheck = 0;

JobP jobOf(const Vehicle& v) { for (const JobP& j : g_jobs) if (j->v == v) return j; return nullptr; }
void drop(const Vehicle& v) { g_jobs.erase(std::remove_if(g_jobs.begin(), g_jobs.end(), [&](const JobP& j) { return j->v == v; }), g_jobs.end()); }
bool isGhost(const Ped& p) { return std::find(g_ghosts.begin(), g_ghosts.end(), p) != g_ghosts.end(); }
void dropGhost(const Ped& p) { g_ghosts.erase(std::remove(g_ghosts.begin(), g_ghosts.end(), p), g_ghosts.end()); gone(p); }
bool stalledNow(const Vehicle& v) { return std::any_of(g_stalled.begin(), g_stalled.end(), [&](const Stalled& s) { return s.v == v; }); }
void engine(const Vehicle& v, bool on) {
    if (on && stalledNow(v)) {
        g_stalled.erase(std::remove_if(g_stalled.begin(), g_stalled.end(), [&](const Stalled& s) { return s.v == v; }), g_stalled.end());
        power(v, 1.f);
    }
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, on ? TRUE : FALSE, TRUE, FALSE);
}
bool notCar(const Vehicle& v) {  // boats, aircraft and trains aren't ours
    const uint64_t k = game::modelOf(v);
    if (game::modelIsBoat(k) || (vh::invoke<uint64_t>(0x3E120E8B03F73707ull, k) & 0xFF)) return true;  // IS_THIS_MODEL_A_TRAIN, the whole key
    const models::Model* m = models::find(models::VEHICLES, k);
    return m && (m->category == "Helicopters" || m->category == "Planes" || m->category == "Boats" || m->category == "Trains");
}
bool free_(const Vehicle& v) {  // nobody a mission, the menu or a bodyguard needs sits at the wheel
    if (!game::exists(v) || v == game::vehicle() || notCar(v)) return false;
    const Ped p = driverOf(v);
    return !game::exists(p) || isGhost(p) || !alive(p) || (stranger(p, game::me()) && !missions(p));
}
void settle(const Vehicle& v, Ped ghost);
void finish(const JobP& j);
void wander(const Ped& p, const Vehicle& v) {
    if (game::exists(v) && inCar(p)) TASK::TASK_VEHICLE_DRIVE_WANDER(p, v, 13.f, 0x104083u, FALSE);
    else TASK::TASK_WANDER_STANDARD(p, 10.f, 10);
    PED::SET_PED_KEEP_TASK(p, TRUE);
}
// Finds someone to drive, or puts someone there. False when that isn't possible.
bool take(const JobP& j) {
    const Ped p = driverOf(j->v);
    if (game::exists(p)) {
        if (!alive(p) || p == game::me()) return false;
        if (isGhost(p)) j->ghost = true;
        else if (!stranger(p, game::me()) || missions(p)) return false;
        else PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        j->ped = p;
        return true;
    }
    return jobs::post("Unseen driver", [j] {
        const uint64_t key = util::modelKey("a_m_x_aa_criminalcity_casual_mixed_mid_00");
        const float h = game::heading(j->v);
        const Vector3 at = game::coords(j->v);
        Ped p;
        if (!game::loadModel(key, 6000) || !game::createHelperPed(key, game::vec(at.x + std::sin(h) * 5.f, at.y - std::cos(h) * 5.f, at.z), h, &p) || !game::exists(p)) {
            j->failed = true;
            util::log("chaos: no driver for the car");
            return;
        }
        game::releaseModel(key);
        ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
        if (jobOf(j->v) != j || !game::exists(j->v) || game::exists(driverOf(j->v))) { j->failed = true; return gone(p); }
        g_ghosts.push_back(p);
        PED::SET_PED_INTO_VEHICLE(p, j->v, -1);
        j->ghost = true;
        j->ped = p;
    });
}
// Hands the car back: an ordinary driver goes on with their day, an unseen one stops the car and is gone.
void finish(const JobP& j) {
    if (jobOf(j->v) != j) return;
    const Vehicle v = j->v;
    const Ped p = j->ped;
    drop(v);
    if (game::exists(v)) power(v, 1.f);
    if (!game::exists(p)) return;
    if (j->ghost) return settle(v, p);
    if (!alive(p)) return;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
    float fast = game::exists(v) ? std::clamp((speedOf(v) - 13.f) / 8.f, 0.f, 4.f) : 0.f;  // back to the speed of the city first
    if (fast > 0.3f) brake(p, v, int(fast * 1000.f)); else fast = 0;
    effect(fast, nullptr, [v, p] {
        if (jobOf(v) || !alive(p)) return;
        TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
        effect(0.3, nullptr, [v, p] { if (alive(p) && !jobOf(v) && !stalledNow(v) && inCar(p)) wander(p, v); });  // an order given with the clearing can be lost
    });
}
// Whether somebody but the unseen one sits in it, and whether they are at the wheel.
bool taken(const Vehicle& v, bool* driven = nullptr) {
    for (int seat = -1; seat <= 2; ++seat) {
        const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
        if (game::exists(p) && p != game::me() && !isGhost(p) && alive(p)) { if (driven) *driven = seat == -1; return true; }
    }
    if (driven) *driven = false;
    return false;
}
// Brings a car without a driver of its own to a stop and sees to it that it stays there: braked, then the unseen one gets out, then it is
// kept from rolling until it stays by itself for two seconds.
void settle(const Vehicle& v, Ped ghost) {
    enum { kSlow, kOut, kHold, kOver };
    struct S { Vehicle v; Ped ghost; Vector3 last, spot; float t = 0, still = 0, again = 0, since = 0, tight = 0, slow = -1; bool had = false, pinned = false; };
    const auto stage = std::make_shared<int>(kSlow);
    const auto s = std::make_shared<S>();
    s->v = v; s->ghost = ghost;
    g_settling.erase(std::remove_if(g_settling.begin(), g_settling.end(), [&](const Settling& x) { return x.v == v; }), g_settling.end());
    g_settling.push_back({v, stage});
    auto over = [s, stage] {
        *stage = kOver;
        g_settling.erase(std::remove_if(g_settling.begin(), g_settling.end(), [&](const Settling& x) { return x.stage == stage; }), g_settling.end());
        if (s->ghost.valid() && isGhost(s->ghost) && (!jobOf(s->v) || !game::exists(s->v))) dropGhost(s->ghost);
    };
    const bool runs = effect(600, [s, stage, over](float dt) {
        if (*stage == kOver) return;
        s->t += dt; s->since += dt; s->again -= dt; s->tight -= dt;
        const bool mine = std::any_of(g_settling.begin(), g_settling.end(), [&](const Settling& x) { return x.stage == stage; });
        if (!mine || jobOf(s->v) || !game::exists(s->v) || s->v == game::vehicle()) return over();
        const Vector3 at = game::coords(s->v);
        if (*stage == kHold && game::dist(at, game::coords(game::me())) > 200.f) return over();
        const float speed = speedOf(s->v);
        if (taken(s->v) && speed < 14.f) return over();  // the rest is theirs
        const Vector3 d = way(0, game::heading(s->v));
        const float along = s->had ? (at.x - s->last.x) * d.x + (at.y - s->last.y) * d.y : 0.f;
        const float dir = std::fabs(along) > 0.6f * speed * dt ? (along > 0 ? 1.f : -1.f) : 0.f;
        s->last = at; s->had = true;
        s->still = speed < 0.3f ? s->still + dt : 0.f;
        if (!onWheels(s->v)) { s->slow = -1; return; }
        const bool ghosted = game::exists(s->ghost);
        if (*stage == kSlow) {
            if (ghosted && s->again <= 0) { s->again = 1; brake(s->ghost, s->v, 1500); }
            if (s->still > 0.8f) {
                *stage = ghosted ? kOut : kHold;
                s->since = 0;
                engine(s->v, false);
                if (ghosted) TASK::CLEAR_PED_TASKS_IMMEDIATELY(s->ghost, FALSE, FALSE);
                return;
            }
        } else if (*stage == kOut && s->since > 0.6f) {
            if (isGhost(s->ghost)) dropGhost(s->ghost);
            s->ghost = Ped{};
            *stage = kHold;
            s->since = 0;
        } else if (*stage == kHold && s->tight > 0 && speed < 1.5f) {  // on its spot: between two frames a slope would move it a little each time
            if (!s->pinned || game::dist(at, s->spot) > 1.f) { s->spot = at; s->pinned = true; }
            const float off = (at.x - s->spot.x) * d.x + (at.y - s->spot.y) * d.y;
            s->since = 0;
            if (speed > 0.02f || std::fabs(off) > 0.02f) roll(s->v, std::clamp(-3.f * off, -0.4f, 0.4f));
            return;
        } else if (*stage == kHold && s->since > 2 && speed < 0.15f) return over();
        if (speed < 0.02f || dir == 0.f) { s->slow = speed; return; }
        const float want = std::max(0.f, (s->slow < 0 ? speed : s->slow) - 6.f * dt);
        if (speed <= want || (*stage == kSlow && s->t < (ghosted ? 1.f : 0.3f)) || (*stage == kHold && speed < 0.15f)) { s->slow = speed; return; }  // slows down by itself
        if (*stage == kHold) { s->since = 0; s->tight = 10; }
        s->slow = want < 0.3f ? 0.f : want;
        roll(s->v, dir * s->slow);
    }, [stage, over] { if (*stage != kOver) over(); }, [stage] { return *stage == kOver; });
    if (!runs) over();
}
// Starts a hack that drives. step runs every frame with the wheels on the ground and someone at the wheel. Null when nobody can drive it.
JobP startJob(const Vehicle& v, double seconds, std::function<void(const JobP&, float, float)> step) {
    const JobP before = jobOf(v), j = std::make_shared<Job>();
    j->v = v;
    drop(v);
    g_jobs.push_back(j);
    if (!take(j)) {
        drop(v);
        if (before) g_jobs.push_back(before);
        return nullptr;
    }
    engine(v, true);
    const bool runs = effect(seconds, [j, step](float dt) {
        if (jobOf(j->v) != j) return;
        if (j->failed || !game::exists(j->v)) return finish(j);
        if (!j->ped.valid()) return;  // still getting in
        if (!alive(j->ped) || !inCar(j->ped)) return finish(j);
        if (onWheels(j->v)) step(j, dt, speedOf(j->v));
    }, [j] { finish(j); }, [j] { return jobOf(j->v) != j; });
    if (!runs) { finish(j); return nullptr; }
    return j;
}
// Drive that way: angle off straight ahead (left is positive), reach how far ahead the spot is. From a standstill an order is left alone
// for a while, as every new one makes the driver start over.
void order(const JobP& j, float speed, float angle, float reach, float pace) {
    if (g_clock - j->at < (speed < 1.5f ? 2.5 : 0.2)) return;
    j->at = g_clock;
    const Vector3 at = game::coords(j->v);
    const float h = game::heading(j->v) + angle;
    TASK::TASK_VEHICLE_DRIVE_STRAIGHT_TO_POINT(j->ped, j->v, game::vec(at.x - std::sin(h) * reach, at.y + std::cos(h) * reach, at.z), pace, 2.f, 0u, FALSE);
}
void easeOff(const JobP& j, float dt, float speed) {  // still standing a second after the order: walking pace, the driver does the rest
    if (speed > 1.5f) { j->stood = j->eased = 0; return; }
    j->stood += dt;
    if (j->stood > 1.f && j->stood < 4.f) { j->eased = std::min(1.8f, std::max(j->eased, speed) + 2.f * dt); roll(j->v, j->eased); }
}
bool crashed(const JobP& j, float dt, float speed) { j->top = std::max(speed, j->top - 14.f * dt); return speed < j->top - 4.f; }  // far quicker to slow down than any brake
bool stuck(const JobP& j, float dt, float speed) { j->age += dt; j->best = std::max(j->best, speed); return j->age > 6.f && j->best < 3.f; }

// For a car nobody can be put at the wheel of: it moves the way its engine would. side: 1 steers left, -1 right, 0 straight.
void pushOn(const Vehicle& v, double seconds, float pull, float side) {
    struct P { float speed, t = 0, stuck = 0; bool done = false; };
    const auto p = std::make_shared<P>();
    p->speed = speedOf(v);
    g_settling.erase(std::remove_if(g_settling.begin(), g_settling.end(), [&](const Settling& x) { return x.v == v; }), g_settling.end());
    engine(v, true);
    effect(seconds, [v, p, pull, side](float dt) {
        p->t += dt;
        if (p->done || !game::exists(v) || !onWheels(v)) return;
        p->stuck = p->t > 0.3f && speedOf(v) < p->speed - 4.f ? p->stuck + dt : 0.f;
        if (p->stuck > 0.2f) { p->done = true; return; }
        p->speed += pull * std::clamp(p->t / 0.5f, 0.f, 1.f) * std::clamp(1.f - p->speed / 45.f, 0.f, 1.f) * dt;
        if (side != 0.f && p->t > 0.9f)
            ENTITY::SET_ENTITY_HEADING(v, wrap(game::heading(v) + side * 0.95f * std::clamp((p->t - 0.9f) / 0.5f, 0.f, 1.f) * std::clamp(p->speed / 6.f, 0.f, 1.f) * dt));
        roll(v, p->speed);
    }, [v] { if (game::exists(v) && !jobOf(v)) settle(v, Ped{}); });
}

// ---- the hacks ----
// Off, and the rest is the game's: it rolls to a stop. A driver starts the engine again at once, so it is cut five times a second, its pull
// is taken away, and it is kept where it is once it stands.
void stall(const Vehicle& v, double seconds) {
    if (const JobP j = jobOf(v)) finish(j);
    if (!stalledNow(v) && g_stalled.size() < 64) g_stalled.push_back({v, g_clock + seconds});
    engine(v, false);
}
void runStalled(float dt) {
    if ((g_stallCheck -= dt) > 0) return;
    g_stallCheck = 0.2;
    for (size_t i = g_stalled.size(); i-- > 0;) {
        const Stalled s = g_stalled[i];
        if (!game::exists(s.v)) { g_stalled.erase(g_stalled.begin() + long(i)); continue; }
        if (g_clock > s.till || s.v == game::vehicle()) { engine(s.v, true); continue; }  // it starts for you
        if (engineRuns(s.v)) engine(s.v, false);
        power(s.v, 0.f);
        const float speed = speedOf(s.v);
        if (speed > 0.02f && speed < 0.8f) roll(s.v, 0.f);
    }
}
bool surge(const Vehicle& v) {
    const JobP j = startJob(v, 12, [](const JobP& j, float dt, float speed) {
        if (speed > 1.5f) j->t += dt;
        if (j->t > 3.5f || crashed(j, dt, speed) || stuck(j, dt, speed)) return finish(j);
        power(j->v, 2.2f);
        easeOff(j, dt, speed);
        order(j, speed, 0.f, std::max(30.f, speed * 2.5f), 42.f);
    });
    if (!j) pushOn(v, 3.2, 8.5f, 0.f);
    return true;
}
// Picks up speed, then the wheel is pulled round.
bool swerve(const Vehicle& v, float side) {
    const JobP j = startJob(v, 12, [side](const JobP& j, float dt, float speed) {
        if (speed > 1.5f) j->t += dt;
        if (j->t > 4.5f || crashed(j, dt, speed) || stuck(j, dt, speed)) return finish(j);
        easeOff(j, dt, speed);
        if (j->t < 0.9f || speed < 4.f) {
            power(j->v, 1.6f);
            j->from = game::heading(j->v);
            return order(j, speed, 0.f, std::max(20.f, speed * 2.f), std::max(16.f, speed + 3.f));
        }
        power(j->v, 1.f);
        if (wrap(game::heading(j->v) - j->from) * side > 1.3f) return finish(j);
        j->turn = std::clamp(j->turn + dt / 0.5f, 0.f, 1.f);  // half a second to bring the wheel round
        order(j, speed, side * 0.9f * j->turn, std::max(7.f, speed * 0.8f), std::clamp(speed, 8.f, 16.f));
    });
    if (!j) pushOn(v, 3, 9.f, side);
    return true;
}
float side() {  // the left stick picks it
    const float held = -std::clamp(g_hands.lx + keys('A', 'D'), -1.f, 1.f);
    return held < -0.3f || (held < 0.3f && rand() % 2) ? -1.f : 1.f;
}
// ---- the alarm: lights, noise, and people who walk over to look ----
bool idle(const Ped& p) { return stranger(p, game::me()) && !yes(PED::IS_PED_RAGDOLL(p)) && !inCar(p) && !missions(p); }
void release(const Ped& p) {
    if (std::find(g_acting.begin(), g_acting.end(), p) == g_acting.end()) return;
    g_acting.erase(std::remove(g_acting.begin(), g_acting.end(), p), g_acting.end());
    if (alive(p)) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
}
void perform(const Ped& p, bool films) {
    const auto at = std::make_shared<int>(0);
    const auto t = std::make_shared<float>(0.f);
    const int health = ENTITY::GET_ENTITY_HEALTH(p);
    g_acting.push_back(p);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    effect(9 + 7 * 2, [p, at, t, films, health](float dt) {
        if (std::find(g_acting.begin(), g_acting.end(), p) == g_acting.end()) return;
        const float was = *t;
        *t += dt;
        if (int(was * 2) != int(*t * 2) && (!idle(p) || ENTITY::GET_ENTITY_HEALTH(p) < health)) return release(p);
        const int now = int(std::floor((*t - 9.f) / 7.f)) + 1;
        if (now <= *at || now > 2) return;
        *at = now;
        if (!idle(p)) return release(p);
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, util::joaat((now == 1) == films ? "stand_cellphone_camera" : "stand_armscrossed"), 8000, TRUE, 0, game::heading(p), FALSE);
    }, [p] { release(p); });
}
void blink(const Vehicle& v, double seconds) {
    const auto t = std::make_shared<float>(0.f);
    effect(seconds, [v, t](float dt) {
        *t += dt;
        if (!game::exists(v)) return;
        const BOOL on = int(*t * 5.f) % 2 == 0 ? TRUE : FALSE;
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, on, on);
        VEHICLE::SET_VEHICLE_FULLBEAM(v, on);
    }, [v] {
        if (!game::exists(v)) return;
        VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(v, FALSE, FALSE);
        VEHICLE::SET_VEHICLE_FULLBEAM(v, FALSE);
    });
}
bool alarm(const Vehicle& v) {
    g_rang.erase(std::remove_if(g_rang.begin(), g_rang.end(), [&](const Rang& r) { return !game::exists(r.v) || r.v == v; }), g_rang.end());
    g_rang.push_back({v, g_clock});
    blink(v, 20);
    VEHICLE::SET_VEHICLE_ALARM(v, TRUE);
    startAlarm(v);
    static Entity all[1024];
    const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
    const Vector3 c = game::coords(v);
    int came = 0;
    for (int i = 0; i < n && came < 4 && g_acting.size() < 24; ++i) {
        if (!game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), c);
        if (d > 25.f || d < 3.f || std::find(g_acting.begin(), g_acting.end(), all[i]) != g_acting.end() || !idle(all[i]) || !yes(PED::IS_PED_HUMAN(all[i]))) continue;
        perform(all[i], came % 2 == 0);
        TASK::TASK_GO_TO_ENTITY(all[i], v, -1, 3.f, 1.f);
        ++came;
    }
    return true;
}

// ---- remote drive ----
bool g_riding = false;  // the driver still drives; the first push or turn is yours
float g_speed = 0;      // pushed by hand, m/s
void hands(float* push, float* steer) {
    *push = std::clamp(keys('S', 'W') + g_hands.rt - g_hands.lt, -1.f, 1.f);
    *steer = std::clamp(-g_hands.lx + keys('D', 'A'), -1.f, 1.f);
}
bool remote(const Vehicle& v) {
    return startJob(v, 3600, [](const JobP& j, float dt, float speed) {
        const Vehicle v = j->v;
        if (view::g_mode != view::kDrive || view::g_ride != v) return finish(j);
        float push, steer;
        hands(&push, &steer);
        j->turn += (steer - j->turn) * std::clamp(dt * 6.f, 0.f, 1.f);
        if (push < 0) {
            j->want = 0;
            j->at = -99;
            if (speed > 1.5f && j->back == 0.f) {
                if (g_clock - j->braked > 0.4) { j->braked = g_clock; brake(j->ped, v, 700); }
                return;
            }
            j->back = std::min(4.5f, j->back + 3.f * dt);  // the game has no known order for backing up: by hand, at the pace of someone parking
            roll(v, -j->back);
            if (std::fabs(j->turn) > 0.05f) ENTITY::SET_ENTITY_HEADING(v, wrap(game::heading(v) - j->turn * j->back / 13.f * dt));
            return;
        }
        j->back = 0;
        j->braked = -99;
        if (push > 0) {
            j->want = std::max(6.f, std::min(std::max(j->want, speed) + 14.f * push * dt, std::min(42.f, speed + 14.f)));
            power(v, 1.6f);
            easeOff(j, dt, speed);
        } else {
            j->want = std::max(0.f, std::min(j->want, speed) - 2.f * dt);
            power(v, 1.f);
            if (j->want < 1.5f) {
                if (g_clock - j->rest > 1) { j->rest = g_clock; brake(j->ped, v, 1500); }
                j->at = -99;
                return;
            }
        }
        j->rest = -99;
        order(j, speed, j->turn * std::clamp(1.f - speed / 45.f, 0.3f, 0.9f), std::max(7.f, speed * 0.8f), j->want);
    }) != nullptr;
}
bool driveIt(const Vehicle& v) {
    const Vector3 at = game::coords(v);
    const float h = game::heading(v);
    if (!view::open(view::kDrive, game::vec(at.x + std::sin(h) * 7.f, at.y - std::cos(h) * 7.f, at.z + 2.8f), -0.15f, h)) return false;
    view::g_ride = v;
    g_riding = true;
    g_speed = 0;
    return true;
}
void closeView() {
    if (view::g_mode == view::kDrive) {
        if (const JobP j = jobOf(view::g_ride)) finish(j);
        else if (!g_riding && game::exists(view::g_ride)) settle(view::g_ride, Ped{});
    }
    view::close();
}
void runView(float dt) {
    using namespace view;
    if (g_mode == kNone) return;
    const Ped me = game::me();
    if (!alive(me) || me != g_frozen) return closeView();
    if (!ui::isOpen()) {
        pads::block(VH_BLOCK_KEYBOARD);
        pads::keepCameraPad(true);
        if (g_hands.hit(kB) || ui::keyPressed(VK_BACK)) return closeView();
        const float pace = g_mode == kStreet ? 0.6f : 1.f;
        g_pitch = std::clamp(g_pitch + std::clamp(g_hands.ry + keys(VK_DOWN, VK_UP), -1.f, 1.f) * 1.6f * pace * dt, -1.5f, 1.5f);
        if (g_mode == kStreet) {
            const float turn = -std::clamp(g_hands.rx + keys(VK_LEFT, VK_RIGHT), -1.f, 1.f) * 1.8f * pace * dt;
            g_yaw = wrap(g_yaw + turn);
            g_look += turn;
        }
    }
    if (g_mode == kStreet) {
        if (!cams::run(dt)) { util::notify("Signal lost"); return closeView(); }
        return place();
    }
    if (!game::exists(g_ride)) { util::notify("Signal lost"); return closeView(); }
    const bool driven = jobOf(g_ride) != nullptr;
    if (driven || g_riding) g_yaw = wrap(g_yaw + wrap(game::heading(g_ride) - g_yaw) * std::clamp(dt * 5.f, 0.f, 1.f));  // it swings round after the car
    if (!driven) {
        float push, steer;
        hands(&push, &steer);
        if (g_riding) {
            if (push != 0 || steer != 0) { g_riding = false; g_speed = 0; if (!remote(g_ride)) engine(g_ride, true); }
        } else {  // nobody can be put at the wheel: pushed by hand
            g_speed = push == 0 ? g_speed * (1.f - std::clamp(dt * 0.8f, 0.f, 1.f)) : std::clamp(g_speed + push * 16.f * dt, -10.f, 42.f);
            const float turn = steer * 1.5f * dt * std::clamp(g_speed / 8.f, -1.f, 1.f);
            if (turn != 0) { g_yaw = wrap(g_yaw + turn); ENTITY::SET_ENTITY_HEADING(g_ride, g_yaw); }
            if (onWheels(g_ride)) roll(g_ride, g_speed);
        }
    }
    const Vector3 at = game::coords(g_ride), d = way(0, g_yaw);
    g_at = game::vec(at.x - d.x * 7.f, at.y - d.y * 7.f, at.z + 2.8f);
    place();
}

// ---- what you look at, and the list over it ----
constexpr float kRange = 105.f, kNear = 65.f;
struct Target { Vehicle v; int cam = -1; Vector3 at; float dist = 0, score = 0; };  // cam: a street camera's number
std::vector<Target> g_targets;
Target g_picked;            // stays on it while you turn the list
double g_look = 0;
bool g_want = false, g_open = false;  // LB + d-pad up opens the list
int g_row = 0;
bool same(const Target& a, const Target& b) { return a.cam == b.cam && a.v == b.v; }
void findTargets();
bool aimed(Target* out) {
    for (const Target& t : g_targets) if (same(t, g_picked)) { *out = t; return true; }
    if (g_targets.empty()) return false;
    *out = g_targets.front();
    return true;
}
std::string carName(const Vehicle& v) { const std::string n = models::vehicleName(game::modelOf(v)); return n.empty() ? std::string("Car") : n; }
struct Hack { const char* name; bool (*run)(const Vehicle&); };
bool stallIt(const Vehicle& v) { if (stalledNow(v)) engine(v, true); else stall(v, 1e9); return true; }
bool swerveIt(const Vehicle& v) { return swerve(v, side()); }
bool dash(const Vehicle& v);
const Hack kHacks[] = {{"Stall", stallIt}, {"Alarm", alarm}, {"Floor It", surge}, {"Swerve", swerveIt}, {"Drive It", driveIt}, {"Dashcam", dash}};
constexpr int kHackCount = int(sizeof(kHacks) / sizeof(*kHacks));
// From a row of the menu: the car in the middle of the picture.
void onAimed(bool (*run)(const Vehicle&)) {
    if (const char* why = blocked()) return util::notify("%s", why);
    findTargets();
    for (const Target& t : g_targets)
        if (t.cam < 0) { run(t.v); return; }
    util::notify("No car there: look at one");
}
std::vector<Vehicle> around(size_t most, bool (*fits)(const Vehicle&)) {
    std::vector<Vehicle> out;
    for (const Vehicle& v : game::nearbyVehicles(kNear, 64)) if (out.size() < most && free_(v) && fits(v)) out.push_back(v);
    return out;
}
// The nearest first, the others as the wave reaches them.
void each(const std::vector<Vehicle>& list, bool (*run)(const Vehicle&), const char* none, const char* done) {
    if (const char* why = blocked()) return util::notify("%s", why);
    if (list.empty()) return util::notify("%s", none);
    const Vector3 c = game::coords(game::me());
    for (const Vehicle& v : list) effect(game::dist(game::coords(v), c) / 60.f, nullptr, [v, run] { if (free_(v)) run(v); });
    util::notify("%d %s", int(list.size()), done);
}
bool stall20(const Vehicle& v) { stall(v, 20); return true; }
void drawPanel(const Target& t) {
    if (ui::hidden()) return;
    float x, y;
    if (game::worldToScreen(t.at, &x, &y)) {  // corners round it
        const float w = ui::PX(26.f), h = ui::PY(26.f), a = ui::PX(10.f), b = ui::PY(10.f), px = ui::PX(3.f), py = ui::PY(3.f);
        for (int i = 0; i < 4; ++i) {
            const float cx = i & 1 ? x + w : x - w, cy = i & 2 ? y + h : y - h;
            ui::rect(i & 1 ? cx - a : cx, i & 2 ? cy - py : cy, a, py, ui::accent());
            ui::rect(i & 1 ? cx - px : cx, i & 2 ? cy - b : cy, px, b, ui::accent());
        }
    }
    const int n = t.cam >= 0 ? 1 : kHackCount;
    const float w = ui::PX(250.f), row = ui::PY(30.f), h = ui::PY(40.f) + row * n + ui::PY(8.f), left = 0.60f, top = 0.40f;
    ui::rect(left, top, w, h, kDark);
    ui::rect(left, top, ui::PX(3.f), h, ui::accent());
    ui::text(util::fmt("%s   %.0f m", t.cam >= 0 ? "Street Camera" : carName(t.v).c_str(), t.dist), left + ui::PX(14.f), top + ui::PY(20.f), 0.0175f, kSoft, 0);
    for (int i = 0; i < n; ++i) {
        const float at = top + ui::PY(40.f) + row * i;
        const bool on = i == g_row || n == 1;
        if (on) ui::rect(left + ui::PX(3.f), at, w - ui::PX(3.f), row, 0xFFFFFF22u);
        const char* name = t.cam >= 0 ? "Look Through It" : i == 0 && stalledNow(t.v) ? "Start Engine" : kHacks[i].name;
        ui::text(name, left + ui::PX(14.f), at + row / 2, 0.0185f, on ? kText : kSoft, 0);
    }
}
bool lookThrough(int cam);
void panelRun();
void panelTick() {
    panelRun();
}
void panelRun() {
    const bool pad = !ui::isOpen() && !ui::textInputActive() && (g_hands.now & 0x0100) && g_hands.hit(kUp) && !(ported_drive::airOn() && game::vehicle().valid()), key = !ui::isOpen() && !ui::textInputActive() && ui::keyPressed('H');
    if (!g_want || view::g_mode != view::kNone || current() || noclip::active() || freecam::active() || spooner::active()) { g_open = false; return; }
    if (pad || key) { g_open = !g_open; g_look = 0; return; }
    if (!g_open || ui::isOpen()) return;
    pads::block(VH_BLOCK_PAD_NAV | pads::kBlockMenuKeys);  // the d-pad, A and B are ours while the list is up
    if (g_hands.hit(kB) || ui::keyPressed(VK_BACK)) { g_open = false; return; }
    if (g_clock >= g_look) { g_look = g_clock + 0.15; findTargets(); }
    Target t;
    if (!aimed(&t)) { if (!ui::hidden()) bar("Look at a car", ui::accent()); return; }
    const int step = (g_hands.hit(kRight) || ui::keyPressed(VK_RIGHT)) - (g_hands.hit(kLeft) || ui::keyPressed(VK_LEFT));
    if (step) {
        int at = 0;
        const int n = int(g_targets.size());
        for (int i = 0; i < n; ++i) if (same(g_targets[size_t(i)], t)) at = i;
        g_picked = t = g_targets[size_t((at + step + n) % n)];
    }
    const int move = (g_hands.hit(kDown) || ui::keyPressed(VK_DOWN)) - (g_hands.hit(kUp) || ui::keyPressed(VK_UP));
    if (t.cam < 0) g_row = (g_row + move + kHackCount) % kHackCount;
    if (g_hands.hit(kA) || ui::keyPressed(VK_RETURN)) {
        g_picked = t;
        if (t.cam >= 0) lookThrough(t.cam);
        else if (free_(t.v)) kHacks[g_row].run(t.v);
        if (!g_open || view::g_mode != view::kNone) return;  // else the list stays, without a blink
    }
    if (game::exists(t.v) && t.cam < 0) t.at = game::coords(t.v);
    drawPanel(t);
}
}  // namespace

bool any() { return g_want || view::g_mode != view::kNone || !g_jobs.empty() || !g_effects.empty() || !g_stalled.empty() || !g_ghosts.empty(); }
void off() {  // everything as it was, at once
    if (view::g_mode != view::kNone) view::close();
    g_effects.clear();
    const std::vector<JobP> jobs = g_jobs;
    g_jobs.clear();
    for (const JobP& j : jobs) {
        if (game::exists(j->v)) power(j->v, 1.f);
        if (j->ghost || !alive(j->ped)) continue;
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(j->ped, FALSE);
        if (inCar(j->ped)) TASK::TASK_VEHICLE_DRIVE_WANDER(j->ped, j->v, 13.f, 0x104083u, FALSE);
    }
    for (const Ped& p : std::vector<Ped>(g_ghosts)) dropGhost(p);
    for (const Stalled& s : std::vector<Stalled>(g_stalled)) if (game::exists(s.v)) engine(s.v, true);
    g_stalled.clear();
    for (const Rang& r : g_rang)
        if (game::exists(r.v)) {
            VEHICLE::SET_VEHICLE_ALARM(r.v, FALSE);
            VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(r.v, FALSE, FALSE);
            VEHICLE::SET_VEHICLE_FULLBEAM(r.v, FALSE);
        }
    g_rang.clear();
    for (const Ped& p : std::vector<Ped>(g_acting)) release(p);
    g_settling.clear();
    g_targets.clear();
    g_picked = Target{};
    g_want = g_open = false;
}
void tick(double, float dt, const Ped&) {
    if (!any()) return;
    if (loading() || weatherfix::missionNow() == 1) {  // a mission keeps its own streets
        if (view::g_mode != view::kNone || !g_jobs.empty() || !g_effects.empty() || !g_stalled.empty()) { const bool want = g_want; off(); g_want = want; }
        return;
    }
    g_clock += dt;
    runView(dt);
    runEffects(dt);
    runStalled(dt);
    panelTick();
    if (view::g_mode == view::kStreet) cams::draw();
    else if (view::g_mode == view::kDrive && !ui::hidden())
        bar(util::fmt("%s    %.0f km/h    %s: Leave", carName(view::g_ride).c_str(), speedOf(view::g_ride) * 3.6f, ui::usingPad() ? ui::padButtonName(kB).c_str() : "Backspace"), ui::accent());
}
}  // namespace hacks
