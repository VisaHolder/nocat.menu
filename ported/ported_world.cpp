// The world: water that floods the streets, boats and swimmers without a map edge, easy fishing. The streets' traffic is in
// ported_world_traffic.cpp. All MIT; the licences are in licenses/ported/world.txt.
//   Flooded streets (Water Level, Tsunami)   VI-SeaLevel, IkBrian, 1bef267           github.com/IkBrian/VI-SeaLevel  (its src/mod.cpp)
//   No edge for boats and swimming           No Man's Sea, Victorcin, bc926a6        its nms_core.h: the box's flag only
//   Easy Fishing                             EasyFishing, EasyFishing Contributors, 5356af6   its EasyFishing.cpp
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

namespace nocat::ported_world {
void streetsInstall();  // ported_world_traffic.cpp
void streetsTick(double now);
void streetsOff();
namespace {
// ---- the game's memory: ReadProcessMemory answers false where a plain read would fault ----
bool rd(uintptr_t at, void* out, size_t n) {
    SIZE_T done = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &done) && done == n;
}
bool wr(uintptr_t at, const void* in, size_t n) {
    SIZE_T done = 0;
    return at >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), in, n, &done) && done == n;
}
template <class T> T rdOr(uintptr_t at, T other = T{}) { T v{}; return rd(at, &v, sizeof v) ? v : other; }
uintptr_t base() {  // 0: not the build these places were found in
    static const uintptr_t b = [] {
        const uintptr_t g = reinterpret_cast<uintptr_t>(getGameBase());
        const uint32_t pe = g ? rdOr<uint32_t>(g + 0x3C) : 0;
        return pe && pe < 0x1000 && rdOr<uint32_t>(g + pe + 8) == KEROSENE_GAME_BUILD && rdOr<uint32_t>(g + pe + 0x50) >= 0x0B06D000u ? g : uintptr_t(0);
    }();
    return b;
}
bool same(uintptr_t rva, const uint8_t* want, size_t n) {
    uint8_t got[64];
    return base() && n <= sizeof got && rd(base() + rva, got, n) && !memcmp(got, want, n);
}
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (ui::get(i).title == title) return i; return -1; }
int rowOf(int page, const char* key) {
    if (page < 0) return -1;
    const std::vector<ui::Item>& all = ui::get(page).items;
    for (size_t i = 0; i < all.size(); ++i) if (all[i].label == key) return int(i);
    return -1;
}

// ======== the sea on the streets (VI-SeaLevel) ========
// The game adds one height offset to every water surface it draws, swims in and floats boats on. Water Level and the Tsunami move that
// offset. Water only exists where the game's water table has an area, so dry land can't flood by the offset alone: while the sea is up,
// full-tile sea areas are laid over the tiles around the player, and moved along with them.
namespace sea {
// kSeaOffset: the float every water query adds to the water's own height (written by a one-line setter at kSetter). kHorizon: the far
// ocean's height. kWaterManager: the water table.
constexpr uintptr_t kSeaOffset = 0x0A91D744, kHorizon = 0x0856F194, kWaterManager = 0x092DB3B0, kSetter = 0x04AA1D90;
constexpr uint8_t kSetterCode[] = {0xC5, 0xFA, 0x11, 0x05, 0xAC, 0xB9, 0xE7, 0x05, 0xC3};  // vmovss [kSeaOffset], xmm0; ret
// the water table: +0 the areas (0x2C bytes each), +8 how many, +0xA room for (0x1C40 at load), +0x130 loaded,
// +0x138 the 60 x 68 tiles (12 bytes: min z, max z, int16 count, int16 first area); +0xC150 0 = rebuild the
// GPU copy of the sloped areas (the game does it and sets 1)
constexpr uintptr_t kAreas = 0x0, kCount = 0x8, kRoom = 0xA, kLoaded = 0x130, kTiles = 0x138, kRebuilt = 0xC150;
constexpr int kTilesX = 60, kTilesY = 68, kTileSize = 512;
constexpr float kGridX = -19456.0f, kGridY = -17408.0f;
constexpr size_t kArea = 0x2C, kTile = 0xC, kTileBytes = size_t(kTilesX) * kTilesY * kTile;
constexpr uint16_t kMaxRoom = 0x1C40;
// an area: int16 min x, min y, max x, max y at 0; height at 0x18; type at 0x1C (0 water); 0x28 1 = sea; 0x29 flags
constexpr size_t kAreaZ = 0x18, kAreaType = 0x1C, kAreaSea = 0x28, kAreaFlags = 0x29;
constexpr int kRadius = 3;    // tiles are picked within 7 x 7 around the player, nearest first
constexpr int kMinSlots = 4;  // fewer free slots than this: no flood areas

struct Tile { int x, y; bool operator==(const Tile& o) const { return x == o.x && y == o.y; } };
Tile tileOf(float x, float y) {
    const int tx = int(std::floor((x - kGridX) / kTileSize)), ty = int(std::floor((y - kGridY) / kTileSize));
    return {std::clamp(tx, 0, kTilesX - 1), std::clamp(ty, 0, kTilesY - 1)};
}
void tileBounds(Tile t, int16_t out[4]) {
    out[0] = int16_t(t.x * kTileSize + kGridX);
    out[1] = int16_t(t.y * kTileSize + kGridY);
    out[2] = int16_t((t.x + 1) * kTileSize + kGridX);
    out[3] = int16_t((t.y + 1) * kTileSize + kGridY);
}
std::vector<Tile> nearestTiles(float x, float y, int radius, int count) {
    const Tile c = tileOf(x, y);
    std::vector<std::pair<float, Tile>> all;
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dy = -radius; dy <= radius; ++dy) {
            const Tile t{c.x + dx, c.y + dy};
            if (t.x < 0 || t.x >= kTilesX || t.y < 0 || t.y >= kTilesY) continue;
            const float mx = kGridX + (t.x + 0.5f) * kTileSize - x, my = kGridY + (t.y + 0.5f) * kTileSize - y;
            all.push_back({mx * mx + my * my, t});
        }
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Tile> out;
    for (const auto& one : all)
        if (int(out.size()) < count) out.push_back(one.second);
    return out;
}

// ---- the water table, as found and as we left it ----
struct Saved {
    uintptr_t table = 0, areas = 0;
    uint16_t count = 0, room = 0;
    std::vector<uint8_t> tiles;  // all 60 x 68 tiles before we touched any
    std::vector<uint8_t> tail;   // the unused area slots we write into
    std::vector<uint8_t> ours;   // what we wrote there
    uint8_t sea[kArea] = {};     // a sea area of the game's, our pattern
    int slots = 0, n = 0;        // how many tail slots we may use, and do
    bool placed = false;
    Tile centre{};
    float placedAt = 0;
};
Saved g_saved;
bool g_live = false, g_horizonSaved = false;
float g_horizonWas = 0, g_written = 0;
double g_nextHorizon = 0, g_nextSave = 0, g_lowSince = 0, g_backSince = 0;
uintptr_t g_seenTable = 0;
float* g_row = nullptr;                    // Water Level's value (extras_vision.cpp)
std::function<void()> g_rowChanged;        // what that row does on a change
std::function<std::string()> g_wave;       // the Tsunami row's text: not empty while it runs
int g_preset = 2;
float g_presetSeen = 0;
struct Preset { const char* name; float level; };
constexpr Preset kPresets[] = {{"Drained", -40.f}, {"Normal", 0.f}, {"Wet Streets", 2.f}, {"Flooded", 6.f}, {"Deep", 15.f}, {"Rooftops", 35.f}, {"Atlantis", 80.f}};

bool ready() {
    static const bool ok = [] {
        const bool good = same(kSetter, kSetterCode, sizeof kSetterCode);
        if (!good) util::log("flood: the sea's code isn't where 1.0.2.1 has it: Water Level only moves the sea, no streets");
        return good;
    }();
    return ok;
}
uintptr_t table() { return rdOr<uintptr_t>(base() + kWaterManager); }
bool loaded(uintptr_t t) { return t && rdOr<uint8_t>(t + kLoaded) == 1; }
// what we laid down is still what's there (the game didn't read its water again since)
bool intact() {
    const Saved& s = g_saved;
    if (!s.placed || table() != s.table || rdOr<uintptr_t>(s.table + kAreas) != s.areas || rdOr<uint16_t>(s.table + kCount) != uint16_t(s.count + s.n)) return false;
    uint8_t first[kArea];
    return s.ours.size() >= kArea && rd(s.areas + s.count * kArea, first, kArea) && !memcmp(first, s.ours.data(), kArea);
}

// a copy of what we will change, the first time the sea goes up on this table
bool save(uintptr_t t) {
    Saved s;
    s.table = t;
    if (!rd(t + kAreas, &s.areas, 8) || !rd(t + kCount, &s.count, 2) || !rd(t + kRoom, &s.room, 2)) return false;
    if (s.areas < 0x10000 || s.count == 0 || s.count > s.room || s.room > kMaxRoom) return false;
    const int spare = s.room - s.count;  // the game reserves room for 0x1C40 areas and uses most of it
    const int most = (2 * kRadius + 1) * (2 * kRadius + 1);
    s.slots = spare >= kMinSlots ? std::min(spare, most) : 0;
    if (!s.slots) {
        util::log("flood: the water table has no room for flood areas (%u of %u used): only the sea's height changes", s.count, s.room);
        g_saved = std::move(s);
        return true;
    }
    s.tiles.resize(kTileBytes);
    s.tail.resize(size_t(s.slots) * kArea);
    if (!rd(t + kTiles, s.tiles.data(), s.tiles.size()) || !rd(s.areas + s.count * kArea, s.tail.data(), s.tail.size())) return false;
    // the pattern: the first plain, flat sea area of the game's own
    std::vector<uint8_t> all(size_t(s.count) * kArea);
    if (!rd(s.areas, all.data(), all.size())) return false;
    bool found = false;
    for (size_t i = 0; i < s.count && !found; ++i) {
        const uint8_t* a = all.data() + i * kArea;
        if (a[kAreaType] == 0 && a[kAreaSea] == 1 && !(a[kAreaFlags] & 8)) {
            memcpy(s.sea, a, kArea);
            found = true;
        }
    }
    float z = 0;
    memcpy(&z, s.sea + kAreaZ, 4);
    if (!found || !std::isfinite(z) || std::fabs(z) > 100.f) {
        util::log("flood: no sea area found in the water table: only the sea's height changes");
        s.slots = 0;
    } else {
        util::log("flood: water table with %u areas, room for %u; %d tiles can flood around you", s.count, s.room, s.slots);
    }
    g_saved = std::move(s);
    return true;
}

// puts the tiles, the area count and the slots back as the game had them
void restore() {
    Saved& s = g_saved;
    if (s.placed && intact()) {  // else the game built a new table: nothing of ours is in it
        wr(s.table + kTiles, s.tiles.data(), s.tiles.size());
        wr(s.table + kCount, &s.count, 2);
        wr(s.areas + s.count * kArea, s.tail.data(), s.tail.size());
        const uint8_t rebuild = 0;
        wr(s.table + kRebuilt, &rebuild, 1);
        util::log("flood: the streets' water is gone, the water table is as it was");
    }
    g_saved = Saved{};
}

// lays full-tile sea areas over the tiles nearest the player (each such tile then holds only that area)
void place(float px, float py, float level) {
    Saved& s = g_saved;
    if (!s.slots) return;
    std::vector<uint8_t> tiles = s.tiles;  // from the game's own tiles each time, so old ones never linger
    std::vector<uint8_t> areas(size_t(s.slots) * kArea);
    int n = 0;
    for (const Tile& t : nearestTiles(px, py, kRadius, s.slots)) {
        uint8_t* a = areas.data() + n * kArea;
        memcpy(a, s.sea, kArea);
        int16_t b[4];
        tileBounds(t, b);
        memcpy(a, b, sizeof b);
        // height, type and flags stay the game's own sea's (other flags lose the open-sea waves); the offset lifts it with the rest of the sea
        float z;
        memcpy(&z, a + kAreaZ, 4);
        uint8_t* cell = tiles.data() + (size_t(t.x) * kTilesY + t.y) * kTile;
        const float lo = std::min(0.0f, z), hi = z + level;
        const int16_t one = 1, first = int16_t(s.count + n);
        memcpy(cell, &lo, 4);
        memcpy(cell + 4, &hi, 4);
        memcpy(cell + 8, &one, 2);
        memcpy(cell + 10, &first, 2);
        ++n;
    }
    // the areas first, then the count, then the tiles that point at them
    const uint16_t count = uint16_t(s.count + n);
    const uint8_t rebuild = 0;
    const bool was = s.placed;
    s.placed = true;  // from the first write on: restore() has to know
    s.n = n;
    s.ours.assign(areas.begin(), areas.begin() + n * kArea);
    s.centre = tileOf(px, py);
    s.placedAt = level;
    if (!wr(s.areas + s.count * kArea, areas.data(), size_t(n) * kArea) || !wr(s.table + kCount, &count, 2) || !wr(s.table + kTiles, tiles.data(), tiles.size()) || !wr(s.table + kRebuilt, &rebuild, 1))
        return util::log("flood: couldn't write the flood areas");
    if (!was) util::log("flood: %d tiles around you", n);
}

void horizonBack() {
    if (g_horizonSaved && table() == g_seenTable) wr(base() + kHorizon, &g_horizonWas, 4);
    g_horizonSaved = false;
}
void stop() {
    if (!g_live) return;
    restore();
    horizonBack();
    g_live = false;
    g_written = 0;
}
// Only our own floods: a mission that moves the sea by itself is left alone.
bool ours() { return (g_row && *g_row != 0.f) || (g_wave && !g_wave().empty()) || weatherfix::missionNow() != 1; }

void tick(double now) {
    if (g_row && *g_row != g_presetSeen) {  // the preset list says what the slider is at
        g_presetSeen = *g_row;
        g_preset = 0;
        for (size_t i = 0; i < std::size(kPresets); ++i) if (std::fabs(kPresets[i].level - g_presetSeen) < 0.01f) g_preset = int(i) + 1;
    }
    if (!base()) return;
    float cur = 0;
    memcpy(&cur, reinterpret_cast<const void*>(base() + kSeaOffset), 4);  // part of the game's image, always there
    const bool moved = std::isfinite(cur) && std::fabs(cur) > 0.001f;
    if (!g_live && (!moved || !ready() || !ours())) return;
    g_live = true;
    if (!std::isfinite(cur)) return stop();
    if (moved) g_backSince = 0;
    else if (!g_backSince) g_backSince = now;
    else if (now - g_backSince > 0.3) return stop();  // the sea is back at its own level

    const uintptr_t t = table();
    if (t != g_seenTable) {  // a world (re)loaded: its horizon is the game's again
        g_seenTable = t;
        g_horizonSaved = false;
    }
    if (!loaded(t)) return;
    if (cur != g_written || now >= g_nextHorizon) {  // the far ocean goes up and down with it
        if (!g_horizonSaved) {
            g_horizonWas = rdOr<float>(base() + kHorizon, NAN);
            g_horizonSaved = std::isfinite(g_horizonWas) && std::fabs(g_horizonWas) < 1000.f;
        }
        const float h = g_horizonWas + cur;
        if (g_horizonSaved) wr(base() + kHorizon, &h, 4);
        g_written = cur;
        g_nextHorizon = now + 0.5;
    }

    // flood areas while the sea is up, on the table the game has now
    if (g_saved.table && (g_saved.table != t || (g_saved.placed && !intact()))) g_saved = Saved{};  // a new table: what we saved is gone with it
    const bool lower = cur <= 0.05f || (g_saved.placed && cur < g_saved.placedAt - 0.5f);
    if (!lower) g_lowSince = 0;
    else if (!g_lowSince) g_lowSince = now;
    const bool settled = lower && now - g_lowSince > 0.3;  // Water Level and the Tsunami can take turns for a few frames
    if (cur <= 0.05f) {
        if (g_saved.placed && settled) restore();
        return;
    }
    if (g_saved.table != t) {
        if (now < g_nextSave) return;
        g_nextSave = now + 1.0;
        if (!save(t)) return;
    }
    if (!g_saved.slots) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) return;
    const Vector3 at = game::coords(me);
    if (!std::isfinite(at.x) || !std::isfinite(at.y)) return;
    if (!g_saved.placed || !(tileOf(at.x, at.y) == g_saved.centre) || cur > g_saved.placedAt + 0.5f || settled) {
        place(at.x, at.y, cur);
        g_lowSince = 0;
    }
}
void unload() {  // nobody is left to bring the offset itself down
    const bool live = g_live;
    stop();
    const float zero = 0.f;
    if (live) wr(base() + kSeaOffset, &zero, 4);
}

void install() {
    const int page = pageOf("Visions & Screen"), at = rowOf(page, "Water Level"), fun = pageOf("More Fun"), wave = rowOf(fun, "Tsunami");
    if (at < 0 || ui::get(page).items[at].type != ui::Type::Float) return util::log("world: the row Water Level is missing");
    ui::Item& row = ui::get(page).items[at];
    g_row = row.f;
    g_rowChanged = row.fn;
    row.fmin = -40.f;
    row.fmax = 120.f;
    row.desc = "Floods the streets around you, or drains the sea so you can walk on its floor. 0 is the game's own.";
    if (wave >= 0) g_wave = ui::get(fun).items[wave].value;
    std::vector<std::string> names = {"Your Own"};
    for (const Preset& p : kPresets) names.push_back(p.name);
    ui::Menu one;
    one.list("Water Preset", &g_preset, names, "Heights to pick from: wet streets, a flooded city, only the rooftops left, or no sea at all.", [] {
           if (g_preset < 1 || !g_row) return;
           *g_row = kPresets[g_preset - 1].level;
           if (g_rowChanged) g_rowChanged();
       }).noSave();
    ui::get(page).items.insert(ui::get(page).items.begin() + at + 1, one.items.front());
}
}  // namespace sea

// ======== no edge of the map for boats and swimmers (No Man's Sea) ========
// Every frame the game looks whether you've left its map, but only while a switch is 1; nothing else reads it. No Flight Limits already
// keeps the play area behind it quiet, so with this off too, boats and swimmers can go on as well.
namespace edge {
constexpr uintptr_t kBoxCodeAt = 0x0097D0D0, kBoxFlag = 0x0A9ADB08;
constexpr uint8_t kBoxCode[16] = {0x56, 0x48, 0x83, 0xEC, 0x40, 0x80, 0x3D, 0x2C, 0x0A, 0x03, 0x0A, 0x01, 0x75, 0x46, 0xC5, 0xF8};
bool* g_limits = nullptr;  // No Flight Limits' switch (ported_drive.cpp)
bool g_taken = false;      // it was 1 and we put it out
bool ready() {
    static const bool ok = [] {
        const bool good = same(kBoxCodeAt, kBoxCode, sizeof kBoxCode);
        if (!good) util::log("map edge: its code isn't where 1.0.2.1 has it: No Flight Limits stays for flying only");
        return good;
    }();
    return ok;
}
void back() {
    const uint8_t one = 1;
    if (g_taken) wr(base() + kBoxFlag, &one, 1);
    g_taken = false;
}
void tick() {
    if (!g_limits || !*g_limits) { if (g_taken) back(); return; }
    if (!ready()) return;
    uint8_t* const flag = reinterpret_cast<uint8_t*>(base() + kBoxFlag);
    if (*flag == 1) { *flag = 0; g_taken = true; }  // the game switches it on with its settings, which can come late
}
void install() {
    int page = -1, at = -1;
    for (int i = 0, n = ui::menuCount(); i < n && at < 0; ++i) if ((at = rowOf(i, "No Flight Limits")) >= 0) page = i;
    if (at < 0 || !ui::get(page).items[at].b) return util::log("world: the row No Flight Limits is missing");
    ui::Item& row = ui::get(page).items[at];
    g_limits = row.b;
    row.desc = "Planes and helicopters go as high and as far as you like, and boats and swimmers can leave the map too. Switch it on before you cross the edge. Very far out the game can crash.";
}
}  // namespace edge

// ======== Easy Fishing ========
namespace fishing {
constexpr uintptr_t kStruggleDrag = 0x9AA2BE9, kReelInput = 0x9AA2C68, kNonStrugglePull = 0x9AA2C74, kPullPayout = 0x9AA2C90, kTensionShake = 0x9AA2D04, kMaxDist = 0x9AA2D18,
                    kMaxDistMs = 0x9AA2D1C, kAngleEscape = 0x9AA30F8;
// 1: SET_FISHING_ROD_FLAGS can't set the "line broken" bit any more, but still clears it
constexpr uint8_t kCtx1[] = {0x8B, 0x50, 0x2C, 0x83, 0xE2, 0xFD, 0x8D, 0x14, 0x4A, 0x89, 0x50, 0x2C}, kNew1[] = {0x90, 0x90, 0x90};
// 2: SET_FISHING_LINE_TENSION always writes 0
constexpr uint8_t kCtx2[] = {0x48, 0x8D, 0x4C, 0x24, 0x20, 0xC5, 0xF8, 0x28, 0xF1, 0xC5, 0xF8, 0x29}, kNew2[] = {0xC5, 0xC8, 0x57, 0xF6};
// 3: a hooked fish (state 9 of the task) doesn't get away on an obstacle
constexpr uint8_t kCtx3[] = {0xE8, 0x52, 0x16, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x24, 0x48, 0x89, 0xF1}, kNew3[] = {0xEB, 0x24};
// 4: GET_FISHING_REEL_INPUT: with a fish hooked, reeling in answers false to the game's script, so its tension never builds up, while the
// task itself still reels. 0x4AB2640..47 stays as it is.
constexpr uint8_t kCtx4A[] = {0x0F, 0xB7, 0x88, 0xC0, 0x03, 0x00, 0x00, 0xF6, 0xC1, 0x40, 0x75, 0x0C, 0x84, 0xC9, 0x78, 0x12};
constexpr uint8_t kNew4A[] = {
    0x0F, 0xB7, 0x88, 0xC0, 0x03, 0x00, 0x00,  // movzx ecx, word ptr [rax+3C0h]
    0x8B, 0x90, 0x08, 0x08, 0x00, 0x00,        // mov   edx, dword ptr [rax+808h]
    0xEB, 0x09,                                // jmp   +9 (to 0x4AB2648)
    0x90                                       // nop
};
constexpr uint8_t kCtx4B[] = {0xC5, 0xFA, 0x10, 0x80, 0x08, 0x08, 0x00, 0x00, 0xEB, 0x15, 0xC5, 0xFA, 0x10, 0x80, 0x08, 0x08, 0x00, 0x00, 0xC4, 0xE2,
                              0x79, 0x18, 0x0D, 0xAD, 0x48, 0x51, 0x01, 0xC5, 0xF8, 0x57, 0xC1, 0xB0, 0x01, 0xC5, 0xFA, 0x11, 0x06, 0xEB, 0xD3};
constexpr uint8_t kNew4B[] = {
    0xF6, 0xC1, 0x40,                    // 648: test cl, 40h (reeling in?)
    0x74, 0x11,                          // 64B: je   65E
    0x8B, 0x80, 0xD0, 0x00, 0x00, 0x00,  // 64D: mov  eax, dword ptr [rax+0D0h]
    0xC1, 0xE8, 0x12,                    // 653: shr  eax, 18
    0x24, 0x7F,                          // 656: and  al, 7Fh
    0x3C, 0x09,                          // 658: cmp  al, 9 (State 9 = Hooked)
    0x74, 0xE4,                          // 65A: je   640 (return false, 0.0f)
    0xEB, 0x0A,                          // 65C: jmp  668 (return true, +speed)
    0x84, 0xC9,                          // 65E: test cl, cl (bit 7 = paying out?)
    0x79, 0xDE,                          // 660: jns  640 (return false, 0.0f)
    0x81, 0xF2, 0x00, 0x00, 0x00, 0x80,  // 662: xor  edx, 80000000h (-speed)
    0x89, 0x16,                          // 668: mov  dword ptr [rsi], edx
    0xB0, 0x01,                          // 66A: mov  al, 1
    0xEB, 0xD4,                          // 66C: jmp  642 (epilogue)
    0x90                                 // 66E: nop
};
static_assert(sizeof kCtx4A == sizeof kNew4A && sizeof kCtx4B == sizeof kNew4B, "the same length");
constexpr uint8_t kMid[] = {0x31, 0xC0, 0x48, 0x83, 0xC4, 0x30, 0x5E, 0xC3};  // between 4A and 4B, not changed

struct Patch { uintptr_t at; const uint8_t* expect; size_t n; uintptr_t to; const uint8_t* want; size_t m; };
constexpr Patch kPatches[] = {
    {0x4AA236D, kCtx1, sizeof kCtx1, 0x4AA2373, kNew1, sizeof kNew1},
    {0x4AA248E, kCtx2, sizeof kCtx2, 0x4AA2493, kNew2, sizeof kNew2},
    {0x2C70069, kCtx3, sizeof kCtx3, 0x2C70070, kNew3, sizeof kNew3},
    {0x4AB2648, kCtx4B, sizeof kCtx4B, 0x4AB2648, kNew4B, sizeof kNew4B},  // B before A, so A never jumps into the old B; back the other way round
    {0x4AB2630, kCtx4A, sizeof kCtx4A, 0x4AB2630, kNew4A, sizeof kNew4A},
};
constexpr int kPatchCount = int(std::size(kPatches));

struct Tunables { float pull = 1, idlePull = 0, reel = 1.5f, dist = 1, shake = 0.5f; uint32_t distMs = 500; uint8_t drag = 0, angle = 1; } g_was;
bool g_on = false, g_live = false, g_dead = false;
float g_speed = 2.2f, g_spedAt = 0;
int g_applied = 0;
double g_next = 0;

bool code(uintptr_t rva, const uint8_t* bytes, size_t n) {
    void* const at = reinterpret_cast<void*>(base() + rva);
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    if (n == 2) *reinterpret_cast<volatile uint16_t*>(at) = uint16_t(bytes[0] | bytes[1] << 8);  // in one go
    else memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}
bool known() {  // every place as this build has it, or none is touched
    for (const Patch& p : kPatches) if (!same(p.at, p.expect, p.n)) { util::log("fishing: the code at 0x%llX is not the known one: Easy Fishing stays off", (unsigned long long)p.at); return false; }
    if (!same(0x4AB2640, kMid, sizeof kMid)) { util::log("fishing: the code at 0x4AB2640 is not the known one: Easy Fishing stays off"); return false; }
    return true;
}
bool capture() {  // the game's own numbers; false: not there yet
    const uintptr_t b = base();
    Tunables t;
    if (!rd(b + kPullPayout, &t.pull, 4) || !rd(b + kNonStrugglePull, &t.idlePull, 4) || !rd(b + kReelInput, &t.reel, 4) || !rd(b + kMaxDist, &t.dist, 4) || !rd(b + kMaxDistMs, &t.distMs, 4) ||
        !rd(b + kTensionShake, &t.shake, 4) || !rd(b + kStruggleDrag, &t.drag, 1) || !rd(b + kAngleEscape, &t.angle, 1)) return false;
    for (const float f : {t.pull, t.idlePull, t.reel, t.dist, t.shake}) if (!std::isfinite(f) || f < 0.f || f > 1000.f) return false;
    if (t.reel < 0.01f || t.reel > 100.f || t.drag > 1 || t.angle > 1) return false;
    g_was = t;
    return true;
}
void put(const Tunables& t) {
    const uintptr_t b = base();
    wr(b + kPullPayout, &t.pull, 4);
    wr(b + kNonStrugglePull, &t.idlePull, 4);
    wr(b + kReelInput, &t.reel, 4);
    wr(b + kMaxDist, &t.dist, 4);
    wr(b + kMaxDistMs, &t.distMs, 4);
    wr(b + kTensionShake, &t.shake, 4);
    wr(b + kStruggleDrag, &t.drag, 1);
    wr(b + kAngleEscape, &t.angle, 1);
}
void easy() {
    Tunables t = g_was;
    t.pull = 0.f;  // a hooked fish can't take line back
    t.idlePull = 0.f;
    t.reel = g_was.reel * g_speed;
    t.drag = 0;
    t.angle = 0;
    t.dist = 9999.f;
    t.distMs = 9999999u;
    t.shake = 99.f;
    put(t);
    g_spedAt = t.reel;
}
void codeBack() {
    while (g_applied > 0) {
        const Patch& p = kPatches[--g_applied];
        code(p.to, p.expect + (p.to - p.at), p.m);
    }
}
void stop() {
    if (!g_live) return;
    g_live = false;
    codeBack();
    put(g_was);
}
void start(double now) {
    if (now < g_next) return;
    g_next = now + 1.0;
    if (g_dead || !base() || !known()) {
        g_dead = true;
        g_on = false;
        return util::notify("Easy Fishing doesn't work on this version of the game");
    }
    if (!capture()) return;  // its numbers come with the game's data: again in a second
    for (g_applied = 0; g_applied < kPatchCount; ++g_applied) {
        const Patch& p = kPatches[g_applied];
        if (code(p.to, p.want, p.m)) continue;
        codeBack();
        g_dead = true;
        g_on = false;
        util::log("fishing: the code can't be changed: Easy Fishing stays off");
        return util::notify("Easy Fishing couldn't be switched on");
    }
    g_live = true;
    easy();
    util::log("fishing: easy, the game's own: reel %.2f, pull %.2f, distance %.1f for %u ms", double(g_was.reel), double(g_was.pull), double(g_was.dist), g_was.distMs);
}
void tick(double now) {
    if (!g_on) { if (g_live) stop(); return; }
    if (!g_live) return start(now);
    if (now < g_next) return;
    g_next = now + 0.1;
    float reel = 0;
    if (rd(base() + kReelInput, &reel, 4) && (reel != g_spedAt || g_spedAt != g_was.reel * g_speed)) easy();  // the game read its data again, or another speed was picked
}
void install() {
    const int page = pageOf("Player Extras");
    if (page < 0) return util::log("world: the page Player Extras is missing");
    ui::get(page).toggle("Easy Fishing", &g_on, "The line never snaps, and a fish you've hooked can't get away or pull line back out. Just reel it in.")
        .real("Reel Speed", &g_speed, 1.f, 5.f, 0.2f, "%.1fx", "With Easy Fishing: how fast you reel in. 1.0x is normal.");
}
}  // namespace fishing

void unload() {
    streetsOff();
    fishing::stop();
    edge::back();
    sea::unload();
}
}  // namespace

void install() {
    util::onPluginUnload(&unload);
    streetsInstall();
    sea::install();
    edge::install();
    fishing::install();
}
void tick(double now) {
    edge::tick();
    fishing::tick(now);
    sea::tick(now);
    streetsTick(now);
}
void off() {
    streetsOff();
    fishing::g_on = false;
    fishing::stop();
    edge::back();  // No Flight Limits' own switch goes off with the vehicle's features
    sea::g_preset = 2;
    sea::stop();   // the offset itself is brought down by Water Level and the Tsunami
}

}  // namespace nocat::ported_world
