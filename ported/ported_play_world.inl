// The look of the world, street names, loot, damage, helicopters and hunting. #included by ported_play.cpp, which names where each comes from.

// ---- see through water (Clear Water): what the game wants of its water, times a share, while the camera is under it ----
struct WaterVar { const char* name; bool bright; uint32_t id = 0; float game = 0; bool ok = false, held = false; };
WaterVar g_waterVars[] = {{"water_clip_extinction_scale", false}, {"water_clip_scattering_scale", false}, {"water_clip_fog_brightness", true}};
int g_clear = 0, g_clearHeld = 0;
constexpr float kClear[] = {1.f, 2.5f, 10.f};
void waterLet() {
    for (WaterVar& v : g_waterVars) { if (v.held) hookFns().varClear(v.id); v.held = v.ok = false; }
    g_clearHeld = 0;
}
void waterTick(const Ped& me, double now) {
    static double s_next = 0, s_under = 0;
    static bool s_read = false;
    if (!g_clear) { if (g_clearHeld) waterLet(); s_under = 0; s_read = false; return; }
    if (now < s_next) return;
    s_next = now + 0.1;
    if (!hookFns().varGet || !hookFns().varSet || !hookFns().varClear) return;
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
    alignas(16) float h[4] = {};
    const bool under = yes(WATER::GET_WATER_HEIGHT(cam, reinterpret_cast<Any>(h))) ? h[0] - cam.z > 0.f : yes(PED::IS_PED_SWIMMING_UNDER_WATER(me));
    if (!under) { if (g_clearHeld) waterLet(); s_under = 0; s_read = false; return; }
    if (s_under == 0) s_under = now;
    if (now - s_under < 0.3) return;  // the game is still changing over to its underwater look
    if (!s_read) {  // its own values, read once a dive, before anything is held
        s_read = true;
        for (WaterVar& v : g_waterVars) {
            v.id = util::joaat(v.name);
            v.ok = yes(hookFns().varGet(v.id, &v.game)) && std::isfinite(v.game);
        }
    }
    if (g_clearHeld == g_clear) return;
    for (WaterVar& v : g_waterVars) if (v.ok) v.held = yes(hookFns().varSet(v.id, v.bright ? v.game * 1.5f : v.game / kClear[std::clamp(g_clear, 0, 2)]));
    g_clearHeld = g_clear;
}

// ---- longer sunsets (Sundial, clock.rs): 18:00 to 21:00 go slower. The slowdown always goes on the speed the game itself chose last. What it asks for ends
// in 7, so it is never taken for a speed of the game's own ----
constexpr int kMark = 7, kGameSpeeds[] = {5000, 2500};
constexpr float kSunsets[] = {1.f, 1.5f, 2.f, 3.f, 4.f};
int g_sunset = 0, g_sunBase = 0, g_sunAsked = 0, g_sunMisses = 0;
int sunTarget(int base, float f) { return int(std::lround(float(base) * f / 10.f)) * 10 + kMark; }
void sunLet() {
    if (g_sunAsked && g_sunBase > 0) CLOCK::_SET_MILLISECONDS_PER_GAME_MINUTE(g_sunBase);
    g_sunBase = g_sunAsked = g_sunMisses = 0;
}
void sunsetTick(double now) {
    static double s_next = 0;
    if (!g_sunset) { if (g_sunAsked) sunLet(); return; }
    if (now < s_next) return;
    s_next = now + 0.5;
    const int hour = CLOCK::GET_CLOCK_HOURS(), current = CLOCK::GET_MILLISECONDS_PER_GAME_MINUTE();
    if (current < 1 || current > 600000) return;
    const float f = hour >= 18 && hour < 21 ? kSunsets[std::clamp(g_sunset, 0, 4)] : 1.f;
    if (!(g_sunAsked && std::abs(current - g_sunAsked) <= 3)) {  // not what was asked for: the game's choice, or one of these left behind
        int real = current;
        if (current % 10 == kMark) for (int b : kGameSpeeds) for (float k : kSunsets) if (k > 1.f && sunTarget(b, k) == current) real = b;
        if (g_sunAsked && real == g_sunBase && ++g_sunMisses >= 4) {
            g_sunset = 0;
            g_sunAsked = 0;
            return util::notify("The game keeps its own clock speed: Longer Sunsets is off");
        }
        g_sunBase = real;
        g_sunAsked = real != current ? current : 0;
    } else g_sunMisses = 0;
    if (f <= 1.f) { if (g_sunAsked) { CLOCK::_SET_MILLISECONDS_PER_GAME_MINUTE(g_sunBase); g_sunAsked = 0; } return; }
    const int want = sunTarget(g_sunBase, f);
    if (g_sunAsked == want && std::abs(current - want) <= 3) return;
    CLOCK::_SET_MILLISECONDS_PER_GAME_MINUTE(want);
    g_sunAsked = want;
}

// ---- the street you're on (Street Names, streetnames.cpp) ----
struct Street { uint32_t code, label; const char* name; };
const Street kStreets[] = {
#include "ported_play_streets.inc"
};
constexpr uint64_t kStreetNative = 0x4B3E1B3FD14BEF8Dull;
constexpr uint32_t kRevealHud = 0xCF8A4ECAu;  // joaat("INPUT_REVEAL_HUD"): d-pad down, or its key
constexpr double kStreetShow = 6, kStreetHold = 4, kStreetTurn = 1;
bool g_street = false, g_streetTurn = false, g_streetWay = false;
const char* streetName(uint32_t code) {
    if (code) for (const Street& s : kStreets) if (s.code == code) return s.name;
    return nullptr;
}
void streetAt(const Vector3& at, uint32_t* street, uint32_t* crossing) {
    alignas(16) uint64_t a[4] = {}, b[4] = {};
    PATHFIND::GET_STREET_NAME_AT_COORD(at, reinterpret_cast<Any>(a), reinterpret_cast<Any>(b));
    *street = uint32_t(a[0]);
    *crossing = uint32_t(b[0]);
}
float shownFor(double until, double now) { return float(std::clamp(until - now, 0.0, 1.0)); }
void streetText(const std::string& s, float y, float size, uint32_t rgb, float alpha) {
    const uint32_t a = uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f);
    if (s.empty() || !a) return;
    ui::text(s, 0.985f + size * 0.05f, y + size * 0.07f, size, a * 7 / 10, 2);
    ui::text(s, 0.985f, y, size, rgb | a, 2);
}
bool (*g_cardUp)() = nullptr;  // ported_route.cpp: its directions card names the streets just now
void streetTick(const Ped& me, double now) {
    static double s_next = 0, s_seen = 0, s_until = 0, s_wayUntil = 0, s_since = 0;
    static uint32_t s_shown = 0, s_cross = 0, s_last = 0, s_turn = 0;
    static bool s_seated = false, s_way = false, s_was = false;
    static Vector3 s_wayAt;
    static std::string s_line, s_crossLine, s_wayLine;
    static Ped s_who;
    if (!g_street) { s_was = false; return; }
    if (!(me == s_who)) {  // a load, or the other character: a new start, perhaps in a car already (Street Names 0.8.2, 987f9da)
        s_who = me;
        s_seated = false;
        s_next = 0;
        s_shown = s_cross = s_last = s_turn = 0;
        s_line.clear();
        s_crossLine.clear();
    }
    if (!game::nativeOk(kStreetNative)) return;
    if (!s_was) { s_was = true; s_until = now + kStreetShow; s_next = 0; }
    if (now >= s_next) {
        s_next = now + 0.25;
        uint32_t street = 0, crossing = 0;
        streetAt(game::coords(me), &street, &crossing);
        const bool seated = yes(PED::IS_PED_SITTING_IN_ANY_VEHICLE(me));
        if (seated && !s_seated) s_until = now + kStreetShow;
        s_seated = seated;
        // At a junction the game names the other street for a moment, or for as long as you wait there. A turn counts once that's behind you.
        if (!street || street == s_last || (s_last && crossing == s_last)) s_turn = 0;
        else if (!s_last) s_last = street;
        else if (street != s_turn) s_turn = street, s_since = now;
        else if (now - s_since >= kStreetTurn) { s_last = street; s_turn = 0; if (seated && g_streetTurn && !(g_cardUp && g_cardUp())) s_until = now + kStreetShow; }
        if (!street && crossing) street = crossing, crossing = 0;  // only the crossing: that's the street then
        const char* name = streetName(street);
        if (name) {
            if (street != s_shown || crossing != s_cross) {
                const char* other = streetName(crossing);
                s_line = name;
                s_crossLine = other ? std::string("at ") + other : std::string();
                s_shown = street;
                s_cross = crossing;
            }
            s_seen = now;
        } else if (s_shown && now - s_seen > kStreetHold) { s_shown = s_cross = 0; s_line.clear(); s_crossLine.clear(); }
        const bool way = g_streetWay && yes(HUD::IS_WAYPOINT_ACTIVE());
        if (way) {
            const Vector3 w = MAP::_GET_WAYPOINT_COORDS();
            if (!s_way || w.x != s_wayAt.x || w.y != s_wayAt.y) {
                uint32_t a = 0, b = 0;
                streetAt(w, &a, &b);
                const char* to = streetName(a ? a : b);
                s_wayLine = to ? std::string("to ") + to : std::string();
                s_wayAt = w;
                s_wayUntil = now + kStreetShow;
            }
        } else s_wayLine.clear();
        s_way = way;
    }
    if (yes(PAD::IS_CONTROL_JUST_PRESSED(0, kRevealHud))) s_until = now + kStreetShow;
    const float a = shownFor(s_until, now), aw = std::max(a, shownFor(s_wayUntil, now));
    if (aw <= 0.f || ui::hidden()) return;
    if (yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, TRUE)) || yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE))) return;  // the phone is in that corner
    streetText(s_wayLine, 0.868f, 0.020f, 0xFFFFFF00u, aw);
    streetText(s_line, 0.900f, 0.030f, 0xFFFFFF00u, a);
    streetText(s_crossLine, 0.931f, 0.020f, 0xE0E0E000u, a);
}

// ---- loot by walking past (Auto Loot, AutoLoot.cpp and auto_loot.luau): the game's own three steps, without the animation. The body pays what it would
// have paid, once ----
using u8 = uint8_t;
using u32 = uint32_t;
using u64 = uint64_t;
struct Code { u32 rva; u8 bytes[16]; };
constexpr Code kPed{0x0526E340, {0x56, 0x48, 0x83, 0xec, 0x20, 0xe8, 0x86, 0x8f, 0x1c, 0xfb, 0x48, 0x85, 0xc0, 0x74, 0x1e, 0x48}};       // handle -> person
constexpr Code kSetPed{0x0546B690, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x39, 0x11, 0x75, 0x08, 0x48, 0x83, 0xc4, 0x20}};    // tracked reference = person
constexpr Code kSetEnt{0x05302DC0, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x39, 0x11, 0x75, 0x08, 0x48, 0x83, 0xc4, 0x20}};    // tracked reference = entity
constexpr Code kForget{0x050CB0E0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x28}};    // forget a tracked reference
constexpr Code kOwnTable{0x0302B830, {0x56, 0x48, 0x83, 0xec, 0x20, 0xc7, 0x01, 0x00, 0x00, 0x00, 0x00, 0x48, 0x89, 0xce, 0x8b, 0x8a}};  // loot table set for this person
constexpr Code kFill{0x058F84B0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x58}};
constexpr Code kGive{0x0302D060, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x38}};
constexpr Code kMarkLooted{0x0302D520, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xcf, 0x48, 0x89, 0xd1, 0x44, 0x89, 0xc3}};
constexpr u32 kResetRva = 0x01C0FF70, kListTable = 0x06712648;  // the loot list's method table, and what stands second in it
constexpr u8 kPerson = 3;                                       // entity type at +0x30
constexpr uint64_t kFreeForTask = 0xA490FD69BDBE9F54ull, kInCutscene = 0x5729033625EDA6F2ull;  // IS_PLAYER_FREE_FOR_AMBIENT_TASK, _IS_CUTSCENE_PLAYING
alignas(16) u8 g_ctx[0x40];    // +0 looter, +8 body, +0x1C no-reason mark, +0x20 loot table, +0x26 as the game sets it
alignas(16) u8 g_list[0x200];  // +0 methods, +0x10 up to 10 items, +0x100 how many
bool g_loot = false, g_lootBroken = false;
int g_looted = 0;
bool matches(const Code& c) { u8 b[16] = {}; return peek(base() + c.rva, b, 16) && !memcmp(b, c.bytes, 16); }
template <class T> T rd(u64 at) { T v{}; if (at >= 0x10000) peek(uintptr_t(at), &v, sizeof v); return v; }
template <class F> F fn(const Code& c) { return reinterpret_cast<F>(base() + c.rva); }
bool lootReady() {
    static const bool ok = [] {
        if (!base() || rd<u64>(base() + kListTable + 8) != u64(base()) + kResetRva) return false;
        for (const Code* c : {&kPed, &kSetPed, &kSetEnt, &kForget, &kOwnTable, &kFill, &kGive, &kMarkLooted}) if (!matches(*c)) return false;
        return true;
    }();
    return ok;
}
bool person(Entity h, u64* out) {
    NC_TRY { *out = fn<u64 (*)(Entity*)>(kPed)(&h); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
bool payout(u64 looter, u64 body) {
    NC_TRY {
        memset(g_list, 0, sizeof g_list);
        memset(g_ctx, 0, sizeof g_ctx);
        *reinterpret_cast<u64*>(g_list) = u64(base()) + kListTable;
        *reinterpret_cast<u32*>(g_ctx + 0x1C) = 0x33A1A783;
        u64* refs = reinterpret_cast<u64*>(g_ctx);
        fn<void (*)(u64*, u64)>(kSetPed)(&refs[0], looter);
        fn<void (*)(u64*, u64)>(kSetEnt)(&refs[1], body);
        g_ctx[0x26] = 1;
        u32 own = 0;
        if (fn<bool (*)(u32*, u64)>(kOwnTable)(&own, body)) *reinterpret_cast<u32*>(g_ctx + 0x20) = own;
        fn<void (*)(u8*, u8*)>(kFill)(g_list, g_ctx);
        fn<bool (*)(u8*, u64, u64, bool, void*)>(kGive)(g_list, looter, body, true, nullptr);
        fn<void (*)(u64, u64, u32)>(kMarkLooted)(looter, body, 0);
        for (int i = 1; i >= 0; --i) if (refs[i]) { fn<void (*)(u64, u64*)>(kForget)(refs[i], &refs[i]); refs[i] = 0; }
        return true;
    } NC_EXCEPT(0) { return false; }
    return false;
}
void lootBroke(const char* why) {
    g_lootBroken = true;
    g_loot = false;
    util::log("auto loot: off until the game restarts: %s", why);
    util::toast("Auto Loot didn't work and is off until you restart the game");
}
bool helpless(const Ped& p) { return yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE)) || yes(PED::WAS_PED_KNOCKED_OUT(p)) || yes(PED::IS_PED_FATALLY_INJURED(p)); }
bool touching(const Ped& p, const Vector3& at) {  // its middle, head, chest, hips or a foot within 60 cm, seen from above
    const auto close = [&](const Vector3& a) { return (a.x - at.x) * (a.x - at.x) + (a.y - at.y) * (a.y - at.y) <= 0.36f && std::fabs(a.z - at.z) <= 1.6f; };
    if (close(game::coords(p))) return true;
    static const int kBones[] = {int(util::joaat("skel_head")), int(util::joaat("skel_spine3")), int(util::joaat("skel_pelvis")), int(util::joaat("skel_l_foot")), int(util::joaat("skel_r_foot"))};
    for (int b : kBones) {
        const Vector3 v = game::bone(p, b);
        if ((v.x != 0.f || v.y != 0.f) && close(v)) return true;
    }
    return false;
}
bool lootOne(const Ped& me, const Ped& p) {  // false: left alone
    u64 looter = 0, body = 0;
    if (!person(me, &looter) || !person(p, &body)) { lootBroke("a person could not be looked up"); return false; }
    if (!looter || !body || looter == body || rd<u8>(looter + 0x30) != kPerson || rd<u8>(body + 0x30) != kPerson || (rd<u8>(body + 0xEE) & 1)) return false;
    if (!payout(looter, body)) { lootBroke("the game's loot code failed"); return false; }
    if (!(rd<u8>(body + 0xEE) & 1)) { lootBroke("the body was not marked as looted"); return false; }
    ++g_looted;
    return true;
}
void lootTick(const Ped& me, double now) {
    static double s_next = 0, s_keepOff = 0;
    static std::vector<Entity> s_no;
    if (!g_loot || now < s_next) return;
    s_next = now + 0.25;
    if (g_lootBroken || !lootReady()) {
        g_loot = false;
        return util::notify(g_lootBroken ? "Auto Loot is off until you restart the game" : "Auto Loot isn't made for this game version");
    }
    if (!yes(vh::invoke<BOOL>(kFreeForTask, 0))) { s_keepOff = now + 0.5; return; }  // the game's own pickup is running, among others
    if (now < s_keepOff || inCar(me) || yes(PED::IS_PED_DEAD_OR_DYING(me, TRUE)) || yes(vh::invoke<BOOL>(kInCutscene))) return;
    static Entity all[1024];
    const Vector3 at = game::coords(me);
    const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        const Ped p = all[i];
        if (p == me || !game::exists(p) || game::dist(game::coords(p), at) > 3.f || std::find(s_no.begin(), s_no.end(), p) != s_no.end()) continue;
        if (yes(ENTITY::_IS_ENTITY_FULLY_LOOTED(p)) || !helpless(p) || !yes(PED::IS_PED_HUMAN(p)) || guarded(p) || yes(PED::IS_PED_A_PLAYER(p))) continue;
        s_next = now + 0.1;
        if (!touching(p, at)) continue;
        if (!lootOne(me, p)) { if (s_no.size() >= 64) s_no.clear(); s_no.push_back(p); }
        return;
    }
}

// ---- harder hits on you (Damage Received Modifier): more taken off for each hit, by what hit you ----
enum Src { kGunshot, kMelee, kVehicle, kExplosion, kFire, kFall, kOther };
bool g_hurt = false, g_hurtKills = true;
int g_hurtPct[kOther] = {100, 100, 100, 100, 100, 100}, g_hurtArmour = 100;
std::atomic<uint64_t> g_meA{0}, g_meB{0};
std::atomic<uint32_t> g_hurtFrame{0}, g_scriptFrame{0};  // the last frame a script of the game's set your health itself: that's no hit
void onHealthSet(uint64_t, const uint64_t* args, int argc, const uint64_t*) {  // on the game's threads: no natives
    if (args && argc >= 2 && args[0] == g_meA.load() && args[1] == g_meB.load()) g_scriptFrame.store(g_hurtFrame.load());
}
Src whatHit(const Ped& me, bool armour) {
    if (yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE(me))) return kVehicle;
    if (yes(FIRE::IS_EXPLOSION_IN_SPHERE(-1, game::coords(me), 15.f))) return kExplosion;
    if (yes(FIRE::IS_ENTITY_ON_FIRE(me))) return kFire;
    if (armour) return kGunshot;  // armour only soaks bullets
    if (yes(PED::IS_PED_IN_MELEE_COMBAT(me))) return kMelee;
    const bool byPed = yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(me));
    if (yes(PED::IS_PED_FALLING(me)) || (yes(PED::IS_PED_RAGDOLL(me)) && !byPed)) return kFall;
    return byPed ? kGunshot : kOther;  // other: a story's own hits end up there, and are never made worse
}
float g_hurtLast = -1, g_armourLast = -1, g_hurtCarry = 0;
Ped g_hurtPed;
int g_hurtExtra = 0;  // for the tests: the last extra taken
void hurtTick(const Ped& me) {
    static bool s_watch = false;
    static int s_calm = 1000;
    if (!g_hurt) { g_hurtPed = Ped{}; return; }
    g_hurtFrame++;
    g_meA = me.a;
    g_meB = me.b;
    if (!s_watch) {
        s_watch = true;
        if (!hookFns().watch || !yes(hookFns().watch(0x742054EA53D89812ull, onHealthSet))) util::log("damage taken: SET_ENTITY_HEALTH can't be watched: health a story sets counts as a hit");
    }
    float hp = float(ENTITY::GET_ENTITY_HEALTH(me)), armour = PED::VI_GET_PED_VITAL(me, 1);
    if (!(g_hurtPed == me)) { g_hurtPed = me; g_hurtLast = hp; g_armourLast = armour; g_hurtCarry = 0; return; }
    const bool lost = g_hurtLast > 0 && hp > 0 && hp < g_hurtLast, lostArmour = hp > 0 && g_armourLast >= 0 && armour >= 0 && armour < g_armourLast;
    s_calm = lost || lostArmour ? 0 : std::min(s_calm + 1, 1000);
    float spill = 0;
    if (lostArmour && g_hurtArmour > 0) {
        const float extra = (g_armourLast - armour) * float(g_hurtArmour) / 100.f, take = std::min(extra, armour);
        spill = extra - take;
        if (take > 0) PED::VI_SET_PED_VITAL(me, armour -= take, 1);
    }
    g_armourLast = armour;
    if (g_hurtLast > 0 && hp > 0 && (lost || spill > 0)) {
        float drop = lost ? g_hurtLast - hp : 0, factor = 0;
        const uint32_t set = g_scriptFrame.load();
        if (set && g_hurtFrame.load() - set <= 2) drop = 0, g_hurtCarry = 0;
        if (drop > 0) {
            const Src s = whatHit(me, lostArmour);
            factor = s == kOther ? 0.f : float(g_hurtPct[s]) / 100.f;
            if (drop >= 140 && hp <= 5 && s != kExplosion) factor = 0, g_hurtCarry = 0;  // the game leaving you alive on purpose
        }
        const float extra = drop * factor + spill + g_hurtCarry;
        int whole = int(extra);
        g_hurtCarry = extra - float(whole);
        if (!g_hurtKills && float(whole) > hp - 1) whole = std::max(0, int(hp - 1)), g_hurtCarry = 0;
        if (whole > 0) {
            hp = std::max(0.f, hp - float(whole));
            ENTITY::SET_ENTITY_HEALTH(me, int(hp), Entity{}, FALSE, FALSE);
            g_hurtExtra = whole;
        }
    }
    if (hp > g_hurtLast) g_hurtCarry = 0;
    g_hurtLast = hp;
    if (s_calm == 4) ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(me);  // what hit you last is forgotten before the next hit
}

// ---- no police helicopter under four stars (No Heli 3 Stars): the two helicopter services ask here first whether they may fly ----
constexpr uintptr_t kHeliMay = 0x00B2EDD0, kHeliSlots[2] = {0x063A4350, 0x063A4410};
constexpr u8 kHeliSig[16] = {0x8A, 0x05, 0x7B, 0x6C, 0xE4, 0x08, 0x34, 0x01, 0x22, 0x81, 0xF0, 0x00, 0x00, 0x00, 0xC3, 0xCC};
bool g_noHeli = false, g_heliIn = false;
int g_heliFrom = 4;
std::atomic<int> g_stars{-1}, g_heliLeast{4};
uintptr_t g_heliWas = 0;
u8 heliMay(void* self) {
    const u8 was = reinterpret_cast<u8 (*)(void*)>(g_heliWas)(self);
    const int s = g_stars.load();
    return was && s >= 1 && s < g_heliLeast.load() ? 0 : was;
}
bool slotSwap(uintptr_t at, uintptr_t from, uintptr_t to) {
    DWORD old = 0, no = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), 8, PAGE_READWRITE, &old)) return false;
    const LONG64 was = InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(at), LONG64(to), LONG64(from));
    VirtualProtect(reinterpret_cast<void*>(at), 8, old, &no);
    return uintptr_t(was) == from;
}
bool heliReady() {
    u8 b[16] = {};
    return base() && peek(base() + kHeliMay, b, 16) && !memcmp(b, kHeliSig, 16) && rd<u64>(base() + kHeliSlots[0]) == base() + kHeliMay && rd<u64>(base() + kHeliSlots[1]) == base() + kHeliMay;
}
void heliOut() {
    if (!g_heliIn) return;
    for (uintptr_t s : kHeliSlots) slotSwap(base() + s, reinterpret_cast<uintptr_t>(&heliMay), base() + kHeliMay);
    g_heliIn = false;
}
void heliTick(const Ped& me) {
    if (!g_noHeli) { if (g_heliIn) heliOut(); return; }
    g_heliLeast = g_heliFrom;
    g_stars = PLAYER::GET_PLAYER_WANTED_LEVEL(me);
    if (g_heliIn) return;
    if (!heliReady()) { g_noHeli = false; return util::notify("No Police Helicopters isn't made for this game version"); }
    g_heliWas = base() + kHeliMay;
    g_heliIn = true;
    for (uintptr_t s : kHeliSlots) if (!slotSwap(base() + s, base() + kHeliMay, reinterpret_cast<uintptr_t>(&heliMay))) {
        heliOut();
        g_noHeli = false;
        return util::notify("No Police Helicopters couldn't be switched on");
    }
}

// ---- pelts stay perfect however the animal was shot (HuntPristine) ----
constexpr uintptr_t kScorer = 0x01833900, kWriter = 0x01833380, kWriterBack = 0x01833138;
constexpr u8 kScorerSig[16] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38};
constexpr u8 kWriterSig[16] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xF0, 0x00, 0x00, 0x00, 0x44, 0x8B};
constexpr int kPristine = 3;
using ScorerFn = void (*)(void*, int32_t*, void*, int32_t, int32_t, int32_t, int32_t);
using WriterFn = void (*)(void*, int32_t, void*);
ScorerFn g_scorerWas = nullptr;
WriterFn g_writerWas = nullptr;
uintptr_t g_writerBack = 0;
bool g_pelts = false;
int g_scorerId = 0, g_writerId = 0;
void scorer(void* a, int32_t* out, void* c, int32_t d, int32_t e, int32_t f, int32_t g) {
    if (g_scorerWas) g_scorerWas(a, out, c, d, e, f, g);
    if (out) *out = kPristine;
}
__attribute__((noinline)) void writer(void* comp, int32_t value, void* ctx) {
    if (uintptr_t(__builtin_return_address(0)) == g_writerBack) value = kPristine;  // only what a hit did to it; what a script sets stays
    if (g_writerWas) g_writerWas(comp, value, ctx);
}
void peltsOut() {
    if (g_scorerId) hookFns().unhook(g_scorerId);
    if (g_writerId) hookFns().unhook(g_writerId);
    g_scorerId = g_writerId = 0;
}
void peltsTick() {
    if (!g_pelts) { if (g_scorerId || g_writerId) peltsOut(); return; }
    if (g_scorerId && g_writerId) return;
    const HMODULE self = ::g_module;
    if (base() && self && hookFns().hook && hookFns().unhook) {
        g_writerBack = base() + kWriterBack;
        g_scorerId = hookFns().hook(self, reinterpret_cast<void*>(base() + kScorer), reinterpret_cast<void*>(&scorer), reinterpret_cast<void**>(&g_scorerWas), kScorerSig, 16);
        if (g_scorerId) g_writerId = hookFns().hook(self, reinterpret_cast<void*>(base() + kWriter), reinterpret_cast<void*>(&writer), reinterpret_cast<void**>(&g_writerWas), kWriterSig, 16);
    }
    if (g_scorerId && g_writerId) return;
    peltsOut();
    g_pelts = false;
    util::notify("Perfect Pelts isn't made for this game version");
}
