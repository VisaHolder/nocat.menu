// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// More Fun and More Vision: pets, three guns, chaos, a flying saucer, Hulk, a tsunami, helpers that come to you; night vision,
// the game's screen effects, loot through walls. Everything a switch here makes or changes is remembered and put back or removed when it
// goes off, when you change character, when you die, or by off(). Arguments marked GUESS want a look in game.
//
// Credits (all MIT): VISE (letilav0): the numbers of the vision, screen effect, breath and lightning natives, and the explosion types 9
// and 33. Buzzacaro Menu's addons (Buzzacar0, "loucuras"): the names of the saucer's props how big a flamethrower's puffs
// are, and the saucer's lamps. Riptide (Dev-gu): a jump flown by position, which blasts and lights show, waking a car before it is moved.
// How the saucer flies: flightmath.h, with its own credits. Kerosene (ACDevkit and contributors): the patterns the rest of the menu follows.
#include "seh.h"
#include "kerosene.h"
#include "powershare.h"
#include "version.h"
#include "flightmath.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include "fastmem.h"
#include "../ported/ported_flight.h"
namespace nocat::ported { bool* quiet(); void visionRows(ui::Menu& m); }
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 peds, 1 vehicles
namespace nocat::extrasm { bool byRoad(); }                // extras_more.cpp
namespace nocat { bool aiming(); bool loaded(const engine::Handle& h); bool bone(const engine::Handle& h, int tag, const engine::Vec3& origin, engine::Vec3* out); float frameTime(float wall); }  // aimcam.cpp
namespace player { void steady(const Ped& p, bool on); }  // player.cpp: stays on their feet
namespace player { void launch(const Ped& p, Vector3 v); void steady(const Ped& p, bool on); }  // in src/: Super Jump's flight
namespace nocat::wip { void hide(ui::Menu* only); }  // wip.cpp
namespace nocat::extrasn2 {
int buildFunMenu();
int buildVisionMenu();
void tick(double now);
void off();
bool check(const char* label, std::string* what);

namespace {
#include "extras_new_data.inc"
using game::vec;
constexpr float kTurn = 6.28318531f;
constexpr uint64_t kNight = 0x2F40D851A5AE175Eull, kNightIs = 0x52ABE06D336CE110ull, kHeat = 0xC9A1158E603136A2ull, kHeatIs = 0x0B15CA92A2856813ull,
                   kFxPlay = 0x4750A74C6472A2B3ull, kFxStop = 0x0A91EC79125A3413ull, kFxIs = 0x651F95D81107C58Aull, kFxLoad = 0xD4042B270C1FC6CDull,
                   kFxLoading = 0x64792738A6157FF8ull, kFxStrength = 0xA4D48DB9354B22D2ull, kFxFree = 0xDF7A164CC7262AF0ull,
                   kBreath = 0xF646A4510EBC893Full, kWater = 0x0E6AB09603F21411ull, kCalm = 0xB1B1B1967B66B052ull, kCalmAll = 0xD546F23B2B85E973ull,
                   kCalmPeds = 0xBB7A09AC66EE0B5Dull, kCrime = 0x2A828C7687AE881Bull, kCrimes = 0x6E0B837F3F717FB3ull, kBolt = 0x2E86A683986BCAC8ull,
                   kHeli = 0x785D414B252FD61Eull, kDrive = 0x9A6288581D5D55D0ull, kNode = 0x34DBCCABDC3002B3ull, kAttach = 0x54F86920946442C7ull,
                   kBite = 0x30660C9711C55BEBull, kTame = 0x320C3FF45146827Bull, kPickupIs = 0x52BF8B2E503E358Aull, kPickupObject = 0x9CF4DA51AF6643AAull,
                   kTrain = 0x3E120E8B03F73707ull, kBlast = 0x6256DACF8290A709ull, kLight = 0xF206D80B2D261FB3ull;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool need(uint64_t native, const char* what) {
    if (game::nativeOk(native)) return true;
    util::notify("%s isn't available in this game build", what);
    return false;
}
std::function<void()> needs(uint64_t native, bool* b, const char* what) {  // a switch the build can't do goes straight back off
    return [native, b, what] { if (*b && !need(native, what)) *b = false; };
}
void refuse(const char* text) {  // a refusal, at most once every two seconds
    static double s_next = 0;
    if (util::now() < s_next) return;
    s_next = util::now() + 2.0;
    util::toast("%s", text);
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand()) / float(RAND_MAX); }
float flat(float x, float y) { return std::sqrt(x * x + y * y); }
float flatDist(const Vector3& a, const Vector3& b) { return flat(a.x - b.x, a.y - b.y); }
float headingTo(const Vector3& from, const Vector3& to) { return std::atan2(-(to.x - from.x), to.y - from.y); }
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR, in the world
bool alive(const Entity& e) { return game::exists(e) && !yes(ENTITY::IS_ENTITY_DEAD(e)); }
bool otherMode() { return noclip::active() || freecam::active() || spooner::active() || teleport::busy(); }  // something else moves you
bool riding(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
void push(const Entity& e, float x, float y, float z) {  // as Sandbox's
    ENTITY::APPLY_FORCE_TO_ENTITY(e, 1, vec(x, y, z), vec(0, 0, 0), 0, FALSE, TRUE, TRUE, FALSE, TRUE);
}
uint64_t base() {  // 0 on any other version of the game
    static const uint64_t b = getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uint64_t>(getGameBase()) : 0;
    return b;
}

struct Hit { Vector3 at, normal; Entity e; };
bool cast(const Vector3& from, const Vector3& to, const Entity& ignore, Hit* out, int flags = -1) {  // as extras_player.cpp
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, flags, ignore, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t state = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);  // GET_SHAPE_TEST_RESULT
    if (state != 2 || !(hit[0] & 0xFF)) return false;
    std::memcpy(&out->at, end, sizeof(Vector3));
    std::memcpy(&out->normal, normal, sizeof(Vector3));
    out->e.a = ent[0];
    out->e.b = ent[1];
    return std::isfinite(out->at.x) && std::isfinite(out->at.y) && std::isfinite(out->at.z);
}
// Where the middle of the screen points, from beside you on. False: nothing there, and `at` is the end of the line.
bool lookHit(float range, Hit* out, Vector3* dir) {
    const Ped me = game::me();
    const Vehicle mine = game::vehicle();
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), c = game::coords(me);
    *dir = d;
    float t = std::max(0.f, (c.x - cam.x) * d.x + (c.y - cam.y) * d.y + (c.z - cam.z) * d.z);
    const float end = t + range;
    const Vector3 last = vec(cam.x + d.x * end, cam.y + d.y * end, cam.z + d.z * end);
    for (int i = 0; i < 6 && t < end; ++i) {
        if (!cast(vec(cam.x + d.x * t, cam.y + d.y * t, cam.z + d.z * t), last, mine.valid() ? mine : me, out)) break;
        if (!(out->e == me) && !(mine.valid() && out->e == mine)) return true;
        t = game::dist(cam, out->at) + 0.3f;
    }
    *out = Hit{};
    out->at = last;
    return false;
}
void line(float x1, float y1, float x2, float y2, float width, uint32_t rgba) {
    using Line = void (*)(float, float, float, float, float, uint32_t);
    static const Line fn = [] {  // ViceHook 0.11 and later; without it, dots
        HMODULE m = GetModuleHandleW(L"ViceHook.dll");
        return m ? reinterpret_cast<Line>(reinterpret_cast<void*>(GetProcAddress(m, "drawLine"))) : nullptr;
    }();
    if (fn) { fn(x1, y1, x2, y2, width / 1080.f, rgba); ui::noteDrew(); }  // ViceHook wants a share of the window's height
    else ui::rect(x1 - ui::PX(2), y1 - ui::PY(2), ui::PX(4), ui::PY(4), rgba);
}
const char* const kKeyNames[] = {"Caps Lock", "E", "X", "Shift"};
const int kKeys[] = {VK_CAPITAL, 'E', 'X', VK_SHIFT};
int g_key = 1;
bool keyHeld() {  // the key of the rows that need one; L3 on a pad
    if (ui::textInputActive() || ui::capturingKey()) return false;
    if (ui::keyDown(kKeys[std::clamp(g_key, 0, 3)])) return true;
    util::Pad pad;
    return !ui::isOpen() && util::padState(&pad) && (pad.buttons & 0x0040);
}

// ---- who is never touched ----
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;  // joaat("player_jason"), joaat("player_lucia")
bool ours(const Entity& e);  // something made here
bool friendly(const Ped& p) {
    if (!game::exists(p)) return false;
    if (p == game::me() || p == game::basePed() || yes(PED::IS_PED_A_PLAYER(p)) || bodyguards::isBodyguard(p) || ours(p)) return true;
    const Entity pc = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
    if (!pc.valid()) return false;
    const uint32_t who = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(pc));
    return who == kJason || who == kLucia;
}
bool theirs(const Entity& e) { return nocat::powershare::theirs(e); }  // another player's: their own game does it
bool storys(const Entity& e) { return !game::spawnedByKerosene(e) && uint32_t(ENTITY::GET_ENTITY_POPULATION_TYPE(e)) == 7u; }  // a mission's
bool carFree(const Vehicle& v) {  // not yours, a story's, a train, or with a friend in it
    if (!game::exists(v) || v == game::vehicle() || theirs(v) || ours(v) || storys(v) || yes(ENTITY::IS_ENTITY_ATTACHED(v))) return false;
    const uint64_t key = game::modelOf(v);
    if (key && game::nativeOk(kTrain) && (vh::invoke<uint64_t>(kTrain, key) & 0xFF)) return false;
    for (int s = -1; s < 4; ++s) if (friendly(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, s))) return false;
    return true;
}
std::vector<Entity> around(int kind, const Vector3& at, float radius, size_t most) {  // nearest first. A pool walk: not every frame
    static Entity all[1024];
    std::vector<std::pair<float, Entity>> found;
    const int n = std::clamp(nocatAll(kind, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        if (!game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), at);
        if (d <= radius) found.push_back({d, all[i]});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Entity> out;
    for (const auto& f : found) {
        if (out.size() >= most) break;
        if (kind == 1 ? carFree(f.second) : alive(f.second) && !friendly(f.second) && !storys(f.second)) out.push_back(f.second);
    }
    return out;
}
std::vector<Entity> walkers(float radius, size_t most) {  // people on foot
    std::vector<Entity> out;
    for (const Entity& p : around(0, game::coords(game::me()), radius, most * 2))
        if (out.size() < most && yes(PED::IS_PED_HUMAN(p)) && !riding(p)) out.push_back(p);
    return out;
}
bool friendNear(const Vector3& at, float r) {  // Jason, Lucia or a bodyguard there (you don't count). Looked up once a second
    static std::vector<Entity> s_friends;
    static double s_next = 0;
    static Entity all[1024];
    if (const double now = util::now(); now >= s_next) {
        s_next = now + 1.0;
        s_friends.clear();
        const Ped me = game::me();
        const int n = std::clamp(nocatAll(0, all, 1024), 0, 1024);
        for (int i = 0; i < n; ++i) if (!(all[i] == me) && friendly(all[i])) s_friends.push_back(all[i]);
    }
    for (const Entity& p : s_friends) if (game::exists(p) && game::dist(game::coords(p), at) < r) return true;
    return false;
}
Ped foe(float radius) {  // whoever is fighting you
    const Ped me = game::me();
    for (const Ped& p : game::nearbyPeds(radius, 24))
        if (yes(PED::IS_PED_IN_COMBAT(p, me)) && !friendly(p) && !engine::ped::isKilled(toHandle(p))) return p;
    return Ped{};
}

// ---- no damage while something here throws you about ----
enum { kUfoShield = 1, kHopShield = 2 };
int g_shield = 0;
Ped g_shielded;
void shield(const Ped& p, int who) {
    g_shield |= who;
    g_shielded = p;
    ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
}
void unshield(int who) {
    if (!(g_shield & who)) return;
    g_shield &= ~who;
    if (g_shield || !game::exists(g_shielded)) return;
    if (g_shielded == game::me() && (player::state().god || noclip::active())) return;  // God Mode and Noclip keep their own
    ENTITY::SET_ENTITY_INVINCIBLE(g_shielded, FALSE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(g_shielded, TRUE);
}

// ---- things made here that go once you're not in them ----
std::vector<Entity> g_left;
double g_leftNext = 0;
void discard(Entity e) {
    if (!game::exists(e)) return;
    if (e == game::vehicle()) { g_left.push_back(e); return; }
    game::deleteEntity(e);
}
void leftTick(double now) {
    if (now < g_leftNext) return;
    g_leftNext = now + 1.0;
    const Vector3 c = game::coords(game::me());
    for (size_t i = 0; i < g_left.size();) {
        const bool there = game::exists(g_left[i]);
        if (there && (g_left[i] == game::vehicle() || game::dist(game::coords(g_left[i]), c) < 60.f)) { ++i; continue; }
        if (there) game::deleteEntity(g_left[i]);
        g_left.erase(g_left.begin() + long(i));
    }
}
// Someone of ours in a seat; nobody if the game won't make one. Worker fiber.
Ped seat(const Vehicle& v, int where, const std::vector<const char*>& models) {
    uint64_t key = 0;
    for (const char* n : models) {
        const uint64_t k = util::modelKey(n);
        if (game::modelIsPed(k) && game::loadModel(k, 4000)) { key = k; break; }
    }
    if (!key) return Ped{};
    Ped p;
    bool ok = game::exists(v);
    if (ok) {
        const Vector3 c = game::coords(v);
        ok = game::createPed(key, vec(c.x, c.y, c.z + 2.5f), 0.f, &p) && game::exists(p);
    }
    game::releaseModel(key);
    if (!ok) return Ped{};
    if (!game::exists(v)) { game::deleteEntity(p); return Ped{}; }
    const engine::Handle h = toHandle(p);
    engine::entity::keep(h);
    engine::ped::ignoreEvents(h);
    engine::ped::stripLaw(h);
    const uint32_t side = engine::ped::side(toHandle(game::me()));
    engine::ped::setSide(h, side);
    engine::ped::setHomeSide(h, side);
    engine::entity::shieldFrom(h, side);
    PED::SET_PED_INTO_VEHICLE(p, v, where);
    return p;
}

// ==== Screen ====
// ---- which effects this game has: its own two lists, read (1.0.2.1). Elsewhere the answer is "maybe" ----
// Effects: +AB76118 the stacks (0x30 each, first the definition), +AB76128 how many places the table has, +AB76130 the table {name, which}: what the
// game's own search 28DFD70 walks. Looks (time cycle modifiers): +AB468C0 +88 a list sorted by name {name, where}, +90 how many (494D20).
template <typename T> bool peek(uint64_t at, T* out) { return at >= 0x10000 && fastmem::read(reinterpret_cast<const void*>(at), out, sizeof(T)); }
enum Have { kNo, kYes, kMaybe };
Have haveStack(uint32_t hash, uint64_t* def = nullptr) {
    uint32_t places = 0;
    uint64_t table = 0, stacks = 0;
    if (!base() || !peek(base() + 0xAB76128, &places) || !peek(base() + 0xAB76130, &table) || !peek(base() + 0xAB76118, &stacks)) return kMaybe;
    if (!places || places > 65536 || (places & (places - 1)) || !table || !stacks) return kMaybe;  // not loaded yet
    for (uint32_t i = 0, at = hash & (places - 1); i < places; ++i, at = (at + 1) & (places - 1)) {
        uint32_t e[2] = {};
        if (!peek(table + uint64_t(at) * 8, &e)) return kMaybe;
        if (!e[0]) return kNo;
        if (e[0] != hash) continue;
        if (def) peek(stacks + uint64_t(e[1]) * 0x30, def);
        return kYes;
    }
    return kNo;
}
Have haveLook(uint32_t hash) {
    uint16_t n = 0;
    uint64_t list = 0;
    if (!base() || !peek(base() + 0xAB468C0 + 0x90, &n) || !peek(base() + 0xAB468C0 + 0x88, &list) || !n || !list) return kMaybe;
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        uint32_t k = 0;
        if (!peek(list + uint64_t(mid) * 16, &k)) return kMaybe;
        if (k == hash) return kYes;
        if (k < hash) lo = mid + 1;
        else hi = mid;
    }
    return kNo;
}
// ---- the game's own screen effects, by name: VISE's numbers for playing them; the names as Grand Theft Menu's public list has them, with
// underscores. Five (Player_HealthHit, Player_StaminaDepleted, Player_MeleeDodge, Vehicle_NitrousBoost, HUD_PauseMenu) give numbers VISE
// found in the game's own code, so that's how they're written ----
struct Effect { const char *label, *id; };
const Effect kEffects[] = {
    {"Arcade Screen", "Overlay_ArcadeCabinetCRT"}, {"Arcade Shooter", "ArcadeShooter_Base"}, {"Arcade Shooter Slow", "ArcadeShooter_SlowMo"},
    {"Arcade Side Scroller", "ArcadeGame_SideScroller_Base"}, {"Arcade Super", "ArcadeGame_SideScroller_Super"}, {"CCTV Camera", "Equipment_CCTVLens"},
    {"Drone Camera", "Equipment_DroneLens"}, {"Drone Hit", "Equipment_DroneHit"}, {"Bug Camera", "Equipment_BugCamLens"},
    {"Borescope", "EquipmentBorescope"}, {"Telescope", "Overlay_Telescope"}, {"Peephole", "Overlay_DoorPeepHole"},
    {"Binoculars", "Equipment_ScopeBinoculars"}, {"Sniper Scope", "Equipment_ScopeSniper"}, {"Viewfinder", "CamViewfinderClarity"},
    {"High Contrast", "Mode_HiContrast"}, {"High Contrast 2", "Access_HighContrast"}, {"Washed Out", "HUD_Desat"}, {"Pause Menu Look", "HUD_PauseMenu"},
    {"Very Clear", "HUD_Clarity"}, {"Weed", "Consume_Weed"}, {"Coke", "Consume_CokeGood"}, {"Bad Coke", "Consume_CokeBad"},
    {"Coke Bump", "Player_DrugsCocaineBump"}, {"Drug Trip", "Player_DrugTripTest"}, {"Drug Trip Bent", "Player_DrugTripTest_Distort"},
    {"Club Drugs", "Mission_BilFun_ClubDrugs"}, {"Club Lights", "Mission_BilFun_LightAnims"}, {"Molly", "Mission_MoneyEscort_Molly"},
    {"Circle of Hell", "ExConDrugs_CircleHell_Base"}, {"Mangrove Trip", "Mission_MisterMangrove"}, {"Mangrove Fly", "Mission_MisterMangrove_Fly"},
    {"Drunk Eyes", "Player_DrunkLevelUp"}, {"Drunk Bent", "Player_Drunk_Distort"}, {"Rampage", "Player_Rampage"}, {"Rampage Start", "Player_RampageIntro"},
    {"Adrenaline", "Player_Adrenaline"}, {"Adrenaline Shot", "Player_HealthAdrenalinShot"}, {"Bullet Time", "Player_BulletTime"},
    {"Power Up", "Player_Buff"}, {"Fear of Missing Out", "Player_FoMo"}, {"Irredeemable", "Player_Irredeemable"},
    {"Nearly Dead", "Player_HealthLowCritical"}, {"Hurt", "Player_HealthLow"}, {"Hit", "Player_HealthHit"}, {"Out of Breath", "Player_StaminaDepleted"},
    {"Dodge", "Player_MeleeDodge"}, {"Kill", "Player_PedKill"}, {"Taser", "Weapon_Taser"}, {"Concussion", "Mission_BilHouseAtt_Concussion"},
    {"Nitrous", "Vehicle_NitrousBoost"}, {"Fuel Boost", "Vehicle_FuelBoost"}, {"Race Pulse", "RacePulse"}, {"Out of Bounds", "Mode_OutofBounds"},
    {"Busted and Wasted", "Transition_BustedWastedBW"}, {"Kill Camera", "Transition_KillCam"}, {"Flashback", "MissionFlashback"},
    {"Haunted Warehouse", "Mission_IEHauntedWarehouse_Poss"}, {"Ghost Hotel", "ExConDisc_GhostHotel"}, {"Old Malibu Club", "ExConPuzzle_Malibu"},
    {"UFO Radiation", "Mission_IEUFOAbductionDamageRadiationRoom"}, {"UFO Milk", "Mission_IEUFOAbductionMilk"}, {"Meditation", "Game_MeditationDistractionBase"},
    {"Mirror", "PhotoMode_TransformMirrorX"}, {"Rainbow Edges", "PhotoMode_ChromaticAberration"}, {"Glow", "PhotoMode_BloomMax"},
    {"Bright", "PhotoMode_ExposureMax"}, {"Warm", "PhotoMode_ColorTempMax"}, {"Cold", "PhotoMode_ColorTempMin"}, {"Strong Colours", "PhotoMode_VibrancyMax"},
    {"No Colours", "PhotoMode_VibrancyMin"}, {"Photo Filter 5", "PhotoMode_FilterSpecial05"}, {"Photo Filter 6", "PhotoMode_FilterSpecial06"},
    {"Photo Filter 7", "PhotoMode_FilterSpecial07"}, {"Photo Filter 8", "PhotoMode_FilterSpecial08"}, {"Photo Filter 9", "PhotoMode_FilterSpecial09"},
    {"Photo Filter 10", "PhotoMode_FilterSpecial10"},
};
constexpr int kEffectCount = int(sizeof kEffects / sizeof *kEffects);
enum { kUser, kChaosFx, kHeatPart };  // who asked for it
struct Playing { int which; uint32_t hash; double asked, began = 0; bool seen = false; int owner = kUser; };
std::vector<Playing> g_fx;
float g_fxStrength = 1.f;
bool fxIs(uint32_t h) { return yes(vh::invoke<BOOL>(kFxIs, h)); }
bool fxOn(int i) { return std::any_of(g_fx.begin(), g_fx.end(), [i](const Playing& p) { return p.which == i; }); }
bool fxStart(int i, int owner) {
    if (fxOn(i)) return false;
    for (uint64_t n : {kFxPlay, kFxStop, kFxIs}) if (!game::nativeOk(n)) return false;
    const uint32_t h = util::joaat(kEffects[i].id);
    if (haveStack(h) == kNo || fxIs(h)) return false;  // the game's own, now: it isn't ours to stop later
    if (game::nativeOk(kFxLoad)) vh::invoke<void>(kFxLoad, h);
    Playing p{i, h, util::now()};
    p.owner = owner;
    g_fx.push_back(p);
    return true;
}
void fxEnd(const Playing& p) {
    if (p.began > 0) vh::invoke<void>(kFxStop, p.hash);
    if (game::nativeOk(kFxFree) && game::nativeOk(kFxLoad)) vh::invoke<void>(kFxFree, p.hash);
}
void fxStop(int which, int owner = -1) {  // -1: every one started here
    for (size_t i = 0; i < g_fx.size();) {
        if ((which >= 0 && g_fx[i].which != which) || (owner >= 0 && g_fx[i].owner != owner)) { ++i; continue; }
        fxEnd(g_fx[i]);
        g_fx.erase(g_fx.begin() + long(i));
    }
}
void fxTick(double now) {
    for (size_t i = 0; i < g_fx.size();) {
        Playing& p = g_fx[i];
        if (p.began == 0) {  // loaded first: without that some of them may not show
            const bool wait = now - p.asked < 0.05 || (now - p.asked < 2.0 && game::nativeOk(kFxLoading) && yes(vh::invoke<BOOL>(kFxLoading, p.hash)));
            if (!wait) {
                vh::invoke<void>(kFxPlay, p.hash);
                if (g_fxStrength != 1.f && game::nativeOk(kFxStrength)) vh::invoke<void>(kFxStrength, p.hash, g_fxStrength);
                p.began = now;
            }
            ++i;
            continue;
        }
        const bool on = fxIs(p.hash);
        p.seen = p.seen || on;
        if (on || (!p.seen && now - p.began < 1.0)) { ++i; continue; }
        if (!p.seen) {
            util::log("screen effects: %s (%08X) didn't start", kEffects[p.which].id, unsigned(p.hash));
            if (p.owner == kUser) util::toast("The game didn't start %s", kEffects[p.which].label);
        }
        fxEnd(p);  // over by itself, or never there
        g_fx.erase(g_fx.begin() + long(i));
    }
}

int effectNo(const char* id) {
    for (int i = 0; i < kEffectCount; ++i) if (!strcmp(kEffects[i].id, id)) return i;
    return -1;
}
// ---- looks: the game's time cycle modifiers, one at a time, as Weather's Rain and Snow use them (theirs come back by themselves) ----
constexpr uint64_t kLookIn = 0x0B7E27F3006D85F6ull, kLookOff = 0x29CB6E04F1C0B50Dull, kLookStrength = 0x3AB3C0C80248B363ull, kLookIndex = 0x6C1D4C2C58FAC6BDull;
const Effect kLooks[] = {
    {"Trip", "LOGtrip"}, {"Trip, Moving", "LOGtripAnim"}, {"Trip, Moving 2", "LOGtripAnim2"}, {"Big Trip", "MKU_drugtrip"}, {"Dirty Trip", "MKU_drugtripDirty"},
    {"Clean Trip", "MKU_drugtripClean"}, {"Red Room", "MKU_drugtripRedroom"}, {"Big Trip, Moving", "MKU_drugtrip_animated"}, {"Big Trip, Moving 2", "MKU_drugtrip_animated2"},
    {"Hell", "hellTrip"}, {"Hell, Moving", "hellTrip_animated"}, {"Hell 2", "hell2Trip"}, {"Hell 2, Moving", "hellTrip2_animated"}, {"Super Jump Trip", "SuperjumpTrip_new"},
    {"First Tingle", "Drug_Mandy_FirstTingle"}, {"Coming Up", "Drug_Mandy_ComingUp"}, {"Feeling It", "Drug_Mandy_FeelingIt"}, {"Spangled", "Drug_Mandy_Spangled"},
    {"Coming Down", "Drug_Mandy_ComingDown"}, {"Club Fight", "Mission_MoneyEsc_DrugsClubFight"}, {"Coke Colours", "POSTFX_DRUG_coke_gradingGOOD"},
    {"Bad Coke Colours", "POSTFX_DRUG_coke_gradingBAD"}, {"Coke Edges", "POSTFX_DRUG_coke_chromaticBAD"}, {"Coke Warp", "POSTFX_DRUG_coke_UV"}, {"Heartbeat", "heartbeat"},
    {"Heartbeat, Moving", "heartbeat_anim"}, {"Breathing", "MKU_breathe"}, {"Scuba Mask", "POSTFX_ScubaMask"}, {"Party", "PartyMode_01"}, {"Goggles Look", "POSTFX_NightVision"},
    {"Cheat Look 1", "CheatCODE_1"}, {"Cheat Look 2", "CheatCODE_2"}, {"Cheat Look 3", "CheatCODE_3"}, {"Cheat Look 4", "CheatCODE_4"}, {"Cheat Look 5", "CheatCODE_5"},
    {"Cheat Look 6", "CheatCODE_6"}, {"Cheat Look 7", "CheatCODE_7"}, {"Cheat Look 8", "CheatCODE_8"}, {"Cheat Look 9", "CheatCODE_9"}, {"Cheat Look 10", "CheatCODE_10"},
    {"Cheat Look 11", "CheatCODE_11"}, {"Cheat Look 12", "CheatCODE_12"}, {"Cheat Look 13", "CheatCODE_13"}, {"Cheat Look 14", "CheatCODE_14"}, {"Cheat Look 15", "CheatCODE_15"},
};
constexpr int kLookCount = int(sizeof kLooks / sizeof *kLooks);
int g_look = -1, g_lookIndex = -1;
const Effect& lookOf(int i) { return i < kLookCount ? kLooks[i] : kEffects[i - kLookCount]; }  // nearly every effect's name is a look's too
bool asLook(int effect) { const uint32_t h = util::joaat(kEffects[effect].id); return haveStack(h) == kNo && haveLook(h) == kYes; }
void lookOff() {
    if (g_look < 0) return;
    g_look = -1;
    if (vh::invoke<int>(kLookIndex) == g_lookIndex) vh::invoke<void>(kLookOff);  // only ours: a mission's is left alone
}
void lookOn(int i) {
    const bool same = g_look == i;
    lookOff();
    if (same) return;
    for (uint64_t n : {kLookIn, kLookOff, kLookStrength, kLookIndex}) if (!need(n, "Screen Effects")) return;
    const uint32_t h = util::joaat(lookOf(i).id);
    if (haveLook(h) == kNo) return util::notify("This game doesn't have that one");
    vh::invoke<void>(kLookIn, h, 0.5f);
    vh::invoke<void>(kLookStrength, g_fxStrength);
    g_lookIndex = vh::invoke<int>(kLookIndex);
    g_look = i;
}

// ---- night vision. The game's own switch (3C248E0) starts effect BA6F5E18 and nothing else. Where the game has no such effect, or says it
// isn't on a second later, the picture is brightened here (ViceHook's time cycle) with a green tint: seen working in game. (ViceHook uses the look
// EquipmentNightVision; a picture of ours with Night Vision on was one flat green, so that stays in the lab's scan until it's seen right.) ----
struct Vision { bool on = false, chaos = false, set = false, asked = false; double at = 0; };
Vision g_night;
float g_nightBright = 3.f, g_exposure = 0.f;
bool g_nightOwn = false;
constexpr uint32_t kNightFx = 0xBA6F5E18u, kHeatFx = 0x26B87DACu;
template <typename F> F hook(const char* name) {
    HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}
void expose(float by) {  // the picture brighter or darker than the game's own; 0 gives it back
    if (by == g_exposure) return;
    static const auto get = hook<BOOL (*)(uint32_t, float*)>("timecycleVarGet");
    static const auto set = hook<BOOL (*)(uint32_t, float)>("timecycleVarSet");
    static const auto clear = hook<void (*)(uint32_t)>("timecycleVarClear");
    static const uint32_t var = util::joaat("postfx_exposure");
    static float s_was = 0.f;
    if (!get || !set || !clear) return;
    if (by == 0.f) { clear(var); g_exposure = 0.f; return; }
    if (g_exposure == 0.f && (!yes(get(var, &s_was)) || !std::isfinite(s_was))) return;
    if (yes(set(var, s_was + by))) g_exposure = by;
}
void nightTick(double now) {
    Vision& v = g_night;
    const bool want = v.on || v.chaos;
    if (want && !v.asked) {
        v.asked = true;
        v.at = now;
        g_nightOwn = haveStack(kNightFx) != kYes || !game::nativeOk(kNightIs);
        if (!g_nightOwn && game::nativeOk(kFxLoad)) vh::invoke<void>(kFxLoad, kNightFx);
    }
    if (want && !g_nightOwn && !v.set && now - v.at > 0.05 && (now - v.at > 2.0 || !game::nativeOk(kFxLoading) || !yes(vh::invoke<BOOL>(kFxLoading, kNightFx)))) {
        vh::invoke<void>(kNight, TRUE);
        v.set = true;
        v.at = now;
    }
    if (want && v.set && !g_nightOwn && now - v.at > 1.0 && !yes(vh::invoke<BOOL>(kNightIs))) {
        g_nightOwn = true;
        util::log("night vision: the game's own didn't start, brightened here instead");
    }
    if (!want && v.asked) {
        if (v.set) vh::invoke<void>(kNight, FALSE);
        v.set = v.asked = g_nightOwn = false;
    }
}
struct Limb { const char *a, *b; float upA, upB, wide; int tagA, tagB; };
void visionTick(double now) {
    if (g_night.on || g_night.chaos || g_night.asked) nightTick(now);
    expose(g_nightOwn ? g_nightBright : 0.f);
    if (g_nightOwn && !ui::hidden()) ui::rect(0.f, 0.f, 1.f, 1.f, 0x18FF4A22);
}

// ---- loot ----
bool g_loot = false, g_lootCash = true, g_lootPickups = true, g_lootEggs = true;
float g_lootRange = 120.f;
struct Egg { const char *name, *text, *needs; int group; const char* region; float x, y, z; bool part; };
const Egg kEggs[] = {
#include "eggs_data.inc"
};
const struct { const char *model, *name; } kLoot[] = {  // from objects.txt
    {"prop_am_com_cash_pile_pocket_01a", "Cash"}, {"prop_am_com_cash_pile_pocket_01b", "Cash"}, {"prop_am_com_cash_pile_pocket_01d", "Cash"},
    {"prop_am_com_cash_pile_pocket_01f", "Cash"}, {"prop_am_com_cash_pile_pocket_02a", "Cash"}, {"prop_am_com_cash_pile_used_01a", "Cash"},
    {"prop_am_com_cash_pile_used_02a", "Cash"}, {"prop_am_com_cash_pile_used_03a", "Cash"}, {"prop_am_com_cash_pile_used_04a", "Cash"},
    {"prop_am_com_cash_clip_pocket_01a", "Cash"}, {"prop_am_com_cash_clip_pocket_01b", "Cash"}, {"prop_am_com_cash_roll_pocket_01a", "Cash"},
    {"prop_am_com_cash_envelope_pocket_01a", "Cash Envelope"}, {"prop_am_rob_lockbox_03a", "Lockbox"}, {"prop_am_rob_lockbox_03b", "Lockbox"},
    {"prop_am_rob_lockbox_yacht_01b", "Lockbox"}, {"prop_am_rob_safe_reinforced_medium_01a", "Safe"}, {"prop_am_rob_safe_reinforced_large_01a", "Safe"},
    {"prop_am_jewel_watch_01b", "Watch"}, {"prop_am_jewel_watch_02a", "Watch"}, {"prop_am_excon_watch_crowex_01a", "Watch"},
    {"prop_am_jewel_earring_01b", "Earrings"}, {"prop_am_jewel_necklace_02a", "Necklace"}, {"prop_am_jewel_bust_01a", "Jewellery"},
    {"prop_am_jewel_bust_01b", "Jewellery"}, {"prop_am_jewel_bust_01c", "Jewellery"}, {"prop_am_jewel_bust_02a", "Jewellery"},
    {"prop_am_jewel_bust_02b", "Jewellery"}, {"prop_am_ld_dis_goldcoin_01a", "Gold Coin"}, {"prop_am_collect_meteorite_alien_01a", "Meteorite"},
    {"prop_am_pu_player_armour_01a", "Armour"}, {"prop_am_com_bag_firstaid_01a", "First Aid"}, {"prop_am_coke_bale_01a", "Coke"},
    {"prop_am_guncase_01a", "Gun Case"}, {"prop_am_guncase_02a", "Gun Case"}, {"prop_am_guncase_03a", "Gun Case"}, {"prop_am_guncase_06a", "Gun Case"},
    {"prop_am_guncase_07a", "Gun Case"}, {"prop_am_gun_bag_pile_01a", "Gun Bag"},
};
struct Loot { Entity e; const char* name; int kind; };  // 0 valuables, 1 a pickup
std::vector<Loot> g_found, g_finding;
Entity g_objects[4096];
int g_objectCount = 0, g_objectAt = 0;
double g_lootNext = 0;
void lootForget() {
    g_found.clear();
    g_finding.clear();
    g_objectCount = g_objectAt = 0;
    g_lootNext = 0;
}
void lootScan(double now) {
    static const std::unordered_map<uint64_t, const char*> s_names = [] {
        std::unordered_map<uint64_t, const char*> m;
        for (const auto& l : kLoot) m[util::modelKey(l.model)] = l.name;
        return m;
    }();
    if (g_objectAt < g_objectCount) {
        for (int k = 0; k < 80 && g_objectAt < g_objectCount; ++k) {  // a few a frame
            const Entity e = g_objects[g_objectAt++];
            if (!game::exists(e)) continue;
            const auto it = s_names.find(game::modelOf(e));
            if (it == s_names.end() || !yes(ENTITY::IS_ENTITY_VISIBLE(e))) continue;
            if (std::none_of(g_finding.begin(), g_finding.end(), [&](const Loot& l) { return l.e == e; })) g_finding.push_back({e, it->second, 0});
        }
        if (g_objectAt >= g_objectCount) g_found = g_finding;
        return;
    }
    if (now < g_lootNext) return;
    g_lootNext = now + 2.0;
    g_finding.clear();
    g_objectCount = std::clamp(worldGetAll(VH_WORLD_OBJECTS, g_objects, 4096), 0, 4096);
    g_objectAt = 0;
    static Entity picks[256];
    const int n = game::nativeOk(kPickupIs) && game::nativeOk(kPickupObject) ? std::clamp(worldGetAll(VH_WORLD_PICKUPS, picks, 256), 0, 256) : 0;
    for (int i = 0; i < n; ++i) {
        if (!yes(vh::invoke<BOOL>(kPickupIs, picks[i]))) continue;
        const Entity o = vh::invoke<Entity>(kPickupObject, picks[i]);
        if (!o.valid() || !game::exists(o)) continue;
        const auto it = s_names.find(game::modelOf(o));
        g_finding.push_back({o, it == s_names.end() ? "Pickup" : it->second, 1});
    }
    if (!g_objectCount) g_found = g_finding;
}
void mark(const Vector3& at, const std::string& name, float away, uint32_t colour) {
    float x, y;
    if (!game::worldToScreen(at, &x, &y)) return;
    const std::string s = name + util::fmt("  %.0f m", double(away));
    ui::rect(x - ui::PX(3), y - ui::PY(3), ui::PX(6), ui::PY(6), 0x000000C0);
    ui::rect(x - ui::PX(2), y - ui::PY(2), ui::PX(4), ui::PY(4), colour);
    ui::text(s, x + ui::PX(1), y + ui::PY(13), 0.0125f, 0x000000C0, 1);
    ui::text(s, x, y + ui::PY(12), 0.0125f, colour, 1);
}
void lootTick(double now) {
    lootScan(now);
    if (ui::hidden()) return;
    const Vector3 c = game::coords(game::me());
    int shown = 0;
    for (const Loot& l : g_found) {
        if (shown >= 40) break;
        if (!(l.kind ? g_lootPickups : g_lootCash) || !game::exists(l.e)) continue;
        const Vector3 p = game::coords(l.e);
        const float d = game::dist(p, c);
        if (d > g_lootRange) continue;
        mark(p, l.name, d, l.kind ? 0x7CD8FFFF : 0x8CF2A0FF);
        ++shown;
    }
    if (!g_lootEggs) return;
    for (const Egg& e : kEggs) {
        const float d = flat(e.x - c.x, e.y - c.y);
        if (d < g_lootRange) mark(vec(e.x, e.y, e.z != 0.f ? e.z : c.z), e.part ? e.name + 3 : e.name, d, 0xFFD166FF);  // most have no height: yours
    }
}

// ==== Fun ====
// ---- lifted into the air: the beam, the saucer and Chaos share it ----
enum { kDrop, kBurst, kVanish };
constexpr uint64_t kDown = 0xF5B6A5D706FBD80Full, kAwake = 0x0F1DF8CF8EFCEE52ull;
void wake(const Entity& car) {  // a parked car sleeps and ignores its speed until then (Riptide)
    ENTITY::SET_ENTITY_DYNAMIC(car, TRUE);
    if (game::nativeOk(kAwake)) vh::invoke<void>(kAwake, car);
}
struct Lift { Entity e; bool ped; float speed; double from, until, kicked; int end; bool chaos, beam; int health; bool down; Vector3 base{}; double last = 0; float up = 0; bool put = false; };
std::vector<Lift> g_lifts;
bool lift(const Entity& e, float speed, double secs, int end, bool chaos, bool beam) {
    if (!game::exists(e) || theirs(e) || g_lifts.size() >= 24) return false;
    for (const Lift& l : g_lifts) if (l.e == e) return false;
    const bool ped = yes(ENTITY::IS_ENTITY_A_PED(e)), car = !ped && yes(ENTITY::IS_ENTITY_A_VEHICLE(e));
    if (ped ? friendly(e) || storys(e) || riding(e) : !car || !carFree(e)) return false;
    ENTITY::SET_ENTITY_HAS_GRAVITY(e, FALSE);
    const double now = util::now();
    Lift l{e, ped, speed, now, now + secs, 0.0, end, chaos, beam, ped ? ENTITY::GET_ENTITY_HEALTH(e) : 0, false};
    if (ped && yes(PED::IS_PED_HUMAN(e)) && nocat::loaded(toHandle(e)) && game::nativeOk(kDown)) {  // limp, so they move: as Sandbox's Ragdoll Gun. Never an animal: that crashes the game (Riptide)
        PED::SET_PED_CAN_RAGDOLL(e, TRUE);
        TASK::TASK_KNOCKED_OUT(e, 0, FALSE);
        l.down = true;
    }
    if (car) wake(e);
    l.base = game::coords(e);
    l.last = now;
    g_lifts.push_back(l);
    return true;
}
void spare(const Lift& l) {  // being knocked out takes their health to 10: given back
    const int h = ENTITY::GET_ENTITY_HEALTH(l.e);
    if (l.down && h > 0 && h <= 10 && h < l.health) ENTITY::SET_ENTITY_HEALTH(l.e, l.health, Entity{}, FALSE, FALSE);
}
void drop(const Lift& l) {
    if (!game::exists(l.e)) return;
    ENTITY::SET_ENTITY_HAS_GRAVITY(l.e, TRUE);
    if (!l.down || !alive(l.e)) return;
    spare(l);
    TASK::CLEAR_PED_TASKS(l.e, FALSE, FALSE);
}
void dropAll(bool chaosOnly) {
    for (size_t i = 0; i < g_lifts.size();) {
        if (chaosOnly && !g_lifts[i].chaos) { ++i; continue; }
        drop(g_lifts[i]);
        g_lifts.erase(g_lifts.begin() + long(i));
    }
}
void liftTick(double now) {
    for (size_t i = 0; i < g_lifts.size();) {
        Lift& l = g_lifts[i];
        const bool there = game::exists(l.e);
        if (!there || now >= l.until) {
            if (there) {
                drop(l);
                const Vector3 p = game::coords(l.e);
                if (l.end == kBurst && game::dist(p, game::coords(game::me())) > 8.f && !friendNear(p, 9.f)) FIRE::ADD_EXPLOSION(p, 0, 1.f, TRUE, FALSE, 0.4f);
                if (l.end == kVanish && game::streetEntity(l.e)) { Entity e = l.e; game::deleteEntity(e); }
            }
            g_lifts.erase(g_lifts.begin() + long(i));
            continue;
        }
        if (l.down && alive(l.e)) spare(l);
        if (l.ped && !yes(PED::IS_PED_RAGDOLL(l.e))) {  // someone on their feet only moves with a push
            if (now - l.kicked > 0.6) { push(l.e, 0.f, 0.f, 6.f); l.kicked = now; }
        } else {
            ENTITY::SET_ENTITY_VELOCITY(l.e, vec(0.f, 0.f, l.speed));
        }
        // a speed that moves nothing (a sleeping car, someone stuck): then it's put a little higher every frame
        const float dt = float(std::clamp(now - l.last, 0.0, 0.1)), risen = game::coords(l.e).z - l.base.z;
        l.last = now;
        if (!l.put && now - l.from > 0.9 && risen < l.speed * 0.25f) { l.put = true; l.up = std::max(0.f, risen); }
        if (l.put) {
            l.up += l.speed * dt;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(l.e, vec(l.base.x, l.base.y, l.base.z + l.up), FALSE, FALSE, FALSE, 0.f);
        }
        if (l.beam && game::nativeOk(kLight)) {  // a column of green light over them
            const Vector3 p = game::coords(l.e);
            for (int k = 0; k < 4; ++k) GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(p.x, p.y, p.z + 2.f + 5.f * float(k)), 120, 255, 180, 11.f, 160.f - 30.f * float(k));
        }
        ++i;
    }
}

// ---- three guns ----
bool g_flame = false, g_boltGun = false, g_beamGun = false;
float g_flameRange = 14.f, g_beamTime = 6.f;
int g_beamEnd = kDrop;
double g_shotAt = -100, g_puffNext = 0, g_fireNext = 0, g_gunNext = 0, g_beamNext = 0, g_boltShown = 0;
Vector3 g_boltTo{};
struct Burning { Vector3 at; double until; };
std::vector<Burning> g_fires;
void firesOut(double now) {
    for (size_t i = 0; i < g_fires.size();) {
        if (now < g_fires[i].until) { ++i; continue; }
        FIRE::STOP_FIRE_IN_RANGE(g_fires[i].at, 2.5f);
        g_fires.erase(g_fires.begin() + long(i));
    }
}
// ---- the game's own particles (asset "core", the calls Sandbox's Fire Trail and Black Hole use) ----
constexpr uint32_t kCore = 0xC27BFEA1u;  // joaat("core")
constexpr uint64_t kFxLoopAt = 0x98DF1D7AC33CD18Cull, kFxOnce = 0xAEF262DAD70A4BA1ull;
bool coreReady() {
    if (yes(STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(kCore))) return true;
    STREAMING::REQUEST_NAMED_PTFX_ASSET(kCore);
    return false;
}
void once(const char* fx, const Vector3& at, float size) {
    if (!coreReady()) return;
    GRAPHICS::USE_PARTICLE_FX_ASSET(int(kCore));
    vh::invoke<int>(kFxOnce, int(util::joaat(fx)), at, Vector3{}, size, FALSE, FALSE, FALSE, FALSE, 0);
}
struct Glow { int h = 0; uint32_t fx = 0; };  // one that goes on until it's told to stop, moved every frame
std::vector<std::pair<int, double>> g_fading;  // told to stop: the flames in the air burn out first
void glowAt(Glow& g, uint32_t fx, const Vector3& at, const Vector3& rot, float size) {
    if (g.h > 0 && (g.fx != fx || !yes(GRAPHICS::DOES_PARTICLE_FX_LOOPED_EXIST(g.h)))) g.h = 0;
    if (g.h <= 0) {
        if (!coreReady()) return;
        GRAPHICS::USE_PARTICLE_FX_ASSET(int(kCore));
        g.h = vh::invoke<int>(kFxLoopAt, int(fx), at, rot, size, FALSE, FALSE, FALSE, FALSE, 0);
        g.fx = fx;
        return;
    }
    GRAPHICS::SET_PARTICLE_FX_LOOPED_OFFSETS(g.h, at, rot);
    GRAPHICS::SET_PARTICLE_FX_LOOPED_SCALE(g.h, size);
}
void glowStop(Glow& g, double fade) {
    if (g.h > 0) {
        GRAPHICS::STOP_PARTICLE_FX_LOOPED(g.h, FALSE);
        if (fade > 0) g_fading.push_back({g.h, util::now() + fade});
        else GRAPHICS::REMOVE_PARTICLE_FX(g.h, FALSE);
    }
    g.h = 0;
}
void fadeTick(double now) {
    for (size_t i = 0; i < g_fading.size();) {
        if (now < g_fading[i].second) { ++i; continue; }
        GRAPHICS::REMOVE_PARTICLE_FX(g_fading[i].first, FALSE);
        g_fading.erase(g_fading.begin() + long(i));
    }
}

// ---- the flamethrower: one jet from the muzzle to where you aim. The fires stay where they are along it and burn all the time, so they're fully grown
// and run into each other; flames that fly out of the gun one by one are gone before they've grown (seen in game) ----
constexpr int kJet = 24;
Glow g_jet[kJet];
bool g_jetOn = false;
Vector3 g_jetWay{};     // for the other players (powershare.cpp), as g_jetReach
float g_jetReach = 0;
double g_jetFrom = 0, g_jetBurn = 0;
void jetOff(double fade) {
    if (!g_jetOn) return;
    for (Glow& g : g_jet) glowStop(g, fade);
    g_jetOn = false;
}
bool mayBurn(const Entity& e) {
    if (!game::exists(e) || theirs(e) || ours(e) || storys(e) || yes(FIRE::IS_ENTITY_ON_FIRE(e))) return false;
    if (yes(ENTITY::IS_ENTITY_A_PED(e))) return !friendly(e);
    return yes(ENTITY::IS_ENTITY_A_VEHICLE(e)) && carFree(e);
}
void jetTick(double now, const Ped& me) {
    if (now - g_shotAt > 0.25) return jetOff(1.2);
    Hit h;
    Vector3 d;
    lookHit(60.f, &h, &d);
    const Entity gun = vh::invoke<Entity>(0x650F4A03C4C6F56Cull, me, 0);  // GET_CURRENT_PED_WEAPON_ENTITY_INDEX
    const Vector3 g = gun.valid() && game::exists(gun) ? game::coords(gun) : game::offset(me, 0.25f, 0.5f, 0.45f);
    const float l = game::dist(g, h.at);
    Vector3 way = d;
    if (l > 1.5f) way = vec((h.at.x - g.x) / l, (h.at.y - g.y) / l, (h.at.z - g.z) / l);
    const Vector3 from = vec(g.x + way.x * 0.45f, g.y + way.y * 0.45f, g.z + way.z * 0.45f);
    // its end: what it meets first, seen from the gun, or as far as it reaches
    float reach = g_flameRange;
    const bool met = cast(from, vec(from.x + way.x * reach, from.y + way.y * reach, from.z + way.z * reach), me, &h);
    if (met) reach = std::max(0.5f, game::dist(from, h.at));
    if (!g_jetOn) { g_jetOn = true; g_jetFrom = now; }
    reach = std::min(reach, 2.f + float(now - g_jetFrom) * 30.f);  // it shoots out, and doesn't just appear
    g_jetWay = way;
    g_jetReach = reach;
    const float deg = game::rotIsDegrees() ? 360.f / kTurn : 1.f, pitch = std::asin(std::clamp(way.z, -1.f, 1.f)), yaw = std::atan2(-way.x, way.y);
    const Vector3 rot = vec((pitch - kTurn * 0.25f) * deg, 0.f, yaw * deg);  // the flame's own "up" laid along the jet
    static const uint32_t torch = util::joaat("ent_amb_fire_torch"), fire = util::joaat("ent_amb_fire_bonfire");
    const float t = float(std::fmod(now, 1000.0));
    for (int i = 0; i < kJet; ++i) {
        const float at = reach * (float(i) + 0.5f) / float(kJet), wide = 0.02f + at * 0.035f;
        const float x = std::sin(t * 17.f + float(i) * 2.1f) * wide, z = std::cos(t * 13.f + float(i) * 1.7f) * wide;
        const Vector3 p = vec(from.x + way.x * at + std::cos(yaw) * x, from.y + way.y * at + std::sin(yaw) * x, from.z + way.z * at + z);
        glowAt(g_jet[i], i % 2 ? fire : torch, p, rot, i % 2 ? 0.22f + at * 0.085f : 0.6f + at * 0.2f);
        if (i % 4 == 1 && game::nativeOk(kLight)) GRAPHICS::DRAW_LIGHT_WITH_RANGE(p, 255, 130, 40, 5.f + at * 0.3f, 45.f);
    }
    if (now >= g_puffNext) {  // what burns you: small blasts of type 9 all along it, as Buzzacaro's and Menyoo's
        g_puffNext = now + 0.035;
        const float at = 3.f + std::fmod(t * 37.f, std::max(0.1f, reach - 3.f));
        const Vector3 p = vec(from.x + way.x * at, from.y + way.y * at, from.z + way.z * at);
        if (reach > 3.2f && !friendNear(p, 2.5f)) FIRE::ADD_EXPLOSION(p, 9, 0.35f, FALSE, FALSE, 0.f);
    }
    if (now < g_jetBurn) return;
    g_jetBurn = now + 0.2;
    if (met && mayBurn(h.e)) FIRE::START_ENTITY_FIRE(h.e, 1.0f, 0, 0);
    const Vector3 half = vec(from.x + way.x * reach * 0.5f, from.y + way.y * reach * 0.5f, from.z + way.z * reach * 0.5f);
    for (int kind = 0; kind < 2; ++kind)  // everyone and every car the jet goes over
        for (const Entity& e : around(kind, half, reach * 0.5f + 2.f, 12)) {
            const Vector3 p = game::coords(e);
            const float at = std::clamp((p.x - from.x) * way.x + (p.y - from.y) * way.y + (p.z - from.z) * way.z, 0.f, reach);
            const float off_ = game::dist(p, vec(from.x + way.x * at, from.y + way.y * at, from.z + way.z * at));
            if (at > 1.f && off_ < (kind ? 1.9f : 1.f) + at * 0.04f && mayBurn(e)) FIRE::START_ENTITY_FIRE(e, 1.0f, 0, 0);
        }
    if (!met || now < g_fireNext || reach < 2.5f || friendNear(h.at, 3.f)) return;
    g_fireNext = now + 0.4;
    FIRE::START_SCRIPT_FIRE(h.at, 3.f, Any(0), 0.6f, 0);
    g_fires.push_back({h.at, now + 8.0});
    if (g_fires.size() > 24) g_fires.front().until = 0;
}

// ---- lightning: only what the game itself draws. Its own strike on the spot, a blast of type 33, and its electric sparks there for a moment ----
constexpr int kArc = 9;
Glow g_arc[kArc];
void bolt(const Vector3& at) {
    if (game::nativeOk(kBolt)) vh::invoke<void>(kBolt, at);
    MISC::FORCE_LIGHTNING_FLASH();  // as World > Lightning Strike
    FIRE::ADD_EXPLOSION(at, 33, 1.f, TRUE, FALSE, 0.5f);
    nocat::powershare::event(nocat::powershare::kBolt, at, 0, 0, 0, 0, 0);
    once("ent_amb_electric_sparks_lrg", at, 3.f);
    g_boltTo = at;
    g_boltShown = util::now() + 0.7;
}
void boltTick(double now) {
    if (now >= g_boltShown) {
        for (Glow& g : g_arc) glowStop(g, 0.3);
        g_boltShown = 0;
        return;
    }
    static const uint32_t crackle = util::joaat("ent_amb_electric_crackle"), burst = util::joaat("ent_anm_electric_sparks_burst_loop");
    for (int i = 0; i < kArc; ++i) {
        const float up = i < 3 ? 0.2f : float(i - 2) * 2.2f, wide = i < 3 ? 1.2f : 0.35f;
        glowAt(g_arc[i], i % 2 ? burst : crackle, vec(g_boltTo.x + rnd(-wide, wide), g_boltTo.y + rnd(-wide, wide), g_boltTo.z + up), vec(0, 0, 0), i < 3 ? 3.f : 2.2f);
    }
    if (game::nativeOk(kLight)) {
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(g_boltTo.x, g_boltTo.y, g_boltTo.z + 2.f), 170, 200, 255, 40.f, 220.f);
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(g_boltTo.x, g_boltTo.y, g_boltTo.z + 12.f), 170, 200, 255, 40.f, 120.f);
    }
}
// The trigger: a shot, or the button while you aim (a pistol's shot is one moment, the button is as long as you hold it). As the Portal Gun asks.
bool pulling(const Ped& me) {
    if (yes(PED::IS_PED_SHOOTING(me))) return true;
    if (ui::textInputActive() || ui::isOpen() || !nocat::aiming() || !engine::weapon::isGun(engine::weapon::held(toHandle(me)))) return false;
    util::Pad pad{};
    return PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_ATTACK")) > 0.5f || (ui::padReading(&pad) && pad.rightTrigger > 120) || ui::keyDown(VK_LBUTTON);
}
Entity beamTarget() {  // what the crosshair is on, else whoever or whatever is closest to it
    Hit h;
    Vector3 d;
    Entity e = lookHit(200.f, &h, &d) && game::exists(h.e) ? h.e : game::aimedEntity();
    if (game::exists(e) && yes(ENTITY::IS_ENTITY_A_PED(e)) && riding(e)) e = PED::GET_VEHICLE_PED_IS_USING(e, FALSE);
    if (game::exists(e) && (yes(ENTITY::IS_ENTITY_A_PED(e)) || yes(ENTITY::IS_ENTITY_A_VEHICLE(e)))) return e;
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
    float best = 0.9903f;  // 8 degrees
    e = Entity{};
    for (int kind = 0; kind < 2; ++kind)
        for (const Entity& o : around(kind, game::coords(game::me()), 80.f, 40)) {
            const Vector3 p = game::coords(o);
            const float l = std::max(0.1f, game::dist(p, cam)), k = ((p.x - cam.x) * d.x + (p.y - cam.y) * d.y + (p.z - cam.z) * d.z) / l;
            if (k > best && !(kind == 0 && riding(o))) { best = k; e = o; }
        }
    return e;
}
void gunTick(double now, const Ped& me) {
    if (riding(me)) return jetOff(1.2);
    if (pulling(me)) {
        g_shotAt = now;
        if (g_boltGun && now >= g_gunNext) {
            g_gunNext = now + 0.6;
            Hit h;
            Vector3 d;
            if (lookHit(300.f, &h, &d)) {
                if (game::dist(h.at, game::coords(me)) < 10.f) refuse("Lightning Gun: too close");
                else if (friendNear(h.at, 5.f)) refuse("Lightning Gun: one of yours is too close");
                else bolt(h.at);
            }
        }
        if (g_beamGun && now >= g_beamNext) {
            g_beamNext = now + 0.25;
            const Entity e = beamTarget();
            if (!e.valid()) refuse("Abduction Beam: nobody and no car there");
            else {
                const bool far_ = theirs(e);  // another player's: their game lifts it
                if (lift(e, 5.f, g_beamTime, std::clamp(g_beamEnd, 0, 2), false, true) || far_) {
                    if (far_) g_beamNext = now + 1.0;
                    nocat::powershare::event(nocat::powershare::kLift, game::coords(e), 250, 50, int(g_beamTime * 1000.f), int(far_) | 2, 0);
                }
            }
        }
    }
    if (g_flame) jetTick(now, me);
}

// ---- pets ----
const struct { const char *name, *model; } kPets[] = {
    {"German Shepherd", "crm_dog_shepherdgerman_m_00"}, {"Labrador", "crm_dog_retrieverlabrador_m_00"}, {"Rottweiler", "crm_dog_rottweiler_m_00"},
    {"French Bulldog", "crm_dog_bulldogfrench_m_00"}, {"Chihuahua", "crm_dog_chihuahua_m_00"}, {"Border Collie", "crm_dog_collieborder_m_00"},
    {"Cat", "crm_cat_domestic_m_00"}, {"Shorthair Cat", "crm_cat_shorthairamerican_m_00"}, {"Raccoon", "crm_raccoon_northern_m_00"},
    {"Red Fox", "crm_fox_redamerican_m_00"}, {"Pig", "crm_pig_yorkshireamerican_m_00"}, {"Goat", "crm_goat_alpine_m_00"},
    {"Monkey", "crm_monkey_capuchinwhiteheaded_m_00"}, {"Panther", "crm_panther_florida_m_00"}, {"Black Bear", "crm_bear_blackamerican_m_00"},
    {"Horse", "crm_horse_m_00"}, {"Chicken", "crb_chicken_leghorn_m_00"}, {"Green Iguana", "crr_iguana_green_m_00"},
};
constexpr int kPetCount = int(sizeof kPets / sizeof *kPets);
struct Pet { Ped p; bool chaos = false, stuck = false; Vehicle in; double tasked = 0, boarded = 0, died = 0, bit = 0; int pace = 0; };
std::vector<Pet> g_pets;
int g_petKind = 0, g_petAsk = 0, g_petsComing = 0, g_packAsk = 0;
bool g_petRide = true, g_petBite = true;
double g_petNext = 0;
Vector3 besideYou(size_t i) {
    const Entity e = game::mover();
    const float side = (i & 1 ? -1.f : 1.f) * (game::isPed(e) ? 1.2f : 2.6f);
    Vector3 p = game::offset(e, side, -1.2f - 0.9f * float(i / 2), 0.f);
    engine::Vec3 g;
    if (engine::world::probe(engine::Vec3{p.x, p.y, p.z + 1.f}, engine::Vec3{p.x, p.y, p.z - 6.f}, toHandle(e), &g, nullptr) == engine::world::Probe::Hit) p.z = g.z + 0.6f;
    return p;
}
void petSpawn(int kind, int n, bool chaos) {  // chaos ones leave with their effect
    const int ask = chaos ? g_packAsk : g_petAsk;
    const auto gone = [chaos, ask] { return ask != (chaos ? g_packAsk : g_petAsk); };
    g_petsComing += n;
    if (jobs::post("Getting your pet", [=] {
            const uint64_t key = util::modelKey(kPets[kind].model);
            int made = 0;
            const bool loaded = game::modelIsPed(key) && game::loadModel(key, 6000);
            for (int i = 0; loaded && i < n && !gone() && alive(game::me()); ++i) {
                Ped p;
                if (!game::createPed(key, besideYou(g_pets.size()), game::heading(game::me()), &p) || !game::exists(p)) continue;
                if (gone()) { game::deleteEntity(p); break; }
                const engine::Handle h = toHandle(p);
                engine::entity::keep(h);
                engine::ped::ignoreEvents(h);
                if (game::nativeOk(kTame)) vh::invoke<void>(kTame, p, 0);  // GUESS: 0 is tame
                const uint32_t side = engine::ped::side(toHandle(game::me()));
                engine::ped::setSide(h, side);
                engine::ped::setHomeSide(h, side);
                engine::entity::shieldFrom(h, side);
                Pet t;
                t.p = p;
                t.chaos = chaos;
                g_pets.push_back(t);
                ++made;
            }
            if (loaded) game::releaseModel(key);
            g_petsComing = std::max(0, g_petsComing - n);
            if (!made && !gone() && !chaos) util::notify("The game wouldn't make that animal here");
        })) return;
    g_petsComing = std::max(0, g_petsComing - n);
}
void petGetOut(Pet& t, size_t i) {
    if (t.stuck) {
        ENTITY::DETACH_ENTITY(t.p, TRUE, TRUE);
        ENTITY::SET_ENTITY_COLLISION(t.p, TRUE, TRUE, FALSE);
    } else if (riding(t.p)) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(t.p, FALSE, FALSE);
    }
    game::teleport(t.p, besideYou(i));
    t.in = Vehicle{};
    t.stuck = false;
    t.tasked = 0;
}
void petOnTop(Pet& t, const Vehicle& car, size_t i) {  // no seat for it, or it won't sit: on the roof
    if (!game::nativeOk(kAttach)) return;
    Vector3 lo{}, hi{};
    vehicles::bodyBounds(car, lo, hi);
    ENTITY::SET_ENTITY_COLLISION(t.p, FALSE, FALSE, FALSE);
    ENTITY::ATTACH_ENTITY_TO_ENTITY(t.p, car, 0, vec(i & 1 ? -0.35f : 0.35f, -0.3f - 0.8f * float(i / 2), hi.z + 0.45f), vec(0, 0, 0), FALSE, FALSE, FALSE, FALSE, 2);
    t.stuck = true;
}
void petRemove(Pet& t) {
    if (!game::exists(t.p)) return;
    if (t.stuck) ENTITY::DETACH_ENTITY(t.p, TRUE, TRUE);
    game::deleteEntity(t.p);
}
void petsGone(bool chaosOnly) {
    ++g_packAsk;
    if (!chaosOnly) ++g_petAsk;
    for (size_t i = 0; i < g_pets.size();) {
        if (chaosOnly && !g_pets[i].chaos) { ++i; continue; }
        petRemove(g_pets[i]);
        g_pets.erase(g_pets.begin() + long(i));
    }
}
bool inUfo();
void petTick(double now, const Ped& me) {
    if (now < g_petNext) return;
    g_petNext = now + 0.4;
    const bool rides = riding(me);
    const Vehicle car = rides && !inUfo() ? game::vehicle() : Vehicle{};
    const Vector3 c = game::coords(me);
    const Ped enemy = g_petBite && !rides ? foe(40.f) : Ped{};
    for (size_t i = 0; i < g_pets.size();) {
        Pet& t = g_pets[i];
        const bool there = game::exists(t.p);
        if (there && t.died == 0 && engine::ped::isKilled(toHandle(t.p))) t.died = now;
        if (!there || (t.died > 0 && now - t.died > 20.0)) {
            petRemove(t);
            g_pets.erase(g_pets.begin() + long(i));
            continue;
        }
        const size_t n = i++;
        if (t.died > 0) continue;
        if (t.in.valid() && !(g_petRide && t.in == car)) petGetOut(t, n);
        if (g_petRide && car.valid() && game::exists(car)) {
            if (!t.in.valid()) {
                int seatNo = -2;
                const int most = std::clamp(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(car), 0, 8);
                for (int s = 0; s < most && seatNo < 0; ++s) if (yes(VEHICLE::IS_VEHICLE_SEAT_FREE(car, s))) seatNo = s;
                t.in = car;
                t.boarded = now;
                if (seatNo >= 0) PED::SET_PED_INTO_VEHICLE(t.p, car, seatNo);
                else petOnTop(t, car, n);
            } else if (!t.stuck && now - t.boarded > 1.0 && !riding(t.p)) {
                petOnTop(t, car, n);
            }
            continue;
        }
        const float d = game::dist(game::coords(t.p), c);
        if (d > 70.f && !rides) { game::teleport(t.p, besideYou(n)); t.tasked = 0; continue; }
        if (game::exists(enemy) && game::nativeOk(kBite)) {
            if (now - t.bit > 2.5) { t.bit = now; t.tasked = 0; TASK::TASK_COMBAT_ANIMAL_CHARGE_PED(t.p, enemy, 0, TRUE); }  // as animals.cpp bites
            continue;
        }
        const int pace = d > 12.f ? 3 : d > 5.f ? 2 : 1;
        if (now - t.tasked < (pace == t.pace ? 6.0 : 0.8)) continue;
        t.tasked = now;
        t.pace = pace;
        engine::ped::follow(toHandle(t.p), toHandle(me), engine::Vec3{n & 1 ? -1.3f : 1.3f, -1.f - 0.8f * float(n / 2), 0.f}, float(pace));
    }
}
void petCall() {
    if (g_pets.empty()) return util::notify("You have no pets yet");
    for (size_t i = 0; i < g_pets.size(); ++i)
        if (alive(g_pets[i].p) && !g_pets[i].in.valid()) { game::teleport(g_pets[i].p, besideYou(i)); g_pets[i].tasked = 0; }
}

// ---- on foot ----
bool onFeet(const Ped& me) {
    return yes(PED::IS_PED_ON_FOOT(me)) && !riding(me) && !otherMode() && !player::state().freeze && !yes(PED::IS_PED_SWIMMING(me)) && !yes(PED::IS_PED_CLIMBING(me)) &&
           !yes(PED::IS_PED_RAGDOLL(me)) && !yes(PED::IS_PED_VAULTING(me)) && PED::GET_PED_PARACHUTE_STATE(me) <= 0;
}
float airUnder(const Ped& me, const Vector3& at) {  // metres under your feet; 99: nothing near
    Hit h;
    return cast(vec(at.x, at.y, at.z + 0.2f), vec(at.x, at.y, at.z - 14.f), me, &h) ? std::max(0.f, at.z - h.at.z - 1.0f) : 99.f;
}
bool jumpDown() {  // the jump button, also while it's kept from the game
    if (ui::isOpen() || ui::textInputActive() || ui::capturingKey()) return false;
    util::Pad pad{};
    return ui::keyDown(VK_SPACE) || (util::padState(&pad) && (pad.buttons & 0x4000)) || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_JUMP")) > 0.5f;
}
Vector3 stick() {  // where you push, in the world, 0 to 1
    if (ui::textInputActive()) return vec(0, 0, 0);
    float x = float(ui::keyDown('D')) - float(ui::keyDown('A')), y = float(ui::keyDown('W')) - float(ui::keyDown('S'));
    util::Pad pad{};
    if (util::padState(&pad)) {
        const float px = float(pad.lx) / 32767.f, py = float(pad.ly) / 32767.f;
        if (flat(px, py) > 0.2f) { x = px; y = py; }
    }
    const float l = flat(x, y);
    if (l > 1.f) { x /= l; y /= l; }
    const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    const float k = std::max(0.01f, flat(d.x, d.y));
    return vec(d.x / k * y + d.y / k * x, d.y / k * y - d.x / k * x, 0.f);
}
std::string bodyNow(const Ped& me) {  // for the tests' plots
    return util::fmt("%.2f m up, %+.2f m/s up, in the air %d, jumping %d, falling %d", double(airUnder(me, game::coords(me))), double(velocity(me).z),
                     yes(ENTITY::IS_ENTITY_IN_AIR(me)), yes(PED::IS_PED_JUMPING(me)), yes(PED::IS_PED_FALLING(me)));
}

bool g_hulk = false;
// ---- the flying saucer: the game's own ship (ufo_ship_mission_proxy, the one in its alien cutscene) hung on a helicopter whose engine stays off: flightmath.h flies it ----
// Hung on, so it can't trail behind. The helicopter is see-through rather than hidden: hiding it hides what hangs on it. The light show
// changes the colour of its own lamps. By day the ship is its twin with the lamps turned up, or it would be flat black: the game only shows it by night.
struct UfoPart { Object o; int kind = 0; bool on = true, strong = false; };  // 0: the ship, 1: its twin for daytime, 3: the dome, 10 and up: the balls round the rim
struct Ufo { bool on = false, making = false; Vehicle v; std::vector<UfoPart> parts; Ped you; double out = 0, beam = 0, flash = 0, burst = 0, beat = 0; int lit = 2, step = 0, lamps = -1, colour = -1;
    flightmath::Saucer fly; flightmath::Anchor place; flightmath::V3 sent, sentBefore, at; double last = 0, from = 0, still = 0, landBy = 0; float space = 0; bool known = false; } g_ufo;
bool g_ufoShow = true, g_ufoExtra = true;
const float g_ufoLamps[4] = {40.f, 400.f, 1500.f, 4000.f};  // GUESS: how strong its lamps go
int g_ufoAsk = 0;
bool g_ufoBeam = false;  // for the other players, as g_ufoLow
bool g_ufoOurs = false;  // the metal saucer is in the picture: the game's ship and all on it are hidden
float g_ufoLow = 0;
Ped g_shown;  // whoever just got out: the game hides them with the helicopter for a moment longer
double g_shownUntil = 0;
std::vector<Entity> g_trash;  // what has to go, asked again until it has
double g_trashNext = 0;
bool inUfo() { return g_ufo.on; }
void trash(const Entity& e) {
    if (!game::exists(e)) return;
    Entity x = e;
    ENTITY::SET_ENTITY_VISIBLE(x, FALSE);
    ENTITY::SET_ENTITY_COLLISION(x, FALSE, FALSE, FALSE);
    game::deleteEntity(x);
    g_trash.push_back(e);
}
void trashTick(double now) {
    if (now < g_trashNext) return;
    g_trashNext = now + 0.25;
    for (size_t i = 0; i < g_trash.size();) {
        if (!game::exists(g_trash[i])) { g_trash.erase(g_trash.begin() + long(i)); continue; }
        if (!(g_trash[i] == game::vehicle())) { Entity e = g_trash[i]; game::deleteEntity(e); }
        ++i;
    }
}
constexpr uint64_t kLampsOn = 0xE2F865451423ED79ull, kLampsStrong = 0x53A80D1BF83F0785ull;
void ufoPlace(Ufo& u, double now) {  // every frame: the helicopter see-through, whatever the game does with it
    ENTITY::SET_ENTITY_ALPHA(u.v, 0, FALSE);
    if (game::exists(u.you)) ENTITY::SET_ENTITY_VISIBLE(u.you, FALSE);
    if (now < u.flash) return;
    // bursts of flashing with calmer seconds between them
    if (now > u.burst + 5.0) u.burst = now;
    const bool wild = g_ufoShow && now < u.burst + 2.2;
    u.flash = now + (wild ? 0.07 : 0.12);
    if (wild || now > u.beat) { u.beat = now + 0.45; u.lit = !g_ufoShow ? 2 : wild ? rand() % 4 : 1 + rand() % 2; }
    ++u.step;
    const int hour = CLOCK::GET_CLOCK_HOURS();
    const bool day = hour >= 6 && hour < 20;
    const bool twin = std::any_of(u.parts.begin(), u.parts.end(), [](const UfoPart& p) { return p.kind == 1 && game::exists(p.o); });
    const int ship = day && twin ? 1 : 0;
    const bool ours = g_ufoOurs = g_ufoExtra && nocat::ported_flight::saucerSeen();
    for (int pass = 0; pass < 2; ++pass)  // the new one shown first, so there's always one
        for (UfoPart& p : u.parts) {
            const bool want = p.kind == ship && !ours;
            if (p.kind < 3 && (p.kind == ship) == (pass == 0) && p.on != want && game::exists(p.o)) { p.on = want; ENTITY::SET_ENTITY_VISIBLE(p.o, want); }
        }
    static const int kColours[][3] = {{200, 225, 255}, {0, 0, 0}, {40, 110, 255}, {255, 30, 20}, {60, 255, 120}, {255, 255, 255}};
    const int colour = wild ? rand() % 6 : 0;
    if (g_ufoShow && colour != u.colour) {  // off from the start: never touched, as in the mission
        u.colour = colour;
        const int* c = kColours[colour];
        for (const UfoPart& p : u.parts) if (p.kind < 2 && game::exists(p.o)) GRAPHICS::_SET_LIGHTS_COLOR_FOR_ENTITY(p.o, c[0], c[1], c[2]);
    }
    for (UfoPart& p : u.parts) {
        bool on = true;
        if (p.kind < 3) {
            if (p.kind == 1 && day && u.lamps != u.lit && game::nativeOk(kLampsStrong) && game::exists(p.o)) { vh::invoke<void>(kLampsStrong, p.o, g_ufoLamps[u.lit]); u.lamps = u.lit; }
            continue;
        }
        if (p.strong != day && (day || p.strong) && game::nativeOk(kLampsStrong) && game::exists(p.o)) { p.strong = day; vh::invoke<void>(kLampsStrong, p.o, day ? 4000.f : 60.f); }  // or they're dark by day
        if (p.kind == 3) on = g_ufoExtra;
        else if (p.kind >= 10) on = g_ufoExtra && (!g_ufoShow || (wild ? rand() % 2 == 0 : (p.kind - 10 + u.step) % 4 != 0));  // a gap that runs round the rim
        on = on && !ours;
        if (on == p.on || !game::exists(p.o)) continue;
        p.on = on;
        ENTITY::SET_ENTITY_VISIBLE(p.o, on);
    }
}
void ufoParts(Ufo& u) {
    for (const UfoPart& p : u.parts) if (game::exists(p.o)) { ENTITY::DETACH_ENTITY(p.o, FALSE, FALSE); trash(p.o); }
    u.parts.clear();
    trash(u.v);
}
void showAgain(const Ped& you) {
    ENTITY::SET_ENTITY_VISIBLE(you, you == game::me() && player::state().invisible ? FALSE : TRUE);
    ENTITY::RESET_ENTITY_ALPHA(you);
}
void ufoOff() {
    ++g_ufoAsk;
    if (!g_ufo.on) return;
    g_ufo.on = false;
    const Ped you = g_ufo.you;
    if (game::exists(you)) {
        const bool inIt = game::exists(g_ufo.v) && PED::GET_VEHICLE_PED_IS_USING(you, FALSE) == g_ufo.v;
        const Vector3 c = game::coords(game::exists(g_ufo.v) ? g_ufo.v : you);
        if (inIt) TASK::CLEAR_PED_TASKS_IMMEDIATELY(you, FALSE, FALSE);
        float z = 0;
        Hit h;
        bool ground = cast(vec(c.x, c.y, c.z - 3.f), vec(c.x, c.y, c.z - 900.f), g_ufo.v, &h) && !(h.e == you);
        if (ground) z = h.at.z; else ground = game::groundZ(c, &z);
        alignas(16) float sea[4] = {};
        if (yes(WATER::GET_WATER_HEIGHT(c, reinterpret_cast<Any>(sea))) && std::isfinite(sea[0]) && sea[0] < c.z && (!ground || sea[0] > z)) { z = sea[0]; ground = true; }  // on the water, not on its bed
        util::log("ufo: left %.0f m up: ground %s", double(ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(you, TRUE)), ground ? util::fmt("%.0f m below", double(c.z - z)).c_str() : "not found");
        if ((inIt || yes(ENTITY::IS_ENTITY_IN_AIR(you))) && ground) {  // set down on the ground
            game::teleport(you, vec(c.x, c.y, z + 1.f));
            ENTITY::SET_ENTITY_VELOCITY(you, vec(0, 0, 0));
        }
        showAgain(you);
        g_shown = you;
        g_shownUntil = util::now() + (alive(you) ? 3.0 : 20.0);
    }
    unshield(kUfoShield);
    ufoParts(g_ufo);
    g_ufo = Ufo{};
    g_ufoOurs = false;
}
bool roomAbove(const Ped& me) {  // 14 m wide, 12 m up
    const Vector3 c = game::coords(me);
    Hit h;
    if (cast(vec(c.x, c.y, c.z + 0.8f), vec(c.x, c.y, c.z + 30.f), me, &h)) return false;
    for (int k = 0; k < 8; ++k) {
        const float a = kTurn * float(k) / 8.f, x = c.x + std::cos(a) * 9.f, y = c.y + std::sin(a) * 9.f;
        if (cast(vec(c.x, c.y, c.z + 13.f), vec(x, y, c.z + 13.f), me, &h) || cast(vec(x, y, c.z + 22.f), vec(x, y, c.z + 11.f), me, &h)) return false;
    }
    return true;
}
void ufoStart() {
    if (g_ufo.on) {  // it comes down softly and lets you out; pressed again: at once
        if (g_ufo.fly.landing) return ufoOff();
        g_ufo.fly.landing = true;
        g_ufo.landBy = util::now() + 12.0;
        return;
    }
    const Ped me = game::me();
    if (g_ufo.making || !alive(me) || !need(kAttach, "Fly a UFO")) return;
    if (riding(me) || otherMode()) return util::notify("Be on foot first");
    if (!roomAbove(me)) { util::log("ufo: no room above you"); return util::notify("No room above you: go somewhere open"); }
    const int ask = ++g_ufoAsk;
    if (g_ufoExtra) nocat::ported_flight::saucerSoon();
    g_ufo.making = jobs::post("Calling the saucer", [ask, me] {
        Ufo u;
        const Vector3 c = game::coords(me), at = vec(c.x, c.y, c.z + 14.f);
        for (const char* n : {"buzzard", "maverick", "swift", "volatus"}) {
            const uint64_t key = util::modelKey(n);
            if (!game::modelIsVehicle(key) || !game::loadModel(key, 5000)) { util::log("ufo: %s: not loaded", n); continue; }
            const bool ok = game::createVehicle(key, at, game::heading(me), &u.v) && game::exists(u.v);
            game::releaseModel(key);
            if (ok) break;
            util::log("ufo: %s: loaded, not made", n);
        }
        if (game::exists(u.v)) {
            ENTITY::FREEZE_ENTITY_POSITION(u.v, TRUE);  // until you sit in it
            ENTITY::SET_ENTITY_ALPHA(u.v, 0, FALSE);
            const auto add = [&](const char* n, int kind, const Vector3& to = vec(0.f, 0.f, -1.f)) {
                const uint64_t key = util::modelKey(n);
                Object o;
                const bool made = game::modelValid(key) && game::loadModel(key, 5000) && game::exists(u.v) && game::createObject(key, vec(at.x, at.y, at.z + 4.f), &o) && game::exists(o);
                if (made) { 
                    ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
                    ENTITY::ATTACH_ENTITY_TO_ENTITY(o, u.v, 0, to, vec(0.f, 0.f, 0.f), FALSE, FALSE, FALSE, FALSE, 2);
                    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(o, TRUE, TRUE);  // or the game may tidy them away
                    ENTITY::SET_ENTITY_LOD_DIST(o, 1500);
                    if (game::nativeOk(kLampsOn)) vh::invoke<void>(kLampsOn, o, TRUE);
                    u.parts.push_back({o, kind, kind != 1 && kind != 2});
                    if (kind == 1 || kind == 2) ENTITY::SET_ENTITY_VISIBLE(o, FALSE);
                }
                else util::log("ufo: %s: not made", n);
                return made;
            };
            if (add("ufo_ship_mission_proxy", 0)) {
                add("prop_am_light_ufo_01a", 1);
                add("le_b_sphere_ufo_mid_light", 3, vec(0.f, 0.f, 1.9f));
                for (int i = 0; i < 12; ++i) {
                    const float a = kTurn * float(i) / 12.f;
                    add(i & 1 ? "prop_am_ld_ufo_crystal_ball_01a" : "prop_am_ld_ufo_planet_03", 10 + i, vec(std::cos(a) * 10.2f, std::sin(a) * 10.2f, 1.1f));
                }
            }
            for (const char* n : {"ufo_ship_mission_proxy", "prop_am_light_ufo_01a", "le_b_sphere_ufo_mid_light", "prop_am_ld_ufo_crystal_ball_01a", "prop_am_ld_ufo_planet_03"}) game::releaseModel(util::modelKey(n));
        }
        g_ufo.making = false;
        if (ask != g_ufoAsk || u.parts.empty() || !game::exists(u.v) || !alive(me) || !(game::me() == me) || riding(me)) {
            util::log("ufo: no saucer: asked anew %d, parts %d, helicopter %d, alive %d, same person %d, in a vehicle %d", ask != g_ufoAsk, int(u.parts.size()), game::exists(u.v), alive(me), game::me() == me, riding(me));
            ufoParts(u);
            if (ask == g_ufoAsk) util::notify("The game wouldn't make the saucer");
            return;
        }
        engine::entity::keep(toHandle(u.v));
        ENTITY::SET_ENTITY_INVINCIBLE(u.v, TRUE);
        shield(me, kUfoShield);
        PED::SET_PED_INTO_VEHICLE(me, u.v, -1);
        ENTITY::FREEZE_ENTITY_POSITION(u.v, FALSE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(u.v, FALSE, TRUE, TRUE);  // no rotor to be heard, no wind from it
        ENTITY::SET_ENTITY_HAS_GRAVITY(u.v, FALSE);
        PHYSICS::ACTIVATE_PHYSICS(u.v);
        u.on = true;
        u.last = u.from = util::now();
        const Vector3 nose = game::offset(u.v, 0.f, 1.f, 0.f), mid = game::coords(u.v);
        u.fly.start({}, headingTo(mid, nose));
        u.at = {mid.x, mid.y, mid.z};
        u.you = me;
        u.out = util::now();
        g_ufo = u;
        static const bool s_unload = util::onPluginUnload(&ufoOff);
        ufoPlace(g_ufo, u.out);
        util::Pad pad;
        const std::string key = kKeyNames[std::clamp(g_key, 0, 3)];
        static const char* const kStick[] = {"L3 (click the left stick)", "L3 (press the left stick)", "the left stick, pressed in"};
        const std::string hold = util::padState(&pad) && ui::padHints() ? std::string(kStick[std::clamp(util::padFamily(), 0, 2)]) + ", or " + key + " on the keyboard," : key;
        util::notify("It hovers by itself. Hold %s to beam up what's below. Get out to send it away", hold.c_str());
    });
}
// The ground or the sea below, seen from OVER above P. People and vehicles don't count: the beam lifts those.
bool ufoFloor(const flightmath::V3& p, float over, const Entity& ship, float* z) {
    bool got = false;
    Hit h;
    if (cast(vec(p.x, p.y, p.z + over), vec(p.x, p.y, p.z - 900.f), ship, &h, 1 | 16) && h.normal.z > 0.5f) { *z = h.at.z; got = true; }
    alignas(16) float sea[4] = {};
    if (yes(WATER::GET_WATER_HEIGHT(vec(p.x, p.y, p.z + over), reinterpret_cast<Any>(sea))) && std::isfinite(sea[0]) && std::fabs(sea[0]) < 2000.f && (!got || sea[0] > *z)) { *z = sea[0]; got = true; }
    return got;
}
flightmath::Input ufoInput() {
    flightmath::Input in;
    const float unit = game::rotIsDegrees() ? kTurn / 360.f : 1.f;
    in.cameraYaw = CAM::GET_GAMEPLAY_CAM_ROT(2).z * unit;
    if (!ui::textInputActive() && !ui::capturingKey()) {
        const auto key = [](int k) { return ui::keyDown(k) && kKeys[std::clamp(g_key, 0, 3)] != k ? 1.f : 0.f; };
        in.x = key('D') - key('A');
        in.y = key('W') - key('S');
        in.gas = key(VK_SHIFT);
        in.up = key(VK_SPACE) - key(VK_CONTROL);
    }
    util::Pad pad;
    if (util::padState(&pad)) {
        const float x = float(pad.lx) / 32767.f, y = float(pad.ly) / 32767.f, out = flat(x, y);
        if (out > 0.14f) {
            const float k = std::min(1.f, (out - 0.14f) / 0.82f), fine = k * (0.5f + 0.5f * k) / out;  // finer near the middle
            in.x = x * fine;
            in.y = y * fine;
        }
        in.gas = std::max(in.gas, float(pad.rightTrigger) / 255.f);
        in.brake = float(pad.leftTrigger) / 255.f;
        if (!ui::isOpen()) in.up += ((pad.buttons & 0x0200) ? 1.f : 0.f) - ((pad.buttons & 0x0100) ? 1.f : 0.f);  // RB, LB
    }
    in.up = std::clamp(in.up, -1.f, 1.f);
    return in;
}
void ufoFly(Ufo& u, double now) {
    namespace fm = flightmath;
    const float wall = float(std::clamp(now - u.last, 0.0, 0.1)), dt = nocat::frameTime(wall);
    u.last = now;
    if (wall <= 0.f) return;
    if (now >= u.still) {
        u.still = now + 0.5;
        ENTITY::SET_ENTITY_HAS_GRAVITY(u.v, FALSE);
        if (yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, u.v))) VEHICLE::SET_VEHICLE_ENGINE_ON(u.v, FALSE, TRUE, TRUE);  // GET_IS_VEHICLE_ENGINE_RUNNING
    }
    const Vector3 c = game::coords(u.v), s = velocity(u.v);
    const fm::V3 at{c.x, c.y, c.z}, real{s.x, s.y, s.z};
    if (!fm::finite(at) || !fm::finite(real)) return;
    if (fm::length(at - u.at) > 15.f + fm::length(u.sent) * wall * 3.f) { u.fly.bumped({}); u.place.on = false; u.sent = u.sentBefore = {}; }  // put somewhere else
    else if (now - u.from > 0.3) {
        const float off = std::min(fm::length(real - u.sent), fm::length(real - u.sentBefore));
        if (off > std::max(3.f, fm::length(u.sent) * 0.12f)) { u.fly.bumped(real); u.place.on = false; }  // it slides off what it touched
    }
    u.at = at;
    const fm::Input in = ufoInput();
    fm::Ground g;
    float z = 0;
    g.soon = 1.f;
    if (ufoFloor(at, -1.f, u.v, &z) || ufoFloor(at, 10.f, u.v, &z)) { g.known = true; g.space = at.z - z; }
    for (float t : {0.5f, 1.f}) {
        const fm::V3 soon = at + u.fly.v * t;
        if (!ufoFloor({soon.x, soon.y, at.z}, 10.f, u.v, &z)) continue;
        g.ahead = g.aheadKnown ? std::min(g.ahead, at.z - z) : at.z - z;
        g.aheadKnown = true;
    }
    u.space = g.space;
    u.known = g.known;
    u.fly.step(dt, in, g);
    const bool hands = std::fabs(in.x) + std::fabs(in.y) + std::fabs(in.up) + in.gas > 0.05f;
    const fm::V3 v = u.fly.velocity() + u.place.hold(at, !hands && !u.fly.landing && u.fly.calm() > 0.985f && (!g.known || g.space > fm::Saucer::kFloor + 0.2f), 3.f);
    float pitch = 0, roll = 0;
    u.fly.angles(&pitch, &roll);
    const float unit = game::rotIsDegrees() ? kTurn / 360.f : 1.f;
    ENTITY::SET_ENTITY_ROTATION(u.v, vec(pitch / unit, roll / unit, u.fly.yaw() / unit), 2, TRUE);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(u.v, vec(0.f, 0.f, 0.f));
    ENTITY::SET_ENTITY_VELOCITY(u.v, vec(v.x, v.y, v.z));
    u.sentBefore = u.sent;
    u.sent = v;
}
// Our own saucer, drawn into the picture (ported/ported_flight_saucer.inl): the light show's colours are its lamps' too.
void ufoSkin(const Ufo& u, double now) {
    if (!g_ufoExtra) return;
    static const float kColours[6][3] = {{0.78f, 0.88f, 1.f}, {0.f, 0.f, 0.f}, {0.12f, 0.40f, 1.f}, {1.f, 0.10f, 0.06f}, {0.18f, 1.f, 0.42f}, {1.f, 1.f, 1.f}}, kLit[4] = {0.25f, 0.8f, 1.f, 1.3f};
    nocat::ported_flight::SaucerLook l;
    const int c = g_ufoShow ? std::clamp(u.colour, 0, 5) : 0;
    for (int i = 0; i < 3; ++i) l.colour[i] = kColours[c][i];
    l.wild = g_ufoShow && now < u.burst + 2.2;
    l.lamps = l.wild ? kLit[std::clamp(u.lit, 0, 3)] : 1.f;
    l.step = g_ufoShow ? float(int(std::fmod(now * 6.0, 4096.0))) : 0.f;
    l.beam = g_ufoBeam;
    nocat::ported_flight::saucer(u.v, l);
    if (!g_ufoOurs || g_ufoBeam || (u.colour > 0 && g_ufoShow) || !game::nativeOk(kLight)) return;
    const int hour = CLOCK::GET_CLOCK_HOURS();
    if (hour < 6 || hour >= 20) GRAPHICS::DRAW_LIGHT_WITH_RANGE(game::offset(u.v, 0.f, 0.f, -4.f), 200, 225, 255, 30.f, 40.f);  // the game's ship lit the ground, and it's hidden now
}
void ufoTick(double now, const Ped& me) {
    if (!(me == g_ufo.you) || !game::exists(g_ufo.v) || otherMode()) return ufoOff();
    if (PED::GET_VEHICLE_PED_IS_USING(me, FALSE) == g_ufo.v) g_ufo.out = now;
    if (now - g_ufo.out > 0.6) return ufoOff();
    if (g_ufo.fly.landing && (now > g_ufo.landBy || (g_ufo.known && g_ufo.space < 3.6f))) return ufoOff();
    if (g_ufo.out == now) ufoFly(g_ufo, now);
    ufoPlace(g_ufo, now);
    g_ufoBeam = false;
    const Vector3 c = game::coords(g_ufo.v);
    if (g_ufo.colour > 0 && g_ufo.colour != 1 && game::nativeOk(kLight)) GRAPHICS::DRAW_LIGHT_WITH_RANGE(game::offset(g_ufo.v, 0.f, 0.f, -4.f), g_ufo.colour == 3 ? 255 : 50, g_ufo.colour == 4 ? 255 : 110, g_ufo.colour == 3 ? 30 : 255, 30.f, 60.f);  // the ground below flashes with it
    const bool beams = keyHeld();
    g_ufoBeam = beams;
    ufoSkin(g_ufo, now);
    if (!beams) return;
    Hit h;
    const float low = cast(vec(c.x, c.y, c.z - 4.f), vec(c.x, c.y, c.z - 200.f), g_ufo.v, &h) ? std::max(h.at.z, c.z - 200.f) : c.z - 60.f, high = c.z - low;
    g_ufoBeam = true;
    g_ufoLow = low;
    if (game::nativeOk(kLight))  // the beam: white light all the way down, as the mission's
        for (float d = 4.f; d < high; d += std::max(5.f, high / 12.f)) GRAPHICS::DRAW_LIGHT_WITH_RANGE(vec(c.x, c.y, c.z - d), 200, 225, 255, 12.f, 220.f);
    if (now < g_ufo.beam) return;
    g_ufo.beam = now + 0.5;
    nocat::powershare::event(nocat::powershare::kLift, vec(c.x, c.y, low), 1000, 60, std::clamp(int((high - 4.f) / 6.f * 1000.f), 1000, 20000), 1, int(high * 100.f));
    for (int kind = 0; kind < 2; ++kind)  // whoever and whatever is below
        for (const Entity& e : around(kind, vec(c.x, c.y, low + 2.f), 30.f, 12)) {
            const Vector3 p = game::coords(e);
            if (p.z < c.z - 4.f && flatDist(p, c) < 10.f) lift(e, 6.f, std::clamp(double(c.z - p.z - 4.f) / 6.0, 1.0, 20.0), std::clamp(g_beamEnd, 0, 2), false, false);
        }
}

// ---- Hulk: hold jump, let go, and you leap; the ground shakes where you land; pick up and throw ----
bool g_hulkKey = false;
Entity g_held;
bool g_heldPed = false;
double g_heldKick = 0, g_airFrom = 0, g_chargeFrom = 0, g_leapAt = 0;
float g_airTop = 0, g_charge = 0, g_leapTop = 0;
double g_leapFrom = 0;
constexpr uint64_t kKeepControl = 0xF863094301664992ull;  // DISABLE_CONTROL_ACTION
void letGoHeld() {
    if (game::exists(g_held)) ENTITY::SET_ENTITY_HAS_GRAVITY(g_held, TRUE);
    g_held = Entity{};
}
void hulkOff() {
    letGoHeld();
    g_leapFrom = 0;
    g_chargeFrom = g_leapAt = g_airFrom = 0;
    g_charge = 0;
}
void hulkChanged() {
    if (g_hulk && player::state().superJump) { g_hulk = false; return util::notify("Turn off Super Jump first"); }
    if (!g_hulk) hulkOff();
}
void fling(const Entity& e, const Vector3& v) {
    const bool ped = yes(ENTITY::IS_ENTITY_A_PED(e));
    if (ped && !yes(PED::IS_PED_RAGDOLL(e))) return push(e, v.x * 0.6f, v.y * 0.6f, std::max(5.f, v.z * 0.6f));
    if (!ped) wake(e);
    ENTITY::SET_ENTITY_VELOCITY(e, v);
}
void stomp(const Vector3& c, float high) {
    const float reach = std::clamp(5.f + high * 0.6f, 6.f, 16.f);
    for (int kind = 0; kind < 2; ++kind)
        for (const Entity& e : around(kind, c, reach, 16)) {
            const Vector3 p = game::coords(e);
            const float l = std::max(0.3f, flatDist(p, c)), k = 14.f * (1.f - 0.5f * std::min(1.f, l / reach));
            fling(e, vec((p.x - c.x) / l * k, (p.y - c.y) / l * k, 6.f));
        }
}
void slam(const Ped& me, float high) {
    const Vector3 c = game::coords(me);
    if (high < 2.5f) return;
    stomp(c, high);
    const Vector3 feet = vec(c.x, c.y, c.z - 0.9f);
    once("veh_air_downwash_dirt", feet, 1.5f);
    FIRE::ADD_EXPLOSION(feet, 0, 0.f, FALSE, TRUE, std::min(1.5f, 0.4f + high * 0.06f));  // only the shaking: no size, unseen, silent
}
void leap(double now, const Ped& me) {
    const Vector3 s = stick();
    const float up = std::sqrt(2.f * 14.f * (12.f + 8.f * g_charge)), far_ = 9.f + 11.f * g_charge, l = flat(s.x, s.y);
    const float x = l > 0.15f ? s.x / l * far_ : 0.f, y = l > 0.15f ? s.y / l * far_ : 0.f;
    if (l > 0.15f) ENTITY::SET_ENTITY_HEADING(me, std::atan2(-x, y));
    // the Portal Gun's flight: the game's own fall, so the body moves as it should, thrown once at this speed
    player::launch(me, vec(x, y, up));
    util::log("hulk: leap with charge %.2f: %.1f up, %.1f along", double(g_charge), double(up), double(flat(x, y)));
    g_leapFrom = now; g_leapTop = game::coords(me).z;
    g_chargeFrom = g_leapAt = 0;
    g_charge = 0;
}
void hulkJump(double now, const Ped& me, bool foot) {
    const bool air = yes(ENTITY::IS_ENTITY_IN_AIR(me));
    if (g_leapFrom > 0) {  // on the way
        const float z = game::coords(me).z;
        g_leapTop = std::max(g_leapTop, z);
        if (now - g_leapFrom > 0.5 && (!air || airUnder(me, game::coords(me)) < 0.25f)) { g_leapFrom = 0; slam(me, g_leapTop - z); }
        else if (now - g_leapFrom > 20.0) g_leapFrom = 0;
        return;
    }
    if (!foot || player::state().superJump) { g_chargeFrom = g_leapAt = 0; return; }
    if (air) { g_chargeFrom = 0; return; }
    if (game::nativeOk(kKeepControl)) vh::invoke<void>(kKeepControl, 0, util::joaat("INPUT_JUMP"), TRUE);  // held: charging, not jumping yet
    if (jumpDown()) {
        if (g_chargeFrom == 0) g_chargeFrom = now;
        g_charge = float(std::clamp((now - g_chargeFrom - 0.1) / 0.9, 0.0, 1.0));
        if (!ui::hidden() && g_charge > 0.f) {
            const float w = ui::PX(160), x = 0.5f - w * 0.5f, y = 0.86f;
            ui::rect(x, y, w, ui::PY(6), 0x000000A0);
            ui::rect(x, y, w * g_charge, ui::PY(6), ui::accent());
        }
    } else if (g_chargeFrom > 0) {
        leap(now, me);
    }
}
void hulkTick(double now, const Ped& me) {
    const Vector3 c = game::coords(me);
    const bool foot = onFeet(me);
    hulkJump(now, me, foot);
    if (g_leapFrom == 0 && foot && yes(ENTITY::IS_ENTITY_IN_AIR(me))) {  // a fall without a leap shakes the ground too
        if (g_airFrom == 0) { g_airFrom = now; g_airTop = c.z; }
        g_airTop = std::max(g_airTop, c.z);
    } else if (g_airFrom > 0) {
        if (g_leapFrom == 0 && foot && now - g_airFrom > 0.5) slam(me, g_airTop - c.z);
        g_airFrom = 0;
    }
    const bool key = !riding(me) && !otherMode() && keyHeld(), pressed = key && !g_hulkKey;
    g_hulkKey = key;
    if (g_held.valid() && (!game::exists(g_held) || riding(me))) letGoHeld();
    if (pressed && g_held.valid()) {
        const Entity e = g_held;
        const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
        letGoHeld();
        return fling(e, vec(d.x * 38.f, d.y * 38.f, d.z * 38.f + 7.f));
    }
    if (pressed) {
        Hit h;
        Vector3 d;
        const Entity e = lookHit(7.f, &h, &d) && game::exists(h.e) ? h.e : Entity{};
        const bool ped = e.valid() && yes(ENTITY::IS_ENTITY_A_PED(e)), car = e.valid() && !ped && yes(ENTITY::IS_ENTITY_A_VEHICLE(e));
        if (ped ? friendly(e) || storys(e) || riding(e) : !car || !carFree(e)) return refuse("Hulk: look at a person or car right in front of you");
        if (car) wake(e);
        ENTITY::SET_ENTITY_HAS_GRAVITY(e, FALSE);
        g_held = e;
        g_heldPed = ped;
        g_heldKick = 0;
    }
    if (!g_held.valid()) return;
    const Vector3 want = game::offset(me, 0.f, g_heldPed ? 0.6f : 1.2f, g_heldPed ? 1.9f : 2.9f), p = game::coords(g_held);
    if (game::dist(p, want) > 14.f) return letGoHeld();
    if (g_heldPed && !yes(PED::IS_PED_RAGDOLL(g_held))) {
        if (now - g_heldKick > 0.5) { g_heldKick = now; push(g_held, (want.x - p.x) * 1.5f, (want.y - p.y) * 1.5f, 5.f); }
    } else {
        ENTITY::SET_ENTITY_VELOCITY(g_held, vec((want.x - p.x) * 7.f, (want.y - p.y) * 7.f, (want.z - p.z) * 7.f));
    }
}

// ---- the sea: pulls back, rolls in, drains, and ends on exactly the level it had ----
struct Sea { bool on = false, chaos = false, storm = false; double from = 0, next = 0; float was = 0, high = 0, sent = 0; } g_sea;
float g_seaHigh = 18.f;
bool g_seaStorm = true;
float seaNow() {  // where the game keeps it (extras_vision.cpp)
    float f = 0.f;
    return base() && fastmem::read(reinterpret_cast<const void*>(base() + 0xA91D744), &f, sizeof f) && std::isfinite(f) ? f : 0.f;
}
bool seaStart(float high, bool storm, bool chaos) {
    if (g_sea.on || !game::nativeOk(kWater)) return false;
    g_sea = Sea{};
    g_sea.on = true;
    g_sea.chaos = chaos;
    g_sea.from = util::now();
    g_sea.was = g_sea.sent = seaNow();
    g_sea.high = high;
    if (storm && !weather::owned()) g_sea.storm = weather::applyName("am_thunder");
    return true;
}
void seaBack() {
    if (!g_sea.on) return;
    g_sea.on = false;
    vh::invoke<void>(kWater, g_sea.was);
    if (g_sea.storm) weather::backToNormal();
}
void seaTick(double now) {
    const double t = now - g_sea.from, all = g_sea.chaos ? 22.0 : 85.0, back = g_sea.chaos ? 3.0 : 10.0, in = g_sea.chaos ? 6.0 : 15.0, out = g_sea.chaos ? 6.0 : 20.0;
    if (t >= all) return seaBack();
    const auto ease = [](double k) { const float x = float(std::clamp(k, 0.0, 1.0)); return x * x * (3.f - 2.f * x); };
    float level = -6.f * ease(t / back);
    if (t > back) level = -6.f + (g_sea.high + 6.f) * ease((t - back) / in);
    if (t > all - out) level = g_sea.high * (1.f - ease((t - (all - out)) / out));
    level += g_sea.was;
    // The wave takes you up with it: it rose over you and left you 13 m down, in the dark, until you swam up yourself (28-12).
    const Ped me = game::me();
    if (t > back && t < back + in + 12.0 && alive(me) && !game::vehicle().valid() && ENTITY::GET_ENTITY_SUBMERGED_LEVEL(me) > 0.95f) {
        const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, me, FALSE);  // GET_ENTITY_SPEED_VECTOR, in the world
        ENTITY::SET_ENTITY_VELOCITY(me, vec(v.x, v.y, 5.f));
    }
    if (std::fabs(level - g_sea.sent) < 0.01f && now < g_sea.next) return;  // sent again at times: Water Level sends its own once a second
    g_sea.next = now + 0.1;
    g_sea.sent = level;
    vh::invoke<void>(kWater, level);
}

// ---- a helicopter of your own ----
struct Swat { bool on = false, making = false; Vehicle v; Ped pilot, gun[2]; double task = 0, look = 0, shot = 0, order = 0, last = 0; Entity target; Vector3 go{}, at{}; float face = 0, ahead = 0, over = 0; double from = 0; } g_swat;
int g_swatAsk = 0;
void swatGone(Swat& s) {
    for (Ped* p : {&s.gun[0], &s.gun[1], &s.pilot}) if (game::exists(*p)) game::deleteEntity(*p);
    discard(s.v);
}
void swatOff() {
    ++g_swatAsk;
    Swat s = g_swat;
    g_swat = Swat{};
    swatGone(s);
}
void arm(const Ped& p) {
    using F = engine::combat::Flag;
    const engine::Handle h = toHandle(p);
    engine::ped::giveWeaponSet(h, 2);
    engine::ped::setAim(h, 60, 200);
    engine::combat::Style s;
    s.on = {F::AlwaysFight, F::DisableFleeFromCombat, F::DoDrivebys, F::UseVehicle, F::UseSweptSphereFriendlyBlockingDetection};
    s.off = {F::AlwaysFlee, F::LeaveVehicles, F::FleeWhilstInVehicle, F::FleeIfVehicleDamaged, F::CanArrest};
    engine::combat::apply(h, s);
}
void swatChanged() {
    if (!g_swat.on) return swatOff();
    if (!need(kHeli, "SWAT Helicopter") || !alive(game::me())) { g_swat.on = false; return; }
    const int ask = ++g_swatAsk;
    g_swat.making = jobs::post("Calling the helicopter", [ask] {
        Swat s;
        for (const char* n : {"polmav", "maverick"}) {
            const uint64_t key = util::modelKey(n);
            if (!game::modelIsVehicle(key) || !game::loadModel(key, 6000)) continue;
            const Vector3 you = game::coords(game::me()), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
            const float l = std::max(0.05f, flat(d.x, d.y));
            const Vector3 c = vec(you.x + d.x / l * 75.f, you.y + d.y / l * 75.f, you.z + 40.f);  // ahead of you, so you see it come
            const bool ok = game::createVehicle(key, c, headingTo(c, you), &s.v) && game::exists(s.v);
            game::releaseModel(key);
            if (ok) break;
        }
        if (game::exists(s.v)) {
            engine::entity::keep(toHandle(s.v));
            ENTITY::FREEZE_ENTITY_POSITION(s.v, TRUE);  // until someone flies it
            const std::vector<const char*> crew = {"s_m_x_aa_lightarmoredswat_00", "s_m_x_aa_armoredswat_00", "s_m_x_aa_privatesecurityhighend_00"};
            s.pilot = seat(s.v, -1, crew);
            for (int i = 0; i < 2 && game::exists(s.pilot) && game::exists(s.v) && ask == g_swatAsk; ++i)
                if (yes(VEHICLE::IS_VEHICLE_SEAT_FREE(s.v, 1 + i))) s.gun[i] = seat(s.v, 1 + i, crew);
            for (const Ped& p : s.gun) if (game::exists(p)) arm(p);
        }
        if (ask != g_swatAsk || !game::exists(s.pilot) || !game::exists(s.v)) {
            swatGone(s);
            if (ask != g_swatAsk) return;
            g_swat = Swat{};
            return util::notify("The helicopter couldn't be made");
        }
        ENTITY::FREEZE_ENTITY_POSITION(s.v, FALSE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(s.v, TRUE, TRUE, FALSE);
        const Vector3 zero{};  // the pilot's own order, once, so he flies and doesn't get out
        TASK::TASK_HELI_MISSION(s.pilot, s.v, Entity(), Entity(), game::coords(game::me()), 4, 10.f, 20.f, -1.f, 150, 40.f, 0, zero, zero);
        s.on = true;
        s.last = util::now();
        s.from = s.last;
        s.face = game::heading(s.v);
        s.at = game::coords(s.v);
        s.ahead = headingTo(game::coords(game::me()), s.at);
        g_swat = s;
        util::notify("The helicopter is on its way");
    });
    if (!g_swat.making) g_swat.on = false;
}
void swatTick(double now, const Ped& me) {
    if (g_swat.making) return;
    if (!alive(g_swat.v) || !alive(g_swat.pilot)) {
        util::notify("Your helicopter is down");
        return swatOff();
    }
    const Vector3 you = game::coords(me);
    const float dt = float(std::clamp(now - g_swat.last, 0.0, 0.1));
    g_swat.last = now;
    // Flown here, by place: neither its pilot's orders nor a speed set on it moved it (seen in game: 0 m/s for 40 s). It sweeps to and fro on a circle
    // of 32 m round you, in front of where you look, so you always see it.
    const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    g_swat.ahead += std::remainder(std::atan2(-d.x, d.y) - g_swat.ahead, kTurn) * std::min(1.f, 0.6f * dt);
    const float swing = g_swat.ahead + 0.9f * std::sin(float(std::fmod(now - g_swat.from, 1e5)) * 0.32f);
    const Vector3 want = vec(you.x - std::sin(swing) * 32.f, you.y + std::cos(swing) * 32.f, you.z + 15.f + g_swat.over);
    Vector3 at = g_swat.at;
    if (game::dist(at, you) > 300.f) at = vec(you.x + d.x * 80.f, you.y + d.y * 80.f, you.z + 45.f);  // you teleported
    const float dx = want.x - at.x, dy = want.y - at.y, dz = want.z - at.z, away = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (now >= g_swat.task) {  // what stands in the way: over it
        g_swat.task = now + 0.3;
        Hit h;
        const float far_ = std::min(away, 25.f) / std::max(1.f, away);
        const bool wall = cast(at, vec(at.x + dx * far_, at.y + dy * far_, at.z), g_swat.v, &h) || cast(vec(want.x, want.y, want.z + 10.f), vec(want.x, want.y, want.z - 7.f), g_swat.v, &h);
        g_swat.over = std::clamp(g_swat.over + (wall ? 4.f : -0.6f), 0.f, 90.f);
        VEHICLE::SET_VEHICLE_ENGINE_ON(g_swat.v, TRUE, TRUE, FALSE);  // the rotor keeps turning
        ENTITY::SET_ENTITY_HAS_GRAVITY(g_swat.v, FALSE);
        wake(g_swat.v);
    }
    const float fast = std::min(32.f, away * 1.1f) / std::max(0.5f, away), k = std::min(1.f, 1.8f * dt);
    const Vector3 was = g_swat.go;
    g_swat.go = vec(was.x + (dx * fast - was.x) * k, was.y + (dy * fast - was.y) * k, was.z + (dz * fast - was.z) * k);
    g_swat.at = vec(at.x + g_swat.go.x * dt, at.y + g_swat.go.y * dt, at.z + g_swat.go.z * dt);
    const bool busy = g_swat.target.valid() && game::exists(g_swat.target);
    const float face = away > 25.f ? headingTo(at, want) : headingTo(at, busy ? game::coords(g_swat.target) : you) + 1.1f;  // its side to the fight
    g_swat.face += std::remainder(face - g_swat.face, kTurn) * std::min(1.f, 1.6f * dt);
    const float unit = game::rotIsDegrees() ? 360.f / kTurn : 1.f, fx = -std::sin(g_swat.face), fy = std::cos(g_swat.face);
    const float on = g_swat.go.x * fx + g_swat.go.y * fy, side = g_swat.go.x * fy - g_swat.go.y * fx;  // nose down when it goes forward, leaning when it slips sideways
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_swat.v, g_swat.at, FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_ROTATION(g_swat.v, vec(std::clamp(-on * 0.012f, -0.35f, 0.35f) * unit, std::clamp(side * 0.018f, -0.4f, 0.4f) * unit, g_swat.face * unit), 2, TRUE);
    ENTITY::SET_ENTITY_VELOCITY(g_swat.v, g_swat.go);
    if (now >= g_swat.look) {
        g_swat.look = now + 0.5;
        g_swat.target = foe(110.f);
    }
    if (!g_swat.target.valid() || !alive(g_swat.target)) return;
    const Vector3 to = game::coords(g_swat.target);
    if (now >= g_swat.order) {
        g_swat.order = now + 4.0;
        for (const Ped& p : g_swat.gun) if (alive(p)) engine::ped::fight(toHandle(p), toHandle(g_swat.target));
    }
    if (now < g_swat.shot || game::dist(at, to) > 140.f) return;
    const Ped gunner = alive(g_swat.gun[0]) ? g_swat.gun[0] : g_swat.gun[1];
    if (!alive(gunner)) return;
    g_swat.shot = now + (rand() % 6 ? 0.14 : 0.9);  // bursts. The gunners may not shoot by themselves, so these shots are theirs
    const Vector3 l = game::offset(g_swat.v, -2.4f, 0.8f, -0.6f), r = game::offset(g_swat.v, 2.4f, 0.8f, -0.6f), from = game::dist(l, to) < game::dist(r, to) ? l : r;
    Hit h;
    if (cast(from, to, g_swat.v, &h) && !(h.e == g_swat.target) && game::dist(h.at, to) > 3.f) return;
    if (friendNear(to, 2.f) || game::dist(to, you) < 2.f) return;
    engine::weapon::fireBullet(toVec3(from), engine::Vec3{to.x + rnd(-0.5f, 0.5f), to.y + rnd(-0.5f, 0.5f), to.z + rnd(-0.5f, 0.5f)}, 25, 0xD1882243u, toHandle(gunner));  // AdB M350
}

// ---- someone who drives you to your waypoint ----
struct Chauffeur { bool on = false, making = false, yours = false, there = false; Vehicle car; Ped driver, you; Vector3 pin{}, to{}; double next = 0, still = 0, out = 0; float speed = 0; } g_cab;
int g_cabAsk = 0, g_cabKmh = 90;
bool pinNow(Vector3* out) {
    if (!yes(HUD::IS_WAYPOINT_ACTIVE())) return false;
    *out = MAP::_GET_WAYPOINT_COORDS();
    return std::isfinite(out->x) && std::isfinite(out->y);
}
bool roadNear(const Vector3& at, float height, Vector3* out) {  // asked at a few heights, as Auto Drive does
    float best = 150.f;
    for (float z : {at.z, height, height + 40.f, 5.f, 60.f, 120.f}) {
        alignas(16) float pos[8] = {}, h[4] = {};
        if (!yes(PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(vec(at.x, at.y, z), reinterpret_cast<Any>(pos), reinterpret_cast<Any>(h), 1, 3.0f, FALSE))) continue;
        const Vector3 n = vec(pos[0], pos[1], pos[2]);
        if (!std::isfinite(n.x) || !std::isfinite(n.y) || !std::isfinite(n.z) || flatDist(n, at) >= best) continue;
        best = flatDist(n, at);
        *out = n;
    }
    return best < 150.f;
}
void cabOff(bool arrived) {
    ++g_cabAsk;
    if (!g_cab.on) { g_cab.making = false; return; }
    Chauffeur c = g_cab;
    g_cab = Chauffeur{};
    const bool inIt = game::exists(c.you) && game::exists(c.car) && PED::GET_VEHICLE_PED_IS_USING(c.you, FALSE) == c.car;
    if (game::exists(c.driver)) game::deleteEntity(c.driver);
    if (c.yours && inIt && alive(c.you)) PED::SET_PED_INTO_VEHICLE(c.you, c.car, -1);  // it's yours: back behind the wheel
    if (!c.yours) g_left.push_back(c.car);  // gone once you've left it behind
    if (arrived) util::notify("You're here");
}
void cabStart() {
    if (g_cab.on || g_cab.making) return cabOff(false);
    const Ped me = game::me();
    Vector3 pin{};
    if (!need(kDrive, "Chauffeur") || !need(kNode, "Chauffeur")) return;
    if (!alive(me) || otherMode() || g_ufo.on) return util::notify("Not right now");
    if (!pinNow(&pin)) return util::notify("Set a waypoint on the map first");
    const Vehicle mine = riding(me) ? game::vehicle() : Vehicle{};
    if (mine.valid()) {
        const uint64_t key = game::modelOf(mine);
        const models::Model* m = models::find(models::VEHICLES, key);
        if (game::modelIsBoat(key) || (m && (m->category == "Helicopters" || m->category == "Planes"))) return util::notify("Only in cars and on motorcycles");
        if (!game::driverSeat()) return util::notify("Someone else is driving already");
        if (VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(mine) < 1) return util::notify("There's no second seat in this one");
    } else if (!nocat::extrasm::byRoad()) {
        return util::notify("Get near a road first");
    }
    const int ask = ++g_cabAsk;
    g_cab.making = jobs::post("Calling your driver", [=] {
        Chauffeur c;
        c.you = me;
        c.yours = mine.valid();
        c.car = mine;
        if (!c.yours) {
            Vector3 at{};
            const Vector3 here = game::coords(me);
            const uint64_t key = util::modelKey("schafter3");
            if (roadNear(here, here.z, &at) && game::modelIsVehicle(key) && game::loadModel(key, 6000)) {
                if (game::createVehicle(key, vec(at.x, at.y, at.z + 0.6f), headingTo(at, pin), &c.car) && game::exists(c.car)) {
                    engine::entity::keep(toHandle(c.car));
                    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(c.car, FALSE, 0, FALSE);
                }
                game::releaseModel(key);
            }
        }
        const auto fail = [&](const char* why) {
            if (game::exists(c.driver)) game::deleteEntity(c.driver);
            if (!c.yours) discard(c.car);
            else if (alive(me) && game::exists(c.car) && PED::GET_VEHICLE_PED_IS_USING(me, FALSE) == c.car) PED::SET_PED_INTO_VEHICLE(me, c.car, -1);
            if (ask != g_cabAsk) return;
            g_cab.making = false;
            util::notify("%s", why);
        };
        if (!game::exists(c.car) || ask != g_cabAsk) return fail("No car could be made here");
        int back = -2;
        const int most = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(c.car);
        for (int s : {2, 1, 0}) if (back < 0 && s < most && yes(VEHICLE::IS_VEHICLE_SEAT_FREE(c.car, s))) back = s;
        if (back < 0 || !alive(me) || !(game::me() == me)) return fail("There's no free seat for you");
        PED::SET_PED_INTO_VEHICLE(me, c.car, back);
        WAIT(250);
        c.driver = seat(c.car, -1, {"s_m_x_aa_privatesecurityhighend_00", "s_f_x_aa_privatesecurityhighend_00", "s_m_x_aa_securityguard_00"});
        if (!game::exists(c.driver) || ask != g_cabAsk || !game::exists(c.car)) return fail("No driver could be found");
        VEHICLE::SET_VEHICLE_ENGINE_ON(c.car, TRUE, TRUE, FALSE);
        c.on = true;
        c.out = c.still = util::now();
        g_cab = c;
    });
}
void cabTick(double now, const Ped& me) {
    if (!(me == g_cab.you) || !alive(g_cab.car) || !alive(g_cab.driver)) return cabOff(false);
    if (PED::GET_VEHICLE_PED_IS_USING(me, FALSE) == g_cab.car) g_cab.out = now;
    if (now - g_cab.out > 1.5) return cabOff(false);  // you got out
    const float speed = ENTITY::GET_ENTITY_SPEED(g_cab.car);
    if (g_cab.there) {  // rolls to a stop
        if (speed > 1.f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(g_cab.car, speed * 0.95f, FALSE);
        if (speed <= 1.f || now - g_cab.still > 4.0) cabOff(true);
        return;
    }
    if (now < g_cab.next) return;
    g_cab.next = now + 0.5;
    const Vector3 c = game::coords(g_cab.car);
    Vector3 pin{};
    const bool has = pinNow(&pin), first = g_cab.speed == 0.f;
    if (!has && first) return cabOff(false);
    bool tell = first;
    if (has && (first || flatDist(pin, g_cab.pin) > 25.f)) {
        g_cab.pin = pin;
        if (!roadNear(pin, c.z, &g_cab.to)) g_cab.to = pin;
        tell = true;
    }
    const float left = std::min(flatDist(c, g_cab.to), flatDist(c, g_cab.pin));
    if (left < 18.f || (!has && left < 60.f)) {  // the game takes the waypoint away when you're there
        g_cab.there = true;
        g_cab.still = now;
        TASK::CLEAR_PED_TASKS(g_cab.driver, FALSE, FALSE);
        return;
    }
    const float want = float(left < 90.f ? std::min(g_cabKmh, 40) : g_cabKmh) / 3.6f;
    if (speed > 1.5f) g_cab.still = now;
    else if (now - g_cab.still > 10.0) { g_cab.still = now; tell = true; }
    if (want != g_cab.speed) { g_cab.speed = want; tell = true; }
    if (tell) TASK::TASK_VEHICLE_DRIVE_TO_COORD(g_cab.driver, g_cab.car, g_cab.to, want, 1, 0, 786468, 8.f, -1.f);  // Auto Drive's call and its Fast style
}

// ---- you and the people around you ----
bool g_breath = false, g_breathSet = false, g_armour = false, g_calm = false;
double g_breathNext = 0, g_armourNext = 0, g_calmNext = 0;
int g_breathOf = 0;
struct Vest { Ped p; bool on = false; float was = 0; } g_vest;
void breathBack() {
    if (g_breathSet) vh::invoke<void>(kBreath, g_breathOf, FALSE);
    g_breathSet = false;
}
void breathTick(double now) {
    if (!g_breath) return breathBack();
    if (now < g_breathNext && g_breathSet) return;
    g_breathNext = now + 1.0;
    g_breathOf = game::player();
    vh::invoke<void>(kBreath, g_breathOf, TRUE);
    g_breathSet = true;
}
void armourBack() {
    if (g_vest.on && alive(g_vest.p)) PED::VI_SET_PED_VITAL(g_vest.p, g_vest.was, 1);  // vital 1 is the armour (player.cpp)
    g_vest = Vest{};
}
void armourTick(double now, const Ped& me) {
    if (!g_armour) return armourBack();
    if (now < g_armourNext) return;
    g_armourNext = now + 0.1;
    const float most = PED::VI_GET_PED_VITAL_MAX(me, 1);
    if (!(most > 0.f)) {
        armourBack();
        g_armour = false;
        return util::notify("Infinite Armour needs a vest: put on Armour Vest first");
    }
    const float has = PED::VI_GET_PED_VITAL(me, 1);
    if (!g_vest.on) { g_vest.p = me; g_vest.on = true; g_vest.was = has; }
    if (has < most) PED::VI_SET_PED_VITAL(me, most, 1);
}
const char* const kCrimeNames[] = {"CRIME_MURDER", "CRIME_ASSAULT", "CRIME_SHOOTING", "CRIME_FIREARM_DISCHARGE", "CRIME_BRANDISH_WEAPON", "CRIME_EXPLOSION", "CRIME_ARSON",
                                   "CRIME_VEHICLE_THEFT", "CRIME_THEFT", "CRIME_ROBBERY", "CRIME_HIT_AND_RUN", "CRIME_DISTURBANCE", "CRIME_TRESPASSING", "CRIME_VANDALISM"};
void calmTick(double now, const Ped& me) {
    if (g_calm) {
        vh::invoke<void>(kCalm);
        if (game::nativeOk(kCalmPeds)) vh::invoke<void>(kCalmPeds, TRUE);  // GUESS: TRUE
        if (now >= g_calmNext && game::nativeOk(kCalmAll)) { g_calmNext = now + 0.5; vh::invoke<void>(kCalmAll, FALSE); }  // GUESS: FALSE
    }
}

// ==== Chaos Mode ====
enum { kCars, kPeople, kWorld, kYou, kScreen, kGroups };
bool g_chaos = false, g_group[kGroups] = {true, true, true, true, true};
int g_every = 30, g_last = -1;
double g_chaosNext = 0, g_chaosFrom = 0, g_nameUntil = 0;
std::string g_name;
std::vector<Entity> g_rising, g_rain, g_engines, g_angry, g_crowd;  // who an effect has now
double g_riseScan = 0, g_bounce = 0, g_throttle = 0, g_engineStep = 0, g_strike = 0, g_bomb = 0;
int g_rainAsk = 0;
Ped g_unseen;
Entity g_hop;
double g_hopFrom = 0;
void hopOff() { unshield(kHopShield); g_hop = Entity{}; }
void tellThem(std::vector<Entity>& l) {  // back to what they were doing
    const engine::Handle you = toHandle(game::me());
    for (const Ped& p : l) if (alive(p)) { engine::ped::forgetTarget(toHandle(p), you); engine::ped::clearTasks(toHandle(p), false); }
    l.clear();
}
bool somewhere(float least, float most, Vector3* out) {  // a spot on the ground around you
    const Vector3 c = game::coords(game::me());
    const float a = rnd(0.f, kTurn), d = rnd(least, most), x = c.x + std::cos(a) * d, y = c.y + std::sin(a) * d;
    Hit h;
    if (!cast(vec(x, y, c.z + 40.f), vec(x, y, c.z - 30.f), Entity{}, &h)) return false;
    *out = h.at;
    return true;
}
bool carRain() {
    const int ask = ++g_rainAsk;
    return jobs::post("Raining cars", [ask] {
        static const char* const kFine[] = {"Coupes & Sedans", "Muscle", "SUVs & Pickups", "Sports", "Sports Classics", "Off-Road"};
        std::vector<uint64_t> pool;
        for (const models::Model& m : models::list(models::VEHICLES))
            if (m.key && m.state >= 0 && std::any_of(std::begin(kFine), std::end(kFine), [&](const char* c) { return m.category == c; })) pool.push_back(m.key);
        for (int i = 0, made = 0; i < 12 && made < 8 && ask == g_rainAsk && !pool.empty(); ++i) {
            const uint64_t key = pool[size_t(rand()) % pool.size()];
            if (!game::loadModel(key, 3000)) continue;
            const Vector3 c = game::coords(game::me());
            const float a = rnd(0.f, kTurn), d = rnd(12.f, 35.f);
            Vehicle v;
            const bool ok = ask == g_rainAsk && game::createVehicle(key, vec(c.x + std::cos(a) * d, c.y + std::sin(a) * d, c.z + 35.f), a, &v) && game::exists(v);
            game::releaseModel(key);
            if (!ok) continue;
            if (ask != g_rainAsk) { game::deleteEntity(v); return; }
            g_rain.push_back(v);
            ++made;
        }
    });
}
bool swapPlaces() {
    const Ped me = game::me();
    if (riding(me)) return false;
    for (const Entity& p : walkers(60.f, 8)) {
        const Vector3 a = game::coords(me), b = game::coords(p);
        if (game::dist(a, b) < 8.f) continue;
        const float h = game::heading(me), q = game::heading(p);
        game::teleport(me, b);
        ENTITY::SET_ENTITY_HEADING(me, q);
        game::teleport(p, a);
        ENTITY::SET_ENTITY_HEADING(p, h);
        return true;
    }
    return false;
}
bool strangeEyes() {  // the one seen changing the picture in game; more once the scan has shown which do
    const int i = effectNo("PhotoMode_ChromaticAberration");
    return i >= 0 && fxStart(i, kChaosFx);
}
bool go() { return true; }
void nothing() {}
void nothingYet(double) {}
struct Chaos { const char* name; int group; double secs; bool (*start)(); void (*tick)(double); void (*stop)(); };
const Chaos kChaos[] = {
    {"Cars Take Off", kCars, 6, [] { g_riseScan = 0; return true; },
     [](double now) {
         if (now >= g_riseScan) { g_riseScan = now + 0.5; g_rising = around(1, game::coords(game::me()), 60.f, 12); }
         for (const Entity& v : g_rising) if (game::exists(v)) ENTITY::SET_ENTITY_VELOCITY(v, vec(0.f, 0.f, 7.f));
     }, [] { g_rising.clear(); }},
    {"Bouncing Cars", kCars, 12, [] { g_bounce = 0; return true; },
     [](double now) {
         if (now < g_bounce) return;
         g_bounce = now + 1.3;
         for (const Entity& e : around(1, game::coords(game::me()), 60.f, 16)) { const Vector3 v = velocity(e); ENTITY::SET_ENTITY_VELOCITY(e, vec(v.x, v.y, 6.f)); }
     }, nothing},
    {"Full Throttle", kCars, 8, [] { g_throttle = 0; return true; },
     [](double now) {
         if (now < g_throttle) return;
         g_throttle = now + 0.4;
         for (const Entity& e : around(1, game::coords(game::me()), 90.f, 16)) if (alive(VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, -1))) VEHICLE::SET_VEHICLE_FORWARD_SPEED(e, 32.f, FALSE);
     }, nothing},
    {"Engines Out", kCars, 12, [] {
         g_engineStep = 0;
         for (const Entity& e : around(1, game::coords(game::me()), 80.f, 30)) if (alive(VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, -1))) g_engines.push_back(e);
         return !g_engines.empty();
     }, [](double now) {
         if (now < g_engineStep) return;
         g_engineStep = now + 1.0;
         for (const Vehicle& v : g_engines) if (game::exists(v)) VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, TRUE);
     }, [] {
         for (const Vehicle& v : g_engines) if (alive(v)) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, FALSE, FALSE);
         g_engines.clear();
     }},
    {"Raining Cars", kCars, 25, carRain, nothingYet, [] { ++g_rainAsk; for (const Entity& v : g_rain) discard(v); g_rain.clear(); }},
    {"Floating People", kPeople, 9, [] { int n = 0; for (const Entity& p : walkers(45.f, 14)) n += lift(p, 1.6f, 8.5, kDrop, true, false); return n > 0; }, nothingYet, [] { dropAll(true); }},
    {"Angry Crowd", kPeople, 20, [] {
         const engine::Handle you = toHandle(game::me());
         g_angry = walkers(40.f, 8);
         for (const Ped& p : g_angry) { engine::ped::registerTarget(toHandle(p), you); engine::ped::fight(toHandle(p), you); }
         return !g_angry.empty();
     }, nothingYet, [] { tellThem(g_angry); }},
    {"You're Famous", kPeople, 20, [] {
         g_crowd = walkers(50.f, 14);
         for (size_t i = 0; i < g_crowd.size(); ++i) {
             const float a = kTurn * float(i) / 14.f;
             engine::ped::follow(toHandle(g_crowd[i]), toHandle(game::me()), engine::Vec3{std::cos(a) * 2.5f, std::sin(a) * 2.5f, 0.f}, 2.f);
         }
         return !g_crowd.empty();
     }, nothingYet, [] { tellThem(g_crowd); }},
    {"Dog Pack", kPeople, 25, [] { petSpawn(rand() % 6, 4, true); return true; }, nothingYet, [] { petsGone(true); }},
    {"Slow Motion", kWorld, 8, go, [](double) { MISC::SET_TIME_SCALE(0.4f); }, [] { MISC::SET_TIME_SCALE(1.f); }},  // World > Game Speed sets its own again next frame
    {"Flood", kWorld, 22.5, [] { return seaStart(5.f, false, true); }, nothingYet, [] { if (g_sea.chaos) seaBack(); }},
    {"Lightning Storm", kWorld, 14, [] { g_strike = 0; return true; },
     [](double now) {
         if (now < g_strike) return;
         g_strike = now + rnd(0.6f, 1.5f);
         Vector3 p;
         if (somewhere(14.f, 45.f, &p) && !friendNear(p, 8.f)) bolt(p);
     }, nothing},
    {"Bombs Away", kWorld, 10, [] { g_bomb = util::now() + 1.5; return true; },
     [](double now) {
         if (now < g_bomb) return;
         g_bomb = now + 0.9;
         Vector3 p;
         if (somewhere(18.f, 45.f, &p) && !friendNear(p, 12.f)) FIRE::ADD_EXPLOSION(p, 0, 1.5f, TRUE, FALSE, 0.6f);
     }, nothing},
    {"Up You Go", kYou, 15, [] {
         if (g_ufo.on || player::state().freeze) return false;
         g_hop = game::mover();
         g_hopFrom = util::now();
         shield(game::me(), kHopShield);
         if (game::isPed(g_hop)) {
             if (!onFeet(g_hop)) { hopOff(); return false; }
             player::launch(g_hop, vec(0.f, 0.f, 18.f));
         }
         return true;
     }, [](double now) {  // safe until you're down again
         if (!g_hop.valid() || !game::exists(g_hop)) return;
         const double t = now - g_hopFrom;
         const Vector3 v = velocity(g_hop);
         if (t < 0.45 && !game::isPed(g_hop)) ENTITY::SET_ENTITY_VELOCITY(g_hop, vec(v.x, v.y, 16.f));
         else if (t > 2.0 && !yes(ENTITY::IS_ENTITY_IN_AIR(g_hop))) hopOff();
     }, hopOff},
    {"Swap Places", kYou, 3, swapPlaces, nothingYet, nothing},
    {"Nobody Sees You", kYou, 15, [] {
         if (g_ufo.on || player::state().invisible) return false;
         g_unseen = game::me();
         ENTITY::SET_ENTITY_VISIBLE(g_unseen, FALSE);
         return true;
     }, nothingYet, [] {
         if (game::exists(g_unseen) && !(g_unseen == game::me() && (player::state().invisible || g_ufo.on))) ENTITY::SET_ENTITY_VISIBLE(g_unseen, TRUE);
         g_unseen = Ped{};
     }},
    {"Floor It", kYou, 4, [] { return game::driverSeat() && !g_ufo.on && !yes(ENTITY::IS_ENTITY_IN_AIR(game::vehicle())); },
     [](double) {
         const Vehicle v = game::vehicle();
         if (game::exists(v) && game::driverSeat()) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, std::min(55.f, ENTITY::GET_ENTITY_SPEED(v) + 0.6f), FALSE);
     }, nothing},
    {"Strange Eyes", kScreen, 14, strangeEyes, nothingYet, [] { fxStop(-1, kChaosFx); }},
    {"Night Goggles", kScreen, 14, [] { g_night.chaos = !g_night.on && game::nativeOk(kNight); return g_night.chaos; }, nothingYet, [] { g_night.chaos = false; }},
    {"Tunnel Vision", kScreen, 12, go,
     [](double) {
         if (ui::hidden()) return;
         ui::rect(0.f, 0.f, 1.f, 0.3f, 0x000000F4);
         ui::rect(0.f, 0.7f, 1.f, 0.3f, 0x000000F4);
         ui::rect(0.f, 0.3f, 0.34f, 0.4f, 0x000000F4);
         ui::rect(0.66f, 0.3f, 0.34f, 0.4f, 0x000000F4);
     }, nothing},
    {"Power Cut", kScreen, 8, go, [](double now) { if (!ui::hidden() && std::fmod(now, 1.6) < 0.9) ui::rect(0.f, 0.f, 1.f, 1.f, 0x000000E0); }, nothing},
};
constexpr int kChaosCount = int(sizeof kChaos / sizeof *kChaos);
struct Running { int which; double until; };
std::vector<Running> g_running;
void chaosClear() {
    const std::vector<Running> l = g_running;
    g_running.clear();
    for (const Running& r : l) kChaos[r.which].stop();
}
void chaosOne() {  // never the last one again, never one that's still going
    for (int t = 0; t < 12; ++t) {
        const int i = rand() % kChaosCount;
        const Chaos& c = kChaos[i];
        if (!g_group[c.group] || i == g_last || std::any_of(g_running.begin(), g_running.end(), [i](const Running& r) { return r.which == i; })) continue;
        if (!c.start()) continue;
        const double now = util::now();
        g_last = i;
        g_running.push_back({i, now + c.secs});
        g_name = c.name;
        g_nameUntil = now + 4.0;
        util::log("chaos: %s", c.name);
        return;
    }
}
void chaosNow() {
    if (!alive(game::me()) || otherMode()) return util::notify("Not right now");
    if (std::none_of(g_group, g_group + kGroups, [](bool b) { return b; })) return util::notify("Every group is off");
    chaosOne();
}
void chaosTick(double now) {
    for (size_t i = 0; i < g_running.size();) {
        const Running r = g_running[i];
        if (now < r.until) { kChaos[r.which].tick(now); ++i; continue; }
        g_running.erase(g_running.begin() + long(i));
        kChaos[r.which].stop();
    }
    if (g_chaos && g_chaosNext == 0) { g_chaosFrom = now; g_chaosNext = now + g_every; }
    if (g_chaos && now >= g_chaosNext) {
        g_chaosFrom = now;
        g_chaosNext = now + g_every;
        if (!otherMode() && !ui::textInputActive()) chaosOne();
    }
    if (ui::hidden() || ui::isOpen()) return;
    const float w = ui::PX(260), x = 0.5f - w * 0.5f, y = ui::PY(20);
    if (g_chaos) {
        ui::rect(x, y, w, ui::PY(4), 0x00000090);
        ui::rect(x, y, w * float(std::clamp((now - g_chaosFrom) / std::max(1, g_every), 0.0, 1.0)), ui::PY(4), ui::accent());
    }
    if (now < g_nameUntil) {
        const std::string s = i18n::tr(g_name);
        ui::text(s, 0.5f + ui::PX(2), y + ui::PY(28), 0.024f, 0x000000C0, 1);
        ui::text(s, 0.5f, y + ui::PY(26), 0.024f, 0xFFFFFFFF, 1);
    }
}

bool ours(const Entity& e) {
    if (!e.valid()) return false;
    for (const Pet& t : g_pets) if (t.p == e) return true;
    return e == g_ufo.v || e == g_swat.v || e == g_swat.pilot || e == g_swat.gun[0] || e == g_swat.gun[1] || (g_cab.on && (e == g_cab.driver || e == g_cab.car));
}
// Everything that holds you or the world right now, put back. Plain switches stay as they are and start again by themselves.
void letGo() {
    const double now = util::now();
    chaosClear();
    g_chaosNext = 0;
    ufoOff();
    g_hulk = false;
    hulkOff();
    dropAll(false);
    seaBack();
    if (g_swat.on || g_swat.making) swatOff();
    cabOff(false);
    hopOff();
    armourBack();
    breathBack();
    jetOff(0);
    for (Glow& g : g_arc) glowStop(g, 0);
    for (auto& f : g_fading) f.second = 0;
    fadeTick(now);
    for (Burning& f : g_fires) f.until = 0;
    firesOut(now);
    fxStop(-1);
    lookOff();
    const bool night = g_night.on;
    g_night.on = false;
    visionTick(now);
    expose(0.f);
    g_night.on = night;
    g_boltShown = 0;
    g_shotAt = -100;
}
}  // namespace

int buildFunMenu() {
    std::vector<std::string> pets;
    for (const auto& p : kPets) pets.push_back(p.name);
    const std::vector<std::string> keys(std::begin(kKeyNames), std::end(kKeyNames));
    const int petM = ui::create("Pets", "nocat_pets"), chaosM = ui::create("Chaos Mode", "nocat_chaos"), gunM = ui::create("Crazy Guns", "nocat_crazyguns");
    ui::get(petM)
        .list("Pet", &g_petKind, pets, "Which animal comes next.")
        .action("Get This Pet", "It stays with you and follows you around. Six at most.", [] {
            if (!alive(game::me())) return;
            if (int(g_pets.size()) + g_petsComing >= 6) return util::notify("Six pets is the most");
            petSpawn(std::clamp(g_petKind, 0, kPetCount - 1), 1, false);
        })
        .val([] { return g_pets.empty() ? std::string() : util::fmt("%d with you", int(g_pets.size())); })
        .toggle("Pets Ride Along", &g_petRide, "They get in your car with you, or on the roof when it's full.")
        .exp()
        .toggle("Pets Bite", &g_petBite, "They go for whoever attacks you.")
        .action("Call Pets", "All of them come to your side right away.", [] { petCall(); })
        .action("Dismiss Pets", "All of them are gone.", [] { petsGone(false); });
    ui::get(gunM)
        .toggle("Flamethrower", &g_flame, "Your gun sprays fire where you aim.", needs(kBlast, &g_flame, "Flamethrower"))
        .noSave()
        .real("Flame Length", &g_flameRange, 6.f, 40.f, 2.f, "%.0f m", "How far the fire reaches.")
        .toggle("Lightning Gun", &g_boltGun, "Lightning hits where you shoot.", needs(kBlast, &g_boltGun, "Lightning Gun"))
        .noSave()
        .toggle("Abduction Beam", &g_beamGun, "The person or car you shoot at floats up into the sky.")
        .noSave()
        .real("Beam Time", &g_beamTime, 2.f, 15.f, 1.f, "%.0f s", "How long they go up.")
        .list("At the Top", &g_beamEnd, {"Drop", "Burst", "Vanish"}, "What happens to them up there.");
    ui::get(chaosM)
        .toggle("Chaos Mode", &g_chaos, "Something random happens again and again. Each thing ends by itself.", [] {
            g_chaosNext = 0;
            if (!g_chaos) chaosClear();
        })
        .noSave()
        .integer("Chaos Every", &g_every, 5, 120, 5, "%d s", "Time between two surprises.", [] { g_chaosNext = 0; })
        .action("Surprise Me Now", "One of them right away.", [] { chaosNow(); })
        .action("Stop the Chaos", "Ends whatever is going on now.", [] { chaosClear(); })
        .toggle("Chaos: Cars", &g_group[kCars], "Flying, bouncing and raining cars.")
        .toggle("Chaos: People", &g_group[kPeople], "Angry, floating or very friendly people, and dogs.")
        .toggle("Chaos: World", &g_group[kWorld], "Slow motion, floods, lightning and bombs.")
        .toggle("Chaos: You", &g_group[kYou], "Throws you up, swaps you with someone or makes you vanish.")
        .toggle("Chaos: Screen", &g_group[kScreen], "Strange pictures and lights out.");
    const int id = ui::create("More Fun", "nocat_morefun");
    ui::get(id)
        .link("Chaos Mode", chaosM, "Something random every few seconds.")
        .link("Pets", petM, "A dog, a cat or something bigger that follows you.")
        .link("Crazy Guns", gunM, "Fire, lightning and a beam that lifts people.")
        .action("Fly a UFO", "A flying saucer. The left stick flies it, RT boosts, LT brakes, RB / LB go up and down. Press again to land and leave it.", [] { ufoStart(); })
        .exp()
        .val([] { return std::string(g_ufo.on ? g_ufo.fly.landing ? "Landing" : "Flying" : g_ufo.making ? "..." : ""); })
        .toggle("UFO Light Show", &g_ufoShow, "The saucer's lamps flash like crazy. Off: they just glow.")
        .toggle("Metal UFO", &g_ufoExtra, "A steel saucer with a glass dome and lamps all round. Off: the black ship from the game itself.")
        .toggle("Hulk", &g_hulk, "Hold jump and let go for a huge leap. The landing throws everyone back, and you can pick up and throw cars and people.", [] { hulkChanged(); })
        .noSave()
        .list("Grab and Beam Key", &g_key, keys, "Hulk: grab, then throw. UFO: hold for the beam. This is the keyboard key; on a controller it's always L3 (click the left stick).")
        .action("Tsunami", "The sea pulls back, floods the city and drains again. Press again to stop it.", [] {
            if (g_sea.on) return seaBack();
            if (!need(kWater, "Tsunami")) return;
            if (seaStart(g_seaHigh, g_seaStorm, false)) util::notify("The sea is pulling back...");
        })
        .val([] { return std::string(g_sea.on && !g_sea.chaos ? "Running" : ""); })
        .real("Tsunami Height", &g_seaHigh, 4.f, 80.f, 2.f, "%.0f m", "How high the water gets.")
        .toggle("Tsunami Storm", &g_seaStorm, "Thunder comes with it, unless you picked a weather yourself.")
        .toggle("SWAT Helicopter", &g_swat.on, "A helicopter follows you and shoots whoever attacks you.", [] { swatChanged(); })
        .noSave()
        .exp()
        .action("Chauffeur", "Someone drives you to your waypoint, in your car or one of theirs. Press again to stop.", [] { cabStart(); })
        .val([] { return std::string(g_cab.on ? "Driving" : g_cab.making ? "..." : ""); })
        .integer("Chauffeur Speed", &g_cabKmh, 30, 200, 10, "%d km/h", "How fast they drive.")
        .toggle("Calm Bystanders", &g_calm, "Nobody panics, whatever you do.", needs(kCalm, &g_calm, "Calm Bystanders"))
        .noSave()
        .exp()
        .toggle("No Crime Reports", ported::quiet(), "Nobody reports you to the police, and what you do adds no stars.")
        .noSave()
        .exp()
        .toggle("Infinite Breath", &g_breath, "Stay under water as long as you like.", needs(kBreath, &g_breath, "Infinite Breath"))
        .noSave()
        .toggle("Infinite Armour", &g_armour, "Your armour fills itself up again. You need a vest on.")
        .noSave();
    return id;
}

int buildVisionMenu() {
    const int fxM = ui::create("Screen Effects", "nocat_screenfx"), lootM = ui::create("Loot ESP", "nocat_loot");
    ui::get(fxM).rebuild = [](ui::Menu& m) {  // only what this game has
        m.action("Stop All Effects", "Takes off every effect you started here.", [] { fxStop(-1, kUser); lookOff(); })
            .real("Effect Strength", &g_fxStrength, 0.1f, 2.f, 0.1f, "%.1f", "How strong they are. Not every effect listens.", [] {
                if (game::nativeOk(kFxStrength)) for (const Playing& p : g_fx) if (p.began > 0) vh::invoke<void>(kFxStrength, p.hash, g_fxStrength);
                if (g_look >= 0) vh::invoke<void>(kLookStrength, g_fxStrength);
            });
        for (int i = 0; i < kLookCount; ++i) {
            if (haveLook(util::joaat(kLooks[i].id)) == kNo) continue;
            m.action(kLooks[i].label, "Changes how everything looks. One of these at a time; press again to take it off.", [i] { lookOn(i); }).val([i] { return std::string(g_look == i ? "On" : ""); });
        }
        for (int i = 0; i < kEffectCount; ++i) {
            const uint32_t h = util::joaat(kEffects[i].id);
            if (haveStack(h) == kNo && haveLook(h) == kNo) continue;
            m.action(kEffects[i].label, "Puts it on your screen. Press again to take it off.", [i] {
                if (asLook(i)) return lookOn(kLookCount + i);
                if (fxOn(i)) return fxStop(i);
                if (need(kFxPlay, "Screen Effects") && !fxStart(i, kUser)) util::notify("The game is using that one right now");
            }).val([i] { return std::string(fxOn(i) || g_look == kLookCount + i ? "On" : ""); });
        }
        nocat::wip::hide(&m);
    };
    ui::get(lootM)
        .toggle("Loot ESP", &g_loot, "Shows cash, pickups and secrets near you through walls.", [] { lootForget(); })
        .noSave()
        .real("Loot Distance", &g_lootRange, 20.f, 400.f, 20.f, "%.0f m", "How far away things still show.")
        .toggle("Cash & Valuables", &g_lootCash, "Cash, safes, lockboxes, jewellery, watches and gun cases.")
        .toggle("Pickups", &g_lootPickups, "Things the game left there for you to take.")
        .toggle("Easter Eggs Near You", &g_lootEggs, "Secrets from the Easter Eggs page.");
    const int id = ui::create("More Vision", "nocat_morevision");
    ui::get(id)
        .toggle("Night Vision", &g_night.on, "See in the dark.", needs(kNight, &g_night.on, "Night Vision"))
        .noSave()
        .exp()
        .real("Night Vision Brightness", &g_nightBright, 0.5f, 8.f, 0.5f, "%.1f", "Only for when the game's own night vision doesn't start.")
        .noSave()
        .link("Screen Effects", fxM, "Arcade screens, cameras, drugs and photo filters.")
        .link("Loot ESP", lootM, "Cash, pickups and secrets through walls.");
    ported::visionRows(ui::get(id));
    return id;
}

bool flyingUfo() { return g_ufo.on; }
void powers(nocat::powershare::Powers& p) {  // powershare.cpp
    p.flame = g_flame && g_jetOn;
    p.way = g_jetWay;
    p.reach = g_jetReach;
    p.ufo = g_ufo.on;
    p.ufoShow = g_ufoShow;
    p.ufoExtra = g_ufoExtra;
    p.ufoBeam = g_ufoBeam;
    p.ufoLow = g_ufoLow;
}
bool movesSea(float* level) {  // powershare.cpp
    if (g_sea.on) *level = g_sea.sent;
    return g_sea.on;
}
void leaveUfo() { ufoOff(); }

void tick(double now) {
    const bool vision = g_night.on || g_night.chaos || g_night.asked;
    const bool guns = g_flame || g_boltGun || g_beamGun, chaos = g_chaos || !g_running.empty();
    const bool swat = g_swat.on || g_swat.making, breath = g_breath || g_breathSet, armour = g_armour || g_vest.on;
    static bool s_gone = true;  // letGo() is done for this character already
    static Ped s_me;
    if (!vision && !guns && !chaos && !g_hulk && !swat && !g_cab.on && !breath && !armour && g_fx.empty() && g_look < 0 && !g_loot && g_lifts.empty() && g_fires.empty() && !g_jetOn && g_fading.empty() && g_trash.empty() && g_pets.empty() &&
        !g_ufo.on && !g_sea.on && !g_calm && g_left.empty() && !g_shield && g_boltShown == 0 && now > g_nameUntil && now > g_shownUntil) {  // all off: not one native
        s_me = Ped{};
        return;
    }
    const Ped me = game::me();
    if (!g_ufo.on && g_shownUntil > now && game::exists(g_shown)) showAgain(g_shown);  // the game hides you with the helicopter for a moment longer
    if (!s_me.valid()) { s_me = me; s_gone = false; }
    if (!(me == s_me) || !alive(me)) {  // someone else now, or dead: everything back first
        if (!s_gone) letGo();
        if (!g_trash.empty()) trashTick(now);
        s_gone = true;
        if (alive(me)) s_me = me;
        return;
    }
    s_gone = false;
    if (vision) visionTick(now);
    if (!g_fx.empty()) fxTick(now);
    if (g_loot) lootTick(now);
    if (guns) gunTick(now, me);
    if (g_jetOn && !g_flame) jetOff(1.2);
    if (!g_fading.empty()) fadeTick(now);
    if (!g_fires.empty()) firesOut(now);
    if (!g_lifts.empty()) liftTick(now);
    if (g_boltShown > 0) boltTick(now);
    if (!g_pets.empty()) petTick(now, me);
    if (g_ufo.on) ufoTick(now, me);
    if (g_hulk) hulkTick(now, me);
    if (g_sea.on) seaTick(now);
    if (swat) swatTick(now, me);
    if (g_cab.on) cabTick(now, me);
    if (breath) breathTick(now);
    if (armour) armourTick(now, me);
    if (g_calm) calmTick(now, me);
    if (!g_left.empty()) leftTick(now);
    if (!g_trash.empty()) trashTick(now);
    if (chaos || now < g_nameUntil) chaosTick(now);  // last: it may start any of the others
}

void off() {
    g_night.on = g_loot = g_flame = g_boltGun = g_beamGun = g_chaos = false;
    g_breath = g_armour = g_calm = false;
    letGo();
    petsGone(false);
    ++g_rainAsk;
    for (Entity& e : g_left) {
        if (!game::exists(e)) continue;
        if (e == game::vehicle()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);  // you're in it: out first
        game::deleteEntity(e);
    }
    g_left.clear();
    lootForget();
    g_nameUntil = 0;
}

// What the game itself says about the thing a row changes.
bool check(const char* label, std::string* what) {
    const std::string s = label ? label : "";
    const Ped me = game::me();
    if (!what || !game::exists(me)) return false;
    const auto any = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (s == c) return true; return false; };
    if (any({"Night Vision"})) {
        if (!game::nativeOk(kNightIs) || !game::nativeOk(kHeatIs)) return false;
        *what = util::fmt("the game's own night vision %s; ours: exposure %+.1f", yes(vh::invoke<BOOL>(kNightIs)) ? "on" : "off", double(g_exposure));
        return true;
    }
    if (s == "Hulk") {
        *what = bodyNow(me);
        *what += util::fmt(", charge %.1f, holding %s", double(g_charge), game::exists(g_held) ? "something" : "nothing");
        return true;
    }
    if (any({"Flamethrower", "Lightning Gun", "Abduction Beam"})) {
        *what = util::fmt("trigger %s, jet %d of %d flames, particles %s, %d fires, %d lifted", pulling(me) ? "down" : "up",
                          int(std::count_if(g_jet, g_jet + kJet, [](const Glow& g) { return g.h > 0 && yes(GRAPHICS::DOES_PARTICLE_FX_LOOPED_EXIST(g.h)); })), kJet,
                          coreReady() ? "loaded" : "not loaded", int(g_fires.size()), int(g_lifts.size()));
        return true;
    }
    for (const Effect& e : kLooks)
        if (s == e.label) {
            const Have have = haveLook(util::joaat(e.id));
            *what = util::fmt("look %s, the game's current look is number %d", have == kYes ? "is in the game" : have == kNo ? "isn't in the game" : "can't be looked up", vh::invoke<int>(kLookIndex));
            return true;
        }
    for (const Effect& e : kEffects)
        if (s == e.label) {
            if (!game::nativeOk(kFxIs)) return false;
            *what = fxIs(util::joaat(e.id)) ? "effect plays" : "effect doesn't play";
            return true;
        }
    if (any({"Get This Pet", "Call Pets", "Dismiss Pets", "Pets Ride Along"})) {
        int n = 0, in = 0;
        float most = 0;
        for (const Pet& t : g_pets) {
            if (!alive(t.p)) continue;
            ++n;
            in += riding(t.p) || yes(ENTITY::IS_ENTITY_ATTACHED(t.p));
            most = std::max(most, game::dist(game::coords(t.p), game::coords(me)));
        }
        *what = util::fmt("%d pets, %d in or on a car, the furthest %.0f m away", n, in, double(most));
        return true;
    }
    if (s == "Fly a UFO") {
        int on = 0;
        for (const UfoPart& p : g_ufo.parts) on += game::exists(p.o) && yes(ENTITY::IS_ENTITY_VISIBLE(p.o));
        *what = game::exists(g_ufo.v) ? util::fmt("saucer there%s, %d of %d parts seen, %.0f m/s, %.0f m up", g_ufoOurs ? " (the metal one)" : "", on, int(g_ufo.parts.size()), double(ENTITY::GET_ENTITY_SPEED(g_ufo.v)), double(ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(g_ufo.v, TRUE))) : std::string("no saucer");
        *what += yes(ENTITY::IS_ENTITY_VISIBLE(me)) ? ", you're visible" : ", you're hidden";
        if (!g_trash.empty()) *what += util::fmt(", %d things still to be taken away", int(g_trash.size()));
        return true;
    }
    if (any({"Tsunami", "Tsunami Height"})) {
        if (!base()) return false;
        *what = util::fmt("water moved by %.2f m", double(seaNow()));
        return true;
    }
    if (s == "SWAT Helicopter") {
        *what = game::exists(g_swat.v) ? util::fmt("helicopter %.0f m away, %.0f m up, at %.0f m/s, target %s", double(game::dist(game::coords(g_swat.v), game::coords(me))),
                                                   double(game::coords(g_swat.v).z - game::coords(me).z), double(std::sqrt(g_swat.go.x * g_swat.go.x + g_swat.go.y * g_swat.go.y + g_swat.go.z * g_swat.go.z)), game::exists(g_swat.target) ? "yes" : "none") : std::string("no helicopter");
        return true;
    }
    if (any({"Chauffeur", "Chauffeur Speed"})) {
        *what = g_cab.on && game::exists(g_cab.car) ? util::fmt("driven at %.0f km/h, %.0f m to go, you're in seat %d", double(ENTITY::GET_ENTITY_SPEED(g_cab.car) * 3.6f),
                                                                double(flatDist(game::coords(g_cab.car), g_cab.to)), PED::GET_SEAT_PED_IS_USING(me)) : std::string("no driver");
        return true;
    }
    if (s == "Loot ESP") {
        *what = util::fmt("%d objects loaded, %d of them loot", g_objectCount, int(g_found.size()));
        return true;
    }
    if (s == "No Crime Reports") {
        if (!game::nativeOk(kCrimes)) return false;
        *what = util::fmt("%d crimes held back, wanted level %d", vh::invoke<int>(kCrimes, me, 0u), engine::world::wantedLevel());
        return true;
    }
    if (s == "Infinite Armour") {
        *what = util::fmt("armour %.0f of %.0f", double(PED::VI_GET_PED_VITAL(me, 1)), double(PED::VI_GET_PED_VITAL_MAX(me, 1)));
        return true;
    }
    if (any({"Chaos Mode", "Surprise Me Now", "Stop the Chaos"})) {
        *what = util::fmt("%d going on, last: %s", int(g_running.size()), g_name.empty() ? "none" : g_name.c_str());
        return true;
    }
    return false;
}
}  // namespace nocat::extrasn2
