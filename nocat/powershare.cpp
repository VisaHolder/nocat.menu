// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// What the other players should see of this menu's powers. A multiplayer client in the same process finds the four plain C
// functions at the end by their names; without one nothing here does anything.
//   nocat_powers(out, max): 0 when nothing is on, else how many whole numbers it wrote:
//     [0] 1, this layout's number
//     [1] bits 0-2 tornado, hole, sea; 3 the hole swallows; 4-5 and 6-7 what tornado and hole affect; 8-15 collapses so far
//     [2-4] the tornado's foot, [6-8] the hole's centre, [10] the sea: all in cm.  [5] and [9]: their sizes, packed (below)
//     then the rest one after another: kind, how many numbers follow, the numbers (see kinds below)
//   nocat_entities(out, max): the cars and people this menu made and shows, each as the two halves of its reference
//   nocat_hidden(out, max): those it made and keeps out of sight for now: nobody else needs them
//   nocat_others(refs, count): what other players' games move (their bodies, cars, people): the menu's pushes leave them alone
#include "powershare.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <vector>
namespace nocat::powershare {
namespace {
enum Kind { kQuake = 1, kLight, kGravity, kFlame, kField, kInvert, kPortal, kUfo, kEvent };
constexpr double kKeep = 1.5;  // s: an event is told this long, so that one lost message doesn't lose it
constexpr size_t kMost = 420, kEvents = 14, kMade = 64;
struct Told { int id, type; Vector3 at; int v[5]; double when; };
std::vector<Told> g_events;
int g_id = 0;
unsigned g_collapses = 0;
double g_collapsedAt = -100, g_next = 0, g_nextMade = 0, g_nextTint = 0;

// Between the game's thread and whichever one asks.
SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<int> g_out;
std::vector<Entity> g_made, g_hidden, g_theirs;
ULONGLONG g_asked = 0, g_written = 0, g_told = 0;  // GetTickCount64
struct Hold { Hold() { AcquireSRWLockExclusive(&g_lock); } ~Hold() { ReleaseSRWLockExclusive(&g_lock); } };

bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
int whole(float v, float times) { return std::isfinite(v) ? int(std::lround(double(std::clamp(v, -1e6f, 1e6f)) * double(times))) : 0; }
int cm(float m) { return whole(m, 100.f); }
unsigned bits(float v, int most) { return unsigned(std::clamp(whole(v, 1.f), 0, most)); }

std::vector<int> now_(double now) {
    Powers p;
    sandbox::powers(p);
    nocat::extrasn2::powers(p);
    float sea = 0.f;
    const bool moved = extrasn2::movesSea(&sea) || extrasn::movesSea(&sea);  // a tsunami runs on top of Water Level
    if (p.collapses != g_collapses) { g_collapses = p.collapses; g_collapsedAt = now; }
    std::vector<int> v = {
        1,
        int(unsigned(p.tornado) | unsigned(p.hole) << 1 | unsigned(moved) << 2 | unsigned(p.swallow) << 3 | (unsigned(p.tAffect) & 3u) << 4 |
            (unsigned(p.hAffect) & 3u) << 6 | (p.collapses & 255u) << 8),
        cm(p.tAt.x), cm(p.tAt.y), cm(p.tAt.z),
        int(bits(p.tRadius * 10.f, 1023) | bits(p.tHeight, 255) << 10 | bits(p.tSpin, 127) << 18 | bits(p.tLift, 63) << 25),
        cm(p.hAt.x), cm(p.hAt.y), cm(p.hAt.z),
        int(bits(p.hRadius, 127) | bits(p.hPull, 127) << 7 | bits(p.hSwirl * 20.f, 31) << 14 | bits(p.hCore * 2.f, 31) << 19),
        moved ? cm(sea) : 0};
    const size_t bare = v.size();
    const auto put = [&v](int kind, std::initializer_list<int> n) {
        if (v.size() + 2 + n.size() > kMost) return;
        v.push_back(kind);
        v.push_back(int(n.size()));
        v.insert(v.end(), n);
    };
    const bool here = p.quake || p.field || p.invert || p.light;  // these go where you go
    const Vector3 c = here ? game::coords(game::me()) : Vector3{};
    if (p.quake) put(kQuake, {cm(c.x), cm(c.y), cm(c.z), whole(p.qRadius, 10.f), whole(p.qStrength, 10.f)});
    if (p.light) put(kLight, {cm(c.x), cm(c.y), cm(c.z), whole(p.lRadius, 10.f), p.lShare});
    if (const int g = world::nocatGravity()) put(kGravity, {g});
    if (p.flame) put(kFlame, {whole(p.way.x, 10000.f), whole(p.way.y, 10000.f), whole(p.way.z, 10000.f), cm(p.reach)});
    if (p.field) put(kField, {cm(c.x), cm(c.y), cm(c.z), whole(p.fRadius, 10.f), whole(p.fStrength, 10.f), p.fAffect});
    if (p.invert) put(kInvert, {cm(c.x), cm(c.y), cm(c.z), whole(p.iRadius, 10.f), whole(p.iCeiling, 10.f), whole(p.iLift, 10.f), p.iAffect});
    if (p.ufo) put(kUfo, {int(p.ufoShow) | int(p.ufoExtra) << 1 | int(p.ufoBeam) << 2, cm(p.ufoLow)});
    for (int i = 0; i < 4; ++i) {
        Vector3 at, r, u;
        float radius = 0;
        if (!portalfx::door(i, &at, &r, &u, &radius)) continue;
        put(kPortal, {i, cm(at.x), cm(at.y), cm(at.z), whole(r.x, 10000.f), whole(r.y, 10000.f), whole(r.z, 10000.f), whole(u.x, 10000.f), whole(u.y, 10000.f), whole(u.z, 10000.f), cm(radius)});
    }
    for (const Told& e : g_events)
        put(kEvent, {e.id, e.type, int(std::lround(std::clamp(now - e.when, -60.0, 60.0) * 1000.0)), cm(e.at.x), cm(e.at.y), cm(e.at.z), e.v[0], e.v[1], e.v[2], e.v[3], e.v[4]});
    if (!(v[1] & 7) && v.size() == bare && now - g_collapsedAt > kKeep) v.clear();
    return v;
}
// Kept out of sight: vehicles waiting under the ground, a look being tried on.
void sort(std::vector<Entity>& out, std::vector<Entity>& hidden) {
    const Ped me = game::me();
    const std::vector<Entity>& all = game::nocatMade();
    for (size_t i = all.size(); i-- > 0 && out.size() < kMade && hidden.size() < kMade;) {  // the newest first
        const Entity e = all[i];
        if (e == me || !game::exists(e) || !(yes(ENTITY::IS_ENTITY_A_PED(e)) || yes(ENTITY::IS_ENTITY_A_VEHICLE(e)))) continue;
        (game::nocatQuiet(e) || !yes(ENTITY::IS_ENTITY_VISIBLE(e)) ? hidden : out).push_back(e);
    }
}
}  // namespace

void event(int type, const Vector3& at, int a, int b, int c, int d, int e, double when) {
    if (g_events.size() >= kEvents) g_events.erase(g_events.begin());
    g_events.push_back({++g_id, type, at, {a, b, c, d, e}, when > 0 ? when : util::now()});
}

bool theirs(const Entity& e) {
    Hold hold;
    if (g_theirs.empty() || GetTickCount64() - g_told > 3000) return false;
    return std::find(g_theirs.begin(), g_theirs.end(), e) != g_theirs.end();
}

void tick(double now) {
    if (!g_events.empty()) g_events.erase(std::remove_if(g_events.begin(), g_events.end(), [now](const Told& e) { return now - e.when > kKeep; }), g_events.end());
    if (now < g_next) return;
    g_next = now + 0.1;
    {
        Hold hold;
        if (!g_asked || GetTickCount64() - g_asked > 2000) return;
    }
    static bool s_said = false;
    if (!s_said) { s_said = true; util::log("powers: the multiplayer asks for them: the other players see what you do"); }
    std::vector<int> v = now_(now);
    static size_t s_last = 0;
    if ((v.empty() ? 0 : 1) != s_last) { s_last = v.empty() ? 0 : 1; util::log("powers: %s", v.empty() ? "nothing on, nothing told" : util::fmt("telling the others (flags %d, %d numbers)", v[1] & 7, int(v.size())).c_str()); }
    std::vector<Entity> made, hidden;
    const bool look = now >= g_nextMade;
    if (look) { g_nextMade = now + 0.5; sort(made, hidden); }
    if (now >= g_nextTint) { g_nextTint = now + 1.0; portalscene::allowTint(); }  // the others' portals here: blue and purple too
    Hold hold;
    g_out.swap(v);
    if (look) { g_made.swap(made); g_hidden.swap(hidden); }
    g_written = GetTickCount64();
}

void off() {
    Hold hold;
    g_out.clear();
    g_made.clear();
    g_hidden.clear();
    g_theirs.clear();
    g_asked = 0;
}
}  // namespace nocat::powershare

extern "C" int nocat_powers(int* out, int max) {
    using namespace nocat::powershare;
    Hold hold;
    g_asked = GetTickCount64();
    if (!out || max < int(g_out.size()) || g_asked - g_written > 1000) return 0;
    std::copy(g_out.begin(), g_out.end(), out);
    return int(g_out.size());
}
static int give(const std::vector<Entity>& list, unsigned long long* out, int max) {
    nocat::powershare::Hold hold;
    if (!out || GetTickCount64() - nocat::powershare::g_written > 1000) return 0;
    const int n = std::min(max, int(list.size()));
    for (int i = 0; i < n; ++i) { out[i * 2] = list[size_t(i)].a; out[i * 2 + 1] = list[size_t(i)].b; }
    return n;
}
extern "C" int nocat_entities(unsigned long long* out, int max) { return give(nocat::powershare::g_made, out, max); }
extern "C" int nocat_hidden(unsigned long long* out, int max) { return give(nocat::powershare::g_hidden, out, max); }
extern "C" void nocat_others(const unsigned long long* refs, int count) {
    using namespace nocat::powershare;
    Hold hold;
    g_told = GetTickCount64();
    g_theirs.clear();
    for (int i = 0; refs && i < std::min(count, 1024); ++i) { Entity e; e.a = refs[i * 2]; e.b = refs[i * 2 + 1]; g_theirs.push_back(e); }
}
