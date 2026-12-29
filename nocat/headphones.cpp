// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The game's own headphone radio, with its own buttons. How it was found and what's still a guess: headphones-notes.md.
// Read in the game's file (1.0.2.1), not yet tried in the game.
//
// The character's radio is held off without a piece of clothing of the kind "headphones" on. With a piece of the type "standard" on,
// the game shows its own on/off and next-station buttons on foot. So a real pair is put on, on the live look only, through the game's
// own script command, and taken off again. Nothing else is changed: your own headphones, when you wear some, are left alone.
// No waiting in set(): the pair is loaded by the game and goes on at a later call.
#include "seh.h"
#include "kerosene.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include "fastmem.h"
namespace nocat {
namespace headphones {
bool supported();
bool set(const Ped& me, bool on);
bool state(const Ped& me, std::string* what);
std::string probe();
bool any(const Ped& me);                                    // any pair on
void backOn(double now, const Ped& me, bool free, bool on);  // Headphones Back On; free: on foot, the picture is there
std::string lastPair();                                     // for the test
double backAt();                                            // when they last went back on by themselves (util::now), for radio.cpp
namespace {
constexpr uint32_t kHeadphones = 0xBCC9A791u;                            // joaat("headphones"): the kind of piece
constexpr uint32_t kTypeName = 0xCEC8EE68u, kStandard = 0xBCF03FC1u;     // joaat("headphonetype"), joaat("standard")
constexpr uint64_t kLook = 0x50A16E0, kNeedsThem = 0xFCDEF0, kButtons = 0x418078;  // the look of a character; the two places that ask for headphones
constexpr uint64_t kAudio = 0xAB5CDF8, kPlayer = 0xAB56E38, kPrompts = 0xA9B3E18, kFootRadio = 0x61D9010;
constexpr uint64_t kAsk = 0x334FA1E99A0A0520ull, kStationAt = 0xFB9357464D7135EAull, kStationOf = 0x383462BD52AD0E50ull, kIsOn = 0x2D6C7D8A73506B74ull;
constexpr uint32_t kPrompt[3] = {0x585C293Bu, 0x07C46049u, 0xE6C15332u};  // the game's buttons: GUESS more controls; on/off; next station
constexpr uint32_t kMen[] = {0x4389A18Cu, 0xDE6DE310u}, kWomen[] = {0x2B6BA4B2u, 0xFD5152D1u};  // Clef Earbuds, Clef Headphones, black
constexpr int kPairs = 2, kMostTries = 5;

uint64_t base() {
    static const uint64_t b = getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uint64_t>(getGameBase()) : 0;
    return b;
}
bool ptr(uint64_t p) { return p >= 0x10000 && !(p >> 47); }
template <typename T> bool get(uint64_t at, T* out) { return ptr(at) && memRead(reinterpret_cast<const void*>(at), out, sizeof(T)); }
bool codeOk() {  // the code this rests on is the one that was read
    static int s_ok = 0;
    if (s_ok) return s_ok > 0;
    static const uint8_t look[16] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00, 0x75, 0x34, 0x81, 0xE1};
    static const uint8_t needs[16] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x81, 0xF9, 0xFF, 0xFF, 0x01, 0x00, 0x74, 0x6A, 0x48, 0x8B, 0x15};
    static const uint8_t buttons[5] = {0xBA, 0x3B, 0x29, 0x5C, 0x58};
    uint8_t a[16], b[16], c[5];
    s_ok = base() && get(base() + kLook, &a) && get(base() + kNeedsThem, &b) && get(base() + kButtons, &c) &&
           !memcmp(a, look, sizeof a) && !memcmp(b, needs, sizeof b) && !memcmp(c, buttons, sizeof c) ? 1 : -1;
    return s_ok > 0;
}

// ---- what the character wears ----
uint64_t lookOf(const Ped& p) {
    const uint64_t ped = metaped::pedObject(p);
    uint32_t ecs = 0;
    uint64_t look = 0;
    if (!ped || !get(ped + 0x9C, &ecs)) return 0;
    NC_TRY { look = reinterpret_cast<uint64_t (*)(uint32_t)>(base() + kLook)(ecs); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { look = 0; }
    return ptr(look) ? look : 0;
}
// The type the headphones on the character name (a table the game fills from what they wear). 0: none.
uint32_t typeOf(const Ped& p) {
    const uint64_t look = lookOf(p);
    uint32_t groups = 0;
    uint64_t table = 0;
    if (!look || !get(look + 0x2D0, &groups) || !groups || groups > 64 || !get(look + 0x2D8, &table)) return 0;
    struct Group { uint8_t used[16]; struct { uint32_t name, value; } pair[16]; } g;
    static_assert(sizeof(Group) == 0x90, "the game's layout");
    for (uint32_t i = 0; i < groups; ++i) {
        if (!get(table + i * sizeof g, &g)) return 0;
        for (int k = 0; k < 16; ++k) if (!(g.used[k] & 0x80) && g.pair[k].name == kTypeName) return g.pair[k].value;
    }
    return 0;
}
struct Seen { bool read = false, any = false; uint32_t item = 0, type = 0; };
Seen look(const Ped& p) {
    Seen s;
    std::vector<metaped::Worn> on;
    if (!metaped::worn(p, &on)) return s;
    s.read = true;
    for (const metaped::Worn& w : on) if (w.cat == kHeadphones) { s.any = true; s.item = w.item; }
    s.type = typeOf(p);
    return s;
}

// ---- the radio, read as radio.cpp reads it ----
struct Radio { int state = -1; bool on = false; int32_t noHeadphones = -1, phone = -1, score = -1, call = -1; uint64_t sound = 0; };
bool readRadio(Radio* r) {
    uint64_t audio = 0, me = 0, part = 0, key = 0, table = 0;
    uint32_t groups = 0;
    if (!base() || !get(base() + kAudio, &audio) || !get(base() + kPlayer, &me) || !get(me + 0x20, &part) || !get(part + 0x60, &key) || !key) return false;
    if (!get(audio + 0xFA0, &groups) || !get(audio + 0xFA8, &table) || groups > 64) return false;
    for (uint32_t i = 0; i < groups; ++i) {
        struct { uint8_t used[16]; uint64_t pair[16][2]; } g;
        if (!get(table + i * 0x110ull, &g)) return false;
        for (int k = 0; k < 16; ++k) {
            if (g.used[k] & 0x80 || g.pair[k][0] != key) continue;
            const uint64_t at = g.pair[k][1];
            uint64_t kind = 0;
            uint8_t on = 0;
            if (!get(at, &kind) || kind != base() + kFootRadio) return false;
            if (!get(at + 0x38C, &r->state) || !get(at + 0x3D7, &on) || !get(at + 0x340, &r->sound)) return false;
            get(at + 0x3F4, &r->noHeadphones); get(at + 0x3F8, &r->phone); get(at + 0x3FC, &r->score); get(at + 0x400, &r->call);
            r->on = on == 1;
            return true;
        }
    }
    return false;
}
const char* stateName(int s) {  // set at 0x55460 and around it: 2 is the one that plays, 3 is the noise between two stations
    static const char* const k[] = {"silent", "starting", "PLAYING", "changing station", "station on hold", "stopping"};
    return s >= 0 && s <= 5 ? k[s] : "unknown";
}
// The game's three buttons now: the state of each (-1: the game doesn't have it). 1, 7 and 8 are in use (0x4F9FED0).
void readButtons(int out[3]) {
    out[0] = out[1] = out[2] = -1;
    uint64_t all = 0, one = 0;
    uint32_t n = 0;
    if (!base() || !get(base() + kPrompts, &all) || !get(all + 0xAC, &n) || n > 512) return;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t id = 0;
        if (!get(all + 0xB0 + i * 8ull, &one) || !get(one + 0x24, &id)) continue;
        for (int k = 0; k < 3; ++k) if (id == kPrompt[k]) get(one + 0x70, &out[k]);
    }
}

// ---- the pair put on ----
struct Ours {
    Ped on;                      // who wears it
    uint32_t item = 0;
    metaped::PieceKey key;
    int pair = 0, tries = 0;
    bool put = false, asked = false, settled = false, gaveUp = false;
    double since = 0, next = 0;
    bool last = false;
} g;
// What the character wore there that brings no buttons (an earpiece, say): kept, and put back on afterwards.
struct Mine { Ped on; uint32_t item = 0; metaped::PieceKey key; int tries = 0; bool asked = false; double next = 0; } g_mine;
Ped g_bare;                      // who our pair is being taken off; seen to be gone before it's forgotten
uint32_t g_bareItem = 0;
int g_bareTries = 0;
double g_bareNext = 0;
bool g_probing = false;

void remove() {  // and bare() sees to it that it's gone
    if (!g.put || !game::exists(g.on)) return;
    metaped::removePiece(g.on, g.item);
    g_bare = g.on;
    g_bareItem = g.item;
    g_bareTries = 1;
    g_bareNext = util::now() + 0.7;
}
void takeOff() {
    remove();
    g = Ours{};
}
bool bare() {  // true: nothing of ours is left on anybody
    if (!g_bareItem) return true;
    if (util::now() < g_bareNext) return false;
    const bool here = game::exists(g_bare);
    const Seen s = here ? look(g_bare) : Seen{};
    if (here && s.item == g_bareItem && g_bareTries < kMostTries) {
        metaped::removePiece(g_bare, g_bareItem);
        ++g_bareTries;
        g_bareNext = util::now() + 0.7;
        return false;
    }
    if (here && s.item == g_bareItem) util::log("headphones: %08X won't come off", g_bareItem);
    g_bareItem = 0;
    g_bare = Ped{};
    return true;
}
bool mineBack() {  // true: it's on again, or there was none
    if (!g_mine.item) return true;
    const double now = util::now();
    if (now < g_mine.next) return false;
    g_mine.next = now + 0.4;
    if (!game::exists(g_mine.on)) { g_mine = Mine{}; return true; }
    const Seen s = look(g_mine.on);
    if (s.item == g_mine.item || (s.any && s.item != g_bareItem) || g_mine.tries > 8) {
        if (g_mine.tries > 8) util::log("headphones: your own %08X didn't go back on", g_mine.item);
        g_mine = Mine{};
        return true;
    }
    ++g_mine.tries;
    if (metaped::pieceLoaded(g_mine.key) != 1) metaped::requestPiece(g_mine.key);
    else metaped::wearPiece(g_mine.on, g_mine.key);
    return false;
}
bool choose(const Ped& me) {  // the first pair from g.pair on that this body has
    const uint32_t* list = PED::IS_PED_MALE(me) & 0xFF ? kMen : kWomen;
    for (; g.pair < kPairs; ++g.pair) {
        if (!metaped::pieceKey(me, list[g.pair], &g.key)) continue;
        g.key.hi = (g.key.hi & ~0x00FF0000u) | 0x000F0000u;  // every level of detail
        g.item = list[g.pair];
        return true;
    }
    return false;
}
bool step(const Ped& me) {
    const double now = util::now();
    const Seen s = look(me);
    if (!s.read || g.gaveUp) return s.any;
    if (s.any && !(g.put && s.item == g.item)) {
        if (s.type == kStandard) return true;  // the character's own: good as it is
        if (!g_mine.item) {
            Mine own;
            own.on = me;
            own.item = s.item;
            if (!metaped::pieceKey(me, s.item, &own.key)) { g.gaveUp = true; return true; }  // it couldn't be put back on: left alone
            own.key.hi = (own.key.hi & ~0x00FF0000u) | 0x000F0000u;
            g_mine = own;
            util::log("headphones: your own %08X (type %08X) brings no buttons: off until the radio is", s.item, s.type);
        }
        if (s.item == g_mine.item) metaped::removePiece(me, s.item);
        return false;
    }
    if (g.put && s.any) {
        if (g.settled || s.type == kStandard) {
            if (now - g.since > 10.0) g.tries = 0;
            return true;
        }
        if (now - g.since < 3.0) return true;
        util::log("headphones: %08X is on, but of type %08X: no buttons from it", g.item, s.type);  // the other pair, then
        remove();
        g.put = g.asked = false;
        ++g.pair;
        if (!choose(me)) { g.pair = 0; g.settled = true; choose(me); }  // neither: the first is enough to let the radio play
        return false;
    }
    if (g.put && now - g.since < 2.0) return false;  // it takes a few frames
    if (!g.item && !choose(me)) {
        util::log("headphones: the game has none for this body");
        g.gaveUp = true;
        return false;
    }
    if (g.tries >= kMostTries) {
        util::log("headphones: %08X doesn't stay on", g.item);
        g.gaveUp = true;
        return false;
    }
    if (metaped::pieceLoaded(g.key) != 1) {
        if (g.asked && now - g.since < 2.0) return false;
        if (g.asked) ++g.tries;
        g.put = false;
        g.asked = true;
        g.since = now;
        metaped::requestPiece(g.key);
        return false;
    }
    ++g.tries;
    g.put = metaped::wearPiece(me, g.key) || g.put;
    g.since = now;
    return false;
}
std::string says(const Ped& me) {
    const Seen s = look(me);
    if (!s.read) return "what you wear can't be read";
    std::string t = s.any ? util::fmt("headphones %08X on%s, type %08X%s", s.item, g.put && s.item == g.item ? " (ours)" : "", s.type, s.type == kStandard ? " (standard)" : "") : std::string("no headphones on");
    Radio r;
    if (readRadio(&r)) {
        t += util::fmt("; radio %s, state %d %s, sound %s", r.on ? "on" : "off", r.state, stateName(r.state), r.sound ? "yes" : "no");
        if (r.noHeadphones != -1) t += ", held off: no headphones";
        if (r.phone != -1) t += ", held off: the phone";
        if (r.call != -1) t += ", held off: a call";
        if (r.score != -1) t += ", held off: a score";
    } else t += "; the radio can't be read";
    int b[3];
    readButtons(b);
    return t + util::fmt("; the game's buttons %d %d %d (on/off and next are the last two; 1, 7, 8: there, -1: not)", b[0], b[1], b[2]);
}
bool setNow(const Ped& me, bool on) {
    if (!supported()) return false;
    const bool clear = bare();
    if (!on) {
        if (g.put || g.item) { takeOff(); return false; }
        g = Ours{};
        return clear && mineBack();
    }
    if (!game::exists(me)) return false;
    if (g.on.valid() && !(g.on == me)) takeOff();  // you're someone else now
    if (g_mine.item && !(g_mine.on == me) && !mineBack()) return false;
    if (!bare()) return false;
    const double now = util::now();
    if (g.on.valid() && now < g.next) return g.last;
    g.on = me;
    g.next = now + 0.25;
    g.last = step(me);
    if (g.last && now + 1.0 > g.next) g.next = now + 1.0;  // it's on: a look once a second will do
    return g.last;
}
}  // namespace

bool supported() { return codeOk() && metaped::canWear() && game::nativeOk(0x8B7745B99260A055ull); }

// True: headphones are on (on), or ours are off again (off). False: not yet, or it can't: call it again, a few times a second.
bool set(const Ped& me, bool on) {
    if (g_probing) return false;
    return setNow(me, on);
}

// True when the game's two conditions hold: headphones on, of the type that brings the buttons.
bool state(const Ped& me, std::string* what) {
    if (!supported() || !game::exists(me)) { if (what) *what = "not available"; return false; }
    if (what) *what = says(me);
    const Seen s = look(me);
    return s.any && s.type == kStandard;
}

bool any(const Ped& me) { return supported() && game::exists(me) && look(me).any; }

// ---- Headphones Back On: NoAnnoy-Game-Tweaks (seamless-radio), ShaneMain, 2c440d7 and a3f7b5e (MIT), on KeepHeadphones by realdegrees (MIT) ----
// The pair the game took off (a building, a cutscene, a load, a ride) goes back on outside. A game script can take it off outdoors too: that
// is told from you by the item wheel. While it shows, the story script keeps asking which outfits exist; taken off then, or outdoors with no
// script at work, or a third time in a row, it was you, and it stays off. Kept for each of the two, for this session. Radio Anywhere's pair is never counted.
namespace {
struct Last { uint32_t item = 0; metaped::PieceKey key; bool on = false, lost = false; int tries = 0, loads = 0, quick = 0; double tryAt = 0, backAt = -99; } g_last[2];
Ped g_keepPed;
double g_keepNext = 0, g_keepSeen = -99, g_keepFrom = 0, g_keepIn = -99, g_keepCar = -99, g_keepBack = -99;
// Called on the game's own threads after a script's call: no natives, only these.
constexpr uint64_t kOutfitExists = 0x28E82D6395957260ull, kRemoveItem = 0x015459341C6A1F83ull;  // (outfit) -> bool; (collection, item)
constexpr uint64_t kWheelShown = 15000, kJustNow = 3000;
std::atomic<uint32_t> g_pairNow{0};                                     // what you wear
std::atomic<uint64_t> g_wheelAt{0}, g_scriptOff{0}, g_wheelOff{0};      // the wheel last seen; the pair last taken off by a script, and by you
void wheelSeen(uint64_t, const uint64_t*, int, const uint64_t*) { g_wheelAt = GetTickCount64(); }
void itemOff(uint64_t, const uint64_t* args, int argc, const uint64_t*) {
    const uint32_t pair = g_pairNow;
    if (argc < 2 || !args || !pair || uint32_t(args[1]) != pair) return;
    const uint64_t t = GetTickCount64(), wheel = g_wheelAt;
    g_scriptOff = t;
    if (wheel && t - wheel < kWheelShown) g_wheelOff = t;
}
bool lately(uint64_t at) { return at && GetTickCount64() - at < kJustNow; }
bool byYou() { return lately(g_wheelOff); }
bool byGame() { return lately(g_scriptOff) && !byYou(); }
bool watching() {  // false: this ViceHook can't; then only the places and times below count
    static const bool k = [] {
        const HMODULE m = GetModuleHandleW(L"ViceHook.dll");
        const auto watch = m ? reinterpret_cast<BOOL (*)(uint64_t, void (*)(uint64_t, const uint64_t*, int, const uint64_t*))>(reinterpret_cast<void*>(GetProcAddress(m, "nativeWatch"))) : nullptr;
        const bool ok = watch && watch(kOutfitExists, &wheelSeen) && watch(kRemoveItem, &itemOff);  // both, or what you do can't be told from the game
        if (!ok) util::log("headphones: the item wheel can't be watched");
        return ok;
    }();
    return k;
}
}  // namespace
double backAt() { return g_keepBack; }
void backOn(double now, const Ped& me, bool free, bool on) {
    if (!on) { if (g_keepPed.valid()) { g_keepPed = Ped{}; g_last[0] = g_last[1] = Last{}; } return; }
    if (now < g_keepNext && g_keepNext - now < 5.0) return;
    g_keepNext = now + 0.5;
    const int w = game::lead();
    if (w < 0 || w > 1 || !supported()) return;
    const bool told = watching();
    if (g_keepPed != me) { g_keepPed = me; g_keepFrom = now; }
    const bool cut = now - g_keepSeen > 1.5;  // the game had you until now
    g_keepSeen = now;
    if (g_probing || g.put || g.item || g_mine.item || g_bareItem) return;  // Radio Anywhere sees to it
    const bool inside = vh::invoke<int>(0xA89B909E4BE89767ull, Entity(me)) != 0;  // GET_INTERIOR_FROM_ENTITY
    if (inside) g_keepIn = now;
    if (!free) g_keepCar = now;
    const Seen s = look(me);
    if (!s.read) return;
    Last& l = g_last[w];
    if (s.any) {
        if (l.lost && l.tries) { l.backAt = g_keepBack = now; util::log("headphones: %08X is back on", s.item); }
        if (s.item && s.item != l.item) {
            l.item = 0;
            if (metaped::pieceKey(me, s.item, &l.key)) { l.key.hi = (l.key.hi & ~0x00FF0000u) | 0x000F0000u; l.item = s.item; }
        }
        l.on = l.item != 0;
        g_pairNow = s.item;
        l.lost = false;
        l.tries = l.loads = 0;
        return;
    }
    if (l.on) {
        l.on = false;
        l.quick = now - l.backAt > 20.0 ? 0 : l.quick + 1;
        const char* why = cut ? "while the game had you" : now - g_keepIn < 5.0 ? "in a building" : now - g_keepFrom < 30.0 ? "after a load" : now - g_keepCar < 5.0 && l.quick < 2 ? "in a vehicle" : nullptr;
        const bool game = told && byGame();  // surely not you, however often
        if (l.quick >= 2) why = game ? "again by the game" : nullptr;
        else if (!why && game) why = "by the game";
        if (told && byYou()) why = nullptr;
        l.lost = why != nullptr;
        l.tries = l.loads = 0;
        l.tryAt = now + (l.quick >= 2 ? 10.0 : 1.5);
        util::log("headphones: %08X came off %s", l.item, why ? why : "by your own hand");
    }
    if (!l.lost || inside || !free || now < l.tryAt) return;
    if (l.tries >= 3 || l.loads > 12) { l.lost = false; util::log("headphones: %08X won't go back on: left off", l.item); return; }
    if (metaped::pieceLoaded(l.key) != 1) { ++l.loads; metaped::requestPiece(l.key); return; }
    ++l.tries;
    l.tryAt = now + 4.0;
    metaped::wearPiece(me, l.key);
}
std::string lastPair() {
    const int w = game::lead();
    if (w < 0 || w > 1) return "nobody";
    const Last& l = g_last[w];
    return util::fmt("pair %08X, on %d, to go back on %d, tries %d", l.item, int(l.on), int(l.lost), l.tries);
}


// Worker fiber, on foot, with Radio Anywhere off; about 20 s. Then Next Station can be tried by hand, with the game's own button.
std::string probe() {
    std::string all;
    const auto line = [&all](const std::string& t) { util::log("headphones: %s", t.c_str()); all += t + "\n"; };
    const Ped me = game::me();
    if (!supported()) { line("not this build"); return all; }
    if (!game::exists(me) || game::exists(game::vehicle())) { line("be on foot"); return all; }
    if (!game::nativeOk(kAsk) || !game::nativeOk(kStationAt)) { line("a native is missing"); return all; }
    if (g_probing) { line("already running"); return all; }
    g_probing = true;
    const auto tell = [&](const char* when) { line(game::exists(me) ? std::string(when) + ": " + says(me) : std::string(when) + ": you're gone"); };
    const auto ask = [&me](int rank, uint32_t station, int on) {  // the form of radio.cpp (its Ask)
        alignas(16) uint8_t f[0x40] = {};
        const int32_t skip = -1;
        memcpy(f + 0x08, &rank, 4); memcpy(f + 0x0C, &station, 4); memcpy(f + 0x1C, &on, 4); memcpy(f + 0x20, &on, 4);
        memcpy(f + 0x24, &skip, 4); memcpy(f + 0x28, &skip, 4);
        f[0x2C] = f[0x2F] = f[0x30] = f[0x31] = 1;
        if (game::exists(me)) vh::invoke<BOOL>(kAsk, me, f);
    };
    tell("before");
    const bool wasOn = game::nativeOk(kIsOn) && (vh::invoke<BOOL>(kIsOn, me, TRUE) & 0xFF);
    uint32_t station = game::nativeOk(kStationOf) ? vh::invoke<uint32_t>(kStationOf, me) : 0;
    if (!station) station = vh::invoke<uint32_t>(kStationAt, 1);
    bool on = false;
    const double from = util::now();
    while (!on && util::now() - from < 8.0 && game::exists(me)) { on = setNow(me, true); WAIT(250); }
    tell(on ? "headphones on" : "headphones NOT on");
    if (on) {
        ask(4, station, 1);  // the rank of the game's own buttons: below its rule about headphones, so this only plays when the rule is met
        for (int i = 1; i <= 9 && game::exists(me); ++i) {
            for (int k = 0; k < 4; ++k) { WAIT(250); setNow(me, true); }
            tell(util::fmt("%d s after asking at rank 4", i).c_str());
        }
        if (!wasOn) ask(0, station, 2);
    }
    for (int i = 0; i < 16; ++i) { if (setNow(me, false) && i) break; WAIT(250); }
    tell("after");
    g_probing = false;
    return all;
}
}  // namespace headphones
}  // namespace nocat
