// A radio wheel for the controller: in a vehicle hold D-pad Left, point with the right stick, let go.
//   Radio Wheel (song and artist, favourites, own order, podcasts)      gta6-radio-wheel, qub3d2, 4e69d6d (MIT)
// The licence is in licenses/ported/radio.txt. Left out of the source: its mouse and keyboard hooks, its links to other mods, its input
// table switches (that part came from elsewhere; our own pad filter does it: pads::wheelPad, the changes in src/) and its pictures.
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace pads {  // in src/
bool wheelPad(uint32_t hide, bool rightStick);  // these buttons (and the right stick) kept from the game; every frame, 0 lets go. False: no pad filter
uint32_t wheelButtons();                        // what it keeps now
bool navTaken();                                // something else of ours has the d-pad now
}
namespace nativeWardrobe { bool nocatShopUp(); }
namespace nocat::gearhint { void bar(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v); }

namespace nocat::ported_radio {
namespace {
bool g_on = false;
int g_hold = 250, g_size = 110;  // ms, percent
bool g_tap = true, g_favFirst = false, g_pods = true, g_hints = true, g_sounds = true;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte

#include "ported_radio_engine.inl"
#include "ported_radio_wheel.inl"

int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
// The switches of ours that a pick on the wheel would run into.
bool* switchOf(const char* page, const char* label) {
    const int m = pageOf(page);
    if (m >= 0) for (ui::Item& i : ui::get(m).items) if (i.b && (i.label == label || i.key == label)) return i.b;
    return nullptr;
}
void picked(int station) {
    if (station == kOff) return;
    if (bool* off = switchOf("Radio, Plate & Magnet", "Radio Off"); off && *off) *off = false;  // it would turn the radio off again
    static bool s_told = false;
    const bool* mine = switchOf("My Music", "My Music"), * mute = switchOf("My Music", "Mute the Car Radio");
    if (!s_told && mine && *mine && mute && *mute) s_told = true, util::toast("My Music is on: it mutes the car's radio while it plays");
}
void tune(int station) {
    picked(station);
    if ((station == kOff) != (heard() == kOff)) sound(kSoundPower);
    if (!ask(station, false)) util::toast("This radio can't be changed right now");
}

// ======== the controller ========
constexpr uint32_t kLeft = 0x4, kRS = 0x80, kLB = 0x100, kRB = 0x200, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000, kFace = 0xF000;
struct Combo {
    uint32_t now = 0, was = 0, kept = 0;
    bool left = false;      // it was down last frame
    bool theirs = false;    // LB first: the game's own radio menu, until D-pad Left is let go
    bool dead = false;      // part of another combo, or the wheel is done with this press
    bool opened = false;    // this press has opened the wheel
    uint64_t downAt = 0, stickAt = 0;
} g_c;
bool g_noFilter = false;
Wheel g_w;
uint64_t g_last = 0;

bool blockedNow() {  // looked at ten times a second
    static uint64_t s_next = 0;
    static bool s_blocked = true;
    const uint64_t t = GetTickCount64();
    if (t < s_next) return s_blocked;
    s_next = t + 100;
    const Ped me = game::me();
    return s_blocked = !game::exists(me) || yes(ENTITY::IS_ENTITY_DEAD(me)) || !yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) || !yes(AUDIO::DOES_PLAYER_VEH_HAVE_RADIO()) ||
                       yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE)) || yes(CAM::IS_SCREEN_FADED_OUT()) || nativeWardrobe::nocatShopUp();
}
bool usable() {
    return !ui::isOpen() && !pads::navTaken() && !ui::textInputActive() && !ui::capturingKey() && !noclip::active() && !freecam::active() && !spooner::active() && game::vehicle().valid() && !blockedNow();
}
void close() {
    if (!g_w.open) return;
    g_w.open = false;
    if (g_w.carried && g_w.moved) keepOrder();
    g_w.carried = 0;
    sound(kSoundClose);
}
void letGo() {
    close();
    takeBack();
    savePods(true);
    g_podSeek.ep = g_podAsked = -1;
    g_c = Combo{};
    pads::wheelPad(0, false);
}

void open(uint64_t t) {
    loadFile();
    Wheel w;
    w.current = heard();
    const int pod = podStation();
    if (w.current != kOff && w.current != pod) g_lastMusic = w.current;
    g_w = w;
    if (!((w.current != kOff && w.current == pod && fill(kPodPage)) || (g_favFirst && fill(kFavPage)) || fill(kAllPage))) return;
    g_w.open = g_c.opened = true;
    g_w.at = t;
    sound(kSoundOpen);
}
void step(uint64_t t, const util::Pad& p) {  // the open wheel: the stick and the buttons
    Wheel& w = g_w;
    const uint32_t hit = g_c.now & ~g_c.was;
    const auto went = [](int from, int to) { sound(to > from ? kSoundPageOn : kSoundPageBack); };
    if ((hit & kRS) && !w.carried) {
        const int from = w.page;
        for (int k = 1; k < 3; ++k) if (fill((from + k) % 3)) { went(from, w.page); break; }
    }
    // the stick may still be turning the camera as the wheel opens: that doesn't choose
    const float sx = p.rx / 32767.f, sy = -p.ry / 32767.f;
    if (t - w.at >= 250 && sx * sx + sy * sy > 0.35f * 0.35f) {
        const int n = int(w.slots.size()), was = w.sel;
        w.sel = pickOf(n, sx, sy);
        w.aimed = true;
        if (w.sel != was) sound(((w.sel - was) % n + n) % n <= n / 2 ? kSoundNext : kSoundPrev);
    }
    if (w.page == kPodPage) {
        const int show = w.slots[w.sel].show;
        if (show < 0) return;
        const bool next = hit & kY, back = hit & kRB;
        if (next != back) {
            const std::vector<int> all = podEpisodes(show);
            const size_t n = all.size(), at = std::find(all.begin(), all.end(), g_podPick[show]) - all.begin();
            if (n) g_podPick[show] = at == n ? all.front() : all[(at + (next ? 1 : n - 1)) % n];
        }
        const int ep = g_podPick[show];
        if (ep < 0) return;
        if (hit & kX) {
            const PodNow is = podNow();
            if (is.playing && is.ep == ep) g_podAsked = -1, ask(kOff, true);
            else podLoad(ep), picked(podStation()), ask(podStation(), true);
            w.touched = ep;
        }
        for (int b = 0; b < 2; ++b) {  // A ahead, B back; held goes on
            const uint32_t button = b ? kB : kA;
            if (!(hit & button) && !((g_c.now & button) && w.skipAt[b] && t >= w.skipAt[b])) { if (!(g_c.now & button)) w.skipAt[b] = 0; continue; }
            w.skipAt[b] = t + ((hit & button) ? 500 : 250);
            podSkip(ep, b ? -15.f : 15.f);
        }
        return;
    }
    if (!w.carried && (hit & kB)) { w.power = true; return; }
    if (!w.carried && w.slots[w.sel].id) {
        if (hit & kY) {
            Pref* s = prefOf(w.slots[w.sel].id);
            if (s) s->fav = w.slots[w.sel].fav = !s->fav, w.edited = true, keepOrder();
        } else if (hit & kX) {
            w.carried = w.slots[w.sel].id;
            w.moved = false;
            w.edited = true;
        }
    }
    if (w.carried) {
        size_t at = 0;
        while (at + 1 < w.slots.size() && w.slots[at].id != w.carried) ++at;
        if (int(at) != w.sel && w.sel > 0) {  // Radio Off stays at the bottom
            const Slot s = w.slots[at];
            w.slots.erase(w.slots.begin() + at);
            w.slots.insert(w.slots.begin() + w.sel, s);
            if (w.sel > 1) place(w.carried, w.slots[w.sel - 1].id, true);
            else place(w.carried, w.slots[w.sel + 1].id, false);
            w.moved = true;
            at = size_t(w.sel);
        }
        w.sel = int(at);
        if (!(g_c.now & kX)) {
            if (w.moved) keepOrder(), w.dropped = w.carried;
            w.carried = 0;
        }
    } else if (w.slots[w.sel].id != w.dropped) w.dropped = 0;
}
void goBack(int current) {  // the station before this one; with the radio off, the one it was on
    const int to = current == kOff || current != g_settled ? g_settled : g_before;
    if (to == kOff || to == current) return;
    if (to == podStation()) { const int ep = podNow().ep; if (ep >= 0) podLoad(ep); }
    tune(to);
}
void finish() {  // D-pad Left let go, or B
    Wheel w = g_w;
    close();
    const int current = heard();
    if (w.power) {
        if (current != kOff) return tune(kOff);
        const int n = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
        int last = AUDIO::GET_PLAYER_RADIO_STATION_INDEX();  // kept while the radio is off
        if (last < 0 || last >= n) last = g_settled;
        return tune(last < 0 || last >= n ? 0 : last);
    }
    const Slot& s = w.slots[w.sel];
    if (s.show >= 0) {
        const int ep = g_podPick[s.show];
        const PodNow p = podNow();
        if (ep < 0 || w.touched == ep || (p.playing && p.ep == ep) || (!w.aimed && current != kOff)) return;
        podLoad(ep);
        if (current != podStation()) tune(podStation());
    } else if (s.station != current && !(w.dropped && s.id == w.dropped) && (w.aimed || w.touched < 0)) tune(s.station);
}
}  // namespace

void tick(double) {
    static bool s_live = false;
    if (!g_on) {
        if (s_live) s_live = false, letGo();
        return;
    }
    if (!radioOk()) { g_on = false; util::notify("The radio wheel doesn't fit this version of the game"); return; }
    s_live = true;
    const uint64_t t = GetTickCount64();
    const bool paused = t - g_last > 500;  // the pause menu or a load: our frames stop there
    g_last = t;
    if (paused) close(), g_c = Combo{}, g_c.dead = true, g_c.left = true;
    util::Pad p{};
    const bool pad = ui::padReading(&p) || [&] {
        return false;
    }();
    if (!pad) p = util::Pad{}, close(), g_c.dead = g_c.left = true;  // another window in front, or the pad is gone: nothing is picked
    Combo& c = g_c;
    c.was = c.now;
    c.now = p.buttons;
    const bool ok = usable();
    askedTick(t);
    if (ok && !g_w.open && g_tap) heardTick(t);
    if (g_pods && (ok || g_podSeek.ep >= 0)) podTick(t);
    savePods(false);

    const bool left = c.now & kLeft;
    bool tapped = false;
    if (!left) {
        tapped = c.left && ok && !c.theirs && !c.dead && !c.opened && t - c.downAt < uint64_t(g_hold);
        c.theirs = c.dead = false;
    } else if (!c.left) {
        c.theirs = ok && (c.now & kLB);
        c.dead = !ok || (c.now & kRB);  // RB and Left opens our menu
        c.opened = false;
        c.downAt = t;
    } else if (!g_w.open && (!ok || (c.now & (kLB | kRB)))) c.dead = true;  // a second button right after: another combo
    c.left = left;

    if (!g_w.open && ok && left && !c.theirs && !c.dead && !c.opened && t - c.downAt >= uint64_t(g_hold)) {
        if (!g_noFilter) open(t);
        if (!g_w.open) c.dead = true;
    }
    if (g_w.open) {
        if (!ok) close();  // out of the car, or our menu: nothing changes
        else if (!left) finish();
        else {
            step(t, p);
            if (g_w.power) finish();
        }
    } else if (tapped && g_tap) goBack(heard());

    // What the game doesn't get: D-pad Left ahead of the press, so that it never sees its first frame; the wheel's buttons while it's
    // open; and each until it's let go. With LB first, D-pad Left alone is what the game gets: its own radio menu.
    uint32_t hide = 0;
    if (ok && !c.theirs && !((c.now & kLB) && !left)) hide |= kLeft;
    if (ok && c.theirs) hide |= kLB;
    if (g_w.open) hide |= kFace | kRS | kRB, c.stickAt = t;
    c.kept = hide | (c.kept & c.now);
    // a stick still pushed as the wheel closes would jerk the camera
    if (!g_w.open && c.stickAt && (std::abs(int(p.rx)) + std::abs(int(p.ry)) < 9000 || t - c.stickAt > 1000)) c.stickAt = 0;
    const bool filter = pads::wheelPad(c.kept, c.stickAt != 0);
    if (!filter && !g_noFilter && ok && left) util::log("radio wheel: the game's pad can't be filtered here: the wheel stays closed, the game's own radio menu works"), util::toast("The radio wheel can't take D-pad Left from the game here");
    if (!filter && ok && left) g_noFilter = true;
    if (filter) g_noFilter = false;

    if (g_w.open && !ui::hidden()) draw(t);
}

void install() {
    const int page = ui::create("Radio Wheel", "nocat_radiowheel");
    ui::get(page)
        .toggle("Radio Wheel", &g_on, "In a vehicle, hold left on the D-pad, point with the right stick and let go. Hold LB / L1 first for the game's own radio menu.", [] {
            if (g_on && !radioOk()) g_on = false, util::notify("The radio wheel doesn't fit this version of the game");
        })
        .integer("Hold Time", &g_hold, 200, 600, 50, "%d ms", "How long you hold the D-pad before the wheel opens.")
        .integer("Wheel Size", &g_size, 70, 140, 10, "%d%%", "How big the wheel is.")
        .toggle("Tap for the Last Station", &g_tap, "A quick press of left on the D-pad goes back to the station before.")
        .toggle("Open on Favorites", &g_favFirst, "The wheel opens with your favorites. Mark a station with the top button while the wheel is open.")
        .toggle("Podcasts", &g_pods, "A page with the podcasts you have. Press the right stick to change pages. It remembers where you stopped.")
        .toggle("Show the Buttons", &g_hints, "The wheel's buttons at the bottom of the screen.")
        .toggle("Wheel Sounds", &g_sounds, "The game's own radio menu sounds.")
        .action("Reset Favorites and Order", "All stations back in the game's order, no favorites.", [] {
            loadFile();
            g_prefs.clear();
            keepOrder();
            util::notify("The radio wheel is back in the game's order");
        });
    const int m = pageOf("Radio, Plate & Magnet");
    if (m < 0) return (void)util::log("radio wheel: no radio page to put it on");
    auto& items = ui::get(m).link("Radio Wheel", page, "Pick a station on a wheel with the right stick: songs, favorites and podcasts.").items;
    for (size_t i = 0; i + 1 < items.size(); ++i)  // with the other radio rows
        if (items[i].label == "Radio Off") { std::rotate(items.begin() + i + 1, items.end() - 1, items.end()); break; }
}
void off() {
    g_on = false;
    letGo();
}
}  // namespace nocat::ported_radio
