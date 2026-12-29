// People on the street: a full street, a fair fight, wounds that matter, aiming at anyone, the named explosion list. The parts are in the
// ported_people_*.inl files beside this one. Licence texts: licenses/ported/people.txt.
//   Pedestrian Density: Busy, Packed   Packed City, vicehook, Ethan Aldrich (0x000NULL), de5628c (MIT)      ported_people_crowd.inl
//   Fair Self-Defense                  police-reactivity-overhaul, mysticpyxel, 5b1485c (MIT)               ported_people_fair.inl
//   Real Wounds                        vise-realistic-guns (Headshot Lethal 0.5.2), weicongx, b7201d1 (MIT) ported_people_wounds.inl
//   Aim at Anyone                      Kerosene #499, maqrashi, 7bfde66 (MIT)                               below
//   Explosion Type, damage and size    Explosion Lab, vicehook, Ethan Aldrich (0x000NULL), e781994 (MIT)    below
//   Explosion Type, names              VISE menu, letilav0, cc9230f (MIT)                                   below
// In src/: the Pedestrian Density and Explosion Type rows themselves (world.cpp, weapons.cpp).
#include "kerosene.h"
#include "engine.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people, 1 vehicles
namespace world {  // in src/
int nocatCrowd();    // Pedestrian Density: 0 the game's own or fewer, 1 Busy, 2 Packed
bool nocatTraffic();  // Traffic Density isn't below Normal
}
namespace nocat::ported { bool* quiet(); }  // No Crime Reports
namespace nocat::modes {                    // ported_modes.cpp
const char* current();
bool loading();
void gone(Entity e);
float rnd(float lo, float hi);
}

namespace nocat::ported_people {
namespace {
using nocat::modes::rnd;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
bool dead(const Ped& p) { return engine::ped::isKilled(toHandle(p)); }
bool inCar(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
bool cop(const Ped& p) { return yes(vh::invoke<BOOL>(0xCC532654BF7AE433ull, p)); }  // IS_PED_A_COP
bool stranger(const Ped& p) {  // someone on the street: not you, the two leads, your guards, an animal or anyone of the story
    return game::exists(p) && !(p == game::me()) && !(p == game::basePed()) && game::leadOf(p) < 0 && game::leadOfModel(game::modelOf(p)) < 0 && !bodyguards::isBodyguard(p) &&
           yes(PED::IS_PED_HUMAN(p)) && !yes(PED::IS_PED_A_PLAYER(p)) && game::streetEntity(p);
}
bool storyTime() { return weatherfix::missionNow() != 0 || nocat::modes::current(); }  // a mission, or one of our game modes; not sure counts as a mission
struct Near { Ped p; float d; };
std::vector<Near> around(float radius) {  // everybody loaded, the dead too, nearest first
    static Entity s_all[1024];
    std::vector<Near> out;
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    const int n = std::clamp(nocatAll(0, s_all, int(std::size(s_all))), 0, int(std::size(s_all)));
    for (int i = 0; i < n; ++i) {
        if (s_all[i] == me || !game::exists(s_all[i])) continue;
        const float d = game::dist(game::coords(s_all[i]), at);
        if (d < radius) out.push_back({s_all[i], d});
    }
    std::sort(out.begin(), out.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    return out;
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
ui::Item* rowOf(const char* page, const char* label) {
    if (const int m = pageOf(page); m >= 0) for (ui::Item& i : ui::get(m).items) if (i.label == label) return &i;
    return nullptr;
}
bool rowOn(const char* label, bool*& at, bool& looked) {  // a switch of another file's, on whatever page, looked up once
    if (!looked) {
        looked = true;
        for (int m = 0; m < ui::menuCount() && !at; ++m) for (const ui::Item& i : ui::get(m).items) if (i.b && i.label == label) at = i.b;
        if (!at) util::log("ported_people: no row %s", label);
    }
    return at && *at;
}
#include "ported_people_crowd.inl"
#include "ported_people_fair.inl"
#include "ported_people_wounds.inl"

// ---- Aim at Anyone: four flags on you, as Menyoo sets them for aiming. Nothing is set on anyone else. Each goes back to what it was. ----
struct AimFlag { int flag; bool want, was, ours; };
AimFlag g_aimFlags[] = {{33, true, false, false}, {9, true, false, false}, {8, false, false, false}, {331, false, false, false}};  // CanAttackFriendly, AllowLockonToFriendlyPlayers, DisableLockonToRandomPeds, BlockLockOnToAmbientPeds
bool g_aim = false;
Ped g_aimer;
void aimBack() {
    for (AimFlag& f : g_aimFlags) {
        if (f.ours && game::exists(g_aimer)) PED::SET_PED_CONFIG_FLAG(g_aimer, f.flag, f.was ? TRUE : FALSE);
        f.ours = false;
    }
    g_aimer = Ped{};
}
void aimTick(const Ped& me) {
    if (g_aimer.valid() && (!g_aim || !(g_aimer == me))) aimBack();
    if (!g_aim) return;
    for (AimFlag& f : g_aimFlags) {  // every tick: the game sets some of them itself
        const bool is = yes(PED::GET_PED_CONFIG_FLAG(me, f.flag));
        if (is == f.want) continue;
        if (!f.ours) f.was = is;
        f.ours = true;
        PED::SET_PED_CONFIG_FLAG(me, f.flag, f.want ? TRUE : FALSE);
        g_aimer = me;
    }
}

// ---- Explosion Type: damage in the middle and radius in metres from the game's explosion.zmt, names from the game's own list of them ----
struct Blast { const char* name; float damage, size; };
constexpr Blast kBlasts[] = {
    {"Grenade", 200, 6}, {"Sticky Bomb", 200, 3}, {"Molotov", 30, 2}, {"Strong Molotov", 60, 6}, {"High Octane", 50, 5}, {"Car", 600, 7},                                // 0
    {"Plane", 750, 9}, {"Petrol Pump", 750, 8.5f}, {"Steam Jet", 0.03f, 3}, {"Flame Jet", 100, 1.5f}, {"Water Hydrant", 0, 3}, {"Boat", 600, 7},                         // 6
    {"Bullet", 200, 2}, {"Smoke Grenade", 0.15f, 3}, {"Tear Gas", 0.15f, 3}, {"Gas Canister", 150, 3}, {"Extinguisher", 75, 1.5f}, {"Train", 750, 9},               // 12
    {"Flame Burst", 30, 2.5f}, {"Vehicle Bullet", 200, 2}, {"Bird Droppings", 0, 1}, {"Firework", 50, 3}, {"Torpedo", 500, 5}, {"Deep Torpedo", 500, 5},           // 18
    {"Lantern", 50, 3}, {"Dynamite", 500, 6}, {"Dynamite Stack", 500, 9}, {"Wild Dynamite", 750, 7.5f}, {"Air Tank", 50, 2}, {"Placed Dynamite", 500, 6},            // 24
    {"Fire Arrow", 0, 0.5f}, {"Dynamite Arrow", 480, 6}, {"Phosphorus Bullet", 200, 2}, {"Lightning Strike", 500, 5}, {"Tracking Arrow", 0, 0.5f}, {"Motorbike", 500, 4},  // 30
    {"Gas Canister Jet", 100, 0.5f}, {"Flare", 0, 1}, {"Rocket", 500, 7}, {"Tanker", 500, 10}, {"Tank Shell", 3000, 5}, {"Small Canister", 500, 1.5f},               // 36
    {"Medium Canister", 500, 4.5f}, {"Large Canister", 750, 10}, {"Petrol Can", 250, 6}, {"Truck", 600, 6}, {"Foam", 0, 1.5f}, {"Powder", 0, 1.5f},  // 42
    {"Water Spray", 0, 1.5f}, {nullptr, 0, 1}, {nullptr, 300, 6}, {nullptr, 750, 9}, {"Air Jet", 0.03f, 1.5f}, {"Flashbang", 0.5f, 15},                           // 48
    {"Proximity Mine", 500, 3}, {"Gas Barrel", 200, 7.5f}, {"Helicopter", 500, 7.5f}, {"Car Engine", 0, 0.5f}, {"Breaching Charge", 125, 1}, {nullptr, 30, 2},           // 54
    {nullptr, 25, 1}, {"Electric Car", 600, 7}, {nullptr, 0, 3}, {"Low Water Hydrant", 0, 3}, {nullptr, 150, 3}, {nullptr, 75, 1.5f},                                    // 60
    {nullptr, 30, 1.25f}, {nullptr, 0, 1.5f}};                                                                                                                           // 66
static_assert(std::size(kBlasts) == 68, "the game has 68, 0 to 67");

template <class F> void beside(const char* page, const char* label, F&& rows) {  // new rows right under one that's there
    const int m = pageOf(page);
    if (m < 0) return util::log("ported_people: no page %s", page);
    auto& it = ui::get(m).items;
    const size_t from = it.size();
    rows(ui::get(m));
    const size_t at = size_t(std::find_if(it.begin(), it.begin() + long(from), [&](const ui::Item& i) { return i.label == label; }) - it.begin());
    if (at + 1 < from) std::rotate(it.begin() + long(at) + 1, it.begin() + long(from), it.end());
    else if (at == from) util::log("ported_people: no row %s on %s", label, page);
}
// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGo() {
    crowd::clear();
    fair::stop();
    wounds::stop();
    aimBack();
}
}  // namespace

std::vector<std::string> explosionNames() {  // weapons.cpp: the options of Explosion Type, in the game's own order
    std::vector<std::string> out;
    for (size_t i = 0; i < std::size(kBlasts); ++i) out.push_back(kBlasts[i].name ? std::string(kBlasts[i].name) : util::fmt("Type %d", int(i)));
    return out;
}
void explosionPicked() {  // weapons.cpp: the row's text tells what the picked one does
    for (int m = 0; m < ui::menuCount(); ++m)
        for (ui::Item& i : ui::get(m).items) {
            if (i.label != "Explosion Type" || i.type != ui::Type::List || !i.i || i.opts.size() != std::size(kBlasts)) continue;
            const Blast& b = kBlasts[std::clamp(*i.i, 0, int(std::size(kBlasts)) - 1)];
            const std::string hurts = b.damage < 1.f ? std::string("No damage") : util::fmt("%g damage", double(b.damage));
            i.desc = util::fmt("With Impact Effect on Explosive. This one: %s, reaches %g m.", hurts.c_str(), double(b.size));
        }
}

void install() {
    util::onPluginUnload(&letGo);
    explosionPicked();
    const auto works = [](bool* on, const char* row) {
        if (*on && weatherfix::missionNow() < 0) *on = false, util::notify("%s doesn't work in this game version", row);
    };
    beside("Wanted Level", "Police Ignore You", [&](ui::Menu& m) {
        m.toggle("Fair Self-Defense", &fair::g_on, "No star when someone attacks you first. Hurt a bystander or police and it ends.", [works] { works(&fair::g_on, "Fair Self-Defense"); });
    });
    beside("Gun Extras", "Knock Out Who", [&](ui::Menu& m) {
        m.toggle("Real Wounds", &wounds::g_on, "Your headshots kill, chest hits bleed out, and hurt people limp and back off. Pauses in missions and with Knock Out, Don't Kill.",
                 [works] { works(&wounds::g_on, "Real Wounds"); });
    });
    beside("Weapons", "Hide Carried Guns", [](ui::Menu& m) {
        m.toggle("Aim at Anyone", &g_aim, "You can aim at friends and story characters too, and lock on to them.");
    });
}

void tick(double now) {
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    crowd::tick(now, me);
    fair::tick(now, me);
    wounds::tick(now, me);
    aimTick(me);
}

void off() {  // Pedestrian Density goes back to Normal in world.cpp
    fair::g_on = wounds::g_on = g_aim = false;
    letGo();
}

}  // namespace nocat::ported_people
