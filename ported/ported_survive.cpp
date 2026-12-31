// Zombie City Survival: hold out in the zombie city, wave after wave, for as long as you can. Our own rules, words and screens. The parts:
//   ported_survive_balance.inl  every number of it, in one place
//   ported_survive_screen.inl   the loading screen, the small display, the result
//   ported_survive_guns.inl     your own guns wait and come back
//   ported_survive_map.inl      where you can walk, where they appear, where the shops stand
//   ported_survive_dead.inl     the zombies
//   ported_survive_shop.inl     what you buy and what they drop
//   ported_survive_prompt.inl  the game's own button prompt with our words, for the skybase too
//   ported_survive_light.inl    where the city's own lamps burn
//   ported_survive_clean.inl    the menu's own help goes off for the run and comes back
// The city, its night and the way back are zplace.h's, the walks and blows zattack.h's. The game's own arcade game isn't used: neither its script nor its
// rules. Your health in a run is counted here; the game's is only kept above the ground so that it never sends you to a hospital.
#include "seh.h"
#include "kerosene.h"
#include "engine.h"
#include "zplace.h"
#include "zattack.h"
#include "ported_zworld.h"
#include "ported_survive_prompt.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
extern bool g_unloaded;  // main.cpp
namespace game { int ray(const Vector3& from, const Vector3& to, const Entity& ignore, bool glassStops, Vector3* at, Entity* what); }  // 1 something, 0 nothing, below 0 no answer
namespace failsafe { const char* nocatWorldSave(bool on); bool nocatWorldHeld(); }
namespace relation { bool nocatHold(bool on); }
namespace remember { bool nocatReady(); void nocatFreeze(bool on); void nocatEach(const std::function<void(int, ui::Item&, bool, bool, float)>& fn); }
namespace util { bool nocatPending(const std::wstring& path); extern bool g_nocatHush; }
namespace world { void copsBack(); }
namespace pads { bool nocatWorldPad(uint32_t hide); bool blockKey(int vk); }
namespace weapons { int nocatKindOf(uint32_t w); bool nocatClear(const Ped& p, int kind); bool nocatCarry(const Ped& p, uint32_t w); std::string nocatFitOf(const Ped& p, uint32_t w); int nocatRefit(const Ped& p, const std::string& text); }
namespace ammo { int nocatExact(const std::vector<std::pair<uint32_t, int>>& want); }
namespace ui {
void nocatFace(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align);
void nocatTopRow(const char* label, const char* desc, std::function<void()> fn);
void nocatDot(float x, float cy, float r, uint32_t c);
float nocatButton(const char* key, bool pad, float x, float cy, float h, float opacity);
}
namespace nocat::ported_zworld { bool on(); }
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people and animals
namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool alive(const Ped& p);
bool loading();
const char* blocked();
const char* current();
bool begin(const char* name, void (*stop)(const char*));
void ended();
float rnd(float lo, float hi);
float faceTo(const Vector3& from, const Vector3& to);
void gone(Entity e);
void noPolice(const Ped& me);
void policeBack();
int page(const char* title);
}
#include "ported_survive_prompt.inl"

namespace nocat::ported_survive {
namespace {
using namespace nocat::modes;
#include "ported_survive_balance.inl"
constexpr const char* kTitle = "Zombie City Survival";
constexpr const char* kRowText = "Hold out in the zombie city at night, wave after wave, for as long as you can. Your own guns and everything the menu helps you with wait until you leave.";
enum State { kOff, kLoading, kCalm, kWave, kDown, kOver, kAgain, kLeaving, kLost };  // kLost: you are out of the city already, or the game took you; only what's yours is to come back
State g_state = kOff;
uint32_t g_epoch = 0;     // goes up at every start and end: a job from before stops
bool g_testing = false;   // lab builds: no best run from a test
bool g_cancel = false, g_wanted = false, g_home = false, g_busy = false, g_buying = false, g_clearing = false, g_padKept = false, g_mustLift = false, g_windUsed = false, g_gameDraws = false;
int g_level = 0, g_startAt = 0;  // the two rows
int g_wave = 0, g_queue = 0, g_heavies = 0, g_points = 0, g_rounds = 0, g_near = -1, g_dropped = 0, g_sinceDrop = 0, g_fails = 0, g_made = 0, g_moved = 0, g_led = 0;
double g_nextWave = 0, g_spawnNext = 0, g_began = 0, g_overAt = 0, g_downAt = 0, g_blowAt = 0, g_spinFrom = 0, g_was = 0, g_lostAt = 0;
double g_until[kDrops] = {};
bool g_perk[kPerks] = {}, g_handsHeld = false, g_handsWas = false, g_breathHeld = false;
float g_breathWas = 1.f, g_held = 0.f;
std::string g_spin;
Vector3 g_start{}, g_safe{};  // where you began; where you last stood on firm ground
Ped g_body;
int g_lead = -1, g_row = -1;
struct Run { int kills = 0, heads = 0, earned = 0, bought = 0, taken = 0; } g_run;
struct Result { int wave = 0, kills = 0, heads = 0, earned = 0, level = 0, bestWave = 0; double time = 0, bestTime = 0; bool best = false; std::string why; } g_result;
struct Best { int wave = 0, kills = 0; double time = 0; } g_best[std::size(kLevels)];
enum PlaceKind { kGunWall, kAmmoBox, kArmourBox, kCrate, kRounds, kPerkSpot };
struct Place { PlaceKind kind = kGunWall; int what = 0; Vector3 at{}, mark{}, stand{}; float heading = 0; Object thing, lamp, lamp2, flood; bool seen = false; float shown = 0; bool dark = false; };  // stand: where you are when you buy, clear ground a step before it
std::vector<Place> g_places;
struct Lying { int what; Vector3 at; double until; };
std::vector<Lying> g_lying;
struct Cost { double sum = 0, worst = 0; int n = 0; } g_cost;
enum Part { kPHush, kPAttack, kPYou, kPAside, kPDead, kPSpawn, kPShop, kPClean, kParts };
constexpr const char* kPartName[] = {"quiet", "attacks", "you", "the city's own", "the dead", "coming", "shops", "settings"};
double g_part[kParts] = {}, g_partWorst[kParts] = {};
double msNow() { static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / double(f.QuadPart); }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return double(t.QuadPart) * k; }
struct Timed { Part p; double from = msNow(); explicit Timed(Part w) : p(w) {} ~Timed() { const double ms = msNow() - from; g_part[p] += ms, g_partWorst[p] = std::max(g_partWorst[p], ms); } };
void costNew() { g_cost = {}; std::fill(std::begin(g_part), std::end(g_part), 0.0), std::fill(std::begin(g_partWorst), std::end(g_partWorst), 0.0); }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool onList(const std::vector<int>& l, int n) { return std::find(l.begin(), l.end(), n) != l.end(); }
bool running() { return g_state == kCalm || g_state == kWave || g_state == kDown; }
bool friends() { return GetModuleHandleW(L"vimp.asi") || GetModuleHandleW(L"vimp.dll"); }  // a multiplayer mod
void pause(double secs) {  // worker fiber
    for (const double end = util::now() + secs; util::now() < end;) {
        WAIT(0);
    }
}

// ---- you ----
float g_hp = kHealth, g_armour = 0;
int g_most = 100, g_last = 100;  // the game's own health: all of it, and what it was a tick ago
double g_hurtAt = 0, g_healWas = 0;
bool g_guard = false, g_falling = false;
float g_fallFrom = 0;
float healthMost() { return g_perk[kThick] ? kHealthThick : kHealth; }
void guard(bool on) {  // nothing can hurt you while it's on
    if (on == g_guard) return;
    g_guard = on;
    ENTITY::SET_ENTITY_INVINCIBLE(game::me(), on ? TRUE : FALSE);
}
void hurt(float n) {
    if (n <= 0.f || g_state == kDown || g_state == kOver) return;
    if (g_armour > 0.f) { const float a = std::min(g_armour, n * kArmourTakes); g_armour -= a, n -= a; }
    g_hp = std::max(0.f, g_hp - n), g_hurtAt = util::now();
}
#include "ported_survive_guns.inl"
float priceShare(const Place& p);
std::string placeName(const Place& p);
std::string placeText(const Place& p);
std::string priceText(const Place& p);
int priceOf(const Place& p);
const char* whyNot(const Place& p);
constexpr const char* kTooDear = "Not enough points";
int standing();
#include "ported_survive_screen.inl"
#include "ported_survive_clean.inl"
Ped g_voice;
double g_voiceOff = 0;
void quietAgain() { if (const Ped p = std::exchange(g_voice, Ped{}); game::exists(p)) AUDIO::STOP_PED_SPEAKING(p, TRUE); }
void groan(const Ped& p) {
    quietAgain();
    AUDIO::STOP_PED_SPEAKING(p, FALSE);
    AUDIO::PLAY_PAIN(p, rand() % 2 ? 1 : 7, 0.f, FALSE, FALSE);
    AUDIO::STOP_PED_SPEAKING(p, TRUE);  // at once: with its voice free for longer it also talks like anybody in the street
    g_voice = p, g_voiceOff = util::now() + 3.5;
}
struct Cell;
bool visible(const Vector3& feet);
bool placeFor(Vector3* out, const Vector3* beside, bool close = false);
float wayFrom(const Vector3& at, float straight);
bool nextStep(const Vector3& at, Vector3* to);
void wayTick(double now);
extern float g_from[2];
const Cell* cellNear(const Vector3& p);
#include "ported_survive_dead.inl"
#include "ported_survive_light.inl"
#include "ported_survive_map.inl"
enum Key { kBuy, kYes, kNo };
bool keyDown(Key k) {
    if (ui::textInputActive()) return false;
    util::Pad p{};
    static const WORD bits[] = {0x4000, 0x1000, 0x2000};
    if (util::padFollow(&p) && (p.buttons & bits[k])) return true;  // by where the button is, whatever the pad calls it
    if (k == kBuy && gameprompt::key()) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId()) return false;
    static const int vks[] = {'E', VK_RETURN, VK_BACK};
    return (GetAsyncKeyState(vks[k]) & 0x8000) != 0;
}
#include "ported_survive_shop.inl"

// ---- the best runs, in a file of ours ----
std::wstring bestFile() { return util::dataDir() + L"survival.ini"; }
void bestLoad() {
    util::Ini ini;
    if (!ini.load(bestFile())) return;
    for (size_t i = 0; i < std::size(kLevels); ++i) {
        const std::string k = util::lower(kLevels[i].name);
        g_best[i] = {ini.geti(k + "_wave", 0), ini.geti(k + "_kills", 0), double(ini.getf(k + "_time", 0.f))};
    }
}
void bestSave() {
    util::Ini ini;
    ini.load(bestFile());
    for (size_t i = 0; i < std::size(kLevels); ++i) {
        const std::string k = util::lower(kLevels[i].name);
        ini.seti(k + "_wave", g_best[i].wave), ini.seti(k + "_kills", g_best[i].kills), ini.setf(k + "_time", float(g_best[i].time));
    }
    ini.saveSoon(bestFile(), "Zombie City Survival: the best run on each difficulty");
}
std::string bestText(int level) { const Best& b = g_best[level]; return b.wave ? util::fmt("Wave %d, %s", b.wave, clockText(b.time).c_str()) : std::string("None yet"); }
void score() {  // once a run
    Best& b = g_best[g_level];
    Result r;
    r.wave = std::max(1, g_wave), r.kills = g_run.kills, r.heads = g_run.heads, r.earned = g_run.earned, r.level = g_level, r.time = util::now() - g_began;
    r.bestWave = b.wave, r.bestTime = b.time;
    const bool counts = !g_startAt && !g_testing && g_wave >= 1;
    if (counts && (r.wave > b.wave || (r.wave == b.wave && r.time > b.time))) b = {r.wave, r.kills, r.time}, r.best = true, r.bestWave = b.wave, r.bestTime = b.time, bestSave();
    r.why = g_startAt ? util::fmt("Started at wave %d, so it doesn't count as your best", kStartWaves[g_startAt]) : std::string("The city got you");
    g_result = r;
    util::log("survive: over in wave %d after %.0f s: %d kills, %d heads, %d points, %d bought, %d taken, %d made, %d moved; tick %.3f ms on average, %.2f at most", r.wave, r.time, r.kills, r.heads, r.earned, g_run.bought, g_run.taken, g_made, g_moved, g_cost.n ? g_cost.sum / g_cost.n : 0.0, g_cost.worst);
}

// ---- a run ----
double g_stockHealth = 0, g_stockArmour = 0;
bool g_stocked = false;
void nextCalm(double seconds) { g_state = kCalm, g_nextWave = util::now() + seconds; }
void freshRun() {  // the numbers of a new one
    g_wave = kStartWaves[std::clamp(g_startAt, 0, 2)] - 1;
    g_points = kStartPoints[std::clamp(g_startAt, 0, 2)];
    g_run = {}, costNew();
    g_rounds = g_queue = g_heavies = g_dropped = g_sinceDrop = g_fails = g_made = g_moved = g_led = 0, g_near = -1;
    g_buying = g_clearing = g_windUsed = false, g_busy = false;
    g_blowAt = g_spinFrom = g_downAt = 0, g_held = 0.f;
    g_spin.clear(), g_lying.clear();
    std::fill(std::begin(g_until), std::end(g_until), 0.0);
    g_hp = healthMost(), g_armour = 0, g_hurtAt = 0;
    g_began = util::now();
}
void startWave() {
    ++g_wave;
    const Wave w = waveOf(g_wave, g_level);
    g_queue = w.count, g_heavies = w.heavies, g_dropped = 0, g_state = kWave, g_spawnNext = 0, g_group = 0, g_groupNext = 0;
    big(util::fmt("Wave %d", g_wave), heavyWave(g_wave) ? "Heavy ones, and many of them" : g_wave == kHeavyFrom ? "The first heavy one is coming" : "");
    util::log("survive: wave %d: %d of them, %d heavy, health %d, %.0f%% run, pace %.2f, harm %.1f", g_wave, w.count, w.heavies, w.health, w.runners * 100.f, w.pace, w.harm);
}
void gameHealth(const Ped& me) {  // the game's own bar shows about your share, and never gets near the end
    const int want = std::max(int(float(g_most) * 0.4f), int(float(g_most) * std::clamp(g_hp / healthMost(), 0.f, 1.f)));
    if (std::abs(ENTITY::GET_ENTITY_HEALTH(me) - want) > 1) ENTITY::SET_ENTITY_HEALTH(me, want, Entity{}, FALSE, FALSE);
    g_last = ENTITY::GET_ENTITY_HEALTH(me);
}
void toStreet(const Ped& me, float harm) {  // the city is loaded all round: at once, without a black screen
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(g_safe.x, g_safe.y, g_safe.z + 1.05f), FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_VELOCITY(me, Vector3{});
    TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
    g_falling = false;
    hurt(harm);
    util::log("survive: over the edge: back at %.0f, %.0f", g_safe.x, g_safe.y);
}
void youTick(double now, const Ped& me) {
    const Vector3 at = game::coords(me);
    static double s_safe = 0;
    const bool falls = yes(PED::IS_PED_FALLING(me)) || yes(ENTITY::IS_ENTITY_IN_AIR(me));
    if (falls && !g_falling) g_falling = true, g_fallFrom = at.z;
    else if (falls) g_fallFrom = std::max(g_fallFrom, at.z);
    else if (g_falling) {
        g_falling = false;
        if (const float h = g_fallFrom - at.z; h > 4.5f) hurt((h - 3.5f) * 6.f);
    }
    if (at.z < 146.3f && zplace::there()) return toStreet(me, 15.f);
    if (!falls && (now >= s_safe || s_safe - now > 2.0)) {
        s_safe = now + 0.5;
        if (const Cell* c = cellNear(at); c && std::fabs(c->z + 1.f - at.z) < 1.2f) g_safe = cellAt(*c);
    }
    guard(g_state == kDown || (falls && g_fallFrom - at.z > 2.2f));  // a long fall is counted here, not by the game
    const int hp = ENTITY::GET_ENTITY_HEALTH(me);
    if (hp < g_last && !g_guard) hurt(float(g_last - hp) / float(std::max(1, g_most)) * 100.f * waveOf(std::max(1, g_wave), g_level).harm);
    if (g_blowAt > 0 && now >= g_blowAt) { if (now - g_hurtAt < 0.5) knockDown(); g_blowAt = 0; }
    if (now - g_hurtAt > kHealAfter) g_hp = std::min(healthMost(), g_hp + healthMost() * float(std::clamp(now - g_was, 0.0, 0.1) / kHealTime));
    gameHealth(me);
}
void handsTick(double now, const Ped& me) {  // only the run's own guns
    static double s_next = 0;
    if (g_buying || now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.4;
    const uint32_t held = engine::weapon::held(toHandle(me));
    if (!held) return;
    const int kind = weapons::nocatKindOf(held);
    if (kind == 3 && !g_guns.empty()) WEAPON::SET_CURRENT_PED_WEAPON(me, kGuns[g_guns.back().gun].hash, TRUE, 0, FALSE, FALSE, 0);  // your grenades stay yours
    if (kind <= 1 && std::none_of(g_guns.begin(), g_guns.end(), [&](const Mode& m) { return kGuns[m.gun].hash == held; }) && !g_guns.empty()) WEAPON::SET_CURRENT_PED_WEAPON(me, kGuns[g_guns.back().gun].hash, TRUE, 0, FALSE, FALSE, 0);
}
// Nobody sees, reports or records anything, from the loading screen until a few seconds after you're home: Zombie World's own call does that part.
double g_hushOff = 0;
int g_stars = 0;
void hushTick(double now, const Ped& me) {
    for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, util::joaat("INPUT_PHONE"), TRUE);
    static double s_next = 0;
    if (now < s_next && s_next - now < 3.0) return;
    s_next = now + 0.25;
    g_hushOff = 0;
    ported_zworld::noCrimeNotice("survival", true);
    noPolice(me);
    PLAYER::SET_POLICE_IGNORE_PLAYER(me, TRUE);
    if (const float a = PED::VI_GET_PED_VITAL(me, 1); g_stocked && std::isfinite(a) && a > 0.5f) PED::VI_SET_PED_VITAL(me, 0.f, 1);  // the run has its own armour
}
void hushBack() {
    policeBack();
    const Ped me = game::me();
    if (game::exists(me) && !player::state().policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(me, FALSE);
    world::copsBack();
    ported_zworld::noCrimeNotice("survival", false);
    g_hushOff = util::now() + 7.0;
}
void starsBack() {  // the ones you came with, once the quiet after a run is over
    g_hushOff = 0;
    const int stars = std::exchange(g_stars, 0);
    if (const Ped me = game::me(); stars > 0 && alive(me) && !player::state().neverWanted && PLAYER::GET_PLAYER_WANTED_LEVEL(me) < stars) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, stars);
}

// The city's own zombies: they stand and sway at its corners and take no part. For a run they're out of sight and out of the way, not deleted: its map
// sends a new one for each that goes.
struct Aside { Ped p; bool still; };
std::pair<uint64_t, uint64_t> nameOf(const Ped& p) { const engine::Handle h = toHandle(p); return {h.a, h.b}; }
std::vector<Aside> g_aside;
std::set<std::pair<uint64_t, uint64_t>> g_asideKnown;  // the same, to look one up
// Nobody talks here but you: not theirs, not the city's own, not whoever it sends. A line somebody has begun is cut, except the groan of the moment.
struct Hushed { Ped p; };
std::vector<Hushed> g_quiet;
int g_cut = 0;
void mute(const Ped& e) {
    static const bool ok = game::nativeOk(0x95D3C0006CD3D2F6ull) && game::nativeOk(0xA05C61368D6F8DCAull) && game::nativeOk(0x907E26F2862D0F19ull) && game::nativeOk(0x897996699400483Dull) && game::nativeOk(0xAB0564C417F0A05Full);
    if (!ok) return;
    if (!yes(AUDIO::IS_AMBIENT_SPEECH_DISABLED(e))) {
        AUDIO::STOP_PED_SPEAKING(e, TRUE);
        if (!yes(ENTITY::IS_ENTITY_DEAD(e)) && std::none_of(g_quiet.begin(), g_quiet.end(), [&](const Hushed& h) { return h.p == e; })) g_quiet.push_back({e});
    }
    if ((g_voice == e && util::now() < g_voiceOff) || !yes(AUDIO::IS_ANY_SPEECH_PLAYING(e))) return;
    if (++g_cut <= 15) util::log("survive: cut a line %08X of voice %08X, model %016llX", unsigned(AUDIO::_GET_LAST_PLAYED_SPEECH_FOR_PED(e)), unsigned(AUDIO::GET_AMBIENT_VOICE_NAME_HASH(e)), static_cast<unsigned long long>(game::modelOf(e)));
    AUDIO::STOP_CURRENT_PLAYING_SPEECH(e, 0);
}
void talkTick(double now) {  // the scripts' own conversations: none in a run
    static double s_next = 0;
    if (now < s_next && s_next - now < 2.0) return;
    s_next = now + 0.5;
    if (!game::nativeOk(0x0FE6A1905D353621ull) || !game::nativeOk(0x4877AC4CC9AA6EB7ull) || !yes(AUDIO::_IS_ANY_CONVERSATION_PLAYING(FALSE))) return;
    if (++g_cut <= 15) util::log("survive: a conversation of the game's was stopped");
    AUDIO::_STOP_ALL_SCRIPTED_CONVERSIONS(FALSE, FALSE, FALSE);
}
void talkBack() { for (const Hushed& h : g_quiet) if (game::exists(h.p)) AUDIO::STOP_PED_SPEAKING(h.p, FALSE); g_quiet.clear(); }
void asideTick(double now) {
    talkTick(now);
    static double s_next = 0;
    static Entity s_all[1024];
    static int s_n = 0, s_at = 0;
    static unsigned s_round = 0;
    if (g_busy) return;  // one of ours is just being made
    if (s_at >= s_n) {
        if (now < s_next && s_next - now < 2.0) return;
        s_next = now + 0.4, s_at = 0, ++s_round, s_n = std::clamp(nocatAll(0, s_all, 1024), 0, 1024);
        if (s_round % 8 == 0) g_quiet.erase(std::remove_if(g_quiet.begin(), g_quiet.end(), [](const Hushed& h) { return !game::exists(h.p); }), g_quiet.end());
        if (s_round % 8 == 0) g_aside.erase(std::remove_if(g_aside.begin(), g_aside.end(), [](const Aside& a) { if (game::exists(a.p)) return false; g_asideKnown.erase(nameOf(a.p)); return true; }), g_aside.end());
        return;
    }
    for (int i = 0; i < 16 && s_at < s_n; ++i) {
        const Ped e = s_all[s_at++];
        if (!(e == game::me()) && game::exists(e)) mute(e);
        const bool known = g_asideKnown.count(nameOf(e)) != 0;
        if (known && (unsigned(s_at) + s_round) % 4) continue;  // out of the way already: a look now and then
        if (e == game::me() || !game::exists(e)) continue;
        if (std::any_of(g_z.begin(), g_z.end(), [&](const Dead& z) { return z.p == e; })) continue;
        const uint64_t m = game::modelOf(e);
        if (m != 0xCF33E8150110E5C8ull && m != 0xFBC06C02C6060292ull && std::find(g_models.begin(), g_models.end(), m) == g_models.end()) continue;
        if (known && !yes(ENTITY::IS_ENTITY_VISIBLE(e))) continue;
        if (!known) {
            constexpr uint64_t kIsFrozen = 0xA848BFF0F7C2B682ull;
            const bool was = game::nativeOk(kIsFrozen) && yes(vh::invoke<BOOL>(kIsFrozen, e));
            g_aside.push_back({e, was}), g_asideKnown.insert(nameOf(e));
        }
        ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
        ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
        AUDIO::STOP_PED_SPEAKING(e, TRUE);
    }
}
void asideBack() {
    for (const Aside& a : g_aside) if (game::exists(a.p)) {
        ENTITY::SET_ENTITY_COLLISION(a.p, TRUE, TRUE, FALSE);
        if (!a.still) ENTITY::FREEZE_ENTITY_POSITION(a.p, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(a.p, TRUE);
        AUDIO::STOP_PED_SPEAKING(a.p, FALSE);
    }
    g_aside.clear(), g_asideKnown.clear();
}
void clean() {  // all of ours out of the city
    quietAgain();
    deadGone();
    placesGone();
    asideBack();
    talkBack();
    g_lying.clear(), g_cells.clear(), g_grid.clear(), g_way.clear(), g_ring.clear(), g_glow.clear();
    for (const uint64_t k : g_models) game::releaseModel(k);
    g_models.clear();
    if (std::exchange(g_padKept, false)) pads::nocatWorldPad(0);
    pads::nocatWorldPad(0);
    guard(false);
}
void youBack() {  // your health and armour, as they were
    if (!std::exchange(g_stocked, false)) return;
    const Ped p = game::exists(g_body) ? g_body : game::me();
    if (!alive(p)) return;
    if (g_stockHealth > 0) ENTITY::SET_ENTITY_HEALTH(p, int(g_stockHealth), Entity{}, FALSE, FALSE);
    if (g_stockArmour >= 0) PED::VI_SET_PED_VITAL(p, float(g_stockArmour), 1);
}
void letGo() {  // the last of it: the game saves again, but not while a gun of yours is still missing
    relation::nocatHold(false);
    hushBack();
    ended();
    g_state = kOff;
    if (!g_stash.known) { if (const char* why = failsafe::nocatWorldSave(false); why && *why) util::log("survive: the saves: %s", why); }
    else g_backTries = 0, g_backNext = util::now() + 3.0;
}
void homeTick();
void beginTick();
void alone() {  // worker fiber: after Unload nobody ticks any more, so the last steps are done here
    if (g_unloaded) for (const double end = util::now() + 60; g_state != kOff && util::now() < end;) cleanTick(util::now()), beginTick(), homeTick(), pause(0.03);
}
void backJob(uint32_t epoch, bool showing) {  // worker fiber: out of the city, everything as it was
    if (showing) for (int i = 0; i < 40 && !covered(); ++i) pause(0.03);
    coverStep(0.2f);
    const Ped was = g_body;
    perksOff(was);
    clean();
    coverStep(0.35f, "Your guns come back");
    const Ped p = game::lead() == g_stash.lead || !game::exists(was) ? game::me() : was;
    gunsBack(p);
    coverStep(0.55f, "Taking you back");
    std::string why;
    for (int i = 0; i < 40 && zplace::on() && !zplace::there(); ++i) pause(0.25);  // it is taking you back already
    if (zplace::there() && !zplace::leave(&why)) util::log("survive: the way back: %s", why.c_str()), util::notify("%s: %s", kTitle, why.c_str());
    coverStep(0.92f);
    if (epoch == g_epoch) g_state = kLeaving, g_home = true;  // homeTick() does the rest
    alone();
}
void homeTick() {  // the menu's own fiber: your settings, then your health, then the game may save again
    if (!g_home) return;
    if (g_clean.step == Clean::kNothing || g_clean.step < Clean::kGiving) cleanEnd();
    if (!cleanGone()) return;
    g_home = false;
    youBack();
    letGo();
    coverOut();
}
void leaveRun(const char* why) {  // from any fiber
    if (g_state == kOff || g_state == kLeaving || g_state == kLost) return;
    if (g_state == kLoading) { g_cancel = true; if (g_wanted) jobs::post(kTitle, [] { pause(0.5); alone(); }); return; }
    if (running()) score();
    if (why) util::log("survive: %s", why);
    ++g_epoch;
    ui::close();
    const bool here = zplace::there() && alive(game::me()), black = g_state == kOver;
    g_state = here ? kLeaving : kLost, g_lostAt = util::now();
    if (!here) return;  // tick() goes on once you're on your feet again
    coverIn("Clearing the streets", "Your guns, your health and your place in the world come back");
    if (black) g_cover.since -= 1.0;  // the result's black goes over into this one
    if (!jobs::post(kTitle, [epoch = g_epoch] { backJob(epoch, true); })) g_state = kLost;
}
void stopped(const char* why) {  // modes.cpp: a mission, a loading screen
    if (running() || g_state == kOver) leaveRun(why);
}
void lostTick(double now) {
    if (!alive(game::me()) || loading() || zplace::on() || teleport::busy()) { if (now - g_lostAt < 150.0) return; }
    static double s_next = 0;
    if (now < s_next && s_next - now < 5.0) return;
    s_next = now + 3.0;
    if (jobs::post(kTitle, [epoch = g_epoch] { if (epoch == g_epoch && g_state == kLeaving) backJob(epoch, false); })) g_state = kLeaving;
}
void over() {  // you went down for good: the picture fades, then the result
    score();
    g_state = kOver, g_overAt = util::now();
    guard(true);
    const Ped me = game::me();
    limp(me, 3000, 3600);  // you fall, and the picture goes dark over it
    zattack::off();
    for (const Dead& z : g_z) if (!z.down && game::exists(z.p)) TASK::TASK_STAND_STILL(z.p, -1);
}
void startJob(uint32_t epoch) {  // worker fiber
    std::string why;
    const auto off_ = [&] { return g_cancel || epoch != g_epoch; };
    const auto fail = [&](const std::string& what) {
        util::log("survive: not started: %s", what.empty() ? "stopped" : what.c_str());
        if (!what.empty()) util::notify("%s: %s", kTitle, what.c_str());
        backJob(epoch, false);
    };
    for (int i = 0; i < 40 && !covered(); ++i) pause(0.03);
    const char* no = failsafe::nocatWorldSave(true);
    for (const double end = util::now() + 8; no && *no && util::now() < end && !off_();) pause(0.5), no = failsafe::nocatWorldSave(true);  // it is saving right now
    if (no && *no) return fail(no);
    if (off_()) return fail("");
    relation::nocatHold(true);  // the hour jumps
    coverStep(0.08f, "Walking into the city");
    if (!zplace::enter(zplace::kStreet, &why)) return fail(why.empty() ? "the city didn't load" : why);
    if (off_()) return fail("");
    zplace::night(true);
    const Ped me = game::me();
    g_body = me, g_lead = game::lead();
    PED::VI_SET_PED_VITAL(me, 0.f, 1);
    g_most = std::max(50, ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE));
    const Vector3 at = game::coords(me);
    const auto here = [&] { g_start = game::vec(at.x, at.y, at.z - 1.f); if (float z; zplace::floor(at.x, at.y, &z)) g_start.z = z; g_safe = g_start; };
    here();
    coverStep(0.42f, "Looking down every street");
    bool map_ = buildMap(epoch);
    for (int i = 0; i < 3 && !map_ && !off_(); ++i) pause(1.0), here(), map_ = buildMap(epoch);  // not all of it was solid yet
    if (off_()) return fail("");
    if (!map_) return fail("there is no room in the streets");
    g_safe = g_start;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(g_start.x, g_start.y, g_start.z + 1.05f), FALSE, FALSE, FALSE, -1.0f);
    if (!g_glow.empty()) {  // you look towards the light
        const Glow* near_ = nullptr;
        for (const Glow& g : g_glow) if (const float d = std::hypot(g.x - g_start.x, g.y - g_start.y); g.weight > 0.9f && d > 8.f && (!near_ || d < std::hypot(near_->x - g_start.x, near_->y - g_start.y))) near_ = &g;
        if (near_) ENTITY::SET_ENTITY_HEADING(me, faceTo(g_start, game::vec(near_->x, near_->y, g_start.z)));
    }
    coverStep(0.62f, "The dead gather");
    for (const char* name : {"ag_beuz_m_00", "ag_beuz_f_00"}) if (const uint64_t k = util::modelKey(name); game::loadModel(k, 4000)) g_models.push_back(k);  // never ag_beuz_m_01, a giant
    if (g_models.empty()) return fail("the zombies didn't load");
    layPlaces();
    makeThings(epoch);
    if (off_()) return fail("");
    coverStep(0.86f, "A pistol and a knife");
    if (!takeGuns() || !startGuns()) return fail("your guns couldn't be put away");
    if (off_()) return fail("");
    freshRun();
    gameHealth(game::me());
    pause(0.4);
    for (int i = 0; i < 40 && loading(); ++i) pause(0.1);
    if (off_()) return fail("");
    coverStep(1.f, "Hold out");
    pause(0.5);
    g_began = util::now();
    nextCalm(kFirstRest);
    big("They come out of the dark", util::fmt("%s. Buy what you can with your points", kLevels[g_level].name), 5.0);
    coverOut();
    if (g_cancel) leaveRun(nullptr);
}
void againJob(uint32_t epoch) {  // worker fiber, under the black of the result
    const Ped me = game::me();
    deadGone();
    perksOff(me);
    TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(g_start.x, g_start.y, g_start.z + 1.05f), FALSE, FALSE, FALSE, -1.0f);
    if (!startGuns()) util::log("survive: the pistol wasn't given again");
    if (epoch != g_epoch) return;
    freshRun();
    guard(false);
    gameHealth(me);
    pause(0.6);
    if (epoch != g_epoch) return;
    pads::nocatWorldPad(0);
    nextCalm(kFirstRest);
    coverOut(0.1);
}
void again() {
    ++g_epoch;
    g_state = kAgain;
    coverIn("Once more", "");
    g_cover.since -= 1.0;
    coverStep(0.8f);
    if (!jobs::post(kTitle, [epoch = g_epoch] { if (epoch == g_epoch) againJob(epoch); })) leaveRun("one moment");
}
void overTick(double now, const Ped& me) {
    pads::nocatWorldPad(0xFFEFu);  // everything but the pause button
    for (const char* c : {"INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_ATTACK", "INPUT_AIM", "INPUT_JUMP", "INPUT_DUCK", "INPUT_ENTER", "INPUT_RELOAD"}) for (const int group : {0, 2}) PAD::DISABLE_CONTROL_ACTION(group, util::joaat(c), TRUE);
    gameHealth(me);
    static bool s_up = false;
    if (now - g_overAt < 3.4) { s_up = false; return; }
    if (!g_z.empty()) deadGone();
    if (ui::isOpen()) { s_up = false; return; }
    const bool yes_ = keyDown(kYes), no_ = keyDown(kNo);
    if (!yes_ && !no_) s_up = true;
    else if (s_up) { s_up = false; if (yes_) again(); else leaveRun(nullptr); }
}
void run(double now) {
    if (g_state == kOff) return;  // it ended a moment ago
    const Ped me = game::me();
    if (game::exists(me)) { const Timed t(kPHush); hushTick(now, me); }  // in every state: loading, leaving and after a death too
    if (g_state == kLost) return lostTick(now);
    if (!running() && g_state != kOver) return;
    if (!game::exists(me)) return;
    if (game::lead() >= 0 && g_lead >= 0 && game::lead() != g_lead) return leaveRun("another character");
    if (!zplace::on() || !zplace::there()) return leaveRun("you left the city");
    if (!alive(me)) return leaveRun("the game took you");  // it shouldn't: your health is kept up
    if (!failsafe::nocatWorldHeld() && *failsafe::nocatWorldSave(true)) return leaveRun("the saves can't be held");
    if (g_voice.valid() && now > g_voiceOff) quietAgain();
    if (g_state == kOver) return overTick(now, me);
    { const Timed t(kPAttack); zattack::tick(now, float(std::clamp(now - g_was, 0.0, 0.1))); }
    const Vector3 you = game::coords(me);
    { const Timed t(kPYou); youTick(now, me), handsTick(now, me); }
    { const Timed t(kPAside); asideTick(now); }
    if (g_state == kDown) {  // up again after three seconds, and whoever stood round you is down instead
        if (now - g_downAt < 2.8) return;
        for (Dead& z : g_z) if (!z.down && flat(z.last, you) < 9.f) kill(z, false, false, true);
        for (const Dead& z : g_z) if (!z.down && game::exists(z.p)) zattack::ready(z.p, z.runner);  // their walks were let go as you fell
        g_hp = healthMost() * 0.7f, g_hurtAt = now, g_state = g_queue + standing() > 0 ? kWave : kCalm;
        if (g_state == kCalm) g_nextWave = now + kRest;
        big("Second wind", "That was the only one", 2.2);
        return;
    }
    if (g_hp <= 0.f) {
        if (!g_perk[kWind]) return over();
        g_perk[kWind] = false, g_windUsed = true, g_state = kDown, g_downAt = now;
        guard(true);
        zattack::off();
        limp(me, 1500, 2400);
        return;
    }
    { const Timed t(kPDead); deadTick(now, me); }
    if (g_state == kCalm && now >= g_nextWave) startWave();
    if (g_state == kWave) {
        { const Timed t(kPSpawn); spawnTick(now); }
        if (g_queue <= 0 && !g_busy && !standing()) {
            big(util::fmt("Wave %d is over", g_wave), "", 2.0);
            nextCalm(heavyWave(g_wave) ? kHeavyRest : kRest);
        }
    }
    const Timed t(kPShop);
    shopTick(now, me);
    dropTick(now, you);
}
void recoverTick(double now) {  // guns that didn't come back: after a crash, after the menu was reloaded in the middle of a run
    if (!g_stash.known || now < g_backNext) return;
    g_backNext = now + 5.0;
    const bool ours = g_stash.session == util::gameSessionId();
    if (ours && !failsafe::nocatWorldHeld()) failsafe::nocatWorldSave(true);
    if (blocked() || game::lead() != g_stash.lead || zplace::on()) return;
    if (++g_backTries > 5) {
        std::string names;
        const std::vector<uint32_t> has = weapons::carriedList(game::me());
        for (const Own& g : g_stash.guns) if (!onBody(has, g.w)) names += (names.empty() ? "" : ", ") + weapons::label(g.w);
        util::notify("These couldn't be given back: %s. You find them in the menu under Weapons", names.c_str());
        forgetStash();
        failsafe::nocatWorldSave(false);
        return;
    }
    jobs::post("Your guns", [] { if (g_state == kOff && g_stash.known && gunsBack(game::me())) failsafe::nocatWorldSave(false); });
}
void start() {
    if (g_state == kLoading || g_state == kLeaving || g_state == kLost) return;
    if (g_state != kOff) return leaveRun("you ended it");
    if (friends()) return util::notify("%s is for single player", kTitle);
    if (nocat::ported_zworld::on()) return util::notify("End Zombie World first");
    if (zplace::on()) return util::notify("Leave the zombie city first. Survival takes you there itself");
    if (g_stash.known) return util::notify("Your guns from before are on their way back. A moment, then try again");
    if (const char* mode = current()) return util::notify("%s is still running: stop it first", mode);
    if (game::lead() < 0) return util::notify("Survival is for Jason and Lucia: change back into one of them first");
    if (!remember::nocatReady()) return util::notify("Your remembered options are still coming back. A moment, then try again");
    if (!begin(kTitle, &stopped)) return;  // from here on no other mode can start; it says why itself
    ui::close();
    g_stars = PLAYER::GET_PLAYER_WANTED_LEVEL(game::me());
    g_state = kLoading, g_cancel = false;
    std::fill(std::begin(g_perk), std::end(g_perk), false);
    const Ped me = game::me();
    g_body = me, g_lead = game::lead();
    g_stockHealth = ENTITY::GET_ENTITY_HEALTH(me), g_stockArmour = PED::VI_GET_PED_VITAL(me, 1), g_stocked = true;
    if (!std::isfinite(g_stockArmour)) g_stockArmour = -1;
    ++g_epoch;
    coverIn("Saving your place", "To stop, open the menu and choose Leave Survival");
    g_wanted = true, g_home = false;
    cleanBegin();  // the menu's help goes off first; beginTick() goes on from there
}
void beginTick() {
    if (!g_wanted || g_state != kLoading || (!cleaned() && !g_cancel) || !covered()) return;
    g_wanted = false;
    if (g_cancel || !jobs::post(kTitle, [epoch = g_epoch] { startJob(epoch); })) g_state = kLeaving, g_home = true;
}
void stoodStill(double s) {  // the pause menu, the map: nothing ran, so no clock of the run did
    for (double* t : {&g_began, &g_nextWave, &g_overAt, &g_downAt, &g_hurtAt}) *t += s;
    if (g_spinFrom > 0) g_spinFrom += s;
    if (g_blowAt > 0) g_blowAt += s;
    for (double& t : g_until) if (t > 0) t += s;
    for (Lying& l : g_lying) l.until += s;
    for (Dead& z : g_z) z.on.when += s, z.lead += z.lead > 0 ? s : 0;
}
void labels() {  // one row with two names, and Leave Survival as the first row of the main page
    static int s_was = -1;
    const bool on_ = g_state != kOff;
    if (int(on_) == s_was) return;
    s_was = on_;
    ui::nocatTopRow("Leave Survival", "Back to exactly where you were, with your own guns.", on_ ? std::function<void()>([] { start(); }) : nullptr);
    if (g_row >= 0) for (ui::Item& it : ui::get(g_row).items) if (it.key == kTitle && it.type == ui::Type::Action) it.label = i18n::tr(on_ ? "Leave Survival" : kTitle), it.desc = i18n::tr(on_ ? "Back to exactly where you were, with your own guns." : kRowText);
}
}  // namespace

bool on() { return g_state != kOff; }
bool refuses(const ui::Item& row) { return g_state != kOff && refusedRow(row); }  // ui.cpp, favorites.cpp: "Not in Survival"
bool refusesKey(int key) {
    using H = ui::Hotkey;
    const H h = H(key);
    return g_state != kOff && (h == H::Ghost || h == H::Noclip || h == H::Waypoint || h == H::UndoTeleport || h == H::AutoDrive || h == H::VehicleJump || h == H::RestoreCharacter || h == H::Spooner);
}
void tick(double now) {
    labels();
    gameprompt::tick(now);
    if (g_state == kOff) {
        recoverTick(now);
        if (g_hushOff > 0 && now >= g_hushOff) starsBack();
    }
    else {
        if (g_was > 0 && now - g_was > 0.5) stoodStill(now - g_was);
        const double from = msNow();
        { const Timed t(kPClean); cleanTick(now), beginTick(), homeTick(); }
        run(now);
        const double ms = msNow() - from;
        if (running()) g_cost.sum += ms, ++g_cost.n, g_cost.worst = std::max(g_cost.worst, ms);
        placeMarks(now);
        hudDraw(now);
        if (running()) promptDraw();
        resultDraw(now);
    }
    coverDraw(now);
    g_was = now;
}
void off() {  // Turn Everything Off: the ordinary way back
    if (g_state != kOff) leaveRun("everything off");
}
void unload() {  // at once, nothing may wait: the city is gone already (zplace), your guns come back when the menu is there again
    if (g_state == kOff) return;
    ++g_epoch, g_cancel = true;
    perksOff(g_body);
    clean();
    cleanDrop();
    youBack();
    ended();
    relation::nocatHold(false);
    hushBack();
    starsBack();
    g_cover.on = false, g_wanted = g_home = false, g_state = kOff;
}
void install() {
    util::onPluginUnload(&unload), util::onPluginUnload(&gameprompt::gone);
    readStash();
    g_backNext = util::now() + 8.0;
    bestLoad();
    g_row = page("Sandbox");
    if (g_row < 0) return util::log("survive: no page for its rows");
    const int more = ui::create("Survival Settings");
    ui::get(more)
        .list("Survival Difficulty", &g_level, {kLevels[0].name, kLevels[1].name, kLevels[2].name}, "How many there are, how much they take and how hard they hit. Each has its own best run.")
        .list("Starting Wave", &g_startAt, {"1", "5", "10"}, "A later start brings more points, but the run doesn't count as your best.")
        .info("Best on Normal", "The farthest you got, from wave 1.", [] { return bestText(0); })
        .info("Best on Hard", "The farthest you got, from wave 1.", [] { return bestText(1); })
        .info("Best on Nightmare", "The farthest you got, from wave 1.", [] { return bestText(2); });
    ui::get(g_row).action(kTitle, kRowText, [] { start(); }).link("Survival Settings", more, "Difficulty, the wave you start at, and your best runs.");
}
}  // namespace nocat::ported_survive
