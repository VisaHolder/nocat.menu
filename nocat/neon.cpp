// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Any colour for a car's own neons. The part in the neon slot brings the lights; the colour is changed here.
// How it was found and what's still a guess: neon-notes.md.
// The game gives every car its own copy of each light its parts bring, and draws from that copy every frame. Only the colour in
// those copies is written: never the part's definition, which all cars share. So it stays by itself, steady, until it's changed.
// Only on 1.0.2.1, only after what's there looks right.
#include "seh.h"
#include "kerosene.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include "fastmem.h"
namespace nocat {
namespace neon {
namespace {
constexpr uint64_t kCarLights = 0x4E9DBE0, kLights = 0x5162130;  // functions: the car's light switches, the lights it has in the world
constexpr uint64_t kItems = 0xAB83EC0, kLightSets = 0x93F35A0;   // data: every item, and the list of those that are light sets
constexpr uint32_t kNeonSlot = 0xE709E2D2u, kRimSlot = 0x439FDDACu, kRimNeon = 0x0F4ECFA1u;
constexpr uint32_t kNeonGroup = 17;  // the neon slot's four lights: seen with all four of the game's parts, none on a car without
constexpr int kMost = 64;

uint64_t base() {
    static const uint64_t b = getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uint64_t>(getGameBase()) : 0;
    return b;
}
bool ptr(uint64_t p) { return p >= 0x10000 && !(p >> 47); }
bool readAt(uint64_t at, void* out, size_t n) { return ptr(at) && memRead(reinterpret_cast<const void*>(at), out, n); }
template <typename T> bool get(uint64_t at, T* out) { return readAt(at, out, sizeof(T)); }
bool putColour(uint64_t light, uint32_t c) { return memWrite(reinterpret_cast<void*>(light + 0x3C), &c, sizeof c); }
bool putStrength(uint64_t light, float s) { return memWrite(reinterpret_cast<void*>(light + 0x2C), &s, sizeof s); }
// The game's own neons are stronger the darker their color looks (white 4.25, green 6, pink 15, blue 45), so they all look as bright.
float strongerFor(int r, int g, int b) {
    const auto lin = [](int x) { return std::pow(float(std::clamp(x, 0, 255)) / 255.f, 2.2f); };
    return 1.f / std::clamp(0.2126f * lin(r) + 0.7152f * lin(g) + 0.0722f * lin(b), 0.094f, 1.f);
}

bool codeOk() {  // the two functions called here start as they do on 1.0.2.1
    static int s_ok = 0;
    if (s_ok) return s_ok > 0;
    static const uint8_t a[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A};
    static const uint8_t b[] = {0xB8, 0x11, 0x05, 0x00, 0x00, 0x48, 0x8D, 0x15, 0x74, 0xD2, 0xA5, 0x05};
    uint8_t got[16];
    const auto same = [&got](uint64_t rva, const uint8_t* want, size_t n) { return readAt(base() + rva, got, n) && !memcmp(got, want, n); };
    s_ok = base() && same(kCarLights, a, sizeof a) && same(kLights, b, sizeof b) ? 1 : -1;
    return s_ok > 0;
}
uint64_t component(uint64_t rva, uint32_t ecs) {
    uint64_t r = 0;
    NC_TRY { r = reinterpret_cast<uint64_t (*)(uint32_t)>(base() + rva)(ecs); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}

// ---- what the game keeps ----
struct Light {  // one light's settings: 0x130 bytes
    float pos[3], range, skip0[4], dir[3], strength, side[3];
    uint32_t colour;             // 3C: FFBBGGRR
    uint8_t skip1[0x58];
    uint32_t flags, skip2;       // 98
    uint32_t id;                 // A0: low 7 bits its group (40: in none, always on), the next 7 which fitting of the group
    uint8_t skip3[0x6C];
    uint32_t bone;               // 110
    uint8_t skip4[9], type, skip5[0x12];
};
static_assert(sizeof(Light) == 0x130 && offsetof(Light, strength) == 0x2C && offsetof(Light, colour) == 0x3C && offsetof(Light, flags) == 0x98 &&
              offsetof(Light, id) == 0xA0 && offsetof(Light, bone) == 0x110 && offsetof(Light, type) == 0x11D, "as the game has it");
bool sane(const Light& l) {
    for (float f : {l.pos[0], l.pos[1], l.pos[2], l.range, l.strength}) if (!std::isfinite(f) || std::fabs(f) > 1e6f) return false;
    return (l.flags & 8) && (l.type == 1 || l.type == 2 || l.type == 4 || l.type == 0x20) && l.range >= 0.f && l.strength >= 0.f;  // 8: the game marks a car's light so
}
struct Car {
    uint32_t ecs = 0;
    uint64_t own = 0, lights[kMost] = {};
    int n = 0;
    vmods::Info info;
};
int pointers(uint64_t countAt, uint64_t listAt, uint64_t* out) {
    uint32_t n = 0;
    uint64_t list = 0;
    if (!get(countAt, &n) || !n || n > 512 || !get(listAt, &list)) return 0;
    n = std::min<uint32_t>(n, kMost);
    return readAt(list, out, n * sizeof(uint64_t)) ? int(n) : 0;
}
bool read(const Vehicle& v, Car* c) {
    if (!codeOk() || !game::exists(v) || !vmods::inspect(v, &c->info) || !c->info.vehicle || !c->info.ecs) return false;
    c->own = component(kCarLights, c->info.ecs);
    uint64_t back = 0;
    if (!ptr(c->own) || !get(c->own + 8, &back) || (back & ~0xFull) != c->info.vehicle) return false;  // it names its car
    c->n = pointers(c->own + 0x7C, c->own + 0x80, c->lights);
    return true;
}
// The name of the fitting a light belongs to, as the game works it out (14061C470). 0: unknown.
uint32_t fittingOf(const Car& c, uint32_t id) {
    const uint32_t group = id & 0x7F, which = id >> 7 & 0x7F;
    uint32_t name = 0;
    if (group != 0x40) {
        struct Group { uint64_t mask, def, more[2]; uint8_t pad[4], index, flags[3]; };
        static_assert(sizeof(Group) == 0x28, "as the game has it");
        uint32_t n = 0, most = 0;
        uint64_t list = 0, names = 0;
        if (!get(c.own + 0x6C, &n) || n > 64 || !get(c.own + 0x70, &list)) return 0;
        for (uint32_t i = 0; i < n; ++i) {
            Group g;
            if (!get(list + i * sizeof g, &g)) return 0;
            if (g.index != group) continue;
            return get(g.def + 0x94, &most) && which < most && get(g.def + 0x98, &names) && get(names + which * 0x18ull, &name) ? name : 0;
        }
        return 0;
    }
    uint32_t blocks = 0, seen = 0;  // the which-th entry in use of a table in blocks of 16
    uint64_t table = 0;
    if (!get(c.own + 0x88, &blocks) || blocks > 64 || !get(c.own + 0x90, &table)) return 0;
    for (uint32_t b = 0; b < blocks; ++b) {
        struct Block { uint8_t used[16]; struct { uint32_t name, pad; uint64_t rec; } e[16]; } k;
        static_assert(sizeof k == 0x110, "as the game has it");
        if (!get(table + b * sizeof k, &k)) return 0;
        for (int i = 0; i < 16; ++i) if (k.used[i] != 0x80 && seen++ == which) return k.e[i].name;
    }
    return 0;
}

// ---- the fittings a part brings ----
uint64_t raw(uint64_t at) { return *reinterpret_cast<const uint64_t*>(at); }
uint32_t raw32(uint64_t at) { return *reinterpret_cast<const uint32_t*>(at); }
uint32_t raw8(uint64_t at) { return *reinterpret_cast<const uint8_t*>(at); }
// The part names its light sets (its trait 3F), each set its fittings. Only reads, in one guarded pass; -1 if it isn't as expected.
int fittings(uint64_t def, uint32_t* out, int cap) {
    NC_TRY {
        const uint32_t all = raw32(def + 0x2C), first = raw8(def + 0x70), ids = raw8(def + 0x71);
        const uint64_t names = raw(def + 0x50), traits = raw(def + 0x30), sets = raw(base() + kLightSets), db = raw(base() + kItems);
        if (all <= first || all - first > 64 || !ptr(names) || !ptr(traits) || !ptr(sets) || !ptr(db)) return -1;
        const uint32_t total = raw32(sets + 0x14);
        const uint64_t list = raw(sets + 0x18);
        if (!total || total > 262144 || !ptr(list)) return -1;
        int k = 0;
        for (uint32_t i = 0; i < all - first; ++i) {
            if (raw32(names + (ids + i) * 4ull) != 0x3F) continue;
            const uint64_t trait = raw(traits + (first + i) * 8ull), p = ptr(trait) ? raw(trait + 0x10) : 0;
            if (!ptr(p)) return -1;
            const uint32_t n = raw32(p + 0x14);
            const uint64_t hashes = raw(p + 0x18);
            if (n > 64 || (n && !ptr(hashes))) return -1;
            for (uint32_t j = 0; j < total && n; ++j) {
                const uint32_t o = raw32(list + j * 4ull);
                if (!o || raw8(db + o + 0x19) != 1) continue;
                const uint32_t h = raw32(db + o + 0x20);
                bool mine = false;
                for (uint32_t x = 0; x < n; ++x) mine |= raw32(hashes + x * 4ull) == h;
                const uint64_t set = mine ? raw(db + o + 0x10) : 0;
                if (!ptr(set)) continue;
                const uint32_t m = raw32(set + 0x1C);
                const uint64_t at = raw(set + 0x20);
                if (m > 128 || (m && !ptr(at))) return -1;
                for (uint32_t x = 0; x < m && k < cap; ++x) out[k++] = raw32(at + x * 0x40ull);
            }
        }
        return k;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return -1;
}
struct Part { uint32_t item = 0; std::vector<uint32_t> fittings; };
const Part* partOf(uint32_t item, uint64_t def) {  // each part is looked up once
    static std::vector<Part> s_known;
    for (const Part& p : s_known) if (p.item == item) return &p;
    uint32_t names[kMost];
    const int n = fittings(def, names, kMost);
    if (n < 0) return nullptr;
    if (s_known.capacity() < 16) s_known.reserve(16);
    if (s_known.size() >= 16) s_known.clear();
    s_known.push_back({item, std::vector<uint32_t>(names, names + n)});
    return &s_known.back();
}
// The fittings of the neon part on the car (and of the neon for the wheels).
std::vector<uint32_t> neonsOn(const Car& c) {
    std::vector<uint32_t> out;
    std::vector<vmods::Part> on;
    uint32_t item = 0, rim = 0;
    vmods::slot(c.info, kNeonSlot, &item);
    vmods::slot(c.info, kRimSlot, &rim);
    if (rim != kRimNeon) rim = 0;
    if ((!item && !rim) || !vmods::parts(c.info, &on)) return out;
    for (const vmods::Part& p : on) if (p.hash && (p.hash == item || p.hash == rim))
        if (const Part* k = partOf(p.hash, p.def)) out.insert(out.end(), k->fittings.begin(), k->fittings.end());
    return out;
}
int neonLights(const Car& c, uint64_t* at, Light* l) {
    uint32_t item = 0, rim = 0;
    vmods::slot(c.info, kNeonSlot, &item);
    vmods::slot(c.info, kRimSlot, &rim);
    const std::vector<uint32_t> names = rim == kRimNeon ? neonsOn(c) : std::vector<uint32_t>();  // the wheels' are told by name
    int n = 0;
    if (!item && names.empty()) return 0;
    for (int i = 0; i < c.n; ++i) {
        if (!get(c.lights[i], &l[n]) || !sane(l[n])) continue;
        if (item && (l[n].id & 0x7F) == kNeonGroup) { at[n++] = c.lights[i]; continue; }
        if (names.empty()) continue;
        const uint32_t name = fittingOf(c, l[n].id);
        if (name && std::count(names.begin(), names.end(), name)) at[n++] = c.lights[i];
    }
    return n;
}

// ---- the cars whose colour was changed ----
struct Kept { uint64_t at; uint32_t id, was, put; float strength, strong; };
struct Changed { Vehicle v; std::vector<Kept> lights; };
std::vector<Changed> g_cars;
}  // namespace

bool supported() { return codeOk(); }

// True when the car's neons have the colour. False: no neon part on it, or fitted just now (its lights come a frame or so later, so call
// it again). Call it as often as the colour changes. After another part is fitted the game brings its own colour back: call it again.
// Finding the lights takes milliseconds (the wheels' most of all: they're told by name), so they're looked up once and then only
// checked: the car's list must still be the same one, and each light the same light. Anything else: looked up again.
struct Found { Vehicle v; uint64_t vehicle = 0, own = 0, list = 0; uint32_t count = 0; int n = 0; uint64_t at[kMost]; uint32_t id[kMost]; double until = 0, next = 0; };
Found g_found;
bool still(const Found& f) {
    uint64_t back = 0, list = 0;
    uint32_t count = 0;
    return f.n && get(f.own + 8, &back) && (back & ~0xFull) == f.vehicle && get(f.own + 0x7C, &count) && count == f.count && get(f.own + 0x80, &list) && list == f.list;
}
bool colour(const Vehicle& v, int r, int g, int b) {
    if (!supported() || !game::exists(v)) return false;
    const double now = util::now();
    if (g_found.v == v && now < g_found.until && still(g_found)) {
        const auto byte = [](int x) { return uint32_t(std::clamp(x, 0, 255)); };
        const uint32_t want = 0xFF000000u | byte(b) << 16 | byte(g) << 8 | byte(r);
        const float stronger = strongerFor(r, g, b);
        bool same = true;
        for (int i = 0; i < g_found.n && same; ++i) {
            uint32_t id = 0;
            same = get(g_found.at[i] + offsetof(Light, id), &id) && id == g_found.id[i];
        }
        if (same) {
            Changed* car = nullptr;
            for (Changed& x : g_cars) if (x.v == v) car = &x;
            if (car && int(car->lights.size()) == g_found.n) {
                for (int i = 0; i < g_found.n; ++i) {
                    Kept& k = car->lights[size_t(i)];
                    if (k.at != g_found.at[i]) { same = false; break; }
                    if (putColour(k.at, want)) k.put = want;
                    const float strong = k.strength * stronger;
                    if (putStrength(k.at, strong)) k.strong = strong;
                }
                if (same) return true;
            }
        }
    }
    if (g_found.v == v && now < g_found.next) return false;  // none found a moment ago
    g_found = Found{};
    g_found.v = v;
    g_found.next = now + 0.25;
    g_cars.erase(std::remove_if(g_cars.begin(), g_cars.end(), [](const Changed& x) { return !game::exists(x.v); }), g_cars.end());
    Car c;
    if (!read(v, &c)) return false;
    uint64_t at[kMost];
    static Light l[kMost];
    const int n = neonLights(c, at, l);
    if (!n) return false;
    Changed* car = nullptr;
    for (Changed& x : g_cars) if (x.v == v) car = &x;
    if (!car) {
        g_cars.push_back({v, {}});
        car = &g_cars.back();
    }
    const auto byte = [](int x) { return uint32_t(std::clamp(x, 0, 255)); };
    const uint32_t want = 0xFF000000u | byte(b) << 16 | byte(g) << 8 | byte(r);
    const float stronger = strongerFor(r, g, b);
    std::vector<Kept> kept;
    bool all = true;
    for (int i = 0; i < n; ++i) {
        Kept k{at[i], l[i].id, l[i].colour, l[i].colour, l[i].strength, l[i].strength};
        for (const Kept& o : car->lights) if (o.at == k.at && o.id == k.id && o.put == l[i].colour) {  // still the colour put there
            k.was = o.was;
            if (o.strong == l[i].strength) k.strength = o.strength;
        }
        if (l[i].colour != want) {
            if (putColour(at[i], want)) k.put = want;
            else all = false;
        }
        const float strong = k.strength * stronger;
        if (l[i].strength != strong && putStrength(at[i], strong)) k.strong = strong;
        kept.push_back(k);
    }
    car->lights.swap(kept);
    g_found.vehicle = c.info.vehicle;
    g_found.own = c.own;
    if (get(c.own + 0x7C, &g_found.count) && get(c.own + 0x80, &g_found.list)) {
        g_found.n = n;
        for (int i = 0; i < n; ++i) { g_found.at[i] = at[i]; g_found.id[i] = l[i].id; }
        g_found.until = util::now() + 30;
        g_found.next = 0;
    }
    return all;
}

// The part's own colour again. Only where the colour put there still is: anything else is the game's.
void restore(const Vehicle& v) {
    g_found = Found{};
    for (size_t i = 0; i < g_cars.size(); ++i) {
        if (!(g_cars[i].v == v)) continue;
        Car c;
        if (read(v, &c)) for (const Kept& k : g_cars[i].lights) {
            Light l;
            if (std::count(c.lights, c.lights + c.n, k.at) && get(k.at, &l) && sane(l) && l.id == k.id && l.colour == k.put) {
                if (k.was != k.put) putColour(k.at, k.was);
                if (l.strength == k.strong && k.strong != k.strength) putStrength(k.at, k.strength);
            }
        }
        g_cars.erase(g_cars.begin() + std::ptrdiff_t(i));
        return;
    }
}

// What the game has now.
bool state(const Vehicle& v, std::string* what) {
    Car c;
    const bool ok = read(v, &c);
    uint64_t at[kMost];
    static Light l[kMost];
    const int n = ok ? neonLights(c, at, l) : 0;
    uint32_t item = 0;
    if (ok) vmods::slot(c.info, kNeonSlot, &item);
    if (what) {
        *what = ok ? util::fmt("neon part %08X, %d of the car's %d lights are its neons", item, n, c.n) : std::string("the car's lights can't be read");
        for (int i = 0; i < n; ++i) *what += util::fmt("%s %d %d %d", i ? "," : ":", int(l[i].colour & 0xFF), int(l[i].colour >> 8 & 0xFF), int(l[i].colour >> 16 & 0xFF));
    }
    return n > 0;
}

// Test builds, on the worker fiber (it waits, about 12 s), on a car with a neon part fitted. The log says what to look for.
std::string probe(const Vehicle& v) {
    std::string all, s;
    const auto say = [&all](const std::string& t) { util::log("neon: %s", t.c_str()); all += t + "\n"; };
    Car c;
    if (!read(v, &c)) { say("the car's lights can't be read"); return all; }
    const std::vector<uint32_t> names = neonsOn(c);
    s.clear();
    for (uint32_t h : names) s += util::fmt(" %08X", h);
    say(util::fmt("fittings the neon part brings:%s", s.empty() ? " none" : s.c_str()));
    uint64_t world[kMost] = {}, uses[kMost] = {};
    const uint64_t lit = component(kLights, c.info.ecs);
    const int inWorld = ptr(lit) ? pointers(lit + 0x2C, lit + 0x30, world) : 0;
    for (int i = 0; i < inWorld; ++i) get(world[i] + 0xE0, &uses[i]);
    uint32_t packs = 0;
    if (ptr(lit)) get(lit + 0x3C, &packs);
    say(util::fmt("%d lights, %d in the world one by one, %u packs", c.n, inWorld, packs));
    for (int i = 0; i < c.n; ++i) {
        Light l;
        if (!get(c.lights[i], &l)) continue;
        const uint32_t name = fittingOf(c, l.id);
        say(util::fmt("  %s light %d: fitting %08X group %u type %u pos %.2f %.2f %.2f range %.2f strength %.3f colour %08X flags %08X%s%s",
                      std::count(names.begin(), names.end(), name) ? "NEON" : "other", i, name, l.id & 0x7F, l.type, l.pos[0], l.pos[1], l.pos[2], l.range, l.strength,
                      l.colour, l.flags, std::count(uses, uses + inWorld, c.lights[i]) ? " in the world" : "", sane(l) ? "" : " NOT AS EXPECTED"));
    }
    state(v, &s);
    say("before: " + s);
    const struct { const char* name; int r, g, b; } steps[] = {{"red", 255, 0, 0}, {"orange", 255, 90, 0}, {"purple", 120, 0, 255}, {"cyan", 0, 255, 255}};
    for (const auto& x : steps) {
        bool got = false;
        for (int f = 0; f < 120 && game::exists(v); ++f) {
            if (f < 10 && !got) got = colour(v, x.r, x.g, x.b);  // once is enough: the rest of the time nothing is written
            WAIT(0);
        }
        state(v, &s);
        say(util::fmt("the neons should be %s: %s, %s", x.name, got ? "written" : "NOT written", s.c_str()));
    }
    for (int f = 0; f < 180 && game::exists(v); ++f) {  // all the way round, ten colours a second
        const float h = float(f % 90) / 15.f;
        const auto part = [h](float at) { return int(std::clamp(std::fabs(std::fmod(h + at, 6.f) - 3.f) - 1.f, 0.f, 1.f) * 255.f); };
        if (f % 6 == 0) colour(v, part(0.f), part(4.f), part(2.f));
        WAIT(0);
    }
    restore(v);
    for (int f = 0; f < 30; ++f) WAIT(0);
    state(v, &s);
    say("after, the same as before: " + s);
    return all;
}

// Test builds: every light the car has now, in the log. Returns how many.
int dump(const Vehicle& v, const char* tag) {
    Car c;
    if (!read(v, &c)) { util::log("neon: %s: the car's lights can't be read", tag); return 0; }
    uint32_t item = 0, rim = 0;
    vmods::slot(c.info, kNeonSlot, &item);
    vmods::slot(c.info, kRimSlot, &rim);
    util::log("neon: %s: neon part %08X, rim part %08X, %d lights", tag, item, rim, c.n);
    std::vector<vmods::Part> on;
    if (vmods::parts(c.info, &on)) for (const auto& p : on) if (p.hash && (p.hash == item || p.hash == rim)) {
        std::string t;
        NC_TRY {
            const uint32_t all = raw32(p.def + 0x2C), first = raw8(p.def + 0x70), ids = raw8(p.def + 0x71);
            const uint64_t names = raw(p.def + 0x50);
            if (all < 256 && ptr(names)) for (uint32_t i = first; i < all; ++i) t += util::fmt(" %02X", raw32(names + (ids + i - first) * 4ull));
        } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { t += " ?"; }
        util::log("neon: %s: part %08X traits:%s", tag, p.hash, t.c_str());
    }
    for (int i = 0; i < c.n; ++i) {
        Light l;
        if (get(c.lights[i], &l)) util::log("neon: %s: light %d fitting %08X group %u type %u range %.2f strength %.2f colour %08X", tag, i, fittingOf(c, l.id), l.id & 0x7F, l.type, l.range, l.strength, l.colour);
    }
    return c.n;
}
// Test builds: one light's colour (-1: all of them). Returns what it was.
uint32_t paint(const Vehicle& v, int which, uint32_t colour) {
    Car c;
    uint32_t was = 0;
    if (!read(v, &c)) return 0;
    for (int i = 0; i < c.n; ++i) {
        Light l;
        if ((which >= 0 && i != which) || !get(c.lights[i], &l) || !sane(l)) continue;
        was = l.colour;
        putColour(c.lights[i], colour);
    }
    return was;
}
std::string timings(const Vehicle& v) {  // what each step of finding the lights takes
    std::string out;
    const auto time = [&out](const char* name, auto f) { const double from = util::now(); for (int i = 0; i < 5; ++i) f(); out += util::fmt("%s %.3f ms, ", name, 200.0 * (util::now() - from)); };
    Car c;
    vmods::Info info;
    uint32_t x = 0;
    static Light l[kMost];
    uint64_t at[kMost];
    std::vector<vmods::Part> on;
    time("exists", [&] { game::exists(v); });
    time("inspect", [&] { vmods::inspect(v, &info); });
    time("read", [&] { read(v, &c); });
    time("one read", [&] { get(c.own + 8, &at[0]); });
    time("one light", [&] { if (c.n) get(c.lights[0], &l[0]); });
    time("slot", [&] { vmods::slot(c.info, kNeonSlot, &x); });
    time("parts", [&] { vmods::parts(c.info, &on); });
    time("names", [&] { neonsOn(c); });
    time("a fitting", [&] { if (c.n && get(c.lights[0], &l[0])) fittingOf(c, l[0].id); });
    time("all lights", [&] { neonLights(c, at, l); });
    time("colour", [&] { colour(v, 255, 0, 0); });
    return out;
}
uint32_t colourNow(const Vehicle& v) {
    Car c;
    uint64_t at[kMost];
    static Light l[kMost];
    return read(v, &c) && neonLights(c, at, l) ? l[0].colour : 0;
}
int groupOf(const Vehicle& v, int which) {
    Car c;
    Light l;
    return read(v, &c) && which >= 0 && which < c.n && get(c.lights[which], &l) ? int(l.id & 0x7F) : -1;
}
}  // namespace neon
}  // namespace nocat
