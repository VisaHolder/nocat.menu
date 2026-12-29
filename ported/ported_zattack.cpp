// Zombie attacks: the eight attack clips and the walks the game has for the zombies of its own arcade game, and one of its pairs of a biter and a victim.
// For Zombie World (zattack.h); no rows of its own. The numbers in kSwings and kPairs were measured in the clips themselves: where the zombie stands when
// the clip begins, and when its hands are where the victim is. A swing only hurts when the hand really is at the body at that moment.
// Whoever is hit shows it: the reactions the game's own melee data gives to these very attacks, from the front, the left, the right or behind, also in God Mode.
// The attack clips have no bite, no grab and nothing from the ground; no pair of this kind has the victim seen from behind. So a bite comes from the front only.
// Credits: licenses/ported/zattack.txt.
#include "kerosene.h"
#include "ported_zattack.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>
namespace nocat::modes { bool yes(BOOL b); bool alive(const Ped& p); const char* blocked(); float rnd(float lo, float hi); float faceTo(const Vector3& from, const Vector3& to); void gone(Entity e); }
namespace nocat::zattack {
namespace {
using namespace nocat::modes;
constexpr uint32_t kAttacks = 0x1BF6FF90u;  // gameplay@melee@unarmed@arcade@zombie@standard@attack
constexpr uint32_t kBites = 0xFA7D11BBu;    // scripted@interactive_events@ie_vrbow@ig2_crazed_ped_grapple_attack
constexpr uint32_t kStumbles = 0x11D092AFu; // gameplay@melee@unarmed@hit_reacts@variations
constexpr uint32_t kKnocks = 0xBDB0C7D5u;   // gameplay@melee@unarmed@hit_reacts@knockback
constexpr uint32_t kUppers[] = {0x35B1D869u, 0xD89921AEu};  // upperbody_filter, bonemask_upperonly
constexpr uint32_t kWalker = 0xB4DE951Eu, kRunner = 0xD76DB182u;  // the styles that lead to these clips (data/melee/definitions)
constexpr int kWalkKey = 0x2AA950C7;        // what data/loco/collections/conditions asks for before it takes one of these walks
constexpr uint32_t kWalks[] = {0x822AD429u, 0x5E139A7Fu, 0x2EBC637Cu, 0xF64429FBu}, kRun = 0x2EE657DAu;

struct Swing {
    const char* name;
    uint32_t clip;
    float from;       // how far from the victim the clip begins, m
    float hit[2];     // seconds; the second 0: one hand only
    bool both;        // both arms at once
    int harm;         // hundredths of full health, each hit
};
constexpr Swing kSwings[] = {
    {"att_d1_light_v1", 0x0370CB12u, 1.02f, {0.40f, 0.f}, false, 4},
    {"att_d1_medium_v1", 0x8E7A4A22u, 0.90f, {0.40f, 0.77f}, false, 3},
    {"att_d1_heavy_v1", 0x3108EBDFu, 0.75f, {1.03f, 0.f}, true, 8},
    {"att_d2_light_v1", 0x72397A7Au, 1.46f, {0.50f, 0.f}, false, 4},
    {"att_d2_light_v2", 0x45102028u, 1.25f, {0.43f, 0.f}, false, 4},
    {"att_d2_medium_v1", 0x108D4E05u, 1.60f, {0.53f, 0.f}, true, 6},
    {"att_d2_medium_v2", 0x34F79685u, 1.38f, {0.67f, 0.f}, false, 5},
    {"att_d3_light_v1", 0x597EA2B8u, 2.64f, {1.10f, 0.f}, false, 7},  // the lunge
};
constexpr int kLunge = 7;
// The part of bite_01 in which the head is at the neck: 1.9 to 3.15 s of 7.43. Then the zombie is pushed off, and you are free already.
struct Pair { uint32_t biter, victim, pushed; float ahead, right, turn; };  // where the biter stands, seen from the victim, at 1.9 s
constexpr Pair kPairs[2] = {{0xDED92094u, 0xD3EEBBD5u, 0x88EB9FE5u, 0.631f, -0.399f, -139.4f}, {0x90852A69u, 0xFCB736A6u, 0x62FF8359u, 0.767f, -0.377f, -156.1f}};
constexpr float kBiteFrom = 1.9f, kBiteLong = 7.4333f, kBiteTime = 1.25f, kBiteYou = 0.85f, kSlide = 0.16f, kPushFrom = 0.5f, kPushLong = 3.4333f, kPushTime = 1.1f;
constexpr float kBiteAt[2] = {0.35f, 0.75f};
constexpr int kBiteHarm = 4;
constexpr float kPi = 3.14159265f;

struct Kept { Ped p; uint32_t walk = 0, style = 0, was = 0; double next = 0; };
struct Hit { Ped z, v; int kind = 0; double at = 0, end = 0; int done = 0, looked = 0, close = 0; float gap = 9.f; bool seen = false, again = false, landed = false; float closest = 9.f, bones = 9.f, apart = 0; Vector3 arm[2][2]{}; bool armed = false; float above = 0; bool level = false; };  // above: how much higher the victim stood as it began
struct Grab { Ped z, v; double at = 0, still = 0; Vector3 from{}; float head = 0, vhead = 0, vturn = 0; double again = 0, asked = 0; int pair = 0, done = 0, tries = 0, held = 0; bool on = false, seen = false, placed = false; } g_grab;  // held: how often the victim's half was asked for again
struct Freed { Ped p; uint32_t clip = 0; double at = 0; };
struct Reel { Ped p; uint32_t dict = 0, clip = 0; double at = 0, end = 0, stagger = 0, cry = 0, seenAt = 0; int shown = -1, last[2] = {-1, -1}; Vector3 head{}; float moved = 0; int way = 0; bool on = false, upper = false, seen = false; };
std::vector<Reel> g_reels;       // who was hit, and what they do about it
int g_upper = 0, g_upperBad = 0; // how a clip is kept to the upper body: the two filters, then not at all. The head tells whether it did anything
std::vector<Kept> g_kept;
std::vector<Hit> g_hits;
std::vector<Freed> g_freed;
double g_now = 0, g_grabNext = 0, g_dictNext = 0;
int g_flags = 0, g_misses = 0;  // which of two known ways to fill the clip's block; the first one that plays stays
bool g_asked = false;
const char* g_why = "";          // why the last strike was refused
int g_grounded = 0;               // how often somebody was put back on the ground
int g_force = -1;               // lab: this swing only; 100 a bite
struct Count { int swings = 0, hits = 0, missed = 0, bites = 0, broken = 0; } g_count;

float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
float turn(float a) { while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }
Vector3 bone(const Ped& p, const char* name) {
    const int i = PED::GET_PED_BONE_INDEX(p, int(util::joaat(name)));
    return i < 0 ? game::coords(p) : ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(p, i);
}
bool have(uint32_t dict) {
    if (yes(STREAMING::HAS_ANIM_DICT_LOADED(int(dict)))) return true;
    STREAMING::REQUEST_ANIM_DICT(int(dict));
    g_asked = true;
    return false;
}
// The block is described by ViceHook (docs/research/animation-clips.md); the first way is the one Nails Here uses (native_wardrobe.cpp).
void clip(const Ped& p, uint32_t dict, uint32_t name, float phase, float in, float seconds, int upper = -1, float out = 0.25f) {
    alignas(16) static uint8_t blocks[32][0x100];
    static int next = 0;
    uint8_t* b = blocks[next++ & 31];
    std::memset(b, 0, 0x100);
    const auto put = [b](int at, auto v) { std::memcpy(b + at, &v, sizeof v); };
    put(0x08, dict), put(0x0C, name), put(0x10, phase), put(0x14, 1.0f), put(0x18, 1.0f), put(0x20, in), put(0x24, out), put(0x28, int32_t(seconds * 1000.f)), put(0x50, -1.0f);
    if (upper >= 0) put(0x1C, kUppers[upper]), put(0x40, uint64_t(1)), put(0x48, uint64_t(upper ? 0x8000 : 0));
    else if (g_flags) put(0x40, uint64_t(1)), put(0x48, uint64_t(0x8000));
    TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, reinterpret_cast<uint64_t>(b));
}
bool playing(const Ped& p, uint32_t dict, uint32_t name) { return yes(ENTITY::IS_ENTITY_PLAYING_ANIM(p, int(dict), int(name), 3)); }
void stop(const Ped& p, uint32_t dict, uint32_t name, float fast = -4.0f) { if (game::exists(p) && playing(p, dict, name)) TASK::STOP_ANIM_TASK(p, int(dict), int(name), fast); }
void notPlayed() {  // neither way plays: strike() says no from then on
    if (++g_misses % 3) return;
    util::log("zombie attacks: the clip did not start three times, block %d", g_flags);
    if (g_flags < 2) ++g_flags;
}
bool works() { return g_flags < 2 && game::nativeOk(0xB818030E885E113Aull); }
bool up(const Ped& p) { return alive(p) && !yes(PED::IS_PED_RAGDOLL(p)) && !yes(TASK::IS_PED_GETTING_UP(p)) && !yes(PED::IS_PED_FALLING(p)); }
bool walks(const Ped& p) { return up(p) && yes(PED::IS_PED_ON_FOOT(p)) && !yes(PED::IS_PED_SWIMMING(p)) && !yes(PED::IS_PED_CLIMBING(p)) && !yes(ENTITY::IS_ENTITY_IN_AIR(p)); }
Kept* kept(const Ped& p) { for (Kept& k : g_kept) if (k.p == p) return &k; return nullptr; }

void harm(const Ped& z, const Ped& v, int share) {
    const bool you = v == game::me();
    if (!alive(v) || (you && player::state().god)) return;
    const int most = ENTITY::GET_ENTITY_MAX_HEALTH(v, FALSE);
    const int n = std::max(1, most * share * (you ? 1 : 2) / 100);
    const Hash fist = game::nativeOk(0x12D191DEF700EF66ull) ? WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(z) : 0u;
    PED::APPLY_DAMAGE_TO_PED(v, n, 0, z, FALSE, fist);  // by its bare hands: a blow and not a loss of health from nowhere
}

// ---- what a blow does to whoever gets it ----
// The arcade game has no clip of its own for the one who is hit: its eight attacks carry the tags "a light or medium blow to the head" and "a heavy one", and
// data/melee/hit_reaction_definitions gives everybody the same reactions to those: these. Which one depends on where the blow comes from. How long each goes on
// was measured in the clips: until the back is straight again and the feet have stopped (a clip runs up to 3.3 s). Standing still it is the whole body. Walking,
// running, aiming, in cover: the upper body only, and only clips that lean little, or the legs would walk on under a body bent double.
enum : int { kC = 1, kFL = 2, kFR = 4, kL = 8, kR = 16, kB = 32, kFrontAll = kC | kFL | kFR };  // from the front, a little to their left or right, the left, the right, behind
struct Shown { const char* name; uint32_t dict; int light, hard, upper; float seconds, travel; };  // three sets of directions
constexpr Shown kShown[] = {
    {"hit_light_head_d1_front_impact_front_v1", kKnocks, kC, 0, kC, 0.75f, 0.25f},
    {"hit_glancing_front_impact_front_v1", kKnocks, kC | kFL | kFR, 0, kFrontAll | kR, 0.75f, 0.45f},
    {"hit_medium_head_d1_front_impact_front_v1", kKnocks, kC, kFrontAll, 0, 1.10f, 0.9f},
    {"hit_medium_head_d1_front_impact_front_v2", kStumbles, 0, kC, 0, 1.30f, 0.7f},
    {"hit_heavy_head_d3_front_impact_front_v3", kStumbles, 0, kFrontAll, 0, 1.15f, 1.8f},
    {"hit_light_head_d1_front_impact_left_v1", kKnocks, kFL | kL, 0, kC | kFL | kL, 0.85f, 0.25f},
    {"hit_light_head_d1_front_impact_left_v2", kStumbles, kFL, kL, kFL | kL, 1.10f, 0.4f},
    {"hit_glancing_front_impact_left_v1", kKnocks, 0, 0, kFL | kL, 0.75f, 0.2f},
    {"hit_medium_head_d1_front_impact_left_v1", kKnocks, 0, kFL | kL, 0, 1.05f, 0.9f},
    {"hit_glancing_turn_left_impact_front_v1", kKnocks, kL, 0, 0, 0.95f, 0.7f},
    {"hit_turn_head_d2_left_v2", kKnocks, kL, kL, 0, 0.95f, 0.8f},
    {"hit_light_head_d1_front_impact_right_v1", kKnocks, kFR | kR, 0, kC | kFR | kR, 0.70f, 0.3f},
    {"hit_medium_head_d1_front_impact_right_v1", kKnocks, 0, kFR | kR, kFR | kR, 0.95f, 0.8f},
    {"hit_medium_head_d1_front_impact_right_v2", kStumbles, kFR, kR, 0, 1.15f, 1.1f},
    {"hit_glancing_turn_right_impact_front_v1", kKnocks, kR, 0, 0, 0.80f, 0.6f},
    {"hit_turn_head_d2_right_v1", kKnocks, kR, kR, 0, 0.90f, 1.0f},
    {"hit_medium_head_d1_back_impact_front_v1", kKnocks, kB, kB, kB, 0.80f, 0.6f},
    {"hit_medium_head_d2_back_impact_front_v1", kKnocks, kB, kB, kB, 0.95f, 0.85f},
    {"hit_glancing_turn_backright_impact_front_v1", kKnocks, kB, kB, kB, 0.75f, 0.5f},
};
constexpr float kUpperTime = 0.42f, kLetGo = 0.28f;  // how long the upper body alone takes; how long every reaction takes to fade
constexpr double kFullAgain = 2.2, kUpperAgain = 0.75;  // several zombies: the whole body at most this often, the upper body this often. In between a jolt only
int pickShown(int which, int from, const int last[2]) {  // 0 light, 1 hard, 2 upper body. Neither of the two before
    int can[std::size(kShown)], n = 0;
    for (int pass = 0; pass < 2 && !n; ++pass) for (int i = 0; i < int(std::size(kShown)); ++i) {
        const Shown& s = kShown[i];
        if (!((which == 0 ? s.light : which == 1 ? s.hard : s.upper) & from) || i == last[0] || (!pass && i == last[1])) continue;
        can[n++] = i;
    }
    return n ? can[std::min(n - 1, int(rnd(0.f, float(n))))] : -1;
}
Vector3 headOf(const Ped& p) {  // from the hips, as the body stands: walking and turning don't change it
    const Vector3 a = bone(p, "skel_pelvis"), b = bone(p, "skel_head");
    const float h = game::heading(p), x = b.x - a.x, y = b.y - a.y;
    return game::vec(x * std::cos(h) + y * std::sin(h), y * std::cos(h) - x * std::sin(h), b.z - a.z);
}
Reel& reel(const Ped& p) {
    for (Reel& r : g_reels) if (r.p == p) return r;
    g_reels.push_back({});
    g_reels.back().p = p;
    return g_reels.back();
}
bool footing(const Ped& p, float way, float far_) {  // the ground goes on where the blow sends them: nobody is staggered off a roof
    const Vector3 at = game::coords(p);
    float here = 0, there = 0;
    return game::groundZ(at, &here) && game::groundZ(game::vec(at.x - std::sin(way) * far_, at.y + std::cos(way) * far_, at.z + 0.3f), &there) && std::fabs(here - there) < 0.5f;
}
void jolt(bool hard) {  // the pad as the game's own table for blows has it: 100 to 200 ms, a third to four fifths
    static double s_next = 0;
    if (g_now < s_next && s_next - g_now < 1) return;
    s_next = g_now + 0.25;
    if (ui::usingPad()) PAD::SET_CONTROL_SHAKE(0, hard ? 200 : 130, hard ? 200 : 120);
    CAM::SHAKE_GAMEPLAY_CAM(int(util::joaat("JOLT_SHAKE")), hard ? 0.22f : 0.10f);
}
float push() { return std::hypot(PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_MOVE_LR")), PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_MOVE_UD"))); }
bool aims() { return yes(PLAYER::IS_PLAYER_FREE_AIMING(game::player())) || yes(CAM::IS_AIM_CAM_ACTIVE()) || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_AIM")) > 0.3f; }
bool busy(const Ped& v) {  // their legs or arms are at something of their own: it goes on
    if (ENTITY::GET_ENTITY_SPEED(v) > 0.7f || (game::nativeOk(0x4A3A181499F79EF6ull) && yes(PED::IS_PED_DUCKING(v))) || PED::IS_PED_AIMING_FROM_COVER(v) || PED::IS_PED_GOING_INTO_COVER(v) || yes(PED::IS_PED_SHOOTING(v))) return true;
    return v == game::me() ? push() > 0.3f || aims() : false;
}
void react(const Ped& z, const Ped& v, bool hard) {
    if (!up(v) || (g_grab.on && (g_grab.z == v || g_grab.v == v)) || yes(PED::IS_PED_IN_ANY_VEHICLE(v, TRUE, FALSE, FALSE)) || yes(PED::IS_PED_GETTING_INTO_A_VEHICLE(v)) || yes(PED::IS_PED_SWIMMING(v)) || yes(PED::IS_PED_CLIMBING(v))) return;
    const bool you = v == game::me();
    if (you && blocked()) return;
    Reel& r = reel(v);
    if (!kept(v) && !(g_now < r.cry && r.cry - g_now < 5)) r.cry = g_now + rnd(1.8f, 3.f), AUDIO::PLAY_PAIN(v, 1, 0.f, FALSE, FALSE);
    if (you) jolt(hard);
    const bool fullDue = !(g_now < r.stagger && r.stagger - g_now < 5);
    if (r.on && !(hard && r.upper && fullDue)) return;  // two hands at once are one reaction
    if (r.at > 0 && g_now - r.at < kUpperAgain && g_now >= r.at && !(hard && fullDue)) return;
    if (yes(PED::IS_PED_RELOADING(v))) return;  // a clip over it would throw the reload away
    if (!have(kKnocks) || !have(kStumbles)) return;
    const float to = faceTo(game::coords(v), game::coords(z)), side = turn(to - game::heading(v));  // where it comes from: + is their left
    const float off_ = std::fabs(side);
    const int from = off_ < 0.3f ? kC : off_ < 0.85f ? (side > 0 ? kFL : kFR) : off_ > 2.3f ? kB : side > 0 ? kL : kR;
    // The whole body: you when you stand there with nothing in hand to do; somebody else only when it was a hard one, they have a fight to go on with.
    bool full = fullDue && walks(v) && !busy(v) && (you || hard);
    int k = full ? pickShown(hard, from, r.last) : -1;
    if (full && (k < 0 || !footing(v, to + kPi, kShown[k].travel + 0.3f))) full = false;
    if (!full) k = pickShown(2, from, r.last);
    if (k < 0 || (!full && g_upper > 1)) return;  // without a filter it would hold the legs: then the jolt is all
    const Shown& s = kShown[k];
    if (r.on) stop(v, r.dict, r.clip, -6.f);
    const float seconds = full ? s.seconds : std::min(s.seconds, kUpperTime);
    r.dict = s.dict, r.clip = util::joaat(s.name), r.at = g_now, r.end = g_now + seconds, r.upper = !full, r.way = full ? -1 : g_upper, r.shown = k;
    r.last[1] = r.last[0], r.last[0] = k;
    r.on = true, r.seen = false, r.seenAt = 0, r.moved = 0, r.head = headOf(v);
    if (full) r.stagger = g_now + kFullAgain;
    clip(v, r.dict, r.clip, 0.f, 0.05f, seconds + kLetGo, full ? -1 : g_upper, kLetGo);
}
void reelTick(double now) {
    for (size_t i = g_reels.size(); i-- > 0;) {
        Reel& r = g_reels[i];
        if (!game::exists(r.p) || (!r.on && now - r.at > 10) || now < r.at - 1) { g_reels.erase(g_reels.begin() + long(i)); continue; }
        if (!r.on) continue;
        if (!r.seen && playing(r.p, r.dict, r.clip)) r.seen = true, r.seenAt = now;
        if (now - r.at > 0.08) r.moved = std::max(r.moved, game::dist(headOf(r.p), r.head));
        // You want to walk, aim or shoot: from a quarter of a second on the rest of it is yours, faded and not cut.
        if (now < r.end && !r.upper && now - r.at > 0.24 && r.p == game::me() && (push() > 0.4f || aims() || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_ATTACK")) > 0.5f)) r.end = now;
        if (now < r.end) continue;
        r.on = false;
        stop(r.p, r.dict, r.clip, -1.f / kLetGo);
        if (!r.upper || r.way != g_upper || g_upper > 1) continue;
        if (r.moved >= 0.03f) { g_upperBad = 0; continue; }
        if (++g_upperBad < 3) continue;
        g_upperBad = 0;
        util::log("zombie attacks: a flinch kept to the upper body did nothing three times (way %d, on %d, head %.2f m): the next way", g_upper++, r.seen, r.moved);
    }
}

// ---- swings ----
void endHit(Hit& h) { stop(h.z, kAttacks, kSwings[h.kind].clip); h.kind = -1; }
// How far the nearer hand is from the body, both as thick as they are: the hand from the wrist to the fingertips, the body as five capsules. Also where the
// hand was between this tick and the last: a fast arm is through in two. *bones: from the wrist to the nearest of three bones.
float lineToLine(const Vector3& a, const Vector3& b, const Vector3& c, const Vector3& d) {
    float best = 9.f;
    const Vector3 e = game::vec(d.x - c.x, d.y - c.y, d.z - c.z);
    const float l = std::max(1e-6f, e.x * e.x + e.y * e.y + e.z * e.z);
    for (int i = 0; i <= 4; ++i) {
        const float k = i / 4.f;
        const Vector3 p = game::vec(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k);
        const float u = std::clamp(((p.x - c.x) * e.x + (p.y - c.y) * e.y + (p.z - c.z) * e.z) / l, 0.f, 1.f);
        best = std::min(best, game::dist(p, game::vec(c.x + e.x * u, c.y + e.y * u, c.z + e.z * u)));
    }
    return best;
}
float reach(Hit& h, float* bones) {
    const Vector3 hips = bone(h.v, "skel_pelvis"), chest = bone(h.v, "skel_spine3"), head = bone(h.v, "skel_head"), l = bone(h.v, "skel_l_upperarm"), r = bone(h.v, "skel_r_upperarm"), le = bone(h.v, "skel_l_forearm"), re = bone(h.v, "skel_r_forearm");
    const struct { const Vector3 &a, &b; float thick; } body[] = {{hips, chest, 0.17f}, {chest, head, 0.12f}, {l, r, 0.10f}, {l, le, 0.07f}, {r, re, 0.07f}};
    float best = 9.f;
    for (int i = 0; i < 2; ++i) {
        const Vector3 wrist = bone(h.z, i ? "skel_r_hand" : "skel_l_hand"), elbow = bone(h.z, i ? "skel_r_forearm" : "skel_l_forearm");
        const float k = 0.15f / std::max(0.05f, game::dist(wrist, elbow));
        const Vector3 tip = game::vec(wrist.x + (wrist.x - elbow.x) * k, wrist.y + (wrist.y - elbow.y) * k, wrist.z + (wrist.z - elbow.z) * k);
        for (const Vector3& p : {hips, chest, head}) *bones = std::min(*bones, game::dist(wrist, p));
        const auto mid = [](const Vector3& a, const Vector3& b) { return game::vec((a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2); };
        for (const auto& c : body) {
            best = std::min(best, lineToLine(wrist, tip, c.a, c.b) - c.thick - 0.04f);
            if (h.armed) best = std::min(best, lineToLine(mid(wrist, h.arm[i][0]), mid(tip, h.arm[i][1]), c.a, c.b) - c.thick - 0.04f);
        }
        h.arm[i][0] = wrist, h.arm[i][1] = tip;
    }
    h.armed = true;
    return best;
}
// Bent forward, a zombie's body gets under the one it hits, and the two bodies pushing each other lifted them off the ground. So those two don't push each
// other during a blow; the zombie keeps its distance by itself instead, and whoever is in the air next to it all the same is put back on their feet.
constexpr float kApart = 0.62f;
void bodies(Hit& h, float dt) {
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(h.z, h.v, TRUE);  // TRUE: it ends by itself once they are apart
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(h.v, h.z, TRUE);
    const Vector3 at = game::coords(h.z), to = game::coords(h.v);
    const float d = flat(at, to);
    if (d > 0.05f && d < kApart && std::fabs(at.z - to.z) < 1.2f) {
        const float k = std::min(kApart - d, 3.f * dt + 0.01f) / d;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(h.z, game::vec(at.x + (at.x - to.x) * k, at.y + (at.y - to.y) * k, at.z), FALSE, TRUE, TRUE, -1.0f);  // the clip goes on
    }
    if (!h.level || d > 0.95f || yes(PED::IS_PED_JUMPING(h.v)) || yes(PED::IS_PED_CLIMBING(h.v)) || yes(PED::IS_PED_RAGDOLL(h.v)) || !yes(PED::IS_PED_ON_FOOT(h.v))) return;
    const float lift = to.z - at.z - h.above;
    if (lift < 0.12f || lift > 1.5f) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(h.v, game::vec(to.x, to.y, to.z - lift), FALSE, TRUE, TRUE, -1.0f);
    if (++g_grounded <= 20) util::log("zombie attacks: %.2f m off the ground next to a zombie: back on it", lift);
}
void hitTick(Hit& h, double now, float dt) {
    const Swing& s = kSwings[h.kind];
    if (!up(h.z) || !game::exists(h.v) || now >= h.end || now < h.at - 1) return endHit(h);
    const float t = float(now - h.at);
    bodies(h, dt);
    const Vector3 at = game::coords(h.z), to = game::coords(h.v);
    if (!h.seen) {
        h.seen = playing(h.z, kAttacks, s.clip);
        if (h.seen) g_misses = 0;
        else if (t > 0.3f) { notPlayed(); return endHit(h); }
    }
    // It keeps turning to them until shortly before the blow: a step to the side at the last moment saves you.
    if (t < s.hit[0] - 0.12f && alive(h.v)) {
        const float d = turn(faceTo(at, to) - game::heading(h.z)), most = 3.5f * dt;
        if (std::fabs(d) > 0.03f) ENTITY::SET_ENTITY_HEADING(h.z, game::heading(h.z) + std::clamp(d, -most, most));
    }
    for (int i = 0; i < 2; ++i) {
        // A little before the moment the arm is farthest until a little after: whenever in that time a hand is at the body, it has hit.
        if (!s.hit[i] || (h.done & (1 << i)) || t < s.hit[i] - 0.12f) continue;
        // Ticks can be missing: the blow is looked at once at least, if a little late.
        if (t > s.hit[i] + 0.22f && !(h.close & (1 << i)) && ((h.looked & (1 << i)) || t > s.hit[i] + 0.35f)) {
            h.done |= 1 << i, h.armed = false, ++g_count.missed;
            continue;
        }
        h.looked |= 1 << i;
        if (!alive(h.v) || yes(PED::IS_PED_IN_ANY_VEHICLE(h.v, FALSE, FALSE, FALSE))) continue;
        float best = 9.f;
        const float gap = reach(h, &best);
        if (gap < h.closest) h.closest = gap, h.apart = flat(at, to);
        h.bones = std::min(h.bones, best);
        const bool near_ = gap <= 0.12f || best <= 0.45f;
        if (!near_ && !(h.close & (1 << i))) continue;
        // It will hit. What it does to them begins when the hand is there: at the skin, or as far as the arm goes, or already on its way past.
        if (near_ && gap > 0.03f && t < s.hit[i] - 0.01f && gap < h.gap + 0.005f) { h.close |= 1 << i, h.gap = gap; continue; }
        h.done |= 1 << i, h.armed = false, h.gap = 9.f;
        h.landed = true;
        ++g_count.hits;
        const Ped z = h.z, v = h.v;
        harm(z, v, s.harm);
        react(z, v, s.both || h.kind == kLunge);
    }
}
bool between(const Ped& z, const Ped& v) {  // a car, a wall, a fence at the height of the hips: the arms don't go through it
    Vector3 a = game::coords(z), b = game::coords(v);
    a.z -= 0.1f, b.z -= 0.1f;
    const int id = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, 1 | 2 | 16, z, 7);  // the world, vehicles, objects
    alignas(16) uint64_t got[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    return vh::invoke<uint32_t>(0xAEF704E212175383ull, id, got, end, normal, ent, FALSE) == 2 && (got[0] & 0xFF);
}
bool no(const char* why) { g_why = why; return false; }
bool swing(const Ped& z, const Ped& v, float d) {
    if (!have(kAttacks)) return false;
    int on = 0;
    for (const Hit& h : g_hits) on += h.v == v && g_now - h.at < 1.2;
    if (on >= 3) return false;  // the others press in
    const Vector3 at = game::coords(z), to = game::coords(v), go = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, v, BOOL(FALSE));  // GET_ENTITY_SPEED_VECTOR, in the world
    int can[std::size(kSwings)], n = 0;
    for (int i = 0; i < int(std::size(kSwings)); ++i) {
        const Swing& s = kSwings[i];
        if (g_force >= 0) { if (i == g_force) can[n++] = i; continue; }
        const float then = flat(at, game::vec(to.x + go.x * s.hit[0], to.y + go.y * s.hit[0], to.z));  // where they'll be
        if (then < s.from + (i == kLunge ? 0.22f : 0.14f) && then > s.from - (i == kLunge ? 0.75f : 0.5f) && d < s.from + 0.35f) can[n++] = i;
    }
    if (!n) return false;
    if (between(z, v)) return no("something is between them");
    const int k = can[std::min(n - 1, int(rnd(0.f, float(n))))];
    const Swing& s = kSwings[k];
    const float last = std::max(s.hit[0], s.hit[1]);
    clip(z, kAttacks, s.clip, 0.f, 0.12f, last + 0.9f);
    Hit h;
    h.above = to.z - at.z, h.level = std::fabs(h.above) < 0.4f && walks(v);
    h.z = z, h.v = v, h.kind = k, h.at = g_now, h.end = g_now + last + 0.9;
    g_hits.push_back(h);
    ++g_count.swings;
    return true;
}

// ---- the bite ----
void letGo(bool pushed) {
    if (!g_grab.on) return;
    const Grab g = g_grab;
    g_grab = Grab{};
    g_grabNext = g_now + rnd(6.f, 10.f);
    const Pair& p = kPairs[g.pair];
    if (game::exists(g.v)) stop(g.v, kBites, p.victim, -8.f), g_freed.push_back({g.v, p.victim, g_now});
    if (!game::exists(g.z)) return;
    if (pushed && up(g.z) && alive(g.v)) clip(g.z, kBites, p.pushed, kPushFrom / kPushLong, 0.15f, kPushTime), g_freed.push_back({g.z, p.pushed, g_now + kPushTime});
    else stop(g.z, kBites, p.biter);
}
void take(const Ped& v, uint32_t name, float t, float seconds) {  // the victim's half. What they were doing is cleared first: aiming, fighting and walking held it up
    TASK::CLEAR_PED_TASKS(v, TRUE, FALSE);
    clip(v, kBites, name, (kBiteFrom + t) / kBiteLong, t > 0 ? 0.08f : 0.14f, seconds);
}
void grabTick(double now) {
    Grab& g = g_grab;
    if (!g.on) return;
    const float t = float(now - g.at);
    const Pair& p = kPairs[g.pair];
    const bool you = g.v == game::me();
    const float long_ = you ? kBiteYou : kBiteTime;
    if (t < 0 || t >= long_ || !up(g.z) || !up(g.v) || (you && blocked())) return letGo(t >= long_);
    // Their half first: somebody in the middle of a task of their own may not take it. Asked for once more with that task cleared; and if they still
    // stand there, it was a blow and no bite: nothing is worse than a zombie that chews the air.
    bool held = playing(g.v, kBites, p.victim);
    if (!held && g.held == 100 && t < 0.35f) g.held = 0;  // it began and something ended it at once: that counts as not begun
    if (held) g.held = 100, g.asked = now;
    else if (g.held == 100) { if (now - g.asked > 0.12) return letGo(false); }  // something else has them now
    else if (g.held == 0 && t > 0.09f) g.held = 1, g.asked = now, take(g.v, p.victim, t, long_ - t + 0.1f);
    else if (g.held < 100 && t > 0.22f && now - g.asked > 0.12) {
        const Ped z = g.z, v = g.v;
        util::log("zombie attacks: a bite became a blow: %s did not play along (in combat %d, armed %d)", you ? "you" : peds::nameOf(game::modelOf(v)).c_str(), yes(PED::IS_PED_IN_COMBAT(v, Entity{})), yes(WEAPON::IS_PED_ARMED(v, 6)));
        ++g_count.broken;
        letGo(false);
        g_grabNext = now + 20.0;
        harm(z, v, kBiteHarm);
        return react(z, v, false);
    }
    if (!g.placed) {  // to its place; you stay where you are and at most turn a little. A late tick does the rest of the way at once.
        const float k = std::min(1.f, t / kSlide), vh = g.vhead + g.vturn * k, end = g.vhead + g.vturn;
        const Vector3 v = game::coords(g.v);
        const Vector3 to = game::vec(v.x - std::sin(end) * p.ahead + std::cos(end) * p.right, v.y + std::cos(end) * p.ahead + std::sin(end) * p.right, g.from.z);
        if (std::fabs(g.vturn) > 0.02f) ENTITY::SET_ENTITY_HEADING(g.v, vh);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.z, game::vec(g.from.x + (to.x - g.from.x) * k, g.from.y + (to.y - g.from.y) * k, g.from.z), FALSE, TRUE, TRUE, -1.0f);  // the first TRUE keeps the tasks: without it the move ended the clip
        ENTITY::SET_ENTITY_HEADING(g.z, g.head + turn(end + p.turn * kPi / 180.f - g.head) * k);
        g.placed = t >= kSlide;
        g.again = now + 0.12;
        if (g.placed && !playing(g.z, kBites, p.biter)) ++g.tries, clip(g.z, kBites, p.biter, (kBiteFrom + t) / kBiteLong, 0.1f, long_ - t + 0.1f);
        return;
    }
    if (!g.seen && now >= g.again) {  // the biter's half: when the move ended it all the same, it goes on from where it should be by now
        g.seen = playing(g.z, kBites, p.biter);
        if (!g.seen && ++g.tries < 4) g.again = now + 0.12, clip(g.z, kBites, p.biter, (kBiteFrom + t) / kBiteLong, 0.1f, long_ - t + 0.1f);
        else if (!g.seen) {
            util::log("zombie attacks: the biter's half of a bite did not start");
            ++g_count.broken;
            letGo(false);
            g_grabNext = now + 20.0;
            return;
        }
    }
    const float apart = flat(game::coords(g.z), game::coords(g.v));
    if (apart > 1.3f) return letGo(false);
    for (int i = 0; i < 2 && g.seen && g.held == 100; ++i) if (!(g.done & (1 << i)) && t >= kBiteAt[i]) {
        g.done |= 1 << i;
        const float mouth = game::dist(bone(g.z, "skel_head"), bone(g.v, "skel_head"));
        if (mouth < 0.5f) harm(g.z, g.v, kBiteHarm);
    }
    if (you) {  // the stick held for a moment tears you loose
        const float x = PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_MOVE_LR")), y = PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_MOVE_UD"));
        if (std::hypot(x, y) < 0.5f) g.still = now;
        else if (t > 0.5f && now - g.still > 0.35) letGo(true);
    }
}
bool grab(const Ped& z, const Ped& v, float d) {
    if (g_grab.on || (g_force >= 0 && g_force != 100)) return no("a bite is on already");
    if (g_force != 100 && (g_now < g_grabNext || d > 1.25f || rnd(0.f, 1.f) > 0.35f)) return no("not now");
    const bool you = v == game::me();
    if (you && (blocked() || player::state().god || player::state().invisible)) return no("you can't be held now");  // nothing holds a god
    if (yes(PED::IS_PED_IN_ANY_VEHICLE(v, TRUE, FALSE, FALSE)) || yes(PED::IS_PED_GETTING_INTO_A_VEHICLE(v))) return no("the victim is getting in or out");
    if (!walks(v)) return no("the victim is not on its feet");
    if (!walks(z)) return no("the zombie is not on its feet");
    if (!have(kBites)) return no("the clips are not loaded");
    const Vector3 a = game::coords(z), b = game::coords(v);
    if (std::fabs(a.z - b.z) > 0.3f) return no("one stands higher");
    const int k = yes(PED::IS_PED_MALE(v)) ? 0 : 1;
    const Pair& p = kPairs[k];
    const float vh = game::heading(v), off_ = std::atan2(-p.right, p.ahead);  // it stands a little to the left of where they look
    const float need = turn(faceTo(b, a) - (vh + off_)), most = you ? 0.75f : 2.f, vturn = std::clamp(need, -most, most), end = vh + vturn;
    if (std::fabs(need) > most + 0.3f) return no("not from the front");  // from the side or behind: there is no such clip
    const Vector3 to = game::vec(b.x - std::sin(end) * p.ahead + std::cos(end) * p.right, b.y + std::cos(end) * p.ahead + std::sin(end) * p.right, a.z);
    if (flat(a, to) > 0.7f) return no("too far from its place");
    if (between(z, v)) return no("something is between them");
    for (Reel& r : g_reels) if (r.on && r.p == v) r.on = false, stop(v, r.dict, r.clip, -8.f);
    for (Hit& h : g_hits) if (h.kind >= 0 && (h.z == z || h.z == v)) endHit(h);
    g_grab = Grab{};
    g_grab.z = z, g_grab.v = v, g_grab.at = g_grab.still = g_now, g_grab.from = a, g_grab.head = game::heading(z), g_grab.vhead = vh, g_grab.vturn = vturn, g_grab.pair = k, g_grab.on = true;
    const float seconds = (you ? kBiteYou : kBiteTime) + 0.1f;
    take(v, p.victim, 0.f, seconds);  // its own end, should nobody be there to stop it
    clip(z, kBites, p.biter, kBiteFrom / kBiteLong, 0.16f, seconds);
    ++g_count.bites;
    return true;
}

void look(Kept& k) {
    if (game::nativeOk(0x30E9A1F2589D3629ull)) PED::_SET_PED_BLACKBOARD_HASH(k.p, kWalkKey, int(k.walk), -1);
    if (game::nativeOk(0xD7732A927457C33Bull)) PED::_SET_PED_BRAWLING_STYLE(k.p, k.style);
}
void unlook(const Kept& k) {
    if (!game::exists(k.p)) return;
    if (game::nativeOk(0xBDEA986FF1E8C879ull)) PED::_REMOVE_PED_BLACKBOARD_HASH(k.p, kWalkKey);
    if (game::nativeOk(0xD7732A927457C33Bull)) PED::_SET_PED_BRAWLING_STYLE(k.p, k.was);
    AUDIO::STOP_PED_SPEAKING(k.p, FALSE);
}
}  // namespace

void ready(const Ped& z, bool runner) {
    if (!game::exists(z) || z == game::me()) return;
    Kept* k = kept(z);
    if (!k) {
        g_kept.push_back({});
        k = &g_kept.back();
        k->p = z;
        if (game::nativeOk(0xBBA013AE1394A641ull)) k->was = PED::_GET_PED_BRAWLING_STYLE(z);
    }
    k->walk = runner ? kRun : kWalks[std::min(3, int(rnd(0.f, 4.f)))];
    k->style = runner ? kRunner : kWalker;
    k->next = 0;
    look(*k);
    AUDIO::STOP_PED_SPEAKING(z, TRUE);
}
bool strike(const Ped& z, const Ped& v) {
    g_why = "";
    if (!works() || z == v || z == game::me() || !up(z) || !alive(v) || yes(PED::IS_PED_IN_ANY_VEHICLE(v, FALSE, FALSE, FALSE)) || yes(PED::IS_PED_IN_ANY_VEHICLE(z, FALSE, FALSE, FALSE))) return false;
    if (g_grab.on && (g_grab.z == z || g_grab.v == z)) return g_grab.z == z;
    for (const Hit& h : g_hits) if (h.kind >= 0 && h.z == z) return true;
    for (const Freed& f : g_freed) if (f.p == z) return false;  // still reeling
    const Vector3 a = game::coords(z), b = game::coords(v);
    const float d = flat(a, b);
    if (d > 2.95f || std::fabs(a.z - b.z) > 1.1f) return false;
    if (std::fabs(turn(faceTo(a, b) - game::heading(z))) > 1.05f) { TASK::TASK_TURN_PED_TO_FACE_ENTITY(z, v, 700, 0.f, 0.f, 0.f); return no("the zombie looks elsewhere"); }
    return grab(z, v, d) || (g_force != 100 && swing(z, v, d));
}
void tick(double now, float dt) {
    if (now == g_now) return;  // Zombie World calls it, and the menu itself
    g_now = now;
    if (g_kept.empty() && g_hits.empty() && !g_grab.on && g_freed.empty() && g_reels.empty()) return;
    dt = std::clamp(dt, 0.f, 0.1f);
    if (now >= g_dictNext || g_dictNext - now > 3) g_dictNext = now + 1.0, have(kAttacks), have(kBites), have(kStumbles), have(kKnocks);
    reelTick(now);
    for (Hit& h : g_hits) if (h.kind >= 0) hitTick(h, now, dt);
    g_hits.erase(std::remove_if(g_hits.begin(), g_hits.end(), [](const Hit& h) { return h.kind < 0; }), g_hits.end());
    grabTick(now);
    for (size_t i = g_freed.size(); i-- > 0;) {  // whoever is still held a moment later is let go by force
        const Freed f = g_freed[i];
        if (now - f.at < 0.06 && now > f.at - 3) continue;
        if (game::exists(f.p) && playing(f.p, kBites, f.clip) && alive(f.p)) TASK::CLEAR_PED_TASKS(f.p, TRUE, FALSE);
        g_freed.erase(g_freed.begin() + long(i));
    }
    static size_t s_turn = 0;
    for (int n = 0; n < 2 && !g_kept.empty(); ++n) {
        if (s_turn >= g_kept.size()) s_turn = 0;
        Kept& k = g_kept[s_turn];
        if (!alive(k.p)) { g_kept.erase(g_kept.begin() + long(s_turn)); continue; }
        ++s_turn;
        if (now >= k.next || k.next - now > 5) k.next = now + 1.0, look(k);
    }
}
void drop(const Ped& z) {
    if (g_grab.on && (g_grab.z == z || g_grab.v == z)) letGo(false);
    for (Hit& h : g_hits) if (h.kind >= 0 && h.z == z) endHit(h);
    for (size_t i = g_kept.size(); i-- > 0;) if (g_kept[i].p == z) unlook(g_kept[i]), g_kept.erase(g_kept.begin() + long(i));
}
void off() {
    letGo(false);
    for (const Freed& f : g_freed) if (game::exists(f.p) && playing(f.p, kBites, f.clip) && alive(f.p)) TASK::CLEAR_PED_TASKS(f.p, TRUE, FALSE);
    g_freed.clear();
    for (Hit& h : g_hits) if (h.kind >= 0) endHit(h);
    g_hits.clear();
    for (const Reel& r : g_reels) if (r.on) stop(r.p, r.dict, r.clip, -8.f);
    g_reels.clear();
    for (const Kept& k : g_kept) unlook(k);
    g_kept.clear();
    g_force = -1;
    if (g_asked) for (const uint32_t d : {kAttacks, kBites, kStumbles, kKnocks}) STREAMING::REMOVE_ANIM_DICT(int(d));
    g_asked = false;
}
}  // namespace nocat::zattack

namespace nocat::ported_zattack {
void install() { util::onPluginUnload(&zattack::off); }
void off() { zattack::off(); }
void tick(double now) {
    static double s_was = 0;
    const float dt = float(std::clamp(now - s_was, 0.0, 0.1));
    s_was = now;
    zattack::tick(now, dt);
}
}  // namespace nocat::ported_zattack
