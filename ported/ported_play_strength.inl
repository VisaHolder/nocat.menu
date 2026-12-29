// Super Strength, Heavy Body and the guard round your own hits. Copied from Riptide (src/sh_powers.cpp and sh_powers.h, commit 985b8b1, MIT,
// see licenses/ported/play.txt); its jump, running, flying moves and the part that takes guns out of your inventory are left out. #included by
// ported_play.cpp.
namespace mods {
enum Feature { kStrength = 0, kFeatureCount };
struct State {
    bool on[kFeatureCount] = {false};
    int level[kFeatureCount] = {1};
};
}  // namespace mods
namespace strength {
struct Options {
    // Super Strength
    bool throwPeople = true, throwCars = true, throwObjects = true;
    bool dents = true;        // a punched car dents where you hit it
    bool blood = true;
    bool headBursts = false;   // at Hulk strength, every punch to the face bursts the head
    bool limbBursts = false;   // at Hulk strength, every other hit bursts the arm or leg it met
    bool punchesKill = true;  // off: a punch badly hurts but doesn't kill
    bool pushCars = true;     // walking into a parked car pushes it away
    bool shoves = true;       // a melee move that meets someone without a hit still throws them
    bool noDisarms = true;    // people right next to you put their weapon away: punches and kicks only
    bool ownHitGuard = true;  // your own hits (and the dent blast) can't knock you down
    bool heavy = false;
    // Advanced
    int weight = 5;         // times a person's weight (1: normal)
    int pedForcePct = 100;  // how hard people are thrown
    int carForcePct = 100;  // how hard cars and objects are thrown
    int spinPct = 100;      // how much a punched person turns in the air (0: not at all)
    int dentPct = 100;      // the dent's size
    int hitsToExplode = 5;  // punches that blow a car up (0: never)
    int noDisarmM = 3;      // metres
};

namespace {
using mods::State;
Options g_opt;
}  // namespace
Options& options() { return g_opt; }
namespace {
Vector3 vec(float x, float y, float z) { return game::vec(x, y, z); }
void logf(const char* fmt, ...) {
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    util::log("%s", buf);
}
bool keepsSafe() { return ::player::state().god || noclip::active(); }

// ---- what we have applied, so switching something off undoes exactly that -------------------------------
Ped g_ped;                    // the player ped the flags below belong to
bool g_invApplied = false;    // our SET_ENTITY_INVINCIBLE(TRUE) is in force
bool g_noRagdoll = false;     // our SET_PED_CAN_RAGDOLL(FALSE) is in force
uint64_t g_nextSlow = 0;      // the 500 ms re-apply rhythm

void undoOn(const Ped& p) {
    if (!p.valid() || !ENTITY::DOES_ENTITY_EXIST(p)) return;
    if (g_invApplied) {
        if (!keepsSafe()) {  // God Mode and Noclip keep what they need
            ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE);
            ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, TRUE);
        }
    }
    if (g_noRagdoll && !::player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
}

void setInvincible(const Ped& p, bool want, bool reapply) {
    if (want) {
        if (!g_invApplied || reapply) {
            ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
            ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
            g_invApplied = true;
        }
    } else if (g_invApplied) {
        if (!keepsSafe()) {  // God Mode and Noclip keep what they need
            ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE);
            ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, TRUE);
        }
        g_invApplied = false;
    }
}

void setNoRagdoll(const Ped& p, bool want, bool reapply) {
    // Never while already down: a ped that can't ragdoll can't get up from one either (1.3.0 left you stuck).
    if (want && PED::IS_PED_RAGDOLL(p)) want = false;
    if (want) {
        if (!g_noRagdoll || reapply) {
            PED::SET_PED_CAN_RAGDOLL(p, FALSE);
            g_noRagdoll = true;
        }
    } else if (g_noRagdoll) {
        if (!::player::state().noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, TRUE);
        g_noRagdoll = false;
    }
}

bool g_airGuard = false;  // (Riptide's own jump: not taken over)
uint64_t g_launchAt = 0;

// ---- a heavy body ------------------------------------------------------------------------------------------
// You're 5 times as heavy as a person (Dev-gu, 1.6.1). This build has no native for a ped's mass, so the physics
// is done by hand: when something knocks you loose (a car, a blast, a big punch) your speed jumps up in a frame; a
// body 5 times heavier takes a fifth of that kick, so the jump is cut to a fifth. Only while you're knocked loose
// (ragdolled, or thrown into the air without jumping): on your feet a sudden speed-up is your own move (a melee
// lunge, a vault) and is left alone, and so is a super jump's launch. Only gains are cut, never stopping. The speed
// is the game's own (GET_ENTITY_SPEED), so a slow or uneven frame can't fake a kick; the direction is where you
// went since last frame.
constexpr float kKickMin = 2.5f;  // m/s gained in one frame that counts as a kick
Vector3 g_bodyPos;
uint64_t g_bodyAt = 0;
float g_bodySpeed = 0.f;
int g_heavyLogs = 0;
void tickHeavy(const Ped& p, uint64_t now) {
    if (!g_opt.heavy || g_opt.weight <= 1) {  // switched off (Heavy Body, or a weight of 1x)
        g_bodyAt = 0;
        return;
    }
    const float heavy = float(std::min(g_opt.weight, 50));
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    const Vector3 was = g_bodyPos;
    const uint64_t wasAt = g_bodyAt;
    const float before = g_bodySpeed, speed = ENTITY::GET_ENTITY_SPEED(p);
    g_bodyPos = at;
    g_bodyAt = now;
    g_bodySpeed = speed;
    if (!wasAt || now <= wasAt || now - wasAt > 100) return;  // the first frame, or after a pause
    const float gain = speed - before;
    if (gain < kKickMin || speed > 80.f) return;  // not a kick (or a teleport)
    if (now - g_launchAt < 300 || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) ||
        PED::IS_PED_GETTING_INTO_A_VEHICLE(p) || PED::IS_PED_SWIMMING(p) || PED::IS_PED_CLIMBING(p) ||
        PED::GET_PED_PARACHUTE_STATE(p) > 0)
        return;
    const bool loose = PED::IS_PED_RAGDOLL(p) ||
                       (ENTITY::IS_ENTITY_IN_AIR(p) && !PED::IS_PED_JUMPING(p) && !g_airGuard);
    if (!loose) return;
    const float dx = at.x - was.x, dy = at.y - was.y, dz = at.z - was.z;
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 0.001f) return;  // no direction to go by
    const float cut = before + gain / heavy;
    ENTITY::SET_ENTITY_VELOCITY(p, vec(dx / len * cut, dy / len * cut, dz / len * cut));
    g_bodySpeed = cut;
    if (g_heavyLogs < 6) ++g_heavyLogs, logf("heavy: a kick of %.1f m/s cut to %.1f m/s", gain, cut - before);
}

// ---- super strength ----------------------------------------------------------------------------------
// How it works (every point below was seen in the game's log, 1.1.0-1.4.0, unless marked otherwise):
// - Hits are found three ways. Damage flags (HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY) cover the people and cars of the
//   game's nearby lists. Short rays in front of you (shape tests at chest, waist and shin height) find wrecks and
//   props. Shoves and pushes leave no damage, so they're seen as someone or something next to you suddenly moving
//   away from you (people, and cars rolling under GTA VI's own push: walk into a car's end, hold X).
// - A person who isn't limp (a fight) is knocked out on the hit frame (TASK_KNOCKED_OUT), then flung with
//   SET_ENTITY_VELOCITY once loose. Where the punch landed (GET_PED_LAST_DAMAGE_BONE: GTA VI's bones are hashes,
//   the head is 885341815) is judged by the bone's height; the harm is done once they're flying, because a person
//   killed first never went loose.
// - Cars, wrecks and props are made dynamic and woken (SET_ENTITY_DYNAMIC, ACTIVATE_PHYSICS) before the velocity.
//   A car's dent is a small invisible, silent explosion inside the panel you hit: GTA VI has no native that dents
//   a car directly. The car's health is lifted for 4 s so it crumples without being wrecked (an invincible car
//   doesn't dent), and you and everything else nearby are proof against the blast for 1.5 s.
// - You can't be knocked down or hurt for 1.5 s around your own hits (no ragdoll, invincible, all proofs), and
//   ragdoll normally otherwise.
// - No gore: nothing tried (EXPLODE_PED_HEAD with a fist or a gun, a bone shrunk, gun rounds through the hit spot,
//   an unseen blast) took a head or limb off in this build, only a visible blast did, and Dev-gu had it taken out
//   (2026-12-08).
const float kPedSpeed[3] = {12.f, 20.f, 32.f};  // m/s a punched person leaves at
const float kCarSpeed[3] = {7.f, 13.f, 22.f};   // m/s a punched or kicked car leaves at
const float kDentSize[3] = {0.35f, 0.55f, 0.85f};  // the dent's explosion scale (a shove: 60% of it)
const float kDentShake[3] = {0.15f, 0.3f, 0.6f};
constexpr float kPedUp = 0.35f, kCarUp = 0.3f;  // upward part, as a share of the speed
constexpr float kPedReach = 4.5f;                // a punch lands within this distance (centres)
constexpr float kCarReach = 6.0f;                // a car's centre can be further from you than its side
constexpr int kPedFrames = 24;                   // how long to wait for a knocked-out person to go loose
constexpr int kCarFrames = 6;                    // frames the car's velocity is given
constexpr int kMeasureFrames = 20;               // how far it went is measured after this many frames
constexpr uint64_t kShoveWait = 600;             // ms after your move meets someone with no damage: a shove

constexpr uint64_t kTaskKnockedOut = 0xF5B6A5D706FBD80Full;     // (ped, float, BOOL permanently)
// Only on a person on foot and alive: on an animal, a car's (possibly low-detail) rider or a corpse it can fault
// inside the game, which froze and then crashed it (the black hole, 2026-12-08).
bool knockable(const Entity& p) {
    return PED::IS_PED_HUMAN(p) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) && !ENTITY::IS_ENTITY_DEAD(p);
}
constexpr uint64_t kActivatePhysics = 0x0F1DF8CF8EFCEE52ull;    // (entity)
constexpr uint64_t kSetEntityDynamic = 0x09931CBB0403BB8Cull;   // (entity, BOOL)
constexpr uint64_t kShovedRecently = 0x9EC01035D60317DAull;     // (ped, int) -> BOOL
constexpr uint64_t kRunningMeleeTask = 0x72CA8A3B6BECD283ull;   // IS_PED_RUNNING_MELEE_TASK (ped) -> BOOL

constexpr uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        h += uint8_t(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

struct Known {
    Entity e;
    uint64_t seen;
    Vector3 pos;       // where it was last frame, to tell a sudden move away from you
    uint64_t posAt;
    float away;        // its speed away from you last frame (m/s)
    uint64_t contactAt;  // your melee move met it (0: not)
    uint64_t restAt = 0;   // a car: the last time it stood still, and where
    Vector3 restPos{};
    bool box = false;      // a car: its body box (from its model), in its own axes
    bool narrow = false;   // a bike or a scooter (under 1.3 m wide): tips over when you walk into it, never pushed
    uint64_t swingUsed = 0;  // the melee move (g_swingAt) that already hit it
    int hp = -1;             // its health last frame: a real punch takes a bite, a greeting doesn't
    float bx0 = -0.95f, bx1 = 0.95f, by0 = -2.3f, by1 = 2.3f;
};
// Where a punch landed on a person (see readHit).
struct Hit {
    int part = -1;  // -1: no hit waiting
    int bone = 0;
    float h = -1.f;
    bool burst = false;  // their head was burst (the round that kills them is already on its way)
};
struct Fling {
    Entity e;
    bool car;         // anything thrown as a body, not a person: cars, wrecks, objects
    bool obj;         // an object or a wreck (no dent, lighter: thrown at a person's speed)
    const char* why;  // "punch", "shove", ...
    float dx, dy;
    Vector3 start;
    int frame;
    int velocitySets;
    bool knockedOut;
    float best;
    float engineKeep;  // a dented car: engine health it's held at, so it doesn't burn (0: none)
    Hit hit;           // a punched person: the harm still to do once they're flying
    bool kill;         // the punch was lethal: checked again until they're dead
    float power;       // share of the level's speed (a gun-butt whip: less)
    float up;          // upward part of the speed
    int looseAt;       // a person: the frame they went limp (-1: not yet)
    int preHp = -1;    // a punched person: their health the frame before the hit (-1: not known)
    Vector3 spin{};    // a punched person: the turn the hit gives them (rad/s, world axes)
    int spins = 0;     // frames it was given
    Vector3 axis{};    // hips to head the last frame, and how far that has turned since they went limp (degrees)
    float turned = 0.f;
};
std::vector<Known> g_known;  // what was seen near you: a damage flag is only trusted after it's been seen once
std::vector<Fling> g_flings;
std::vector<Entity> g_nearPeds, g_nearCars;
uint64_t g_lastShot = 0;
unsigned g_frame = 0;
int g_flingLogs = 0, g_hitLogs = 0;
uint64_t g_flungAt[2] = {};  // the last shove fling of a person / a car, so one shove doesn't fling twice
bool g_wasMelee = false;
// Your last frame in a melee move (IS_PED_RUNNING_MELEE_TASK), and whether one was seen at all this session: a person
// is only thrown by damage that came with a melee move of yours (Dev-gu, 2026-12-07: greeting people threw them).
uint64_t g_meleeSeenAt = 0;
bool g_meleeEver = false;
int g_skipLogs = 0;
uint64_t g_skipLogAt = 0;
// Cars told to explode, checked again a moment later (EXPLODE_VEHICLE left one standing in 1.0.0's play).
struct PendingBlow { Entity car; uint64_t at; };
std::vector<PendingBlow> g_pendingBlows;
uint64_t g_swingAt = 0;       // your last melee move starting, or a hit of yours landing
uint64_t g_vehicleUseAt = 0;  // the last frame you were in, on, or getting into a vehicle
constexpr uint64_t kSwing = 900;        // ms a melee move can set something off without damage
constexpr uint64_t kVehicleCalm = 2500; // ms after a vehicle before touching things can fling them
constexpr uint64_t kAttackWindow = 1200; // ms after you press attack that a shove can still count
uint64_t g_attackAt = 0;                 // the last time an attack button was down
// Melee on keyboard and mouse: the left button or R; on a pad: the right trigger, and X (closePressed).
// Under LARP the mouse buttons reach Riptide only through ViceHook's key callback (ui::keyDown), never
// GetAsyncKeyState, so both are asked (before 1.5.3 a left-click punch never counted as pressed there).
bool attackPressed() {
    if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) || (GetAsyncKeyState('R') & 0x8000)) return true;
    if (ui::keyDown(VK_LBUTTON) || ui::keyDown('R')) return true;
    // the game's own attack control, whatever key or button it's bound to (LARP maps its own keys)
    if (PAD::IS_CONTROL_PRESSED(0, 0x07CE1E61u)) return true;  // joaat("INPUT_ATTACK")
    util::Pad pad{};
    return util::padState(&pad) && pad.rightTrigger > 80;  // (B is the crouch; X is closePressed)
}
// A punch or kick of yours just happened: a melee move started, the game had you in a melee move or a fist fight,
// or an attack button was down, in the last 1.5 s. Damage on a car only counts as your hit with this (a burning car
// keeps taking damage "from you" after a Molotov).
// 1.6.0: an attack you pressed in the last 1.5 s, nothing else. The game's own melee flags stay on after a fight
// and come on by themselves in a crowd or next to a bike, and with them damage from a bump threw people and cars
// (Dev-gu, 2026-12-14: "still falsely triggering"). Every punch or kick of yours is an attack press (the left
// button, R, the pad's X or right trigger, or whatever the game's attack control is bound to).
// A pad's X (Space or X on the keyboard under Vodka) is a punch too when you stand next to someone, and a jump otherwise
// (seen in game with a pad, 2026-12-15: 23 damage, "not thrown"; the game's melee move flag stays off during it). It
// doesn't count when the press made you jump.
uint64_t g_closeAt = 0;       // the last time X was down while on your feet and not running
bool closePressed() {
    if (ui::keyDown(VK_SPACE) || (GetAsyncKeyState(VK_SPACE) & 0x8000) || ui::keyDown('X') || (GetAsyncKeyState('X') & 0x8000)) return true;
    util::Pad pad{};
    return util::padState(&pad) && (pad.buttons & 0x4000 /* XINPUT_GAMEPAD_X */);
}
uint64_t g_fightAt = 0;       // the last time the game had you in a fist fight
bool recentMove(uint64_t now) {
    // 1.6.3: longer in a fist fight, where he runs up to them first (a lunge from 4 m hits 1.6 s after the press).
    const uint64_t w = g_fightAt && now - g_fightAt < 300 ? 2500 : 1500;
    if (g_attackAt && now - g_attackAt < w) return true;
    // 1.6.2: X counts outside a fist fight too: punching a car with it sets none of the game's melee flags, so every
    // such punch was refused (Dev-gu's log, 2026-12-15). A press that makes you jump still doesn't count.
    return g_closeAt && now - g_closeAt < w;
}
// 1.6.3: every attack press is followed up. The game records no damage for some punches that clearly land (Dev-gu,
// 2026-12-15: "I hit things, and sometimes it didn't go off"), so a press that threw nothing within kPressWait, with
// someone or a vehicle right in front of you, is the hit itself. A press that made you jump, shoot or get in isn't.
constexpr uint64_t kPressWait = 600;
// 1.8.0: and only once your fist or foot really swung since the press. Before, a press in a fight counted as the hit
// after 0.6 s whether or not a punch came (Dev-gu, 2026-12-15: "I won't do the hitting animation and they'll go
// flying"). Up to kPressMost is waited for it: you may run up to them first.
constexpr uint64_t kPressMost = 2200;
constexpr uint64_t kSwingSettle = 180;  // ms after the swing's fastest moment for the game's own damage to come first

// ---- your fists and feet -------------------------------------------------------------------------------
// Each one's place and speed in your own axes (so running and turning don't count), every frame.
struct Limb {
    const char* name;
    const char* bone;
    bool foot;
    bool has = false;
    Vector3 at{}, local{}, vel{};  // world place, place in your axes, speed in your axes
    float peak = 0.f;              // the lab: the fastest it went while out in front
};
Limb g_limbs[4] = {{"left fist", "skel_l_hand", false}, {"right fist", "skel_r_hand", false}, {"left foot", "skel_l_foot", true}, {"right foot", "skel_r_foot", true}};
constexpr float kFistSpeed = 3.2f, kFootSpeed = 4.0f;  // m/s, out in front of you: a swing
double g_limbTime = 0;
uint64_t g_limbAt = 0;  // the last frame one was swinging
int g_limbIdx = -1;     // which
float g_limbTop = 0.f;  // its fastest in this swing
Vector3 g_limbDir{};    // the way it went then (world)
Vector3 g_limbPeakAt{}; // where it was then (world)
struct LimbTrail {
    uint64_t at = 0;
    Vector3 p[4]{};
    bool ok[4]{};
};
constexpr int kTrailLen = 90;  // about 1.5 s at 60 fps
LimbTrail g_trail[kTrailLen];
uint64_t g_trailNext = 0;
bool nearPed(const Vector3& w, const Vector3& root);
float dist2(const Vector3& a, const Vector3& b);
void tickLimbs(const Ped& me, uint64_t now) {
    const double t = util::now();
    const float dt = float(t - g_limbTime);
    g_limbTime = t;
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
    const bool running = ENTITY::GET_ENTITY_SPEED(me) > 2.5f;
    for (int i = 0; i < 4; ++i) {
        Limb& l = g_limbs[i];
        const Vector3 w = game::bone(me, int(joaat(l.bone)));
        const Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(me, w);
        const bool sane = std::fabs(p.x) < 2.f && std::fabs(p.y) < 2.f && std::fabs(p.z) < 2.f;
        if (l.has && sane && dt > 0.001f && dt < 0.2f) {
            l.vel = vec((p.x - l.local.x) / dt, (p.y - l.local.y) / dt, (p.z - l.local.z) / dt);
            const float sp = std::sqrt(l.vel.x * l.vel.x + l.vel.y * l.vel.y + l.vel.z * l.vel.z);
            const bool out = p.y > 0.3f && sp < 40.f && (l.foot ? p.z > -0.6f : !running || p.z > 0.3f);  // in front; a foot: off the ground (a step isn't a kick); on the run a fist at chest height (arms pump as fast as a running punch, but low)
            if (out) l.peak = std::max(l.peak, sp);
            if (out && l.vel.y > 0.f && sp > (l.foot ? kFootSpeed : kFistSpeed)) {
                if (now - g_limbAt > 300) g_limbTop = 0.f;
                g_limbAt = now;
                if (sp > g_limbTop) {
                    g_limbTop = sp, g_limbIdx = i, g_limbPeakAt = w;
                    g_limbDir = vec((f.y * l.vel.x + f.x * l.vel.y) / sp, (-f.x * l.vel.x + f.y * l.vel.y) / sp, l.vel.z / sp);
                }
            }
        }
        l.has = sane;
        l.local = p;
        l.at = w;
    }
    // Where your fists and feet have been lately (followPress: did one really meet them).
    LimbTrail& r = g_trail[g_trailNext++ % kTrailLen];
    r.at = now;
    for (int i = 0; i < 4; ++i) r.p[i] = g_limbs[i].at, r.ok[i] = g_limbs[i].has;
}
// 1.15.1 (Dev-gu, 2026-12-18: "they go flying before I actually hit them, so it doesn't do the head explosion"):
// a press the game recorded no damage for throws someone only if a fist or foot of yours really came within
// touching distance of their head or body in the last second, and where it touched says if it was the face.
// Their body: the head bone, the hips, and points between and below (a hand is ~0.2 m from what it touches).
float limbTouch(const Entity& e, uint64_t now, uint64_t within, bool* face) {
    static const int kHeadB = int(joaat("skel_head")), kHipsB = int(joaat("skel_pelvis"));
    const Vector3 h = game::bone(e, kHeadB);
    const Vector3 hp = game::bone(e, kHipsB);
    const Vector3 root = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    if (!nearPed(h, root) || !nearPed(hp, root)) return 99.f;
    const auto mix = [&](float k) { return vec(hp.x + (h.x - hp.x) * k, hp.y + (h.y - hp.y) * k, hp.z + (h.z - hp.z) * k); };
    const Vector3 body[] = {mix(0.35f), mix(0.7f), hp, vec(hp.x, hp.y, hp.z - 0.45f)};
    float best = 99.f, bestHead = 99.f;
    for (const LimbTrail& r : g_trail) {
        if (!r.at || now - r.at > within) continue;
        for (int i = 0; i < 4; ++i) {
            if (!r.ok[i]) continue;
            bestHead = std::min(bestHead, std::sqrt(dist2(r.p[i], h)));
            for (const Vector3& b : body) best = std::min(best, std::sqrt(dist2(r.p[i], b)));
        }
    }
    if (face) *face = bestHead < 0.4f && bestHead <= best;
    return std::min(best, bestHead);
}
bool swungLately(uint64_t now, uint64_t ms) { return g_limbAt && now - g_limbAt < ms; }

// One person a swing (Dev-gu, 2026-12-15: "if there's two NPCs standing next to me, both of them will go flying").
// Someone else flies only after a new press, or a new swing of a combo.
Entity g_personLast;
uint64_t g_personAt = 0, g_pressEdgeAt = 0;
bool g_edgeDown = false;
int g_oneLogs = 0;
bool swingSpent(const Entity& e, uint64_t now) {
    if (!g_personAt || e == g_personLast) return false;
    if (g_pressEdgeAt > g_personAt) return false;
    return now - g_personAt < 450 || g_limbAt < g_personAt + 150;
}
int g_spinMode = 1;  // the lab: 0 none, 1 the game's angular velocity, 2 a pair of forces
uint64_t g_pressAt = 0;       // the press being followed (0: none)
bool g_pressFace = false;     // the person it counted was touched on the face
bool g_pressDown = false;     // the button was down last frame
bool g_pressClose = false;    // it was X / Space: the only button that swings at a vehicle (seen in photos)
bool g_pressMelee = false;    // the game had you in a melee move since the press
uint64_t g_punchFlungAt = 0;  // the last time a punch of yours threw something
uint64_t g_guardUntil = 0;  // you're damage-proof and can't ragdoll until then (your own hits)
uint64_t g_extGuardUntil = 0;  // the same, asked for by another feature (Fun's strikes: Keep Me Safe)
// A dented car's health is lifted out of reach for a few seconds so the blast can crumple it without wrecking
// it. (1.3.1 made it invincible instead, and an invincible car doesn't dent.)
constexpr int kLiftedHealth = 100000;
struct Protected {
    Entity car;
    uint64_t until;
    float engineKeep;
    int oldMax, oldHealth;
};
std::vector<Protected> g_protected;

// While you're guarded you're proof against everything (SET_ENTITY_PROOFS, RDR2's (entity, bits, BOOL) form):
// in 1.3.2 the dent's blast and the person you'd just launched still knocked you over, as a fall the game plays
// when a ped can't ragdoll. Your own proofs are put back after.
bool g_proofed = false;
int g_savedProofs = 0;
// Proof against everything; the player's own proofs are saved once and put back by unguardMe.
void proofMe(const Ped& me, bool reapply) {
    const bool fresh = !g_proofed;
    if (fresh) {
        g_savedProofs = int(ENTITY::GET_ENTITY_PROOFS(me));
        g_proofed = true;
    }
    if (fresh || reapply) ENTITY::SET_ENTITY_PROOFS(me, 0xFFFF, FALSE);
}
void guardMe(const Ped& me, uint64_t now) {
    g_guardUntil = std::max(g_guardUntil, now + 1500);  // also marks a fight (Fists Only), so kept when switched off
    if (!g_opt.ownHitGuard) return;
    setInvincible(me, true, true);
    setNoRagdoll(me, true, true);
    proofMe(me, true);
}
// Everyone and everything else near a dent's blast is proof against it for a moment (1.4.0's play: a car parked
// next to the one punched blew up, people near it were hurt). Their own proofs are put back after.
struct Shielded {
    Entity e;
    uint64_t until;
    int saved;
};
std::vector<Shielded> g_shielded;
void shield(const Entity& e, uint64_t now, uint64_t ms = 1500) {
    for (Shielded& s : g_shielded)
        if (s.e == e) {
            s.until = std::max(s.until, now + ms);
            return;
        }
    if (g_shielded.size() >= 32) return;
    g_shielded.push_back({e, now + ms, int(ENTITY::GET_ENTITY_PROOFS(e))});
    ENTITY::SET_ENTITY_PROOFS(e, 0xFFFF, FALSE);
}
void tickShielded(uint64_t now) {
    for (size_t i = 0; i < g_shielded.size();) {
        Shielded& s = g_shielded[i];
        if (now < s.until && ENTITY::DOES_ENTITY_EXIST(s.e)) {
            ++i;
            continue;
        }
        if (ENTITY::DOES_ENTITY_EXIST(s.e)) ENTITY::SET_ENTITY_PROOFS(s.e, s.saved, FALSE);
        g_shielded.erase(g_shielded.begin() + i);
    }
}

void unguardMe(const Ped& me) {
    if (!g_proofed) return;
    g_proofed = false;
    if (ENTITY::DOES_ENTITY_EXIST(me)) ENTITY::SET_ENTITY_PROOFS(me, g_savedProofs, FALSE);
}

void tickProtected(uint64_t now) {
    for (size_t i = 0; i < g_protected.size();) {
        Protected& p = g_protected[i];
        if (!ENTITY::DOES_ENTITY_EXIST(p.car)) {
            g_protected.erase(g_protected.begin() + i);
            continue;
        }
        if (VEHICLE::GET_VEHICLE_ENGINE_HEALTH(p.car) < p.engineKeep) VEHICLE::SET_VEHICLE_ENGINE_HEALTH(p.car, p.engineKeep);
        if (VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(p.car) < 600.f) VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(p.car, 600.f);
        if (now < p.until) {
            ++i;
            continue;
        }
        // Back to its own health, less some of what the blast took, never down to a wreck.
        const int lost = std::max(0, kLiftedHealth - ENTITY::GET_ENTITY_HEALTH(p.car));
        ENTITY::SET_ENTITY_MAX_HEALTH(p.car, p.oldMax);
        ENTITY::SET_ENTITY_HEALTH(p.car, std::max(std::max(1, p.oldHealth * 4 / 10), p.oldHealth - lost), Entity{}, FALSE, FALSE);
        g_protected.erase(g_protected.begin() + i);
    }
}

// GET_PED_NEARBY_PEDS / _VEHICLES don't fill the buffer passed: they write a pointer to the game's own array into
// its first cell, {type, u32 count at +0x08, .., u32 size of one (16) at +0x10, .., 16-byte entity references from +0x28} (Kerosene, MIT, seen in game
// 2026-12-02). Every pointer is checked before it's read and every reference with DOES_ENTITY_EXIST.
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}

float dist2(const Vector3& a, const Vector3& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x * x + y * y + z * z;
}

void readArray(const uint64_t* buf, std::vector<Entity>& out, const Ped& me, bool cars, const Vector3& at, float radius) {
    out.clear();
    const uint64_t arr = buf[0];
    if (!readable(arr, 0x30)) return;
    const uint64_t* q = reinterpret_cast<const uint64_t*>(arr);
    const uint32_t* head = reinterpret_cast<const uint32_t*>(arr);
    if (head[4] != 16 || head[2] > 4096) return;
    const uint64_t count = std::min<uint64_t>(head[2], 64);  // nearest first
    if (count == 0 || !readable(arr + 0x28, size_t(count) * 16)) return;
    for (uint64_t i = 0; i < count && out.size() < 16; ++i) {
        Entity e;
        e.a = q[5 + i * 2];
        e.b = q[6 + i * 2];
        if (!e.valid() || e == me || !ENTITY::DOES_ENTITY_EXIST(e)) continue;
        if (cars ? !ENTITY::IS_ENTITY_A_VEHICLE(e) : (!ENTITY::IS_ENTITY_A_PED(e) || PED::IS_PED_A_PLAYER(e))) continue;
        if (dist2(ENTITY::GET_ENTITY_COORDS(e, FALSE), at) > radius * radius) continue;
        out.push_back(e);
    }
}

void scanNear(const Ped& me, const Vector3& at) {
    alignas(16) uint64_t peds[8] = {}, cars[8] = {};
    PED::GET_PED_NEARBY_PEDS(me, reinterpret_cast<Any>(peds), -1);
    readArray(peds, g_nearPeds, me, false, at, 6.f);
    PED::GET_PED_NEARBY_VEHICLES(me, reinterpret_cast<Any>(cars));
    readArray(cars, g_nearCars, me, true, at, 16.f);  // a trailer's centre can be 8 m from where you hit it
}

bool flinging(const Entity& e) {
    for (const Fling& f : g_flings)
        if (f.e == e) return true;
    return false;
}

// The record of `e`; `isNew` is true the first time it's seen near you (its damage flag may be from before).
Known& known(const Entity& e, uint64_t now, bool* isNew) {
    for (Known& k : g_known)
        if (k.e == e) {
            k.seen = now;
            *isNew = false;
            return k;
        }
    Known k{};
    k.e = e;
    k.seen = now;
    g_known.push_back(k);
    *isNew = true;
    return g_known.back();
}

Hash fistHash(const Ped& me) {
    const Hash h = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me);
    return h ? h : 0x5595784Fu;  // "Unarmed" in this build's weapon list (Kerosene)
}

// ---- where a punch landed, and what it does to a person ----------------------------------------------
enum Part { kBody, kHead, kArm, kLeg };
const char* const kPartName[] = {"body", "head", "arm", "leg"};

bool nearPed(const Vector3& w, const Vector3& root) {
    const float d = dist2(w, root);
    return d > 0.0001f && d < 2.5f * 2.5f;
}

Part partHit(const Entity& e, int* boneOut, float* heightOut) {
    alignas(8) uint64_t cell = 0;
    PED::GET_PED_LAST_DAMAGE_BONE(e, reinterpret_cast<Any>(&cell));
    const int bone = int(int32_t(uint32_t(cell & 0xFFFFFFFFull)));
    *boneOut = bone;
    *heightOut = -1.f;
    if (bone == 0) return kBody;
    // GTA V's and RDR2's head and neck numbers, in case GTA VI kept one of them.
    // GTA VI's head bone (a hashed number, seen at 1.5-1.65 m on head punches in 1.3.x's logs), and GTA V's and
    // RDR2's head and neck numbers in case some peds use them.
    const bool knownHead = bone == 885341815 || bone == 31086 || bone == 39317 || bone == 12844 || bone == 21030 ||
                           bone == 14283;
    const Vector3 root = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    Vector3 w = game::bone(e, bone);
    if (!nearPed(w, root)) {
        const int idx = PED::GET_PED_BONE_INDEX(e, bone);
        if (idx >= 0) w = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(e, idx);
    }
    if (!nearPed(w, root)) return knownHead ? kHead : kBody;
    const float above = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(e, FALSE);
    // Height of the bone above the ground (a standing adult: head 1.5-1.8 m, shoulders 1.4, hips 0.9).
    const float h = (above > 0.2f && above < 2.0f) ? w.z - (root.z - above) : w.z - root.z + 1.0f;
    *heightOut = h;
    const Vector3 local = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(e, w);
    if (knownHead || h > 1.52f) return kHead;
    if (h < 0.82f) return kLeg;
    if (std::fabs(local.x) > 0.24f) return kArm;
    return kBody;
}

void blood(const Entity& e, bool lots) {
    PED::APPLY_PED_DAMAGE_PACK(e, joaat("BigHitByVehicle"), 0.f, 1.f);
    if (lots) {
        PED::APPLY_PED_DAMAGE_PACK(e, joaat("Explosion_Large"), 0.f, 1.f);
        PED::APPLY_PED_DAMAGE_PACK(e, joaat("SCR_Torture"), 0.f, 1.f);
    }
}

// A punch with the force of the level wears a person down (see hurt: no one-hit kills since 2026-12-08).
// Where the punch landed is read at once (the game's last-damage record changes), what it does waits until the
// person is flying: in 1.3.1's play a killed person (head hits) never went loose and wasn't flung.
const Hit* g_ownHit = nullptr;  // where a move of another menu's moves's lands: it knows, the game doesn't
bool g_own = false;             // the punches and kicks are another menu's moves's now (ownMoves)
bool g_ownNow = false;          // and one of them is playing, or just did: a punch of the game's own that slips in between still counts
int g_level = 1;
Hit readHit(const Entity& e) {
    if (g_ownHit) return *g_ownHit;
    Hit hit;
    hit.part = partHit(e, &hit.bone, &hit.h);
    return hit;
}

void killPed(const Ped& me, const Entity& e) {
    ENTITY::SET_ENTITY_HEALTH(e, 0, me, FALSE, FALSE);
    PED::APPLY_DAMAGE_TO_PED(e, 10000, 0, me, FALSE, fistHash(me));  // (ped, damage, armour first, by, ?, weapon)
}

// No one-hit kills (Dev-gu, 2026-12-08): every punch still throws and ragdolls, but takes only a share of the
// person's health (Strong 34%, Super 40%, Hulk 45%, a head hit 50%). With Punches Can Kill on, the punch that would
// take them to nothing kills: about the third to the body, the second to the head. A person left alive is proof
// against everything while they fly and land (3 s), so the landing doesn't finish what the punch didn't.
constexpr int kPunchShare[3] = {34, 40, 45};

// A head burst (Dev-gu, 2026-12-18): at Superhuman's Hulk strength, every punch to the face bursts the head.
// What does it in this build (tried in game 2026-12-18): a Heavy Sniper Rifle round of yours (Fairview FF-50) into
// the head, silent, with the last flag set. EXPLODE_PED_HEAD, blasts and other guns' rounds left the head on (the
// 1.5.0 try used GTA V's Heavy Sniper number, which isn't a weapon here). Without the last flag the round missed.
constexpr Hash kHeavySniperVI = 0xF6F083A9u;
int g_burstLogs = 0;

bool burstHead(const Ped& me, const Entity& e) {
    static const int kHeadBone = int(joaat("skel_head"));
    const Vector3 h = game::bone(e, kHeadBone);
    const Vector3 m = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    float dx = m.x - h.x, dy = m.y - h.y;
    const float l = std::sqrt(dx * dx + dy * dy);
    if (l < 0.05f || dist2(h, ENTITY::GET_ENTITY_COORDS(e, FALSE)) > 2.5f * 2.5f) return false;  // no head to aim at
    dx /= l, dy /= l;
    const Vector3 from = vec(h.x + dx * 0.5f, h.y + dy * 0.5f, h.z), to = vec(h.x - dx * 0.2f, h.y - dy * 0.2f, h.z);
    MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, 1000, TRUE, kHeavySniperVI, me, FALSE, 300.f, TRUE);
    return true;
}

// The same for an arm or a leg (Dev-gu, 2026-12-19): the round goes into the limb your fist or foot met. A hit on the
// chest or belly takes the limb closest to it. It comes from the limb's outer side, so their body isn't in its way.
const char* burstLimb(const Ped& me, const Entity& e, const Hit& hit, uint64_t now) {
    struct Seg { const char* name; int a, b; };
    static const Seg kSegs[] = {
        {"left upper arm", int(joaat("skel_l_upperarm")), int(joaat("skel_l_forearm"))},
        {"left forearm", int(joaat("skel_l_forearm")), int(joaat("skel_l_hand"))},
        {"right upper arm", int(joaat("skel_r_upperarm")), int(joaat("skel_r_forearm"))},
        {"right forearm", int(joaat("skel_r_forearm")), int(joaat("skel_r_hand"))},
        {"left thigh", int(joaat("skel_l_thigh")), int(joaat("skel_l_calf"))},
        {"left shin", int(joaat("skel_l_calf")), int(joaat("skel_l_foot"))},
        {"right thigh", int(joaat("skel_r_thigh")), int(joaat("skel_r_calf"))},
        {"right shin", int(joaat("skel_r_calf")), int(joaat("skel_r_foot"))},
    };
    static const int kHipsB = int(joaat("skel_pelvis"));
    const Vector3 root = ENTITY::GET_ENTITY_COORDS(e, FALSE), m = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    // Where it landed: the bone the game names when that's an arm or a leg, else where your fists and feet just were.
    Vector3 at{};
    bool named = false;
    if ((hit.part == kArm || hit.part == kLeg) && hit.bone) {
        at = game::bone(e, hit.bone);
        named = nearPed(at, root);
    }
    const Seg* best = nullptr;
    Vector3 p{};
    float bestD = 1e9f;
    for (const Seg& s : kSegs) {
        const Vector3 a = game::bone(e, s.a), b = game::bone(e, s.b);
        if (!nearPed(a, root) || !nearPed(b, root)) continue;
        const Vector3 mid = vec((a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2);
        float d = 1e8f;
        if (named) {
            d = dist2(at, mid);
        } else {
            for (const LimbTrail& r : g_trail) {
                if (!r.at || now - r.at > 500) continue;
                for (int i = 0; i < 4; ++i)
                    if (r.ok[i]) d = std::min(d, dist2(r.p[i], mid));
            }
        }
        if (d < bestD) bestD = d, best = &s, p = mid;
    }
    if (!best) return nullptr;
    // Outward from their hips, and towards you.
    const Vector3 hips = game::bone(e, kHipsB);
    const Vector3 mid = nearPed(hips, root) ? hips : root;
    float ox = p.x - mid.x, oy = p.y - mid.y, tx = m.x - p.x, ty = m.y - p.y;
    const float ol = std::sqrt(ox * ox + oy * oy), tl = std::sqrt(tx * tx + ty * ty);
    if (ol > 0.03f) ox /= ol, oy /= ol; else ox = oy = 0.f;
    if (tl > 0.05f) tx /= tl, ty /= tl; else tx = ty = 0.f;
    float dx = ox + tx, dy = oy + ty, l = std::sqrt(dx * dx + dy * dy);
    if (l < 0.2f) dx = ox, dy = oy, l = std::sqrt(dx * dx + dy * dy);
    if (l < 0.05f) return nullptr;
    dx /= l, dy /= l;
    const Vector3 from = vec(p.x + dx * 0.5f, p.y + dy * 0.5f, p.z), to = vec(p.x - dx * 0.2f, p.y - dy * 0.2f, p.z);
    MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(from, to, 1000, TRUE, kHeavySniperVI, me, FALSE, 300.f, TRUE);
    return best->name;
}
constexpr int kHeadShare = 50;
constexpr uint64_t kSurviveMs = 3000;

// Returns whether the punch was lethal.
// The share is taken from their health before the hit (preHp): the game's own punch has already taken a bite by
// the time they're flying, and in the 13:25-13:49 play (Dev-gu, 2026-12-08) every first punch read as lethal.
bool hurt(const Ped& me, const Entity& e, int lv, const Hit& hit, int preHp = -1) {
    const Part part = Part(hit.part);
    const int bone = hit.bone;
    const float h = hit.h;
    const int mx0 = ENTITY::GET_ENTITY_MAX_HEALTH(e, FALSE), hpNow = ENTITY::GET_ENTITY_HEALTH(e);
    const int hp = std::max(hpNow, preHp);         // before the game's own punch, when known
    const int mx = std::max(mx0, hp);              // a max that reads 0 or below the health: the health is the max
    const int bite = mx * (part == kHead ? kHeadShare : kPunchShare[std::clamp(lv, 0, 2)]) / 100;
    // At Hulk strength, every punch to the face bursts the head (Hulk Head Bursts, on by default). It's the kill itself: the round has to be what kills them, or the head stays on.
    const bool burst = hit.burst;
    const bool lethal = burst || (g_opt.punchesKill && (hp <= 0 || hp - bite <= 0));
    if (burst) {
        if (part == kHead && g_burstLogs < 16) ++g_burstLogs, logf("strength: head burst (a Hulk punch to the face)");
    } else if (lethal) {
        killPed(me, e);
    } else if (hp > 0) {
        ENTITY::SET_ENTITY_HEALTH(e, std::max(1, hp - bite), me, FALSE, FALSE);
        shield(e, GetTickCount64(), kSurviveMs);
    }
    // As much blood as before: lots on a head, on an arm or leg at Super and Hulk, and on anything at Hulk.
    if (g_opt.blood) blood(e, part == kHead || ((part == kArm || part == kLeg) && lv >= 1) || lv >= 2);
    if (lethal && g_opt.blood) GRAPHICS::_ADD_BLOOD_POOLS_FOR_PED(e);
    if (g_hitLogs < 16) {
        ++g_hitLogs;
        logf("strength: hit the %s (bone %d, %.2f m up), health %d before, %d now, max %d, takes %d%s", kPartName[part], bone, h,
             preHp, hpNow, mx0, bite, lethal ? ", killed" : ", hurt");
    }
    return lethal;
}

// A vehicle's body box from its model (GET_MODEL_DIMENSIONS), when it looks like a vehicle's: trailers, trucks and
// buses too (up to 25 m long). False: use a car's size.
bool modelBox(const Entity& car, float* x0, float* x1, float* y0, float* y1) {
    const uint64_t model = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, car);  // GET_ENTITY_MODEL
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, model, &mn[0], &mx[0]);  // (model, Vector3* min, Vector3* max)
    const float w = mx[0] - mn[0], l = mx[1] - mn[1];
    if (!(w > 0.8f && w < 6.f && l > 1.5f && l < 25.f && mn[0] < 0.f && mx[0] > 0.f && mn[1] < 0.f && mx[1] > 0.f)) return false;
    *x0 = mn[0], *x1 = mx[0], *y0 = mn[1], *y1 = mx[1];
    return true;
}

// ---- enough punches blow a car up (Dev-gu, 2026-12-07) ---------------------------------------------------
struct CarHits {
    Entity car;
    int n;
    uint64_t last;
};
std::vector<CarHits> g_carHits;
int g_blowLogs = 0;
// Counts a punch on a working car; true when it's the one that blows it up (Advanced: Car Hits to Explode).
bool countCarHit(const Entity& car, uint64_t now) {
    const int need = g_opt.hitsToExplode;
    if (need <= 0) return false;
    g_carHits.erase(std::remove_if(g_carHits.begin(), g_carHits.end(), [&](const CarHits& h) {
                        return now - h.last > 30000 || !ENTITY::DOES_ENTITY_EXIST(h.car);
                    }), g_carHits.end());
    for (CarHits& h : g_carHits)
        if (h.car == car) {
            if (now - h.last < 500) return false;  // 1.16.1: the game's damage for the hit that just threw it
            h.last = now;
            if (++h.n < need) return false;
            h.n = 0;
            return true;
        }
    if (g_carHits.size() >= 32) g_carHits.erase(g_carHits.begin());
    g_carHits.push_back({car, 1, now});
    return need <= 1;
}
void blowUp(const Ped& me, const Entity& car, uint64_t now) {
    guardMe(me, now);  // you're blast-proof and can't be floored for 1.5 s
    // Let go of what the dents hold up (lifted health, engine and tank), so it can burn and explode.
    for (size_t i = 0; i < g_protected.size(); ++i)
        if (g_protected[i].car == car) {
            ENTITY::SET_ENTITY_MAX_HEALTH(car, g_protected[i].oldMax);
            ENTITY::SET_ENTITY_HEALTH(car, 1, Entity{}, FALSE, FALSE);
            g_protected.erase(g_protected.begin() + i);
            break;
        }
    for (Fling& f : g_flings)
        if (f.e == car) f.engineKeep = 0.f;
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_DAMAGE(car, FALSE);
    VEHICLE::SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE(car, TRUE);
    VEHICLE::EXPLODE_VEHICLE(car, TRUE, FALSE, Entity{});
    g_pendingBlows.push_back({car, now + 1500});
}

// ---- a dent where you hit a car ----------------------------------------------------------------------
void dent(const Ped& me, const Entity& car, int lv, uint64_t now, float* engineKeep, float force) {
    // 1.3.0's cars blew up from the blast, 1.3.1's (invincible) didn't dent: now its health is lifted for 4 s.
    VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(car, TRUE);
    VEHICLE::SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE(car, FALSE);
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_DAMAGE(car, TRUE);
    const float engine = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(car);
    *engineKeep = std::max(150.f, engine * 0.7f);
    bool held = false;
    for (Protected& p : g_protected)
        if (p.car == car) p.until = now + 4000, held = true;
    if (!held && g_protected.size() < 16) {
        const int mx = ENTITY::GET_ENTITY_MAX_HEALTH(car, FALSE), hp = ENTITY::GET_ENTITY_HEALTH(car);
        g_protected.push_back({car, now + 4000, *engineKeep, mx > 0 ? mx : 1000, hp > 0 ? hp : 1000});
        ENTITY::SET_ENTITY_MAX_HEALTH(car, kLiftedHealth);
        ENTITY::SET_ENTITY_HEALTH(car, kLiftedHealth, Entity{}, FALSE, FALSE);
    }
    VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(car, 1000.f);
    // The point on the car's side nearest you: your place in the car's own axes, held inside a car-sized box,
    // then a little into the panel, away from you.
    const Vector3 a = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    const Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, a);
    float bx0 = -0.95f, bx1 = 0.95f, by0 = -2.3f, by1 = 2.3f;
    modelBox(car, &bx0, &bx1, &by0, &by1);  // a trailer or a truck: its own length and width
    Vector3 s = vec(std::clamp(l.x, bx0, bx1), std::clamp(l.y, by0, by1), std::clamp(l.z, -0.3f, 0.5f));
    const float ox = l.x - s.x, oy = l.y - s.y, ol = std::sqrt(ox * ox + oy * oy);
    if (ol > 0.01f) s.x -= ox / ol * 0.15f, s.y -= oy / ol * 0.15f;
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, s);
    guardMe(me, now);
    for (const Entity& o : g_nearCars)
        if (!(o == car) && ENTITY::DOES_ENTITY_EXIST(o)) shield(o, now);
    for (const Entity& o : g_nearPeds)
        if (ENTITY::DOES_ENTITY_EXIST(o)) shield(o, now);
    const float size = float(std::clamp(g_opt.dentPct, 10, 1000)) / 100.f;  // Advanced: Dent Size
    FIRE::ADD_EXPLOSION(at, 0, kDentSize[lv] * force * size, FALSE, TRUE, kDentShake[lv] * force * size);
    // Glass and doors on the side you hit (the game's numbering: 0 front left, 1 front right, 2 rear left,
    // 3 rear right; doors 4 bonnet, 5 boot).
    const bool right = l.x > 0, front = l.y > 0;
    const int corner = (front ? 0 : 2) + (right ? 1 : 0);
    if (lv >= 1 && force > 0.9f) VEHICLE::REMOVE_VEHICLE_WINDOW(car, corner);
    if (lv >= 2 && force > 0.9f) VEHICLE::SET_VEHICLE_DOOR_BROKEN(car, std::fabs(s.y) > by1 - 0.2f || s.y < by0 + 0.2f ? (front ? 4 : 5) : corner, FALSE);
    const float body = VEHICLE::GET_VEHICLE_BODY_HEALTH(car);
    if (body > 0.f) VEHICLE::SET_VEHICLE_BODY_HEALTH(car, std::max(50.f, body - 250.f * float(lv + 1) * force));
}

// Holding a gun (not a fist or a melee weapon): its melee move is a whip with the butt.
bool gunInHand(const Ped& me) {
    alignas(8) uint64_t w = 0;
    WEAPON::GET_CURRENT_PED_WEAPON(me, reinterpret_cast<Any>(&w), 0, TRUE);
    const Hash h = Hash(w & 0xFFFFFFFFull);
    return h != 0 && h != fistHash(me) && !WEAPON::IS_WEAPON_MELEE_WEAPON(h);
}

// The head burst is shot the moment the punch is counted, before they're thrown (1.15.1: Dev-gu punched a crowd,
// mostly in the face, and only one head burst; the log showed the round fired as they flew at 25 m/s, so it
// missed and two "burst" people landed alive). A fist or foot that touched their face counts as a face punch
// too, whatever bone the game's own record names (it named the hips for a fist that met them 0.44 m up).
void earlyBurst(const Ped& me, Fling& f, int lv, uint64_t now) {
    if (f.hit.burst || lv < 2 || (!g_opt.headBursts && !g_opt.limbBursts)) return;
    // A shove has no hit of its own: it counts here when a fist or foot of yours really swung.
    const bool shove = f.hit.part < 0;
    if (shove && (!g_opt.limbBursts || !swungLately(now, 900))) return;
    if (ENTITY::IS_ENTITY_DEAD(f.e) || ENTITY::GET_ENTITY_HEALTH(f.e) <= 0) return;
    bool face = f.hit.part == kHead;
    if (!face && !g_ownHit) limbTouch(f.e, now, 500, &face);
    if (face && g_opt.headBursts) {
        f.hit.burst = burstHead(me, f.e);
        if (f.hit.burst || !shove) f.hit.part = kHead;
        return;
    }
    if (face || !g_opt.limbBursts) return;  // a face punch with Head Bursts off: just a punch
    if (const char* limb = burstLimb(me, f.e, f.hit, now)) {
        f.hit.burst = true;
        if (f.hit.part < 0 || f.hit.part == kBody) f.hit.part = std::strstr(limb, "arm") ? kArm : kLeg;
        static int s_logs = 0;
        if (s_logs < 40) ++s_logs, logf("strength: limb burst: the %s (%s)", limb, f.why);
    }
}

void startFling(const Ped& me, const Entity& e, bool car, const char* why, int lv, uint64_t now, bool obj = false) {
    const bool punch = std::strncmp(why, "punch", 5) == 0;
    g_punchFlungAt = now;
    // The punch that blows the car up still dents and throws it (below); it goes up as this returns.
    struct BlowAfter {
        const Ped& me;
        const Entity& e;
        uint64_t now;
        bool on;
        ~BlowAfter() { if (on) blowUp(me, e, now); }
    } blowAfter{me, e, now, car && punch && ENTITY::IS_ENTITY_A_VEHICLE(e) && !ENTITY::IS_ENTITY_DEAD(e) && countCarHit(e, now)};
    for (Fling& f : g_flings)
        if (f.e == e) {  // already on its way (a shove the punch's damage came after): just the damage
            if (punch && std::strncmp(f.why, "punch", 5) != 0) {
                f.why = "shove, then punch";
                if (car && !obj && g_opt.dents) dent(me, e, lv, now, &f.engineKeep, 1.f);
                else f.hit = readHit(e), earlyBurst(me, f, lv, now);
            }
            return;
        }
    // Switched off in the pause menu (Throw People / Cars / Objects): a punch still dents, hurts or kills, but
    // nothing is thrown, and a shove does nothing.
    const bool allowed = car ? (obj ? g_opt.throwObjects : g_opt.throwCars) : g_opt.throwPeople;
    if (!allowed) {
        if (!punch) return;
        guardMe(me, now);
        if (car && !obj && g_opt.dents) {
            float keep = 0.f;
            dent(me, e, lv, now, &keep, 1.f);
        } else if (!car) {
            const Hit h = readHit(e);
            if (h.part >= 0) hurt(me, e, lv, h);
        }
        return;
    }
    if (g_flings.size() >= 8) return;
    guardMe(me, now);
    const Vector3 a = ENTITY::GET_ENTITY_COORDS(me, FALSE), b = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    float dx = b.x - a.x, dy = b.y - a.y;
    float l = std::sqrt(dx * dx + dy * dy);
    if (l < 0.2f) {  // on top of each other: use the way you face
        const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
        dx = f.x, dy = f.y;
        l = std::sqrt(dx * dx + dy * dy);
    }
    if (l < 0.01f) return;
    float keep = 0.f;
    Hit hit;
    if (car) {
        if (!obj && g_opt.dents) dent(me, e, lv, now, &keep, punch ? 1.f : 0.6f);  // a shove is a lot of force too
        vh::invoke<void>(kSetEntityDynamic, e, TRUE);
        vh::invoke<void>(kActivatePhysics, e);
    } else {
        PED::SET_PED_CAN_RAGDOLL(e, TRUE);
        PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(e, TRUE);
        if (punch) hit = readHit(e);
    }
    // A whip with a gun's butt hits less hard and flatter than a fist (Dev-gu, 1.4.0's play).
    const bool whip = punch && gunInHand(me);
    if (!car) g_personLast = e, g_personAt = now;
    Fling fl{e, car, obj, why, dx / l, dy / l, b, 0, 0, false, 0.f, keep, hit, false, whip ? 0.55f : 1.f,
             whip ? 0.15f : car ? kCarUp : kPedUp, -1};
    if (!car && !PED::IS_PED_RAGDOLL(e) && knockable(e)) {  // in a fight: into a ragdoll now, not next frame
        // Locked on in a fist fight, the game's paired melee move holds them on their feet until it ends, so the
        // throw came late (2026-12-07 log: "limp late", one "never limp"). That move is cleared first.
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(e, FALSE, FALSE);
        vh::invoke<void>(kTaskKnockedOut, e, 1.0f, FALSE);
        fl.knockedOut = true;
    }
    if (!car && punch && g_opt.spinPct > 0) {
        // The turn: where the fist or foot met them, from their middle, crossed with the way it pushed. A hit to the
        // head tips them over backwards, one to the legs takes their feet away, one off to a side twists them.
        Vector3 r = vec(0, 0, hit.h > 0.f ? hit.h - 1.0f : 0.25f);
        Vector3 push = vec(fl.dx, fl.dy, 0.15f);
        const char* with = "no limb";
        if (swungLately(now, 700) && g_limbIdx >= 0) {
            const Limb& l = g_limbs[g_limbIdx];
            with = l.name;
            const Vector3 c = vec(l.at.x - b.x, l.at.y - b.y, l.at.z - b.z);
            if (c.x * c.x + c.y * c.y < 1.3f * 1.3f) {
                // only how far to the side it is of the line from you to them (the rest is reach, not where it hit)
                const float side = std::clamp(c.x * fl.dy - c.y * fl.dx, -0.35f, 0.35f);
                r = vec(side * fl.dy, -side * fl.dx, std::clamp(c.z, -0.9f, 0.75f));
            }
            push = vec(push.x + 0.6f * g_limbDir.x, push.y + 0.6f * g_limbDir.y, push.z + 0.6f * g_limbDir.z);
        }
        const float pl = std::sqrt(push.x * push.x + push.y * push.y + push.z * push.z);
        const float s = (lv == 0 ? 13.f : lv == 1 ? 17.f : 22.f) * fl.power * float(std::clamp(g_opt.spinPct, 0, 300)) / 100.f / std::max(0.1f, pl);
        Vector3 w = vec((r.y * push.z - r.z * push.y) * s, (r.z * push.x - r.x * push.z) * s, (r.x * push.y - r.y * push.x) * s);
        const float wl = std::sqrt(w.x * w.x + w.y * w.y + w.z * w.z), most = 25.f;
        if (wl > most) w = vec(w.x * most / wl, w.y * most / wl, w.z * most / wl);
        fl.spin = w;
        if (g_flingLogs < 60)
            logf("strength: %s at %.1f m/s, met them %.2f m up from the middle, %.2f m to the side: turn %.1f rad/s", with, g_limbTop, r.z,
                 std::sqrt(r.x * r.x + r.y * r.y), std::min(wl, most));
    }
    g_flings.push_back(fl);
    if (!car) earlyBurst(me, g_flings.back(), lv, now);
}

// Turns a limp body, and measures how far it has turned (hips to head).
void spinBody(Fling& f) {
    static const int kHips = int(joaat("skel_pelvis")), kHead = int(joaat("skel_head"));
    const Vector3 a = game::bone(f.e, kHips), b = game::bone(f.e, kHead);
    Vector3 ax = vec(b.x - a.x, b.y - a.y, b.z - a.z);
    const float l = std::sqrt(ax.x * ax.x + ax.y * ax.y + ax.z * ax.z);
    if (l > 0.1f && l < 2.f) {
        ax = vec(ax.x / l, ax.y / l, ax.z / l);
        if (f.axis.x || f.axis.y || f.axis.z)
            f.turned += std::acos(std::clamp(ax.x * f.axis.x + ax.y * f.axis.y + ax.z * f.axis.z, -1.f, 1.f)) * 57.3f;
        f.axis = ax;
    }
    const Vector3& w = f.spin;
    if (f.spins >= 10 || (!w.x && !w.y && !w.z)) return;
    ++f.spins;
    if (g_spinMode == 1) {
        ENTITY::SET_ENTITY_ANGULAR_VELOCITY(f.e, w);
    } else if (g_spinMode == 2) {
        const Vector3 p = vec(ax.x * 0.6f, ax.y * 0.6f, ax.z * 0.6f);
        const float k = 0.25f;
        const Vector3 v = vec((w.y * p.z - w.z * p.y) * k, (w.z * p.x - w.x * p.z) * k, (w.x * p.y - w.y * p.x) * k);
        ENTITY::APPLY_FORCE_TO_ENTITY(f.e, 1, v, p, 0, FALSE, FALSE, TRUE, FALSE, TRUE);
        ENTITY::APPLY_FORCE_TO_ENTITY(f.e, 1, vec(-v.x, -v.y, -v.z), vec(-p.x, -p.y, -p.z), 0, FALSE, FALSE, TRUE, FALSE, TRUE);
    }
}

void finish(const Fling& f, float T) {
    if (g_flingLogs >= 60) return;  // enough lines per session to tune the strength from one play
    ++g_flingLogs;
    const Vector3 now = ENTITY::GET_ENTITY_COORDS(f.e, FALSE);
    logf("strength: %s %s: moved %.1f m in %d frames, top speed %.1f m/s (asked %.0f), velocity given %d times%s%s%s%s",
         f.obj ? "object" : f.car ? "car" : "person", f.why, std::sqrt(dist2(now, f.start)), f.frame, f.best, T, f.velocitySets,
         f.car ? "" : f.knockedOut ? ", knocked out first" : "",
         f.car ? "" : f.looseAt >= 0 ? (f.looseAt <= 2 ? ", limp at once" : f.looseAt <= 8 ? ", limp within 8 frames" : ", limp late") : ", never limp",
         f.engineKeep > 0.f ? ", dented" : "",
         f.car ? "" : PED::IS_PED_DEAD_OR_DYING(f.e, TRUE) ? ", dead" : ", alive");
    if (!f.car) logf("strength: their body turned %.0f degrees", f.turned);
}

void tickFlings(const Ped& me, int level) {
    const int lv = std::clamp(level, 0, 2);
    for (size_t i = 0; i < g_flings.size();) {
        Fling& f = g_flings[i];
        if (!ENTITY::DOES_ENTITY_EXIST(f.e)) {
            g_flings.erase(g_flings.begin() + i);
            continue;
        }
        const int pct = std::clamp(f.car ? g_opt.carForcePct : g_opt.pedForcePct, 10, 1000);  // Advanced: Throw Force
        const float T = (f.car && !f.obj ? kCarSpeed[lv] : kPedSpeed[lv]) * f.power * float(pct) / 100.f, up = f.up;
        const float sp = ENTITY::GET_ENTITY_SPEED(f.e);
        f.best = std::max(f.best, sp);
        const Vector3 v = vec(f.dx * T, f.dy * T, T * up);
        if (f.car) {
            if (f.frame < kCarFrames) {
                if (f.frame == 0 || sp < T * 0.8f) {
                    if (f.frame % 2 == 0) vh::invoke<void>(kActivatePhysics, f.e);
                    ENTITY::SET_ENTITY_VELOCITY(f.e, v);
                    if (f.frame < 2 && (f.spin.x || f.spin.y || f.spin.z)) ENTITY::SET_ENTITY_ANGULAR_VELOCITY(f.e, f.spin);
                    ++f.velocitySets;
                }
            }
            if (f.engineKeep > 0.f && VEHICLE::GET_VEHICLE_ENGINE_HEALTH(f.e) < f.engineKeep)
                VEHICLE::SET_VEHICLE_ENGINE_HEALTH(f.e, f.engineKeep);  // dented, not burning
        } else if (f.velocitySets == 0 || (f.velocitySets < 3 && sp < T * 0.5f)) {
            const bool loose = PED::IS_PED_RAGDOLL(f.e) != FALSE;
            if (loose && f.looseAt < 0) f.looseAt = f.frame;
            if (loose) {
                ENTITY::SET_ENTITY_VELOCITY(f.e, v);
                ++f.velocitySets;
            } else if (!f.knockedOut) {  // in a fight: drop them into a ragdoll first
                if (knockable(f.e)) vh::invoke<void>(kTaskKnockedOut, f.e, 1.0f, FALSE);
                f.knockedOut = true;
            } else if (f.frame < kPedFrames) {
                if (f.frame == 3 && knockable(f.e)) {  // still on their feet: once more, from a clean slate
                    TASK::CLEAR_PED_TASKS_IMMEDIATELY(f.e, FALSE, FALSE);
                    vh::invoke<void>(kTaskKnockedOut, f.e, 1.0f, FALSE);
                }
                const float k = std::min(30.f, 0.5f * std::pow(1.5f, float(f.frame)));
                ENTITY::APPLY_FORCE_TO_ENTITY(f.e, 0, vec(f.dx * k, f.dy * k, up * k), vec(0, 0, 0), 0, FALSE, TRUE,
                                              TRUE, FALSE, TRUE);
            }
        }
        if (!f.car && f.looseAt >= 0) spinBody(f);
        if (!f.car && f.hit.part >= 0 && (f.velocitySets > 0 || f.frame >= kPedFrames)) {
            f.kill = hurt(me, f.e, lv, f.hit, f.preHp);  // flying now (or never will be): now the kill
            f.hit.part = -1;
        }
        // In 1.3.2 people killed mid-knockout often got up alive: the kill is repeated until it takes.
        if (f.kill && f.frame % 8 == 7 && !PED::IS_PED_DEAD_OR_DYING(f.e, TRUE)) killPed(me, f.e);
        if (++f.frame < kMeasureFrames + (f.car ? 0 : kPedFrames - kCarFrames)) {
            ++i;
            continue;
        }
        finish(f, T);
        g_flings.erase(g_flings.begin() + i);
    }
}

bool inFront(const Ped& me, const Vector3& at, const Entity& e, float reach) {
    const Vector3 b = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    if (dist2(b, at) > reach * reach) return false;
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
    const float dx = b.x - at.x, dy = b.y - at.y, l = std::sqrt(dx * dx + dy * dy);
    return l < 0.5f || (dx * f.x + dy * f.y) / l > 0.3f;  // roughly in front of you
}

// A car's body box from its model (GET_MODEL_DIMENSIONS), kept when it looks like a vehicle's; else 1.9 x 4.6 m.
void carBox(const Entity& car, Known& k) {
    if (k.box) return;
    k.box = true;
    const uint64_t model = vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, car);  // GET_ENTITY_MODEL
    alignas(16) float mn[8] = {}, mx[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, model, &mn[0], &mx[0]);  // (model, Vector3* min, Vector3* max)
    const float w = mx[0] - mn[0];
    k.narrow = w > 0.05f && w < 1.3f;
    modelBox(car, &k.bx0, &k.bx1, &k.by0, &k.by1);
}

// How far you are from the side of a car (its body box), and whether you face it.
float carGap(const Ped& me, const Entity& car, const Known& k, bool* facing) {
    const Vector3 a = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    const Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, a);
    const float ox = std::max({0.f, k.bx0 - l.x, l.x - k.bx1}), oy = std::max({0.f, k.by0 - l.y, l.y - k.by1});
    const Vector3 b = ENTITY::GET_ENTITY_COORDS(car, FALSE), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
    const float dx = b.x - a.x, dy = b.y - a.y, dl = std::sqrt(dx * dx + dy * dy);
    *facing = dl < 0.5f || (dx * f.x + dy * f.y) / dl > 0.2f;
    return std::sqrt(ox * ox + oy * oy);
}

// 1.16.1 (Dev-gu, 2026-12-18: "a slight delay from kicking and pushing vehicles"): the game records no damage for most
// kicks and punches at a car's body, and those waited for kPressWait. Now the car goes when your fist or foot meets its
// body box: as the swing slows down against it, 80 ms after the first touch at the latest.
constexpr float kCarTouch = 0.2f;      // m from the box: a hand or foot bone is that far from its knuckles or toes
constexpr uint64_t kCarTouchMost = 80;
constexpr uint64_t kCarPressWait = 250, kCarSettle = 120;  // a swing that never came that close: once it's over
uint64_t g_carTouchAt = 0;             // when this press's swing first met g_carTouch
Entity g_carTouch;
Entity carContact(const Ped& me, uint64_t now) {
    if (g_carTouchAt && g_carTouchAt < g_pressAt) g_carTouchAt = 0;
    if (!g_limbAt || g_limbAt < g_pressAt || g_limbIdx < 0) return Entity{};
    const Limb& l = g_limbs[g_limbIdx];
    if (!g_carTouchAt && l.has && now - g_limbAt < 60) {
        float best = kCarTouch;
        for (const Entity& e : g_nearCars) {
            if (!ENTITY::DOES_ENTITY_EXIST(e) || flinging(e)) continue;
            bool isNew = false, facing = false;
            Known& k = known(e, now, &isNew);
            carBox(e, k);
            if (carGap(me, e, k, &facing) > 1.2f || !facing) continue;
            const Vector3 c = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(e, l.at);
            const float ox = std::max({0.f, k.bx0 - c.x, c.x - k.bx1}), oy = std::max({0.f, k.by0 - c.y, c.y - k.by1});
            const float d = std::sqrt(ox * ox + oy * oy);
            if (d < best) best = d, g_carTouch = e, g_carTouchAt = now;
        }
    }
    if (!g_carTouchAt) return Entity{};
    const float sp = std::sqrt(l.vel.x * l.vel.x + l.vel.y * l.vel.y + l.vel.z * l.vel.z);
    if (sp > 0.7f * g_limbTop && now - g_carTouchAt < kCarTouchMost) return Entity{};
    return ENTITY::DOES_ENTITY_EXIST(g_carTouch) && !flinging(g_carTouch) ? g_carTouch : Entity{};
}

// The press being followed (g_pressAt): once kPressWait is over and it threw nothing, what it should have hit.
Entity followPress(const Ped& me, const Vector3& at, uint64_t now, bool melee, bool shot, bool vehicleUse) {
    if (g_ownNow) return g_pressAt = 0, g_pressDown = true, Entity{};
    const bool down = attackPressed() || closePressed();
    if (down && !g_pressDown && !g_pressAt) g_pressAt = now, g_pressMelee = false, g_pressClose = closePressed();
    g_pressDown = down;
    if (!g_pressAt) return Entity{};
    g_pressMelee = g_pressMelee || melee || PED::IS_PED_IN_MELEE_COMBAT(me);
    const char* drop = PED::IS_PED_JUMPING(me) || ENTITY::IS_ENTITY_IN_AIR(me) ? "jump"
                     : shot || WEAPON::IS_PED_ARMED(me, 6)                     ? "gun"
                     : vehicleUse                                             ? "vehicle"
                     : PED::IS_PED_RAGDOLL(me)                                ? "down"
                     : g_punchFlungAt >= g_pressAt                            ? "thrown"
                                                                              : nullptr;
    const bool swung = g_limbAt && g_limbAt >= g_pressAt;
    bool alone = true;  // nobody close: a swing with X can only be meant for a vehicle
    for (const Entity& e : g_nearPeds)
        if (ENTITY::DOES_ENTITY_EXIST(e) && !ENTITY::IS_ENTITY_DEAD(e) && !PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE) &&
            dist2(ENTITY::GET_ENTITY_COORDS(e, FALSE), at) < 1.6f * 1.6f) alone = false;
    const bool carPress = g_pressClose && alone;
    if (!drop && carPress) {
        const Entity c = carContact(me, now);
        if (c.valid()) {
            logf("strength: your %s met a vehicle: thrown %lld ms after the press, %lld ms after the touch", g_limbs[g_limbIdx].name,
                 (long long)(now - g_pressAt), (long long)(now - g_carTouchAt));
            g_pressAt = 0;
            return c;
        }
    }
    const uint64_t wait = carPress ? kCarPressWait : kPressWait, settle = carPress ? kCarSettle : kSwingSettle;
    if (!drop && !(now - g_pressAt >= wait && swung && now - g_limbAt >= settle) && now - g_pressAt < kPressMost) return Entity{};
    const uint64_t pressAge = now - g_pressAt;
    g_pressAt = 0;
    // 1.14.1: a car on its roof or side right in front of you (Dev-gu, 2026-12-17: kicking a flipped car did
    // nothing). The game plays no kick at one, so no fist or foot moves and nothing was thrown: the press itself is
    // the kick, a car on its wheels still needs a real swing. Wrecks count too (a flipped car is often one).
    if (!drop && !swung) {
        Entity flipped;
        float gapBest = 1.2f;
        for (const Entity& e : g_nearCars) {
            if (!ENTITY::DOES_ENTITY_EXIST(e) || flinging(e)) continue;
            const Vector3 o = ENTITY::GET_ENTITY_COORDS(e, FALSE), u = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, vec(0.f, 0.f, 1.f));
            if (u.z - o.z > 0.5f) continue;  // on its wheels
            bool isNew = false, facing = false;
            Known& k = known(e, now, &isNew);
            carBox(e, k);
            const float gap = carGap(me, e, k, &facing);
            if (facing && gap < gapBest) gapBest = gap, flipped = e;
        }
        if (flipped.valid()) {
            logf("strength: a press at a car on its roof or side %.1f m away: counted as a kick", gapBest);
            return flipped;
        }
    }
    if (drop || !swung) {  // no fist or foot of yours moved: nobody was hit
        if (g_oneLogs < 20 && (!drop || drop[0] == 'j')) ++g_oneLogs, logf("strength: a press with no swing of yours (%s): nobody was hit", drop ? drop : "no fist or foot moved");
        return Entity{};
    }
    Entity best;
    float bestD = 1.6f;
    // Someone: only in a fight or a melee move (X next to people can also be a greeting).
    g_pressFace = false;
    if (g_pressMelee) for (const Entity& e : g_nearPeds) {
        if (!ENTITY::DOES_ENTITY_EXIST(e) || ENTITY::IS_ENTITY_DEAD(e) || bodyguards::isBodyguard(e)) continue;
        if (PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE) || e == PLAYER::VI_GET_SECONDARY_PLAYER_PED()) continue;
        const Vector3 pe = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        const float d = std::sqrt(dist2(pe, at));
        // 1.14.1: the fist or foot has to have reached them (Dev-gu, 2026-12-17: people flew on a swing that
        // never met them, so their hit didn't play out).
        // 1.15.1: and touched them, not just came near (a fist within 0.4 m of their head or body).
        bool face = false;
        const float touch = limbTouch(e, now, 1200, &face);
        if (d < bestD && inFront(me, at, e, 1.6f) && touch < 0.4f) best = e, bestD = d, g_pressFace = face;
        else if (d < bestD && g_oneLogs < 20) ++g_oneLogs, logf("strength: a press near someone %.1f m away, but no fist or foot of yours touched them (closest %.2f m): not thrown", d, touch);
    }
    float gapBest = 99.f;
    if (!best.valid() && g_pressClose)
        for (const Entity& e : g_nearCars) {
            if (!ENTITY::DOES_ENTITY_EXIST(e) || ENTITY::IS_ENTITY_DEAD(e)) continue;
            bool isNew = false, facing = false;
            Known& k = known(e, now, &isNew);
            carBox(e, k);
            const float gap = carGap(me, e, k, &facing);
            if (facing && gap < gapBest) gapBest = gap, best = gap <= 0.9f ? e : Entity{};
        }
    logf("strength: a press threw nothing in %lld ms: melee %d, fight %d, %.1f m/s, person %.1f m, vehicle %.1f m: %s", (long long)pressAge, g_pressMelee ? 1 : 0,
         PED::IS_PED_IN_MELEE_COMBAT(me) ? 1 : 0, ENTITY::GET_ENTITY_SPEED(me), bestD < 1.6f ? bestD : -1.f, gapBest < 99.f ? gapBest : -1.f,
         best.valid() ? "counted as a hit" : "nothing in front");
    return best;
}

// ---- everything else in reach: wrecks, props, whatever the nearby lists leave out ------------------------
// 1.3.3's play: a kicked wreck didn't move (wrecks aren't handled by the car code, props weren't handled at all).
// Three short rays from you (chest, waist, shin height, 1.4 m ahead) find what's right in front of you; then what
// you strike (its damage flag) or knock moving away from you is thrown. Ped rays are left to the people code.
struct Touch {
    Entity e;
    uint64_t seen;
    Vector3 pos;
    uint64_t posAt;
    float speed;
};
std::vector<Touch> g_touch;

bool inList(const std::vector<Entity>& v, const Entity& e) {
    for (const Entity& x : v)
        if (x == e) return true;
    return false;
}

Entity probe(const Ped& me, const Vector3& from, const Vector3& to) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, me, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    // GET_SHAPE_TEST_RESULT (handle, &hit, &end, &normal, &entity): status 2 is done (Kerosene, seen in game).
    const uint32_t st = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, &hit[0], &end[0], &normal[0], &ent[0], FALSE);
    Entity e;
    if (st == 2 && (hit[0] & 0xFF)) {
        e.a = ent[0];
        e.b = ent[1];
    }
    return e;
}

void tickTouch(const Ped& me, const Vector3& at, uint64_t now, int lv, bool shotRecently, bool swing,
               bool nearVehicleUse) {
    const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
    // Head, chest, waist and shin height (at is about 1 m off the ground): a trailer's box is above your waist,
    // and the lower rays only met its wheels.
    const float heights[4] = {0.75f, 0.35f, 0.f, -0.55f};
    for (float z : heights) {
        const Entity e = probe(me, vec(at.x, at.y, at.z + z), vec(at.x + fw.x * 1.6f, at.y + fw.y * 1.6f, at.z + z));
        if (!e.valid() || e == me || !ENTITY::DOES_ENTITY_EXIST(e) || ENTITY::IS_ENTITY_A_PED(e)) continue;
        bool known = false;
        for (Touch& t : g_touch)
            if (t.e == e) t.seen = now, known = true;
        if (known || g_touch.size() >= 8) continue;
        Touch t{};
        t.e = e;
        t.seen = now;
        g_touch.push_back(t);
        ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(e);  // a flag from before it was in front of you doesn't count
    }
    for (Touch& t : g_touch) {
        if (!ENTITY::DOES_ENTITY_EXIST(t.e) || flinging(t.e)) continue;
        const bool veh = ENTITY::IS_ENTITY_A_VEHICLE(t.e) != FALSE;
        const bool wreck = veh && ENTITY::IS_ENTITY_DEAD(t.e);
        if (veh && !wreck && inList(g_nearCars, t.e)) continue;  // a working car: the car code has it
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(t.e, FALSE);
        const float speed = ENTITY::GET_ENTITY_SPEED(t.e), before = t.speed;
        const float rx = p.x - at.x, ry = p.y - at.y, rl = std::sqrt(rx * rx + ry * ry);
        float away = 0.f;
        if (t.posAt && now > t.posAt && rl > 0.05f)
            away = ((p.x - t.pos.x) * rx + (p.y - t.pos.y) * ry) / rl / (float(now - t.posAt) / 1000.f);
        const bool tracked = t.posAt != 0;
        t.pos = p;
        t.posAt = now;
        t.speed = speed;
        const char* why = nullptr;
        if (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(t.e, me, TRUE, FALSE)) {
            ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(t.e);
            // a burning wreck keeps taking damage "from you" after a Molotov: only a move of yours counts (1.5.3)
            const bool burning = FIRE::IS_ENTITY_ON_FIRE(t.e) || FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(p, 5.f) > 0;
            // 1.6.0: a move of yours always (walking into a bin or a sign "damages" it too)
            (void)burning;
            if (!shotRecently && recentMove(now)) why = "punch";
        } else if (tracked && before < 0.15f && speed > 0.3f && away > 0.15f && rl < 3.5f && swing && !nearVehicleUse &&
                   g_opt.shoves) {
            why = "knock";  // your melee move set it moving (1.6.2: not just walking into it)
        }
        if (!why) continue;
        if (!veh && ENTITY::_IS_ENTITY_FROZEN(t.e)) continue;  // bolted down (poles, signs): stays put
        startFling(me, t.e, true, why, lv, now, !veh);
    }
    g_touch.erase(std::remove_if(g_touch.begin(), g_touch.end(), [&](const Touch& t) { return now - t.seen > 2000; }),
                  g_touch.end());
}

// Punches and kicks only (Dev-gu, 1.6.4): no disarms. The game picks a disarm (you grab their gun or knife) when
// you swing at someone holding a weapon close to you, so a person within No-Disarm Distance (3 m) puts their weapon away
// every frame they're that close; they draw it again when you step back. Your punches and kicks are left alone.
int g_disarmLogs = 0;
void noDisarm(const Entity& e) {
    alignas(8) uint64_t cell = 0;
    WEAPON::GET_CURRENT_PED_WEAPON(e, reinterpret_cast<Any>(&cell), 0, TRUE);
    const Hash h = Hash(cell & 0xFFFFFFFFull);
    Hash fist = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(e);
    if (!fist) fist = 0x5595784Fu;  // "Unarmed"
    if (h == 0 || h == fist || h == 0x5595784Fu) return;
    WEAPON::SET_CURRENT_PED_WEAPON(e, fist, TRUE, 0, FALSE, FALSE, 0);
    if (g_disarmLogs < 6) ++g_disarmLogs, logf("strength: someone close to you put away a weapon (0x%08X): no disarms", unsigned(h));
}

void tickStrength(const State& s, const Ped& me, uint64_t now) {
    if (!s.on[mods::kStrength]) {
        g_known.clear();
        g_nearPeds.clear();
        g_nearCars.clear();
        g_flings.clear();
        g_touch.clear();
        g_wasMelee = false;
        tickProtected(UINT64_MAX);  // let any held car go
        tickShielded(UINT64_MAX);
        return;
    }
    const int lv = g_level = std::clamp(s.level[mods::kStrength], 0, 2);
    static uint64_t ownAt = 0;
    g_ownNow = g_own && ownAt && now - ownAt < 500;
    if (PED::IS_PED_SHOOTING(me)) g_lastShot = now;
    if (!PED::IS_PED_ON_FOOT(me)) g_vehicleUseAt = now;  // driving or riding: the calm after getting out starts here
    if (PED::IS_PED_ON_FOOT(me)) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, FALSE);
        scanNear(me, at);  // every frame: a hit is seen a frame sooner
        tickLimbs(me, now);
        {
            const bool down = attackPressed() || closePressed();
            if (down && !g_edgeDown) g_pressEdgeAt = now;
            g_edgeDown = down;
        }
        const Ped other = PLAYER::VI_GET_SECONDARY_PLAYER_PED();
        const bool shotRecently = now - g_lastShot < 500;
        const bool melee = vh::invoke<BOOL>(kRunningMeleeTask, me) != FALSE;
        const bool meleeStart = melee && !g_wasMelee;
        g_wasMelee = melee;
        if (meleeStart) guardMe(me, now), g_swingAt = now;  // whatever you're swinging at can't knock you down
        // In a fist fight counts too: the game's melee task flag misses some moves (2026-12-07 log: punches in a
        // crowd fight all read "no punch or kick of yours").
        if (PED::IS_PED_IN_MELEE_COMBAT(me)) g_fightAt = now;
        if (melee || PED::IS_PED_IN_MELEE_COMBAT(me)) g_meleeSeenAt = now, g_meleeEver = true;
        // 1.6.2: the game's melee task stays on for a while after a fight, so "in melee" alone flung cars and
        // things you walked up to after a fight. Now only a move that just started (or a hit that just landed)
        // counts, and nothing is flung by touch while you're using a vehicle: getting in or out, or standing on
        // or in one (a bus).
        // Shoves need an attack you pressed (Dev-gu, 2026-12-08: two people thrown in a club with no button pressed;
        // the game runs melee moves by itself there, pushing through the crowd). A punch that does damage doesn't.
        if (g_ownNow) g_attackAt = 0;
        else if (attackPressed()) g_attackAt = now;
        if (g_ownNow || PED::IS_PED_JUMPING(me) || ENTITY::IS_ENTITY_IN_AIR(me)) g_closeAt = 0;
        else if (closePressed()) g_closeAt = now;  // 1.6.3: running too (a punch on the run was refused)
        const bool pressed = g_attackAt && now - g_attackAt < kAttackWindow;
        const bool swing = melee && now - g_swingAt < kSwing && pressed;
        const Entity entering = PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE);
        if (PED::IS_PED_ON_VEHICLE(me, FALSE) || PED::IS_PED_GETTING_INTO_A_VEHICLE(me) ||
            (entering.valid() && ENTITY::DOES_ENTITY_EXIST(entering)))
            g_vehicleUseAt = now;
        const bool nearVehicleUse = g_vehicleUseAt && now - g_vehicleUseAt < kVehicleCalm;
        Entity missed = followPress(me, at, now, melee, shotRecently, nearVehicleUse);
        // 1.14.1: a person a press counted as hit flies once your move has played out (the game's hit and its
        // reaction first; Dev-gu, 2026-12-17: they flew and the animation didn't play out), at most 0.8 s later.
        static Entity s_waitPed;
        static uint64_t s_waitAt = 0;
        if (missed.valid() && ENTITY::IS_ENTITY_A_PED(missed)) s_waitPed = missed, s_waitAt = now, missed = Entity{};
        if (s_waitPed.valid() && !missed.valid()) {
            if (!ENTITY::DOES_ENTITY_EXIST(s_waitPed) || now - s_waitAt > 2000) s_waitPed = Entity{};
            else if (!melee || now - s_waitAt >= 800) missed = s_waitPed, s_waitPed = Entity{};
        }
        // Two people the same swing touched: the one your fist or foot is nearest to is the one you hit.
        Entity struck;
        float struckD = 99.f;
        for (const Entity& e : g_nearPeds) {
            if (!ENTITY::DOES_ENTITY_EXIST(e) || !ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(e) || !ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(e, me, TRUE, FALSE)) continue;
            Vector3 from = at;
            if (swungLately(now, 400) && g_limbIdx >= 0) from = g_limbs[g_limbIdx].at;
            const Vector3 p = ENTITY::GET_ENTITY_COORDS(e, FALSE);
            const float dd = std::sqrt((p.x - from.x) * (p.x - from.x) + (p.y - from.y) * (p.y - from.y));
            if (dd < struckD) struckD = dd, struck = e;
        }
        for (const Entity& e : g_nearPeds) {
            if (!ENTITY::DOES_ENTITY_EXIST(e)) continue;
            bool isNew = false;
            Known& k = known(e, now, &isNew);
            const Vector3 pe = ENTITY::GET_ENTITY_COORDS(e, FALSE);
            const float ddx = pe.x - at.x, ddy = pe.y - at.y, d = std::sqrt(ddx * ddx + ddy * ddy);
            float away = 0.f;
            if (!isNew && k.posAt && now > k.posAt && d > 0.05f)
                away = ((pe.x - k.pos.x) * ddx + (pe.y - k.pos.y) * ddy) / d / (float(now - k.posAt) / 1000.f);
            const float awayBefore = k.away;
            k.away = away;
            k.pos = pe;
            k.posAt = now;
            const int hpBefore = k.hp, hpNow = ENTITY::GET_ENTITY_HEALTH(e);
            k.hp = hpNow;
            if (e == other || PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE)) continue;
            // Your bodyguards are never thrown or burst by your punches (2026-12-07 log: in a crowd of 30, two guards
            // standing next to the person you were fighting took the hit, head explode and all).
            // Their damage flags are left alone: Bodyguards reads them to see who is shooting your guards (clearing them
            // here hid every attacker of the squad, 2026-12-07: 13 guards shot before anyone was seen).
            if (bodyguards::isBodyguard(e)) continue;
            if (g_opt.noDisarms && d < float(std::clamp(g_opt.noDisarmM, 1, 20)) && !ENTITY::IS_ENTITY_DEAD(e) &&
                !bodyguards::isBodyguard(e))  // your bodyguards keep their guns out
                noDisarm(e);
            bool hit = false;
            const char* why = "punch";
            if (missed.valid() && e == missed && !swingSpent(e, now)) {
                startFling(me, e, false, "punch (no damage recorded)", lv, now), g_swingAt = now;
                // No damage record to read where it landed: where your fist or foot touched them says (1.15.1).
                for (Fling& f : g_flings)
                    if (f.e == e) f.hit.part = g_pressFace ? kHead : kBody, f.hit.bone = 0, f.hit.h = -1.f, earlyBurst(me, f, lv, now);
                k.contactAt = 0;
                continue;
            }
            if (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(e) && ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(e, me, TRUE, FALSE)) {
                hit = !isNew && !shotRecently;  // not from before it came near, not a gunshot
                // No melee move of yours in the last 1.5 s (a greeting, a bump): not a punch, nobody is thrown.
                // No melee move of yours in the last 1.5 s and hardly any health lost (a greeting, a bump): nobody is thrown.
                // 1.6.0: damage counts only with a punch or kick of yours in the last 1.5 s (an attack you pressed,
                // or the game's melee move). Before, damage of 8 or more counted on its own, and running or barging
                // into people, or a car door, threw them (still false throws, Dev-gu 2026-12-14).
                if (hit && !recentMove(now)) {
                    hit = false;
                    if (g_skipLogs < 8) ++g_skipLogs, logf("strength: damage on someone %.1f m away with no punch or kick of yours (health %d -> %d; in a fight %d, attack %lld ms ago, X %lld ms ago): not thrown", d, hpBefore, hpNow,
                                                              PED::IS_PED_IN_MELEE_COMBAT(me) ? 1 : 0, g_attackAt ? (long long)(now - g_attackAt) : -1LL, g_closeAt ? (long long)(now - g_closeAt) : -1LL);
                }
                if (hit && !swungLately(now, 700)) {
                    hit = false;
                    if (g_oneLogs < 20) ++g_oneLogs, logf("strength: damage on someone %.1f m away, but no fist or foot of yours swung: not thrown", d);
                }
                if (hit && (!(e == struck) || swingSpent(e, now))) {
                    hit = false;
                    if (g_oneLogs < 20) ++g_oneLogs, logf("strength: the same swing touched someone else %.1f m away: one person a swing", d);
                }
                if (hit && d <= kPedReach) {
                    startFling(me, e, false, why, lv, now), g_swingAt = now;  // reads the hit bone first
                    for (Fling& f : g_flings)
                        if (f.e == e && f.preHp < 0) f.preHp = hpBefore;
                }
                ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(e);                         // the flag stays set otherwise
                k.contactAt = 0;
                continue;
            }
            if (isNew || flinging(e) || now - g_flungAt[0] < 1200 || d > 2.6f || nearVehicleUse || !g_opt.shoves) {
                k.contactAt = 0;
                continue;
            }
            // Your melee move reached them: if no damage follows within kShoveWait, it was a shove.
            if (swing && !k.contactAt && d < 1.9f && inFront(me, at, e, 1.9f)) k.contactAt = now;
            if (k.contactAt && now - k.contactAt >= kShoveWait) {
                k.contactAt = 0;
                hit = true;
                why = "shove";
            } else if (pressed && (swing || !melee) && vh::invoke<BOOL>(kShovedRecently, e, 1000) && inFront(me, at, e, 3.0f)) {
                // (the game's own shove; not while a fight's melee task is just left over)
                // The game also sets this flag for greetings and bumps: a real shove sends them away from you.
                if (away > 1.0f) {
                    hit = true;
                    why = "shove (game flag)";
                } else if (g_skipLogs < 8 && now - g_skipLogAt > 2000) {
                    ++g_skipLogs, g_skipLogAt = now;
                    logf("strength: the game's shove flag on someone %.1f m away who didn't move off (a greeting?): not thrown", d);
                }
            } else if (d < 1.8f && away > 1.3f && awayBefore < 0.9f && inFront(me, at, e, 1.8f) &&
                       !TASK::IS_PED_RUNNING(e) && !TASK::IS_PED_SPRINTING(e) &&
                       swing) {
                hit = true;  // pushed away from you all at once: a shove or a barge
                why = "shove (pushed)";
            }
            if (hit && (swingSpent(e, now) || !swungLately(now, 900))) hit = false;  // 1.8.0: your hands have to move for a shove too
            if (hit) {
                g_flungAt[0] = now;
                startFling(me, e, false, why, lv, now);
            }
        }
        for (const Entity& e : g_nearCars) {
            if (!ENTITY::DOES_ENTITY_EXIST(e)) continue;
            bool isNew = false;
            if (ENTITY::IS_ENTITY_DEAD(e)) {  // a wreck: the touch code has it, unless a press counted as kicking it
                if (missed.valid() && e == missed) startFling(me, e, true, "kick (wreck)", lv, now), g_swingAt = now;
                continue;
            }
            Known& k = known(e, now, &isNew);  // the car you just got out of, or crashed into, starts here
            // How the car moves: GTA VI's own push (walk into a car's end; hold X to shove) starts it rolling
            // away from you at walking pace. That start is the shove signal for cars.
            const Vector3 pc = ENTITY::GET_ENTITY_COORDS(e, FALSE);
            const float carSpeed = ENTITY::GET_ENTITY_SPEED(e), speedBefore = k.away;
            float carAway = 0.f;
            {
                const float rx = pc.x - at.x, ry = pc.y - at.y, rl = std::sqrt(rx * rx + ry * ry);
                if (!isNew && k.posAt && now > k.posAt && rl > 0.05f)
                    carAway = ((pc.x - k.pos.x) * rx + (pc.y - k.pos.y) * ry) / rl / (float(now - k.posAt) / 1000.f);
            }
            k.away = carSpeed;
            k.pos = pc;
            k.posAt = now;
            if (carSpeed < 0.15f) {  // standing: where a push would start from
                k.restAt = now;
                k.restPos = pc;
            }
            if (missed.valid() && e == missed) {
                startFling(me, e, true, "punch (no damage recorded)", lv, now), g_swingAt = now, k.swingUsed = now;
                k.contactAt = 0;
                continue;
            }
            if (ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(e, me, TRUE, FALSE)) {
                // In reach: its centre close (a car), or the side of its body box (a trailer, a truck, a bus).
                bool inReach = dist2(ENTITY::GET_ENTITY_COORDS(e, FALSE), at) <= kCarReach * kCarReach;
                if (!inReach) {
                    bool facingIt = false;
                    carBox(e, k);
                    inReach = carGap(me, e, k, &facingIt) <= 2.0f;
                }
                // Damage alone isn't a punch: a car you set on fire (a Molotov) keeps taking damage "from you" while
                // it burns, and walking up to it flung it (1.5.3 fix). It counts only with a melee move of yours
                // that just started or an attack you just pressed.
                // (1.5.4: 1.5.3 asked for the melee task at the damage frame itself, and the game's damage comes
                // after the move's task has ended, so every real punch was refused. Recent is enough.)
                // 1.5.5: the melee-move rule of 1.5.3/1.5.4 still refused real punches in play (the game's melee
                // flags aren't set for every punch), so damage counts as a punch again, as before 1.5.3, unless
                // the car is burning (on fire, or a fire within 5 m: a Molotov's fire keeps hurting it "from you").
                // A burning car still flies for a punch of yours that just happened.
                const bool burning = FIRE::IS_ENTITY_ON_FIRE(e) || FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(pc, 5.f) > 0;
                const bool yourMove = recentMove(now);
                // 1.6.0: a move of yours is needed for every car, burning or not. Damage alone (walking or running into
                // a parked car, a car bumping into you, a door) flung cars (Dev-gu, 2026-12-14: still false throws).
                // 1.14.1: and a fist or foot of yours really swung (Dev-gu, 2026-12-17: running into a damaged car flung it:
                // X was down and the bump counted as damage from you).
                const bool swungAt = swungLately(now, 900);
                const bool fresh = !isNew && !shotRecently && inReach && yourMove && swungAt;
                logf("strength: car damage %.1f m away: in reach %d, new %d, shot %d, burning %d, your move %d (swing %lld ms, melee %lld ms, attack %lld ms, X %lld ms ago), you at %.1f m/s, melee task %d",
                     std::sqrt(dist2(pc, at)), inReach ? 1 : 0, isNew ? 1 : 0, shotRecently ? 1 : 0, burning ? 1 : 0, yourMove ? 1 : 0,
                     g_swingAt ? (long long)(now - g_swingAt) : -1LL, g_meleeSeenAt ? (long long)(now - g_meleeSeenAt) : -1LL,
                     g_attackAt ? (long long)(now - g_attackAt) : -1LL, g_closeAt ? (long long)(now - g_closeAt) : -1LL,
                     ENTITY::GET_ENTITY_SPEED(me), melee ? 1 : 0);
                if (fresh) startFling(me, e, true, "punch", lv, now), g_swingAt = now, k.swingUsed = now;
                else if (inReach && (!yourMove || !swungAt) && g_skipLogs < 12 && now - g_skipLogAt > 1500) {
                    ++g_skipLogs, g_skipLogAt = now;
                    logf("strength: damage on a car %.1f m away with no punch or kick of yours%s%s: not thrown",
                         std::sqrt(dist2(pc, at)), burning ? " (burning)" : "", yourMove ? " (no fist or foot swung: a bump)" : "");
                }
                ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(e);
                k.contactAt = 0;
                continue;
            }
            // Trailers, trucks and buses (over 7 m long): the game often records no damage when your fist or foot
            // meets their body (only their wheels did, Dev-gu 2026-12-07). A melee move of yours that's 0.25-0.7 s
            // old while you face the body within 1 m counts as the hit, once per move. Cars and bikes still need the
            // game's damage (the game starts melee moves by itself near bikes).
            // 1.5.3: cars too (punches on a car's body sometimes recorded no damage, so nothing happened), but only
            // with an attack you pressed, so the melee moves the game starts by itself near bikes still don't count,
            // and never bikes (narrow).
            if (!isNew && !shotRecently && !flinging(e) && melee && g_swingAt && k.swingUsed != g_swingAt &&
                now - g_swingAt >= 250 && now - g_swingAt < 700) {
                carBox(e, k);
                bool facingIt = false;
                const bool big = k.by1 - k.by0 > 7.f;
                if (pressed && (big || !k.narrow) && carGap(me, e, k, &facingIt) <= 1.0f && facingIt) {  // 1.6.0: pressed for big ones too
                    k.swingUsed = g_swingAt;
                    startFling(me, e, true, big ? "punch (big vehicle)" : "punch (no damage recorded)", lv, now);
                    continue;
                }
            }
            if (isNew || flinging(e) || now - g_flungAt[1] < 1500 || nearVehicleUse) {
                k.contactAt = 0;
                continue;
            }
            // A car someone is driving (a bus, traffic) is driven, not pushed.
            const Entity driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, -1);
            const bool driven = driver.valid() && ENTITY::DOES_ENTITY_EXIST(driver) && !ENTITY::IS_ENTITY_DEAD(driver);
            bool facing = false;
            carBox(e, k);
            const float gap = carGap(me, e, k, &facing);
            if (gap > 1.4f || !facing) {
                k.contactAt = 0;
                continue;
            }
            const bool touching = ENTITY::IS_ENTITY_TOUCHING_ENTITY(me, e) != FALSE;
            // 1.6.3: no more "a melee move met it, no damage: a shove" for vehicles. The game starts a melee move
            // by itself when you walk up to a bike (Dev-gu was thrown stepping behind one, log "car shove"), so a
            // vehicle is flung only by a punch that lands (damage, above) or a real push (below).
            // GTA VI's push starts a car rolling slowly, so it's not a jump in speed from one frame to the next
            // (1.5.4 wanted that and missed slow pushes): a car that stood still in the last 1.5 s and has since
            // rolled 5 cm or more, mostly away from you, while you're against it and walking with it (so a car
            // that drives off while you stand behind it isn't taken for a push).
            bool pushed = false;
            (void)speedBefore;
            if (g_opt.pushCars && !driven && !k.narrow && k.restAt && now - k.restAt < 1500 && carSpeed > 0.2f && carSpeed < 3.f && (touching || gap < 0.7f) &&
                ENTITY::GET_ENTITY_SPEED(me) > 0.15f && !PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) {
                const float mx = pc.x - k.restPos.x, my = pc.y - k.restPos.y, moved = std::sqrt(mx * mx + my * my);
                const float rx = k.restPos.x - at.x, ry = k.restPos.y - at.y, rl = std::sqrt(rx * rx + ry * ry);
                // 1.16.1: with X held it's a push from the first 1.5 cm (walking into it still needs 5)
                pushed = moved > (closePressed() ? 0.015f : 0.05f) && rl > 0.05f && (mx * rx + my * ry) / rl > 0.6f * moved && carAway > 0.f;
            }
            if (pushed) {
                k.contactAt = 0;
                g_flungAt[1] = now;
                logf("strength: a push: thrown %lld ms after it started to roll", (long long)(now - k.restAt));
                startFling(me, e, true, "push", lv, now);
                continue;
            }
        }
        tickTouch(me, at, now, lv, shotRecently, swing, nearVehicleUse);
        g_known.erase(std::remove_if(g_known.begin(), g_known.end(), [&](const Known& k) { return now - k.seen > 3000; }),
                      g_known.end());
    }
    tickFlings(me, lv);
    // A car told to explode that's still standing 1.5 s later gets a car explosion of its own and its engine burnt out.
    for (size_t i = 0; i < g_pendingBlows.size();) {
        PendingBlow& b = g_pendingBlows[i];
        if (now < b.at) { ++i; continue; }
        if (ENTITY::DOES_ENTITY_EXIST(b.car)) {
            const bool wrecked = ENTITY::IS_ENTITY_DEAD(b.car) != FALSE;
            if (!wrecked) {
                guardMe(me, now);
                VEHICLE::SET_VEHICLE_ENGINE_HEALTH(b.car, -4000.f);
                VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(b.car, -1000.f);
                FIRE::ADD_EXPLOSION(ENTITY::GET_ENTITY_COORDS(b.car, FALSE), 7, 1.0f, TRUE, FALSE, 1.0f);  // 7: a car's
            }
            if (g_blowLogs < 6)
                ++g_blowLogs, logf("strength: car blown up after %d punches: %s", g_opt.hitsToExplode,
                                   wrecked ? "wrecked by the game's own explosion" : "still standing, so a car explosion was added");
        }
        g_pendingBlows.erase(g_pendingBlows.begin() + long(i));
    }
    tickProtected(now);
    tickShielded(now);
}

}  // namespace

// You can't be hurt, set on fire or knocked down for the next `ms`. Undone by itself.
void guardFor(uint64_t ms) { g_extGuardUntil = std::max(g_extGuardUntil, GetTickCount64() + ms); }

void tick(const State& s, uint64_t now) {
    ++g_frame;
    const Ped p = game::me();
    if (!p.valid() || !ENTITY::DOES_ENTITY_EXIST(p)) return;
    if (p != g_ped) {  // a new character (switch, respawn): leave the old one as the game had it
        unguardMe(g_ped);
        undoOn(g_ped);
        g_ped = p;
        g_invApplied = g_noRagdoll = false;
        g_known.clear();
        g_flings.clear();
        g_guardUntil = 0;
        g_extGuardUntil = 0;
        g_wasMelee = false;
        g_nextSlow = 0;
    }
    const bool slow = now >= g_nextSlow;
    if (slow) g_nextSlow = now + 500;

    // Your own hits never knock you down or hurt you (1.5 s around each);
    // anything else still can.
    const bool guard = (g_opt.ownHitGuard && now < g_guardUntil) || now < g_extGuardUntil;
    if (guard) proofMe(p, slow);
    else unguardMe(p);
    setInvincible(p, guard, slow);
    setNoRagdoll(p, guard, slow);
    tickHeavy(p, now);
    // 1.6.0: not while you play an animal (a dog's bite threw people 19 m at Hulk strength); Animal Controls has
    // its own bite. Checked twice a second.
    static bool animal = false, toldAnimal = false;
    if (slow) animal = !PED::IS_PED_HUMAN(p);
    if (animal) {
        if (!toldAnimal) toldAnimal = true, logf("strength: you're an animal: Super Strength stands down (Animal Controls bite)");
        State off = s;
        off.on[mods::kStrength] = false;
        tickStrength(off, p, now);
    } else {
        toldAnimal = false;
        tickStrength(s, p, now);
    }
}

// Something of it is still in force, or about to be.
bool busy() { return g_proofed || g_invApplied || g_noRagdoll || !g_protected.empty() || !g_shielded.empty() || GetTickCount64() < g_extGuardUntil; }
bool thrown(const Entity& e) { return flinging(e); }
bool guarding() { return g_proofed && g_invApplied; }
void stop() {
    if (!game::exists(g_ped) || !busy()) { g_guardUntil = g_extGuardUntil = 0; return; }
    tickStrength(State{}, g_ped, GetTickCount64());
    unguardMe(g_ped);
    undoOn(g_ped);
    g_invApplied = g_noRagdoll = false;
    g_guardUntil = g_extGuardUntil = 0;
    g_bodyAt = 0;
}
}  // namespace strength

// Unbreakable Grab, copied from Riptide (src/grab.cpp, commit 985b8b1, MIT). The game's own hold ends after two or three seconds: this starts
// it again for both of you with the game's own task (TASK_PUT_PED_DIRECTLY_INTO_GRAPPLE), and its headlock, slam and choke come up at once.
// While you hold somebody other people's fists don't hurt you; that is put back when the hold ends.
bool g_strength = false, g_grab = false;
namespace grab {
namespace {
// ---- the game's moves: yours and theirs ----
struct Move { uint32_t mine, theirs; };
constexpr Move kChokeIn{0x0120270Au, 0xB9B31C1Eu};    // round them and an arm round the neck, then the choke by itself
constexpr Move kChoke{0x54C84E58u, 0xC9CEC1B3u};      // the choke, already on
constexpr Move kFront{0x19E65F39u, 0xAE21F92Au};      // held by the collar
constexpr Move kRear{0x38BF2214u, 0x8CA946E1u};       // the same, from behind
constexpr Move kHead{0x0955CD25u, 0xC49FCB53u};       // a headlock, where hits in the hold lead
constexpr Move kSlam{0xBF8C07B6u, 0x1147087Au};       // from the headlock down on the ground, then pinned there
constexpr Move kPin{0x37C778CBu, 0xC50A145Cu};        // pinned on the ground
// What _GET_PED_GRAPPLE_STYLE says during them.
constexpr uint32_t kFrontStyle = 0xC96747DDu, kRearStyle = 0x786B2FD7u, kChokeInStyle = 0x02958F2Bu, kChokeStyle = 0x9A4CE93Eu, kPinStyle = 0xB30D6732u, kHeadStyle = 0x36F06EFAu;

// What the game's scripts hand over to start a move: packed bytes, not script cells.
struct Request {
    Entity who, whom;                 // 00, 10
    uint8_t victim = 0, pad[3] = {};  // 20: this one is the person being held
    uint32_t move = 0;                // 24
    uint32_t rest[14] = {};           // 28: flags at 40, all 0
};
static_assert(sizeof(Entity) == 16 && offsetof(Request, victim) == 0x20 && offsetof(Request, move) == 0x24, "the game's layout");

constexpr uint64_t kStart = 0x776285A45FA0C0DFull;  // TASK_PUT_PED_DIRECTLY_INTO_GRAPPLE

enum class Hold { None, Front, Choke, Pin, Other };
Ped g_who;                // who you hold
Hold g_hold = Hold::None;
int g_state = -1;
uint32_t g_style = 0;
double g_since = 0;       // when g_hold / g_state last changed
double g_styleAt = 0;     // when g_style did
double g_taken = 0;       // when you took hold of them
bool g_drop = false;      // the grab button was held and let go: so are they
bool g_theyLeft = false;  // they were out of it before you: choked out, or dropped
double g_backTo = -9, g_backAt = 0;  // getting back into the choke: until when, and the next try
double g_cleared = -9;                // when they were last taken out of a stagger
int g_theirs0 = 0;                    // their health while you had them
double g_choked = 0, g_last = 0;      // how long they have been choked, over all of those
double g_down = -9;      // when the grab button went down, and whether that press has had its grab
bool g_used = false;
double g_hitAt = -9;     // your last press of the punch button
bool g_hitUsed = true;   // and whether it has done something
double g_slamAt = -9;    // the last slam, and whether it has hurt them yet
bool g_slamHurt = true;
double g_seen = -9;       // the last frame of the hold
int g_health = 0;         // yours, then
bool g_wasGrab = false, g_wasHit = false;

bool here() {
    static const bool k = game::nativeOk(kStart) && game::nativeOk(0x68E5597FDCEE0EA2ull) && game::nativeOk(0xEE449C98F1661C40ull) && game::nativeOk(0x4A74FBEAC42030DAull) &&
                          game::nativeOk(0xF0290C1C8AC4EA52ull) && game::nativeOk(0x9DD62CE82F48514Aull) && game::nativeOk(0xED6802C6E75C1611ull);
    return k;
}
int state(const Entity& p) { return PED::GET_PED_GRAPPLE_STATE(p); }  // 3 a move, 1 the hold, 4 the choke, 7 letting go, -1 none
bool holding(const Entity& p) { return (PED::GET_PED_IS_GRAPPLING(p) & 0xff) != 0; }
bool held(const Entity& p) { return (PED::GET_PED_IS_BEING_GRAPPLED(p) & 0xff) != 0; }
uint32_t style(const Entity& p) { return uint32_t(PED::_GET_PED_GRAPPLE_STYLE(p)); }

void start(const Ped& me, const Ped& them, const Move& m) {
    static Request r[2];
    r[0] = r[1] = Request{};
    r[0].who = r[1].whom = me, r[0].whom = r[1].who = them;
    r[0].move = m.mine, r[1].move = m.theirs, r[1].victim = 1;
    for (Request& q : r) vh::invoke<void>(kStart, &q);
}
Ped partner(const Ped& me) {
    const Entity t = PED::GET_MELEE_TARGET_FOR_PED(me);
    for (const Ped& p : game::pedsNear(me, 24))
        if (!(p == me) && held(p) && (p == t || PED::_GET_PED_GRAPPLER(p) == me)) return p;
    return Ped{};
}
struct In { bool grab = false, hit = false, move = false; };
In readInput() {
    In in;
    if (ui::isOpen()) return in;
    const auto k = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    util::Pad p{};
    if (!util::padState(&p)) p = util::Pad{};
    in.grab = k('R') || p.rightTrigger > 80;
    in.hit = k(VK_LBUTTON) || (p.buttons & 0x4000 /* X */);
    in.move = k('W') || k('A') || k('S') || k('D') || std::hypot(p.lx / 32767.f, p.ly / 32767.f) > .4f;
    return in;
}
Hold holdOf(uint32_t s) {
    return s == kFrontStyle || s == kRearStyle || s == kHeadStyle ? Hold::Front : s == kChokeInStyle || s == kChokeStyle ? Hold::Choke : s == kPinStyle ? Hold::Pin : Hold::Other;
}
const Move& keepOf(uint32_t s) { return s == kPinStyle ? kPin : s == kRearStyle ? kRear : s == kHeadStyle ? kHead : kFront; }
constexpr double kTap = .28;    // s the punch button is down: shorter is a tap
constexpr double kSlamHit = .5;  // s into the slam they meet the ground
bool slamming(double now) { return now - g_slamAt < 1.6; }
// Someone else's fists don't hurt you while you hold a person. Guns, cars and falls still do.
constexpr int kFists = 16;
struct Proof { Ped who; bool on = false; };
Proof g_mine;
void proof(Proof& f, const Ped& p, bool on) {
    if (f.on && (!on || !(f.who == p))) {
        if (game::exists(f.who)) ENTITY::SET_ENTITY_PROOFS(f.who, int(ENTITY::GET_ENTITY_PROOFS(f.who)) & ~kFists, FALSE);
        f = Proof{};
    }
    if (on && !f.on && !(int(ENTITY::GET_ENTITY_PROOFS(p)) & kFists)) ENTITY::SET_ENTITY_PROOFS(p, int(ENTITY::GET_ENTITY_PROOFS(p)) | kFists, FALSE), f.who = p, f.on = true;
}
void unproof() { proof(g_mine, Ped{}, false); }
void forget() {
    unproof();
    g_who = Ped{}, g_hold = Hold::None, g_state = -1;
}

// Both of you can go on with it: neither down, and nothing worse than a punch met you.
bool fit(const Ped& me, int health, bool falling = false) {
    return g_health - health < 30 && game::exists(g_who) && !ENTITY::IS_ENTITY_DEAD(g_who) && ENTITY::GET_ENTITY_HEALTH(g_who) > 20 && !PED::IS_PED_RAGDOLL(me) &&
           (falling || !PED::IS_PED_RAGDOLL(g_who)) && game::dist(game::coords(me), game::coords(g_who)) < 2.2f;
}

// Mid-fight the game often answers the button with a heavy punch instead, most of all with several people around. Held, it is
// a grab all the same: the one it has you facing, or whoever of them stands right in front of you.
Ped reach(const Ped& me) {
    const Entity aimed = PED::GET_MELEE_TARGET_FOR_PED(me);
    const Vector3 at = game::coords(me);
    Ped best;
    float score = 1.75f;
    for (const Ped& p : game::pedsNear(me, 24)) {
        if (p == me || !fair(p) || p == PLAYER::VI_GET_SECONDARY_PLAYER_PED() || !PED::IS_PED_HUMAN(p) || ENTITY::IS_ENTITY_DEAD(p) || PED::IS_PED_RAGDOLL(p) ||
            PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) || ENTITY::GET_ENTITY_HEALTH(p) <= 20 || state(p) >= 0)
            continue;
        if (!(p == aimed) && !(PED::IS_PED_IN_COMBAT(p, me) & 0xff)) continue;
        const Vector3 q = game::coords(p), l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(me, q);
        const float d = std::hypot(q.x - at.x, q.y - at.y);
        if (d > 1.75f || std::fabs(q.z - at.z) > .6f || (l.y < .3f && !(p == aimed))) continue;
        const float k = d - (p == aimed ? .8f : 0.f);
        if (k < score) score = k, best = p;
    }
    return best;
}
bool fists(const Ped& me) { return !WEAPON::IS_PED_ARMED(me, 7); }  // no blade, gun or grenade: the button does something else then

// Someone else's punch can still knock you both out of it. You go straight back in: a few tries, because the two of you stagger
// a moment apart. A choke or a slam goes on to its end by itself, a hold as long as you don't let go. A shot, a car or a fall
// takes more than a punch does, or puts you on the ground, and ends it as before. False: not this, or it's over.
bool back(const Ped& me, int health, double now) {
    const bool slam = slamming(now), choke = g_hold == Hold::Choke;
    if (!(slam || choke || g_hold == Hold::Front) || g_drop || g_theyLeft) return false;
    if (now > g_backTo || g_seen > g_cleared) {  // a new knock: the first, or one after you had them again
        if (now - g_seen > .1 || !fit(me, health, true) || g_theirs0 - ENTITY::GET_ENTITY_HEALTH(g_who) >= 30) return false;
        g_backTo = now + 1.6, g_backAt = now + .05, g_cleared = now;
        // Out of the stagger or the start of a fall, once: no move starts in it. The way in from standing takes, the choke
        // itself often doesn't.
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(g_who, FALSE, FALSE);
        util::log("grab: knocked out of the %s", slam ? "slam" : choke ? "choke" : "hold");
    }
    if (!fit(me, health, true)) return false;
    if (now >= g_backAt) start(me, g_who, slam ? kSlam : choke ? kChokeIn : keepOf(g_style)), g_backAt = now + .4;
    return true;
}

void run(double now) {
    const Ped me = game::me();
    // With Super Strength on, R and the right trigger are its punches and the game's grab never starts.
    if (!g_grab || g_strength || !me.valid() || !here() || ENTITY::IS_ENTITY_DEAD(me)) return forget();
    const In in = readInput();
    struct Last { double now; ~Last() { g_last = now; } } last{now};
    const bool grabNow = in.grab && !g_wasGrab, grabUp = !in.grab && g_wasGrab, hitNow = in.hit && !g_wasHit;
    g_wasGrab = in.grab, g_wasHit = in.hit;
    if (hitNow) g_hitAt = now, g_hitUsed = false;
    if (grabNow) g_down = now, g_used = false;
    const int s = state(me), health = ENTITY::GET_ENTITY_HEALTH(me);
    if (s >= 0 && s != 7 && holding(me)) {
        const Ped p = partner(me);
        if (!p.valid()) {
            // Out of your hands while you still hold on: a shove, or the pin let go of with the button. Choked out, dropped,
            // knocked out, or walked away from is an end.
            if (((g_hold == Hold::Front && !g_drop) || (g_hold == Hold::Pin && (!in.move || slamming(now)))) && !g_theyLeft && now - g_seen < .3 && fit(me, health)) {
                start(me, g_who, keepOf(g_style));
                g_state = 0, g_since = g_seen = now;
                util::log("grab: %s", g_hold == Hold::Pin ? "kept down (they were getting out)" : "kept (they were getting out)");
                g_theyLeft = true;  // once: if that doesn't take, it's over
            } else if (now < g_backTo) {
                back(me, health, now);
            } else if (g_hold != Hold::None && now - g_seen > .08) {
                g_theyLeft = true;
            }
            return;
        }
        g_used = true;
        const uint32_t st = style(me);
        const Hold h = holdOf(st);
        proof(g_mine, me, true);  // not them: the choke and your punches in the hold hurt them the same way
        if (g_hold == Hold::None || !(p == g_who)) g_who = p, g_taken = now, g_drop = false, g_slamAt = -9, g_hitUsed = true, g_hold = Hold::None, g_choked = 0, g_backTo = -9;
        // Held and let go: they are free, as in the game. (A tap of the grab button holds on.) Not in the middle of a finisher.
        if (grabUp && now - g_taken > .35 && h == Hold::Front) g_drop = true;
        if (grabNow) g_drop = false;
        const bool hitting = in.hit || now - g_hitAt < .5;  // your own doing, not theirs
        const bool shove = h == Hold::Front && g_hold == h && g_state == 1 && s == 3 && !hitting && !g_drop;  // they start to push you off
        if (h != g_hold || s != g_state) g_hold = h, g_state = s, g_since = now;
        if (st != g_style) g_styleAt = now;
        g_style = st, g_theyLeft = false, g_seen = now, g_health = health, g_theirs0 = ENTITY::GET_ENTITY_HEALTH(p);
        const auto go = [&](const Move& m, const char* what) {
            start(me, p, m);
            g_state = 0, g_since = now;
            util::log("grab: %s", what);
        };
        if (h == Hold::Front) {
            if (st == kHeadStyle && !g_hitUsed) {
                if (now - g_styleAt > .3) return g_hitUsed = true, g_slamAt = now, g_slamHurt = false, go(kSlam, "slam");
            } else if (st == kRearStyle && !g_hitUsed) {
                return g_hitUsed = true, go(kChokeIn, "choke, from behind");
            } else if (!g_hitUsed && in.hit && now - g_hitAt > kTap) {
                return g_hitUsed = true, go(kChokeIn, "round them, and the choke");
            } else if (!g_hitUsed && !in.hit) {
                return g_hitUsed = true, go(kHead, "headlock");
            }
            if (shove) return go(keepOf(st), "kept (they pushed)");
            if (s == 1 && now - g_since > 1.4 && !hitting && !g_drop) return go(keepOf(st), "kept");
        } else if (h == Hold::Choke) {
            g_hitUsed = true;  // tapping it here is the game's: it chokes on
            // The game ends a choke as the button goes up. Started again without it, it goes on to its end.
            if (grabUp) return g_cleared = now, go(kChoke, "the choke goes on");
            // The game counts a choke from its start (5.7 s); after a knock this adds the pieces up.
            g_choked += (std::min)(.1, now - g_last);
            if (g_cleared > g_taken && g_choked > 6.8 && now - g_since > .3 && ENTITY::GET_ENTITY_HEALTH(p) > 10) ENTITY::SET_ENTITY_HEALTH(p, 10, Entity{}, 0, 0), g_theyLeft = true, util::log("grab: choked out, in pieces");
        } else if (h == Hold::Pin) {
            if (!g_slamHurt && now - g_slamAt > kSlamHit) {
                const int left = ENTITY::GET_ENTITY_HEALTH(p);
                g_slamHurt = true, ENTITY::SET_ENTITY_HEALTH(p, (std::max)(10, left - 35), me, 0, 0);
            }
            // Walk off and they get up by themselves; until then they stay down.
            if (s == 1 && now - g_since > 1.4 && !in.move) return go(kPin, "kept down");
        }
        return;
    }
    if (g_hold == Hold::None) {
        const double d = now - g_down;
        if (s < 0 && in.grab && !g_used && d > .18 && d < 3 && PED::IS_PED_ON_FOOT(me) && !PED::IS_PED_RAGDOLL(me) && fists(me)) {
            const Ped p = reach(me);
            if (p.valid() && ((PED::IS_PED_IN_MELEE_COMBAT(me) & 0xff) || (PED::IS_PED_IN_COMBAT(p, me) & 0xff))) start(me, p, kFront), g_used = true, util::log("grab: hold (reached for them)");
        }
        return;
    }
    if (s != 7 && back(me, health, now)) return;  // 7: the game's own end of a hold, choked out or let go
    if (now - g_seen > .6) {
        forget();
    }
}
}  // namespace


void stop() { forget(); }
void tick(double now) { run(now); }
bool ready() { return here(); }
}  // namespace grab
