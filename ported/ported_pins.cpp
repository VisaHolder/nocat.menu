// Collectables as pins on the game's own map and minimap, and the way to the nearest one you still need.
//   Map pins                 GTA6-Mods (hidden-map-blips), wuruoye, 1192fa7deab066a2b34aacfa59b95ae1c5cf1c16 (MIT)
//   Route, tour, safe removal  Leonida-Map-Tracker (route_plan.h, blip_tracker.h, the tour of input_controller.cpp), Dimouch-Mod,
//                            8200020a0e3ed1258b5e9fb896b8a93fb5848804 (MIT)
//   A pin's own name         the four calls are hidden-map-blips'; the check of the game's code before them follows ViceNET, 1e42f46 (MIT)
// The places, names and keys are ours (collect_data.inc, from CompletionistVI, MIT); none of those projects' own lists are in here.
// The Builder's Undo, Hidden Objects and Copies (IMZMapEditor, MIT) are in src/. The licences are in licenses/ported/pins.txt.
// Nothing here writes to the save: the game is only asked what you have found.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace nocat::collect {
const std::vector<uint32_t>& keys(int g);  // collect.cpp: the game's keys of a kind
int buildMenu();
}

namespace nocat::ported_pins {
namespace {
#include "collect_data.inc"
constexpr int kKinds = int(sizeof kGroups / sizeof kGroups[0]), kSpotCount = int(sizeof kSpots / sizeof kSpots[0]);

// ---- the game's calls, as hidden-map-blips makes them ----
constexpr uint64_t kAddForCoords = 0x09692FFDAAB262ACull, kSetSprite = 0xF812ADA38B08B2CDull, kRemoveBlip = 0xB8555AB50D3C3625ull, kBlipExists = 0xBF7F4C4E327D05E8ull,
                   kAddModifier = 0x40E921D099D2C9B5ull, kGetBlipCoords = 0x684259FCDFE3CE68ull, kCategory = 0xE5A161098DA2AD0Dull, kFoundCount = 0xB2C37E9607C2C225ull,
                   kLoadPending = 0x91C7DC428878E14Full, kLoadingScreen = 0x6F9A64F38E2B40A7ull,
                   kSetWaypoint = 0x43D5F41AED047FF0ull, kWaypointOff = 0xFDF2CBC60573BE17ull, kWaypointOn = 0x3954A11BDFD4E440ull, kWaypointAt = 0x3C0878C4D64CF2F8ull;
constexpr uint32_t kStyle = 0xFF09764Cu;        // blip_style_store: on the map and the minimap, nothing in the world
constexpr uint32_t kNoMinimapEdge = 0xD93C4636u;  // it doesn't stick to the minimap's edge
constexpr uint32_t kWideZoom = 0x7B0A0257u;       // seen zoomed out too
constexpr int kCreatePerTick = 12, kRemovePerTick = 24, kCheckPerTick = 24, kReadPerTurn = 32;
constexpr double kSlice = 0.003;                  // seconds a frame

struct Look { const char* icon; uint32_t colour; };
const Look kLooks[] = {  // in the order of kGroups
    {"blip_secret", VH_MARKER_COLOUR_YELLOW}, {"blip_secret", VH_MARKER_COLOUR_PINK}, {"blip_secret", VH_MARKER_COLOUR_ORANGE},
    {"blip_ambient_treasure_chest", VH_MARKER_COLOUR_GOLD}, {"blip_ambient_treasure_chest", VH_MARKER_COLOUR_YELLOW}, {"blip_secret", VH_MARKER_COLOUR_PURPLE},
    {"blip_cash", VH_MARKER_COLOUR_GREEN}, {"blip_cash", VH_MARKER_COLOUR_LIGHT_BLUE}, {"blip_cash", VH_MARKER_COLOUR_GOLD}, {"blip_cash", VH_MARKER_COLOUR_YELLOW},
    {"blip_cash", VH_MARKER_COLOUR_RED}, {"blip_secret", VH_MARKER_COLOUR_WHITE}, {"blip_cash", VH_MARKER_COLOUR_WHITE}, {"blip_secret", VH_MARKER_COLOUR_LIGHT_BLUE},
    {"blip_secret", VH_MARKER_COLOUR_GREEN}, {"blip_secret", VH_MARKER_COLOUR_RED}, {"blip_secret", VH_MARKER_COLOUR_GOLD}, {"blip_secret", VH_MARKER_COLOUR_WHITE},
    {"blip_ambient_treasure_chest", VH_MARKER_COLOUR_LIGHT_BLUE}, {"blip_secret", VH_MARKER_COLOUR_GREY}, {"blip_cash", VH_MARKER_COLOUR_GREY}};
static_assert(sizeof kLooks / sizeof kLooks[0] == size_t(kKinds), "a look for every kind");

bool yes(BOOL b) { return (b & 0xFF) != 0; }
bool blipsOk() {
    static const bool s = [] {
        for (uint64_t id : {kAddForCoords, kSetSprite, kRemoveBlip, kBlipExists, kAddModifier, kGetBlipCoords}) if (!game::nativeOk(id)) return false;
        return true;
    }();
    return s;
}
bool askOk() { static const bool s = game::nativeOk(kCategory) && game::nativeOk(kFoundCount); return s; }
bool routeOk() { static const bool s = game::nativeOk(kSetWaypoint) && game::nativeOk(kWaypointOff) && game::nativeOk(kWaypointOn) && game::nativeOk(kWaypointAt); return s; }
bool loading() {
    static const bool a = game::nativeOk(kLoadPending), b = game::nativeOk(kLoadingScreen);
    return (a && yes(vh::invoke<BOOL>(kLoadPending))) || (b && yes(vh::invoke<BOOL>(kLoadingScreen)));
}

// ---- a pin's own name ----------------------------------------------------------------------------------------------------------
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
constexpr uintptr_t kManager = 0x0999ABD0, kManagerGet = 0x00C1A840, kFromId = 0x00C1A850, kTextMake = 0x0375E010, kTextSet = 0x00C1B770, kTextFree = 0x00C1B950;
uintptr_t nameBase() {  // 0: another build, or its code isn't what these calls were found in
    static const uintptr_t s = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        struct Site { uintptr_t at; std::vector<uint8_t> want; };
        const Site sites[] = {
            {kManagerGet, {0x48, 0x8b, 0x05, 0x89, 0x03, 0xd8, 0x08, 0xc3}},
            {kFromId, {0x56, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8d, 0x74, 0x24, 0x28, 0x49, 0x89, 0xf0, 0xe8, 0x0e, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x06, 0x48, 0x83, 0xc4}},
            {kTextSet, {0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x20, 0x8a, 0x81, 0x4b, 0x01, 0x00, 0x00, 0x48, 0x89, 0xd7, 0x48, 0x89, 0xce, 0x3c, 0x01, 0x74, 0x4b, 0xb9}},
            {kTextMake, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xd6, 0x48, 0x89, 0xcf, 0x31, 0xc9, 0xba, 0xff, 0xff, 0xff, 0xff, 0x44, 0x89}},
            {kTextFree, {0x56, 0x48, 0x83, 0xec, 0x20, 0x31, 0xd2, 0x48, 0x89, 0xce, 0xe8, 0x11, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x0e, 0x48, 0x83, 0xc4, 0x20, 0x5e, 0xe9}}};
        if (!g || getGameVersion() != KEROSENE_GAME_BUILD) { util::log("pins: another game build: the pins have no names of their own"); return uintptr_t(0); }
        for (const Site& x : sites) {
            uint8_t is[24] = {};
            if (!peek(g + x.at, is, x.want.size()) || memcmp(is, x.want.data(), x.want.size()) != 0) {
                util::log("pins: the game's code at %08X isn't as expected: the pins have no names of their own", unsigned(x.at));
                return uintptr_t(0);
            }
        }
        return g;
    }();
    return s;
}
bool g_nameBroke = false;
bool nameRaw(uintptr_t g, int handle, const char* text) {
    NC_TRY {
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(g + kManager);
        if (mgr < 0x10000) return false;
        const uintptr_t blip = reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t)>(g + kFromId)(mgr, uint32_t(handle));
        if (blip < 0x10000 || *reinterpret_cast<const uint32_t*>(blip + 0x140) != uint32_t(handle)) return false;  // +140: its own number
        alignas(16) uint8_t tmp[32] = {};
        reinterpret_cast<void* (*)(void*, const char*, uint8_t)>(g + kTextMake)(tmp, text, 1);
        reinterpret_cast<void (*)(uintptr_t, const void*)>(g + kTextSet)(blip, tmp);
        reinterpret_cast<void (*)(void*)>(g + kTextFree)(tmp);
        return true;
    } NC_EXCEPT(EXCEPTION_EXECUTE_HANDLER) { g_nameBroke = true; return false; }
    return false;
}
bool setName(int handle, const std::string& name) {
    if (g_nameBroke || !handle || name.empty()) return false;
    const uintptr_t g = nameBase();
    if (!g) return false;
    std::string clean;
    for (char c : name) if (c != '~' && c != '<' && c != '>') clean += c;  // the game reads those as markup
    const bool ok = nameRaw(g, handle, clean.c_str());
    if (g_nameBroke) util::log("pins: naming a pin failed: no more names this session");
    return ok;
}

// ---- which ones you have found -------------------------------------------------------------------------------------------------
// Most spots have the game's key. Flamingos, hoops, doubloons and meteorites have keys too, but the game doesn't say which key is which
// spot: when one more of a kind counts as found while you stand by a spot, that spot's key is known from then on (kept in a file of ours).
enum class Way : uint8_t { Keyed, Learnt, Place };  // Place: a shop, an ATM...: nothing the game counts one by one
bool g_show[kKinds] = {};
Way g_way[kKinds];
uint32_t g_key[kSpotCount];
constexpr uint32_t kByHand = 0xFFFFFFFFu;  // taken off the map by you
int8_t g_found[kSpotCount];                // -1 not asked yet, 0 no, 1 yes
bool g_complete[kKinds] = {};              // the game has every one of the kind as found

std::wstring file(const wchar_t* name) { return util::dataDir() + name; }
void saveKnown() {
    std::string s;
    for (int i = 0; i < kSpotCount; ++i)
        if (!kSpots[i].key && g_key[i]) s += util::fmt("%d %.1f %.1f %08X\n", int(kSpots[i].group), kSpots[i].x, kSpots[i].y, g_key[i]);
        else if (kSpots[i].key && g_key[i] == kByHand) s += util::fmt("%d %.1f %.1f %08X\n", int(kSpots[i].group), kSpots[i].x, kSpots[i].y, kByHand);
    util::writeFileSoon(file(L"map-pins.txt"), s);
}
void loadKnown() {
    for (const std::string& l : util::readLines(file(L"map-pins.txt"))) {
        int g = -1;
        float x = 0, y = 0;
        unsigned key = 0;
        if (sscanf(l.c_str(), "%d %f %f %x", &g, &x, &y, &key) != 4 || !key) continue;
        for (int i = 0; i < kSpotCount; ++i)
            if (kSpots[i].group == g && std::fabs(kSpots[i].x - x) < 0.2f && std::fabs(kSpots[i].y - y) < 0.2f && (!kSpots[i].key || key == kByHand)) { g_key[i] = key; break; }
    }
}
void setup() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    bool keyed[kKinds] = {};
    for (int i = 0; i < kSpotCount; ++i) {
        g_key[i] = kSpots[i].key;
        g_found[i] = -1;
        keyed[kSpots[i].group] |= kSpots[i].key != 0;
    }
    for (int g = 0; g < kKinds; ++g) {
        const std::string n = kGroups[g].name;
        g_way[g] = keyed[g] ? Way::Keyed : n == "Flamingos" || n == "Hoops" || n == "Doubloons" || n == "Meteorites" ? Way::Learnt : Way::Place;
    }
    loadKnown();
}
int askKey(uint32_t key) { return askOk() && vh::invoke<uint32_t>(kCategory, key) ? vh::invoke<int>(kFoundCount, key) : -1; }  // collect.cpp's found()
void ask(int i) {
    if (g_key[i] == kByHand) g_found[i] = 1;
    else g_found[i] = g_key[i] && askKey(g_key[i]) > 0 ? 1 : 0;
}
// One the pins can stand for: in a kind the game counts by key, a spot without a key would never leave.
bool usable(int i) { return g_way[kSpots[i].group] != Way::Keyed || kSpots[i].key; }
bool missing(int i) { return usable(i) && g_found[i] == 0 && !g_complete[kSpots[i].group]; }
float far2(int i, const Vector3& at) { const float dx = kSpots[i].x - at.x, dy = kSpots[i].y - at.y; return dx * dx + dy * dy; }

// Every spot of the kinds in use is asked in turn; the ones near you at every look.
int g_cursor = 0;
void askSome(const Vector3& at, const bool* use, int budget) {
    for (int n = 0; n < kSpotCount && budget > 0; ++n) {
        const int i = g_cursor;
        g_cursor = (g_cursor + 1) % kSpotCount;
        if (use[kSpots[i].group]) ask(i), --budget;
    }
    for (int i = 0; i < kSpotCount; ++i) if (use[kSpots[i].group] && far2(i, at) < 55.f * 55.f) ask(i);
}
void askAll(const bool* use) { for (int i = 0; i < kSpotCount; ++i) if (use[kSpots[i].group]) ask(i); }

// The one key that is found now and wasn't before; -1 for none or more than one.
int oneNew(const std::vector<uint8_t>& before, const std::vector<uint8_t>& now) {
    int at = -1;
    if (before.size() != now.size()) return -1;
    for (size_t i = 0; i < now.size(); ++i) {
        if (before[i] || !now[i]) continue;
        if (at >= 0) return -1;
        at = int(i);
    }
    return at;
}
void learn(const Vector3& at, const bool* use, double now) {
    static std::vector<uint8_t> s_before[kKinds];
    static double s_at[kKinds] = {}, s_full[kKinds] = {};
    bool turn = false;  // one far kind a turn: reading a whole kind takes a few milliseconds
    for (int g = 0; g < kKinds; ++g) {
        if (!use[g] || g_way[g] != Way::Learnt) { s_before[g].clear(); continue; }
        int spot = -1;
        float best = 80.f * 80.f;
        for (int i = 0; i < kSpotCount; ++i)
            if (kSpots[i].group == g && !g_key[i]) if (const float d = far2(i, at); d < best) best = d, spot = i;
        if (spot < 0 && now < s_full[g]) { s_before[g].clear(); continue; }
        if (spot < 0) { if (turn) continue; turn = true; }
        s_full[g] = now + 30.0;
        const std::vector<uint32_t>& keys = collect::keys(g);
        std::vector<uint8_t> found(keys.size());
        size_t n = 0;
        for (size_t k = 0; k < keys.size(); ++k) n += found[k] = askKey(keys[k]) > 0;
        g_complete[g] = !keys.empty() && n == keys.size();
        if (spot >= 0 && now - s_at[g] < 3.0) {
            const int k = oneNew(s_before[g], found);
            if (k >= 0 && std::none_of(g_key, g_key + kSpotCount, [&](uint32_t x) { return x == keys[size_t(k)]; })) {
                g_key[spot] = keys[size_t(k)];
                g_found[spot] = 1;
                util::log("pins: %s: the one %.0f m away is %08X", kGroups[g].name, std::sqrt(best), g_key[spot]);
                saveKnown();
            }
        }
        s_before[g] = std::move(found);
        s_at[g] = now;
    }
}

// ---- the pins on the map -------------------------------------------------------------------------------------------------------
struct Pin { int spot = -1, handle = 0; };
std::vector<Pin> g_pins;
std::vector<int> g_queue;   // spots still to be put on the map
int g_most = 200, g_room = 350;  // at once: what you set, and what the map took
double g_retryAt = 0, g_planAt = 0, g_askAt = 0, g_checkAt = 0, g_saveAt = 0, g_peak = 0;
size_t g_check = 0;
bool g_write = false;

bool alive(int handle) { return handle && yes(vh::invoke<BOOL>(kBlipExists, handle)); }
// Still ours? After another save is loaded the game may have given its number to a blip of its own (blip_tracker.h).
bool ours(int handle, float x, float y) {
    if (!alive(handle)) return false;
    const Vector3 p = vh::invoke<Vector3>(kGetBlipCoords, handle);
    return std::isfinite(p.x) && std::isfinite(p.y) && std::fabs(p.x - x) < 1.f && std::fabs(p.y - y) < 1.f;
}
void removeAt(int handle, float x, float y) {
    if (!ours(handle, x, y)) return;
    alignas(16) uint64_t cell[2] = {uint64_t(uint32_t(handle)), 0};
    HUD::REMOVE_BLIP(Any(reinterpret_cast<uintptr_t>(cell)));
}
void take(Pin& p) { removeAt(p.handle, kSpots[p.spot].x, kSpots[p.spot].y); p.handle = 0; }

// The numbers of the pins on the map, for a copy of the menu that comes after this one (a reload, or a crash of the menu alone).
std::string handles() {
    std::string s = util::gameSessionId() + "\n";
    for (const Pin& p : g_pins) s += util::fmt("%d %.2f %.2f\n", p.handle, kSpots[p.spot].x, kSpots[p.spot].y);
    return s;
}
int cleanLeft() {
    const std::vector<std::string> l = util::readLines(file(L"map-pins-active.txt"));
    if (l.size() < 2 || util::trim(l[0]) != util::trim(util::gameSessionId())) return 0;  // another run of the game: they went with it
    int n = 0;
    for (size_t i = 1; i < l.size(); ++i) {
        int h = 0;
        float x = 0, y = 0;
        if (sscanf(l[i].c_str(), "%d %f %f", &h, &x, &y) != 3 || !ours(h, x, y)) continue;
        removeAt(h, x, y);
        ++n;
    }
    if (n) util::log("pins: %d left on the map from before the reload are gone", n);
    util::writeFileSoon(file(L"map-pins-active.txt"), "");
    return n;
}
void takeAll() {
    if (g_pins.empty() && g_queue.empty()) return;
    for (Pin& p : g_pins) take(p);
    g_pins.clear();
    g_queue.clear();
    g_write = false;
    util::writeFileSoon(file(L"map-pins-active.txt"), "");
}
void unloading() {  // natives work, nothing may wait
    for (Pin& p : g_pins) take(p);
    g_pins.clear();
    util::writeFile(file(L"map-pins-active.txt"), "");
}
int create(int i) {
    const Spot& s = kSpots[i];
    const int h = MAP::BLIP_ADD_FOR_COORDS(kStyle, game::vec(s.x, s.y, s.z));
    if (h == 0 || h == -1 || !alive(h)) return 0;
    for (const Pin& p : g_pins) if (p.handle == h) return 0;
    const Look& k = kLooks[s.group];
    HUD::SET_BLIP_SPRITE(h, util::joaat(k.icon), FALSE);
    MAP::BLIP_ADD_MODIFIER(h, kNoMinimapEdge);
    MAP::BLIP_ADD_MODIFIER(h, kWideZoom);
    MAP::BLIP_ADD_MODIFIER(h, k.colour);
    setName(h, *s.name ? std::string(s.name) : i18n::tr(kGroups[s.group].name));
    return h;
}
bool anyOn() { return std::any_of(g_show, g_show + kKinds, [](bool b) { return b; }); }

// Which ones should be on the map: the nearest you still need, up to the most at once. One that is there already stays unless clearly farther.
void plan(const Vector3& at) {
    std::vector<uint8_t> there(kSpotCount), want(kSpotCount);
    for (const Pin& p : g_pins) there[size_t(p.spot)] = 1;
    std::vector<std::pair<float, int>> v;
    for (int i = 0; i < kSpotCount; ++i) if (g_show[kSpots[i].group] && missing(i)) v.push_back({far2(i, at) * (there[size_t(i)] ? 0.8f : 1.f), i});
    const size_t most = size_t(std::clamp(std::min(g_most, g_room), 0, 350));
    std::sort(v.begin(), v.end());
    if (v.size() > most) v.resize(most);
    for (const auto& e : v) want[size_t(e.second)] = 1;
    int gone = 0;
    for (size_t i = 0; i < g_pins.size() && gone < kRemovePerTick;) {
        if (want[size_t(g_pins[i].spot)]) { ++i; continue; }
        take(g_pins[i]);
        g_pins[i] = g_pins.back();
        g_pins.pop_back();
        g_write = true;
        ++gone;
    }
    if (gone == kRemovePerTick) g_planAt = 0;  // the rest next frame
    g_queue.clear();
    for (size_t k = v.size(); k-- > 0;) if (!there[size_t(v[k].second)]) g_queue.push_back(v[k].second);  // the nearest last: taken from the back
}
void advance(double now) {
    const double until = util::now() + kSlice;
    if (now >= g_checkAt) {  // still there?
        g_checkAt = now + 0.1;
        for (int n = 0; n < kCheckPerTick && !g_pins.empty(); ++n) {
            if (g_check >= g_pins.size()) { g_check = 0; if (n) break; }
            if (alive(g_pins[g_check].handle)) { ++g_check; continue; }
            g_pins[g_check] = g_pins.back();
            g_pins.pop_back();
            g_write = true;
            g_planAt = 0;
        }
    }
    if (now >= g_retryAt)
        for (int n = 0; n < kCreatePerTick && !g_queue.empty() && util::now() < until; ++n) {
            const int i = g_queue.back();
            g_queue.pop_back();
            if (g_pins.size() >= size_t(std::min(g_most, g_room))) { g_planAt = 0; break; }  // the ones to go aren't all gone yet
            const int h = create(i);
            if (h) { g_pins.push_back({i, h}); g_write = true; continue; }
            // The map takes no more: leave some room for the game's own.
            g_retryAt = now + 5.0;
            if (g_pins.size() > 25) g_room = int(g_pins.size()) - 25;
            util::log("pins: the map took no more after %d: %d at most from now on", int(g_pins.size()), g_room);
            g_planAt = 0;
            break;
        }
    if (g_write && now >= g_saveAt) {
        g_write = false;
        g_saveAt = now + 0.25;
        util::writeFileSoon(file(L"map-pins-active.txt"), handles());
    }
}

// ---- the way there -------------------------------------------------------------------------------------------------------------
// route_plan.h: the stops nearest to the player, in an order without needless back and forth.
struct TourPoint { double x = 0, y = 0; int id = -1; };
double tourLength(const std::vector<TourPoint>& stops, double sx, double sy) {
    double n = 0, x = sx, y = sy;
    for (const TourPoint& p : stops) {
        n += std::hypot(p.x - x, p.y - y);
        x = p.x;
        y = p.y;
    }
    return n;
}
std::vector<TourPoint> planTour(std::vector<TourPoint> pts, double sx, double sy, size_t maxStops) {
    const auto dist = [&](const TourPoint& p) { return std::hypot(p.x - sx, p.y - sy); };
    std::sort(pts.begin(), pts.end(), [&](const TourPoint& a, const TourPoint& b) {
        const double da = dist(a), db = dist(b);
        return da != db ? da < db : a.id < b.id;
    });
    if (pts.size() > maxStops) pts.resize(maxStops);
    std::vector<TourPoint> stops;
    double x = sx, y = sy;
    while (!pts.empty()) {
        size_t best = 0;
        double bestD = 0;
        for (size_t i = 0; i < pts.size(); ++i) {
            const double d = std::hypot(pts[i].x - x, pts[i].y - y);
            if (i == 0 || d < bestD || (d == bestD && pts[i].id < pts[best].id)) best = i, bestD = d;
        }
        stops.push_back(pts[best]);
        x = pts[best].x;
        y = pts[best].y;
        pts.erase(pts.begin() + long(best));
    }
    for (int round = 0; round < 50; ++round) {  // any stretch that's shorter the other way round is turned, until none is
        bool better = false;
        for (size_t i = 0; i + 1 < stops.size(); ++i)
            for (size_t j = i + 1; j < stops.size(); ++j) {
                std::vector<TourPoint> tried = stops;
                std::reverse(tried.begin() + long(i), tried.begin() + long(j) + 1);
                if (tourLength(tried, sx, sy) < tourLength(stops, sx, sy) - 1.0) stops = std::move(tried), better = true;
            }
        if (!better) break;
    }
    return stops;
}
constexpr float kReach = 40.f, kLeft = 90.f;  // a stop is reached within, and behind you past, this many metres
bool g_tour = false, g_reached = false;
int g_stop = -1, g_stopNo = 0, g_stopCount = 0;
double g_setAt = 0, g_routeAt = 0;
std::vector<int> g_stops;                    // what's left of the tour
std::vector<uint8_t> g_passed(kSpotCount);   // stops behind you on this tour

bool waypoint(Vector3* at) {
    if (!yes(vh::invoke<BOOL>(kWaypointOn))) return false;
    *at = vh::invoke<Vector3>(kWaypointAt);
    return true;
}
void setWaypoint(float x, float y, float z) { vh::invoke<void>(kSetWaypoint, x, y, z, 0); }  // separate numbers, not a vector
void clearRoute() {
    Vector3 w;
    if (g_stop >= 0 && routeOk() && waypoint(&w) && far2(g_stop, w) < 15.f * 15.f) vh::invoke<void>(kWaypointOff);  // yours stays
    g_stop = -1;
    g_reached = false;
}
void endTour() {
    g_tour = false;
    g_stops.clear();
    std::fill(g_passed.begin(), g_passed.end(), uint8_t(0));
    clearRoute();
}
// The kinds a route looks at: those on the map, or with none on, everything the game counts.
void routeKinds(bool* use) { const bool any = anyOn(); for (int g = 0; g < kKinds; ++g) use[g] = any ? g_show[g] : g_way[g] != Way::Place; }
std::string nameOf(int i) { return *kSpots[i].name ? std::string(kSpots[i].name) : i18n::tr(kGroups[kSpots[i].group].name); }
void routeTo(int i, const Vector3& at) {
    g_stop = i;
    g_reached = false;
    g_setAt = util::now();
    setWaypoint(kSpots[i].x, kSpots[i].y, at.z);
    const std::string leg = g_tour ? util::fmt(i18n::tr("Stop %d of %d: ").c_str(), g_stopNo, g_stopCount) : std::string();
    util::notify("%s%s, %.0f m", leg.c_str(), nameOf(i).c_str(), std::sqrt(far2(i, at)));
}
bool ready(bool* use) {
    if (!routeOk()) { util::notify("Routes don't work in this game build"); return false; }
    if (!game::exists(game::me()) || loading()) { util::notify("Not right now"); return false; }
    setup();
    routeKinds(use);
    askAll(use);
    learn(game::coords(game::me()), use, util::now());
    return true;
}
void routeNearest() {
    bool use[kKinds];
    if (!ready(use)) return;
    if (g_tour) endTour();
    const Vector3 at = game::coords(game::me());
    int best = -1;
    for (int i = 0; i < kSpotCount; ++i) if (use[kSpots[i].group] && missing(i) && (best < 0 || far2(i, at) < far2(best, at))) best = i;
    if (best < 0) return util::notify("Nothing left to find there");
    routeTo(best, at);
}
bool planStops(const Vector3& at) {
    bool use[kKinds];
    routeKinds(use);
    std::vector<TourPoint> pts;
    for (int i = 0; i < kSpotCount; ++i) if (use[kSpots[i].group] && missing(i) && !g_passed[size_t(i)]) pts.push_back({kSpots[i].x, kSpots[i].y, i});
    g_stops.clear();
    for (const TourPoint& p : planTour(std::move(pts), at.x, at.y, 10)) g_stops.push_back(p.id);
    g_stopNo = 0;
    g_stopCount = int(g_stops.size());
    return !g_stops.empty();
}
void nextStop(const Vector3& at) {
    g_stops.erase(std::remove_if(g_stops.begin(), g_stops.end(), [](int i) { return !missing(i) || g_passed[size_t(i)]; }), g_stops.end());
    if (g_stops.empty()) { util::notify("That was the last stop"); return endTour(); }
    // The nearest of the stops left from where you are now: the planned order is the shortest in all, but from a stop it may pass a nearer one.
    const auto it = std::min_element(g_stops.begin(), g_stops.end(), [&](int a, int b) { return far2(a, at) < far2(b, at); });
    const int i = *it;
    g_stops.erase(it);
    ++g_stopNo;
    routeTo(i, at);
}
void tourSwitch() {
    if (!g_tour) return endTour();
    bool use[kKinds];
    if (!ready(use)) { g_tour = false; return; }
    std::fill(g_passed.begin(), g_passed.end(), uint8_t(0));
    clearRoute();
    const Vector3 at = game::coords(game::me());
    if (!planStops(at)) { g_tour = false; return util::notify("Nothing left to find there"); }
    nextStop(at);
}
void followRoute(const Vector3& at, double now) {
    if (g_stop < 0 || now - g_setAt < 2.0) return;
    Vector3 w;
    if (waypoint(&w) && far2(g_stop, w) > 15.f * 15.f) {  // you picked another place: that one is yours
        const bool tour = g_tour;
        g_stop = -1;
        endTour();
        if (tour) util::notify("Your own waypoint: the tour is over");
        return;
    }
    ask(g_stop);
    bool next = !missing(g_stop);
    const float d = std::sqrt(far2(g_stop, at));
    if (d < kReach) g_reached = true;
    else if (g_reached && d > kLeft) next = true;  // behind you, found or not
    if (!next) return;
    g_passed[size_t(g_stop)] = 1;
    clearRoute();
    if (g_tour) nextStop(at);
}

// ---- by hand -------------------------------------------------------------------------------------------------------------------
void takeNearest() {
    setup();
    const Vector3 at = game::coords(game::me());
    int best = -1;
    for (const Pin& p : g_pins) if (missing(p.spot) && (best < 0 || far2(p.spot, at) < far2(best, at))) best = p.spot;
    if (best < 0) return util::notify("There is no pin on the map");
    g_key[best] = kByHand;
    g_found[best] = 1;
    g_planAt = 0;
    saveKnown();
    util::notify("%s, %.0f m: off the map", nameOf(best).c_str(), std::sqrt(far2(best, at)));
}
void handBack() {
    setup();
    int n = 0;
    for (int i = 0; i < kSpotCount; ++i) if (g_key[i] == kByHand) g_key[i] = kSpots[i].key, g_found[i] = -1, ++n;
    if (n) saveKnown();
    util::notify("%d back", n);
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
void all(bool on) { for (bool& b : g_show) b = on; g_planAt = 0; }
bool g_started = false;
}  // namespace

void install() {
    setup();
    util::onPluginUnload(unloading);
    const int id = ui::create("Map Pins");
    ui::get(id)
        .action("Route to the Nearest", "Sets your waypoint to the nearest one you still need, of the kinds switched on here. With none on, of everything the game counts.", routeNearest)
        .toggle("Tour of the Next Ten", &g_tour, "Your waypoint goes from one missing thing to the next. Your own waypoint ends it.", tourSwitch)
        .noSave()
        .integer("Most Pins at Once", &g_most, 50, 350, 50, "%d", "The nearest ones come first, and they change as you travel.", [] { g_planAt = 0; })
        .action("All", "Pins for every kind below.", [] { all(true); })
        .action("None", "Takes every pin off the map.", [] { all(false); });
    ui::get(id).info("---- Leave the Map When Found ----", "");
    for (int g = 0; g < kKinds; ++g)
        if (g_way[g] == Way::Keyed) ui::get(id).toggle(kGroups[g].name, &g_show[g], "The ones you still need, on the map and the minimap.", [] { g_planAt = 0; });
    ui::get(id).info("---- Found From Now On ----", "The game counts these but not where: a pin goes when you find it with its kind switched on.");
    for (int g = 0; g < kKinds; ++g)
        if (g_way[g] == Way::Learnt) ui::get(id).toggle(kGroups[g].name, &g_show[g], "A pin goes when you find it. For one you found earlier, use Take Off the Nearest Pin.", [] { g_planAt = 0; });
    ui::get(id).info("---- Places ----", "Always there: the game doesn't count these one by one.");
    for (int g = 0; g < kKinds; ++g)
        if (g_way[g] == Way::Place) ui::get(id).toggle(kGroups[g].name, &g_show[g], "Stays on the map until you take the pin off.", [] { g_planAt = 0; });
    ui::get(id)
        .action("Take Off the Nearest Pin", "For one you're done with. Only the pin goes, nothing changes in your game.", takeNearest)
        .action("Bring Back Pins You Took Off", "All of them.", handBack);
    const int home = pageOf("Collectibles");
    if (home >= 0) ui::get(home).link("Map Pins", id, "Collectables on the game's own map and minimap, and a route to the nearest one you need.");
    else util::log("pins: the Collectibles page isn't there, so Map Pins has no way in");
}

void tick(double now) {
    if (g_started && !anyOn() && g_pins.empty() && g_queue.empty() && g_stop < 0) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    if (!g_started) {
        g_started = true;
        if (blipsOk()) cleanLeft();
        return;
    }
    static bool s_loading = false;
    if (loading()) {  // another save has other finds, and none of our pins
        if (!s_loading) {
            s_loading = true;
            takeAll();
            g_stop = -1;
            endTour();
            for (int8_t& f : g_found) f = -1;
            for (bool& c : g_complete) c = false;
        }
        return;
    }
    s_loading = false;
    const double t0 = util::now();
    const Vector3 at = game::coords(me);
    bool use[kKinds];
    for (int g = 0; g < kKinds; ++g) use[g] = g_show[g];
    if (g_stop >= 0) {
        bool way[kKinds];
        routeKinds(way);
        for (int g = 0; g < kKinds; ++g) use[g] = use[g] || way[g];
    }
    const auto took = [](int) {};
    // What's new is asked at once, a slice a frame; then everything in turn.
    int left = 64;
    for (int i = 0; i < kSpotCount && left > 0; ++i) if (use[kSpots[i].group] && g_found[i] < 0) ask(i), --left;
    took(0);
    if (left < 64) g_planAt = std::min(g_planAt, now + 0.2);
    if (now >= g_askAt) {
        g_askAt = now + 0.8;
        askSome(at, use, kReadPerTurn);
        learn(at, use, now);
    }
    took(1);
    if (blipsOk()) {
        if (ui::settings.cleanMode) takeAll();
        else {
            if (now >= g_planAt) { g_planAt = now + 0.85; plan(at); }
            took(2);
            advance(now);
            took(3);
        }
    }
    if (routeOk() && now >= g_routeAt) { g_routeAt = now + 0.5; followRoute(at, now); }
    took(4);
    g_peak = std::max(g_peak, util::now() - t0);
}

bool ourStop(const Vector3& at) { return g_stop >= 0 && routeOk() && far2(g_stop, at) < 15.f * 15.f; }  // for Teleport by Map Click
void off() {
    all(false);
    takeAll();
    endTour();
}

}  // namespace nocat::ported_pins
