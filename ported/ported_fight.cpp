// Fighting, seeing and getting about: rows ported from open pull requests of Kerosene (https://github.com/ACDevkit/Kerosene) by maqrashi, MIT,
// Copyright (c) 2026 ACDevkit and the Kerosene contributors. Licence texts: licenses/ported/fight.txt.
//   Hit Markers, Bullet Tracers                                         #500, 19bd521   ported_fight_shots.inl
//   Teleport to Objective, Objective Marker                             #527, a651745   ported_fight_shots.inl
//   Who Can See You                                                     #508, 7f5058c   ported_fight_shots.inl
//   Take Screenshot                                                     src/shots.cpp, b811081 (ACDevkit)   ported_fight_shots.inl
//   Damage Types                                                        #509, 25ba0c8   ported_fight_body.inl
//   Unflinchable, No Melee Knockout, Never Lose Hat, Stealth Stance     #511, 1934200   ported_fight_body.inl
//   Your Melee Damage, Explosive Melee                                  #498, cdd613a   ported_fight_body.inl
//   Go to Partner, Partner Can't Die                                    #510, a33a3b7   ported_fight_body.inl
//   Focus When Aiming                                                   #513, 1f1ced3   ported_fight_body.inl
//   Hide Carried Guns, No Auto-Holster                                  #499, acc1d0a   ported_fight_guns.inl
//   Hold to Keep Firing, Fast Reloads                                   #497, bde83fd   ported_fight_guns.inl
//   No Speed Limit                                                      #480, 0738e67   ported_fight_world.inl, ported_fight_push.inl
//   Eject Nearby Drivers, Restrain Nearest, People's Walk Speed         #516, f6a12ac   ported_fight_world.inl
//   Police Delay                                                        #518, 4051e67   ported_fight_world.inl
//   Extinguish Nearby Fires, Freeze Map Fog                             #526, 711b38d   ported_fight_world.inl
//   Clear Waypoint                                                      #521, 2905a42   below
// Which flags, numbers and steps several of them use comes from menyoo-dx12 4.3.1 (https://github.com/joeplenty/menyoo-dx12), MIT, Copyright (c)
// 2026 joeplenty: the objective, damage types, the flags on you, explosive melee, restraining, the police delay, the fires.
// Max Wanted Level (#515, d864377) and Speedometer Size (#487, b9c0b57) are in src/.
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include "ported_fight_push.inl"

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 people, 1 vehicles
namespace visuals { bool ownBlip(int blip); }              // visuals.cpp (in src/): one of Game Minimap Blips' own
namespace nocat { void line(float x0, float y0, float x1, float y1, float pixels, uint32_t rgba); }  // aimcam.cpp

namespace nocat::ported_fight {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 velocityOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }
bool inCar(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
bool guarded(const Ped& p) { return bodyguards::isBodyguard(p); }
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
struct Code { uint32_t at; uint8_t bytes[8]; };
template <size_t K> bool codeIs(const Code (&code)[K], const char* row) {  // the instructions a place in the game's image was read from are still there
    for (const Code& c : code) {
        uint8_t now[8];
        if (base() && peek(base() + c.at, now, sizeof now) && !memcmp(now, c.bytes, sizeof now)) continue;
        util::log("%s: off, the game's code at 0x%X isn't what's expected", row, c.at);
        return false;
    }
    return true;
}
struct Near { Ped p; float d; };
const std::vector<Near>& around(double now) {  // everybody loaded within 150 m, nearest first, looked up 5 times a second at most
    static std::vector<Near> s_people;
    static double s_at = -10;
    if (now - s_at < 0.2 && now >= s_at) return s_people;
    s_at = now;
    s_people.clear();
    static Entity s_all[1024];
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    const int n = std::min(nocatAll(0, s_all, int(std::size(s_all))), int(std::size(s_all)));
    for (int i = 0; i < n; ++i) {
        if (s_all[i] == me || !game::exists(s_all[i])) continue;
        const float d = game::dist(game::coords(s_all[i]), at);
        if (d < 150.f) s_people.push_back({s_all[i], d});
    }
    std::sort(s_people.begin(), s_people.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    return s_people;
}
Ped otherLead() {  // whichever of the two you aren't; as a model or an NPC you're still the lead you were
    constexpr uint32_t kJason = 0x072B3FF4, kLucia = 0xD058819F;
    const auto body = [](uint32_t who) { return PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(who)); };
    const int l = game::lead();
    const uint32_t you = l < 0 ? game::originalCharacter() : l ? kJason : kLucia;
    return you == kJason ? body(kLucia) : you == kLucia ? body(kJason) : Ped{};
}
#include "ported_fight_shots.inl"
#include "ported_fight_body.inl"
#include "ported_fight_guns.inl"
#include "ported_fight_world.inl"

// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGoRest() {
    meleeBack();
    flagsBack();
    partnerBack();
    focusBack();
    gunsBack();
    gunBack();
    releaseAll();
    paceBack();
    delayBack();
    fogBack();
    limitBack();
}
void letGo() {
    damageBack();
    letGoRest();
}
void clearWaypoint() {
    if (!yes(HUD::IS_WAYPOINT_ACTIVE())) return util::notify("There's no waypoint on the map");
    HUD::SET_WAYPOINT_OFF();
    util::notify("Waypoint cleared");
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
template <class F> void on(const char* page, F&& rows) {
    if (const int m = pageOf(page); m >= 0) rows(ui::get(m));
    else util::log("ported_fight: no page %s", page);
}
}  // namespace

// Super Punch's hit test (sandbox.cpp) calls these: a hit of yours landed on e, `at` is its middle, `gap` how far its near side is from you.
bool blastOn() { return g_blast; }
void meleeBlast(const Ped& me, const Entity& e, Vector3 from, Vector3 at, float gap, bool target, double now) {
    // The blast hurts what's around it too: right after one, only who you're fighting sets off the next.
    if (now - g_lastBlast < (target ? 0.3 : 1.5)) return;
    const uint64_t model = game::modelOf(e);
    const char body = wearlook::bodyOf(model);
    if (game::leadOfModel(model) >= 0 || body == 'k' || body == 'i' || guarded(e) || !blastProof(me, now)) return;  // your partner, a child: never
    const float k = std::min(1.f, (gap + 0.5f) / std::max(game::dist(at, from), 0.1f));  // a bus's middle can be 7 m away
    g_lastBlast = now;
    FIRE::ADD_EXPLOSION(v3(from.x + (at.x - from.x) * k, from.y + (at.y - from.y) * k, from.z + (at.z - from.z) * k), 2, 1.f, TRUE, FALSE, 0.5f);
}

void install() {
    util::onPluginUnload(&letGo);
    // pages first: making one can move the others
    const int shots = ui::create("Hits & Tracers", "nocat_hits"), goal = ui::create("Objective Marker", "nocat_objective"), types = ui::create("Damage Types", "nocat_damage"),
              limit = ui::create("No Speed Limit", "nocat_nolimit");
    ui::get(shots).toggle("Hit Markers", &g_hits, "A small cross in the middle of the screen when you hit someone. Red when they die.")
        .toggle("Headshot Label", &g_headshots, "With Hit Markers: says Headshot when one kills.")
        .list("Hit Marker Color", &g_hitColor, kColorNames, "The color of a hit that doesn't kill.")
        .toggle("Bullet Tracers", &g_trails, "A line shows where each of your shots went.")
        .list("Tracer Time", &g_trailTime, kTrailNames, "How long a line stays.")
        .list("Tracer Color", &g_trailColor, kColorNames, "The color of the lines.");
    ui::get(goal).toggle("Objective Marker", &g_goal, "A marker in the world where your mission's next goal is.")
        .toggle("Show Distance", &g_goalFar, "Shows how far away it is.")
        .toggle("Off-Screen Arrow", &g_goalEdge, "When the goal is behind you, the marker sits at the edge of the screen on that side.")
        .list("Marker Color", &g_goalColor, kColorNames, "The color of the marker.");
    ui::Menu& t = ui::get(types);
    t.real("Damage You Take", &g_take, 0.1f, 1.f, 0.1f, "%.1fx", "How much other people's hits hurt you. 1.0x is the normal game.", [] { g_nextDamage = 0; });
    for (ProofRow& p : g_proofs) t.toggle(p.row, &p.on, p.help, [] { g_nextDamage = 0; });
    t.toggle("No Fall Damage", &g_noFall, "Falls can't hurt you. Nothing else can either until a second after you land.");
    ui::get(limit).toggle("No Speed Limit", &g_noLimit, "Hold the gas all the way and your vehicle keeps gaining past its own top speed.", [] {
            if (g_noLimit && !haveSpeed()) g_noLimit = false, util::notify("No Speed Limit doesn't work in this game version");
        })
        .list("Extra Top Speed", &g_extra, kExtraNames, "On land and water: how far past its own top speed a vehicle may go.")
        .list("Extra Air Speed", &g_extraAir, kExtraNames, "The same for planes and helicopters.")
        .real("Speed Gain", &g_gain, 1.f, 50.f, 1.f, "%.0f m/s", "How much speed it gains each second. 3 m/s is about 11 km/h.");

    on("Visuals", [&](ui::Menu& m) {
        m.link("Hits & Tracers", shots, "Marks when you hit someone, and lines where your bullets go.")
            .link("Objective Marker", goal, "Shows where your mission's next goal is.")
            .toggle("Who Can See You", &g_seenCount, "Shows how many people can see you right now, and how many of them are police.")
            .toggle("Eyes Over People", &g_seenMarks, "An eye over everyone who can see you. Red for police.");
    });
    on("Teleport", [](ui::Menu& m) {
        m.action("Teleport to Objective", "Takes you to your mission's next goal on the map, with the car you drive.", [] { toGoal(); })
            .action("Clear Waypoint", "Takes your waypoint and its route off the map.", [] { clearWaypoint(); });
    });
    on("Health & Abilities", [&](ui::Menu& m) {
        const auto flags = [] { g_nextFlags = 0; };
        m.link("Damage Types", types, "Pick what can't hurt you: bullets, fire, blasts, falls and more.")
            .toggle("Unflinchable", &g_unflinch, "Hits and blasts don't make you stagger. They still hurt.", flags)
            .toggle("No Melee Knockout", &g_noKnockout, "Punches and kicks can't knock you out.", flags)
            .toggle("Focus When Aiming", &g_focus, "Focus starts by itself when you aim a gun, or when you shoot from a car.", [] {
                if (g_focus && !haveFocus()) g_focus = false, util::notify("Focus When Aiming doesn't work in this game version");
            });
    });
    on("Movement", [](ui::Menu& m) { m.toggle("Stealth Stance", &g_stealth, "You sneak all the time.", [] { g_nextFlags = 0; }); });
    on("Jason & Lucia", [](ui::Menu& m) {
        m.action("Go to Partner", "Takes you to the other one of the two, wherever they are.", [] { toPartner(); })
            .toggle("Partner Can't Die", &g_partnerSafe, "The other one of the two can't be hurt.", [] { g_nextPartner = 0; });
    });
    on("Super Punch", [](ui::Menu& m) {
        m.real("Your Melee Damage", &g_meleeBy, 1.f, 5.f, 0.1f, "%.1fx", "How hard your punches, kicks and melee weapons hit. 1.0x is the normal game.", [] {
                if (g_meleeBy > 1.f && !haveDealt()) g_meleeBy = 1.f, util::notify("Your Melee Damage doesn't work in this game version");
            })
            .toggle("Explosive Melee", &g_blast, "On foot, every hit you land sets off a small blast. It can't hurt you.", [] {
                if (g_blast && !haveProofs()) g_blast = false, util::notify("Explosive Melee doesn't work in this game version");
            });
    });
    on("Weapons", [](ui::Menu& m) {
        m.toggle("Hide Carried Guns", &g_hideGuns, "The guns on your back and in your holsters don't show. You still have them.", [] {
                if (g_hideGuns && !game::nativeOk(kShowSpot)) g_hideGuns = false, util::notify("Hide Carried Guns doesn't work in this game version");
            })
            .toggle("No Auto-Holster", &g_keepOut, "Your weapon stays in your hands instead of being put away by itself.", [] { g_nextFlags = 0; });
    });
    on("Gun Extras", [](ui::Menu& m) {
        m.toggle("Hold to Keep Firing", &g_holdFire, "Pistols, shotguns and other single-shot guns keep firing while you hold the trigger. Enemies with the same gun get it too.", [] {
                if (g_holdFire && !base()) g_holdFire = false, util::notify("Hold to Keep Firing doesn't work in this game version");
            })
            .toggle("Fast Reloads", &g_fast, "The game doesn't slow your reloads down any more.", [] { g_nextFlags = 0; });
    });
    on("Performance", [&](ui::Menu& m) { m.link("No Speed Limit", limit, "Vehicles that keep gaining past their own top speed."); });
    on("Crowd & Battles", [](ui::Menu& m) {
        m.integer("Eject Reach", &g_reach, 10, 60, 5, "%d m", "How far around you Eject Nearby Drivers reaches.")
            .action("Eject Nearby Drivers", "Every driver around you gets out.", [] { ejectNow(); })
            .action("Restrain Nearest", "The nearest person puts their hands up, is handcuffed and can't move.", [] { restrainNow(); })
            .action("Free Restrained", "Lets everyone you restrained go.", [] { freeNow(); })
            .real("People's Walk Speed", &g_pace, 0.5f, 3.f, 0.1f, "%.1fx", "How fast people around you move. 1.0x is the normal game.", [] { g_nextPace = 0; });
    });
    on("Wanted Level", [](ui::Menu& m) {
        m.list("Police Delay", &g_delay, kDelayNames, "How long somebody who saw a crime takes to report it. Police who see it themselves don't wait.", [] {
            g_nextDelay = 0;
            if (g_delay && !delayReady()) g_delay = 0, util::notify("Police Delay doesn't work in this game version");
        });
    });
    on("Clear Area", [](ui::Menu& m) {
        m.action("Extinguish Nearby Fires", "Puts out every fire within 50 metres: on the ground, on people, on cars and on you.", [] {
            const int n = putOutFires();
            if (n < 0) util::notify("Extinguish Nearby Fires doesn't work in this game version");
            else util::notify("Fires put out");
        });
    });
    on("World", [](ui::Menu& m) {
        m.toggle("Freeze Map Fog", &g_holdFog, "The map doesn't uncover where you go. Turn it off before you use Reveal Map.", [] { g_nextFog = 0; }).noSave();  // never on by itself
    });
    on("Recording & Capture", [](ui::Menu& m) {
        m.action("Take Screenshot", "Saves a picture without the menu, in the screenshots folder. Put it on a button in Key Bindings to use it any time.", [] { takeShot(); });
    });
}

void tick(double now) {
    if (!g_shots.empty()) screenshotTick();
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    shotsTick(now, me);
    if (g_goal) drawGoal(me);
    seenTick(now, me);
    damageTick(now, me);
    meleeTick(now, me);
    flagsTick(now, me);
    partnerTick(now);
    focusTick(now, me);
    hideTick(now, me);
    holdTick(now, me);
    paceTick(now, me);
    delayTick(now);
    fogTick(now);
    speedTick();
}

void off() {
    g_hits = g_trails = g_goal = g_seenCount = g_seenMarks = g_noFall = g_blast = g_partnerSafe = g_focus = g_hideGuns = g_holdFire = g_holdFog = g_noLimit = false;
    g_unflinch = g_noKnockout = g_keepHat = g_stealth = g_keepOut = g_fast = false;
    for (ProofRow& p : g_proofs) p.on = false;
    g_take = g_meleeBy = g_pace = 1.f;
    g_delay = 0;
    g_targets.clear();
    g_trail.clear();
    damageBack(true);
    letGoRest();
}

}  // namespace nocat::ported_fight
