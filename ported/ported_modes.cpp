// World > Game Modes: things to play and to watch. The beach landing, the smarter traffic, the wild streets
// and the builder's scenes are in ported_modes2.cpp, behind the same three functions.
//   Street Races                  Octane, Nihtmaere, c4e17b9 (MIT)                    github.com/Nihtmaere/Octane
//   Demolition Derby, Gang Against Police, Survival
//                                 KastCity, Raiyzen-code, 85482dc (MIT)               github.com/Raiyzen-code/KastCity
//   Fist Fights                   KronosWagerFightClub, KronosQC, 92800b9 (MIT)       github.com/KronosQC21/KronosWagerFightClub
//   Zombies                       Leonida Infectada, Buzzacaro, be2bd6b (MIT)         github.com/Buzzacar0/infeccao
//                                 its zombies: Leonida Undead, ssyst3mfr (MIT)        github.com/ssyst3mfr/leonida-undead
// The licences are in licenses/ported/modes.txt.
// One mode at a time, each started and stopped by its own row. A mission, a loading screen or your death ends it, and what it made goes with it.
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::ported_modes2 {
void install(int modes);  // its rows on Game Modes, its other pages where they belong
void tick(double now);
void off();
}  // namespace nocat::ported_modes2

namespace world { void clockBack(); void copsBack(); float pace(); }  // world.cpp: what the player set there
namespace nocat::extrasv { bool cityDark(); }  // City Lights Out
namespace nocat::ported_better { void zombieWalk(const Ped& p, bool on); }
namespace nocat::ported_zworld { bool on(); }  // Zombie World

// ---- what every mode shares (declared again in ported_modes2.cpp) ----
namespace nocat::modes {
namespace {
const char* g_name = nullptr;
void (*g_stop)(const char* why) = nullptr;
double g_badSince = 0;
struct Hate { Hash a, b; int old; };
std::vector<Hate> g_hates;
}  // namespace
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool alive(const Ped& p) { return game::exists(p) && !yes(ENTITY::IS_ENTITY_DEAD(p)) && !yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE)); }
bool loading() { return yes(CAM::IS_SCREEN_FADED_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()); }
const char* blocked() {  // why nothing can start now; nullptr: it can
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me) || loading()) return "Wait until you're in the game";
    if (weatherfix::missionNow() == 1) return "Not during a mission or an activity";
    if (!alive(me)) return "Not while you're down";
    if (noclip::active() || freecam::active() || spooner::active()) return "Turn Noclip, the freecam or the builder off first";
    if (teleport::busy()) return "Still teleporting";
    return nullptr;
}
bool begin(const char* name, void (*stop)(const char*)) {  // false: it says why
    if (g_stop) { util::notify("%s is still running: stop it first", g_name); return false; }
    if (const char* why = blocked()) { util::notify("%s", why); return false; }
    g_name = name;
    g_stop = stop;
    g_badSince = 0;
    return true;
}
void ended() { g_stop = nullptr; g_name = nullptr; }
const char* current() { return g_name; }
void stopAll(const char* why) { if (g_stop) g_stop(why); }
void watch(double now) {  // a mission, a loading screen: the mode ends
    if (!g_stop) return;
    if (teleport::busy()) { g_badSince = 0; return; }
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me) || loading()) {
        if (g_badSince <= 0) g_badSince = now;
        if (now - g_badSince > 0.7) g_stop("a loading screen came");
        return;
    }
    g_badSince = 0;
    if (weatherfix::missionNow() == 1) g_stop("a mission began");
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand()) / float(RAND_MAX); }
float faceTo(const Vector3& from, const Vector3& to) { return std::atan2(-(to.x - from.x), to.y - from.y); }  // the game's own unit: radians
bool dry(const Vector3& at, float ground) {
    if (!game::nativeOk(0x5D9D3FC0230C96F5ull)) return true;
    alignas(16) float h[4] = {};
    return !yes(WATER::GET_WATER_HEIGHT_NO_WAVES(game::vec(at.x, at.y, at.z + 3.f), reinterpret_cast<Any>(h))) || !std::isfinite(h[0]) || h[0] < ground + 0.5f;
}
// A dry spot on about your level, as near to that angle and distance as there is one.
bool spot(const Vector3& c, float angle, float distance, float level, Vector3* out) {
    for (int i = 0; i < 14; ++i) {
        const float a = angle + (i % 2 ? 1.f : -1.f) * 0.13f * float((i + 1) / 2), d = distance * (i < 7 ? 1.f : 0.75f);
        const Vector3 p = game::vec(c.x + std::cos(a) * d, c.y + std::sin(a) * d, c.z + 1.f);
        float z = 0;
        if (!game::groundZ(p, &z) || std::fabs(z - c.z) > level || !dry(p, z)) continue;
        *out = game::vec(p.x, p.y, z);
        return true;
    }
    return false;
}
std::vector<uint64_t> models_(models::Kind kind, std::initializer_list<const char*> categories) {
    std::vector<uint64_t> keys;
    for (const models::Model& m : models::list(kind)) {
        if (m.state < 0 || !m.key) continue;
        for (const char* c : categories) if (m.category == c && std::find(keys.begin(), keys.end(), m.key) == keys.end()) keys.push_back(m.key);
    }
    return keys;
}
std::vector<uint64_t> loadSome(std::vector<uint64_t> pool, size_t want, int ms) {  // worker fiber: it waits
    std::vector<uint64_t> got;
    for (int i = 0; i < 10 && !pool.empty() && got.size() < want; ++i) {
        const size_t at = size_t(rand()) % pool.size();
        if (game::loadModel(pool[at], ms)) got.push_back(pool[at]);
        pool.erase(pool.begin() + long(at));
    }
    return got;
}
std::vector<Entity> g_late;  // what the game wouldn't let go of yet (a car whose driver went in the same frame): asked again until it is gone
void gone(Entity e) {  // never the car you sit in
    if (!e.valid() || !game::exists(e) || e == game::vehicle() || e == game::me()) return;
    const Entity was = e;
    if (!game::deleteEntity(e) && g_late.size() < 128) g_late.push_back(was);
}
void lateTick(double now) {
    static double s_next = 0;
    static int s_tries = 0;
    if (g_late.empty()) { s_tries = 0; return; }
    if (now < s_next && now + 1 > s_next) return;
    s_next = now + 0.2;
    g_late.erase(std::remove_if(g_late.begin(), g_late.end(), [](Entity e) { return !game::exists(e) || e == game::vehicle() || game::deleteEntity(e); }), g_late.end());
    if (++s_tries > 50) { util::log("game modes: %zu thing(s) the game keeps", g_late.size()); g_late.clear(); }
}
// Two sides of our own that people of a mode are put in. The game knows GTA V's gang groups no more: people put in one of those (AMBIENT_GANG_LOST) stayed
// without a group, and nobody without one can be made anyone's enemy, so both sides stood there. NOCAT_LANDING does the same for the beach.
Hash g_sides[2] = {};
void join(const Ped& p, int s) {
    {  // every time: another save drops the groups, and making one again does no harm
        const Hash name = util::joaat(s ? "NOCAT_SIDE_B" : "NOCAT_SIDE_A");
        alignas(16) uint32_t out[4] = {};
        PED::ADD_RELATIONSHIP_GROUP(int(name), reinterpret_cast<Any>(out));
        g_sides[s] = out[0] ? out[0] : name;
    }
    PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, g_sides[s]);
}
// Their two groups made enemies, both ways; what they were to each other before comes back with calm(). One of them must be in a side of ours.
bool hate(const Ped& x, const Ped& y) {
    bool ok = true;
    for (const auto& [p, q] : {std::make_pair(x, y), std::make_pair(y, x)}) {
        const Hash a = PED::GET_PED_RELATIONSHIP_GROUP_HASH(p), b = PED::GET_PED_RELATIONSHIP_GROUP_HASH(q);
        if (!a || !b || a == b) { ok = false; continue; }
        if (std::none_of(g_hates.begin(), g_hates.end(), [a = a, b = b](const Hate& h) { return h.a == a && h.b == b; })) {
            const int old = int(PED::GET_RELATIONSHIP_BETWEEN_PEDS(p, q));
            g_hates.push_back({a, b, old >= 0 && old <= 5 ? old : 0});  // 0: nothing to each other, this game's own "none"
        }
        PED::SET_RELATIONSHIP_BETWEEN_GROUPS(5, a, b);
        const int now = int(PED::GET_RELATIONSHIP_BETWEEN_PEDS(p, q));
        if (now != 5) { ok = false; util::log("game modes: the groups %08X and %08X couldn't be made enemies (%d)", a, b, now); }
    }
    return ok;
}
void calm() {
    for (const Hate& h : g_hates) PED::SET_RELATIONSHIP_BETWEEN_GROUPS(h.old, h.a, h.b);
    g_hates.clear();
}
void sidesGone() {  // Turn Everything Off, unload
    calm();
    for (Hash& s : g_sides) { if (s) PED::REMOVE_RELATIONSHIP_GROUP(s); s = 0; }
}
// No police while a mode runs; your own limit comes back after it.
int g_maxStars = -1;
void noPolice(const Ped& me) {
    if (g_maxStars < 0) g_maxStars = PLAYER::GET_MAX_WANTED_LEVEL();
    PLAYER::SET_MAX_WANTED_LEVEL(0);
    PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me);
    PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, TRUE);
}
void policeBack() {
    if (g_maxStars < 0) return;
    const Ped me = game::me();
    if (game::exists(me)) PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(me, player::state().neverWanted ? TRUE : FALSE);
    PLAYER::SET_MAX_WANTED_LEVEL(g_maxStars > 0 ? g_maxStars : 5);
    g_maxStars = -1;
}
int page(const char* title) {
    for (int i = 0; i < ui::menuCount(); ++i) if (ui::get(i).title == title) return i;
    return -1;
}
void bar(const std::string& s, uint32_t edge) {  // one flat line of text at the top of the screen
    const float w = std::max(ui::PX(220.f), ui::textWidth(s, 0.0175f) + ui::PX(36.f)), h = ui::PY(34.f), x = 0.5f - w / 2, y = ui::PY(20.f);
    ui::rect(x, y, w, h, 0x0B0B10D8);
    ui::rect(x, y, ui::PX(3.f), h, edge);
    ui::text(s, 0.5f, y + h / 2, 0.0175f, 0xF2F6FFFFu, 1);
}
// LB held and that button pressed, with the menu closed. Straight from the pad: ui::padComboPressed only knows the menu's own combos.
namespace {
int g_pad = 0xFFFF, g_padWas = 0xFFFF, g_chords = 0;
double g_chordsAt = -1;
}  // namespace
void readPad() {
    g_padWas = g_pad;
    if (ui::isOpen() || ui::textInputActive()) { g_pad = g_padWas = 0xFFFF; return; }  // a button still held from the menu isn't a press
    util::Pad p{};
    g_pad = util::padState(&p) ? p.buttons : 0;
}
bool padChord(int button) { return !ui::isOpen() && !ui::textInputActive() && (g_pad & 0x0100) && (g_pad & button) && !(g_padWas & button); }
void useChords(int buttons) { g_chords = buttons; g_chordsAt = util::now(); }  // every frame, by the mode that runs
int padChords() { return g_chords && std::fabs(util::now() - g_chordsAt) < 0.25 ? g_chords : 0; }  // the game and our other features leave them alone
}  // namespace nocat::modes

namespace nocat::ported_modes {
using namespace nocat::modes;
// ==== Street Races (Octane): drive a route once to record it, then race it against the clock ====
namespace race {
namespace logic {
inline float dist2d(const Vector3& a, const Vector3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
inline float dist(const Vector3& a, const Vector3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

constexpr float kStep = 3.f;          // m between two looks at the route while recording
constexpr float kSpacing = 160.f;     // m: a checkpoint at least this often
constexpr float kCorner = 45.f;       // m: ... or after a turn, but never closer than this
constexpr float kTurnCos = 0.766f;    // a turn: 40 degrees or more since the last checkpoint
constexpr float kMinLength = 200.f;   // m: the shortest race
constexpr float kLoopRange = 35.f;    // m: a drive that ends this close to its start, going the same way, is a circuit
constexpr float kLoopLength = 400.f;  // m: the shortest circuit
constexpr float kMinLast = 25.f;      // m: a checkpoint closer than this to the finish is dropped
constexpr float kHalfWidth = 16.f;    // m to each side of a checkpoint that still counts
constexpr float kHeight = 10.f;       // m above or below it (a bridge over the road doesn't count)
constexpr size_t kMaxGates = 300;

// A checkpoint: a line across the road at p, crossed going (dx, dy).
struct Gate {
    Vector3 p;
    float dx = 0, dy = 1;
};

// Did the move a -> b cross the line the right way? *at: where between the two (0..1), for times finer than a frame.
inline bool crosses(const Gate& g, Vector3 a, Vector3 b, float* at) {
    const float s0 = (a.x - g.p.x) * g.dx + (a.y - g.p.y) * g.dy;
    const float s1 = (b.x - g.p.x) * g.dx + (b.y - g.p.y) * g.dy;
    if (!(s0 < 0.f && s1 >= 0.f)) return false;
    const float f = s0 / (s0 - s1);
    const float x = a.x + (b.x - a.x) * f - g.p.x, y = a.y + (b.y - a.y) * f - g.p.y, z = a.z + (b.z - a.z) * f - g.p.z;
    if (std::fabs(x * g.dy - y * g.dx) > kHalfWidth || std::fabs(z) > kHeight) return false;
    if (at) *at = f;
    return true;
}

// A best time: one per number of laps and vehicle. splits: seconds from GO at every checkpoint, the last one is the time.
struct Record {
    int laps = 1;
    uint64_t car = 0;
    std::string carName;
    double time = 0;
    std::vector<double> splits;
};

struct Race {
    std::string name;
    std::vector<Gate> gates;  // the start line first. Point to point: the last one is the finish; a circuit: the start is
    bool loop = false;
    float heading = 0.f;      // which way the vehicle faces at the start (the game's own unit)
    int laps = 1;
    std::vector<Record> records;

    int lapCount() const { return loop ? std::max(1, laps) : 1; }
    int perLap() const { return loop ? int(gates.size()) : int(gates.size()) - 1; }
    int total(int lapsRun) const { return perLap() * (loop ? std::max(1, lapsRun) : 1); }
    const Gate& target(int i) const { return gates[size_t(i + 1) % gates.size()]; }
    float length() const {  // straight lines between the checkpoints
        float d = 0;
        for (size_t i = 1; i < gates.size(); ++i) d += dist(gates[i - 1].p, gates[i].p);
        if (loop && gates.size() > 1) d += dist(gates.back().p, gates.front().p);
        return d;
    }
    const Record* best(int lapsRun) const {
        const Record* r = nullptr;
        for (const Record& x : records)
            if (x.laps == lapsRun && (!r || x.time < r->time)) r = &x;
        return r;
    }
    // Keeps r if it's this vehicle's best over that many laps. True: kept.
    bool put(const Record& r) {
        for (Record& x : records)
            if (x.laps == r.laps && x.car == r.car) {
                if (r.time >= x.time) return false;
                x = r;
                return true;
            }
        records.push_back(r);
        return true;
    }
};

// Turns a drive into checkpoints: one every kSpacing metres, and one after each corner.
class Recorder {
public:
    void start(Vector3 p, float heading) {
        *this = Recorder();
        last_ = p;
        heading_ = heading;
        Gate g;
        g.p = p;
        gates_.push_back(g);
    }
    void add(Vector3 p) {
        const float d = dist(p, last_);
        if (gates_.empty() || d < kStep) return;
        const float dx = p.x - last_.x, dy = p.y - last_.y, flat = std::sqrt(dx * dx + dy * dy);
        last_ = p;
        length_ += d;
        since_ += d;
        if (flat < 0.5f * d) return;  // falling: no direction to take from it
        ux_ = dx / flat;
        uy_ = dy / flat;
        if (!moved_) {
            moved_ = true;
            gates_[0].dx = rx_ = ux_;
            gates_[0].dy = ry_ = uy_;
        }
        if (since_ >= kSpacing || (since_ >= kCorner && ux_ * rx_ + uy_ * ry_ <= kTurnCos)) {
            Gate g;
            g.p = p;
            g.dx = rx_ = ux_;
            g.dy = ry_ = uy_;
            gates_.push_back(g);
            since_ = 0;
        }
    }
    float length() const { return length_; }
    size_t gates() const { return gates_.size(); }
    bool full() const { return gates_.size() >= kMaxGates; }
    // The race this drive makes, ending at p. False: too short.
    bool finish(Vector3 p, Race* out) const {
        if (!moved_ || length_ + dist(p, last_) < kMinLength) return false;
        Race r;
        r.heading = heading_;
        r.gates = gates_;
        const Gate& s = gates_.front();
        if (length_ >= kLoopLength && dist2d(p, s.p) <= kLoopRange && std::fabs(p.z - s.p.z) <= kHeight &&
            ux_ * s.dx + uy_ * s.dy > 0.3f) {
            while (r.gates.size() > 1 && dist2d(r.gates.back().p, s.p) < kMinLast + kLoopRange) r.gates.pop_back();
            if (r.gates.size() >= 3) {
                r.loop = true;
                r.laps = 3;
                *out = r;
                return true;
            }
            r.gates = gates_;
        }
        while (r.gates.size() > 1 && dist2d(r.gates.back().p, p) < kMinLast) r.gates.pop_back();
        Gate f;
        f.p = p;
        f.dx = ux_;
        f.dy = uy_;
        r.gates.push_back(f);
        *out = r;
        return true;
    }

private:
    std::vector<Gate> gates_;
    Vector3 last_;
    float heading_ = 0, length_ = 0, since_ = 0, ux_ = 0, uy_ = 1, rx_ = 0, ry_ = 1;
    bool moved_ = false;
};

// One attempt. step() with every frame's move and its two times (seconds on one clock).
struct Run {
    const Race* race = nullptr;
    int laps = 1;
    double go = 0;               // the clock at GO
    std::vector<double> splits;  // seconds from GO

    int next() const { return int(splits.size()); }
    bool done() const { return !race || next() >= race->total(laps); }
    int step(Vector3 a, Vector3 b, double t0, double t1) {
        int n = 0;
        float f = 0;
        while (!done() && crosses(race->target(next()), a, b, &f)) {
            const double t = t0 + (t1 - t0) * double(f) - go;
            if (!splits.empty() && t < splits.back()) break;  // two lines in one frame, in the wrong order
            splits.push_back(std::max(0.0, t));
            ++n;
        }
        return n;
    }
};

// 83.456 -> "1:23.45" (cut, not rounded: a time never shows better or worse than its neighbour's order).
inline std::string timeText(double s) {
    const long long cs = (long long)std::floor(std::max(0.0, s) * 100.0 + 1e-6);
    char b[48];
    if (cs >= 360000) snprintf(b, sizeof(b), "%lld:%02lld:%02lld.%02lld", cs / 360000, cs / 6000 % 60, cs / 100 % 60, cs % 100);
    else snprintf(b, sizeof(b), "%lld:%02lld.%02lld", cs / 6000, cs / 100 % 60, cs % 100);
    return b;
}
inline std::string gapText(double s) {
    char b[32];
    snprintf(b, sizeof(b), "%+.2f", s);
    return b;
}

inline std::string cleanName(std::string s) {
    for (char& c : s)
        if (c == '|' || c == '\r' || c == '\n') c = ' ';
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// ---- races.txt ----
inline std::string write(const std::vector<Race>& races) {
    std::string out =
        "# Street races. race|name|circuit 0/1|heading|laps, then its lines:\n"
        "#   gate|x|y|z|direction x|direction y   (the start line first)\n"
        "#   best|laps|vehicle key|vehicle|seconds at each checkpoint, the last is the time\n"
        "# Written by the menu. To share a race, copy its race and gate lines.\n";
    char b[256];
    for (const Race& r : races) {
        snprintf(b, sizeof(b), "|%d|%.5f|%d\n", r.loop ? 1 : 0, r.heading, r.laps);
        out += "race|" + cleanName(r.name) + b;
        for (const Gate& g : r.gates) {
            snprintf(b, sizeof(b), "gate|%.3f|%.3f|%.3f|%.5f|%.5f\n", g.p.x, g.p.y, g.p.z, g.dx, g.dy);
            out += b;
        }
        for (const Record& x : r.records) {
            snprintf(b, sizeof(b), "best|%d|%016llX|", x.laps, (unsigned long long)x.car);
            out += b + cleanName(x.carName) + "|";
            for (size_t i = 0; i < x.splits.size(); ++i) {
                snprintf(b, sizeof(b), "%s%.3f", i ? "," : "", x.splits[i]);
                out += b;
            }
            out += "\n";
        }
    }
    return out;
}

inline std::vector<std::string> cut(const std::string& s, char sep) {
    std::vector<std::string> v;
    size_t a = 0;
    for (;;) {
        const size_t e = s.find(sep, a);
        v.push_back(s.substr(a, e == std::string::npos ? e : e - a));
        if (e == std::string::npos) return v;
        a = e + 1;
    }
}

// What can't be raced is left out: *dropped counts those races and times (logged).
inline std::vector<Race> read(const std::vector<std::string>& lines, int* dropped) {
    std::vector<Race> all, good;
    int bad = 0;
    auto num = [](const std::string& s) { return strtof(s.c_str(), nullptr); };
    for (std::string l : lines) {
        while (!l.empty() && (l.back() == '\r' || l.back() == '\n')) l.pop_back();
        const std::vector<std::string> f = cut(l, '|');
        if (f[0] == "race" && f.size() >= 5) {
            Race r;
            r.name = cleanName(f[1]);
            if (r.name.empty()) r.name = "Race";
            r.loop = atoi(f[2].c_str()) != 0;
            r.heading = num(f[3]);
            if (!std::isfinite(r.heading)) r.heading = 0.f;
            r.laps = std::max(1, std::min(20, atoi(f[4].c_str())));
            all.push_back(r);
        } else if (f[0] == "gate" && f.size() >= 6 && !all.empty()) {
            Gate g;
            g.p.x = num(f[1]), g.p.y = num(f[2]), g.p.z = num(f[3]);
            const float dx = num(f[4]), dy = num(f[5]), n = std::sqrt(dx * dx + dy * dy);
            if (!std::isfinite(g.p.x + g.p.y + g.p.z) || !std::isfinite(n) || n < 0.1f || all.back().gates.size() > kMaxGates + 1) {
                all.back().laps = 0;  // a line missing: not the route that was driven
                continue;
            }
            g.dx = dx / n, g.dy = dy / n;
            all.back().gates.push_back(g);
        } else if (f[0] == "best" && f.size() >= 5 && !all.empty()) {
            Record r;
            r.laps = atoi(f[1].c_str());
            r.car = strtoull(f[2].c_str(), nullptr, 16);
            r.carName = cleanName(f[3]);
            for (const std::string& t : cut(f[4], ',')) r.splits.push_back(strtod(t.c_str(), nullptr));
            r.time = r.splits.back();
            all.back().records.push_back(r);
        }
    }
    for (Race& r : all) {
        if (r.laps < 1 || r.gates.size() < (r.loop ? 3u : 2u)) {
            ++bad;
            continue;
        }
        std::vector<Record> times;
        times.swap(r.records);
        for (const Record& x : times) {
            bool ok = x.laps >= 1 && x.laps <= 20 && (r.loop || x.laps == 1) && int(x.splits.size()) == r.total(x.laps) && x.time > 0;
            for (size_t i = 0; ok && i < x.splits.size(); ++i)
                ok = std::isfinite(x.splits[i]) && (i == 0 || x.splits[i] >= x.splits[i - 1]);
            if (!ok || !r.put(x)) ++bad;
        }
        good.push_back(r);
    }
    if (dropped) *dropped = bad;
    return good;
}
}  // namespace logic
namespace {

using logic::Race;
using logic::Record;

void say(const std::string& t) { util::notify("%s", t.c_str()); }
void note(const std::string& t) { util::log("%s", t.c_str()); }
void put(const std::string& t, float x, float middle, float size, uint32_t color) { ui::text(t, x, middle, size, color, 1); }
Vehicle driving() { return game::driverSeat() ? game::vehicle() : Vehicle{}; }
std::string carName(uint64_t key) {
    for (const models::Model& m : models::list(models::VEHICLES)) if (m.key == key) return m.title.empty() ? m.name : m.title;
    return "";
}
void halt(const char* why);

enum class State { Idle, Recording, Placing, Countdown, Racing, Finished };
constexpr double kCountdown = 3, kShowSplit = 3, kShowResult = 10, kAway = 2;  // seconds; kAway: out of the driver's seat
constexpr float kPost = 8.f;           // metres from the middle of the road to each post; passing wider still counts
constexpr int kMaxLaps = 20;
constexpr uint32_t kNext = 0x9AA3B800, kCyan = 0xFFFFFF00, kGreen = 0x3CF5BE00, kRed = 0xFF4D6D00, kWhite = 0xF2F6FF00, kDim = 0x9AA3B800;

std::vector<Race> g_races;
State g_state = State::Idle;
double g_since = 0;                    // when this state began
int g_shown = -1;                      // the race its page shows
int g_current = -1;                    // the one being run, or run last
int g_sure = 0;                        // which button was pressed once and wants a second press
double g_sureUntil = 0;

logic::Recorder g_recorder;
logic::Run g_run;
Record g_before;                       // the best time before this run (time 0: none)
bool g_newBest = false;
Vehicle g_car;
bool g_moving = false;                 // g_at and the clocks are of the frame before
Vector3 g_at;
double g_atTime = 0, g_atClock = 0;
double g_awaySince = 0, g_go = 0, g_clockMoved = 0;
double g_splitAt = 0, g_gap = 0;       // the last checkpoint, and how far behind the best run you were there
bool g_hasGap = false;
int g_marker = 0;                      // on the map

bool valid(int i) { return i >= 0 && i < int(g_races.size()); }
bool running() { return g_state == State::Placing || g_state == State::Countdown || g_state == State::Racing; }
double gameClock() { return double(MISC::GET_GAME_TIMER()) / 1000.0; }
std::string lengthText(float m) { return m < 1000 ? util::fmt("%.0f m", m) : util::fmt("%.2f km", m / 1000); }
uint32_t tone(uint32_t color, double strength) { return color | uint32_t(std::clamp(strength, 0.0, 1.0) * 255); }

// ---- races.txt -----------------------------------------------------------------------------------------------------------------
std::wstring file() { return util::dataDir() + L"races.txt"; }
void save() { util::writeFileSoon(file(), logic::write(g_races)); }
void load() {
    int dropped = 0;
    g_races = logic::read(util::readLines(file()), &dropped);
    if (!g_races.empty() || dropped) util::log("race: %d loaded, %d damaged entries left out", int(g_races.size()), dropped);
}

// ---- the marker on the map -----------------------------------------------------------------------------------------------------
void dropMarker() {
    if (!g_marker) return;
    alignas(16) uint64_t cell[2] = {uint64_t(uint32_t(g_marker)), 0};  // the native takes its address
    HUD::REMOVE_BLIP(reinterpret_cast<Any>(cell));
    g_marker = 0;
}

void mark(const Vector3& at) {
    if (g_marker && yes(HUD::SET_BLIP_COORDS(g_marker, at))) return;
    dropMarker();
    g_marker = MAP::BLIP_ADD_FOR_COORDS(util::joaat("blip_style_waypoint"), at);
}

// ---- from one state to the next --------------------------------------------------------------------------------------------------
void become(State s) {
    g_state = s;
    g_since = util::now();
    g_awaySince = 0;
    g_moving = false;
    if (s == State::Idle || s == State::Finished) ended();
    ui::refresh();
}

void stop(const char* why) {  // without a time
    if (!running()) return;
    dropMarker();
    g_run = logic::Run();
    become(State::Idle);
    say(std::string("Race stopped") + (why ? std::string(": ") + why : ""));
}

void discard(const char* why) {
    if (g_state != State::Recording) return;
    become(State::Idle);
    say(std::string("Recording discarded") + (why ? std::string(": ") + why : ""));
}

void halt(const char* why) {  // a mission, a loading screen, Turn Everything Off
    if (g_state == State::Recording) discard(why);
    else if (running()) stop(why);
    else ended();
}

std::string freeName() {
    for (size_t n = g_races.size() + 1;; ++n) {
        const std::string name = util::fmt("Race %d", int(n));
        if (std::none_of(g_races.begin(), g_races.end(), [&name](const Race& r) { return r.name == name; })) return name;
    }
}

bool canDrive() {
    if (!driving().valid()) return say("Get in the driver's seat first"), false;
    if (noclip::active()) return say("Turn Noclip off first"), false;
    if (teleport::busy()) return say("Still teleporting"), false;
    return true;
}

void record() {
    if (!canDrive() || !begin("The recording", halt)) return;
    const Vehicle v = driving();
    become(State::Recording);
    g_at = game::coords(v);
    g_atTime = util::now();
    g_moving = true;
    g_recorder.start(g_at, ENTITY::GET_ENTITY_HEADING(v));
    say(ui::usingPad() ? "Recording: drive your route, then hold " + ui::padButtonName(0x0100) + " and press " + ui::padButtonName(0x0004) + " at the finish"
                       : std::string("Recording: drive your route, then press Finish Recording"));
}

void finishRecording() {
    Race r;
    const bool ok = g_recorder.finish(g_at, &r);
    become(State::Idle);
    if (!ok) return say(util::fmt("Too short for a race: drive at least %d m", int(logic::kMinLength)));
    r.name = freeName();
    g_races.push_back(r);
    save();
    note(util::fmt("race: recorded %s, %.0f m, %d checkpoints, %s", r.name.c_str(), r.length(), r.perLap(), r.loop ? "a circuit" : "point to point"));
    say(util::fmt("Saved %s: %s, %s", r.name.c_str(), r.loop ? "a circuit" : "point to point", lengthText(r.length()).c_str()));
}

void race(int index, bool again) {
    if (!valid(index) || !canDrive()) return;
    if (g_state == State::Recording) return say("Finish the recording first");
    const Race& r = g_races[size_t(index)];
    const Vehicle v = driving();
    if (!running() && !begin("The race", halt)) return;
    teleport::Request to;
    to.to = r.gates[0].p;
    to.mode = teleport::Mode::Exact;
    to.label = r.name;
    to.heading = true;
    to.headingRad = r.heading;
    to.remember = !again;
    to.quiet = true;
    if (!teleport::go(to)) {
        if (!running()) ended();
        return;
    }
    dropMarker();
    g_current = index;
    g_car = v;
    g_run = logic::Run();
    g_run.race = &r;  // the list doesn't change while a race runs: see locked()
    g_run.laps = r.lapCount();
    const Record* best = r.best(g_run.laps);
    g_before = best ? *best : Record();
    g_splitAt = 0;
    g_newBest = false;
    become(State::Placing);
    ui::close();
}

void finishRace() {
    Race& r = g_races[size_t(g_current)];
    Record mine;
    mine.laps = g_run.laps;
    mine.car = game::modelOf(g_car);
    mine.carName = carName(mine.car);
    if (mine.carName.empty()) mine.carName = "Another vehicle";
    mine.splits = g_run.splits;
    mine.time = g_run.splits.back();
    g_newBest = g_before.time <= 0 || mine.time < g_before.time;
    if (r.put(mine)) save();
    dropMarker();
    note(util::fmt("race: %s finished in %.3f s, %d laps, %s%s", r.name.c_str(), mine.time, mine.laps, mine.carName.c_str(), g_newBest ? ", the best so far" : ""));
    become(State::Finished);
}

// ---- every frame ---------------------------------------------------------------------------------------------------------------
// Further than a vehicle gets in that time: you were teleported.
bool jumped(const Vector3& at, double now) { return g_moving && logic::dist(at, g_at) > 30.f + 200.f * float(std::max(0.0, now - g_atTime)); }

void tickRecording(double now) {
    const Vehicle v = driving();
    if (!v.valid()) {  // on foot for a moment: it goes on when you drive again, from about there
        g_awaySince = now;
        return;
    }
    const Vector3 at = game::coords(v);
    const bool returned = g_awaySince > 0;
    g_awaySince = 0;
    if (returned ? logic::dist(at, g_at) > 100 : jumped(at, now)) return discard("you were moved somewhere else");
    g_at = at;
    g_atTime = now;
    g_recorder.add(at);
    if (g_recorder.full()) finishRecording();
}

void passed(double now) {
    const size_t i = g_run.splits.size() - 1;
    g_hasGap = g_before.splits.size() == size_t(g_run.race->total(g_run.laps));
    g_gap = g_hasGap ? g_run.splits[i] - g_before.splits[i] : 0;
    g_splitAt = now;
    if (g_run.done()) return finishRace();
    mark(g_run.race->target(g_run.next()).p);
}

void tickRun(double now) {
    if (noclip::active()) return stop("Noclip is on");
    const Vehicle v = driving();
    const bool mine = v.valid() && v == g_car;
    if (g_state == State::Placing) {
        if (teleport::busy()) return;
        if (!mine) return stop("you left the vehicle");
        if (logic::dist2d(game::coords(v), g_run.race->gates[0].p) > 15) return stop("the start didn't load");
        become(State::Countdown);
        g_go = gameClock() + kCountdown;
        g_clockMoved = now;
        mark(g_run.race->target(0).p);
    }
    if (!mine) {
        if (g_awaySince <= 0) g_awaySince = now;
        if (g_state == State::Countdown || now - g_awaySince > kAway) stop("you left the vehicle");
        return;
    }
    g_awaySince = 0;
    const double clock = gameClock();
    const Vector3 at = game::coords(v);
    if (teleport::busy() || jumped(at, now)) return stop("you were moved somewhere else");
    if (g_moving && clock < g_atClock - 1) return stop("the game was loaded again");
    if (g_moving && clock <= g_atClock) return;  // paused
    g_clockMoved = now;
    if (g_state == State::Countdown) {
        if (clock < g_go) {  // in the air speed 0 would stop the fall as well
            if (!yes(ENTITY::IS_ENTITY_IN_AIR(v)) && ENTITY::GET_ENTITY_SPEED(v) > 0.2f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
        } else {
            g_run.go = g_go;
            become(State::Racing);
        }
    } else if (g_moving && g_run.step(g_at, at, g_atClock, clock) > 0) {
        passed(now);
        if (g_state != State::Racing) return;
    }
    g_at = at;
    g_atClock = clock;
    g_atTime = now;
    g_moving = true;
}

// ---- on the screen -------------------------------------------------------------------------------------------------------------
float across(float pixels) { return pixels / 1080.f / ui::winAspect(); }  // pixels of a 1080p window
float down(float pixels) { return pixels / 1080.f; }

void shadowed(const std::string& text, float x, float middle, float size, uint32_t color, double strength) {
    put(text, x + across(2), middle + down(2), size, tone(0, strength * 0.75));
    put(text, x, middle, size, tone(color, strength));
}

void panel(float w, float y, float h) {
    ui::rect(0.5f - w / 2, y, w, h, 0x0B0B10D8);
    ui::rect(0.5f - w / 2, y, w, down(3), ui::accent());
}

bool onScreen(const Vector3& at, float* x, float* y) {
    alignas(16) float sx[4] = {}, sy[4] = {};  // the game may write more than the float
    if (!yes(GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(at, reinterpret_cast<Any>(sx), reinterpret_cast<Any>(sy)))) return false;
    *x = sx[0];
    *y = sy[0];
    return *x >= 0 && *x <= 1 && *y >= 0 && *y <= 1;
}

// A post on each side of the road, and a dotted line between their tops.
void drawGate(const logic::Gate& g, uint32_t color, double strength, const Vector3& from, bool named) {
    const float away = logic::dist(g.p, from), thick = std::clamp(500.f / std::max(20.f, away), 2.f, 9.f);
    float x[2], y[2];
    int seen = 0;
    for (int i = 0; i < 2; ++i) {
        const float side = i ? kPost : -kPost, px = g.p.x + g.dy * side, py = g.p.y - g.dx * side;
        float footX, footY;
        if (!onScreen(game::vec(px, py, g.p.z + 5.2f), &x[i], &y[i])) continue;
        ++seen;
        if (!onScreen(game::vec(px, py, g.p.z - 0.8f), &footX, &footY) || footY <= y[i]) continue;
        ui::rect(x[i] - across(thick / 2 + 1), y[i], across(thick + 2), footY - y[i], tone(0, strength / 2));
        ui::rect(x[i] - across(thick / 2), y[i], across(thick), footY - y[i], tone(color, strength));
    }
    if (seen < 2) return;
    constexpr int kDots = 21;
    for (int i = 0; i < kDots; ++i) {
        const float f = float(i) / float(kDots - 1);
        ui::rect(x[0] + (x[1] - x[0]) * f - across(thick / 2), y[0] + (y[1] - y[0]) * f - down(thick / 2), across(thick), down(thick), tone(color, strength));
    }
    if (named) shadowed(lengthText(away), (x[0] + x[1]) / 2, std::min(y[0], y[1]) - 0.018f, 0.02f, kWhite, strength);
}

// Where the next checkpoint is from where you look: the middle of the strip is straight ahead.
void drawCompass(const Vector3& to, float y, float w) {
    const Vector3 eye = CAM::GET_FINAL_RENDERED_CAM_COORD();
    const float yaw = CAM::GET_FINAL_RENDERED_CAM_ROT(2).z * (game::rotIsDegrees() ? 0.0174532925f : 1.f), dx = to.x - eye.x, dy = to.y - eye.y;
    const float ahead = std::cos(yaw) * dy - std::sin(yaw) * dx, right = std::cos(yaw) * dx + std::sin(yaw) * dy;
    const float at = std::clamp(std::atan2(right, ahead) / 1.5707963f, -1.f, 1.f);
    ui::rect(0.5f - w / 2, y, w, down(4), 0xFFFFFF30);
    ui::rect(0.5f - across(1), y - down(2), across(2), down(8), 0xFFFFFF80);
    ui::rect(0.5f + at * w / 2 - across(8), y - down(3), across(16), down(10), ui::accent());
}

void drawRun(double now, float w, float y) {
    const Race& r = *g_run.race;
    const int next = g_run.next(), total = r.total(g_run.laps);
    const Vector3 me = game::coords(g_car);
    if (next + 1 < total) drawGate(r.target(next + 1), kNext, 0.4, me, false);
    drawGate(r.target(next), next + 1 == total ? kGreen : kCyan, 0.95, me, true);

    panel(w, y, 0.098f);
    put(logic::timeText(g_state == State::Racing ? gameClock() - g_run.go : 0.0), 0.5f, y + 0.032f, 0.046f, tone(kWhite, 1));
    std::string line = util::fmt("CHECKPOINT %d / %d", next % r.perLap() + 1, r.perLap());
    if (g_run.laps > 1) line = util::fmt("LAP %d / %d     ", next / r.perLap() + 1, g_run.laps) + line;
    put(line, 0.5f, y + 0.068f, 0.0165f, tone(kDim, 1));
    drawCompass(r.target(next).p, y + 0.086f, w * 0.86f);

    if (g_splitAt > 0 && now - g_splitAt < kShowSplit)
        shadowed(logic::timeText(g_run.splits.back()) + (g_hasGap ? "   " + logic::gapText(g_gap) : std::string()), 0.5f, y + 0.122f, 0.026f,
                 !g_hasGap ? kWhite : g_gap < 0 ? kGreen : kRed, (kShowSplit - (now - g_splitAt)) * 2);
    if (g_state == State::Countdown) {
        const double left = g_go - gameClock();
        const int n = std::clamp(int(std::ceil(left)), 1, int(kCountdown));
        const double f = std::clamp(left - double(n - 1), 0.0, 1.0);  // from 1 to 0 in each second
        shadowed(util::fmt("%d", n), 0.5f, 0.36f, 0.12f + 0.05f * float(f), n == 1 ? kCyan : kNext, 0.35 + 0.65 * f);
    } else if (now - g_since < 1) {
        shadowed("GO!", 0.5f, 0.36f, 0.17f, kGreen, 1 - (now - g_since));
    }
}

void drawResult(float w, float y) {
    const double time = g_run.splits.back();
    panel(w, y, g_before.time > 0 ? 0.118f : 0.092f);
    put(g_newBest ? "NEW BEST TIME" : "FINISHED", 0.5f, y + 0.022f, 0.02f, tone(g_newBest ? kGreen : kDim, 1));
    put(logic::timeText(time), 0.5f, y + 0.060f, 0.048f, tone(kWhite, 1));
    if (g_before.time > 0)
        put(logic::gapText(time - g_before.time) + "   Best " + logic::timeText(g_before.time), 0.5f, y + 0.100f, 0.018f, tone(time < g_before.time ? kGreen : kRed, 1));
}

void draw(double now) {
    if (ui::hidden()) return;
    const float shape = ui::winAspect(), w = 0.34f / shape, y = 0.035f;
    if (g_state == State::Finished) return drawResult(w, y);
    if (g_state == State::Recording) {
        panel(w, y, 0.050f);
        if (std::fmod(now, 1.0) < 0.6) ui::rect(0.5f - w / 2 + 0.016f / shape, y + 0.020f, 0.012f / shape, 0.012f, tone(kRed, 1));
        return put("RECORDING   " + lengthText(g_recorder.length()), 0.5f, y + 0.026f, 0.022f, tone(kWhite, 1));
    }
    if ((g_state == State::Countdown || g_state == State::Racing) && now - g_clockMoved < 0.3) drawRun(now, w, y);  // not over the pause menu
}

// ---- the pages -----------------------------------------------------------------------------------------------------------------
int g_page = -1, g_racePage = -1;
// The list must not change under a running race.
bool locked() {
    if (g_state == State::Recording) return say("Finish the recording first"), true;
    if (running()) return say("Stop the race first"), true;
    return false;
}

bool sure(int what, const char* ask) {
    const double now = util::now();
    const bool ok = g_sure == what && now < g_sureUntil;
    g_sure = ok ? 0 : what;
    g_sureUntil = now + 3;
    if (!ok) say(ask);
    return ok;
}

void fillRace(ui::Menu& m) {
    m.items.clear();
    if (!valid(g_shown)) { m.info("No race picked", "Go back and pick one."); return; }
    Race& r = g_races[size_t(g_shown)];
    m.info(r.name, util::fmt("%s, %s, %d checkpoints.", r.loop ? "Circuit" : "Point to point", lengthText(r.length()).c_str(), r.perLap()),
           [text = lengthText(r.length())] { return text; });
    m.action("Start Race", "Puts the car you're driving on the start line and counts down from 3. Undo Last Teleport takes you back afterwards.",
             [] { race(g_shown, false); });
    if (r.loop) m.integer("Laps", &r.laps, 1, kMaxLaps, 1, "%d", "How many times around. Each number of laps has its own best times.", [] { if (!running()) save(); ui::refresh(); }).noSave();
    std::vector<Record> best;
    for (const Record& x : r.records) if (x.laps == r.lapCount()) best.push_back(x);
    std::sort(best.begin(), best.end(), [](const Record& a, const Record& b) { return a.time < b.time; });
    if (best.empty()) m.info("Best Times", "Finish it once and your time shows here.", [] { return std::string("none yet"); });
    for (size_t i = 0; i < best.size() && i < 5; ++i)
        m.info(util::fmt("%d. %s", int(i) + 1, best[i].carName.c_str()), "Your best time with this car.", [time = logic::timeText(best[i].time)] { return time; });
    m.action("Rename", "Give it another name.", [] {
        if (locked() || !valid(g_shown)) return;
        ui::textInput("Name of the race", g_races[size_t(g_shown)].name, [](const std::string& t) {
            const std::string name = logic::cleanName(t);
            if (name.empty() || !valid(g_shown)) return;
            g_races[size_t(g_shown)].name = name;
            save();
            ui::refresh();
        });
    });
    m.action("Clear Best Times", "Press twice. Forgets the best times of this race, for every number of laps.", [] {
        if (locked() || !valid(g_shown) || !sure(1, "Press again to clear its best times")) return;
        g_races[size_t(g_shown)].records.clear();
        save();
        ui::refresh();
    });
    m.action("Delete Race", "Press twice. The race and its best times are gone.", [] {
        if (locked() || !valid(g_shown) || !sure(2, "Press again to delete this race")) return;
        if (g_state != State::Idle) become(State::Idle);  // a result still on the screen belongs to the list
        g_run = logic::Run();
        say("Deleted " + g_races[size_t(g_shown)].name);
        g_races.erase(g_races.begin() + g_shown);
        g_shown = g_current = -1;
        save();
        ui::pop();
    });
}

void fill(ui::Menu& m) {
    m.items.clear();
    const std::string pad = "LB + {Left}";
    if (g_state == State::Recording) {
        m.action("Finish Recording", "Where you are now becomes the finish. Close to the start, going the same way, it becomes a circuit. On a pad with the menu closed: " + pad + ".",
                 finishRecording).val([] { return lengthText(g_recorder.length()); });
        m.action("Discard Recording", "Stops without saving the route.", [] { discard(nullptr); });
    } else if (running()) {
        m.action("Restart Race", "Back to the start line. On a pad with the menu closed: " + pad + ".", [] { race(g_current, true); });
        m.action("Stop Race", "Ends it without a time. Leaving the car, teleporting and Noclip end it too.", [] { stop(nullptr); });
    } else {
        m.action("Record a Route", "Press this at the start, in the driver's seat, then drive the route. Checkpoints go in by themselves.", record);
        if (valid(g_current)) m.action("Race Again", "The last race, from its start line. On a pad with the menu closed: " + pad + ".", [] { race(g_current, true); })
            .val([] { return valid(g_current) ? g_races[size_t(g_current)].name : std::string(); });
    }
    if (g_races.empty()) m.info("Your Races", "Record a route and it shows here.", [] { return std::string("none yet"); });
    for (size_t i = 0; i < g_races.size(); ++i) {
        const Race& r = g_races[i];
        const Record* best = r.best(r.lapCount());
        m.link(r.name, g_racePage, util::fmt("%s, %s, %d checkpoints.", r.loop ? "Circuit" : "Point to point", lengthText(r.length()).c_str(), r.perLap()), [i] { g_shown = int(i); })
            .val([text = best ? logic::timeText(best->time) : std::string("-")] { return text; });
    }
}

double g_resultFor = 0;  // Race Again by the pad: a while after the result too
}  // namespace

int build() {
    load();
    g_page = ui::create("Street Races");
    g_racePage = ui::create("Race");
    for (int p : {g_page, g_racePage}) ui::get(p).remember = false;
    ui::get(g_page).rebuild = fill;
    ui::get(g_racePage).rebuild = fillRace;
    return g_page;
}

void tick(double now) {
    if (g_state == State::Idle && now > g_resultFor) return;
    useChords(0x0004);
    if (padChord(0x0004)) {  // LB + d-pad left
        if (g_state == State::Recording) finishRecording();
        else if (valid(g_current)) race(g_current, true);
    }
    if (g_state == State::Recording) tickRecording(now);
    else if (running()) tickRun(now);
    else if (g_state == State::Finished && now - g_since > kShowResult) g_state = State::Idle;
    if (g_state != State::Idle) { g_resultFor = now + 60; draw(now); }
}

void off() {
    if (g_state == State::Recording || running()) halt(nullptr);
    g_state = State::Idle;
    g_resultFor = 0;
    dropMarker();
}
}  // namespace race

// ==== Demolition Derby (KastCity): gang drivers in a ring around you, who ram you and each other until one car is left ====
namespace derby {
namespace {
struct Entry { Vehicle veh; Ped driver, target; double retaskAt = 0, stuckSince = 0, emptySince = 0; };
std::vector<Entry> g_cars;
std::vector<Entity> g_wrecks;  // out of it, still on the ground until the end
bool g_want = false, g_on = false;
int g_count = 6, g_wrecked = 0;
uint32_t g_epoch = 0;
double g_next = 0;
// Off-road, oncoming and shortest-path flags without the ones that avoid cars and people.
constexpr int kDriveFlags = 256 | 512 | 262144 | 2097152 | 4194304;
constexpr uint64_t kAbility = 0xFBD03A3C4E6A0057ull, kAggression = 0x35EFB1C358CE09F7ull, kRacing = 0xF15B4D68212A50A5ull;

void clear() {
    ++g_epoch;
    for (Entry& e : g_cars) { gone(e.driver); gone(e.veh); }
    for (Entity& e : g_wrecks) gone(e);
    g_cars.clear();
    g_wrecks.clear();
    calm();
}
void stop(const char* why) {
    if (!g_on) return;
    g_on = g_want = false;
    clear();
    ended();
    if (why) util::notify("The derby is over: %s", why);
}
void ram(const Entry& e) {
    VEHICLE::SET_VEHICLE_ENGINE_ON(e.veh, TRUE, TRUE, FALSE);
    if (game::nativeOk(kAbility)) PED::SET_DRIVER_ABILITY(e.driver, 1.0f);
    if (game::nativeOk(kAggression)) PED::SET_DRIVER_AGGRESSIVENESS(e.driver, 1.0f);
    if (game::nativeOk(kRacing)) PED::SET_DRIVER_RACING_MODIFIER(e.driver, 1.0f);
    TASK::CLEAR_PED_TASKS(e.driver, FALSE, FALSE);
    TASK::TASK_VEHICLE_MISSION_PED_TARGET(e.driver, e.veh, e.target, 2 /* ram */, 55.f, Hash(kDriveFlags), 0.0f, 150.f, TRUE);
    TASK::SET_DRIVE_TASK_DRIVING_STYLE(e.driver, Hash(kDriveFlags));
    TASK::SET_DRIVE_TASK_CRUISE_SPEED(e.driver, 55.f);
    TASK::SET_DRIVE_TASK_MAX_CRUISE_SPEED(e.driver, 65.f);
}
void start() {
    if (!game::driverSeat()) { g_want = false; return util::notify("Get in a car first, somewhere with room around you"); }
    if (!begin("The derby", stop)) { g_want = false; return; }
    clear();
    g_on = true;
    g_wrecked = 0;
    g_next = 0;
    const uint32_t epoch = g_epoch;
    const int count = g_count;
    if (jobs::post("Demolition derby", [epoch, count] {
            const Ped me = game::me();
            const Vector3 c = game::coords(me);
            const std::vector<uint64_t> cars = loadSome(models_(models::VEHICLES, {"Super", "Sports", "Sports Classics", "Muscle", "Coupes & Sedans", "SUVs & Pickups", "Off-Road"}), 3, 2500);
            const std::vector<uint64_t> peds = loadSome(models_(models::PEDS, {"Gangs"}), 2, 2500);
            std::vector<Entry> made;
            for (int i = 0; i < count && !cars.empty() && !peds.empty() && epoch == g_epoch; ++i) {
                Vector3 at;
                if (!spot(c, 6.283185f * float(i) / float(count), 28.f, 6.f, &at)) continue;
                at.z += 0.5f;
                Entry e;
                if (!game::createVehicle(cars[size_t(i) % cars.size()], at, faceTo(at, c), &e.veh) || !game::exists(e.veh)) continue;
                VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(e.veh, TRUE, 0, FALSE);
                ENTITY::FREEZE_ENTITY_POSITION(e.veh, FALSE);
                ENTITY::SET_ENTITY_DYNAMIC(e.veh, TRUE);
                if (!game::createPed(peds[size_t(i) % peds.size()], at, faceTo(at, c), &e.driver) || !game::exists(e.driver)) { gone(e.veh); continue; }
                PED::SET_PED_INTO_VEHICLE(e.driver, e.veh, -1);
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e.driver, TRUE);
                PED::SET_PED_KEEP_TASK(e.driver, TRUE);
                PED::SET_PED_FLEE_ATTRIBUTES(e.driver, 0x7FF, FALSE);
                made.push_back(e);
            }
            for (uint64_t k : cars) game::releaseModel(k);
            for (uint64_t k : peds) game::releaseModel(k);
            if (epoch != g_epoch) {  // stopped while they were being made
                for (Entry& e : made) { gone(e.driver); gone(e.veh); }
                return;
            }
            if (made.empty()) return stop("there's no room for the cars here. Try a big open place");
            for (size_t i = 0; i < made.size(); ++i) join(made[i].driver, int(i % 2));
            if (made.size() > 1) hate(made[0].driver, made[1].driver), hate(made[1].driver, me);
            hate(made[0].driver, me);
            // Half of them come for you, half for each other.
            for (size_t i = 0; i < made.size(); ++i) {
                made[i].target = i % 2 == 1 && made.size() > 1 ? made[(i + 1) % made.size()].driver : me;
                made[i].retaskAt = util::now() + 8.0;
                ram(made[i]);
            }
            g_cars = made;
            util::notify("Demolition Derby: %d cars. Be the last one that drives", int(made.size()));
        })) return;
    stop("the menu is busy, try again");
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }
void tick(double now) {
    if (!g_on) return;
    const Ped me = game::me();
    if (!alive(me)) return stop("they got you");
    if (g_cars.empty()) return;  // still coming
    if (!ui::hidden()) bar(util::fmt("%d cars left     %d wrecked", int(g_cars.size()), g_wrecked), ui::accent());
    if (now < g_next) return;
    g_next = now + 0.15;
    for (size_t i = 0; i < g_cars.size();) {
        Entry& e = g_cars[i];
        const bool there = game::exists(e.veh) && game::exists(e.driver);
        const bool seated = there && VEHICLE::GET_PED_IN_VEHICLE_SEAT(e.veh, -1) == e.driver;
        if (seated) e.emptySince = 0;
        else if (e.emptySince <= 0) e.emptySince = now;
        if (there && !yes(ENTITY::IS_ENTITY_DEAD(e.driver)) && !yes(ENTITY::IS_ENTITY_DEAD(e.veh)) && (seated || now - e.emptySince < 5.0)) { ++i; continue; }
        g_wrecks.push_back(e.driver);
        g_wrecks.push_back(e.veh);
        ++g_wrecked;
        g_cars.erase(g_cars.begin() + long(i));
    }
    if (g_cars.empty()) return stop("you're the last one standing");
    for (Entry& e : g_cars) {
        if (e.emptySince > 0) continue;
        if (!game::exists(e.target) || yes(ENTITY::IS_ENTITY_DEAD(e.target))) {
            e.target = me;
            ram(e);
            e.retaskAt = now + 8.0;
            continue;
        }
        const Vector3 v = game::coords(e.veh), t = game::coords(e.target);
        const float dx = t.x - v.x, dy = t.y - v.y, d = std::sqrt(dx * dx + dy * dy), speed = ENTITY::GET_ENTITY_SPEED(e.veh);
        if (speed < 2.0f) {  // hardly moving for 2.5 s: told again
            if (e.stuckSince <= 0.0) e.stuckSince = now;
            else if (now - e.stuckSince > 2.5) { e.stuckSince = 0.0; ram(e); e.retaskAt = now + 6.0; }
        } else e.stuckSince = 0.0;
        if (d > 2.5f && d < 45.f) {  // nearly on its target: it doesn't brake before the hit
            const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(e.veh);
            if ((f.x * dx + f.y * dy) / d > 0.85f && speed < 30.f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(e.veh, std::min(30.f, speed + 6.f), FALSE);
        }
        if (now >= e.retaskAt) { e.retaskAt = now + 10.0; ram(e); }
    }
}
}  // namespace
}  // namespace derby

// ==== Gang Against Police (KastCity): two sides shoot it out in front of you ====
namespace battle {
namespace {
std::vector<Ped> g_side[2], g_all;  // 0 the gang, 1 the police
bool g_want = false, g_on = false;
int g_count = 6;
uint32_t g_epoch = 0;
double g_next = 0;
constexpr Hash kGuns[2][2] = {{0x5875B5DCu, 0x9B877501u}, {0x298D4E30u, 0x5875B5DCu}};  // Klose K17, VF5 and Duke 556, Klose K17
struct Order { Ped p, foe; double at = 0; };
std::vector<Order> g_orders;
// How they fight. The police models' own way has arrests in it and waits; the bodyguards' settings (bodyguards.cpp, SWAT fought gangs with them) don't.
// Unlike those, these look for cover and move up when they can't see anyone.
const engine::combat::Style& style() {
    using F = engine::combat::Flag;
    using V = engine::combat::Float;
    static const engine::combat::Style s = [] {
        engine::combat::Style st;
        st.movement = engine::combat::Movement::WillAdvance;
        st.on = {F::AlwaysFight, F::DisableFleeFromCombat, F::CanFightArmedPedsWhenNotArmed, F::DisableEntryReactions, F::DisablePinnedDown,
                 F::CanChaseTargetOnFoot, F::CanCharge, F::UseCover, F::SwitchToAdvanceIfCantFindCover};
        st.off = {F::AlwaysFlee, F::CanArrest, F::CanExecuteTarget, F::CanBeOverwhelmed, F::CanInvestigate, F::DisableSeekDueToLineOfSight, F::MaintainMinDistanceToTarget,
                  F::OpenCombatWhenDefensiveAreaIsReached, F::QuitWhenTargetFleesInteractionFight, F::CanCommandeerVehicles, F::IntimidatedWhenDisarmed};
        st.floats = {{V::ChanceOfLastManFleeFromCombat, 0.f}, {V::DisarmWhenShotChance, 0.f}, {V::MinimumDistanceToTarget, 3.f}, {V::StartStandAndFireDistance, 40.f},
                     {V::MaxShootingDistance, 100.f}, {V::PinnedDownHeavilySuppressedAmount, -1.f}, {V::PinnedDownModeratelySuppressedAmount, -1.f}};
        return st;
    }();
    return s;
}

void clear() {
    ++g_epoch;
    for (Ped& p : g_all) gone(p);
    g_all.clear();
    g_orders.clear();
    for (auto& s : g_side) s.clear();
    calm();
}
void stop(const char* why) {
    if (!g_on) return;
    g_on = g_want = false;
    clear();
    ended();
    if (why) util::notify("The battle is over: %s", why);
}
void enlist(const Ped& p, int s, int n) {
    engine::ped::stripLaw(toHandle(p));  // else the police answer to your crimes instead of the fight
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0x7FF, FALSE);
    PED::REMOVE_PED_DEFENSIVE_AREA(p, FALSE);
    join(p, s);
    engine::combat::apply(toHandle(p), style());
    engine::ped::setAim(toHandle(p), 55, 250);  // their own aim: nobody down after 16 s
    weapons::giveTo(p, kGuns[s][n % 2]);
    WEAPON::SET_CURRENT_PED_WEAPON(p, kGuns[s][n % 2], TRUE, 0, FALSE, FALSE, 0);
}
// One order, kept until that enemy is down: a new one makes them start aiming all over again. After 12 s without a shot they get another.
void orders(double now) {
    g_orders.erase(std::remove_if(g_orders.begin(), g_orders.end(), [](const Order& o) { return !alive(o.p); }), g_orders.end());
    for (int s = 0; s < 2; ++s)
        for (const Ped& p : g_side[s]) {
            auto o = std::find_if(g_orders.begin(), g_orders.end(), [&](const Order& x) { return x.p == p; });
            if (o == g_orders.end()) o = g_orders.insert(o, Order{p, Ped{}, 0});
            if (alive(o->foe) && !engine::ped::isKilled(toHandle(o->foe))) {
                if (yes(PED::IS_PED_SHOOTING(p))) o->at = now;
                if (now - o->at < 12.0 && now >= o->at) continue;
            }
            Ped t;  // the nearest one still standing
            float best = 1e9f;
            for (const Ped& x : g_side[1 - s])
                if (const float d = alive(x) && !engine::ped::isKilled(toHandle(x)) ? game::dist(game::coords(x), game::coords(p)) : 1e9f; d < best) best = d, t = x;
            if (!t.valid()) continue;
            o->foe = t;
            o->at = now;
            PED::REGISTER_TARGET(p, t, FALSE);
            TASK::TASK_COMBAT_PED(p, t, 0, 0, 0, 0);
        }
}
void start() {
    if (!begin("The battle", stop)) { g_want = false; return; }
    clear();
    g_on = true;
    const uint32_t epoch = g_epoch;
    const int count = g_count;
    if (jobs::post("Gang against police", [epoch, count] {
            // In front of you, one side to your left and one to your right.
            const Ped me = game::me();
            const Vector3 c = game::offset(me, 0.f, 22.f, 0.f), left = game::offset(me, -14.f, 22.f, 0.f), right = game::offset(me, 14.f, 22.f, 0.f), ahead = game::offset(me, 0.f, 25.f, 0.f);
            const Vector3 rows = game::vec(ahead.x - c.x, ahead.y - c.y, 0);
            std::vector<uint64_t> kinds[2] = {loadSome(models_(models::PEDS, {"Gangs"}), 2, 2500), loadSome(models_(models::PEDS, {"Police & Law"}), 2, 2500)};
            std::vector<Ped> made[2];
            for (int i = 0; i < count * 2 && !kinds[0].empty() && !kinds[1].empty() && epoch == g_epoch; ++i) {
                const int s = i % 2, n = i / 2;
                const Vector3& home = s ? right : left;
                Vector3 at = game::vec(home.x + rows.x * (float(n % 4) - 1.5f), home.y + rows.y * (float(n % 4) - 1.5f), home.z + 1.f);
                at.x += (home.x - c.x) * 0.2f * float(n / 4);
                at.y += (home.y - c.y) * 0.2f * float(n / 4);
                float z = 0;
                Ped p;
                const Vector3 mine_ = game::coords(me);
                for (int t = 0; t < 6 && !game::exists(p); ++t) {  // no room there: nearer the middle, then nearer you
                    const float in = t < 3 ? 0.25f * float(t) : 0.25f * float(t - 3), back = t < 3 ? 0.f : 0.45f;
                    Vector3 a = game::vec(at.x + (c.x - at.x) * in + (mine_.x - c.x) * back, at.y + (c.y - at.y) * in + (mine_.y - c.y) * back, at.z);
                    if (!game::groundZ(a, &z) || std::fabs(z - c.z) > 8.f || !dry(a, z)) continue;
                    a.z = z + 0.3f;
                    game::createPed(kinds[s][size_t(n) % kinds[s].size()], a, faceTo(a, c), &p);
                    if (!game::exists(p)) p = Ped{}; else at = a;
                }
                if (!game::exists(p)) { util::log("the battle: no place for one of the %s (last ground %.1f, wanted about %.1f)", s ? "police" : "gang", double(z), double(c.z)); continue; }
                enlist(p, s, n);
                made[s].push_back(p);
            }
            for (auto& k : kinds) for (uint64_t m : k) game::releaseModel(m);
            for (auto& m : made) g_all.insert(g_all.end(), m.begin(), m.end());
            if (epoch != g_epoch) {
                for (auto& m : made) for (Ped& p : m) { gone(p); g_all.erase(std::remove(g_all.begin(), g_all.end(), p), g_all.end()); }
                return;
            }
            if (made[0].empty() || made[1].empty()) return stop("there's no room for them here. Face an open place");
            hate(made[0][0], made[1][0]);
            for (int s = 0; s < 2; ++s) g_side[s] = made[s];
            orders(util::now());
            g_next = util::now() + 0.5;
            util::notify("Gang against police: %d against %d", int(made[0].size()), int(made[1].size()));
        })) return;
    stop("the menu is busy, try again");
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }
void tick(double now) {
    if (!g_on || g_all.empty()) return;
    if (!alive(game::me())) return stop("you died");
    if (!ui::hidden()) bar(util::fmt("Gang %d     Police %d", int(g_side[0].size()), int(g_side[1].size())), ui::accent());
    static double s_look = 0;
    if (now < s_look && now + 1 > s_look) return;
    s_look = now + 0.2;
    for (auto& s : g_side) s.erase(std::remove_if(s.begin(), s.end(), [](const Ped& p) { return !alive(p) || engine::ped::isKilled(toHandle(p)); }), s.end());
    if (g_side[0].empty() || g_side[1].empty()) return stop(g_side[0].empty() && g_side[1].empty() ? "nobody is left" : g_side[0].empty() ? "the police won" : "the gang won");
    if (now < g_next) return;
    g_next = now + 0.25;  // often, to notice who is shooting
    orders(now);
}
}  // namespace
}  // namespace battle

// ==== Survival (KastCity): arenas, bosses, special waves, a best score ====
namespace waves {
namespace {

struct ArenaDef {
    const char* name;
    const char* locId;  // locations.txt id, or nullptr for current position
};

const ArenaDef kArenas[] = {
    {"Allied Crystal Stadium", "L932"},
    {"Kelly County Airfield", "L1542"},
    {"Mariana County Airfield", "L1568"},
    {"Beach Party Site", "L5223"},
    {"Current Location", nullptr},
};

// Verified GTA VI 1.0.2.1 weapon hashes (data/weapons.txt)
constexpr uint32_t kWeapKnife = 0x4969611Cu;    // Combat Knife
constexpr uint32_t kWeapPistol = 0x5875B5DCu;   // Klose K17 (verified GTA VI 1.0.2.1)
constexpr uint32_t kWeapSmg = 0x9B877501u;      // Vom Feuer VF5 SMG (verified GTA VI 1.0.2.1)
constexpr uint32_t kWeapRifle = 0x298D4E30u;    // Duke 556 Rifle (verified GTA VI 1.0.2.1)
constexpr uint32_t kWeapRpg = 0x1FEF3CBDu;      // Hauners H-AT RPG
constexpr uint32_t kWeapSticky = 0x25EAE03Cu;   // Sticky Bomb (verified GTA VI 1.0.2.1)

std::vector<uint64_t> collectPedKeys(int kind, bool /*forceTactical*/) {
    std::vector<uint64_t> keys;
    const auto& list = models::list(models::PEDS);
    for (int pass = 0; pass < 2 && keys.empty(); ++pass) {
        for (const models::Model& m : list) {
            if (pass == 0 && m.state != 1) continue;
            if (pass == 1 && m.state == -1) continue;
            if (m.category != "Gangs") continue;
            if (kind == 1 && m.name.rfind("g_m_", 0) != 0) continue;  // Male gangs
            if (kind == 2 && m.name.rfind("g_f_", 0) != 0) continue;  // Female gangs
            keys.push_back(m.key);
        }
    }
    return keys;
}

struct WaveEnemy {
    Ped ped;
    int blip = 0;
    bool pinned = true;
    bool boss = false;
    double taskedAt = 0.0;
};

bool g_active = false;
bool g_spawning = false;
int g_arena = 0;
int g_enemyKind = 0;   // 0 all gangs, 1 men, 2 women
int g_weaponMode = 0;  // 0 Progressive, 1 Melee Rush, 2 Armed
int g_difficulty = 1;  // 0 Easy, 1 Normal, 2 Hard
int g_startCount = 6;
int g_perWave = 3;
bool g_radarBlips = true;
bool g_want = false;
bool g_heal = true;
bool g_ammo = true;
bool g_waveRewards = false;  // the guns stay yours, so only if you ask for them
bool g_bossWaves = true;
bool g_specialWaves = true;
bool g_killstreak = true;
bool g_arenaBoundary = true;

int g_wave = 0;
int g_kills = 0;
int g_streak = 0;
int g_lastHp = -1;
int g_bestWave = 0;
int g_bestKills = 0;
bool g_recordsLoaded = false;

double g_nextWaveAt = 0.0;
double g_nextTaskAt = 0.0;
double g_nextAmmoAt = 0.0;
double g_adrenalineUntil = 0.0;
uint32_t g_epoch = 0;  // counts the ends: what was still being made then is deleted
Vector3 g_arenaCenter{};
bool g_hasArenaCenter = false;
std::vector<WaveEnemy> g_enemies;
std::vector<Ped> g_deadBodies;
std::vector<Vehicle> g_vehicles;

// Cached preloaded ped models so wave 2+ spawns near-instantly
int g_cachedKind = -1;
std::vector<uint64_t> g_cachedModels;

std::wstring recordFile() { return util::dataDir() + L"survival.ini"; }

void loadRecords() {
    if (g_recordsLoaded) return;
    g_recordsLoaded = true;
    util::Ini ini;
    if (!ini.load(recordFile())) return;
    g_bestWave = std::max(0, ini.geti("best_wave", 0));
    g_bestKills = std::max(0, ini.geti("best_kills", 0));
}

void saveRecordsIfBetter() {
    loadRecords();
    if (g_wave <= g_bestWave && g_kills <= g_bestKills) return;
    g_bestWave = std::max(g_bestWave, g_wave);
    g_bestKills = std::max(g_bestKills, g_kills);
    util::Ini ini;
    ini.seti("best_wave", g_bestWave);
    ini.seti("best_kills", g_bestKills);
    ini.saveSoon(recordFile(), "# Survival: your best");
}

void refillReserveAmmo(const Ped& me) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, me, out, 0, FALSE);  // GET_CURRENT_PED_WEAPON
    const uint32_t w = uint32_t(out[0]);
    if (!w || w == 0xA2719263u) return;
    const Hash grp = WEAPON::GET_WEAPONTYPE_GROUP(w);
    if (grp == util::joaat("GROUP_HEAVY") || grp == util::joaat("GROUP_THROWN") ||
        w == kWeapRpg || w == 0xFFE8A461u) {
        return;  // never grant infinite ammo to RPGs/launchers/throwables
    }
    const uint32_t ammo = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, w);
    if (!ammo) return;
    int mx = 0;
    vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, me, &mx, w);  // GET_MAX_AMMO
    if (mx <= 0) mx = 9999;
    WEAPON::SET_PED_AMMO_BY_TYPE(me, ammo, mx, 0);  // reserve ammo only; reload stays enabled
}

uint64_t pickRandomVehicleKey() {
    std::vector<uint64_t> pool;
    for (const models::Model& m : models::list(models::VEHICLES)) {
        if (m.state == 1 && m.category != "Boats" && m.category != "Helicopters" &&
            m.category != "Planes" && m.category != "Trains" && m.category != "Trailers") {
            pool.push_back(m.key);
        }
    }
    if (!pool.empty()) return pool[size_t(rand()) % pool.size()];
    return 0;
}

void applyDifficulty() {
    if (g_difficulty == 0) {       // Easy
        g_startCount = 4;
        g_perWave = 2;
    } else if (g_difficulty == 1) { // Normal
        g_startCount = 6;
        g_perWave = 3;
    } else {                        // Hard
        g_startCount = 8;
        g_perWave = 4;
    }
}

int maxEnemiesForDifficulty() {
    return g_difficulty == 0 ? 16 : (g_difficulty == 1 ? 24 : 30);
}

void clearDeadBodies() {
    for (Ped& dp : g_deadBodies) {
        if (game::exists(dp)) {
            Entity ent = dp;
            game::deleteEntity(ent);
        }
    }
    g_deadBodies.clear();
}

uint32_t weaponForWave(int wave) {
    if (g_weaponMode == 1) return (wave % 2 == 0) ? kWeapKnife : 0u;  // Melee Rush (knife / fists)
    if (g_weaponMode == 2) {
        static const uint32_t kArmed[] = {kWeapPistol, kWeapSmg, kWeapRifle};
        return kArmed[rand() % 3];
    }
    if (g_difficulty == 0) {  // Easy: slower weapon escalation
        if (wave <= 2) return kWeapPistol;
        if (wave <= 4) return kWeapSmg;
        return kWeapRifle;
    }
    if (g_difficulty == 2) {  // Hard: SMG Wave 1, Rifle Wave 2+
        if (wave <= 1) return kWeapSmg;
        return kWeapRifle;
    }
    if (wave <= 1) return kWeapPistol;
    if (wave == 2) return kWeapSmg;
    return kWeapRifle;
}

void removeEnemyBlip(WaveEnemy& e) {
    if (e.blip) {
        engine::blips::remove(e.blip);
        e.blip = 0;
    }
}

void updateEnemyBlip(WaveEnemy& e) {
    if (!g_radarBlips) {
        removeEnemyBlip(e);
        return;
    }
    if (!engine::blips::available() || !game::exists(e.ped)) return;
    const Vector3 c = game::coords(e.ped);
    if (e.blip == 0) {
        const uint32_t style = util::joaat(e.boss ? "blip_style_objective" : "blip_style_heat_vehicle");
        const uint32_t icon = util::joaat(e.boss ? "blip_emoji_skull" : "blip_npc");
        int b = engine::blips::addAt({c.x, c.y, c.z}, style);
        if (!b) return;
        engine::blips::setIcon(b, icon);
        if (e.boss) engine::blips::setScale(b, 1.35f);
        e.pinned = true;
        if (!engine::blips::attach(b, toHandle(e.ped))) {
            if (!engine::blips::exists(b)) {
                b = engine::blips::addAt({c.x, c.y, c.z}, style);
                if (b) {
                    engine::blips::setIcon(b, icon);
                    if (e.boss) engine::blips::setScale(b, 1.35f);
                }
            }
            e.pinned = false;
        }
        e.blip = b;
    } else if (!e.pinned && engine::blips::exists(e.blip)) {
        engine::blips::moveTo(e.blip, {c.x, c.y, c.z});
    }
}

void clearEnemies() {
    for (WaveEnemy& e : g_enemies) {
        removeEnemyBlip(e);
        if (game::exists(e.ped)) {
            Entity ent = e.ped;
            gone(ent);
        }
    }
    g_enemies.clear();
    for (Vehicle& v : g_vehicles) {
        if (game::exists(v) && v != game::vehicle()) {
            Entity ent = v;
            game::deleteEntity(ent);
        }
    }
    g_vehicles.clear();
    clearDeadBodies();
}

void setupCombat(const Ped& p, const Ped& target) {
    if (!game::exists(p) || yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE))) return;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0x7FF, FALSE);
    if (game::exists(target)) {
        PED::REMOVE_PED_DEFENSIVE_AREA(p, FALSE);
        PED::REGISTER_TARGET(p, target, FALSE);
        TASK::TASK_COMBAT_PED(p, target, 0, 0, 0, 0);
    }
}

void equipEnemyWeapon(const Ped& p, uint32_t weap) {
    if (weap == 0) {
        const uint32_t fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p);
        if (fists) WEAPON::SET_CURRENT_PED_WEAPON(p, fists, TRUE, 0, FALSE, FALSE, 0);
        return;
    }
    if (weapons::giveTo(p, weap)) {
        WEAPON::SET_CURRENT_PED_WEAPON(p, weap, TRUE, 0, FALSE, FALSE, 0);
    }
}

void grantWaveReward(int waveNum) {
    const Ped me = game::me();
    if (g_heal && game::exists(me)) {
        const int maxHp = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
        if (maxHp > 0) ENTITY::SET_ENTITY_HEALTH(me, maxHp, Entity{}, FALSE, FALSE);
    }
    if (!g_waveRewards) return;
    if (waveNum == 1) weapons::giveMe(kWeapPistol);
    else if (waveNum == 2) weapons::giveMe(kWeapSmg);
    else if (waveNum == 3) weapons::giveMe(kWeapRifle);
}

void dropBossRpg() {
    if (!g_waveRewards) return util::toast("Boss down!");
    jobs::post("Boss RPG Drop", [] {
        const Ped me = game::me();
        if (!game::exists(me)) return;
        const uint32_t preAmmo = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kWeapRpg);
        const int prev = preAmmo ? std::max(0, WEAPON::GET_PED_AMMO_BY_TYPE(me, preAmmo)) : 0;
        if (weapons::giveTo(me, kWeapRpg)) {
            const uint32_t at = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kWeapRpg);
            if (at) WEAPON::SET_PED_AMMO_BY_TYPE(me, at, std::min(6, prev + 3), 0);
            util::toast("Boss defeated! 3 rockets for you");
        }
    });
}

void giveVehicleWaveSticky() {
    if (!g_waveRewards) return;
    jobs::post("Vehicle Wave Sticky Bombs", [] {
        const Ped me = game::me();
        if (!game::exists(me)) return;
        const uint32_t preAmmo = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kWeapSticky);
        const int prev = preAmmo ? std::max(0, WEAPON::GET_PED_AMMO_BY_TYPE(me, preAmmo)) : 0;
        if (weapons::giveTo(me, kWeapSticky)) {
            const uint32_t at = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, kWeapSticky);
            if (at) WEAPON::SET_PED_AMMO_BY_TYPE(me, at, std::min(6, prev + 3), 0);
            util::toast("A car is coming: 3 sticky bombs for you");
        }
    });
}

void stop(const char* why);
void spawnWave(int waveNum) {
    if (g_spawning || !g_active) return;
    g_spawning = true;
    const bool hasBoss = g_bossWaves && (waveNum % 5 == 0);
    const bool isFrenzy = g_specialWaves && !hasBoss && (waveNum % 3 == 0);
    const bool isVehWave = g_specialWaves && !hasBoss && !isFrenzy && (waveNum % 4 == 0);
    const int count = std::min(maxEnemiesForDifficulty(), g_startCount + (waveNum - 1) * g_perWave + (isFrenzy ? 2 : 0));

    const Vector3 anchor = game::coords(game::me());
    if (!g_hasArenaCenter) {
        g_arenaCenter = anchor;
        g_hasArenaCenter = true;
    }
    const uint32_t weap = isFrenzy ? kWeapKnife : weaponForWave(waveNum);

    grantWaveReward(waveNum);
    if (isVehWave) giveVehicleWaveSticky();

    const uint32_t epoch = g_epoch;
    const bool posted = jobs::post("Spawning wave", [waveNum, count, hasBoss, isFrenzy, isVehWave, anchor, weap, epoch] {
        struct Done { ~Done() { g_spawning = false; } } done;
        if (epoch != g_epoch) return;
        const Ped me = game::me();
        const Vector3 liveAnchor = game::exists(me) ? game::coords(me) : anchor;

        // Preload at most 2 models (cached across waves) for fast simultaneous spawning
        if (g_cachedKind != g_enemyKind || g_cachedModels.empty()) {
            g_cachedModels.clear();
            std::vector<uint64_t> pool = collectPedKeys(g_enemyKind, false);
            for (size_t i = pool.size(); i > 1; --i) std::swap(pool[i - 1], pool[size_t(rand()) % i]);
            for (uint64_t k : pool) {
                if (g_cachedModels.size() >= 2) break;
                if (game::loadModel(k, 1500)) g_cachedModels.push_back(k);
            }
            if (g_cachedModels.empty()) {
                const uint64_t fallback = game::originalCharacter();
                if (fallback && game::loadModel(fallback, 1500)) g_cachedModels.push_back(fallback);
            }
            g_cachedKind = g_enemyKind;
        }
        util::log("waves: spawning wave %d (target=%d, cachedModels=%zu)", waveNum, count, g_cachedModels.size());

        std::vector<WaveEnemy> spawned;
        Vehicle madeCar;
        for (int i = 0; i < count && epoch == g_epoch && !g_cachedModels.empty(); ++i) {
            const float ang = (6.283185f * float(i)) / float(std::max(1, count)) + float(rand() % 30 - 15) * 0.01f;
            const float dist = 16.f + float(rand() % 8);
            Vector3 pos;
            if (!spot(liveAnchor, ang, dist, 10.f, &pos)) continue;
            pos.z += 0.3f;

            Ped p;
            const uint64_t key = g_cachedModels[size_t(i) % g_cachedModels.size()];
            if (!game::createPed(key, pos, faceTo(pos, liveAnchor), &p)) continue;
            equipEnemyWeapon(p, weap);
            if (isFrenzy) PED::SET_PED_MOVE_RATE_OVERRIDE(p, 1.35f);
            setupCombat(p, me);
            WaveEnemy we;
            we.ped = p;
            spawned.push_back(we);
        }

        if (isVehWave && epoch == g_epoch && !g_cachedModels.empty()) {
            const uint64_t vkey = pickRandomVehicleKey();
            if (vkey) {
                const float ang = float(rand() % 360) * 0.0174533f;
                Vector3 vpos;
                Vehicle v;
                if (spot(liveAnchor, ang, 28.f, 10.f, &vpos) && game::createVehicle(vkey, vpos, faceTo(vpos, liveAnchor), &v)) {
                    madeCar = v;
                    for (int seat = -1; seat <= 0 && epoch == g_epoch; ++seat) {
                        Ped vp;
                        const uint64_t pk = g_cachedModels[0];
                        if (game::createPed(pk, vpos, 0.f, &vp)) {
                            PED::SET_PED_INTO_VEHICLE(vp, v, seat);
                            equipEnemyWeapon(vp, kWeapSmg);
                            setupCombat(vp, me);
                            if (seat == -1) TASK::TASK_VEHICLE_CHASE(vp, me, 0);
                            WaveEnemy we;
                            we.ped = vp;
                            spawned.push_back(we);
                        }
                    }
                }
            }
        }

        if (hasBoss && epoch == g_epoch && !g_cachedModels.empty()) {
            const float ang = float(rand() % 360) * 0.0174533f;
            Vector3 pos;
            if (!spot(liveAnchor, ang, 20.f, 10.f, &pos)) pos = game::vec(liveAnchor.x + 3.f, liveAnchor.y, liveAnchor.z);
            pos.z += 0.3f;

            Ped bossPed;
            if (game::createPed(g_cachedModels[0], pos, faceTo(pos, liveAnchor), &bossPed)) {
                ENTITY::SET_ENTITY_MAX_HEALTH(bossPed, 1500);
                ENTITY::SET_ENTITY_HEALTH(bossPed, 1500, Entity{}, FALSE, FALSE);
                equipEnemyWeapon(bossPed, kWeapRifle);
                setupCombat(bossPed, me);
                WaveEnemy we;
                we.ped = bossPed;
                we.boss = true;
                spawned.push_back(we);
            }
        }

        if (epoch != g_epoch) {  // it ended while they were being made
            for (WaveEnemy& we : spawned) gone(we.ped);
            gone(madeCar);
            return;
        }
        if (madeCar.valid()) g_vehicles.push_back(madeCar);
        if (spawned.empty()) return stop("there's no room for them here");
        util::log("waves: wave %d spawned %zu enemies", waveNum, spawned.size());
        for (const WaveEnemy& we : spawned) g_enemies.push_back(we);
        if (hasBoss)
            util::toast("Boss Wave %d started (%d enemies + Boss)!", waveNum, std::max(0, int(spawned.size()) - 1));
        else if (isFrenzy)
            util::toast("Frenzy Wave %d! Fast melee rushers incoming (%d)!", waveNum, int(spawned.size()));
        else if (isVehWave)
            util::toast("Reinforcement Wave %d! Enemy vehicle squad incoming!", waveNum);
        else
            util::toast("Wave %d started (%d enemies)!", waveNum, int(spawned.size()));
    });
    if (!posted) g_spawning = false;
}

void stop(const char* why) {
    if (!g_active) return;
    saveRecordsIfBetter();
    const int wave = std::max(1, g_wave), kills = g_kills;
    ++g_epoch;
    g_active = g_want = false;
    g_wave = 0;
    g_nextWaveAt = 0.0;
    if (g_adrenalineUntil > 0.0) {
        MISC::SET_TIME_SCALE(1.0f);
        g_adrenalineUntil = 0.0;
    }
    g_hasArenaCenter = false;
    policeBack();
    clearEnemies();
    for (uint64_t k : g_cachedModels) game::releaseModel(k);
    g_cachedModels.clear();
    g_cachedKind = -1;
    ended();
    if (why) util::notify("Survival is over: %s. Wave %d, %d down", why, wave, kills);
}

void start() {
    if (!begin("Survival", stop)) { g_want = false; return; }
    loadRecords();
    clearEnemies();
    ++g_epoch;
    g_active = true;
    g_spawning = false;
    g_wave = g_kills = g_streak = 0;
    g_lastHp = -1;
    g_adrenalineUntil = 0.0;
    g_hasArenaCenter = false;
    g_nextTaskAt = g_nextAmmoAt = 0.0;
    g_nextWaveAt = util::now() + 3.0;
    noPolice(game::me());
    const ArenaDef& a = kArenas[std::clamp(g_arena, 0, int(sizeof(kArenas) / sizeof(kArenas[0])) - 1)];
    if (a.locId) locations::teleportTo(a.locId);
    util::notify("Survival: the first wave is on its way");
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }
}  // namespace

int buildMenu() {
    std::vector<std::string> arenas;
    for (const ArenaDef& a : kArenas) arenas.push_back(a.name);
    const int id = ui::create("Wave Survival");
    ui::get(id)
        .toggle("Start Wave Survival", &g_want, "Bigger and better armed waves of gangs come for you until you die or switch it off. No police while it runs.", toggle)
        .noSave()
        .list("Arena", &g_arena, arenas, "Where it happens. An arena takes you there first.")
        .list("Difficulty", &g_difficulty, {"Easy", "Normal", "Hard"}, "How many come, how fast it grows and how soon they have rifles.", [] { applyDifficulty(); })
        .integer("First Wave", &g_startCount, 3, 16, 1, "%d", "How many come in the first wave.")
        .integer("More Each Wave", &g_perWave, 1, 8, 1, "%d", "How many more come in every next wave.")
        .list("Enemy Type", &g_enemyKind, {"All Gangs", "Men", "Women"}, "Who comes.")
        .list("Their Weapons", &g_weaponMode, {"Better Each Wave", "Fists and Knives", "Guns From the Start"}, "What they carry.")
        .toggle("Boss Waves", &g_bossWaves, "Every fifth wave brings a boss with a lot of health and a rifle.")
        .toggle("Special Waves", &g_specialWaves, "Every third wave runs at you with knives, and every fourth one brings a car.")
        .toggle("Enemies on the Map", &g_radarBlips, "A blip for each of them, a skull for the boss.")
        .toggle("Heal Each Wave", &g_heal, "Your health is full again when a wave begins.")
        .toggle("Refill Ammo", &g_ammo, "The gun in your hands never runs out of spare ammo while it runs. You still reload.")
        .toggle("Killstreak Bonus", &g_killstreak, "Ten in a row without being hit: some health and three seconds of slow motion.")
        .toggle("Gun Rewards", &g_waveRewards, "The first waves give you a pistol, an SMG and a rifle, a boss some rockets. You keep them.")
        .toggle("Stay in the Arena", &g_arenaBoundary, "A warning when you're more than 110 m from where it began.")
        .action("Call Two Guards", "Two armed bodyguards who fight beside you.", [] { bodyguards::spawnSquad(2); })
        .info("Best", "Your furthest wave, and the most you took down in one go.", [] { loadRecords(); return util::fmt("wave %d, %d down", g_bestWave, g_bestKills); });
    return id;
}
void tick(double now) {
    if (!g_active) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (teleport::busy()) { g_nextWaveAt = now + 2.5; return; }
    if (!alive(me)) return stop("you died");

    // Track damage for killstreak reset & expire adrenaline slow-mo
    const int hp = ENTITY::GET_ENTITY_HEALTH(me);
    if (g_lastHp >= 0 && hp < g_lastHp) g_streak = 0;
    g_lastHp = hp;
    if (g_adrenalineUntil > 0.0 && now >= g_adrenalineUntil) {
        g_adrenalineUntil = 0.0;
        MISC::SET_TIME_SCALE(1.0f);
    } else if (const float p = g_adrenalineUntil > 0.0 ? world::pace() : 0.f; p > 0.f) MISC::SET_TIME_SCALE(0.55f * p);  // Game Speed counts too; the open menu's freeze wins

    // No police, and spare ammo for what you hold (you still reload)
    if (now >= g_nextAmmoAt) {
        g_nextAmmoAt = now + 0.25;
        noPolice(me);
        if (g_ammo) refillReserveAmmo(me);
    }

    // Remove dead enemies, clean up their radar blips, count kills, trigger killstreaks & boss RPG drops
    for (size_t i = 0; i < g_enemies.size();) {
        WaveEnemy& e = g_enemies[i];
        if (!game::exists(e.ped) || yes(PED::IS_PED_DEAD_OR_DYING(e.ped, TRUE)) || ENTITY::GET_ENTITY_HEALTH(e.ped) <= 0) {
            if (game::exists(e.ped)) {
                g_deadBodies.push_back(e.ped);
                ++g_kills;
                ++g_streak;
                if (e.boss) dropBossRpg();
                if (g_killstreak && g_streak > 0 && (g_streak % 10 == 0)) {
                    const int maxHp = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
                    if (maxHp > 0) {
                        const int healed = std::min(maxHp, hp + std::max(1, (maxHp - hp) / 2));
                        ENTITY::SET_ENTITY_HEALTH(me, healed, Entity{}, FALSE, FALSE);
                        g_lastHp = healed;
                    }
                    g_adrenalineUntil = now + 3.0;
                    MISC::SET_TIME_SCALE(0.55f);
                    util::toast("Killstreak %d! Adrenaline Rush & Heal!", g_streak);
                }
            }
            removeEnemyBlip(e);
            g_enemies.erase(g_enemies.begin() + long(i));
        } else {
            if (game::dist(game::coords(e.ped), game::coords(me)) > 220.f) {  // lost on the way: the wave goes on without it
                removeEnemyBlip(e);
                gone(e.ped);
                g_enemies.erase(g_enemies.begin() + long(i));
                continue;
            }
            updateEnemyBlip(e);
            ++i;
        }
    }

    // Keep all living enemies rushing & fighting the player without resetting their aim every second
    // (IS_PED_IN_COMBAT reads 0 in GTA VI 1.0.2.1 even while shooting; see bodyguards.cpp)
    if (now >= g_nextTaskAt && !g_enemies.empty()) {
        g_nextTaskAt = now + 0.5;
        for (WaveEnemy& e : g_enemies) {
            if (yes(PED::IS_PED_IN_ANY_VEHICLE(e.ped, FALSE, FALSE, FALSE))) continue;
            if (e.taskedAt == 0.0 || (now - e.taskedAt >= 8.0 && !yes(PED::IS_PED_SHOOTING(e.ped)) && !yes(PED::IS_PED_IN_MELEE_COMBAT(e.ped)))) {
                setupCombat(e.ped, me);
                e.taskedAt = now;
            }
        }
    }

    // Advance to next wave when current wave is cleared (or launch Wave 1 after arena teleport)
    if (!g_spawning && !jobs::busy() && g_enemies.empty()) {
        if (g_nextWaveAt <= 0.0) {
            saveRecordsIfBetter();
            clearDeadBodies();
            for (size_t vi = 0; vi < g_vehicles.size();) {
                if (game::exists(g_vehicles[vi]) && g_vehicles[vi] != game::vehicle()) {
                    Entity ent = g_vehicles[vi];
                    game::deleteEntity(ent);
                }
                g_vehicles.erase(g_vehicles.begin() + long(vi));
            }
            g_nextWaveAt = now + 3.5;
            if (g_wave >= 1) util::toast("Wave %d cleared! Next wave in 3.5s...", g_wave);
        } else if (now >= g_nextWaveAt) {
            g_nextWaveAt = 0.0;
            ++g_wave;
            spawnWave(g_wave);
        }
    }
}

void drawHud() {
    if (!g_active || ui::hidden() || !game::exists(game::me())) return;
    bar(g_wave == 0 || g_enemies.empty() ? (g_wave ? util::fmt("Wave %d is coming     %d down", g_wave + (g_nextWaveAt > 0.0), g_kills) : std::string("Get ready"))
                                         : util::fmt("Wave %d     %d left     %d down", g_wave, int(g_enemies.size()), g_kills), ui::accent());
    if (!g_arenaBoundary || !g_hasArenaCenter || g_wave < 1) return;
    const float d = game::dist(game::coords(game::me()), g_arenaCenter);
    if (d > 110.f) ui::text(util::fmt("Go back to the arena: %d m", int(d)), 0.5f, ui::PY(76.f), 0.0175f, 0xFF6B5EFFu, 1);
}
void off() { stop(nullptr); }
}  // namespace waves

// ==== Fist Fights (Wager Fight Club, without its bets): a ladder of five fighters, then harder and harder title fights ====
namespace fists {
namespace {
// tough: your punches are divided by it. power: theirs are multiplied by it.
struct Fighter { const char* name; uint64_t model; float tough, power; int ability; };
constexpr Fighter kFighters[] = {
    {"Rookie Ray", 0x85F69C3C3D65AC85ull, 2.f, 1.f, 0},      // a_m_x_aa_touristbeachpop_mixed_mixed_low_00
    {"Shirtless Sal", 0xF1F759215C74173Aull, 2.5f, 1.25f, 1}, // a_m_x_aa_vagrantshirtless_mixed_mixed_low_00
    {"Rusty", 0xD224E0DA84676162ull, 3.f, 1.5f, 1},          // a_m_x_aa_urbanredneck_mixed_mixed_mid_00
    {"Big Tony", 0x522BD429401B50A5ull, 4.f, 1.75f, 2},      // a_m_x_aa_fitness_sport_xxl_mid_00
    {"The Bouncer", 0x0CF7D6E42B585A9Full, 5.f, 2.f, 2},     // g_m_m_penthouse_security_00
};
constexpr int kCount = 5, kHardest = 10, kCrowdSize = 8;
constexpr uint64_t kCrowd[kCrowdSize] = {0x2D0764B63AE0CB7Eull, 0x09BA59DF13C72376ull, 0x005EECF9D1881384ull, 0xCC485E52964117DDull,
                                         0x7C560DE7DD8B77C6ull, 0xDA38B803052ADE88ull, 0x32F1634AE46FB05Cull, 0xB54CFC21ABEA6939ull};
constexpr Hash kCheer = 0x739EC644u;  // the scenario "stand cheer male average"
constexpr float kRing = 10.f, kCrowdRing = 8.5f, kTheirsOut = 0.6f, kYoursOut = 0.4f;  // out at this share of full health: nobody has to die
enum class State { Idle, Coming, Countdown, Fighting, Over };
State g_state = State::Idle;
bool g_want = false, g_crowdOn = true, g_loaded = false, g_won = false;
int g_rung = 0, g_champion = 0, g_defences = 0, g_best = 0, g_wins = 0, g_losses = 0;
int g_mine = 0, g_mineMax = 1, g_theirs = 0, g_theirsMax = 1;
uint32_t g_epoch = 0;
double g_since = 0;
Fighter g_fighter = kFighters[0];
Ped g_foe;
std::vector<Ped> g_crowd;
Vector3 g_ring;
std::string g_line;

std::wstring file() { return util::dataDir() + L"fistfights.ini"; }
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    if (!ini.load(file())) return;
    g_rung = std::clamp(ini.geti("rung", 0), 0, kCount - 1);
    g_champion = ini.geti("champion", 0) != 0;
    g_defences = std::max(0, ini.geti("defences", 0));
    g_best = std::max(0, ini.geti("best", 0));
    g_wins = std::max(0, ini.geti("wins", 0));
    g_losses = std::max(0, ini.geti("losses", 0));
}
void save() {
    util::Ini ini;
    ini.seti("rung", g_rung);
    ini.seti("champion", g_champion);
    ini.seti("defences", g_defences);
    ini.seti("best", g_best);
    ini.seti("wins", g_wins);
    ini.seti("losses", g_losses);
    ini.saveSoon(file(), "# Fist Fights: where you are on the ladder");
}
Fighter next() {  // the ladder's next one, or for the champion the next challenger: the last one first, then the others again
    load();
    if (!g_champion) return kFighters[g_rung];
    const int hard = std::min(g_defences, kHardest);
    Fighter f = kFighters[(g_defences + kCount - 1) % kCount];
    f.tough = 5.f + 0.5f * float(hard);
    f.power = 2.f + 0.1f * float(hard);
    f.ability = 2;
    return f;
}
int health(const Ped& p) { return ENTITY::GET_ENTITY_HEALTH(p); }
void setHealth(const Ped& p, int hp) { ENTITY::SET_ENTITY_HEALTH(p, hp, Entity{}, FALSE, FALSE); }
Hash fist(const Ped& p) { const Hash h = game::nativeOk(0x12D191DEF700EF66ull) ? WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p) : 0; return h ? h : 0xA2719263u; }
void holster(const Ped& p) { WEAPON::SET_CURRENT_PED_WEAPON(p, fist(p), TRUE, 0, FALSE, FALSE, 0); }
bool armed(const Ped& p) {
    if (!game::nativeOk(0xA8FED2547BDA3A0Full)) return false;
    const Hash held = WEAPON::_GET_PED_CURRENT_HELD_WEAPON(p);
    return held && held != fist(p);
}
void clear() {
    ++g_epoch;
    gone(g_foe);
    g_foe = Ped{};
    for (Ped& p : g_crowd) gone(p);
    g_crowd.clear();
    policeBack();
}
void stop(const char* why) {
    if (g_state == State::Idle) return;
    g_state = State::Idle;
    g_want = false;
    clear();
    ended();
    if (why) util::notify("The fight is off: %s", why);
}
void cheer(bool on) {
    for (const Ped& p : g_crowd) {
        if (!alive(p)) continue;
        if (on) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, kCheer, -1, TRUE, 0, game::heading(p), FALSE);
        else TASK::TASK_STAND_STILL(p, -1);
    }
}
void start() {
    const Ped me = game::me();
    if (me.valid() && yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) { g_want = false; return util::notify("Get out of the vehicle first"); }
    if (!begin("The fight", stop)) { g_want = false; return; }
    clear();
    g_fighter = next();
    g_state = State::Coming;
    g_ring = game::offset(me, 0.f, 1.5f, 0.f);
    noPolice(me);
    const uint32_t epoch = g_epoch;
    const Fighter f = g_fighter;
    const bool crowd = g_crowdOn;
    if (jobs::post("Fist fight", [epoch, f, crowd] {
            const Ped me = game::me();
            const Vector3 at = game::offset(me, 0.f, 3.f, 0.f);
            Ped foe;
            if (!game::loadModel(f.model, 4000) || !game::createPed(f.model, at, game::heading(me) + 3.14159265f, &foe) || !game::exists(foe)) return stop("the game refused the fighter here");
            game::releaseModel(f.model);
            if (epoch != g_epoch) return gone(foe);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(foe, TRUE);
            PED::SET_PED_KEEP_TASK(foe, TRUE);
            PED::SET_PED_FLEE_ATTRIBUTES(foe, 0x7FF, FALSE);
            PED::SET_PED_COMBAT_ABILITY(foe, f.ability);
            TASK::TASK_STAND_STILL(foe, -1);
            g_foe = foe;
            const int full = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
            if (full > 0) setHealth(me, full);  // every fight starts fresh
            g_state = State::Countdown;
            g_since = util::now();
            for (int i = 0; crowd && i < kCrowdSize && epoch == g_epoch; ++i) {  // they gather while you count down
                const float a = 6.283185f * float(i) / float(kCrowdSize);
                Vector3 spotAt = game::vec(g_ring.x + kCrowdRing * std::cos(a), g_ring.y + kCrowdRing * std::sin(a), g_ring.z + 1.f);
                float z = 0;
                if (!game::groundZ(spotAt, &z) || std::fabs(z - g_ring.z) > 3.f || !dry(spotAt, z)) continue;
                spotAt.z = z + 0.1f;
                Ped p;
                if (!game::loadModel(kCrowd[i], 2500)) continue;
                const bool ok = game::createPed(kCrowd[i], spotAt, a + 1.5707963f, &p) && game::exists(p);
                game::releaseModel(kCrowd[i]);
                if (!ok) continue;
                if (epoch != g_epoch) { gone(p); break; }
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
                PED::SET_PED_KEEP_TASK(p, TRUE);
                g_crowd.push_back(p);
                if (g_state == State::Fighting) TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, kCheer, -1, TRUE, 0, a + 1.5707963f, FALSE);
                else TASK::TASK_STAND_STILL(p, -1);
            }
        })) return;
    stop("the menu is busy, try again");
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }
void finish(bool won, const char* how, double now) {
    g_state = State::Over;
    g_since = now;
    g_won = won;
    if (alive(g_foe)) { TASK::CLEAR_PED_TASKS(g_foe, TRUE, FALSE); TASK::TASK_STAND_STILL(g_foe, -1); }
    ++(won ? g_wins : g_losses);
    g_line = how;
    if (g_champion && won) {
        ++g_defences;
        g_best = std::max(g_best, g_defences);
        g_line = util::fmt("Title defended, %d in a row", g_defences);
    } else if (g_champion) {
        g_champion = g_defences = 0;
        g_rung = kCount - 1;
        g_line += ". You lost the title";
    } else if (won && g_rung == kCount - 1) {
        g_champion = 1;
        g_line = "You're the champion";
    } else if (won) g_line += util::fmt(". Next: %s", kFighters[++g_rung].name);
    save();
    if (!won) cheer(false);
    ui::refresh();
}
void bars() {
    const float y = ui::PY(70.f), w = ui::PX(360.f), h = ui::PY(14.f), gap = ui::PX(30.f);
    auto one = [&](float x, int hp, int full, float out, uint32_t c, const std::string& name, bool right) {
        const float share = std::clamp((float(hp) - float(full) * out) / (float(full) * (1.f - out)), 0.f, 1.f);
        ui::rect(x, y, w, h, 0x0B0B10D8);
        ui::rect(right ? x : x + w * (1.f - share), y, w * share, h, share < 0.25f ? 0xFF4D6DFFu : c);  // both drain toward the outer end
        ui::text(name, right ? x : x + w, y - ui::PY(16.f), 0.02f, 0xF2F6FFFFu, right ? 0 : 2);
    };
    one(0.5f - gap - w, g_mine, g_mineMax, kYoursOut, ui::accent(), "You", false);
    one(0.5f + gap, g_theirs, g_theirsMax, kTheirsOut, 0xF2F6FFFFu, g_fighter.name, true);
}
void big(const std::string& s, uint32_t c, float y, float size) {
    ui::text(s, 0.5f + ui::PX(3), y + ui::PY(3), size, 0x000000B0u, 1);
    ui::text(s, 0.5f, y, size, c, 1);
}
void tick(double now) {
    if (g_state == State::Idle || g_state == State::Coming) return;
    const Ped me = game::me();
    const bool show = !ui::hidden();
    if (g_state == State::Countdown) {
        if (!alive(me) || !alive(g_foe)) return stop("somebody is down already");
        const double left = 3.0 - (now - g_since);
        if (show) big(left > 0 ? util::fmt("%d", int(std::ceil(left))) : std::string("FIGHT"), 0xF2F6FFFFu, 0.36f, 0.12f);
        if (left > 0) return;
        holster(me);
        holster(g_foe);
        g_mine = health(me);
        g_mineMax = std::max(1, ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE));
        g_theirs = health(g_foe);
        g_theirsMax = std::max(1, ENTITY::GET_ENTITY_MAX_HEALTH(g_foe, FALSE));
        TASK::CLEAR_PED_TASKS(g_foe, TRUE, FALSE);
        TASK::TASK_COMBAT_PED(g_foe, me, 0, 16, 0, 0);
        cheer(true);
        g_state = State::Fighting;
        g_since = now;
        return;
    }
    if (g_state == State::Over) {
        if (show) {
            big(g_won ? "YOU WIN" : "YOU LOSE", g_won ? 0xF2F6FFFFu : 0xFF4D6DFFu, 0.33f, 0.10f);
            big(g_line, 0xF2F6FFFFu, 0.41f, 0.028f);
        }
        if (now - g_since > 8.0) stop(nullptr);
        return;
    }
    if (!game::exists(g_foe)) return stop("the other one is gone");
    if (!alive(me)) return finish(false, "You were knocked out", now);
    if (!alive(g_foe)) return finish(true, "Knockout", now);
    if (game::dist(game::coords(me), g_ring) > kRing) return finish(false, "You left the ring", now);
    if (armed(me)) return finish(false, "Fists only: you drew a weapon", now);
    if (armed(g_foe)) holster(g_foe);
    int theirs = health(g_foe), mine = health(me);
    if (theirs < g_theirs) {  // your punch, softened
        theirs = g_theirs - std::max(1, int(std::lround(float(g_theirs - theirs) / g_fighter.tough)));
        setHealth(g_foe, theirs);
    }
    if (mine < g_mine) {  // theirs, harder, but never past the knockout mark
        const int extra = int(std::lround(float(g_mine - mine) * (g_fighter.power - 1.f))), floor = int(float(g_mineMax) * kYoursOut);
        const int harder = std::max(mine - extra, std::min(mine, floor));
        if (harder != mine) setHealth(me, mine = harder);
    }
    g_mine = mine;
    g_theirs = theirs;
    if (show) bars();
    if (float(theirs) <= float(g_theirsMax) * kTheirsOut) finish(true, "Knockout", now);
    else if (float(mine) <= float(g_mineMax) * kYoursOut) finish(false, "You were knocked out", now);
}
int build() {
    const int id = ui::create("Fist Fights");
    ui::get(id)
        .toggle("Start a Fight", &g_want, "The next fighter steps up in front of you, fists only. Stay within 10 m of where it began. Nobody dies: 40 percent health is a knockout.", toggle)
        .noSave()
        .info("Next Fighter", "Beat all five to be the champion. After that every challenger is harder.", [] { const Fighter f = next(); return std::string(f.name); })
        .toggle("Crowd", &g_crowdOn, "Eight people stand around the ring and cheer.")
        .info("Record", "Fights won and lost, and the most title fights in a row.", [] { load(); return util::fmt("%d won, %d lost, best run %d", g_wins, g_losses, g_best); })
        .action("Start the Ladder Again", "Back to the first fighter. Your record stays.", [] {
            if (g_state != State::Idle) return util::notify("Finish the fight first");
            load();
            g_rung = g_champion = g_defences = 0;
            save();
            ui::refresh();
        });
    return id;
}
}  // namespace
}  // namespace fists

// ==== Zombies (Leonida Infectada, on Leonida Undead's zombies): the people around you turn, food and water run out, shops on the map have more ====
namespace zombies {
namespace {
struct Difficulty { int zombies; float runner; int bodyHits; float bite, hungerMin, thirstMin; };
constexpr Difficulty kDiff[] = {{10, 0.05f, 3, 0.04f, 40.f, 30.f}, {18, 0.15f, 5, 0.06f, 25.f, 18.f}, {30, 0.35f, 8, 0.09f, 15.f, 10.f}};
int g_diff = 1;
bool g_want = false, g_on = false, g_night = true, g_convert = true, g_showHud = true, g_storm = true, g_specials = true, g_needs = true;
const Difficulty& D() { return kDiff[std::clamp(g_diff, 0, 2)]; }

bool g_infected = false, g_spawnBusy = false;
double g_now = 0, g_startedAt = 0, g_nextInfectDmg = 0, g_nextLightning = 0, g_nextInfect = 0, g_nextBlips = 0, g_nextStarve = 0, g_nextStep = 0, g_nextWorld = 0;
int g_kills = 0, g_looted = 0, g_food = 2, g_water = 2, g_bandage = 2, g_ammoBox = 2;
float g_hunger = 100.f, g_thirst = 100.f;
int g_savedHour = -1, g_savedMinute = 0;
uint32_t g_epoch = 0;
std::string g_msg;
double g_msgUntil = 0;
void say(const std::string& s) { g_msg = s; g_msgUntil = g_now + 4.0; }

enum Kind { kNormal, kExplosive, kTank, kFire };
constexpr const char* kModels[] = {"ag_beuz_m_00", "ag_beuz_m_01", "ag_beuz_f_00"};
bool g_modelOk[3] = {true, true, true};
struct Zombie {
    Ped ped;
    Kind kind = kNormal;
    bool runner = false, engaged = false, dead = false;
    int hitsLeft = 5, lastHp = -1, blip = 0;
    double nextTask = 0, nextBite = 0, diedAt = 0, lastNear = 0, nextLimp = 0;
};
std::vector<Zombie> g_z;
constexpr int kBuf = 1000, kNoFall = 0x7FFFFFFF;
int up() { int n = 0; for (const Zombie& z : g_z) n += !z.dead; return n; }
bool isZombie(const Entity& e) { for (const Zombie& z : g_z) if (z.ped == e) return true; return false; }
int health(const Entity& e) { return ENTITY::GET_ENTITY_HEALTH(e); }
int maxHealth(const Entity& e) { return ENTITY::GET_ENTITY_MAX_HEALTH(e, FALSE); }
void setHealth(const Entity& e, int hp) { ENTITY::SET_ENTITY_HEALTH(e, hp, Entity{}, FALSE, FALSE); }
float flat(const Vector3& a, const Vector3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

int addBlip(const Vector3& at, const char* style, const char* icon, float scale, const Entity* on = nullptr) {
    if (!engine::blips::available()) return 0;
    int b = engine::blips::addAt({at.x, at.y, at.z}, util::joaat(style));
    if (!b) return 0;
    if (on) engine::blips::attach(b, toHandle(*on));
    engine::blips::setIcon(b, util::joaat(icon));
    engine::blips::setScale(b, scale);
    return b;
}
void dropBlip(int& b) { if (b) engine::blips::remove(b); b = 0; }

void steady(const Ped& p) {  // shots don't knock them over
    PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, FALSE);
    vh::invoke<void>(0x988D727BD996A138ull, p, kNoFall);  // SET_RAGDOLL_BLOCKING_FLAGS
    vh::invoke<void>(0x31DD415D8CC3782Bull, p);           // DISABLE_PED_INJURED_ON_GROUND_BEHAVIOUR
}
void finishOff(const Ped& p) {
    PED::SET_PED_CAN_RAGDOLL(p, TRUE);
    vh::invoke<void>(0x302FF5B42792EFE0ull, p, kNoFall);  // CLEAR_RAGDOLL_BLOCKING_FLAGS
    PED::APPLY_DAMAGE_TO_PED(p, 100000, 0, game::me(), FALSE, 0u);
    if (health(p) > 0) setHealth(p, 0);
}
void setup(Zombie& z) {
    const Ped &p = z.ped, me = game::me();
    ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
    ENTITY::SET_ENTITY_MAX_HEALTH(p, kBuf);
    setHealth(p, kBuf);
    z.lastHp = health(p);
    z.hitsLeft = z.kind == kTank ? D().bodyHits * 3 : D().bodyHits;
    if (z.kind == kExplosive || z.kind == kFire) z.runner = true;
    steady(p);
    if (z.kind == kFire) FIRE::START_ENTITY_FIRE(p, 0.f, 0, 0);
    z.blip = addBlip(game::coords(p), "blip_style_heat_vehicle", "blip_npc", z.kind == kTank ? 1.1f : 0.7f, &p);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    PED::SET_PED_KEEP_TASK(p, TRUE);
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 7, TRUE);    // always fights
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 23, TRUE);   // also against guns, with bare hands
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 43, TRUE);   // never runs from a fight
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 8, FALSE);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0x7FF, FALSE);
    if (z.runner) {
        TASK::TASK_COMBAT_PED(p, me, 0u, 0, 0, 0);
        z.engaged = true;
    } else {
        TASK::TASK_GO_TO_ENTITY(p, me, -1, 1.5f, 1.0f);
        PED::SET_PED_MOVE_RATE_OVERRIDE(p, 0.85f);
    }
    z.nextTask = g_now + 2.5;
    z.lastNear = g_now;
}
bool headHit(const Ped& p) {
    static const uint32_t kHead[] = {util::joaat("skel_head"), util::joaat("skel_neck1"), util::joaat("skel_neck0"), util::joaat("skel_neck_1"), util::joaat("skel_neck2"),
                                     util::joaat("fb_jaw"), util::joaat("ik_head"), 31086u, 21030u, 39317u, 12844u};
    alignas(16) uint64_t cell[2] = {};
    PED::GET_PED_LAST_DAMAGE_BONE(p, reinterpret_cast<Any>(cell));
    const uint32_t bone = uint32_t(cell[0]);
    if (!bone) return false;
    for (uint32_t h : kHead) if (bone == h) return true;
    const int i = vh::invoke<int>(0x41A551CEC0BD72F7ull, p, int(bone)), head = vh::invoke<int>(0x41A551CEC0BD72F7ull, p, int(kHead[0]));  // GET_PED_BONE_INDEX
    if (i < 0 || head < 0) return false;
    return i == head || game::dist(vh::invoke<Vector3>(0xCB97E35A7D305AF1ull, p, i), vh::invoke<Vector3>(0xCB97E35A7D305AF1ull, p, head)) < 0.17f;  // GET_WORLD_POSITION_OF_ENTITY_BONE
}
void kill(Zombie& z, bool finish) {
    dropBlip(z.blip);
    z.dead = true;
    z.diedAt = g_now;
    ++g_kills;
    if (z.kind == kExplosive && game::exists(z.ped)) FIRE::ADD_EXPLOSION(game::coords(z.ped), 2, 1.0f, TRUE, FALSE, 0.8f);
    if (finish) finishOff(z.ped);
}
void turnNearby() {  // the people on foot around you
    static Entity all[1024];
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    int budget = D().zombies + 6 - up();
    const int n = budget > 0 ? std::clamp(nocatAll(0, all, 1024), 0, 1024) : 0;
    for (int i = 0; i < n && budget > 0; ++i) {
        const Ped e = all[i];
        if (e == me || isZombie(e) || !game::exists(e) || game::dist(game::coords(e), c) > 70.f || yes(ENTITY::IS_ENTITY_DEAD(e))) continue;
        if (yes(PED::IS_PED_A_PLAYER(e)) || !yes(PED::IS_PED_HUMAN(e)) || !game::streetEntity(e) || game::spawnedByKerosene(e) || bodyguards::isBodyguard(e)) continue;
        if (PED::GET_VEHICLE_PED_IS_USING(e, FALSE).valid()) continue;
        Zombie z;
        z.ped = e;
        z.runner = rnd(0.f, 1.f) < D().runner;
        setup(z);
        g_z.push_back(z);
        --budget;
    }
}
void spawnOne() {
    g_spawnBusy = true;
    const uint32_t epoch = g_epoch;
    if (!jobs::post("Zombie", [epoch] {
            struct Done { ~Done() { g_spawnBusy = false; } } done;
            static int s_fails[3] = {};
            std::vector<int> ok;
            for (int i = 0; i < 3; ++i) if (g_modelOk[i]) ok.push_back(i);
            const Ped me = game::me();
            if (ok.empty() || epoch != g_epoch || !game::exists(me)) return;
            const int which = ok[size_t(rand()) % ok.size()];
            const uint64_t key = util::modelKey(kModels[which]);
            Vector3 at;
            if (!spot(game::coords(me), rnd(0.f, 6.2831853f), rnd(25.f, 45.f), 10.f, &at)) return;
            at.z += 0.2f;
            Zombie z;
            if (!game::loadModel(key, 3000) || !game::createPed(key, at, faceTo(at, game::coords(me)), &z.ped) || !game::exists(z.ped)) {
                if (++s_fails[which] >= 3) { g_modelOk[which] = false; util::log("zombies: %s given up", kModels[which]); }
                return;
            }
            game::releaseModel(key);
            if (epoch != g_epoch) return gone(z.ped);
            z.runner = rnd(0.f, 1.f) < D().runner;
            const float r = rnd(0.f, 1.f);
            if (g_specials) z.kind = r < 0.10f ? kExplosive : r < 0.18f ? kTank : r < 0.26f ? kFire : kNormal;
            setup(z);
            g_z.push_back(z);
        })) g_spawnBusy = false;
}
void lights() {
    for (const Zombie& z : g_z) {
        if (z.dead || z.kind == kNormal || !game::exists(z.ped)) continue;
        const Vector3 p = game::coords(z.ped);
        const Vector3 at = game::vec(p.x, p.y, p.z + 0.8f);
        if (z.kind == kExplosive) GRAPHICS::DRAW_LIGHT_WITH_RANGE(at, 60, 255, 80, 6.f, 35.f);
        else if (z.kind == kTank) GRAPHICS::DRAW_LIGHT_WITH_RANGE(at, 255, 40, 40, 7.f, 40.f);
        else GRAPHICS::DRAW_LIGHT_WITH_RANGE(at, 255, 130, 30, 6.f, 30.f);
    }
}
void update() {
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    for (Zombie& z : g_z) {
        if (z.dead) continue;
        if (!game::exists(z.ped)) { dropBlip(z.blip); z.dead = true; z.diedAt = 0; continue; }
        const int hp = health(z.ped);  // only a shot in the head or enough in the body puts one down
        if (hp <= 0 || yes(ENTITY::IS_ENTITY_DEAD(z.ped))) { kill(z, false); continue; }
        if (hp < z.lastHp) {
            const int lost = z.lastHp - hp;
            if (lost >= 500 || headHit(z.ped) || (lost >= 6 && --z.hitsLeft <= 0)) { kill(z, true); continue; }
            setHealth(z.ped, kBuf);
            steady(z.ped);
        }
        z.lastHp = health(z.ped);
        const Vector3 zp = game::coords(z.ped);
        if (z.kind == kFire && !yes(FIRE::IS_ENTITY_ON_FIRE(z.ped))) FIRE::START_ENTITY_FIRE(z.ped, 0.f, 0, 0);
        const float d = game::dist(zp, c);
        if (d < 30.f) z.lastNear = g_now;
        if (d > 160.f || g_now - z.lastNear > 60.0) {  // far off or stuck somewhere
            dropBlip(z.blip);
            gone(z.ped);
            z.dead = true;
            z.diedAt = 0;
            continue;
        }
        if (z.kind == kExplosive && d < 2.2f) { kill(z, true); continue; }
        if (d < 1.9f && g_now >= z.nextBite) {  // the bite doesn't wait for the game's own fight to land one
            PED::APPLY_DAMAGE_TO_PED(me, std::max(3, int(float(maxHealth(me)) * D().bite * (z.kind == kTank ? 1.8f : 1.0f))), 0, z.ped, FALSE, 0u);
            if (z.kind == kTank) {
                const float dx = c.x - zp.x, dy = c.y - zp.y, len = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
                ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(me, 1, game::vec(dx / len * 14.f, dy / len * 14.f, 5.f), FALSE, FALSE, TRUE, FALSE);
            }
            if (!g_infected && rnd(0.f, 1.f) < 0.25f) {
                g_infected = true;
                g_nextInfectDmg = g_now + 4.0;
                say("You're infected! Use a bandage");
            }
            z.nextBite = g_now + 1.3;
        }
        if (g_now >= z.nextLimp) {  // the slow ones limp, never faster than a walk; the game forgets it with every new task
            z.nextLimp = z.runner ? 1e18 : g_now + 1.0;
            nocat::ported_better::zombieWalk(z.ped, !z.runner);
        }
        if (!z.engaged && d < 7.f) {
            TASK::TASK_COMBAT_PED(z.ped, me, 0u, 0, 0, 0);
            z.engaged = true;
            z.nextTask = g_now + 2.5;
        } else if (g_now >= z.nextTask) {
            if (z.engaged || z.runner) {
                if (!yes(PED::IS_PED_IN_COMBAT(z.ped, me))) TASK::TASK_COMBAT_PED(z.ped, me, 0u, 0, 0, 0);
                z.engaged = true;
                z.nextTask = g_now + 2.5;
            } else {
                TASK::TASK_GO_TO_ENTITY(z.ped, me, -1, 1.5f, 1.0f);
                z.nextLimp = 0;
                z.nextTask = g_now + 5.0;
            }
        }
    }
    for (Zombie& z : g_z) if (z.dead && z.diedAt > 0 && g_now - z.diedAt > 20.0) { gone(z.ped); z.diedAt = 0; }
    g_z.erase(std::remove_if(g_z.begin(), g_z.end(), [](const Zombie& z) { return z.dead && z.diedAt == 0; }), g_z.end());
}

// ---- the shops: Locations' own list ----
enum ShopKind { kFoodShop, kShop, kGas, kMed };
struct Shop { std::string name; Vector3 pos; ShopKind kind; double lootedAt = -1e9; int blip = 0; };
std::vector<Shop> g_shops;
constexpr double kRestock = 20 * 60.0;
int g_looting = -1;
double g_lootEnd = 0;
void loadShops() {
    if (!g_shops.empty()) return;
    for (const std::string& line : util::readLines(util::dataDir() + L"locations.txt")) {
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> col = race::logic::cut(line, '|');  // id, x, y, z, region, district, category, flags, name, area
        if (col.size() < 9 || col[7].find("demolished") != std::string::npos || col[7].find("may-not-exist") != std::string::npos) continue;
        std::string low = col[8];
        for (char& ch : low) ch = char(tolower((unsigned char)ch));
        auto has = [&](const char* w) { return low.find(w) != std::string::npos; };
        Shop s;
        if (has("pharmac") || has("medical") || has("hospital") || has("clinic")) s.kind = kMed;
        else if (col[6] == "Food & Drink") s.kind = kFoodShop;
        else if (col[6] == "Gas Stations") s.kind = kGas;
        else if (col[6] == "Shops") s.kind = kShop;
        else continue;
        s.name = col[8];
        s.pos = game::vec(float(atof(col[1].c_str())), float(atof(col[2].c_str())), float(atof(col[3].c_str())));
        if (std::isfinite(s.pos.x + s.pos.y + s.pos.z)) g_shops.push_back(s);
    }
    util::log("zombies: %d shops to search", int(g_shops.size()));
}
bool stocked(const Shop& s) { return g_now - s.lootedAt > kRestock; }
void shopBlips() {  // the ten nearest that still have something
    const Vector3 c = game::coords(game::me());
    std::vector<std::pair<float, size_t>> close;
    for (size_t i = 0; i < g_shops.size(); ++i) {
        const float d = flat(g_shops[i].pos, c);
        if (d < 900.f && stocked(g_shops[i])) close.push_back({d, i});
    }
    std::sort(close.begin(), close.end());
    if (close.size() > 10) close.resize(10);
    for (size_t i = 0; i < g_shops.size(); ++i) {
        Shop& s = g_shops[i];
        const bool want = std::any_of(close.begin(), close.end(), [i](const std::pair<float, size_t>& p) { return p.second == i; });
        if (want && !s.blip) {
            Vector3 at = s.pos;
            float z = 0;
            if (at.z == 0.f && game::groundZ(game::vec(at.x, at.y, 300.f), &z)) at.z = z;
            s.blip = addBlip(at, "blip_style_loot_objective", s.kind == kMed ? "blip_objective" : "blip_cash", 0.9f);
        } else if (!want && s.blip) dropBlip(s.blip);
    }
}
int nearest(float* away) {
    const Vector3 c = game::coords(game::me());
    int best = -1;
    *away = 1e9f;
    for (size_t i = 0; i < g_shops.size(); ++i) {
        const float d = flat(g_shops[i].pos, c);
        if (d < *away) { *away = d; best = int(i); }
    }
    return best;
}
bool playing() { if (g_on) return true; util::notify("Start the zombies first"); return false; }
void loot() {
    if (!playing() || g_looting >= 0) return;
    float d = 0;
    const int i = nearest(&d);
    if (i < 0 || d > 25.f) return say("No shop here. Go to one of the marks on the map");
    const Shop& s = g_shops[size_t(i)];
    if (!stocked(s)) return say(util::fmt("%s is empty. It has things again in %d min", s.name.c_str(), int((kRestock - (g_now - s.lootedAt)) / 60.0) + 1));
    g_looting = i;
    g_lootEnd = g_now + 3.0;
}
void horde() { for (Zombie& z : g_z) if (!z.dead && game::exists(z.ped)) { z.runner = true; z.nextTask = 0; z.engaged = false; } }
void looted() {
    Shop& s = g_shops[size_t(g_looting)];
    g_looting = -1;
    s.lootedAt = g_now;
    dropBlip(s.blip);
    ++g_looted;
    auto n = [](int lo, int hi) { return lo + rand() % (hi - lo + 1); };
    int food = 0, water = 0, band = 0, ammo = 0;
    if (s.kind == kFoodShop) { food = n(1, 3); water = n(1, 2); }
    else if (s.kind == kGas) { water = n(1, 3); food = n(0, 2); ammo = n(0, 1); }
    else if (s.kind == kMed) { band = n(2, 4); water = n(0, 1); }
    else { food = n(0, 2); water = n(0, 2); band = n(0, 1); ammo = n(0, 2); }
    g_food += food; g_water += water; g_bandage += band; g_ammoBox += ammo;
    const bool loud = rnd(0.f, 1.f) < 0.4f;
    if (loud) horde();
    say(util::fmt("%s: %d food, %d water, %d bandages, %d ammo%s", s.name.c_str(), food, water, band, ammo, loud ? ". They heard you!" : ""));
}
void eat() {
    if (!playing()) return;
    if (g_food <= 0) return say("No food left. Search a diner or a shop");
    --g_food;
    g_hunger = std::min(100.f, g_hunger + 45.f);
}
void drink() {
    if (!playing()) return;
    if (g_water <= 0) return say("No water left. Search a gas station or a shop");
    --g_water;
    g_thirst = std::min(100.f, g_thirst + 50.f);
}
void bandage() {
    if (!playing()) return;
    if (g_bandage <= 0) return say("No bandages left. Search a pharmacy");
    --g_bandage;
    const Ped me = game::me();
    setHealth(me, std::min(maxHealth(me), health(me) + maxHealth(me) / 2));
    say(g_infected ? "The infection is gone" : "Better");
    g_infected = false;
}
void ammo() {
    if (!playing()) return;
    if (g_ammoBox <= 0) return say("No ammo boxes left");
    --g_ammoBox;
    waves::refillReserveAmmo(game::me());
}

// ---- the city around it ----
bool g_stormy = false;  // the blackout and the rain are on
void holdCity(const Ped& me) {
    PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.35f);  // whoever is left turns
    PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.35f);
    PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.2f);
    VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.0f);
    VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.0f);
    VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.6f);
    if (g_now < g_nextWorld) return;
    g_nextWorld = g_now + 0.25;
    noPolice(me);
    PLAYER::SET_POLICE_IGNORE_PLAYER(me, TRUE);
    PED::SET_CREATE_RANDOM_COPS(FALSE);
    if (!g_storm) return;
    g_stormy = true;
    GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(TRUE);
    MISC::SET_RAIN(0.75f);
    if (g_now >= g_nextLightning) {
        g_nextLightning = g_now + double(rnd(12.f, 28.f));
        MISC::FORCE_LIGHTNING_FLASH();
    }
}
void stormOff() {
    if (!g_stormy) return;
    g_stormy = false;
    GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(nocat::extrasv::cityDark() ? TRUE : FALSE);
    MISC::SET_RAIN(-1.f);
}
void night(bool on) {
    if (on && g_savedHour < 0) {
        g_savedHour = CLOCK::GET_CLOCK_HOURS();
        g_savedMinute = CLOCK::GET_CLOCK_MINUTES();
        CLOCK::SET_CLOCK_TIME(22, 0, 0, FALSE);
        CLOCK::PAUSE_CLOCK(TRUE, FALSE);
    } else if (!on && g_savedHour >= 0) {
        CLOCK::SET_CLOCK_TIME(g_savedHour, g_savedMinute, 0, FALSE);
        g_savedHour = -1;
        world::clockBack();
    }
}
void stop(const char* why) {
    if (!g_on) return;
    g_on = g_want = false;
    ++g_epoch;
    for (Zombie& z : g_z) { dropBlip(z.blip); gone(z.ped); }
    g_z.clear();
    for (Shop& s : g_shops) dropBlip(s.blip);
    g_looting = -1;
    policeBack();
    const Ped me = game::me();
    if (game::exists(me) && !player::state().policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(me, FALSE);
    world::copsBack();
    stormOff();
    night(false);
    ended();
    if (why) util::notify("The zombies are gone: %s. You held out %d min, %d down, %d shops searched", why, int((g_now - g_startedAt) / 60.0), g_kills, g_looted);
}
void start() {
    if (nocat::ported_zworld::on()) { util::notify("Everyone is a zombie already: end Zombie World first"); g_want = false; return; }
    if (!begin("The zombies", stop)) { g_want = false; return; }
    loadShops();
    ++g_epoch;
    g_on = true;
    g_infected = false;
    g_now = g_startedAt = util::now();
    g_nextLightning = g_now + 8.0;
    g_nextInfect = g_nextBlips = g_nextStarve = g_nextStep = g_nextWorld = 0;
    g_kills = g_looted = 0;
    g_hunger = g_thirst = 100.f;
    g_food = g_water = g_bandage = g_ammoBox = 2;
    for (bool& ok : g_modelOk) ok = true;
    for (Shop& s : g_shops) s.lootedAt = -1e9;
    if (g_night) night(true);
    util::notify("The city is lost. Shoot for the head, and search the shops on the map");
}
void toggle() { if (g_want) start(); else stop("you stopped it"); }

std::string key(int button, const char* letter) { return ui::usingPad() ? ui::padButtonName(0x0100) + "+" + ui::padButtonName(button) : std::string(letter); }
void hud() {
    if (!g_showHud || ui::hidden()) return;
    const float x = ui::PX(28.f), w = ui::PX(300.f), row = ui::PY(26.f);
    float y = 0.30f;
    ui::rect(x - ui::PX(10.f), y - ui::PY(12.f), w + ui::PX(20.f), ui::PY(g_needs ? 178.f : 126.f), 0x0B0B10C0u);
    ui::rect(x - ui::PX(10.f), y - ui::PY(12.f), ui::PX(3.f), ui::PY(g_needs ? 178.f : 126.f), g_infected ? 0xFF4D6DFFu : ui::accent());
    auto meter = [&](const char* name, float v, uint32_t c) {
        ui::text(name, x, y, 0.0165f, 0xF2F6FFFFu, 0);
        ui::rect(x + ui::PX(80.f), y - ui::PY(5.f), ui::PX(220.f), ui::PY(10.f), 0xFFFFFF28u);
        ui::rect(x + ui::PX(80.f), y - ui::PY(5.f), ui::PX(220.f) * std::clamp(v / 100.f, 0.f, 1.f), ui::PY(10.f), v > 30.f ? c : 0xFF4D6DFFu);
        y += row;
    };
    if (g_needs) {
        meter("Food", g_hunger, 0xE0A040FFu);
        meter("Water", g_thirst, 0x40A0E0FFu);
    }
    auto line = [&](const std::string& s, uint32_t c) { ui::text(ui::fitText(s, w, 0.0165f), x, y, 0.0165f, c, 0); y += row; };
    line(util::fmt("%s eat %d    %s drink %d", key(0x0004, "1").c_str(), g_food, key(0x4000, "2").c_str(), g_water), 0xF2F6FFFFu);
    line(util::fmt("%s heal %d    %s ammo %d", key(0x0002, "3").c_str(), g_bandage, key(0x8000, "4").c_str(), g_ammoBox), g_infected ? 0xFF4D6DFFu : 0xF2F6FFFFu);
    float d = 0;
    const int i = nearest(&d);
    if (i >= 0) line(d < 25.f && stocked(g_shops[size_t(i)]) ? util::fmt("%s search %s", key(0x0001, "Z").c_str(), g_shops[size_t(i)].name.c_str()) : util::fmt("%s, %.0f m", g_shops[size_t(i)].name.c_str(), d), 0x9AA3B8FFu);
    line(util::fmt("%d near    %d down    %d min", up(), g_kills, int((g_now - g_startedAt) / 60.0)), 0x9AA3B8FFu);
    if (g_looting >= 0) {
        const float done = std::clamp(float(1.0 - (g_lootEnd - g_now) / 3.0), 0.f, 1.f), bw = ui::PX(340.f);
        ui::rect(0.5f - bw / 2, 0.8f, bw, ui::PY(10.f), 0x0B0B10D8u);
        ui::rect(0.5f - bw / 2, 0.8f, bw * done, ui::PY(10.f), ui::accent());
        ui::text("Searching", 0.5f, 0.78f, 0.02f, 0xF2F6FFFFu, 1);
    }
    if (g_now < g_msgUntil) {
        ui::text(g_msg, 0.5f + ui::PX(2.f), 0.86f + ui::PY(2.f), 0.022f, 0x000000B0u, 1);
        ui::text(g_msg, 0.5f, 0.86f, 0.022f, 0xF2F6FFFFu, 1);
    }
}
void keys() {
    useChords(0x0001 | 0x0002 | 0x0004 | 0x4000 | 0x8000);
    if (ui::isOpen() || ui::textInputActive()) return;
    if (padChord(0x0001) || ui::keyPressed('Z')) loot();
    if (padChord(0x0004) || ui::keyPressed('1')) eat();
    if (padChord(0x4000) || ui::keyPressed('2')) drink();
    if (padChord(0x0002) || ui::keyPressed('3')) bandage();
    if (padChord(0x8000) || ui::keyPressed('4')) ammo();
}
void tick(double now) {
    if (!g_on) return;
    const double dt = std::clamp(now - g_now, 0.0, 0.25);
    g_now = now;
    if (teleport::busy() || loading()) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (!alive(me)) return stop("you died");
    keys();
    if (!g_on) return;
    holdCity(me);
    if (g_infected && now >= g_nextInfectDmg) {
        g_nextInfectDmg = now + 4.0;
        PED::APPLY_DAMAGE_TO_PED(me, std::max(2, maxHealth(me) / 35), 0, me, FALSE, 0u);
    }
    if (g_needs) {
        g_hunger = std::max(0.f, g_hunger - float(dt) * 100.f / (D().hungerMin * 60.f));
        g_thirst = std::max(0.f, g_thirst - float(dt) * 100.f / (D().thirstMin * 60.f));
        if ((g_hunger <= 0.f || g_thirst <= 0.f) && now >= g_nextStarve) {
            g_nextStarve = now + 3.0;
            PED::APPLY_DAMAGE_TO_PED(me, std::max(2, maxHealth(me) / 40), 0, me, FALSE, 0u);
            say(g_hunger <= 0.f ? "You're starving. Eat something" : "You're dying of thirst. Drink something");
        }
    }
    if (g_looting >= 0) {
        if (flat(game::coords(me), g_shops[size_t(g_looting)].pos) > 30.f) { g_looting = -1; say("You left the shop"); }
        else if (now >= g_lootEnd) looted();
    }
    if (g_convert && now >= g_nextInfect) { g_nextInfect = now + 2.0; turnNearby(); }
    if (!g_spawnBusy && up() < D().zombies) spawnOne();
    if (now >= g_nextStep) { g_nextStep = now + 0.05; update(); }
    lights();
    if (now >= g_nextBlips) { g_nextBlips = now + 5.0; shopBlips(); }
    hud();
}
int build() {
    const int id = ui::create("Zombies");
    ui::get(id)
        .toggle("Start the Zombies", &g_want, "The people around you turn and more of them come. Shoot for the head. Shops on the map have food, water, bandages and ammo.", toggle)
        .noSave()
        .list("Difficulty", &g_diff, {"Easy", "Normal", "Nightmare"}, "How many there are, how many run, how much a bite hurts and how fast you get hungry.")
        .toggle("People Turn", &g_convert, "The people on foot near you become zombies too.")
        .toggle("Special Zombies", &g_specials, "Green ones blow up beside you, red ones take three times as much, and some are on fire.")
        .toggle("Hunger and Thirst", &g_needs, "Food and water go down with time. At zero they cost you health.")
        .toggle("Always Night", &g_night, "It stays 22:00 while they're here. Your own time comes back after.", [] { if (g_on) night(g_night); })
        .toggle("Blackout and Storm", &g_storm, "The city's far lights go out, with rain and lightning.", [] { if (g_on && !g_storm) stormOff(); })
        .toggle("Survival Panel", &g_showHud, "What you carry, and the buttons for it, on the left of the screen.")
        .action("Search the Shop", "Stay 3 seconds at a shop. The noise can bring them. Menu closed: LB + {Up}, or Z.", loot)
        .action("Eat", "Uses one food. Menu closed: LB + {Left}, or 1.", eat)
        .val([] { return util::fmt("%d", g_food); })
        .action("Drink", "Uses one water. Menu closed: LB + {X}, or 2.", drink)
        .val([] { return util::fmt("%d", g_water); })
        .action("Bandage", "Half your health back, and it ends an infection. Menu closed: LB + {Down}, or 3.", bandage)
        .val([] { return util::fmt("%d", g_bandage); })
        .action("Ammo Box", "Fills up the gun in your hands. Menu closed: LB + {Y}, or 4.", ammo)
        .val([] { return util::fmt("%d", g_ammoBox); })
        .action("Call Them All", "Every zombie near you starts running at you.", [] { if (playing()) { horde(); say("Here they come"); } });
    return id;
}
}  // namespace
bool night22() { return g_savedHour >= 0; }
}  // namespace zombies
bool clockHeld() { return zombies::night22(); }  // for world::clockBack

void off();
void install() {
    util::onPluginUnload([] { off(); lateTick(util::now() + 60); });  // a mode ends before a reload: nothing it made or holds stays behind
    const int id = ui::create("Game Modes");
    ui::get(id).link("Street Races", race::build(), "Drive a route once to record it, then race it against the clock. Your best times are kept.");
    ui::get(id).link("Wave Survival", waves::buildMenu(), "Gangs come for you in waves, with arenas, bosses and a best score.");
    ui::get(id)
        .toggle("Demolition Derby", &derby::g_want, "Gang drivers in a ring around your car ram you and each other. The last one driving wins. Be in a car, somewhere open.", derby::toggle)
        .noSave()
        .integer("Derby Cars", &derby::g_count, 3, 8, 1, "%d", "How many cars come for the next derby.")
        .toggle("Gang Against Police", &battle::g_want, "Two sides shoot it out in front of you until one is gone. Face an open place.", battle::toggle)
        .noSave()
        .integer("Fighters on Each Side", &battle::g_count, 3, 10, 1, "%d", "How many there are on each side of the next battle.");
    ui::get(id).link("Zombies", zombies::build(), "Survive a city of the infected: search shops, eat, drink and shoot for the head.");
    ui::get(id).link("Fist Fights", fists::build(), "Five fighters, one after the other, in a ring of people. Then you defend the title.");
    ported_modes2::install(id);
    const int world = page("World");
    if (world >= 0) ui::get(world).link("Game Modes", id, "Races, a demolition derby, survival, zombies and more. Nothing starts by itself.");
    else util::log("modes: the World page isn't there, so Game Modes has no way in");
}

void tick(double now) {
    readPad();
    watch(now);
    lateTick(now);
    race::tick(now);
    derby::tick(now);
    battle::tick(now);
    waves::tick(now);
    waves::drawHud();
    fists::tick(now);
    zombies::tick(now);
    ported_modes2::tick(now);
}

void off() {
    stopAll(nullptr);
    race::off();
    derby::stop(nullptr);
    battle::stop(nullptr);
    waves::off();
    fists::stop(nullptr);
    zombies::stop(nullptr);
    ported_modes2::off();
    policeBack();
    sidesGone();
}

}  // namespace nocat::ported_modes
