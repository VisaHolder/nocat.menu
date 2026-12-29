// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Radio Anywhere: the radio on foot, and the station rows in a car too. Where everything comes from: radio-notes.md.
// Read in the game's file (1.0.2.1), not yet seen working in the game.
//
// Every character and every car has a radio of its own. It does what the request with the highest rank asks, and each asker has one
// request. The game's own native for it takes a filled-in form (Ask): rank, station, on or off.
// - The station natives that were tried want the name of a *mix* of stations, not a station. The form takes the station itself.
// - A character's radio has no station until it's given one, so switched on alone it stays silent.
// - The game holds it off (rank 10) without headphones on or on the phone, and rank 8 while a score plays. Asked at rank 20 it plays.
// If it still doesn't play, a hidden car beside you plays it instead.
#include "seh.h"
#include "kerosene.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include "fastmem.h"
namespace nocat {
namespace headphones { bool supported(); bool set(const Ped& me, bool on); bool state(const Ped& me, std::string* what); bool any(const Ped& me); double backAt(); }  // headphones.cpp
namespace radio {
void tick(double now);
void set(bool on);
void station(int way);
void track();
void off();
void phones(bool wear);
void carry(bool on);  // Keep Music Playing
std::string carried();
bool check(std::string* what);
std::string probe();
Vehicle box();
namespace {
constexpr uint64_t kAsk = 0x334FA1E99A0A0520ull, kIsOn = 0x2D6C7D8A73506B74ull, kStationOf = 0x383462BD52AD0E50ull, kVolume = 0x3ABE57D595F9AD3Full,
                   kCount = 0xAF1FE2180E9DF134ull, kStationAt = 0xFB9357464D7135EAull, kSkip = 0x71D163DA92244226ull, kSong = 0x2698153DBC2B0B9Aull,
                   kSongTime = 0x9F04FC8DDB7DC4CAull;
constexpr uint32_t kOffName = 0x077E9145u;  // "OFF"
constexpr int kOurs = 20, kWheel = 4, kLetGo = 0;  // ranks: above all the game's own (10 at most), the radio wheel's, below them all

struct Ask {
    uint64_t unused = 0;
    int32_t rank = 0;
    uint32_t station = 0, mix = 0, genre = 0, list = 0;
    int32_t on = 1, on2 = 1;                // 1 on, 2 off, 0 as it is; the game always sets both alike
    int32_t fadeIn = -1, fadeOut = -1;      // GUESS at what they are; below 0 the game leaves them alone
    uint8_t flags[6] = {1, 0, 0, 1, 1, 1};  // the first five as the game's own empty form; the last: in the game's name, not a script's
    uint8_t rest[14] = {};
};
static_assert(offsetof(Ask, station) == 0x0C && offsetof(Ask, on) == 0x1C && offsetof(Ask, fadeIn) == 0x24 && offsetof(Ask, flags) == 0x2C && sizeof(Ask) == 0x40, "the game's layout");

bool yes(BOOL b) { return (b & 0xFF) != 0; }
bool askAs(const Entity& e, int rank, uint32_t station, int on) {  // on: as in Ask
    if (!game::exists(e) || !game::nativeOk(kAsk)) return false;
    alignas(16) Ask a;
    a.rank = rank;
    a.station = station;
    a.on = a.on2 = on;
    return yes(vh::invoke<BOOL>(kAsk, e, &a));
}
bool ask(const Entity& e, int rank, uint32_t station, bool on) { return askAs(e, rank, station, on ? 1 : 2); }
bool isOn(const Entity& e) { return yes(vh::invoke<BOOL>(kIsOn, e, TRUE)); }
uint32_t stationOf(const Entity& e) { return vh::invoke<uint32_t>(kStationOf, e); }
// Off, and at the lowest rank: whatever the game wants of this radio counts again.
void letGo(const Entity& e) { if (game::exists(e)) ask(e, kLetGo, stationOf(e), false); }

std::vector<uint32_t> stations() {
    std::vector<uint32_t> s;
    const int n = std::clamp(vh::invoke<int>(kCount), 0, 100);
    for (int i = 0; i < n; ++i) {
        const uint32_t name = vh::invoke<uint32_t>(kStationAt, i);
        if (name && name != kOffName) s.push_back(name);
    }
    return s;
}
uint32_t nextTo(uint32_t from, int way) {
    const std::vector<uint32_t> s = stations();
    if (s.empty()) return 0;
    const int n = int(s.size()), at = int(std::find(s.begin(), s.end(), from) - s.begin());
    if (at == n) return way < 0 ? s.back() : s.front();
    return s[size_t((at + way % n + n) % n)];
}

// ---- what the character's radio is really doing ----
// 0 nothing, 1 starting, 2 playing, 3 the noise between two stations, 4 on hold, 5 stopping; -1 can't be read
template <typename T> bool get(uint64_t at, T* out) { return at >= 0x10000 && memRead(reinterpret_cast<const void*>(at), out, sizeof(T)); }
int stateOf() {
    static const uint64_t base = getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uint64_t>(getGameBase()) : 0;
    uint64_t audio = 0, me = 0, part = 0, key = 0, table = 0;
    uint32_t groups = 0;
    if (!base || !get(base + 0xAB5CDF8, &audio) || !get(base + 0xAB56E38, &me) || !get(me + 0x20, &part) || !get(part + 0x60, &key) || !key) return -1;
    if (!get(audio + 0xFA0, &groups) || !get(audio + 0xFA8, &table) || groups > 64) return -1;
    for (uint32_t g = 0; g < groups; ++g) {  // a table of (who, radio), 16 to a group, each with a byte that's 0x80 or above when free
        struct { uint8_t used[16]; uint64_t pair[16][2]; } group;
        if (!get(table + g * 0x110ull, &group)) return -1;
        for (int i = 0; i < 16; ++i) {
            if (group.used[i] & 0x80 || group.pair[i][0] != key) continue;
            uint64_t kind = 0;
            int32_t state = -1;
            if (!get(group.pair[i][1], &kind) || kind != base + 0x61D9010 || !get(group.pair[i][1] + 0x38C, &state)) return -1;
            return state >= 0 && state <= 5 ? state : -1;
        }
    }
    return -1;
}
const char* stateName(int s) {
    static const char* const k[] = {"silent", "starting", "PLAYING", "between stations", "on hold", "stopping"};
    return s >= 0 && s <= 5 ? k[s] : "state unknown";
}

bool g_on = false, g_works = false, g_failed = false, g_said = false, g_orphan = false;
std::atomic<bool> g_probing{false}, g_making{false};
std::atomic<int> g_boxAsk{0};
Ped g_held, g_freed;        // whose radio is held on; who was last let go after being lost while held
uint32_t g_want = 0;        // the station
bool g_wear = true, g_unwear = false, g_handed = false;  // headphones: put them on; take them off again; the game's own buttons rule the radio
double g_phonesNext = 0;
bool g_heard = false;       // with headphones on: it has really played, so from then on the game's own buttons rule
int g_rank = kWheel, g_asks = 0;  // the rank that is asked at then, and how often
double g_handAt = 0, g_askNext = 0;
double g_next = 0, g_since = 0, g_boxNext = 0, g_boxLook = 0;

Vehicle inCar() { const Vehicle v = game::vehicle(); return game::exists(v) ? v : Vehicle{}; }
constexpr uint32_t kOnDemand = 0x48548C26u;  // runs on the headphones only, and silent with nothing picked for it
bool real(uint32_t s) { return s && s != kOffName; }  // "OFF" is a station's name too: asked for that, a radio is on and silent
uint32_t anyStation(uint32_t but) {  // one of the game's, not BUT
    std::vector<uint32_t> s = stations();
    s.erase(std::remove_if(s.begin(), s.end(), [&](uint32_t x) { return x == but || x == kOnDemand; }), s.end());
    return s.empty() ? 0 : s[size_t(GetTickCount() / 16) % s.size()];
}
uint32_t wanted() {
    if (!real(g_want)) g_want = stationOf(game::me());
    if (!real(g_want)) g_want = anyStation(0);
    return g_want;
}
void handsOff() {
    g_handed = false;
    if (!g_held.valid()) return;
    if (game::exists(g_held)) letGo(g_held);
    else { g_orphan = true; g_freed = Ped{}; }  // a character who left the world: let go when you're them again
    g_held = Ped{};
}

// ---- the hidden car ----
Vehicle g_box;
void boxGone() {
    ++g_boxAsk;
    if (!g_box.valid()) return;
    if (!game::exists(g_box) || game::deleteEntity(g_box)) g_box = Vehicle{};
}
bool makeBox(Vehicle* out) {  // waits
    Vehicle v;
    bool ok = false;
    for (const char* name : {"blista2", "banshee"}) {
        const uint64_t key = util::modelKey(name);
        const Vector3 c = game::coords(game::me());
        ok = game::modelIsVehicle(key) && game::loadModel(key, 6000) && game::createVehicle(key, game::vec(c.x, c.y, c.z - 25.f), 0.f, &v) && game::exists(v);
        game::releaseModel(key);
        if (ok) break;
    }
    if (!ok) return false;
    ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
    ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
    VEHICLE::SET_VEHICLE_DOORS_LOCKED(v, 2);
    VEHICLE::SET_VEHICLE_CAN_BE_TARGETTED(v, FALSE);
    VEHICLE::SET_VEHICLE_CAN_BE_USED_BY_FLEEING_PEDS(v, FALSE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    *out = v;
    return true;
}
void boxPlay(const Vehicle& v, uint32_t station) {
    ask(v, kOurs, station, true);
    if (game::nativeOk(kVolume)) vh::invoke<BOOL>(kVolume, v, 1.f, TRUE);
}
void boxFollow(const Vehicle& v) {  // a step behind you
    const Vector3 p = game::offset(game::me(), 0.f, -1.5f, 0.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v, p, FALSE, FALSE, FALSE, -1.f);
}
void boxTick(double now) {
    if (!game::exists(g_box)) {
        g_box = Vehicle{};
        if (g_making || now < g_boxNext) return;
        g_boxNext = now + 10.0;
        const int mine = ++g_boxAsk;
        g_making = true;
        g_making = jobs::post("Setting up the radio", [mine] {
            Vehicle v;
            const bool ok = makeBox(&v);
            if (ok && mine == g_boxAsk) { g_box = v; g_boxLook = 0; }
            else if (ok) game::deleteEntity(v);
            g_making = false;
        });
        return;
    }
    boxFollow(g_box);
    if (now < g_boxLook) return;
    g_boxLook = now + 1.0;
    if (!isOn(g_box) || stationOf(g_box) != wanted()) boxPlay(g_box, wanted());
}

// ---- on foot ----
void footTick(double now, const Ped& me) {
    const uint32_t s = wanted();
    if (!s) return;
    // With headphones on, the game shows its own radio buttons on foot. They ask at rank 4, so ours does too, once, and then follows them.
    if (g_wear && headphones::supported() && now >= g_phonesNext) {
        g_phonesNext = now + 0.5;
        headphones::set(me, true);
        g_unwear = true;
        const bool on = headphones::state(me, nullptr);
        if (on && !g_handed) { g_handed = true; g_heard = false; g_rank = kWheel; g_asks = 0; g_handAt = now; g_askNext = 0; g_held = me; }
        if (!on && g_handed) { g_handed = false; g_held = Ped{}; }
    }
    if (g_handed) {
        const int state = stateOf();
        if (!g_heard && g_asks && isOn(me) && (state == 2 || (state < 0 && now - g_handAt > 2.0))) {
            g_heard = true;
            util::log("radio: on foot: playing station %08X after %.1f s, asked %d times, rank %d", stationOf(me), now - g_handAt, g_asks, g_rank);
        }
        if (g_heard) { if (const uint32_t t = stationOf(me); real(t)) g_want = t; return; }
        // Not yet: asked again until it does. After 3 s above the game's own reasons to keep it off, after 6 s for another station too.
        if (now < g_askNext) return;
        g_askNext = now + 0.6;
        const double t = now - g_handAt;
        if (t > 11.0) {
            std::string h;
            headphones::state(me, &h);
            util::log("radio: on foot with headphones it doesn't play (%s, %s, station %08X, wanted %08X; %s): a hidden car does it", isOn(me) ? "on" : "off", stateName(state), stationOf(me), s, h.c_str());
            handsOff();
            g_failed = true;
            return;
        }
        if (t > 3.0) g_rank = kOurs;
        if (t > 6.0 && g_asks % 4 == 0) if (const uint32_t other = anyStation(g_want)) g_want = other;
        ++g_asks;
        ask(me, g_rank, g_want, true);
        if (game::nativeOk(kVolume)) vh::invoke<BOOL>(kVolume, me, 1.f, TRUE);
        return;
    }
    if (!g_held.valid()) g_since = now;
    if (!g_held.valid() || !isOn(me) || stationOf(me) != s) {
        g_held = me;
        ask(me, kOurs, s, true);
        if (game::nativeOk(kVolume)) vh::invoke<BOOL>(kVolume, me, 1.f, TRUE);
    } else {
        const int state = stateOf();
        if (state == 2 || state == 3 || (state < 0 && now - g_since > 2.0)) g_works = true;
    }
    if (g_works || now - g_since < 15.0) return;
    util::log("radio: yours doesn't play (%s, %s, station %08X, wanted %08X): a hidden car does it", isOn(me) ? "on" : "off", stateName(stateOf()), stationOf(me), s);
    handsOff();
    g_failed = true;
}
// ---- Keep Music Playing: from the headphones into the car, and back ----
// NoAnnoy-Game-Tweaks (seamless-radio), ShaneMain, 2c440d7 and a3f7b5e (MIT), on this file's own requests. A car and the headphones play the same
// station of the game's, so it goes on where the song was. Radio Anywhere already brings the car's station out with you.
bool g_carry = false;
constexpr uint64_t kUsing = 0xE5D157829F6B52FEull, kEngine = 0xD33613CFE552CF8Aull, kTurnOff = 0xE762788D92177600ull;
constexpr double kFresh = 4.0, kGiveUp = 15.0, kRetry = 0.25, kSettled = 2.0, kSwitchedOff = 1.5, kResume = 60.0;
struct Heard { uint32_t station = 0; double at = -99; };
enum To { kNowhere, kToCar, kToEars };
struct Carry {
    Ped ped;
    Heard ears, car, stopped;  // stopped: what played when the headphones went off your head
    bool used = false, sat = false, phones = false;
    To to = kNowhere;
    uint32_t want = 0;
    double since = 0, next = 0, good = -1, both = -1, look = 0, tick = 0;
    int over = 0;
} g_c;
void carryBegin(To to, const Heard& what, double now) {
    g_c.to = kNowhere;
    if (!what.station || what.station == kOnDemand || now - what.at > kFresh) return;
    g_c.to = to;
    g_c.want = what.station;
    g_c.since = now;
    g_c.next = 0;
    g_c.good = -1;
}
void carryWork(const Entity& e, bool mayPlay, double now) {
    if (now - g_c.since > kGiveUp) {
        util::log("radio: %s didn't take station %08X over: left as it is", g_c.to == kToCar ? "the car" : "the headphones", g_c.want);
        g_c.to = kNowhere;
        return;
    }
    const bool right = stationOf(e) == g_c.want, on = isOn(e);
    if (right && on) {
        if (g_c.good < 0 || !mayPlay) g_c.good = now;
        if (now - g_c.good >= kSettled) { g_c.to = kNowhere; ++g_c.over; }
        return;
    }
    if (g_c.good >= 0 && mayPlay && on) { g_c.to = kNowhere; return; }  // it played, and now another one does: your choice
    g_c.good = -1;
    if (now < g_c.next) return;
    g_c.next = now + kRetry;
    askAs(e, kWheel, g_c.want, mayPlay ? 1 : 0);
}
void carryTick(double now) {
    if (now < g_c.tick && g_c.tick - now < 1.0) return;
    g_c.tick = now + 0.1;
    const Ped me = game::me();
    if (!game::exists(me) || yes(ENTITY::IS_ENTITY_DEAD(me)) || yes(vh::invoke<BOOL>(0x5729033625EDA6F2ull)) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) { g_c = Carry{}; return; }  // the story has the radio
    if (g_c.ped != me) { g_c = Carry{}; g_c.ped = me; g_c.tick = now + 0.1; }
    const Vehicle car = vh::invoke<Vehicle>(kUsing, me, FALSE);  // from the moment the door opens
    const bool used = game::exists(car), sat = used && yes(PED::IS_PED_SITTING_IN_ANY_VEHICLE(me));
    const bool has = sat && yes(AUDIO::DOES_PLAYER_VEH_HAVE_RADIO());
    const bool running = has && (yes(vh::invoke<BOOL>(kEngine, car)) || isOn(car));
    if (now >= g_c.look) { g_c.look = now + 0.5; const bool had = std::exchange(g_c.phones, headphones::any(me));
        if (had && !g_c.phones) g_c.stopped = !used && now - g_c.ears.at <= kSwitchedOff + 0.5 ? g_c.ears : Heard{};
        else if (!had && g_c.phones) {  // Headphones Back On: and the music with them
            if (!used && !g_on && g_c.to == kNowhere && now - headphones::backAt() < 2.0 && now - g_c.stopped.at <= kResume) { g_c.stopped.at = now; carryBegin(kToEars, g_c.stopped, now); }
            g_c.stopped = {};
        }
    }
    if (used) g_c.stopped = {};

    if (!used && g_c.to != kToEars) {  // what plays, kept fresh for the moment it changes hands
        const uint32_t s = g_on && g_failed ? g_want : isOn(me) ? stationOf(me) : 0;
        if (s && s != kOffName) g_c.ears = {s, now};
        else if (now - g_c.ears.at > kSwitchedOff) g_c.ears = {};
    }
    if (has && g_c.to != kToCar) {
        const uint32_t s = isOn(car) ? stationOf(car) : 0;
        if (s && s != kOffName) g_c.car = {s, now};
        else if (now - g_c.car.at > kSwitchedOff) g_c.car = {};
    }
    if (used && !g_c.used) { carryBegin(kToCar, g_c.ears, now); g_c.ears = {}; }
    if (!sat && g_c.sat) {
        g_c.to = kNowhere;
        if (!g_on) carryBegin(kToEars, g_c.car, now);
        g_c.car = {};
    }
    if (!used && g_c.to == kToCar) g_c.to = kNowhere;
    g_c.used = used;
    g_c.sat = sat;

    if (g_c.to == kToCar && sat) {
        if (!has) g_c.to = kNowhere;  // a bicycle: the headphones just play on
        else {
            if (!running) g_c.since = now;  // they play on for as long as the engine takes
            carryWork(car, running, now);
        }
    } else if (g_c.to == kToEars) {
        if (g_c.phones) carryWork(me, true, now);
        else if (now - g_c.since > kGiveUp) g_c.to = kNowhere;
    }
    // Both at once: the game ends the headphones' part by itself, normally.
    if (g_c.to == kNowhere && running && isOn(car) && isOn(me) && stationOf(me) != kOnDemand) {
        if (g_c.both < 0) g_c.both = now;
        else if (now - g_c.both > 0.3 && game::nativeOk(kTurnOff)) { vh::invoke<BOOL>(kTurnOff, me, TRUE); g_c.both = -1; }
    } else g_c.both = -1;
}
bool ready() { return game::nativeOk(kAsk) && game::nativeOk(kIsOn) && game::nativeOk(kStationOf) && game::nativeOk(kCount) && game::nativeOk(kStationAt); }
}  // namespace

Vehicle box() { return g_box; }

void carry(bool on) {
    if (on == g_carry) return;
    g_carry = on && ready() && game::nativeOk(kUsing) && game::nativeOk(kEngine);
    g_c = Carry{};
}
std::string carried() {
    return util::fmt("%s, station %08X, headphones %08X, car %08X, handed over %d times", g_c.to == kToCar ? "going to the car" : g_c.to == kToEars ? "going to the headphones" : "nothing under way", g_c.want, g_c.ears.station, g_c.car.station, g_c.over);
}

void tick(double now) {
    if (g_carry && !g_probing) carryTick(now);
    if (!g_on && !g_held.valid() && !g_box.valid() && !g_orphan && !g_unwear) return;
    if (g_probing || now < g_next) return;
    g_next = now + 0.2;
    const Ped me = game::me();
    const bool here = game::exists(me) && !yes(ENTITY::IS_ENTITY_DEAD(me));
    const Vehicle car = here ? inCar() : Vehicle{};
    if (g_unwear && here && (!g_on || !g_wear) && now >= g_phonesNext) {  // off again, a few tries
        g_phonesNext = now + 0.3;
        if (headphones::set(me, false)) g_unwear = false;
        if (g_handed) handsOff();
    }
    if (!g_on || !here || car.valid()) {
        handsOff();
        boxGone();
        if (g_on && car.valid()) {  // the car's own radio plays; its station comes along when you get out
            if (const uint32_t s = stationOf(car); real(s) && isOn(car)) g_want = s;
        }
        if (!g_on && g_orphan && here && !(g_freed == me)) { letGo(me); g_freed = me; }
        return;
    }
    if (g_held.valid() && !(g_held == me)) handsOff();  // you're someone else now
    if (g_failed) boxTick(now);
    else footTick(now, me);
}

void set(bool on) {
    if (on && !ready()) {
        if (!g_said) util::notify("Radio Anywhere isn't available in this game build");
        g_said = true;
        g_on = false;
        return;
    }
    if (on == g_on) return;
    g_on = on;
    util::log("radio: Radio Anywhere %s", on ? "on" : "off");
    g_works = g_failed = false;
    g_next = g_boxNext = 0;
    if (on) g_orphan = false;
    else { handsOff(); boxGone(); }
}

void station(int way) {
    if (!ready()) return util::notify("Next Station isn't available in this game build");
    if (!way) way = 1;
    const Vehicle car = inCar();
    if (car.valid()) {
        if (!yes(AUDIO::DOES_PLAYER_VEH_HAVE_RADIO())) return util::notify("This one has no radio");
        const uint32_t s = nextTo(stationOf(car), way);
        if (!s || !ask(car, kWheel, s, true)) return util::notify("The game didn't take it");
        g_want = s;
        return;
    }
    if (!g_on) return util::notify("Get in a vehicle with a radio first, or turn on Radio Anywhere");
    const uint32_t s = nextTo(wanted(), way);
    if (!s) return util::notify("The game names no stations right now");
    g_want = s;
    if (g_handed) { ask(game::me(), g_rank, s, true); return; }
    g_next = g_boxLook = 0;  // the next tick tunes it
}

void track() {
    if (!game::nativeOk(kSkip)) return util::notify("Next Radio Track isn't available in this game build");
    if (!g_on && !inCar().valid()) return util::notify("Get in a vehicle with a radio first, or turn on Radio Anywhere");
    vh::invoke<void>(kSkip);
}

void off() { set(false); carry(false); }
void phones(bool wear) { g_wear = wear; }

// What the game says about the radio you should be hearing.
namespace {
std::string says(const Entity& e) {
    const uint32_t s = stationOf(e);
    const std::vector<uint32_t> all = stations();
    const auto at = std::find(all.begin(), all.end(), s);
    std::string out = util::fmt("%s, station %08X (%d of %d)", isOn(e) ? "on" : "off", s, at == all.end() ? 0 : int(at - all.begin()) + 1, int(all.size()));
    if (game::nativeOk(kSong)) out += util::fmt(", song %08X", unsigned(vh::invoke<int>(kSong, e)));
    if (s && game::nativeOk(kSongTime)) out += util::fmt(" at %.0f s", double(vh::invoke<float>(kSongTime, s)));
    return out;
}
}  // namespace
bool check(std::string* what) {
    const Ped me = game::me();
    if (!what || !ready() || !game::exists(me)) return false;
    const Vehicle car = inCar();
    if (car.valid()) *what = "the car's radio " + says(car);
    else if (game::exists(g_box)) *what = "the hidden car's radio " + says(g_box);
    else {
        std::string h;
        headphones::state(me, &h);
        *what = "your radio " + says(me) + ", " + stateName(stateOf()) + (g_handed ? ", with the game's own buttons; " : "; ") + h;
    }
    return true;
}

// One run in the game, on foot, about 35 seconds; waits, so only from a job or the lab. Each line is logged as it comes.
std::string probe() {
    const Ped me = game::me();
    if (!ready()) return "radio: a native is missing";
    if (!game::exists(me) || inCar().valid()) return "radio: be on foot";
    if (g_probing.exchange(true)) return "radio: already running";
    std::string all;
    const auto line = [&](const char* step, const Entity& e, bool yours) {
        const std::string l = util::fmt("radio: %s: ", step) + (game::exists(e) ? says(e) + (yours ? std::string(", ") + stateName(stateOf()) : std::string()) : std::string("gone"));
        util::log("%s", l.c_str());
        all += l + "\n";
    };
    const std::vector<uint32_t> s = stations();
    const uint32_t one = s.empty() ? 0 : s[std::min<size_t>(1, s.size() - 1)], two = s.empty() ? 0 : s.back();
    handsOff();
    line("before", me, true);
    ask(me, 8, one, true);  // as a script of the game's would: off again here means the headphones rule holds
    WAIT(3000);
    line("rank 8", me, true);
    ask(me, kOurs, one, true);
    WAIT(4000);
    line("rank 20", me, true);
    ask(me, kOurs, two, true);
    WAIT(4000);
    line("another station", me, true);
    vh::invoke<void>(kSkip);
    WAIT(3000);
    line("next track", me, true);
    vh::invoke<BOOL>(kVolume, me, 1.f, TRUE);
    WAIT(2000);
    line("volume 1 (louder?)", me, true);
    letGo(me);
    WAIT(2000);
    line("let go (should be off)", me, true);
    Vehicle v;
    if (makeBox(&v)) {
        boxFollow(v);
        boxPlay(v, one);
        WAIT(4000);
        line("hidden car", v, false);
        boxPlay(v, two);
        WAIT(3000);
        line("hidden car, another station", v, false);
        VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, TRUE);
        WAIT(3000);
        line("hidden car, engine off", v, false);
        game::deleteEntity(v);
        line("hidden car after", v, false);
    } else all += "radio: the hidden car wasn't made\n";
    g_probing = false;
    return all;
}
}  // namespace radio
}  // namespace nocat
