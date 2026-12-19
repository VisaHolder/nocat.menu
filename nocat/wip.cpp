// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Rows that aren't good enough yet are left out of the release; test builds keep them.
#include "kerosene.h"
#include <algorithm>
#include <cstring>
namespace nocat::wip {
void hide(ui::Menu* only) {  // null: every page; a page that builds itself calls it each time
    (void)only;
    static const char* const kNotYet[] = {"Fly a UFO", "UFO Speed", "Heat Vision", "Heat Goggles", "Hell", "Hell, Moving", "Hell 2, Moving", "UFO Milk", "Trip, Moving", "Trip, Moving 2", "Big Trip, Moving", "Big Trip, Moving 2", "First Tingle", "Cheat Look 15", "Arcade Screen", "Arcade Shooter Slow", "Very Clear", "Club Lights", "Mangrove Trip", "Mangrove Fly", "Taser", "Race Pulse", "Busted and Wasted", "Old Malibu Club", "Warm", "Cold"};
    for (int m = 0; m < ui::menuCount(); ++m) {
        if (only && only != &ui::get(m)) continue;
        const std::string& page = ui::get(m).title;
        if (page != "Screen Effects" && page != "More Vision" && page != "More Fun") continue;
        auto& it = ui::get(m).items;
        it.erase(std::remove_if(it.begin(), it.end(), [](const ui::Item& i) { for (const char* n : kNotYet) if (i.label == n) return true; return false; }), it.end());
    }
}
void hide() { hide(nullptr); }
}  // namespace nocat::wip
