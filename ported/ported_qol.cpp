// Quality of Life: small things that make the game nicer. All our own.
//   Hide Weapons You Carry, Slow Health Regen, Stay Clean, Leave the Engine Running, Load Where You Saved
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace vsaved { std::string nocatCarText(const Vehicle& v); bool nocatCarBack(const std::string& text, const Vector3& at, float deg, bool drive, std::string* said); }
namespace nocat::extrasn2 { bool flyingUfo(); }
namespace nocat::ported_feel { std::wstring nocatSaves(); uint64_t nocatSavesNow(const std::wstring& dir, uint64_t* newest); }
namespace failsafe { int nocatAutosave(); }

namespace nocat::ported_qol {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }
bool cutscene() { constexpr uint64_t kPlaying = 0x5729033625EDA6F2ull; return game::nativeOk(kPlaying) && yes(vh::invoke<BOOL>(kPlaying)); }
bool engineRuns(const Vehicle& v) { return yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, v)); }  // GET_IS_VEHICLE_ENGINE_RUNNING
int g_page = -1;
bool g_built = false;

// ---- weapons you carry ----
constexpr uint64_t kShowPoint = 0xA3F368F3981DE533ull, kAtPoint = 0xA71ADD9A96D61DDEull;
constexpr int kFirst = 2, kLast = 31;      // 0 and 1 are your hands
int g_guns = 0;                            // 0 as the game does it, 1 on your back, 2 all of them
int g_gunsOn = 0;                          // what's applied to g_gunPed
Ped g_gunPed{};
double g_gunNext = 0;
bool backPoint(int i) { return i >= 9 && i <= 12; }
bool pointHidden(int mode, int i) { return mode == 2 || (mode == 1 && backPoint(i)); }
void showPoint(const Ped& p, int i, bool show) { vh::invoke<void>(kShowPoint, p, i, BOOL(show)); }
bool gunAt(const Ped& p, int i) { alignas(16) uint64_t id[4] = {}; return yes(vh::invoke<BOOL>(kAtPoint, p, i, id, FALSE)) && (id[0] || id[1]); }
void gunsBack() {
    if (g_gunsOn && g_gunPed.valid() && game::exists(g_gunPed)) for (int i = kFirst; i <= kLast; ++i) if (pointHidden(g_gunsOn, i)) showPoint(g_gunPed, i, true);
    g_gunsOn = 0;
}
void gunsTick(const Ped& me, double now) {
    if (g_guns != g_gunsOn || !(me == g_gunPed)) { gunsBack(); g_gunPed = me; g_gunsOn = g_guns; g_gunNext = 0; }
    if (!g_gunsOn || now < g_gunNext) return;
    g_gunNext = now + 0.1;                 // putting a gun away shows it again
    for (int i = kFirst; i <= kLast; ++i) if (pointHidden(g_gunsOn, i)) showPoint(me, i, false);
}

// ---- health that comes back slowly ----
int g_regen = 0;                           // 0 off, else kRegen
const float kRegen[] = {0, 120, 270, 480, 900};  // seconds from empty to full
constexpr double kRest = 10.0;             // after the last hit
Ped g_regenPed{};
int g_regenHp = 0;
double g_regenAt = 0, g_regenNext = 0;
float g_regenPart = 0;
void regenTick(const Ped& me, double now) {
    if (now < g_regenNext) return;
    const double dt = std::min(1.0, now - g_regenNext + 0.5);
    g_regenNext = now + 0.5;
    const int hp = ENTITY::GET_ENTITY_HEALTH(me), most = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
    if (!(me == g_regenPed)) g_regenPed = me, g_regenHp = hp, g_regenPart = 0;
    if (hp < g_regenHp) g_regenAt = now + kRest, g_regenPart = 0;
    g_regenHp = hp;
    if (hp <= 0 || most <= 0 || hp >= most || now < g_regenAt || yes(PED::IS_PED_DEAD_OR_DYING(me, TRUE))) return;
    g_regenPart += float(most * dt / kRegen[std::clamp(g_regen, 1, 4)]);
    const int add = int(g_regenPart);
    if (add < 1) return;
    g_regenPart -= float(add);
    g_regenHp = std::min(most, hp + add);
    ENTITY::SET_ENTITY_HEALTH(me, g_regenHp, Entity{}, FALSE, FALSE);
}

// ---- blood comes off by itself ----
bool g_clean = false;
double g_cleanAt = 0;
int g_cleanHp = 0;
constexpr double kCleanAfter = 45.0;
void cleanTick(const Ped& me, double now) {
    const int hp = ENTITY::GET_ENTITY_HEALTH(me);
    if (hp < g_cleanHp || !g_cleanAt || yes(PED::IS_PED_SHOOTING(me))) g_cleanAt = now + kCleanAfter;
    g_cleanHp = hp;
    if (now < g_cleanAt) return;
    g_cleanAt = now + kCleanAfter;
    PED::CLEAR_PED_BLOOD_DAMAGE(me);
}

// ---- the engine keeps running when you get out ----
bool g_engine = false;
Vehicle g_engineCar{};
bool g_engineRan = false;
double g_engineTill = 0;
void engineTick(const Ped& me, double now) {
    const bool in = yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE));
    if (in) {
        const Vehicle v = game::vehicle();
        if (!game::exists(v) || !(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me)) return;
        if (!(v == g_engineCar)) VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(v, TRUE);
        g_engineCar = v, g_engineRan = yes(engineRuns(v)), g_engineTill = 0;
        return;
    }
    if (!g_engineCar.valid()) return;
    if (!game::exists(g_engineCar) || !g_engineRan) { g_engineCar = Vehicle{}; return; }
    if (!g_engineTill) g_engineTill = now + 4.0;       // the game may switch it off as you step out
    if (!yes(engineRuns(g_engineCar)) && !yes(ENTITY::IS_ENTITY_DEAD(g_engineCar))) VEHICLE::SET_VEHICLE_ENGINE_ON(g_engineCar, TRUE, TRUE, FALSE);
    if (now > g_engineTill) g_engineCar = Vehicle{};
}
void engineBack() { if (g_engineCar.valid() && game::exists(g_engineCar)) VEHICLE::SET_VEHICLE_KEEP_ENGINE_ON_WHEN_ABANDONED(g_engineCar, FALSE); g_engineCar = Vehicle{}; }

#include "ported_qol_spot.inl"

void copyRow(ui::Menu& to, const char* page, const char* label) {   // the row itself, the same switch as on its own page
    for (int m = 0, n = ui::menuCount(); m < n; ++m) {
        if (ui::get(m).copies || ui::get(m).title != page || m == g_page) continue;
        for (const ui::Item& i : ui::get(m).items) if (i.label == label || i.key == label) { to.items.push_back(i); return; }
    }
    util::log("qol: no row %s on %s", label, page);
}
void letGo() { gunsBack(); engineBack(); }
}  // namespace

int page() {
    if (g_page < 0) g_page = ui::create("Quality of Life", "player");
    return g_page;
}

void install() {
    if (g_built) return;
    g_built = true;
    util::onPluginUnload(&letGo);
    ui::Menu& p = ui::get(page());
    p.toggle("Load Where You Saved", &g_spotOn, "Your game starts exactly where you saved it: the place, your car, your health and your wanted level.", [] { spotPicked(); });
    p.list("Hide Weapons You Carry", &g_guns, {"Off", "On Your Back", "All"}, "Guns you've put away can't be seen on you. You still have them, and they show in your hands.", [] {
        if (g_guns && !game::nativeOk(kShowPoint)) { g_guns = 0; util::notify("Hide Weapons You Carry doesn't work in this game version"); }
    });
    p.list("Slow Health Regen", &g_regen, {"Off", "2 min", "4.5 min", "8 min", "15 min"}, "Your health comes back bit by bit, starting 10 seconds after the last hit. The time is from almost dead to full. Turns Fast Health Regeneration off.", [] { if (g_regen && ::player::state().regen) { ::player::state().regen = false; util::notify("Fast Health Regeneration is off now, so your health comes back slowly"); } });
    p.toggle("Stay Clean", &g_clean, "Blood comes off you by itself after a quiet moment.");
    p.toggle("Leave the Engine Running", &g_engine, "Your car keeps running when you get out, unless you turned it off.", [] { if (!g_engine) engineBack(); });
    ui::Menu& q = ui::get(page());
    for (const auto& [from, label] : {std::pair<const char*, const char*>{"Radio", "Headphones Back On"}, {"Radio", "Keep Music Playing"}, {"Settings", "Faster Start"}}) copyRow(q, from, label);
    util::log("qol: installed, %d rows", int(ui::get(page()).items.size()));
}

void tick(double now) {
    const Ped me = game::me();
    const bool here = me.valid() && game::exists(me);
    spotTick(now, me, here);
    if (!here) return;
    if (g_guns || g_gunsOn) gunsTick(me, now);
    if (g_regen && !::player::state().regen) regenTick(me, now);
    if (g_clean) cleanTick(me, now);
    if (g_engine) engineTick(me, now);
}

void off() { g_guns = g_regen = 0; g_clean = g_engine = false; letGo(); }  // Load Where You Saved stays: it changes nothing while you play

}  // namespace nocat::ported_qol
