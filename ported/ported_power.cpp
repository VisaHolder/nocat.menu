// Gravity Gun, the picture (filters off, night vision), knocked out instead of killed, real meteors, shootouts. The copied parts are in the
// ported_power_*.inl files beside this one.
//   Gravity Gun                             VI-Trainer, IkBrian, 4663d1b (MIT)
//   Crush Cars on Impact                    GTA6-HL2-Mashup, its contributors, 247c296 (MIT)
//   Screen Filters                          vice-patch, Fernando F., 6cf791c (MIT)
//   Night Vision                            native-night-vision, thisfkngletters, e4c4fcd (MIT)
//   Knock Out, Don't Kill                   GTA6-Mods (always-non-lethal), wuruoye, 1192fa7 (MIT)
//   Meteor Shower, Strikes                  Riptide, ACDevkit and Kerosene contributors, 11677e4 (MIT)
//   Police Take Cover, Steady on Their Feet rushzel-qol, Rushzel, ca295fe (MIT)
//   Your Bullet Damage                      vise-lethal, weedude12, a79e961 (MIT)
// The licences are in licenses/ported/power.txt.
#include "kerosene.h"
#include "powershare.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sandbox {  // in src/
bool* nocatGravGun();
bool* nocatMeteor();
bool nocatHeld(const Entity& e);
}
namespace nocat {
bool loaded(const engine::Handle& h);  // aimcam.cpp
bool lead(const engine::Handle& h);
}  // namespace nocat

namespace nocat::modes { const char* current(); }  // the game mode that runs (ported_modes.cpp)
namespace nocat::ported_power {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
Vector3 v3(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 add(Vector3 a, Vector3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
Vector3 sub(Vector3 a, Vector3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
Vector3 mul(Vector3 a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
float dot(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(Vector3 a) { return std::sqrt(dot(a, a)); }
Vector3 unit(Vector3 a) { const float l = len(a); return l > 1e-4f ? mul(a, 1.f / l) : v3(0, 0, 1); }
Vector3 velocityOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }
template <class... A> void tryCall(uint64_t native, A... a) { if (game::nativeOk(native)) vh::invoke<void>(native, a...); }
bool inCar(const Ped& p) { return yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)); }
bool fair(const Entity& e) {  // not you, your ride, your bodyguards, or your own character while you're someone else
    return game::exists(e) && !(e == game::me()) && !(e == game::vehicle()) && !(e == game::basePed()) && !bodyguards::isBodyguard(e);
}
bool ray(Vector3 from, Vector3 to, int flags, const Entity& ignore, Entity* hit, Vector3* at) {
    const int id = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, flags, ignore, 7);
    alignas(16) uint64_t got[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, id, got, end, normal, ent, FALSE) != 2 || !(got[0] & 0xFF)) return false;
    if (hit) std::memcpy(hit, ent, sizeof *hit);
    if (at) std::memcpy(at, end, sizeof *at);
    return true;
}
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
#include "ported_power_look.inl"
#include "ported_power_gun.inl"
#include "ported_power_people.inl"
#include "ported_power_knockout.inl"
#include "ported_power_meteors.inl"

int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
template <class F> void on(const char* page, F&& rows) {
    if (const int m = pageOf(page); m >= 0) rows(ui::get(m));
    else util::log("ported_power: no page %s", page);
}
// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGo() {
    knock::disarm(true);
    knock::g_in = false;
    nightEnd();
    for (Look& l : g_looks) if (l.held) lookFns().clear(l.id), l.held = false;
    gunBack();
    peopleBack();
    bulletBack();
    meteors::back();
}
}  // namespace

bool nightPicture() { return g_nightLive && g_nightStyle != kBrighter; }  // Rain and Snow leave the picture alone meanwhile

void install() {
    util::onPluginUnload(&letGo);  // the game mustn't be left calling into a plugin that's gone
    // pages first: making one can move the others
    const int night = ui::create("Night Vision Settings", "nocat_night"), filters = ui::create("Screen Filters", "nocat_filters");
    std::vector<std::string> styles;
    for (const Style& s : kStyles) styles.push_back(s.name);
    ui::get(night).toggle("Night Vision", &g_night, "See in the dark through night vision goggles.")
        .noSave()
        .list("Style", &g_nightStyle, styles, "The color. Just Brighter lights up the dark and leaves the picture as it is.")
        .integer("Strength", &g_nightStrength, 20, 150, 10, "%d%%", "How strong the goggles picture is.")
        .real("Exposure", &g_nightExposure, -2.f, 4.f, 0.1f, "%+.1f", "How bright it is.")
        .integer("Glow", &g_nightBloom, 0, 300, 10, "%d%%", "How much lights glow.")
        .integer("Noise", &g_nightNoise, 0, 300, 10, "%d%%", "How much the picture flickers.")
        .integer("Noise Size", &g_nightNoiseSize, 25, 300, 25, "%d%%", "How coarse the noise is.")
        .toggle("Hold D-pad Left", &g_nightPad, "On foot with the menu closed: hold D-pad left for half a second to switch it on or off.");
    ui::get(filters).toggle("No Dark Edges", &g_filter[kVignette], "Takes away the darker corners and edges of the picture.")
        .toggle("No Color Tint", &g_filter[kTint], "Takes away the yellow-green tint.")
        .toggle("No Film Grain", &g_filter[kGrain], "Takes away the grain.")
        .toggle("No Lens Distortion", &g_filter[kLens], "Straight lines stay straight, with no color fringes at the edges.")
        .toggle("No Heat Haze", &g_filter[kHaze], "The air no longer shimmers far away.");

    on("More Vision", [&](ui::Menu& m) {  // in the place of the old one, which only made everything brighter
        auto& it = m.items;
        const auto old = std::find_if(it.begin(), it.end(), [](const ui::Item& i) { return i.label == "Night Vision"; });
        const size_t at = size_t(old - it.begin());
        it.erase(std::remove_if(it.begin(), it.end(), [](const ui::Item& i) { return i.label == "Night Vision" || i.label == "Night Vision Brightness"; }), it.end());
        const size_t from = it.size();
        m.toggle("Night Vision", &g_night, "See in the dark through night vision goggles.").noSave()
            .link("Night Vision Settings", night, "Color, brightness, noise and a button for it.");
        if (at < from) std::rotate(it.begin() + long(at), it.begin() + long(from), it.end());
    });
    on("Visions & Screen", [&](ui::Menu& m) { m.link("Screen Filters", filters, "Dark edges, color tint, grain, lens distortion and heat haze off."); });
    on("Freeze & Gravity Guns", [](ui::Menu& m) {
        m.real("Launch Speed", &g_gunSpeed, 10.f, 150.f, 5.f, "%.0f m/s", "How hard the Gravity Gun throws. Cars go 50 at most.")
            .real("Grab Range", &g_gunReach, 10.f, 150.f, 10.f, "%.0f m", "How far away the Gravity Gun can grab something.")
            .toggle("Crush Cars on Impact", &g_crush, "Cars you launch crumple where they hit: windows break and doors come off.");
    });
    on("Meteor Shower", [](ui::Menu& m) {
        using namespace meteors;
        m.list("Intensity", &g_rate, kRateNames, "How many fall.")
            .integer("Area", &g_area, 40, 400, 20, "%d m", "How far from you they can land.")
            .list("Safe Zone", &g_safe, kSafeNames, "None land closer to you than this.")
            .list("Meteor Size", &g_size, kSizeNames, "Small is one rock, Large a boulder, Huge a boulder with three rocks beside it.")
            .toggle("Explosions Hurt", &g_hurt, "Off: the blasts look and sound the same but hurt nothing.")
            .toggle("Keep Me Safe", &g_keepSafe, "You can't be hurt or knocked down while one lands near you.")
            .toggle("Fire Trail", &g_trail, "Fire and smoke behind each rock.")
            .toggle("Meteor Glow", &g_glow, "Each one lights up what's below it.")
            .toggle("Rocks Stay", &g_rocksStay, "The rock lies in its crater for 30 seconds.")
            .toggle("Camera Shake", &g_shake, "Impacts shake the camera.")
            .toggle("Leave Fires", &g_fires, "Impacts set the ground on fire.")
            .action("Meteor Where You Look", "One big meteor. Put it on a button in Key Bindings to use it with the menu closed.", [] { meteorOn("Meteor", strikePoint, 1, 0.f); })
            .action("Meteor at Waypoint", "One big meteor on your waypoint.", [] { meteorOn("Meteor", waypointPoint, 1, 0.f); })
            .action("Meteor Barrage", "Twelve meteors where you look, over four seconds.", [] { meteorOn("Barrage", strikePoint, 12, 22.f); })
            .action("Meteor Barrage at Waypoint", "Twelve meteors around your waypoint.", [] { meteorOn("Barrage", waypointPoint, 12, 22.f); });
    });
    on("Gun Extras", [](ui::Menu& m) {
        m.real("Your Bullet Damage", &g_bulletBy, 0.25f, 10.f, 0.25f, "%.2fx", "How much your bullets hurt. 1 is the normal game.")
            .toggle("Knock Out, Don't Kill", &knock::g_on, "People who would die are knocked out instead. Pauses during missions and game modes.")
            .list("Knock Out Who", &knock::g_who, {"Everyone", "Only Your Hits"}, "Everyone also counts crashes, fire and other people's shots.")
            .toggle("Steady on Their Feet", &g_steady, "Bullets no longer knock people over.");
    });
    on("Wanted Level", [](ui::Menu& m) { m.toggle("Police Take Cover", &g_copCover, "Police in a shootout use cover and no longer charge at you."); });
}

void tick(double now) {
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    static double s_last = 0;
    const float dt = float(std::clamp(now - s_last, 0.0, 0.1));
    s_last = now;
    gunTick(me, now, dt);
    lookTick(me, now);
    knock::tick(now);
    meteors::tick(me, now, dt);
    peopleTick(now);
    bulletTick(me, now);
}

void off() {
    g_gun = g_steady = g_copCover = knock::g_on = false;
    meteors::g_shower = false;
    g_bulletBy = 1.f;
    knock::disarm(false);
    knock::g_in = false;
    lookBack();
    gunBack();
    peopleBack();
    bulletBack();
    meteors::back();
}

}  // namespace nocat::ported_power
