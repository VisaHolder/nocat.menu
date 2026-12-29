// You, your weapons, moving, teleports and the look of the world. The copied parts are in the ported_play_*.inl files beside this one.
//   Super Strength, Heavy Body, Unbreakable Grab, 3D Boxes, Fireworks, Orbital Strike, Launch Everything Up
//                              Riptide, ACDevkit and Kerosene contributors, 985b8b1 (MIT)
//   Rapid Fire, Swim Speed     Skyline-Menu, IamN4m3l3ss, fe69f30 (MIT)
//   Map Click Teleport                     VINCO 0.10.0, Ethan Aldrich, 1c4a195 (MIT at that commit)
//   Quick Spot                 GTA-6-quick-teleport, shapowed, 67ea024 (MIT)
//   Hotel Fast Travel          Sprint Indoors & Hotel Fast Travel, its contributors, d3be21a (MIT)
//   Drops                      SunBurn, itsKARMA, 3f4d22c (MIT)
//   Auto Loot                  auto-loot, Sloppy, 14f88b6 (MIT)
//   Damage Taken               VI-DamageReceivedModifier, Senescento, 0bd0f54 (MIT)
//   No Police Helicopters      gta6-no-heli-3stars, jsmx35-art, bf2261c (MIT)
//   Clear Water                clear-water, nilszh, aee6484 (MIT)
//   Longer Sunsets             Sundial, JGtm, c82f4fe (MIT)
//   Street Names               street-names, the Street Names authors, da8ae1b (MIT)
//   Nap                        x3QoL, Alexr03, 4264a2b (MIT)
//   Perfect Pelts              HuntPristine, ztkedou, 31f3720 (MIT)
// The licences are in licenses/ported/play.txt.
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

extern HMODULE g_module;  // main.cpp
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people, 1 vehicles
namespace nocat {
bool loaded(const engine::Handle& h);
bool bone(const engine::Handle& h, int tag, const engine::Vec3& origin, engine::Vec3* out);
void line(float x0, float y0, float x1, float y1, float pixels, uint32_t rgba);  // aimcam.cpp
}  // namespace nocat

namespace nocat::ported_pins { bool ourStop(const Vector3& at); }  // a waypoint our own tour or route set
namespace nocat::ported_play {
namespace game {
using namespace ::game;
Vector3 bone(const Entity& p, int tag) {  // 0, 0, 0: not there. Someone far away has no body yet, and the game faults when asked for its bones
    if (p == ::game::me()) return PED::GET_PED_BONE_COORDS(p, tag, ::game::vec(0, 0, 0));
    static Entity s_ped;
    static uint64_t s_at = 0;
    static bool s_ok = false;
    static engine::Vec3 s_from;
    const engine::Handle h = toHandle(p);
    const uint64_t now = GetTickCount64();
    if (!(s_ped == p) || s_at != now) {
        s_ped = p;
        s_at = now;
        s_ok = ::game::exists(p) && nocat::loaded(h);
        if (s_ok) s_from = engine::entity::position(h);
    }
    engine::Vec3 out;
    if (!s_ok || !nocat::bone(h, tag, s_from, &out)) return ::game::vec(0, 0, 0);
    return ::game::vec(out.x, out.y, out.z);
}
bool rayHit(Vector3 from, Vector3 to, int flags, const Entity& ignore, Entity* hit, Vector3* at, Vector3* normal) {
    const int id = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, flags, ignore, 7);
    alignas(16) uint64_t yes[2] = {}, end[2] = {}, nrm[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, id, yes, end, nrm, ent, FALSE) != 2 || !(yes[0] & 0xFF)) return false;
    if (hit) memcpy(hit, ent, sizeof *hit);
    if (at) memcpy(at, end, sizeof *at);
    if (normal) memcpy(normal, nrm, sizeof *normal);
    return true;
}
std::vector<Ped> pedsNear(const Ped&, int n) { return ::game::nearbyPeds(8.f, n); }
}  // namespace game
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 plus(const Vector3& a, const Vector3& dir, float m) { return v3(a.x + dir.x * m, a.y + dir.y * m, a.z + dir.z * m); }
Vector3 velocityOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }
bool inCar(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
bool guarded(const Ped& p) { return bodyguards::isBodyguard(p); }
bool fair(const Entity& e) { return game::exists(e) && !(e == game::me()) && !(e == game::vehicle()) && !guarded(e); }
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        uint32_t pe = 0, stamp = 0;
        return g && peek(g + 0x3C, &pe, 4) && pe < 0x1000 && peek(g + pe + 8, &stamp, 4) && stamp == KEROSENE_GAME_BUILD ? g : uintptr_t(0);
    }();
    return b;
}
struct HookFns {  // what only newer ViceHooks have: null where it hasn't
    BOOL (*varGet)(uint32_t, float*) = nullptr;
    BOOL (*varSet)(uint32_t, float) = nullptr;
    void (*varClear)(uint32_t) = nullptr;
    BOOL (*watch)(uint64_t, void (*)(uint64_t, const uint64_t*, int, const uint64_t*)) = nullptr;
    int (*hook)(HMODULE, void*, void*, void**, const void*, int) = nullptr;
    BOOL (*unhook)(int) = nullptr;
};
const HookFns& hookFns() {
    static const HookFns k = [] {
        HookFns f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
            get(f.varGet, "timecycleVarGet");
            get(f.varSet, "timecycleVarSet");
            get(f.varClear, "timecycleVarClear");
            get(f.watch, "nativeWatch");
            get(f.hook, "hookInstall");
            get(f.unhook, "hookRemove");
        }
        return f;
    }();
    return k;
}
#include "ported_play_strength.inl"
#include "ported_play_boxes.inl"
#include "ported_play_show.inl"
#include "ported_play_moves.inl"
#include "ported_play_world.inl"

int g_level = 1;
void strengthTick() {
    static uint64_t s_until = 0;
    const uint64_t now = GetTickCount64();
    if (g_strength || strength::options().heavy || strength::busy()) s_until = now + 2000;  // a little longer: it undoes itself
    if (now >= s_until) return;
    mods::State s;
    s.on[mods::kStrength] = g_strength;
    s.level[mods::kStrength] = std::clamp(g_level, 0, 2);
    strength::tick(s, now);
}
// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGo() {
    heliOut();
    peltsOut();
    waterLet();
    sunLet();
    strength::stop();
    grab::stop();
    if (g_nap != Nap::None) fadeBack(), g_nap = Nap::None;
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
template <class F> void on(const char* page, F&& rows) {
    if (const int m = pageOf(page); m >= 0) rows(ui::get(m));
    else util::log("ported_play: no page %s", page);
}
template <size_t K> std::vector<std::string> namesOf(const Item (&v)[K]) { std::vector<std::string> n; for (const Item& i : v) n.push_back(i.name); return n; }
}  // namespace

void install() {
    util::onPluginUnload(&letGo);  // the game mustn't be left calling into a plugin that's gone
    // pages first: making one can move the others
    const int power = ui::create("Super Strength", "nocat_strength"), boxes = ui::create("3D Boxes", "nocat_boxes"), hurt = ui::create("Damage Taken", "nocat_hurt"),
              drops = ui::create("Treasure Drops", "nocat_drops"), spot = ui::create("Quick Spot", "nocat_spot"), street = ui::create("Street Names", "nocat_streets");
    strength::Options& o = strength::options();
    ui::get(power).toggle("Super Strength", &g_strength, "Your punches and kicks send people, cars and objects flying. Turn Super Punch off if you use this.")
        .list("Strength", &g_level, {"Strong", "Super", "Monster"}, "How far everything flies.")
        .toggle("Throw People", &o.throwPeople, "People you hit fly away.")
        .toggle("Throw Cars", &o.throwCars, "Cars you hit fly away.")
        .toggle("Throw Objects", &o.throwObjects, "Loose things you hit fly away.")
        .toggle("Push Parked Cars", &o.pushCars, "Walk into a parked car and it slides away.")
        .toggle("Dents", &o.dents, "Cars dent where you hit them.")
        .toggle("Blood", &o.blood, "People you hit bleed.")
        .toggle("Punches Can Kill", &o.punchesKill, "Off: a hit hurts badly but nobody dies from it.")
        .toggle("Burst Heads", &o.headBursts, "On Monster, a punch in the face bursts the head.")
        .toggle("Burst Arms and Legs", &o.limbBursts, "On Monster, some hits burst an arm or a leg.")
        .toggle("No Guns Up Close", &o.noDisarms, "People right next to you put their gun away and fight with their fists.")
        .toggle("Your Hits Never Hurt You", &o.ownHitGuard, "You can't be knocked down by your own punches.")
        .integer("Punches to Blow Up a Car", &o.hitsToExplode, 0, 20, 1, "%d", "How many hits a car takes before it explodes. 0 is never.")
        .integer("Force on People", &o.pedForcePct, 25, 300, 25, "%d%%", "How hard people are thrown.")
        .integer("Force on Cars", &o.carForcePct, 25, 300, 25, "%d%%", "How hard cars and objects are thrown.")
        .integer("Spin", &o.spinPct, 0, 300, 25, "%d%%", "How much people turn in the air.")
        .integer("Dent Size", &o.dentPct, 25, 300, 25, "%d%%", "How deep the dents are.");
    ui::Menu& b = ui::get(boxes);
    hitbox::rows(b);
    ui::get(hurt).toggle("Damage Taken", &g_hurt, "Every hit on you hurts more, by the amounts below. +0% is the normal game.")
        .integer("Gunshots", &g_hurtPct[kGunshot], 0, 1000, 25, "+%d%%", "Extra damage from bullets.")
        .integer("Punches and Blades", &g_hurtPct[kMelee], 0, 1000, 25, "+%d%%", "Extra damage in a fist or knife fight.")
        .integer("Vehicles", &g_hurtPct[kVehicle], 0, 1000, 25, "+%d%%", "Extra damage when a car hits you.")
        .integer("Explosions", &g_hurtPct[kExplosion], 0, 1000, 25, "+%d%%", "Extra damage from blasts.")
        .integer("Fire", &g_hurtPct[kFire], 0, 1000, 25, "+%d%%", "Extra damage while you burn.")
        .integer("Falls", &g_hurtPct[kFall], 0, 1000, 25, "+%d%%", "Extra damage from falling.")
        .integer("Armor", &g_hurtArmour, 0, 1000, 25, "+%d%%", "Your armor breaks faster.")
        .toggle("Extra Damage Can Kill", &g_hurtKills, "Off: the extra damage always leaves you a little health.");
    ui::get(drops).list("Cash and Gems", &g_cashItem, namesOf(kCashItems), "Pick one with Left and Right, then press {A} to put it on the ground in front of you.").onEnter([] { drop(kCashItems[g_cashItem]); })
        .noSave()
        .list("Gold", &g_goldItem, namesOf(kGoldItems), "Pick one with Left and Right, then press {A} to put it on the ground in front of you.").onEnter([] { drop(kGoldItems[g_goldItem]); })
        .noSave()
        .action("One of Each", "Puts down every kind of cash, gem and gold.", [] {
            jobs::post("Dropping", [] {
                for (const Item& i : kCashItems) dropNow(i), WAIT(60);
                for (const Item& i : kGoldItems) dropNow(i), WAIT(60);
            });
        })
        .action("Remove Drops", "Takes away what you put down and didn't pick up.", [] { util::notify("%d removed", dropsGone()); });
    ui::get(spot).action("Go to Quick Spot", "Takes you to your quick spot, with the car you drive. Put this row on two buttons in Key Bindings.", [] { spotGo(); })
        .action("Save Quick Spot", "Saves where you are and which way you face. There is one quick spot.", [] { spotSave(); })
        .toggle("Repair on Arrival", &g_spotFix, "Your car arrives repaired.");
    ui::get(street).toggle("Street Names", &g_street, "Shows the street you're on in the corner when you get in a car. D-pad Down shows it again.")
        .toggle("After Every Turn", &g_streetTurn, "Also shows it when you turn into another street.")
        .toggle("Waypoint's Street", &g_streetWay, "Also shows the street your waypoint is on.");

    on("Player", [&](ui::Menu& m) { m.link("Super Strength", power, "Punches that throw people and cars."); });
    on("Player Extras", [&](ui::Menu& m) {
        m.toggle("Heavy Body", &strength::options().heavy, "Cars and blasts that hit you barely move you.")
            .integer("Body Weight", &strength::options().weight, 2, 20, 1, "%dx", "How many times heavier you are with Heavy Body.")
            .toggle("Unbreakable Grab", &g_grab, "Hold the grab button behind someone with empty hands: they can't get out until you let go.")
            .toggle("Auto Loot", &g_loot, "Step over someone who's down and you take what they carry, with no animation.")
            .toggle("Perfect Pelts", &g_pelts, "Animals you hunt keep a perfect pelt, however you shot them.");
    });
    on("Health & Abilities", [&](ui::Menu& m) { m.link("Damage Taken", hurt, "Make hits on you hurt more, by what hit you."); });
    on("Movement", [](ui::Menu& m) {
        m.real("Swim Speed", &g_swim, 1.f, 5.f, 0.5f, "%.1fx", "Swim faster, on top of the water and under it. 1.0x is normal.").exp();
    });
    on("Gun Extras", [](ui::Menu& m) {
        m.toggle("Rapid Fire", &g_rapid, "Hold fire and your gun shoots much faster, on foot and in a vehicle. For pistols, rifles and machine guns.")
            .integer("Rapid Fire Speed", &g_rapidRate, 5, 60, 5, "%d a second", "Extra bullets a second.");
    });
    on("Teleport", [&](ui::Menu& m) {
        m.toggle("Map Click Teleport", &g_mapGo, "Set a waypoint on the map, close the map, and you're there.")
            .link("Quick Spot", spot, "One spot you save and go back to, car and all.")
            .toggle("Hotel Fast Travel", &g_hotels, "At the door of a hotel or your room there, D-pad Right takes you to the room or the lobby.");
    });
    on("Wanted Level", [](ui::Menu& m) {
        m.toggle("No Police Helicopters", &g_noHeli, "Police helicopters stay away until you have enough stars.")
            .integer("Helicopters From", &g_heliFrom, 2, 6, 1, "%d stars", "With No Police Helicopters: how many stars bring them.");
    });
    on("Time & Screen", [](ui::Menu& m) {
        m.list("Longer Sunsets", &g_sunset, {"Off", "1.5x", "2x", "3x", "4x"}, "The evening, 18:00 to 21:00, goes by slower.")
            .noSave()
            .list("Nap", &g_napTo, {"To 07:00", "To 12:00", "To 19:00", "To 23:00"}, "Pick an hour with Left and Right, then press {A} to sleep until then.")
            .onEnter([] { napStart(); })
            .noSave();
    });
    on("Visions & Screen", [](ui::Menu& m) { m.list("Clear Water", &g_clear, {"Off", "Farther", "Very Far"}, "How far you see while diving."); });
    on("Visuals", [&](ui::Menu& m) {
        m.link("3D Boxes", boxes, "The real 3D boxes of people, cars and objects.").link("Street Names", street, "The street you're on, in the corner.");
    });
    on("Spawner", [&](ui::Menu& m) { m.link("Treasure Drops", drops, "Cash, gold and gems on the ground, to pick up."); });
    on("Sandbox", [](ui::Menu& m) {
        m.toggle("Fireworks", show::fireworks(), "Rockets go up in front of you, one after another.").noSave()
            .toggle("Firework Sparks", show::sparks(), "Adds coloured sparks to the fireworks.")
            .action("Orbital Strike", "A beam from the sky hits where you look. Put it on a button in Key Bindings to use it with the menu closed.", [] { show::strike(false); })
            .action("Orbital Strike at Waypoint", "A beam from the sky hits your waypoint.", [] { show::strike(true); })
            .action("Launch Everything Up", "People and cars within 40 metres fly into the air.", [] { show::launch(); });
    });
}

void tick(double now) {
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    strengthTick();
    grab::tick(now);
    show::tick(now);
    hitbox::tick(now);
    if (hitbox::active()) hitbox::draw();
    if (g_rapid) rapidTick(me, now);
    swimTick(me);
    mapTick(now);
    hotelTick(me, now);
    if (g_nap != Nap::None) napTick(me, now);
    waterTick(me, now);
    sunsetTick(now);
    streetTick(me, now);
    lootTick(me, now);
    hurtTick(me);
    heliTick(me);
    peltsTick();
}

void off() {
    g_strength = g_grab = g_rapid = g_mapGo = g_hotels = g_street = g_loot = g_hurt = g_noHeli = g_pelts = false;
    strength::options().heavy = false;
    *hitbox::on() = false;
    g_swim = 1.f;
    g_clear = g_sunset = 0;
    letGo();
    show::stop();
    hitbox::reset();
    dropsGone();
    g_offer = Offer{};
}

void cardIs(bool (*up)()) { g_cardUp = up; }  // ported_route.cpp: After Every Turn keeps quiet while the directions card is up
}  // namespace nocat::ported_play
