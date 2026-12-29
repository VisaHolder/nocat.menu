// Dark City: the city's artificial light goes off, the lights of cars and people stay. For Zombie World (darkcity.h); no rows of its own.
// Layers, each on its own switch (g_use). Each is set once and stays; nothing is handed to the game frame by frame, so nothing can blink.
//   kFar      the far lights, by the game's own native
//   kGrid     the power: every group of lights the map has (lamps, signs, shops, rooms) has a bit "has power" in the game's power grid, cleared
//             with the game's own function. Cars and people are in no grid
//   kLamps    mode 2 only: here and there one group of street lamps (a handful along a street) keeps its power. Without this layer none does
//   kWindows  the lit windows that belong to no group: one number of the game's settings, windowemissives.additiveQuadIntensityMultiplier
// Credits: licenses/ported/darkcity.txt.
#include "seh.h"
#include "kerosene.h"
#include "ported_darkcity.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>
namespace nocat::extrasv { bool cityDark(); }  // City Lights Out
namespace nocat::darkcity {
namespace {
enum Layer : unsigned { kFar = 1, kGrid = 2, kWindows = 4, kLamps = 8 };
constexpr unsigned kUse = kFar | kGrid | kWindows | kLamps;  // without kLamps mode 2 is as dark as mode 1
unsigned g_use = kUse, g_live = 0;  // wanted while on; in force now
int g_mode = 0;
constexpr uint64_t kFarLights = 0x953D811632D7B1D0ull;

// ---- places in the game's code (build 1.0.2.1 only), each checked byte by byte before anything of it is used ----
// at: where; bytes: -1 any; table: where in them a 4-byte distance to a table stands (0: none). Gives the table's address, 1 without a table,
// 0 when it isn't what it was.
uint64_t codeAt(uint32_t at, std::initializer_list<int> bytes, int table) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || getGameVersion() != 1794606036u) return 0;
    NC_TRY {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(base + at);
        int n = 0;
        for (const int want : bytes) { if (want >= 0 && b[n] != want) return 0; ++n; }
        if (!table) return 1;
        int32_t away = 0;
        std::memcpy(&away, b + table, 4);
        return base + at + table + 4 + int64_t(away);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}

// ---- the power grid ----
// A row is one group of lights; bit 0 of +0x14 is its power. The map adds rows as it loads, always with power, so the table is gone through
// again and again.
struct Row { uint32_t kind, place, grid, state, id; uint8_t power, pad[3]; };
struct Grid { uint32_t parent, pad0, roomA, countA; uint64_t below; uint32_t roomB, countB; uint64_t members; uint32_t id; uint8_t power, pad1[3]; };
static_assert(sizeof(Row) == 24 && sizeof(Grid) == 48);
struct Power {
    void (*set)(uint32_t row, uint32_t on) = nullptr;
    const uint32_t *rows = nullptr, *grids = nullptr, *kinds = nullptr;    // how many
    Row* const* row = nullptr;
    Grid* const* grid = nullptr;
    const uint8_t* const* kind = nullptr;                                 // 0x20 each, its name's hash at +0x10
};
const Power& power() {
    static const Power k = [] {
        Power p;
        const uint64_t row = codeAt(0x18E3180, {0x48, 0x8B, 0x05, -1, -1, -1, -1, 0x89, 0xC9, 0x48, 0x8D, 0x0C, 0x49, 0x44, 0x8A, 0x44, 0xC8, 0x14, 0x41, 0x80, 0xE0, 0xFE, 0x41, 0x08, 0xD0, 0x44, 0x88, 0x44, 0xC8, 0x14, 0xC3}, 3);  // set the power of a row
        const uint64_t rows = codeAt(0x4BD6D, {0x39, 0x0D, -1, -1, -1, -1, 0x76, 0x5A, 0x48, 0x8B, 0x15, -1, -1, -1, -1, 0x89, 0xC8, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x8D, 0x0C, 0x40, 0x8A, 0x44, 0xCA, 0x14, 0xA8, 0x01}, 2);            // the strength of a row
        const uint64_t grid = codeAt(0x18E30FB, {0x48, 0x8B, 0x05, -1, -1, -1, -1, 0x89, 0xC9, 0x89, 0xD3, 0x48, 0x8D, 0x0C, 0x49, 0x48, 0xC1, 0xE1, 0x04, 0x88, 0x54, 0x08, 0x2C}, 3);                                                    // set the power of a grid
        const uint64_t kinds = codeAt(0x21BE678, {0x8B, 0x05, -1, -1, -1, -1, 0x48, 0x85, 0xC0, 0x74, 0x3F, 0x4C, 0x8B, 0x0D, -1, -1, -1, -1}, 2);                                                                                         // a kind by its hash
        if (!row || !rows || !grid || !kinds || rows + 4 != row) return p;
        p.row = reinterpret_cast<Row* const*>(row), p.rows = reinterpret_cast<const uint32_t*>(rows);
        p.grid = reinterpret_cast<Grid* const*>(grid), p.grids = reinterpret_cast<const uint32_t*>(grid - 4);
        p.kinds = reinterpret_cast<const uint32_t*>(kinds), p.kind = reinterpret_cast<const uint8_t* const*>(kinds + 4);
        p.set = reinterpret_cast<void (*)(uint32_t, uint32_t)>(reinterpret_cast<uint64_t>(getGameBase()) + 0x18E3180);
        return p;
    }();
    return k;
}
bool powerOk() { return power().set != nullptr; }
constexpr uint32_t kMostRows = 400000;
std::vector<uint8_t> g_cut;          // by row: 1 switched off by us
std::vector<uint8_t> g_gridWas;      // by grid: had power when we came
size_t g_rowAt = 0;
int g_cuts = 0, g_again = 0;         // off by us now; switched on again by the game since the last word about it
bool g_whole = false;                // the first time through is done
int powerRows(const Row** rows) {    // -1: not to be read now
    const uint32_t n = *power().rows;
    *rows = *power().row;
    return n && n <= kMostRows && reinterpret_cast<uint64_t>(*rows) > 0x10000 ? int(n) : -1;
}
uint32_t kindOf(const Row& r) { return r.kind < *power().kinds && *power().kind ? *reinterpret_cast<const uint32_t*>(*power().kind + size_t(r.kind) * 0x20 + 0x10) : 0; }

// ---- the street lamps themselves ----
// A lamp doesn't only follow its power: the game lets it go out and come on slowly, as real ones do, over many seconds. Each such light has a
// record at its entity: +8 when that began, +0x26 what it does (0 steady, 1 coming on, 2 going out), +0x27 bit 0 lit, bit 2 broken.
// The entities stand in 32 pools; kParts holds, pool by pool, which of them has such records and where. An entity's row in the power table is
// at +0xBC, its place at +0x70.
struct Pool { uint64_t storage; uint32_t stride, capacity, used, reserved; uint64_t pages, freeHead, slots; uint32_t mask, pad; };
struct Lamps { Pool* const* pool = nullptr; const uint8_t* parts = nullptr; };
constexpr int kPools = 32, kRecords = 0x5F, kLights = 0x60;  // where in kParts the column of the records stands, and that of whatever has lights
const Lamps& lamps() {
    static const Lamps k = [] {
        Lamps l;
        const uint64_t pools = codeAt(0x7C0ED6, {0x4C, 0x8D, 0x05, -1, -1, -1, -1, 0xC4, 0xE2, 0x68, 0xF7, 0xD1, 0x49, 0x8B, 0x14, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0xE2, 0x4C, 0x8B, 0x42, 0x28, 0x44, 0x8B, 0x52, 0x30}, 3);  // an entity by its number
        const uint64_t parts = codeAt(0x509F485, {0x48, 0x8D, 0x15, -1, -1, -1, -1, 0xC4, 0xE2, 0x78, 0xF7, 0xC1, 0x4C, 0x69, 0xC0, 0x38, 0x02, 0x00, 0x00, 0x41, 0x8B, 0x44, 0x10, 0x14, 0x85, 0xC0, 0x74, 0x41, 0x4C, 0x01, 0xC2, 0x44, 0x0F, 0xB6, 0x42, 0x5F, 0x41, 0x81, 0xF8, 0xFF, 0x00, 0x00, 0x00, 0x74, 0x30, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x4C, 0x8B, 0x4A, 0x20}, 3);  // its records
        const bool same = codeAt(0x7C1512, {0x8B, 0x48, 0x14, 0x48, 0x8B, 0x50, 0x18}, 0) && codeAt(0x4E9DBA0, {0xF6, 0x40, 0x27, 0x10, 0x75, 0x06, 0x44, 0x39, 0x40, 0x14, 0x74, 0x0C, 0x48, 0x83, 0xC0, 0x28}, 0) &&
                          codeAt(0x4FC23E3, {0x80, 0x7F, 0x30, 0x02, 0x0F, 0x84, -1, -1, -1, -1, 0x8B, 0xAF, 0xBC, 0x00, 0x00, 0x00}, 0) &&
                          codeAt(0x1E05C5, {0x8A, 0x41, 0x27, 0x48, 0x89, 0xCE, 0x31, 0xC9, 0xA8, 0x04, 0x0F, 0x95, 0xC1, 0x0C, 0x01, 0x8D, 0x54, 0x49, 0x01, 0x88, 0x56, 0x26, 0x88, 0x46, 0x27}, 0) && codeAt(0x1E05FE, {0xC5, 0xFA, 0x11, 0x4E, 0x08}, 0);
        if (pools && parts && same) l.pool = reinterpret_cast<Pool* const*>(pools), l.parts = reinterpret_cast<const uint8_t*>(parts);
        return l;
    }();
    return k;
}
bool lampsOk() { return powerOk() && lamps().pool; }
template <class T> T at(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
// f(entity, its part) for each entity of a pool that has the part of that column. From a slot on, so many slots; gives the next slot, 0 at the end.
template <class F> uint32_t eachPart(int pool, int column, F&& f, uint32_t from = 0, uint32_t most = 0xFFFFFFFFu) {
    const Pool* p = lamps().pool[pool];
    const uint8_t* part = lamps().parts + size_t(pool) * 0x238;
    const uint32_t wide = at<uint32_t>(part + 0x14), slot = part[column];
    if (!p || !wide || wide > 256 || slot == 0xFF || slot >= wide) return 0;
    const uint64_t map = at<uint64_t>(part + 0x20), made = at<uint64_t>(part + 0x30);
    if (map < 0x10000 || made < 0x10000 || p->storage < 0x10000 || p->slots < 0x10000 || p->stride < 0x100 || p->stride > 0x4000 || !p->mask || p->capacity > 0x20000) return 0;
    const uint8_t* bin = reinterpret_cast<const uint8_t*>(made) + size_t(slot) * 16;
    const uint64_t first = at<uint64_t>(bin), size = at<uint64_t>(bin + 8);
    if (first < 0x10000 || size < 0x20 || size > 0x1000) return 0;
    const uint32_t* slots = reinterpret_cast<const uint32_t*>(p->slots);
    const uint16_t* which = reinterpret_cast<const uint16_t*>(map);
    const uint32_t end = most < p->capacity - std::min(from, p->capacity) ? from + most : p->capacity;
    for (uint32_t i = from; i < end; ++i) {
        if ((slots[i] & p->mask) != p->mask) continue;
        const uint16_t w = which[size_t(i) * wide + slot];
        if (w != 0xFFFF) f(reinterpret_cast<uint8_t*>(p->storage + uint64_t(i) * p->stride), reinterpret_cast<uint8_t*>(first + uint64_t(w) * size));
    }
    return end < p->capacity ? end : 0;
}
// f(entity, its row, its records, how many) for each entity of a pool that has slow lights
template <class F> uint32_t eachLamp(int pool, F&& f, uint32_t from = 0, uint32_t most = 0xFFFFFFFFu) {
    return eachPart(pool, kRecords, [&](uint8_t* e, uint8_t* mine) {
        const uint32_t many = at<uint32_t>(mine + 0x14);
        const uint64_t records = at<uint64_t>(mine + 0x18);
        if (many && many <= 64 && records >= 0x10000) f(e, at<uint32_t>(e + 0xBC), reinterpret_cast<uint8_t*>(records), int(many));
    }, from, most);
}
// Lit and steady at once, as if its power had never been away. Not by day: then the lamp is off for its own reason.
void steady(uint8_t* records, int many) {
    for (int i = 0; i < many; ++i) {
        uint8_t* r = records + size_t(i) * 0x28;
        if ((r[0x27] & 0x14) || r[0x26] > 2) continue;  // broken, unused, or a flicker of its own
        r[0x27] |= 1, r[0x26] = 0;
        std::memset(r + 8, 0, 4);
    }
}
bool night() { const int h = CLOCK::GET_CLOCK_HOURS(); return h >= 20 || h < 6; }
#include "ported_darkcity_names.inl"
bool streetLamp(const uint8_t* e) {  // by the name of its model: +0x20 the model, its key at +0x60
    static const std::vector<uint64_t> keys = [] {
        std::vector<uint64_t> k;
        for (const char* p = kLampNames; *p;) {
            const size_t n = std::strcspn(p, " ");
            k.push_back(util::modelKey(std::string(p, n)));
            p += n + (p[n] == ' ');
        }
        std::sort(k.begin(), k.end());
        return k;
    }();
    const uint64_t model = at<uint64_t>(e + 0x20);
    return model >= 0x10000 && std::binary_search(keys.begin(), keys.end(), at<uint64_t>(reinterpret_cast<const uint8_t*>(model) + 0x60));
}
struct Place { float x, y, z; };
Place placeOf(const uint8_t* e) {  // metres from the middle of its 64 m square, and which square
    return {at<float>(e + 0x70) + 32.f * at<int16_t>(e + 0x7C), at<float>(e + 0x74) + 32.f * at<int16_t>(e + 0x7E), at<float>(e + 0x78)};
}
// Mode 2. The power is per group, and the street lamps have groups of their own (kStreetLamps), a few lamps along a street in each. The map is cut
// into squares; in each the smallest such group with a lamp close to the road node nearest to the square's middle keeps its power, until the game
// ends. The search for lamps goes in slices and rests when every square near by has its group.
constexpr float kSquare = 200.f, kAtNode = 90.f;
constexpr uint32_t kStreetLamps = 0x90BBA189u, kSlice = 1500;
constexpr uint64_t kClosestNode = 0x34DBCCABDC3002B3ull, kSphereSeen = 0x05D67639D16BE4A0ull;
struct Square { int x, y; bool road, has; Place node; uint32_t row, id; double next; };
struct Found { Place at; uint32_t row; bool burns; };
std::vector<Square> g_squares;
std::vector<uint32_t> g_keep;   // the rows that keep their power
struct Search { int pool = 0; uint32_t slot = 0; std::vector<Found> found; double next = 0; } g_search;
double g_firstUntil = 0;        // until then you've only just come here: lamps may still come on in sight
Place g_was{};
bool g_keepAnew = false;        // the mode changed
float apart(const Place& a, const Place& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool keeps(uint32_t row) { return std::find(g_keep.begin(), g_keep.end(), row) != g_keep.end(); }
bool keeping() { return g_mode == 2 && (g_use & kLamps) && lampsOk(); }
void lampFound(std::vector<Found>* to, const uint8_t* e, uint32_t row, const uint8_t* records, int many) {
    const Row* rows = nullptr;
    const int n = powerRows(&rows);
    if (row >= uint32_t(std::max(n, 0)) || kindOf(rows[row]) != kStreetLamps || !streetLamp(e)) return;
    bool burns = true;
    for (int i = 0; i < many; ++i) {
        if (records[i * 0x28 + 0x27] & 0x14) return;  // broken
        burns = burns && (records[i * 0x28 + 0x27] & 1);
    }
    to->push_back({placeOf(e), row, burns});
}
bool searchOn() {  // a slice; true: all of it has been seen
    uint32_t left = kSlice;
    NC_TRY {
        while (g_search.pool < kPools) {
            const Pool* p = lamps().pool[g_search.pool];
            const uint32_t size = p && p->capacity <= 0x20000 ? p->capacity : 0, now = std::min(left, size - std::min(size, g_search.slot));
            g_search.slot = eachLamp(g_search.pool, [&](const uint8_t* e, uint32_t row, const uint8_t* r, int many) { lampFound(&g_search.found, e, row, r, many); }, g_search.slot, left);
            if (g_search.slot) return false;
            ++g_search.pool;
            if ((left -= now) < 64) return g_search.pool >= kPools;
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { util::log("dark city: the lamps could not be read"); g_search.found.clear(), g_search.pool = kPools; }
    return true;
}
Square& squareAt(int x, int y) {
    for (Square& s : g_squares) if (s.x == x && s.y == y) return s;
    g_squares.push_back({x, y});
    return g_squares.back();
}
bool findRoads(const Vector3& you, double now, int most) {  // true: a square near by has a road and no group yet
    if (!game::nativeOk(kClosestNode)) return false;
    const int cx = int(std::floor(you.x / kSquare)), cy = int(std::floor(you.y / kSquare));
    bool open = false;
    for (int k = 0; k < 9; ++k) {
        Square& s = squareAt(cx + k % 3 - 1, cy + k / 3 - 1);
        if (!s.road && !s.has && now >= s.next && most > 0) {
            --most, s.next = now + 6.0;
            alignas(16) float p[8] = {}, h[4] = {};
            const Vector3 middle = game::vec((float(s.x) + 0.5f) * kSquare, (float(s.y) + 0.5f) * kSquare, you.z);
            if ((PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(middle, reinterpret_cast<Any>(p), reinterpret_cast<Any>(h), 1, 3.0f, FALSE) & 0xFF) && std::isfinite(p[0] + p[1] + p[2]) &&
                std::hypot(p[0] - middle.x, p[1] - middle.y) <= kSquare * 0.7f) s.node = {p[0], p[1], p[2]}, s.road = true;
        }
        open = open || (s.road && !s.has);
    }
    return open;
}
bool inSight(const Place& lamp, const Vector3& you) {
    return std::hypot(lamp.x - you.x, lamp.y - you.y) < 70.f && game::nativeOk(kSphereSeen) && (CAM::IS_SPHERE_VISIBLE(game::vec(lamp.x, lamp.y, lamp.z + 5.f), 5.f) & 0xFF);
}
void keepRow(uint32_t row) {
    NC_TRY {
        const Row* rows = nullptr;
        const int n = powerRows(&rows);
        if (n < 0 || row >= uint32_t(n) || keeps(row)) return;
        g_keep.push_back(row);
        if (row >= g_cut.size() || !g_cut[row]) return;  // it never lost its power
        power().set(row, 1), g_cut[row] = 0, --g_cuts;
        if (night()) for (int p = 0; p < kPools; ++p) eachLamp(p, [&](uint8_t*, uint32_t r, uint8_t* records, int many) { if (r == row) steady(records, many); });
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { util::log("dark city: the lamps could not be read"); }
}
void keepAgain() {  // the groups chosen before, by their number in case the table has changed
    g_keep.clear();
    if (!keeping()) return;
    std::vector<uint32_t> again;
    NC_TRY {
        const Row* rows = nullptr;
        const int n = powerRows(&rows);
        for (Square& s : g_squares) {
            if (!s.has) continue;
            for (int i = 0; i < n && !(s.row < uint32_t(n) && rows[s.row].id == s.id); ++i) if (rows[i].id == s.id) s.row = uint32_t(i);
            if (s.row < uint32_t(std::max(n, 0)) && rows[s.row].id == s.id) again.push_back(s.row); else s.has = false;
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { util::log("dark city: the lamps could not be read"); again.clear(); }
    for (const uint32_t row : again) keepRow(row);
}
void choose(const std::vector<Found>& found, const Vector3& you, bool first, bool lights) {  // lights: the city still has its lights, so a lamp that doesn't burn is a dead one
    const Place here{you.x, you.y, you.z};
    struct Group { uint32_t row; int lamps; float node, you; bool seen; };
    const auto groups = [&](float z) {
        std::vector<Group> g;
        for (const Found& f : found) {
            auto it = std::find_if(g.begin(), g.end(), [&](const Group& k) { return k.row == f.row; });
            if (it == g.end()) g.push_back({f.row, 0, 1e9f, 1e9f, false}), it = g.end() - 1;
            ++it->lamps;
            if (std::fabs(f.at.z - z) > 6.f || (lights && !f.burns)) continue;  // on a roof or a bridge
            if (const float d = apart(f.at, here); d > 10.f) it->you = std::min(it->you, d);
        }
        return g;
    };
    const auto give = [&](Square& s, uint32_t row) {
        NC_TRY { const Row* rows = nullptr; if (int(row) < powerRows(&rows)) s.id = rows[row].id, s.row = row, s.has = true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { s.has = false; }
        if (s.has) keepRow(row);
    };
    for (Square& s : g_squares) {
        if (!s.road || s.has || apart(s.node, here) > 320.f) continue;
        std::vector<Group> g = groups(s.node.z);
        for (Group& k : g) for (const Found& f : found) if (f.row == k.row && std::fabs(f.at.z - s.node.z) <= 6.f && (!lights || f.burns)) k.node = std::min(k.node, apart(f.at, s.node));
        std::sort(g.begin(), g.end(), [](const Group& a, const Group& b) { return a.lamps != b.lamps ? a.lamps < b.lamps : a.node < b.node; });
        for (const Group& k : g) {
            if (k.node > kAtNode) continue;
            if (!first && std::any_of(found.begin(), found.end(), [&](const Found& f) { return f.row == k.row && inSight(f.at, you); })) continue;
            give(s, k.row);
            break;
        }
    }
    if (!first) return;
    std::vector<Group> g = groups(you.z);
    if (std::any_of(g.begin(), g.end(), [](const Group& k) { return k.you < 100.f && keeps(k.row); })) return;
    const auto near_ = std::min_element(g.begin(), g.end(), [](const Group& a, const Group& b) { return a.you < b.you; });
    if (near_ == g.end() || near_->you > 100.f) return;  // else none would be in view: the nearest group too
    Square& s = squareAt(int(std::floor(you.x / kSquare)), int(std::floor(you.y / kSquare)));
    if (!s.has) return give(s, near_->row);
    Square extra{1000000 + int(g_squares.size()), 0};  // this square has one already, out of view: beside it
    give(extra, near_->row);
    if (extra.has) g_squares.push_back(extra);
}
void keepBegin(double now) {  // before anything goes off, so that these never do
    g_search = Search{};
    g_keepAnew = false;
    keepAgain();
    if (!keeping()) return;
    const Vector3 you = game::coords(game::me());
    g_was = {you.x, you.y, you.z}, g_firstUntil = now + 10.0;
    findRoads(you, now, 9);
    NC_TRY { for (int p = 0; p < kPools; ++p) eachLamp(p, [&](const uint8_t* e, uint32_t row, const uint8_t* r, int many) { lampFound(&g_search.found, e, row, r, many); }); }
    NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { g_search.found.clear(); }
    choose(g_search.found, you, true, night());
    g_search = Search{};
}
void keepTick(double now) {
    if (g_keepAnew) g_keepAnew = false, keepAgain();
    if (!keeping() || now < g_search.next) return;
    const Vector3 you = game::coords(game::me());
    if (!g_search.pool && !g_search.slot) {  // a new search, if there's anything to look for
        const Place here{you.x, you.y, you.z};
        if (apart(here, g_was) > 100.f) g_firstUntil = now + 10.0;
        g_was = here;
        if (!findRoads(you, now, 1) && now >= g_firstUntil) { g_search.next = now + 0.5; return; }
        g_search.found.clear();
    }
    if (!searchOn()) return;
    choose(g_search.found, you, now < g_firstUntil, false);
    g_search = Search{};
    g_search.next = now + 0.5;
}

void powerClear() {
    g_cut.clear(), g_gridWas.clear(), g_keep.clear();
    g_rowAt = 0, g_cuts = g_again = 0, g_whole = false;
}
void powerBegin() {
    powerClear();
    NC_TRY {
        const uint32_t n = *power().grids;
        const Grid* g = *power().grid;
        if (g && n < 100000) for (uint32_t i = 0; i < n; ++i) g_gridWas.push_back(g[i].power);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { g_gridWas.clear(); }
    keepBegin(util::now());  // before anything goes off, so that these never do
}
void powerCut(int most) {
    NC_TRY {
        const Row* rows = nullptr;
        const int n = powerRows(&rows);
        if (n < 0) return;
        if (size_t(n) < g_cut.size()) g_cut.clear(), g_rowAt = 0, g_cuts = 0, g_keep.clear(), g_keepAnew = true;  // the game made the table anew
        if (g_whole && size_t(n) > g_cut.size()) g_rowAt = g_cut.size();       // new ones first
        g_cut.resize(size_t(n));
        for (int i = 0; i < most; ++i, ++g_rowAt) {
            if (g_rowAt >= size_t(n)) {
                if (!std::exchange(g_whole, true)) util::log("dark city: %d of %d groups of lights have no power now, %d groups of street lamps keep it", g_cuts, n, int(g_keep.size()));
                else if (g_again) util::log("dark city: the game gave %d groups their power back; off again", g_again);
                g_rowAt = 0, g_again = 0;
                break;
            }
            if (!(rows[g_rowAt].power & 1) || (!g_keep.empty() && keeps(uint32_t(g_rowAt)))) continue;
            power().set(uint32_t(g_rowAt), 0);
            if (g_cut[g_rowAt]) ++g_again; else g_cut[g_rowAt] = 1, ++g_cuts;
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { util::log("dark city: the table of lights could not be read"); }
}
void powerBack() {  // all at once: what we took, and nothing a mission switched off meanwhile
    int given = 0, left = 0, lit = 0;
    const bool dark = night();
    NC_TRY {
        const Row* rows = nullptr;
        const int n = powerRows(&rows);
        const uint32_t grids = *power().grids;
        const Grid* g = *power().grid;
        if (n >= 0 && size_t(n) >= g_cut.size()) {  // else the table is a new one, with its power
            for (size_t i = 0; i < g_cut.size(); ++i) {
                if (!g_cut[i]) continue;
                const uint32_t in = rows[i].grid;
                if (!(rows[i].power & 1) && in < grids && in < g_gridWas.size() && g && g_gridWas[in] && !g[in].power) { ++left, g_cut[i] = 0; continue; }
                power().set(uint32_t(i), 1), ++given;
            }
            if (dark && lampsOk()) for (int p = 0; p < kPools; ++p) eachLamp(p, [&](uint8_t*, uint32_t row, uint8_t* records, int many) { if (row < g_cut.size() && g_cut[row]) steady(records, many), ++lit; });
        }
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { util::log("dark city: the table of lights could not be read"); }
    util::log("dark city: %d of %d groups have their power back, %d were switched off by the game meanwhile; %d slow lights lit again at once", given, g_cuts, left, lit);
    powerClear();
}

// ---- windows without a group ----
// The game reads this number once from its settings and multiplies the light of such windows by it in each frame.
struct Windows { float* value = nullptr; float own = 0; bool off = false; double next = 0; } g_windows;
float* windowsAt() {
    static float* const k = [] {
        const uint64_t kept = codeAt(0x15E394F, {0xB9, 0x09, 0x18, 0xA7, 0x84, 0xC5, 0xFA, 0x11, 0x05, -1, -1, -1, -1, 0xE8, -1, -1, -1, -1, 0xC5, 0xFA, 0x10, 0x0D, -1, -1, -1, -1, 0xB9, 0x00, 0x24, 0xF2, 0x81, 0xC5, 0xFA, 0x11, 0x05}, 35);  // read from the settings by its name's hash
        const uint64_t used = codeAt(0x20359C4, {0xC5, 0xFA, 0x59, 0x05}, 4);
        return kept && kept == used ? reinterpret_cast<float*>(kept) : nullptr;
    }();
    return k;
}
void windowsOff() {
    float* v = windowsAt();
    if (!v || g_windows.off) return;
    const float own = *v;
    if (!(own > 0.001f && own < 10000.f)) { util::log("dark city: the windows' strength reads %.4f; left alone", own); return; }
    g_windows.own = own, g_windows.off = true;
    *v = 0.f;
}
void windowsBack() { if (std::exchange(g_windows.off, false)) if (float* v = windowsAt(); v && *v == 0.f) *v = g_windows.own; }
void windowsTick(double now) {
    if (!g_windows.off || now < g_windows.next) return;
    g_windows.next = now + 1.0;
    float* v = windowsAt();
    if (*v == 0.f) return;
    util::log("dark city: the game set the windows' strength to %.3f again; off again", *v);
    g_windows.own = *v, *v = 0.f;
}

double g_farNext = 0;
void apply(unsigned to) {
    const unsigned was = std::exchange(g_live, to);
    if ((was & kFar) && !(to & kFar) && game::nativeOk(kFarLights)) GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(extrasv::cityDark() ? TRUE : FALSE);
    if ((to & kFar) && !(was & kFar)) g_farNext = 0;
    if ((was & kGrid) && !(to & kGrid)) powerBack();
    if ((to & kGrid) && !(was & kGrid)) powerBegin();
    if ((was & kWindows) && !(to & kWindows)) windowsBack();
    if ((to & kWindows) && !(was & kWindows)) windowsOff();
}
}  // namespace

void want(int mode) {
    mode = std::clamp(mode, 0, 2);
    if (mode == g_mode) return;
    if (!mode) return off();
    g_mode = mode, g_keepAnew = true;  // the next steps switch the kept lamps off (1), or on (2)
}
bool on() { return g_mode != 0; }
void off() {
    g_mode = 0;
    apply(0);
}
void step(double now) {
    if (!g_mode || !game::exists(game::me())) return;
    unsigned use = g_use;
    if (!game::nativeOk(kFarLights)) use &= ~kFar;
    if (!powerOk()) use &= ~kGrid;
    if (!windowsAt()) use &= ~kWindows;
    static bool told = false;
    if (!std::exchange(told, true)) util::log("dark city: power grid %s, street lamps %s, windows %s", powerOk() ? "found" : "NOT FOUND (another build?)", lampsOk() ? "found" : "NOT FOUND", windowsAt() ? "found" : "NOT FOUND");
    use &= ~kLamps;  // a part of the grid's work
    if (use != g_live) apply(use);
    if ((use & kFar) && now >= g_farNext) g_farNext = now + 1.0, GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(TRUE);  // others use the same switch
    if (use & kGrid) {
        powerCut(g_whole ? 1500 : 30000);  // four frames to begin with, then all of it about once a second
        keepTick(now);
    }
    windowsTick(now);
}
}  // namespace nocat::darkcity

namespace nocat::ported_darkcity {
void install() { util::onPluginUnload(&darkcity::off); }
void off() { darkcity::off(); }
void tick(double now) {
    darkcity::step(now);
}
}  // namespace nocat::ported_darkcity
