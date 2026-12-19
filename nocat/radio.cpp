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
namespace headphones { bool supported(); bool set(const Ped& me, bool on); bool state(const Ped& me, std::string* what); }  // headphones.cpp
namespace radio {
void tick(double now);
void set(bool on);
void station(int way);
void track();
void off();
void phones(bool wear);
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
bool ask(const Entity& e, int rank, uint32_t station, bool on) {
    if (!game::exists(e) || !game::nativeOk(kAsk)) return false;
    alignas(16) Ask a;
    a.rank = rank;
    a.station = station;
    a.on = a.on2 = on ? 1 : 2;
    return yes(vh::invoke<BOOL>(kAsk, e, &a));
}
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
double g_next = 0, g_since = 0, g_boxNext = 0, g_boxLook = 0;

Vehicle inCar() { const Vehicle v = game::vehicle(); return game::exists(v) ? v : Vehicle{}; }
uint32_t wanted() {
    if (!g_want) g_want = stationOf(game::me());
    if (!g_want) {
        const std::vector<uint32_t> s = stations();
        if (!s.empty()) g_want = s[size_t(GetTickCount()) % s.size()];
    }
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
        if (on && !g_handed) { g_handed = true; g_held = me; ask(me, kWheel, s, true); if (game::nativeOk(kVolume)) vh::invoke<BOOL>(kVolume, me, 1.f, TRUE); return; }
        if (!on && g_handed) { g_handed = false; g_held = Ped{}; }
    }
    if (g_handed) {
        if (const uint32_t t = stationOf(me)) g_want = t;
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
bool ready() { return game::nativeOk(kAsk) && game::nativeOk(kIsOn) && game::nativeOk(kStationOf) && game::nativeOk(kCount) && game::nativeOk(kStationAt); }
}  // namespace

Vehicle box() { return g_box; }

void tick(double now) {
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
            if (const uint32_t s = stationOf(car)) g_want = s;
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
    if (g_handed) { ask(game::me(), kWheel, s, true); return; }
    g_next = g_boxLook = 0;  // the next tick tunes it
}

void track() {
    if (!game::nativeOk(kSkip)) return util::notify("Next Radio Track isn't available in this game build");
    if (!g_on && !inCar().valid()) return util::notify("Get in a vehicle with a radio first, or turn on Radio Anywhere");
    vh::invoke<void>(kSkip);
}

void off() { set(false); }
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
