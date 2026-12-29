// Two more game modes on World > Game Modes, fair races, and the cars and cameras around you taken over from afar.
//   Whole City Hates You     Everyone Hates You, SH1V3R718, 45296bb (MIT)      github.com/SH1V3R718/EveryoneHatesYou      ported_chaos_hated.inl
//   Get Hit by Cars          Crash for Cash, JCdaLord, ad0a789 (MIT)           github.com/JCdaLord/crash-for-cash         ported_chaos_crash.inl
//   Fair Races               Honest Races contributors, c220cf8 (MIT)          github.com/utachiwana/gta6-honest-races    ported_chaos_races.inl
//   Take Over Cars, cameras  Patchbay, abyssalcurse, 9e77586 (MIT)             github.com/abyssalcurse/Patchbay           ported_chaos_cars.inl, ported_chaos_cams.inl
// The licences are in licenses/ported/chaos.txt. Left out of the third one on purpose: its money, its phone app; of the last one: siphons, cash
// machines, safes, police squads, the drone.
#include "kerosene.h"
namespace nocat::ported_zworld { bool mine(const Entity& e); }  // Zombie World's zombies are the street, though the menu made them
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace player { void nocatClearStars(); }  // player.cpp
namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool alive(const Ped& p);
bool loading();
const char* blocked();
bool begin(const char* name, void (*stop)(const char*));
void ended();
const char* current();
float rnd(float lo, float hi);
void gone(Entity e);
int page(const char* title);
void bar(const std::string& s, uint32_t edge);
bool padChord(int button);
}  // namespace nocat::modes

namespace nocat::ported_drive { bool airOn(); }
namespace remember { void hold(const bool* row, bool on); }  // remember.cpp
namespace nocat::ported_chaos {
using namespace nocat::modes;
namespace {
constexpr float kPi = 3.14159265f, kTau = 6.28318531f;
constexpr uint32_t kText = 0xF2F6FFFFu, kSoft = 0xB9C0CFFFu, kDark = 0x0B0B10D8u, kRed = 0xFF4D5EFFu;

// Natives our natives.h doesn't have, or has with another shape.
Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(0x27306B56B7FA2D4Eull, e, -1); }        // GET_ENTITY_VELOCITY
Vector3 speedVector(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR
void stayDown(const Ped& p, int ms) { vh::invoke<void>(0xC3085EDD7CED87A3ull, p, ms); }                // _BLOCK_PED_GETUP_FOR_TIME
bool engineRuns(const Vehicle& v) { return yes(vh::invoke<BOOL>(0xD33613CFE552CF8Aull, v)); }          // GET_IS_VEHICLE_ENGINE_RUNNING
void startAlarm(const Vehicle& v) { vh::invoke<void>(0x8CE5AE8F25EDCFF7ull, v); }                      // START_VEHICLE_ALARM
void trafficCap(float x) { vh::invoke<void>(0x5500241FDEFFE663ull, x); }                               // _SET_VEHICLE_DENSITY_MULTIPLIER_CAP

int whole(float lo, float hi) { return int(std::lround(rnd(lo, hi))); }
float wrap(float a) { return a - kTau * std::floor((a + kPi) / kTau); }  // -pi ... pi
float yawOf(const Vector3& rot) { return game::rotIsDegrees() ? rot.z / 57.2957795f : rot.z; }
float pitchOf(const Vector3& rot) { return game::rotIsDegrees() ? rot.x / 57.2957795f : rot.x; }
Vector3 way(float pitch, float yaw) { const float f = std::cos(pitch); return game::vec(-std::sin(yaw) * f, std::cos(yaw) * f, std::sin(pitch)); }
std::string clock(double s) { const int n = std::max(0, int(s)); return util::fmt("%d:%02d", n / 60, n % 60); }
std::string thousands(int64_t n) {
    std::string s = std::to_string(n < 0 ? -n : n);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), ",");
    return n < 0 ? "-" + s : s;
}
// Somebody of the street: nobody's helper, no player, nothing a mission needs.
bool stranger(const Ped& p, const Ped& me) {
    return p.valid() && p != me && alive(p) && !yes(PED::IS_PED_A_PLAYER(p)) && game::streetEntity(p) && (!game::spawnedByKerosene(p) || nocat::ported_zworld::mine(p)) && !bodyguards::isBodyguard(p);
}
Ped driverOf(const Vehicle& v) { return VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1); }

// A line under the bar at the top, for a few seconds.
bool g_leaving = false;  // the plugin is being unloaded
std::string g_said;
double g_saidUntil = 0;
void say(const std::string& s, double seconds) { g_said = s; g_saidUntil = util::now() + seconds; }
void drawSaid(double now) {
    if (now >= g_saidUntil || ui::hidden()) return;
    const float w = ui::textWidth(g_said, 0.019f) + ui::PX(32.f), h = ui::PY(34.f), y = ui::PY(62.f);
    ui::rect(0.5f - w / 2, y, w, h, kDark);
    ui::text(g_said, 0.5f, y + h / 2, 0.019f, kText, 1);
}

// The pad or the keyboard, with what was pressed since the last frame. Nothing while the menu is open.
struct Hands { int now = 0, was = 0; float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0; bool hit(int b) const { return (now & b) == b && (was & b) != b; } };
Hands g_hands;
constexpr int kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kA = 0x1000, kB = 0x2000;
float stick(SHORT v) { const float f = std::clamp(float(v) / 32767.f, -1.f, 1.f); return std::fabs(f) < 0.12f ? 0.f : f; }
void readHands() {
    const int was = g_hands.now;
    g_hands = Hands{};
    g_hands.was = was;
    if (ui::isOpen() || ui::textInputActive()) { g_hands.now = g_hands.was = 0xFFFF; return; }  // a button still held from the menu isn't a press
    util::Pad p{};
    if (util::padState(&p)) {
        g_hands.now = p.buttons;
        g_hands.lx = stick(p.lx); g_hands.ly = stick(p.ly); g_hands.rx = stick(p.rx); g_hands.ry = stick(p.ry);
        g_hands.lt = p.leftTrigger > 20 ? p.leftTrigger / 255.f : 0.f; g_hands.rt = p.rightTrigger > 20 ? p.rightTrigger / 255.f : 0.f;
    }
}
float keys(int minus, int plus) { return ui::isOpen() || ui::textInputActive() ? 0.f : (ui::keyDown(plus) ? 1.f : 0.f) - (ui::keyDown(minus) ? 1.f : 0.f); }
}  // namespace

#include "ported_chaos_hated.inl"
#include "ported_chaos_crash.inl"
#include "ported_chaos_races.inl"
#include "ported_chaos_cars.inl"
#include "ported_chaos_cams.inl"

namespace {
bool g_rows = false;
bool g_there = false;  // our features have been in the world at least once
void rows() {
    const int at = page("Game Modes");
    if (g_rows || at < 0) return;
    g_rows = true;
    ui::get(at).link("Whole City Hates You", hated::build(), "Everyone around you comes after you, drivers too. Last as long as you can.")
        .link("Get Hit by Cars", crash::build(), "Let traffic hit you and fly as far as you can, for points.")
        .toggle("Fair Races", &races::g_want, "Rivals in the game's own races don't speed up when you lead or wait when you're behind.", [] { races::set(races::g_want); });
    const int cars = page("Traffic & Peds");
    ui::get(cars >= 0 ? cars : at).link("Take Over Cars", hacks::build(), "Stall cars near you, set off alarms, make them swerve, or drive one from afar.");
}
}  // namespace

void off();
void install() {
    util::onPluginUnload([] { g_leaving = true; if (g_there) off(); });
    rows();
    if (!g_rows) util::log("chaos: no Game Modes page yet, its rows come with the first frame");
}
void tick(double now) {
    if (!g_rows) { rows(); if (g_rows) ui::refresh(); }
    static double s_last = 0;
    const float dt = float(std::clamp(now - s_last, 0.0, 0.1));
    s_last = now;
    const bool busy = hated::any() || crash::any() || hacks::any() || cams::any() || races::g_on || races::g_want;
    if (!busy) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    g_there = true;
    readHands();
    hated::tick(now, dt, me);
    crash::tick(now, dt, me);
    races::tick(now);
    cams::find(now);
    hacks::tick(now, dt, me);
    drawSaid(now);
}
void off() {
    hated::stop(nullptr);
    crash::stop(nullptr, false);  // God Mode and No Ragdoll went off with everything else: they stay off
    races::g_want = false;
    races::set(false);
    hacks::off();
    cams::off();
    g_saidUntil = 0;
}

}  // namespace nocat::ported_chaos
