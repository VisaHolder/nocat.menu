// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Teleport > Collectables: every card, flamingo, hoop, doubloon, meteorite, magazine and the rest, where they are. The places, names and the game's keys are
// CompletionistVI's (MIT, by bigFloofster): collect_data.inc, made by make_collect.py.
#include "kerosene.h"
#include "seh.h"
#include <cstring>
#include <map>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
namespace nocat::ported_zworld { bool on(); }  // Zombie World: no collecting meanwhile
namespace nocat::collect {
namespace {
#include "collect_data.inc"
constexpr int kGroupCount = int(sizeof kGroups / sizeof kGroups[0]), kSpotCount = int(sizeof kSpots / sizeof kSpots[0]);
constexpr uint64_t kCategory = 0xE5A161098DA2AD0Dull, kFound = 0xB2C37E9607C2C225ull, kAddFound = 0x0C793668C159D1A9ull;
struct Kind { uint32_t category; const char* name; };
const Kind kKinds[] = {{0x66D7B9DD, "Flamingos"}, {0xAEDA7008, "Hoops"}, {0x2F6D591B, "Doubloons"}, {0x6F99FAD6, "Meteorites"}, {0x364E85A0, "Meteorites"}};  // no key per spot: asked of the game's table
std::vector<uint32_t> g_all;  // every collectable the game knows, straight from its own table (found in the game's code: 154F340)
bool peek(uintptr_t from, void* to, size_t n) {
    NC_TRY { memcpy(to, reinterpret_cast<const void*>(from), n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
void readAll() {
    if (!g_all.empty() || getGameVersion() != KEROSENE_GAME_BUILD) return;
    uint64_t table = 0, rows = 0;
    uint32_t count = 0;
    if (!peek(reinterpret_cast<uintptr_t>(getGameBase()) + 0x9DC62B8, &table, 8) || table < 0x10000 || !peek(table + 0x48, &rows, 8) || !peek(table + 0x50, &count, 4) || !count || count > 100000) return;
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t node = 0;
        if (!peek(rows + i * 8ull, &node, 8)) break;
        for (int k = 0; node && k < 64; ++k) {
            uint32_t key = 0;
            if (!peek(node, &key, 4) || !peek(node + 0x10, &node, 8)) break;
            if (key) g_all.push_back(key);
        }
    }
    util::log("collect: the game has %d collectables", int(g_all.size()));
}
bool g_been[kSpotCount] = {};
int g_page = -1, g_group = 0;
bool ok() { static const bool s = game::nativeOk(kCategory) && game::nativeOk(kFound) && game::nativeOk(kAddFound); return s; }
int found(const Spot& s) { return s.key && ok() && vh::invoke<uint32_t>(kCategory, s.key) ? vh::invoke<int>(kFound, s.key) : -1; }  // -1: the game doesn't say
void go(int i) {
    if (nocat::ported_zworld::on()) { util::notify("Collectibles wait until you end Zombie World"); return; }
    const Spot& s = kSpots[i];
    g_been[i] = true;
    teleport::Request r;
    r.to = game::vec(s.x, s.y, s.z + 0.3f);
    r.mode = teleport::Mode::Ground;
    r.label = *s.name ? std::string(s.name) : std::string(kGroups[s.group].name);
    teleport::go(r);
    if (*s.note) util::notify("%s", s.note);
}
void next(int group) {
    const Vector3 me = game::coords(game::me());
    int best = -1;
    float near_ = 1e30f;
    for (int i = 0; i < kSpotCount; ++i) {
        const Spot& s = kSpots[i];
        const float dx = s.x - me.x, dy = s.y - me.y, d = dx * dx + dy * dy;
        if (s.group != group || g_been[i] || d >= near_ || found(s) > 0) continue;
        near_ = d; best = i;
    }
    if (best >= 0) return go(best);
    for (int i = 0; i < kSpotCount; ++i) if (kSpots[i].group == group) g_been[i] = false;
    util::notify("That was the last one. Press again to start over");
}
int total(int group) { int n = 0; for (const Spot& s : kSpots) n += s.group == group; return n; }
}  // namespace
int groups() { return kGroupCount; }
const char* groupName(int g) { return kGroups[g].name; }
// The game's keys of a kind: from the list, or from the game's own table.
const std::vector<uint32_t>& keys(int g) {
    static std::vector<uint32_t> s_keys[kGroupCount];
    std::vector<uint32_t>& v = s_keys[g];
    if (!v.empty() || !ok()) return v;
    for (const Spot& s : kSpots) if (s.group == g && s.key && vh::invoke<uint32_t>(kCategory, s.key)) v.push_back(s.key);
    if (!v.empty()) return v;
    for (const Kind& k : kKinds) {
        if (std::string(k.name) != kGroups[g].name) continue;
        readAll();
        for (uint32_t h : g_all) if (vh::invoke<uint32_t>(kCategory, h) == k.category) v.push_back(h);
    }
    return v;
}
bool canMark(int g) {
    for (const Spot& s : kSpots) if (s.group == g && s.key) return true;
    for (const Kind& k : kKinds) if (std::string(k.name) == kGroups[g].name) return true;
    return false;
}
// Finding these moves a side quest on: the game texts you and puts things on the map (seen in game).
bool quest(int g) { const std::string n = kGroups[g].name; return n == "No Flusher Tags" || n == "1010 Murals" || n == "WAiNK Locations" || n == "Ocio Wreck"; }
int keyed(int g) { return int(keys(g).size()); }
int marked(int g) { int n = 0; for (uint32_t h : keys(g)) n += vh::invoke<int>(kFound, h) > 0; return n; }
// Job: counted as found by the game, as if you had picked them up. How many are new.
int mark(int g) {
    if (nocat::ported_zworld::on()) { util::notify("Collectibles wait until you end Zombie World"); return 0; }
    int n = 0, i = 0;
    for (uint32_t h : keys(g)) {
        if (vh::invoke<int>(kFound, h) > 0) continue;
        vh::invoke<void>(kAddFound, h, 1);
        n += vh::invoke<int>(kFound, h) > 0;
        if (++i % 8 == 0) WAIT(0);
    }
    util::log("collect: %s: %d marked as found, %d of %d now", kGroups[g].name, n, marked(g), keyed(g));
    return n;
}
int buildMenu() {
    static int s_id = -1;  // linked from two pages
    if (s_id >= 0) return s_id;
    const int id = s_id = ui::create("Collectibles");
    g_page = ui::create("Collectible Spots");
    ui::get(g_page).rebuild = [](ui::Menu& m) {
        m.title = kGroups[g_group].name;
        m.action("Take Me to the Next One", "The nearest you haven't been to with this menu, and haven't found if the game says so.", [] { next(g_group); });
        std::vector<std::pair<float, int>> v;
        const Vector3 me = game::coords(game::me());
        for (int i = 0; i < kSpotCount; ++i) if (kSpots[i].group == g_group) { const float dx = kSpots[i].x - me.x, dy = kSpots[i].y - me.y; v.push_back({dx * dx + dy * dy, i}); }
        std::sort(v.begin(), v.end());
        for (const auto& e : v) {
            const Spot& s = kSpots[e.second];
            const int i = e.second;
            const std::string name = *s.name ? std::string(s.name) : util::fmt("%s, %.0f m away", kGroups[g_group].name, std::sqrt(e.first));
            m.action(name, *s.note ? s.note : "Takes you there.", [i] { go(i); }).val([i] { return std::string(found(kSpots[i]) > 0 ? "Found" : g_been[i] ? "Been there" : ""); });
        }
    };
    for (int g = 0; g < kGroupCount; ++g)
        ui::get(id).link(kGroups[g].name, g_page, *kGroups[g].hint ? kGroups[g].hint : "Every one there is, nearest first.", [g] { g_group = g; }).val([g] {
            return canMark(g) ? util::fmt("%d / %d", marked(g), keyed(g)) : util::fmt("%d", total(g));
        });
    return id;
}
}  // namespace nocat::collect
