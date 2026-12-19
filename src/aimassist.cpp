// Kerosene - Weapons > Aim Assist (0.12.1): your shots go to the person nearest your crosshair, inside a circle around it.
//
// From selebate's pull request #29 (github.com/selebate), which he tested in game on LarpCity: the two silent-aim modes,
// the target filters, the FOV circle and lock indicator, the head and chest aim points, the line-of-sight check on the
// few people nearest the crosshair, and the bullet mode's check that the bullet landed. Reworked on merge:
//  - on the engine (core.h + engine.h, no hook code), as bodyguards, the speedometer and Visuals are;
//  - the options are kept by Remember Options like every other page (no settings.ini keys of its own), so Turn
//    Everything Off, Forget Remembered Options, Reset Kerosene and Key Bindings treat it like the rest;
//  - who's nearest the crosshair is worked out 15 times a second and on the frame you fire (the lock just follows its
//    target in between); only the people inside the circle are checked further (dead, bodyguard, in your vehicle, the
//    filter), and only those left get a line-of-sight test (three at most). The scan of who's around runs 4 times a
//    second, keeps what it knew of each ped, and reaches past your own short list through 4 others' (#29 asked every
//    ped's list, every scan);
//  - nothing at all while the weapon in your hands isn't a gun (the circle hides too), and no lock is looked for when
//    neither the circle nor the indicator is shown, except on the frame you fire;
//  - the bullet mode checks each shot 0.15 s after it (#29 checked the next frame, before a bullet had always landed,
//    so a hit could be counted twice), keeps up to 16 shots in flight (a fast gun replaced #29's one), and a missed
//    shot made up for lowers what the next checks expect;
//  - the line-of-sight test ignores your vehicle while you're in one, counts a hit on the target's vehicle as seeing it,
//    and doesn't block every lock if the game gives no answer;
//  - "Police & Gangs" uses the ped list's real categories (police, SWAT, military, security, gangs, criminals);
//  - the log says when it starts and what a fallback did, not every shot.
// 0.14.0: shots with the menu open count (they were skipped, so it seemed to do nothing while you set it up), and the
// log says when Mode is changed.
// Not taken: "Force Native Lock-On (Pad)" (SET_PLAYER_TARGETING_MODE changes the game's own targeting setting, with no
// way back from the menu, and its arguments aren't confirmed for GTA VI).
#include "core.h"
#include "engine.h"

#include <algorithm>
#include <cmath>
#include <vector>

extern "C" int nocatAll(int kind, engine::Handle* out, int cap);  // pools.cpp: everyone loaded
namespace nocat {  // aimcam.cpp: the game's camera and your aim button
bool aiming();
void lookAt(float heading, float pitch);  // radians, in the world
float cameraPitch();
float cameraHeading();
engine::Vec3 velocity(const engine::Handle& h);
bool loaded(const engine::Handle& h);
bool lead(const engine::Handle& h);  // Jason or Lucia
bool bone(const engine::Handle& h, int tag, const engine::Vec3& origin, engine::Vec3* out);
void line(float x0, float y0, float x1, float y1, float pixels, uint32_t colour);  // pixels on a 1080p screen
float frameTime(float wall);
float lookInput();  // how hard you're moving the camera yourself, 0 to 1
void pullTrigger();
bool keyHeld(int choice);
float kindSpeed(uint32_t weapon);
namespace predict {  // aimpredict.cpp: where they'll be
void sample(uint64_t a, uint64_t b, float dt, engine::Vec3 pos, const engine::Vec3* said, float mostAcc);
bool motion(uint64_t a, uint64_t b, engine::Vec3* vel, engine::Vec3* acc);
void forget();
engine::Vec3 lead(uint64_t a, uint64_t b, engine::Vec3 from, engine::Vec3 at, float speed, float delay, float drop, float strength, float* time);
float catalogSpeed(uint32_t weapon);
void landed(float should, float took, float frame);
int measured(float* scale, int* shots);
float share(int smooth, float dt);
float turn(float off, float moved, float part, float dead);
float passes(engine::Vec3 from, engine::Vec3 dir, engine::Vec3 a, engine::Vec3 b, float* along);
float wander(double now, uint32_t seed, int which);
}
}
namespace aimassist {
namespace {
using engine::Handle;
using engine::Vec3;
namespace eng = engine;

enum Mode { kOff, kBullet, kMagic, kCamera, kRage, kDirect };
enum Filter { kHostile, kHostileLawGangs, kAll };
constexpr int kMaxCandidates = 128, kMaxProbes = 3, kMaxInFlight = 16;
constexpr float kHeadUp = 0.62f, kChestUp = 0.22f;  // above the ped's origin (Visuals' proportions)
constexpr double kScanEvery = 0.25, kSelectEvery = 1.0 / 15.0, kShotGap = 0.05, kBulletCheck = 0.15, kForgetRejected = 5.0;

int g_mode = kOff, g_part = 0, g_filter = kAll, g_fov = 30, g_maxDist = 100, g_damage = 100;
bool g_instant = false, g_endless = false;
bool g_los = false, g_showFov = true, g_showLock = true;
// nocat.menu's additions
int g_first = 0, g_smooth = 4, g_autoGap = 120;
bool g_onlyAiming = true, g_sticky = true, g_auto = false, g_drivers = true;
int g_ringColour = 0, g_ringThick = 2, g_key = 0;
int g_predict = 0, g_strength = 100, g_bulletSpeed = 700;  // Aim Prediction: 0 off, 1 automatic, 2 your own numbers
bool g_showLead = false, g_drop = false;
int g_smoothUp = 0, g_switchWait = 150, g_behind = 500, g_reaction = 150;
bool g_human = false, g_yield = true;
bool g_trigger = false;
int g_triggerWait = 50, g_triggerGap = 120, g_triggerHow = 0;
// The hitboxes: the game's bones, and how far above the ped's middle each is when the bone can't be read.
enum Box { kHead, kNeck, kChest, kStomach, kArms, kLegs, kBoxes };
bool g_box[kBoxes] = {true, true, true, true, false, false};
struct Bone { int box; const char* name; float up; int tag = 0; };
Bone kBones[] = {{kHead, "skel_head", 0.66f}, {kNeck, "skel_neck0", 0.50f}, {kChest, "skel_spine3", 0.30f}, {kStomach, "skel_pelvis", 0.02f},
                 {kArms, "skel_l_upperarm", 0.30f}, {kArms, "skel_r_upperarm", 0.30f}, {kArms, "skel_l_forearm", 0.10f}, {kArms, "skel_r_forearm", 0.10f},
                 {kLegs, "skel_l_thigh", -0.10f}, {kLegs, "skel_r_thigh", -0.10f}, {kLegs, "skel_l_calf", -0.50f}, {kLegs, "skel_r_calf", -0.50f}};
Vec3 bonePoint(const Handle& ped, const Vec3& origin, Bone& b) {
    if (!b.tag) b.tag = int(util::joaat(b.name));
    Vec3 p;
    if (!nocat::bone(ped, b.tag, origin, &p)) p = Vec3{origin.x, origin.y, origin.z + b.up};
    return p;
}
int g_hitBox = kHead;  // the part the last shot was at
uint32_t g_dice = 1;  // Random: one part for each person, the same until they're down
bool allowed(const Handle& ped, int box) {
    if (g_mode == kMagic || g_mode == kRage) return box == kHead;
    if (g_part == kBoxes + 1) return box == int(((uint32_t(ped.a ^ (ped.a >> 32)) * 2654435761u ^ g_dice * 40503u) >> 8) % uint32_t(kBoxes));
    if (g_part) return box == g_part - 1;
    for (bool b : g_box) if (b) return g_box[box];
    return box == kChest;  // nothing picked
}
constexpr int kBoneCount = int(sizeof(kBones) / sizeof(kBones[0]));
struct Spot { int bone = -1; Vec3 at; float sx = 0, sy = 0, radius = 0, order = 0; };
// The parts of someone that may be aimed at and are on screen, the one nearest the crosshair first. held: the part aimed at
// now, kept unless another is clearly nearer, so the aim doesn't flicker between two.
int partsOf(const Handle& ped, int held, Spot* out) {
    const Vec3 origin = eng::entity::position(ped);
    const float aspect = ui::winAspect();
    int n = 0;
    for (int i = 0; i < kBoneCount; ++i) {
        if (!allowed(ped, kBones[i].box)) continue;
        Spot s;
        s.bone = i;
        s.at = bonePoint(ped, origin, kBones[i]);
        if (!eng::screen::project(s.at, &s.sx, &s.sy)) continue;
        s.radius = std::hypot((s.sx - 0.5f) * aspect, s.sy - 0.5f);
        s.order = i == held ? s.radius * 0.7f - 0.004f : s.radius;
        out[n++] = s;
    }
    std::sort(out, out + n, [](const Spot& a, const Spot& b) { return a.order < b.order; });
    return n;
}

// Magic Bullet has its own rules, whatever the page says: the whole screen, far away, walls don't count.
bool walls() { return g_los || g_mode == kCamera; }
float circle() { return g_mode == kMagic ? 1.2f : float(g_fov) * 0.01f; }
float farthest() { return g_endless || g_mode == kRage ? 1e5f : g_mode == kMagic ? std::max(400.f, float(g_maxDist)) : float(g_maxDist); }

struct Candidate {
    Handle ped;
    uint64_t model = 0;
    bool lawOrGang = false;
    bool fit = false;   // may be shot at, as of the last scan
    int down = 0;       // scans in a row they've been on the ground, out of it
    double hidden = 0;  // behind something: others are tried until then
};
struct Lock {
    Handle ped;
    uint64_t model = 0;
    bool lawOrGang = false;
    Vec3 aim;
    float sx = 0, sy = 0, distance = 0, radius = 0;
    int bone = -1;      // which of kBones
    bool seen = true;   // false: behind something, kept for a moment
    Handle mover;       // what carries them: their vehicle, or themselves
    bool rides = false, limp = false;
    Vec3 soft;          // the part, from the middle of them, without the shake of the animation
    bool hasSoft = false;
    Vec3 lead;          // where a bullet would meet them
    float leadTime = 0;
};
struct Shot {
    Handle target;
    uint32_t weapon = 0;
    int hpBefore = 0, damage = 0;
    Vec3 dir;
    double due = 0;
};

std::vector<Candidate> g_candidates;
std::vector<Handle> g_rejected;  // not people (animals): skipped by the scan until kForgetRejected
Lock g_lock;
std::vector<Shot> g_inFlight;
double g_switchAt = 0, g_readyAt = 0, g_seenAt = 0;
Handle g_wasOn;  // who the last lock was on
uint32_t g_seed = 1;
double g_nextScan = 0, g_nextSelect = 0, g_nextShot = 0, g_nextMissLog = 0, g_nextFallbackLog = 0, g_forgetAt = 0;
uint32_t g_weapon = 0;
bool g_armed = false, g_probeWarned = false, g_logged = false;

std::vector<Handle> g_pool;  // everyone loaded, looked through a few at a time
std::vector<std::pair<float, Candidate>> g_fresh;
size_t g_poolAt = 0;
bool g_scanning = false;
std::vector<Handle> g_near;  // Triggerbot: who the crosshair is close to
void clearTracking() {
    g_lock = {};
    g_inFlight.clear();
    g_candidates.clear();
    g_rejected.clear();
    g_pool.clear();
    g_fresh.clear();
    g_near.clear();
    g_poolAt = 0;
    g_scanning = false;
    g_wasOn = {};
    g_switchAt = g_readyAt = g_seenAt = 0;
    nocat::predict::forget();
    g_nextScan = g_nextSelect = g_nextShot = 0;
    g_armed = false;
    g_weapon = 0;
}

bool lawOrGangCategory(const std::string& c) {
    for (const char* k : {"Police & Law", "SWAT & Tactical", "Military & Coast Guard", "Security & Guards", "Gangs",
                          "Criminals & Prisoners"})
        if (c == k) return true;
    return false;
}

// Dead, or on the ground and done for (hurt badly, not just tripped).
bool finished(const Handle& p) {
    return eng::ped::isKilled(p) || eng::ped::isDown(p);
}
// Whether someone may be shot at: there, not down, not yours, and what Who asks for.
bool fits(const Handle& p, bool lawOrGang, Handle me, Handle myVeh) {
    if (!eng::entity::exists(p) || !nocat::loaded(p) || finished(p) || bodyguards::isBodyguard(p)) return false;  // killed: the game doesn't always call it dead
    if ((!g_drivers || myVeh.valid()) && eng::ped::inAnyVehicle(p) && (!g_drivers || eng::ped::vehicleUsing(p) == myVeh)) return false;
    return g_filter == kAll || (g_filter == kHostileLawGangs && lawOrGang) || eng::ped::inCombatWith(p, me);
}
// Who's around: everyone loaded is looked through a few each frame, 4 times a second in all (once while you aren't aiming). What
// doesn't change about a ped (its model, category, being a person) is kept from the last scan.
void scan(double now, Handle me, bool busy) {
    static double s_held = 0;
    if (now >= s_held || !g_weapon) {
        s_held = now + 0.2;
        g_weapon = eng::weapon::held(me);
        g_armed = eng::weapon::isGun(g_weapon);
    }
    if (!g_armed) {
        g_candidates.clear();
        g_scanning = false;
        g_nextScan = 0;
        return;
    }
    static bool s_busy = false;
    static int s_skip = 0;
    if (busy && !s_busy) g_nextScan = std::min(g_nextScan, now);  // you've just started to aim
    s_busy = busy;
    if (!g_scanning) {
        if (now < g_nextScan) return;
        g_nextScan = now + (busy ? kScanEvery : 1.0);
        if (now >= g_forgetAt) {
            g_rejected.clear();
            g_forgetAt = now + kForgetRejected;
        }
        g_pool.resize(1024);
        g_pool.resize(size_t(std::clamp(nocatAll(0, g_pool.data(), 1024), 0, 1024)));
        g_fresh.clear();
        g_poolAt = 0;
        g_scanning = true;
        return;
    }
    if (busy && now >= g_nextSelect && s_skip++ < 2) return;  // this frame already has a full look to do
    s_skip = 0;
    const Handle story = eng::world::storyCharacter(), myVeh = eng::ped::inAnyVehicle(me) ? eng::world::playerVehicle() : Handle{};
    const Vec3 origin = eng::entity::position(me);
    const float reach = farthest() + 15.f;
    int closer = 0;
    for (int i = 0; i < 64 && closer < (g_candidates.empty() ? 40 : 8) && g_poolAt < g_pool.size(); ++i) {
        const Handle p = g_pool[g_poolAt++];
        if (!p.valid() || p == me || p == story || std::find(g_rejected.begin(), g_rejected.end(), p) != g_rejected.end()) continue;
        const float d = eng::dist(eng::entity::position(p), origin);
        if (!(d <= reach)) continue;
        ++closer;
        Candidate c;
        const auto old = std::find_if(g_candidates.begin(), g_candidates.end(), [&](const Candidate& x) { return x.ped == p; });
        if (old != g_candidates.end()) {
            c = *old;
        } else {
            c.ped = p;
            c.model = eng::entity::model(p);
            const models::Model* m = models::find(models::PEDS, c.model);
            if (!eng::ped::isHuman(p) || nocat::lead(p) || (m && m->category.rfind("Animals", 0) == 0)) {
                if (g_rejected.size() < 128) g_rejected.push_back(p);
                continue;
            }
            c.lawOrGang = m && lawOrGangCategory(m->category);
        }
        c.fit = fits(p, c.lawOrGang, me, myVeh);
        c.down = c.fit && eng::ped::isDown(p) ? c.down + 1 : 0;  // hurt and on the ground for over a second: out of the fight, until they get up
        if (c.down >= 2) c.fit = false, c.down = 1;
        g_fresh.push_back({d, c});
    }
    if (g_poolAt < g_pool.size()) return;
    std::sort(g_fresh.begin(), g_fresh.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Candidate> found;
    for (const auto& f : g_fresh) if (int(found.size()) < kMaxCandidates) found.push_back(f.second);
    for (Candidate& f : found) for (const Candidate& c : g_candidates) if (c.ped == f.ped) f.hidden = c.hidden;
    g_candidates.swap(found);
    g_scanning = false;
}

bool visible(const Lock& t, Vec3 cam, Handle ignore) {
    Vec3 at;
    Handle hit;
    switch (eng::world::probe(cam, t.aim, ignore, &at, &hit)) {
    case eng::world::Probe::Clear:
        return true;
    case eng::world::Probe::Hit:
        return hit == t.ped || eng::dist(at, t.aim) <= 0.28f ||
               (hit.valid() && eng::ped::inAnyVehicle(t.ped) && eng::ped::vehicleUsing(t.ped) == hit);
    default:
        if (!g_probeWarned) {
            g_probeWarned = true;
            util::log("aim assist: the game gave no line-of-sight answer; targets aren't checked for walls");
        }
        return true;
    }
}

// The part of someone to aim at: inside the circle and, with Check Walls, one you can see. 0: none. 1: found. 2: all hidden.
int aimSpot(const Handle& ped, float d, int held, Vec3 cam, Handle ignore, int* probes, Lock* out) {
    Spot spots[kBoneCount];
    const int n = partsOf(ped, held, spots);
    int tried = 0;
    Lock first;
    for (int i = 0; i < n; ++i) {
        if (!(spots[i].radius <= circle())) continue;
        out->aim = spots[i].at;
        out->sx = spots[i].sx;
        out->sy = spots[i].sy;
        out->radius = spots[i].radius;
        out->bone = spots[i].bone;
        out->distance = d;
        if (!walls()) return 1;
        if (tried >= kMaxProbes || *probes <= 0) break;
        if (!tried++) first = *out;
        --*probes;
        if (visible(*out, cam, ignore)) return 1;
    }
    if (!tried) return 0;
    *out = first;  // hidden: the part nearest the crosshair
    return 2;
}

// Who to aim at: the one you're on already (Keep Target), else the best of those in the circle. pulled: you fired yourself, so
// Switch Delay doesn't hold it back.
Lock select(double now, Handle me, Vec3 cam, bool pulled) {
    if (!g_armed) return {};
    const Vec3 origin = eng::entity::position(me);
    const Handle myVeh = eng::ped::inAnyVehicle(me) ? eng::world::playerVehicle() : Handle{}, ignore = myVeh.valid() ? myVeh : me;
    int probes = kMaxProbes * 2;
    Lock was = g_lock;
    if (was.ped.valid()) {
        const auto c = std::find_if(g_candidates.begin(), g_candidates.end(), [&](const Candidate& x) { return x.ped == was.ped; });
        const bool out = c != g_candidates.end() && !c->fit;
        if (out || !fits(was.ped, was.lawOrGang, me, myVeh)) {
            if (out || !eng::entity::exists(was.ped) || eng::ped::isKilled(was.ped)) g_switchAt = now + g_switchWait / 1000.0, ++g_dice;
            was = {};
        }
    }
    if (g_sticky && (g_mode == kCamera || g_auto) && was.ped.valid()) {
        const float d = eng::dist(eng::entity::position(was.ped), origin);
        const int got = d <= farthest() ? aimSpot(was.ped, d, was.bone, cam, ignore, &probes, &was) : 0;
        was.seen = got == 1;
        if (got == 1) g_seenAt = now;
        if (got == 1 || (got == 2 && now < g_seenAt + g_behind / 1000.0)) return was;
        if (got == 2) ++g_dice;  // Random: another part of them may be in sight
    }
    if ((now < g_switchAt && !pulled) || g_candidates.empty()) return {};
    struct Rank { Candidate* c; float d, order; };
    Rank in[kMaxCandidates];
    int n = 0;
    const float aspect = ui::winAspect(), yaw = nocat::cameraHeading(), fx = -std::sin(yaw), fy = std::cos(yaw);
    const bool level = std::fabs(nocat::cameraPitch()) < 0.9f;
    for (Candidate& c : g_candidates) {
        if (!c.fit || now < c.hidden) continue;
        const Vec3 o = eng::entity::position(c.ped);  // one gone since the scan reads as far away
        const float d = eng::dist(o, origin);
        if (!(d <= farthest())) continue;
        if (d > 4.f && level && (o.x - cam.x) * fx + (o.y - cam.y) * fy < 0.f) continue;  // behind the camera
        float sx, sy;
        if (!eng::screen::project({o.x, o.y, o.z + 0.2f}, &sx, &sy)) continue;
        const float r = std::hypot((sx - 0.5f) * aspect, sy - 0.5f), body = std::min(0.5f, 1.2f / std::max(1.f, d));
        if (r > circle() + body) continue;
        in[n++] = {&c, d, g_first == 1 ? d : g_first == 2 ? float(eng::entity::health(c.ped)) * 10.f + r : r};
    }
    const int best = std::min(n, 6);  // only these are looked at part by part
    std::partial_sort(in, in + best, in + n, [](const Rank& a, const Rank& b) { return a.order < b.order; });
    Lock found;
    for (int i = 0; i < best && probes > 0; ++i) {
        Candidate& c = *in[i].c;
        if (found.ped.valid() && in[i].order > found.radius + 1.2f / std::max(1.f, in[i].d)) break;  // no part of them can be nearer
        if (!fits(c.ped, c.lawOrGang, me, myVeh)) { c.fit = false; continue; }
        Lock l;
        l.ped = c.ped;
        l.model = c.model;
        l.lawOrGang = c.lawOrGang;
        const int got = aimSpot(c.ped, in[i].d, -1, cam, ignore, &probes, &l);
        if (got == 2) c.hidden = now + 0.3;  // the next ones get their turn
        if (got != 1) continue;
        if (g_first) { found = l; break; }
        if (!found.ped.valid() || l.radius < found.radius) found = l;
    }
    if (found.ped.valid()) g_seenAt = now;
    else if (n) ++g_dice;
    return found;
}

// Between full looks (15 a second) the lock just follows the same part: false once it leaves the circle or your reach.
bool follow(Handle me) {
    if (g_lock.bone < 0 || !eng::entity::exists(g_lock.ped) || finished(g_lock.ped)) return false;
    const Vec3 origin = eng::entity::position(g_lock.ped);
    const float d = eng::dist(origin, eng::entity::position(me));
    if (!(d <= farthest())) return false;
    const Vec3 pos = bonePoint(g_lock.ped, origin, kBones[g_lock.bone]);
    float sx, sy;
    if (!eng::screen::project(pos, &sx, &sy)) return false;
    const float r = std::hypot((sx - 0.5f) * ui::winAspect(), sy - 0.5f);
    if (!(r <= circle())) return false;
    g_lock.aim = pos;
    g_lock.sx = sx;
    g_lock.sy = sy;
    g_lock.distance = d;
    g_lock.radius = r;
    return true;
}

void hit(Handle me, const Shot& s, int hp, bool fallback) {
    const int next = hp > s.damage ? hp - s.damage : 0;
    eng::entity::setHealthBy(s.target, next, me);
    if (next == 0) {
        eng::entity::push(s.target, Vec3{s.dir.x * 6.f, s.dir.y * 6.f, s.dir.z * 2.f + 1.5f});
        if (g_lock.ped == s.target) g_lock = {}, g_switchAt = util::now() + g_switchWait / 1000.0, ++g_dice;
    }
    if (!fallback) return;
    // Shots still in flight at this target expect its health from before this one: lower them by what it took.
    for (Shot& o : g_inFlight)
        if (o.target == s.target) o.hpBefore -= hp - next;
    const double now = util::now();
    if (now >= g_nextFallbackLog) {
        g_nextFallbackLog = now + 5.0;
        util::log("aim assist: a bullet (weapon %08X) didn't hurt its target; %d health taken instead (%d -> %d)",
                  s.weapon, hp - next, hp, next);
    }
}

// Bullets fired kBulletCheck ago: one that didn't hurt its target is made up for.
void settle(double now, Handle me) {
    for (size_t i = 0; i < g_inFlight.size();) {
        if (now < g_inFlight[i].due) {
            ++i;
            continue;
        }
        const Shot s = g_inFlight[i];
        g_inFlight.erase(g_inFlight.begin() + long(i));
        if (!eng::entity::exists(s.target) || eng::ped::isKilled(s.target)) continue;
        const int hp = eng::entity::health(s.target);
        if (hp < s.hpBefore) continue;  // it landed
        hit(me, s, hp, true);
    }
}

void fire(double now, Handle me, Vec3 cam, const Lock& lock, int box) {
    g_nextShot = now + kShotGap;
    if (!lock.ped.valid()) {
        if (now >= g_nextMissLog) {
            g_nextMissLog = now + 10.0;
            util::log("aim assist: a shot with nobody locked (%d people around, filter %d, circle %d%%, line of sight %s)",
                      int(g_candidates.size()), g_filter, g_fov, g_los ? "on" : "off");
        }
        return;
    }
    g_hitBox = box;
    const Vec3 to = lock.aim;
    const float len = eng::dist(cam, to);
    Vec3 dir{0, 1, 0};
    if (len > 0.001f && std::isfinite(len)) dir = Vec3{(to.x - cam.x) / len, (to.y - cam.y) / len, (to.z - cam.z) / len};
    const Shot s{lock.ped, g_weapon, eng::entity::health(lock.ped), g_mode == kMagic || g_mode == kRage ? 5000 : box == kHead ? g_damage * 2 : g_damage, dir, now + kBulletCheck};
    if (!g_logged) {
        g_logged = true;
        util::log("aim assist: first shot this session (%s, weapon %08X, %.0f m)",
                  g_mode == kDirect ? "direct hit" : g_mode == kMagic ? "magic bullet" : "bullet", g_weapon, lock.distance);
    }
    if (g_mode == kDirect || g_instant) {
        hit(me, s, s.hpBefore, false);
        return;
    }
    // From just before the aim point to just past it, so the bullet crosses the target's body.
    const Vec3 from{to.x - dir.x * 0.60f, to.y - dir.y * 0.60f, to.z - dir.z * 0.60f};
    const Vec3 through{to.x + dir.x * 1.20f, to.y + dir.y * 1.20f, to.z + dir.z * 1.20f};
    eng::weapon::fireBullet(from, through, s.damage, g_weapon, me);
    if (int(g_inFlight.size()) < kMaxInFlight) g_inFlight.push_back(s);
}

void dot(float x, float y, float w, float h, uint32_t colour) { ui::rect(x - w * 0.5f, y - h * 0.5f, w, h, colour); }

void drawRing(float aspect) {
    constexpr float kTau = 6.2831853f;
    const float radius = float(g_fov) * 0.01f;
    static const uint32_t kRing[] = {0xB38CFF00u, 0xFFFFFF00u, 0xFF4B4B00u, 0x4BE38A00u, 0x4BA3FF00u, 0xFFD84B00u};
    const uint32_t colour = kRing[std::clamp(g_ringColour, 0, 5)] | (g_lock.ped.valid() ? 0xFFu : 0xB0u);
    const int segments = std::clamp(int(radius * 160.f), 32, 72);
    const float step = kTau / float(segments), c = std::cos(step), s = std::sin(step);
    float x = radius, y = 0;
    for (int i = 0; i < segments; ++i) {  // a solid line, however big the circle is
        const float nx = x * c - y * s, ny = x * s + y * c;
        if (std::fabs(y) < 0.5f || std::fabs(ny) < 0.5f)  // not what's off the screen
            nocat::line(0.5f + x / aspect, 0.5f + y, 0.5f + nx / aspect, 0.5f + ny, float(g_ringThick), colour);
        x = nx;
        y = ny;
    }
}

void drawLock(float aspect) {
    const float x = g_lock.sx, y = g_lock.sy;
    const float half = std::max(ui::PY(4.f), 0.0045f), side = half * 2.f;
    const float stroke = std::max(ui::PY(1.f), 0.0012f);
    if (g_lock.radius > half * 1.5f) {  // a dotted line from the crosshair to the box
        const float end = 1.f - half * 1.5f / g_lock.radius;
        for (int i = 1; i <= 12; ++i) {
            const float t = end * float(i) / 13.f;
            dot(0.5f + (x - 0.5f) * t, 0.5f + (y - 0.5f) * t, stroke / aspect, stroke, 0xB38CFF78u);
        }
    }
    const uint32_t colour = 0xB38CFFE8u;
    const float left = x - half / aspect, top = y - half;
    ui::rect(left, top, side / aspect, stroke, colour);
    ui::rect(left, top + side - stroke, side / aspect, stroke, colour);
    ui::rect(left, top + stroke, stroke / aspect, side - 2.f * stroke, colour);
    ui::rect(left + (side - stroke) / aspect, top + stroke, stroke / aspect, side - 2.f * stroke, colour);
}

// How fast the bullets of the gun in your hands fly, m/s. 0: they hit at once.
float gunSpeed() {  // as the game's weapon info has it
    static uint32_t s_gun = 0;
    static float s_speed = 0;
    if (s_gun != g_weapon) {
        s_gun = g_weapon;
        s_speed = nocat::predict::catalogSpeed(g_weapon);
        if (!(s_speed > 0.f)) s_speed = nocat::kindSpeed(g_weapon);
    }
    return s_speed > 0.f ? s_speed : 700.f;
}
float bulletSpeed() {
    if (g_predict == 2) return float(g_bulletSpeed);
    float scale = 1.f;
    return nocat::predict::measured(&scale, nullptr) == 2 ? 0.f : gunSpeed() / scale;
}
std::string speedText() {
    if (!g_armed) return i18n::tr("Take out a gun");
    const float v = bulletSpeed();
    if (g_predict == 2) return v > 0.f ? util::fmt("%.0f m/s", v) : i18n::tr("Hits at once");
    int shots = 0;
    const int known = nocat::predict::measured(nullptr, &shots);
    if (known == 2) return i18n::tr("Hits at once (measured)");
    return known ? util::fmt(i18n::tr("%.0f m/s (measured)").c_str(), v) : util::fmt(i18n::tr("%.0f m/s (game data, %d hits timed)").c_str(), v, shots);
}
int g_fired = 0;  // automatic shots, for the test

// Where they're going: one look a frame at them and at you, each with whatever carries them. Then Lock-On's turn.
void track(Handle me, float wall) {
    Lock& l = g_lock;
    const float dt = nocat::frameTime(wall);
    static double s_look = 0;
    static Handle s_mine, s_on;
    const double now = util::now();
    if (now >= s_look || l.ped != s_on || !l.mover.valid()) {
        s_look = now + 0.1;
        s_on = l.ped;
        l.rides = eng::ped::inAnyVehicle(l.ped);
        l.mover = l.rides ? eng::ped::vehicleUsing(l.ped) : l.ped;
        if (!l.mover.valid()) l.mover = l.ped, l.rides = false;
        l.limp = !l.rides && eng::ped::isRagdoll(l.ped);
        s_mine = eng::ped::inAnyVehicle(me) ? eng::world::playerVehicle() : me;
        if (!s_mine.valid()) s_mine = me;
    }
    const Vec3 middle = eng::entity::position(l.ped), at = l.rides ? eng::entity::position(l.mover) : middle, said = nocat::velocity(l.mover);
    nocat::predict::sample(l.mover.a, l.mover.b, dt, at, &said, l.limp ? 0.f : l.rides ? 14.f : 10.f);  // a falling body isn't turning
    if (s_mine != l.mover) {
        const Vec3 mine = nocat::velocity(s_mine);
        nocat::predict::sample(s_mine.a, s_mine.b, dt, eng::entity::position(s_mine), &mine, 0.f);
    }
    // the part they're hit on, from the middle of them, without the shake of the walk
    const Vec3 off{l.aim.x - middle.x, l.aim.y - middle.y, l.aim.z - middle.z};
    const float k = !l.hasSoft || g_mode != kCamera ? 1.f : 1.f - std::exp(-wall / 0.05f);
    l.soft = Vec3{l.soft.x + (off.x - l.soft.x) * k, l.soft.y + (off.y - l.soft.y) * k, l.soft.z + (off.z - l.soft.z) * k};
    l.hasSoft = true;
    const Vec3 aim{middle.x + l.soft.x, middle.y + l.soft.y, middle.z + l.soft.z};
    l.lead = aim;
    l.leadTime = 0;
    if (g_predict) {
        Vec3 from = eng::entity::position(me), v;
        if (nocat::predict::motion(s_mine.a, s_mine.b, &v, nullptr)) from = Vec3{from.x + v.x * dt, from.y + v.y * dt, from.z + v.z * dt};
        // a frame passes before the turned camera fires
        l.lead = nocat::predict::lead(l.mover.a, l.mover.b, from, aim, bulletSpeed(), dt, g_drop ? 9.81f : 0.f, float(g_strength) / 100.f, &l.leadTime);
    }
    if (g_mode != kCamera) return;
    static float s_ease = 1.f;
    const float want = 1.f - 0.85f * (g_yield ? nocat::lookInput() : 0.f);
    s_ease += (want - s_ease) * (want < s_ease ? 1.f : 1.f - std::exp(-wall / 0.15f));  // lets go at once, takes over gently
    if (now < g_readyAt) return;
    const Vec3 cam = eng::screen::gameplayCameraPosition();
    Vec3 to = l.lead;
    const float dx = to.x - cam.x, dy = to.y - cam.y, flat = std::sqrt(dx * dx + dy * dy);
    if (flat <= 0.5f) return;
    if (g_human) {  // a few centimetres off at most, more far away
        const float most = 0.05f + flat * 0.0008f, side = nocat::predict::wander(now, g_seed, 0) * most;
        to = Vec3{to.x - dy / flat * side, to.y + dx / flat * side, to.z + nocat::predict::wander(now, g_seed, 1) * most};
    }
    const float tau = 6.2831853f, heading = std::atan2(-(to.x - cam.x), to.y - cam.y), rise = std::atan2(to.z - cam.z, flat);
    // how far that place moved since the last frame, seen from you
    Vec3 his, own;
    float movedYaw = 0, movedPitch = 0;
    if (nocat::predict::motion(l.mover.a, l.mover.b, &his, nullptr)) {
        nocat::predict::motion(s_mine.a, s_mine.b, &own, nullptr);
        const Vec3 b{to.x - cam.x - (his.x - own.x) * dt, to.y - cam.y - (his.y - own.y) * dt, to.z - cam.z - (his.z - own.z) * dt};
        const float bf = std::sqrt(b.x * b.x + b.y * b.y);
        if (bf > 0.5f) {
            movedYaw = std::remainder(heading - std::atan2(-b.x, b.y), tau);
            movedPitch = rise - std::atan2(b.z, bf);
        }
    }
    const float from = nocat::cameraHeading(), tilt = nocat::cameraPitch(), dead = std::clamp(0.015f / flat, 0.0001f, 0.0015f);  // 1.5 cm on them: close enough
    const float yaw = nocat::predict::turn(std::remainder(heading - from, tau), movedYaw, nocat::predict::share(g_smooth, wall), dead) * s_ease;
    const float pitch = nocat::predict::turn(rise - tilt, movedPitch, nocat::predict::share(g_smoothUp ? g_smoothUp : g_smooth, wall), dead) * s_ease;
    if (std::fabs(yaw) > 1e-6f || std::fabs(pitch) > 1e-6f) nocat::lookAt(from + yaw, std::clamp(tilt + pitch, -1.5f, 1.5f));
}

// The parts as thick lines between bones, to tell whether the crosshair is really on someone.
struct Limb { int box; const char *a, *b; float upA, upB, thick; int tagA = 0, tagB = 0; };
Limb kLimbs[] = {{kHead, "skel_neck0", "skel_head", 0.50f, 0.66f, 0.11f}, {kNeck, "skel_neck0", "skel_head", 0.50f, 0.66f, 0.07f},
                 {kChest, "skel_spine3", "skel_neck0", 0.30f, 0.50f, 0.17f}, {kStomach, "skel_pelvis", "skel_spine3", 0.02f, 0.30f, 0.16f},
                 {kArms, "skel_l_upperarm", "skel_l_forearm", 0.30f, 0.10f, 0.07f}, {kArms, "skel_r_upperarm", "skel_r_forearm", 0.30f, 0.10f, 0.07f},
                 {kArms, "skel_l_forearm", "skel_l_hand", 0.10f, -0.05f, 0.06f}, {kArms, "skel_r_forearm", "skel_r_hand", 0.10f, -0.05f, 0.06f},
                 {kLegs, "skel_l_thigh", "skel_l_calf", -0.10f, -0.50f, 0.09f}, {kLegs, "skel_r_thigh", "skel_r_calf", -0.10f, -0.50f, 0.09f},
                 {kLegs, "skel_l_calf", "skel_l_foot", -0.50f, -0.90f, 0.07f}, {kLegs, "skel_r_calf", "skel_r_foot", -0.50f, -0.90f, 0.07f}};
// Which part of someone the crosshair is on (kBoxes: none), and where. ahead: how far they'll have moved when your bullet gets there.
int crosshairOn(const Handle& ped, Vec3 cam, Vec3 dir, Vec3 ahead, Vec3* at) {
    const Vec3 o = eng::entity::position(ped), mid{o.x + ahead.x, o.y + ahead.y, o.z + ahead.z};
    float along;
    if (nocat::predict::passes(cam, dir, {mid.x, mid.y, mid.z - 0.9f}, {mid.x, mid.y, mid.z + 0.8f}, &along) > 1.1f) return kBoxes;
    int box = kBoxes;
    float first = 1e9f;
    for (Limb& l : kLimbs) {
        if (!allowed(ped, l.box)) continue;
        if (!l.tagA) l.tagA = int(util::joaat(l.a)), l.tagB = int(util::joaat(l.b));
        Vec3 a, b;
        const bool hasA = nocat::bone(ped, l.tagA, o, &a), hasB = nocat::bone(ped, l.tagB, o, &b);
        if (!hasA) a = hasB ? b : Vec3{o.x, o.y, o.z + l.upA};
        if (!hasB) b = hasA ? a : Vec3{o.x, o.y, o.z + l.upB};
        if (l.box == kHead) {  // from the bone half as far on again: the middle of the skull is above it
            const Vec3 h{b.x + (b.x - a.x) * 0.5f, b.y + (b.y - a.y) * 0.5f, b.z + (b.z - a.z) * 0.5f};
            a = b;
            b = h;
        }
        a = Vec3{a.x + ahead.x, a.y + ahead.y, a.z + ahead.z};
        b = Vec3{b.x + ahead.x, b.y + ahead.y, b.z + ahead.z};
        if (nocat::predict::passes(cam, dir, a, b, &along) > l.thick || along - l.thick >= first) continue;
        first = along - l.thick;
        box = l.box;
        *at = Vec3{cam.x + dir.x * along, cam.y + dir.y * along, cam.z + dir.z * along};
    }
    return box;
}
Vec3 crosshairLine() {
    const float yaw = nocat::cameraHeading(), pitch = nocat::cameraPitch();
    return {-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch)};
}
Vec3 leadOff() {  // how far ahead of the aimed part the lock aims
    return g_lock.hasSoft && g_lock.leadTime > 0.f ? Vec3{g_lock.lead.x - g_lock.aim.x, g_lock.lead.y - g_lock.aim.y, g_lock.lead.z - g_lock.aim.z} : Vec3{};
}

// Triggerbot: who the crosshair is close to is looked up 15 times a second, whether it's really on them every frame.
void triggerbot(double now, Handle me) {
    static double s_look = 0, s_since = 0, s_next = 0, s_until = 0;
    static Handle s_on;
    if (now < s_until) nocat::pullTrigger();  // held long enough for the game to see it
    const Vec3 cam = eng::screen::gameplayCameraPosition(), dir = crosshairLine();
    if (now >= s_look) {
        s_look = now + kSelectEvery;
        const Vec3 origin = eng::entity::position(me);
        std::pair<float, Handle> close[kMaxCandidates];
        int n = 0;
        for (const Candidate& c : g_candidates) {
            if (!c.fit) continue;
            const Vec3 o = eng::entity::position(c.ped);
            if (!(eng::dist(o, origin) <= float(g_maxDist))) continue;
            float along;
            if (nocat::predict::passes(cam, dir, {o.x, o.y, o.z - 0.9f}, {o.x, o.y, o.z + 0.8f}, &along) < 2.5f) close[n++] = {along, c.ped};
        }
        std::sort(close, close + n, [](const auto& a, const auto& b) { return a.first < b.first; });
        g_near.clear();
        for (int i = 0; i < n && i < 3; ++i) g_near.push_back(close[i].second);
    }
    Lock on;
    int box = kBoxes;
    for (const Handle& p : g_near) {  // your own bullets take time: with prediction the crosshair has to be ahead of them
        box = crosshairOn(p, cam, dir, g_triggerHow == 1 && p == g_lock.ped ? leadOff() : Vec3{}, &on.aim);
        if (box != kBoxes) { on.ped = p; break; }
    }
    if (on.ped != s_on) {
        s_on = on.ped;
        s_since = now;
        if (g_human && on.ped.valid()) s_since += g_reaction / 1000.0 * (0.8 + 0.4 * std::fabs(nocat::predict::wander(now, g_seed, 0)));
    }
    if (!on.ped.valid() || now < s_since + g_triggerWait / 1000.0 || now < s_next) return;
    const Handle myVeh = eng::ped::inAnyVehicle(me) ? eng::world::playerVehicle() : Handle{};
    for (const Candidate& c : g_candidates) if (c.ped == on.ped) on.model = c.model, on.lawOrGang = c.lawOrGang;
    if (!fits(on.ped, on.lawOrGang, me, myVeh) || (!visible(on, cam, myVeh.valid() ? myVeh : me))) {
        s_next = now + 0.05;
        return;
    }
    on.distance = eng::dist(on.aim, cam);
    s_next = now + g_triggerGap / 1000.0;
    ++g_fired;
    if (g_triggerHow == 1) {
        s_until = now + std::min(0.06, g_triggerGap / 2000.0);
        nocat::pullTrigger();
    } else {
        fire(now, me, cam, on, box);
    }
}

// Automatic prediction: how long your own hits really take. Only the first shot after a pause, with the crosshair on the target,
// is timed, from the shot to the moment their health drops.
void timeHits(double now, bool firing, float wall) {
    static double s_lastShot = -9, s_shot = 0;
    static Handle s_at;
    static int s_health = 0;
    static float s_should = 0;
    if (s_at.valid()) {
        if (eng::entity::health(s_at) < s_health) {
            if (eng::entity::exists(s_at)) nocat::predict::landed(s_should, float(now - s_shot), wall);
            s_at = {};
        } else if (now > s_shot + 0.8) {
            s_at = {};
        }
    }
    if (!firing) return;
    const bool first = now > s_lastShot + 0.5;
    s_lastShot = now;
    if (!first || s_at.valid() || g_predict != 1 || g_trigger || !g_lock.ped.valid() || !g_lock.seen) return;
    Vec3 at;
    if (crosshairOn(g_lock.ped, eng::screen::gameplayCameraPosition(), crosshairLine(), leadOff(), &at) == kBoxes) return;
    s_at = g_lock.ped;
    s_health = eng::entity::health(s_at);
    s_shot = now;
    s_should = g_lock.distance / gunSpeed();
}

void drawLead(float aspect) {  // a small cross where they'll be
    float x, y;
    if (!g_lock.hasSoft || !eng::screen::project(g_lock.lead, &x, &y)) return;
    const float r = 0.006f;
    nocat::line(x - r / aspect, y - r, x + r / aspect, y + r, 2.f, 0xFFD84BF0u);
    nocat::line(x - r / aspect, y + r, x + r / aspect, y - r, 2.f, 0xFFD84BF0u);
}

bool paused() { return freecam::active() || noclip::active() || spooner::active(); }
}  // namespace

int buildMenu() {
    const int boxes = ui::create("Hitboxes");
    ui::get(boxes)
        .toggle("Head", &g_box[kHead], "Nearest can pick the head.")
        .toggle("Neck", &g_box[kNeck], "Nearest can pick the neck.")
        .toggle("Chest", &g_box[kChest], "Nearest can pick the chest.")
        .toggle("Stomach", &g_box[kStomach], "Nearest can pick the stomach.")
        .toggle("Arms", &g_box[kArms], "Nearest can pick the arms.")
        .toggle("Legs", &g_box[kLegs], "Nearest can pick the legs.");
    const int targets = ui::create("Aimbot Targets");
    ui::get(targets)
        .list("Pick First", &g_first, {"Nearest Crosshair", "Closest to You", "Weakest"}, "Which one, when there are several.")
        .integer("Max Distance", &g_maxDist, 20, 1000, 20, "%d m", "The farthest a target can be. Magic Bullet always reaches at least 400 m.")
        .toggle("Infinite Distance", &g_endless, "Everyone the game has loaded, however far away. Rage always does.")
        .toggle("People in Cars", &g_drivers, "Drivers and passengers too. Never the ones riding with you.")
        .link("Hitboxes", boxes, "Which parts Aim At: Nearest can pick.")
        .integer("Damage", &g_damage, 20, 1000, 20, "%d", "What a silent shot takes off. Double in the head. Magic Bullet always kills.");
    const int feel = ui::create("Lock-On");
    ui::get(feel)
        .integer("Smoothness", &g_smooth, 1, 20, 1, "%d", "1 snaps at once, 20 drifts slowly.")
        .integer("Vertical Smoothness", &g_smoothUp, 0, 20, 1, "%d", "Up and down on its own. 0: the same as Smoothness.")
        .toggle("Let Me Steer", &g_yield, "Eases off while you move the camera yourself.")
        .toggle("Keep Target", &g_sticky, "Stays on the same person until they're down or leave the circle.")
        .integer("Keep Behind Cover", &g_behind, 0, 2000, 100, "%d ms", "Keep Target: how long it stays on someone who goes behind something.")
        .integer("Switch Delay", &g_switchWait, 0, 1000, 50, "%d ms", "The wait before the next person once one is down.")
        .toggle("Humanize", &g_human, "Reacts a little late and never holds perfectly still.")
        .integer("Reaction Time", &g_reaction, 0, 600, 25, "%d ms", "Humanize: the wait before it moves to someone new.")
        .list("Aim Prediction", &g_predict, {"Off", "Automatic", "Manual"}, "Aims where a moving target will be. Automatic knows your gun's bullets, Manual uses your own number.")
        .integer("Prediction Strength", &g_strength, 10, 200, 10, "%d%%", "100% is where they should be. Less trails them, more leads them.")
        .integer("Bullet Speed", &g_bulletSpeed, 0, 4000, 50, "%d m/s", "Manual: how fast your bullets fly. 0: they hit at once.")
        .toggle("Bullet Drop", &g_drop, "Aims a little high, for bullets that fall. Not known whether this game's do.").exp()
        .toggle("Show Prediction", &g_showLead, "A small cross where the target will be when a bullet gets there.")
        .info("Speed in Use", "The bullet speed Aim Prediction uses now.", [] { return speedText(); });
    const int shooting = ui::create("Shooting & Keys");
    ui::get(shooting)
        .toggle("Only While Aiming", &g_onlyAiming, "Works while you hold aim or shoot. Off: all the time you hold a gun.")
        .list("Aim Key", &g_key, {"None", "Left Alt", "Left Shift", "Caps Lock", "X", "C", "V", "Mouse 4", "Mouse 5", "LB / L1", "RB / R1", "Left Stick", "Right Stick"},
              "Works only while you hold this, instead of aim. The game still gets the key.")
        .toggle("Instant Hits", &g_instant, "Silent Aim and Magic Bullet take the health straight off, with no bullet.")
        .integer("Auto Shoot Delay", &g_autoGap, 50, 1000, 10, "%d ms", "Time between automatic shots.")
        .integer("Trigger Delay", &g_triggerWait, 0, 500, 10, "%d ms", "Triggerbot: how long the crosshair has to be on them first.")
        .integer("Trigger Gap", &g_triggerGap, 50, 1000, 10, "%d ms", "Triggerbot: time between its shots.")
        .list("Trigger Fires", &g_triggerHow, {"Silent Shot", "Your Own Gun"}, "Silent Shot uses no ammo. Your Own Gun pulls the trigger for you.").exp();
    const int looks = ui::create("Circle & Target Look");
    ui::get(looks)
        .list("Circle Color", &g_ringColour, {"Purple", "White", "Red", "Green", "Blue", "Yellow"}, "It turns brighter while someone is targeted.")
        .integer("Circle Thickness", &g_ringThick, 1, 6, 1, "%d", "The circle's line.")
        .toggle("Show Target", &g_showLock, "A box on who your shots go to, and a line to it.");
    const int id = ui::create("Aimbot");
    ui::get(id)
        .list("Aimbot", &g_mode, {"Off", "Silent Aim", "Magic Bullet", "Lock-On", "Rage"},
              "Silent Aim: shoot near someone in the circle and it hits them. Magic Bullet: shoot anywhere, whoever is nearest your crosshair dies. "
              "Lock-On: turns your camera to them. Rage: while you aim, everyone around you gets a bullet in the head, on its own.",
              [] {
                  clearTracking();
                  static const char* const kSay[] = {"", "Silent Aim: shoot near someone", "Magic Bullet: shoot anywhere", "Lock-On: hold aim", "Rage: hold aim"};
                  if (g_mode > 0 && g_mode < 5) util::notify(kSay[g_mode]);
              })
        .list("Aim At", &g_part, {"Nearest", "Head", "Neck", "Chest", "Stomach", "Arms", "Legs", "Random"}, "The part it goes for. Magic Bullet and Rage always take the head.")
        .list("Who", &g_filter, {"Fighting You", "Enemies, Police & Gangs", "Anyone"}, "Never you, your guards, your passengers or animals.")
        .toggle("Visible Only", &g_los, "Only people you can see. Off: Silent Aim, Magic Bullet and Rage go through walls. Lock-On always has to see them.")
        .integer("Aim FOV", &g_fov, 1, 100, 1, "%d%%", "How big the circle is. 100 is the whole screen.")
        .toggle("Show FOV Circle", &g_showFov, "Draws it while you hold a gun.")
        .toggle("Auto Shoot", &g_auto, "Shoots for you as soon as someone is targeted. Silent Aim or Magic Bullet.")
        .toggle("Triggerbot", &g_trigger, "Shoots the moment your crosshair is on someone. Works on its own too.", [] { clearTracking(); })
        .link("Targets", targets, "Distance, cars, hitboxes and damage.")
        .link("Lock-On", feel, "How the camera turns, and aiming ahead.")
        .link("Shooting & Keys", shooting, "Aim key, delays and instant hits.")
        .link("Circle & Target Look", looks, "Colors, and the box on your target.");
    return id;
}

// One after another, the nearest first: up to three a frame, each again only when a shot of theirs had time to land.
void rage(double now, Handle me) {
    const Handle myVeh = eng::ped::inAnyVehicle(me) ? eng::world::playerVehicle() : Handle{}, ignore = myVeh.valid() ? myVeh : me;
    const Vec3 cam = eng::screen::gameplayCameraPosition(), origin = eng::entity::position(me);
    int shots = 0, looks = 0;
    for (Candidate& c : g_candidates) {
        if (shots >= 3 || looks >= 4) break;
        if (!c.fit || now < c.hidden) continue;
        if (!fits(c.ped, c.lawOrGang, me, myVeh)) { c.fit = false; continue; }
        Lock l;
        l.ped = c.ped;
        l.model = c.model;
        l.lawOrGang = c.lawOrGang;
        const Vec3 at = eng::entity::position(c.ped);
        l.distance = eng::dist(at, origin);
        l.bone = 0;
        l.aim = bonePoint(c.ped, at, kBones[0]);
        c.hidden = now + 0.35;
        if (walls()) { ++looks; if (!visible(l, origin, ignore)) continue; }
        fire(now, me, cam, l, kHead);
        ++shots;
        ++g_fired;
    }
}
void tick(double now) {
    if (g_mode == kOff && !g_trigger) return;
    const Handle me = eng::world::player();
    if (paused() || !eng::entity::exists(me) || eng::entity::isDead(me)) {
        if (!g_candidates.empty() || g_lock.ped.valid() || !g_inFlight.empty()) clearTracking();
        return;
    }
    static double s_last = 0;
    const float wall = float(std::clamp(now - s_last, 0.0, 0.1));
    s_last = now;
    settle(now, me);
    const bool firing = g_armed && eng::world::playerShooting();
    const bool active = g_key ? nocat::keyHeld(g_key) : !g_onlyAiming || nocat::aiming() || firing;
    scan(now, me, active);
    if (!g_armed || !active) {
        g_lock = {};
        g_wasOn = {};
        g_near.clear();
        return;
    }
    if (g_mode == kRage) {
        g_lock = {};
        rage(now, me);
        return;
    }
    const bool closed = true, silent = g_mode == kBullet || g_mode == kDirect || g_mode == kMagic;
    static double s_auto = 0;
    const bool pulled = silent && closed && now >= g_nextShot && firing;
    const bool itself = silent && g_auto && closed && g_lock.ped.valid() && g_lock.seen && now >= s_auto && now >= g_readyAt;
    if (g_mode != kOff && (pulled || g_showFov || g_showLock || g_showLead || g_auto || g_mode == kCamera)) {
        if (pulled || itself || now >= g_nextSelect) {
            const Vec3 cam = eng::screen::gameplayCameraPosition();
            g_lock = select(now, me, cam, pulled);
            g_nextSelect = now + kSelectEvery;
            if (g_lock.ped.valid() && g_lock.ped != g_wasOn) {  // someone new
                g_seed = g_seed * 1664525u + 1013904223u;
                g_readyAt = g_human ? now + g_reaction / 1000.0 * (0.75 + 0.5 * double(g_seed >> 16 & 1023u) / 1023.0) : 0;
            }
            if (g_lock.ped.valid()) g_wasOn = g_lock.ped;
            else if (now > g_seenAt + 1.0) g_wasOn = {};
            const bool mine = itself && g_lock.ped.valid() && g_lock.seen && now >= g_readyAt;
            if (pulled || mine) fire(now, me, cam, g_lock, g_lock.bone >= 0 ? kBones[g_lock.bone].box : kChest);
            if (mine) s_auto = now + double(g_autoGap) / 1000.0, ++g_fired;
        } else if (g_lock.ped.valid() && !follow(me)) {
            g_lock = {};
            g_nextSelect = 0;  // look again next frame
        }
        if (g_lock.ped.valid() && (g_mode == kCamera || (g_showLead && g_predict))) track(me, wall);
        if (g_mode == kCamera) timeHits(now, firing, wall);
    } else {
        g_lock = {};
    }
    if (g_trigger && closed) triggerbot(now, me);
}

void draw() {
    if (g_mode == kOff || !g_armed || ui::hidden() || paused()) return;
    const float aspect = ui::winAspect();
    if (g_showFov && g_mode != kMagic && g_mode != kRage) drawRing(aspect);
    if (g_showLock && g_lock.ped.valid()) drawLock(aspect);
    if (g_showLead && g_predict && g_lock.ped.valid()) drawLead(aspect);
}

void off() {
    g_mode = kOff;
    g_trigger = false;
    clearTracking();
}

void testSet(int mode, int part, int filter, int fov, int maxDist, int damage, bool los) {
    g_mode = mode;
    g_part = part;
    g_filter = filter;
    g_fov = fov;
    g_maxDist = maxDist;
    g_damage = damage;
    g_los = los;
    clearTracking();
}
uint64_t testLocked() { return g_lock.ped.a; }
int testHitBox() { return g_lock.bone >= 0 ? kBones[g_lock.bone].box : g_hitBox; }
engine::Vec3 testAim() { return g_lock.aim; }
engine::Vec3 testLead() { return g_lock.lead; }
float testLeadTime() { return g_lock.leadTime; }
void testTrigger(bool on) { g_trigger = on; }
int testFired() { return g_fired; }
bool testOnDead() { return g_lock.ped.valid() && (!eng::entity::exists(g_lock.ped) || finished(g_lock.ped)); }
std::string testSpeed() { return speedText(); }
int testInFlight() { return int(g_inFlight.size()); }
}  // namespace aimassist
