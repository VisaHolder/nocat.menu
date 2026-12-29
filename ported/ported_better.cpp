// The zombies' walk (Survive a City in ported_modes.cpp, Zombie Mode in sandbox.cpp), and the tests for these better versions (ported_better_math.inl): softer Noclip and freecam, Auto Drive and the speed limit, Takes You Too, Aircraft Start Flying, Formation. No rows of its own. Sources: licenses/ported/better.txt.
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>


namespace nocat::ported_better {
// How somebody walks. The hurt walk alone (0xA7167B7E74C34F7E) didn't show on other people: 1.5 m/s, head and hands as anybody's (in game). ViceJobs (vicelyfe cde55fd,
// jobs.rs scene_limp, MIT, licenses/ported/better.txt) gives its walking wounded an injury level with it, 0 to 6, a slower step and a cap at walking pace.
struct Gait { const char* name; float limp; int level; float drunk; uint32_t style; bool again; };  // again: once a second, as a new task drops it
constexpr Gait kZombie{"the menu's zombie: hurt walk, injury level 3, drunk 0.9", 1.f, 3, 0.9f, 0, true};
void gait(const Ped& p, const Gait& g, bool on) {
    constexpr uint64_t kInjured = 0xA7167B7E74C34F7Eull, kLevel = 0xD4284D0DB6C62766ull, kDrunk = 0xA4FB052CBF9330AAull, kStyle = 0xD7732A927457C33Bull;
    if (g.level && game::nativeOk(kLevel)) vh::invoke<void>(kLevel, p, on ? g.level : 0);
    if (g.limp > 0.f && game::nativeOk(kInjured)) vh::invoke<void>(kInjured, p, BOOL(on ? TRUE : FALSE), on ? g.limp : 0.f);
    if (g.drunk > 0.f && game::nativeOk(kDrunk)) vh::invoke<void>(kDrunk, p, BOOL(on ? TRUE : FALSE), on ? g.drunk : 0.f);
    if (g.style && game::nativeOk(kStyle)) vh::invoke<void>(kStyle, p, on ? g.style : 0u);
    PED::SET_PED_MOVE_RATE_OVERRIDE(p, on ? 0.75f : 1.f);
    PED::SET_PED_MAX_MOVE_BLEND_RATIO(p, on ? 1.f : 3.f);
}
// A slow zombie, never faster than a walk. Call it about once a second. The game's own style for its arcade zombies (XS 41f57da) ran at 2.7 m/s, upright.
void zombieWalk(const Ped& p, bool on) { gait(p, kZombie, on); }
void install() {}
void tick(double) {}
void off() {}

}  // namespace nocat::ported_better
