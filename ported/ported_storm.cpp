// The sky and the clock: a storm cloud over the tornado, a hurricane that builds up, and time standing still for everyone but you.
//   Storm Cloud            leonida-viva (lib/leonida_funil.luau), Leonida Viva contributors, 1152397 (MIT)
//   Hurricane              ViceHook (examples/bad-hurricane), Ethan Aldrich, 7e184fe (MIT)
//   Stop Time Except You   Kerosene pull request #578, selebate, 4e81b32 (MIT)
// The licences are in licenses/ported/storm.txt. The copied parts are in the ported_storm_*.inl files beside this one.
// Needs the changes in src/: the weather's, the tornado's and the pose routine's side of it.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

extern HMODULE g_module;
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 peds, 1 vehicles
namespace weather {  // in src/
void stormStep(const char* id, float seconds);  // the weather changes to this one over that time, and stays
void stormCalm(float seconds);                  // the same, to the weather there was before
void stormLook();                               // now and then while it runs, outside missions
void stormDone();                               // what was there before is in force again
bool storming();                                // false too when another weather was picked meanwhile
bool stormTaken();                              // one of the modes has its own thunderstorm on
bool rainPicked();                              // the Rain row has a rain of its own
bool snowPicked();                              // the Snow row has one on
}  // namespace weather
namespace sandbox {
bool* nocatTornado();
bool nocatTornadoAt(Vector3* foot, float* height);
bool nocatFrozen(const Entity& e);              // by the Freeze Gun
}
namespace world { void clockBack(); }           // the clock as Freeze Clock, a City Look or an always-night game wants it
namespace player { void nocatUnnoticed(bool on); }
namespace bodyshape {
bool nocatPoseHook(std::string* why);           // the game's pose routine calls posed() from now on
uintptr_t nocatSkeleton(const Ped& p);
}
namespace nocat::modes { void bar(const std::string& s, uint32_t edge); }
namespace nocat::ported_snow { bool isOn(); }

namespace nocat::ported_storm {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand()) / float(RAND_MAX); }
struct Vars {  // what only newer ViceHooks have: null where it hasn't. Asked for by name, or the menu wouldn't load with an older one
    BOOL (*get)(uint32_t, float*) = nullptr;
    BOOL (*set)(uint32_t, float) = nullptr;
    void (*clear)(uint32_t) = nullptr;
    bool ok() const { return get && set && clear; }
};
const Vars& vars() {
    static const Vars k = [] {
        Vars f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            const auto find = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
            find(f.get, "timecycleVarGet");
            find(f.set, "timecycleVarSet");
            find(f.clear, "timecycleVarClear");
        }
        return f;
    }();
    return k;
}
bool mission() { return weatherfix::missionNow() == 1; }
bool loading() { return yes(CAM::IS_SCREEN_FADED_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()); }
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
int rowOf(int page, const char* label) {
    if (page < 0) return -1;
    const auto& all = ui::get(page).items;
    for (size_t i = 0; i < all.size(); ++i) if (all[i].label == label) return int(i);
    return -1;
}
// These rows on that page, beside the row AT (before it, or after it). Without that row: at the end.
void put(const char* page, const char* at, bool after, ui::Menu& rows) {
    const int m = pageOf(page), r = rowOf(m, at);
    if (m < 0) return util::log("storm: no page %s", page);
    auto& all = ui::get(m).items;
    all.insert(r < 0 ? all.end() : all.begin() + r + (after ? 1 : 0), rows.items.begin(), rows.items.end());
}
}  // namespace

#include "ported_storm_sky.inl"
#include "ported_storm_time.inl"

namespace {
void letGo() {  // unload
    timestop::finish("unload", false);
    hurricane::end();
    cloud::unload();
}
}  // namespace

void posed(uintptr_t skeleton) { timestop::posehold::posed(skeleton); }  // the game's own threads, after each skeleton it poses

void install() {
    util::onPluginUnload(&letGo);
    ui::Menu a, b, c;
    cloud::rows(a);
    put("Tornado", "Tornado", true, a);
    hurricane::rows(b);
    put("Time & Weather", "Lightning Strike", false, b);
    timestop::rows(c);
    put("World", "Freeze Traffic & Peds", false, c);
    // The better one of the two: with it people didn't walk on the spot. Its settings stay off for good.
    if (const int m = pageOf("World"), r = rowOf(m, "Freeze Traffic & Peds"); r >= 0) ui::get(m).items.erase(ui::get(m).items.begin() + r);
}

void tick(double now) {
    if (!cloud::any() && !hurricane::any() && !timestop::any()) return;
    hurricane::tick(now);
    cloud::tick(now);
    timestop::tick(now);
}

void off() {
    timestop::finish("everything off", true);
    hurricane::end();
    cloud::clear();
}

}  // namespace nocat::ported_storm
