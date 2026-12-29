// World > Game Modes > Rolling Ball: a ball that everything small enough sticks to, then people, cars, trees and whole buildings, with sizes to
// reach before the clock runs out. Stopping puts everything back where it was.
//   GTAmari, StackOwOFlow, a68d692 (MIT)   github.com/StackOwOFlow/GTAmari   (mod/main.lua, mod/game.lua, mod/core/*.lua, plugin/map.cpp, tools/make-sounds.lua)
// The licence and its notes are in licenses/ported/ball.txt.
// Left out: playing it as another character (an autosave could catch that), the music, streets that stick, growing yourself and the pushing pose:
// that one needs ViceHook's bone turns, which hook the same routine as Body Shape.
#include "kerosene.h"
#include "seh.h"
#include "version.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nocat::ported_zworld { bool mine(const Entity& e); }  // Zombie World: its zombies are street people too
namespace nocat::modes {  // ported_modes.cpp
bool yes(BOOL b);
bool alive(const Ped& p);
bool loading();
bool begin(const char* name, void (*stop)(const char*));
void ended();
const char* current();
void gone(Entity e);
void noPolice(const Ped& me);
void policeBack();
int page(const char* title);
}  // namespace nocat::modes

namespace nocat::ported_ball {
using namespace nocat::modes;
namespace {
#include "ported_ball_math.inl"
#include "ported_ball_map.inl"
#include "ported_ball_game.inl"
#include "ported_ball_play.inl"

bool g_rows = false;
void rows() {
    const int at = page("Game Modes");
    if (g_rows || at < 0) return;
    g_rows = true;
    ui::get(at)
        .toggle("Rolling Ball", &g_want, "Roll a ball that everything smaller sticks to: signs, people, cars, then buildings. All of it goes back when you stop.", toggle)
        .noSave()
        .toggle("Ball Clock", &g_clock, "Each size has to be reached in time. Off: roll as long as you like.")
        .toggle("Ball Sounds", &g_sound, "A note for each thing that sticks.", [] { if (!g_sound) sounds::quiet(); });
}
void letGo_() { stop(nullptr); sounds::quiet(); }  // before the plugin goes: nothing may stay hidden or stuck
}  // namespace

void install() {
    rows();
    if (!g_rows) util::log("ball: no Game Modes page yet, its rows come with the first frame");
    util::onPluginUnload(&letGo_);
}
void tick(double now) {
    if (!g_rows) { rows(); if (g_rows) ui::refresh(); }
    ++g_ticks;
    play(now);
    city::late(now);
}
void off() { letGo_(); }

}  // namespace nocat::ported_ball
