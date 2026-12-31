// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// Visions & Screen (night and heat vision, HUD, cutscenes, water level, interiors) and Radio, Plate & Magnet.
// Where each native and address comes from: vision-notes.md. All of it was read in the game's file, none of it seen in the game.
// Anything written into the game's memory: only on 1.0.2.1, only where what's there looks right first, and put back when off.
#include "seh.h"
#include "kerosene.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include "fastmem.h"
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp
namespace nocat::radio { void phones(bool wear); void tick(double now); void set(bool on); void station(int way); void track(); void off(); bool check(std::string* what); std::string probe(); }  // radio.cpp
namespace nocat {
namespace extrasn {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
constexpr uint64_t  kWater = 0x0E6AB09603F21411ull, kWaterHeight = 0x5D9D3FC0230C96F5ull, kCutscene = 0x5729033625EDA6F2ull,
                   kPress = 0x045C4FA1175DA798ull, kPressed = 0x6A8DA5B50C5DE432ull, kPhoneOut = 0x7D0DA88AD501AD08ull,
                   kSkipTrack = 0x71D163DA92244226ull, kRadioOff = 0xCCF4C8D984F88D22ull, kRadioOn = 0x5F757FE3CEA9DC72ull,
                   kRadioIsOn = 0x5B3F2FC4B516FABCull, kStation = 0x3F95236C1750883Bull, kStations = 0xAF1FE2180E9DF134ull,
                   kTune = 0xBB4785FF35F169D8ull, kSong = 0x2698153DBC2B0B9Aull, kFromEntity = 0xA89B909E4BE89767ull,
                   kFromFloor = 0xDE705969AFAB2E5Aull, kReady = 0x2BA240376BEA9F2Dull, kPin = 0x4097FE9742C2CC15ull,
                   kUnpin = 0x7EB09FAAF802E5F4ull, kGround = 0x9CE61954D5D63565ull;
bool need(uint64_t native, const char* what) {
    if (game::nativeOk(native)) return true;
    util::notify("%s isn't available in this game build", what);
    return false;
}

// ---- the game's memory ----
uint64_t base() {  // 0 on any other version of the game
    static const uint64_t b = getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uint64_t>(getGameBase()) : 0;
    return b;
}
template <typename T> bool get(uint64_t at, T* out) { return at >= 0x10000 && memRead(reinterpret_cast<const void*>(at), out, sizeof(T)); }
template <typename T> bool put(uint64_t at, const T& v) { return at >= 0x10000 && memWrite(reinterpret_cast<void*>(at), &v, sizeof(T)); }

// ---- night and heat vision ----

// ---- minimap ----
// Your own setting for it, as the pause menu keeps it (seen in game): +330 is which one (0 and 1 the usual one, 2 none), +33C the bigger one.
// Yours is put back when it's switched off here.
bool g_noMap = false, g_bigMap = false, g_mapHeld = false, g_bigHeld = false;
uint32_t g_mapWas = 1, g_bigWas = 0;
double g_mapNext = 0;
uint64_t displaySettings() {
    uint64_t holder = 0, obj = 0, vt = 0, fn = 0, r = 0;
    if (!base() || !get(base() + 0xAAD3CE0, &holder) || !holder || !get(holder + 8, &obj) || !obj || !get(obj, &vt) || !vt || !get(vt + 0x48, &fn) || fn < base()) return 0;
    NC_TRY { r = reinterpret_cast<uint64_t (*)(uint64_t)>(fn)(obj); } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { r = 0; }
    return r;
}
void keep(uint64_t at, bool want, uint32_t value, uint32_t most, bool& held, uint32_t& was) {
    uint32_t now = 0;
    if (!get(at, &now) || now > most) return;
    if (want) {
        if (!held) { was = now; held = true; }
        if (now != value) put(at, value);
    } else if (held) {
        put(at, was);
        held = false;
    }
}
void mapTick(double now) {
    if (now < g_mapNext) return;
    g_mapNext = now + 0.5;
    const uint64_t s = displaySettings();
    if (!s) return;
    keep(s + 0x330, g_noMap, 2, 5, g_mapHeld, g_mapWas);
    keep(s + 0x33C, g_bigMap, 1, 1, g_bigHeld, g_bigWas);
}

// ---- the whole HUD ----
// The game draws its interface in one or two layers and can put each one away: a byte asks, a count of 2 pictures later the layer
// is neither drawn nor moved on. That is the game's own switch, set here for every layer. Menus, phone and prompts are in there
// too, and the pause menu stops this menu's frames. So a small watcher brings it all back the moment those frames stop.
struct Layer { uint8_t count, asked, just, away; };
bool g_noHud = false;
std::mutex g_hudLock;
uint64_t g_layers[2] = {};  // the ones put away here
int g_layerCount = 0;
std::atomic<uint64_t> g_beat{0};
std::atomic<bool> g_hudWant{false}, g_watching{false};
constexpr uint64_t kLayers = 0x74572F8, kLayerTotal = 0x7457308, kLayerAsk = 0x19AA7;  // a Layer is at kLayerAsk
int layers(uint64_t* out) {  // at most 2: there's no room for more between the list and its total
    int n = 0, good = 0;
    uint64_t p[2] = {};
    if (!base() || !get(base() + kLayerTotal, &n) || n < 1 || n > 2 || !get(base() + kLayers, &p)) return 0;
    for (int i = 0; i < n; ++i) {
        uint32_t state = 0;
        Layer l{};
        if (!p[i] || (p[i] & 7) || !get(p[i] + 8, &state) || state < 3 || state > 0xFFFF) continue;  // below 3 the game skips it too
        if (!get(p[i] + kLayerAsk, &l) || l.asked > 1 || l.just > 1 || l.away > 1) continue;
        out[good++] = p[i];
    }
    return good;
}
void hudBack() {  // any thread
    std::lock_guard<std::mutex> hold(g_hudLock);
    if (!g_layerCount) return;
    uint64_t all[2];
    const int n = layers(all);
    for (int i = 0; i < g_layerCount; ++i)
        if (std::find(all, all + n, g_layers[i]) != all + n) {  // one that's gone isn't touched
            put(g_layers[i] + kLayerAsk + 1, uint8_t(0));
            put(g_layers[i] + kLayerAsk + 3, uint8_t(0));
        }
    g_layerCount = 0;
}
DWORD WINAPI watcher(void* self) {  // keeps this file loaded until it ends, a moment after the frames do
    while (g_hudWant.load() && GetTickCount64() - g_beat.load() < 300 && !(GetAsyncKeyState(VK_ESCAPE) & 0x8000)) Sleep(30);
    hudBack();
    g_watching = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
}
bool watch() {
    if (g_watching.load()) return true;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&watcher), &self)) return false;
    g_watching = true;
    if (HANDLE h = CreateThread(nullptr, 0, watcher, self, 0, nullptr)) { CloseHandle(h); return true; }
    g_watching = false;
    FreeLibrary(self);
    return false;
}
double g_showUntil = 0;
void hudTick(double now) {
    if (!g_noHud) {
        if (g_hudWant.exchange(false)) hudBack();
        return;
    }
    util::Pad pad;
    bool show = ui::keyDown(VK_ESCAPE) || (util::padState(&pad) && (pad.buttons & 0x0030));  // Start, Back
    if (!show && game::nativeOk(kPressed))
        for (const char* c : {"INPUT_PHONE", "INPUT_OPEN_WHEEL_MENU", "INPUT_CHARACTER_WHEEL", "INPUT_REVEAL_HUD", "INPUT_MAP"})
            show = show || yes(vh::invoke<BOOL>(kPressed, 0, util::joaat(c)));
    if (!show && game::nativeOk(kPhoneOut)) show = yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE));
    if (show) g_showUntil = now + 1.5;
    if (now < g_showUntil) {
        if (g_hudWant.exchange(false)) hudBack();
        return;
    }
    g_beat = GetTickCount64();
    g_hudWant = true;
    if (!watch()) return;  // never without the watcher
    std::lock_guard<std::mutex> hold(g_hudLock);
    uint64_t all[2];
    const int n = layers(all);
    for (int i = 0; i < n; ++i) {
        Layer l{};
        if (!get(all[i] + kLayerAsk, &l) || l.asked || l.away) continue;
        if (g_layerCount >= 2 || !put(all[i] + kLayerAsk, uint16_t(0x0102))) continue;  // as the game writes it: asked, in 2 pictures
        g_layers[g_layerCount++] = all[i];
    }
}

// ---- cutscenes ----
bool g_skipAll = false, g_scene = false;
double g_skipFrom = 0, g_skipUntil = 0, g_sceneLook = 0;
bool cutscene() { return yes(vh::invoke<BOOL>(kCutscene)); }
void skip() {
    if (!need(kCutscene, "Skip Cutscene") || !need(kPress, "Skip Cutscene")) return;
    if (!cutscene()) return util::notify("No cutscene is playing");
    g_skipFrom = util::now();
    g_skipUntil = g_skipFrom + 6.0;
}
void skipTick(double now) {
    if (now >= g_sceneLook) {
        g_sceneLook = now + 0.1;
        g_scene = cutscene();
        if (!g_scene) g_skipUntil = 0;
        else if (g_skipAll && now >= g_skipUntil) { g_skipFrom = now + 0.5; g_skipUntil = now + 6.5; }
    }
    const double t = now - g_skipFrom;
    if (!g_scene || now >= g_skipUntil || t < 0) return;
    if (t < 0.15 || t > 0.5) PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, util::joaat("INPUT_SKIP_CUTSCENE"), 1.f);  // a tap, then held: either way of asking
}

// ---- water level ----
float g_water = 0, g_waterAt = 0, g_waterSent = 0;
double g_waterLast = 0, g_waterNext = 0;
void waterTick(double now) {
    const float step = 6.f * float(std::clamp(now - g_waterLast, 0.0, 0.1));  // it rises and falls 6 m a second
    g_waterLast = now;
    g_waterAt += std::clamp(g_water - g_waterAt, -step, step);
    if (g_waterAt == g_waterSent && now < g_waterNext) return;
    g_waterNext = now + 1.0;
    vh::invoke<void>(kWater, g_waterAt);
    g_waterSent = g_waterAt;
}
void waterBack() {
    if (g_waterSent != 0.f) vh::invoke<void>(kWater, 0.f);
    g_water = g_waterAt = g_waterSent = 0.f;
}

// ---- interiors ----
struct Room { int id; Vector3 at; float away; };
struct Pool { uint64_t data; uint32_t stride, room; uint64_t more[3], flags; uint32_t mask, pad; };  // where the interior natives look
std::vector<Room> rooms(float within, size_t most) {  // the interiors the game has in its list, nearest first
    std::vector<Room> out;
    uint64_t at = 0;
    Pool p{};
    if (!base() || !get(base() + 0x9E576C8, &at) || !get(at, &p)) return out;
    if (p.data < 0x10000 || p.flags < 0x10000 || !p.mask || p.stride < 0x138 || p.stride > 0x4000 || !p.room || p.room > 65536) return out;
    std::vector<uint32_t> f(p.room);
    if (!memRead(reinterpret_cast<const void*>(p.flags), f.data(), f.size() * 4)) return out;
    const Vector3 me = game::coords(game::me());
    for (uint32_t i = 0; i < p.room; ++i) {
        float v[4];
        if ((f[i] & p.mask) != p.mask || !get(p.data + uint64_t(i) * p.stride + 0x20, &v)) continue;
        if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]) || (v[0] == 0.f && v[1] == 0.f)) continue;
        Room r{int(i << 8 | ((f[i] >> 24) & 0x7F)), game::vec(v[0], v[1], v[2]), 0.f};
        r.away = game::dist(r.at, me);
        if (r.id > 0 && r.away <= within) out.push_back(r);
    }
    std::sort(out.begin(), out.end(), [](const Room& a, const Room& b) { return a.away < b.away; });
    if (out.size() > most) out.resize(most);
    return out;
}
Vector3 g_outside{};
bool g_wasOutside = false;
int g_pinned = 0;
std::atomic<bool> g_going{false}, g_stopGoing{false};
int insideOf() { return INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()); }
void unpin() {
    if (g_pinned) INTERIOR::UNPIN_INTERIOR(g_pinned);
    g_pinned = 0;
}
void letGo(const Ped& me) {
    if (game::exists(me) && !noclip::active()) ENTITY::FREEZE_ENTITY_POSITION(me, me == game::me() && player::state().freeze ? TRUE : FALSE);
}
bool floorUnder(const Vector3& from, float* z) {  // game::groundZ starts at the sky, so it would find the roof
    alignas(16) float found[4] = {}, normal[4] = {};
    if (!yes(MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(from, reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)))) return false;
    *z = found[0];
    return std::isfinite(*z) && *z <= from.z && from.z - *z < 6.f;
}
bool spotIn(const Room& r, Vector3* out) {  // a floor the game itself says belongs to that interior
    for (float side : {0.f, 1.5f, 3.f, 5.f})
        for (int k = 0; k < (side > 0.f ? 8 : 1); ++k)
            for (float up : {1.5f, 3.5f, 0.3f}) {
                const float a = 0.7853982f * float(k);
                const Vector3 p = game::vec(r.at.x + std::cos(a) * side, r.at.y + std::sin(a) * side, r.at.z + up);
                float z = 0.f;
                if (!floorUnder(p, &z) || INTERIOR::GET_INTERIOR_FROM_COLLISION(game::vec(p.x, p.y, z + 0.5f)) == 0) continue;  // any indoor floor: several share a building
                *out = game::vec(p.x, p.y, z + 1.f);
                return true;
            }
    return false;
}
bool canGo() {
    const Ped me = game::me();
    if (g_going.load()) { util::notify("One moment"); return false; }
    if (!game::exists(me) || yes(ENTITY::IS_ENTITY_DEAD(me)) || noclip::active() || freecam::active() || spooner::active()) { util::notify("Not right now"); return false; }
    if (!yes(PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE))) return true;
    util::notify("Get out of the vehicle first");
    return false;
}
bool walkIn(const Room& r, const Ped& me, double most) {  // worker fiber: it waits
    unpin();
    INTERIOR::PIN_INTERIOR_IN_MEMORY(r.id);
    g_pinned = r.id;
    Vector3 spot{};
    bool found = false;
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    const double start = util::now();
    while (!g_stopGoing.load() && util::now() - start < most && game::exists(me) && !yes(ENTITY::IS_ENTITY_DEAD(me))) {
        game::teleport(me, game::vec(r.at.x, r.at.y, r.at.z + 1.f));
        STREAMING::REQUEST_COLLISION_AT_COORD(r.at);
        if (util::now() - start > 0.7 && yes(INTERIOR::IS_INTERIOR_READY(r.id)) && (found = spotIn(r, &spot))) break;
        WAIT(0);
    }
    const bool ready = yes(INTERIOR::IS_INTERIOR_READY(r.id));
    if (!game::exists(me)) { unpin(); return false; }
    game::teleport(me, found ? spot : g_outside);
    WAIT(300);
    letGo(me);
    if (found && !g_stopGoing.load()) {
        WAIT(1200);  // through the floor, or put out again?
        if (game::exists(me) && (game::coords(me).z < spot.z - 4.f || insideOf() == 0)) {
            game::teleport(me, g_outside);
            found = false;
        }
    }
    util::log("interiors: %08X, %.0f m away, %s: %s", unsigned(r.id), double(r.away), ready ? "loaded" : "not loaded", found ? "inside" : "no floor found");
    if (!found) unpin();
    return found;
}
void goIn(const std::vector<Room>& list) {  // the first of them that has a floor
    for (uint64_t n : {kFromEntity, kFromFloor, kReady, kPin, kUnpin, kGround}) if (!need(n, "Interiors")) return;
    if (!canGo()) return;
    const Ped me = game::me();
    if (insideOf() == 0 || !g_wasOutside) { g_outside = game::coords(me); g_wasOutside = true; }
    g_stopGoing = false;
    g_going = true;
    if (!jobs::post("Going inside", [list, me] {
            bool in = false;
            for (const Room& r : list) if (!in && !g_stopGoing.load() && game::exists(me)) in = walkIn(r, me, list.size() > 1 ? 4.0 : 10.0);
            if (!in) util::notify("Couldn't find a floor in there. You're back where you were");
            g_going = false;
        })) g_going = false;
}
void nearestRoom() {
    if (!need(kFromEntity, "Interiors")) return;
    const int now = insideOf();
    std::vector<Room> list;
    for (const Room& r : rooms(2000.f, 8)) if (r.id != now) list.push_back(r);
    if (!list.empty()) return goIn(list);
    util::notify(base() ? "No interior near you" : "Interiors aren't available in this game build");
}
void goOut() {
    if (!g_wasOutside) return util::notify("You haven't gone into one from here");
    if (!canGo()) return;
    game::teleport(game::me(), g_outside);
    g_wasOutside = false;
    unpin();
}
const char* direction(const Vector3& to) {
    static const char* const k[] = {"north", "north-west", "west", "south-west", "south", "south-east", "east", "north-east"};
    const Vector3 me = game::coords(game::me());
    const float a = std::atan2(-(to.x - me.x), to.y - me.y) / 0.7853982f;
    return k[(int(std::lround(a)) % 8 + 8) % 8];
}

// ---- radio ----
bool g_noRadio = false, g_radioCut = false;
double g_radioNext = 0;
Vehicle inCar() { const Vehicle v = game::vehicle(); return game::exists(v) ? v : Vehicle{}; }
void radioTick(double now) {
    if (!g_noRadio) {
        if (g_radioCut && inCar().valid()) vh::invoke<BOOL>(kRadioOn, TRUE);
        g_radioCut = false;
        return;
    }
    if (now < g_radioNext) return;
    g_radioNext = now + 0.5;
    // The one argument only goes into how it fades. GUESS: TRUE is at once.
    if (inCar().valid() && yes(vh::invoke<BOOL>(kRadioIsOn))) { vh::invoke<void>(kRadioOff, TRUE); g_radioCut = true; }
}
bool g_anywhere = false; bool g_phones = true;  // the radio on foot: radio.cpp
// ---- number plate ----
// No native sets the text. The game's own steps for a new random plate are followed: the same functions in the same order, with
// your text where the random one goes.
struct Plate { Vehicle car; uint8_t signs[8]; uint64_t text; uint8_t flag; };
std::vector<Plate> g_plates;  // how they were, for the cars changed here
std::string g_plateText;
enum { kVehicleOf, kPartsOf, kLookOf, kPlateOf, kWrite, kShow };
constexpr struct { uint64_t at, starts; } kPlateCode[] = {  // and each one's first 8 bytes: if any differs, none is called
    {0xD35050, 0x2276E820EC834856ull}, {0x4E681D0, 0x158D4800000511B8ull}, {0x4EC8C40, 0x3D003E000025C889ull},
    {0x37D880, 0x28418B48F0E18348ull}, {0x38A34C0, 0x5756544156415741ull}, {0x3D3B2B0, 0x28418B48F0E18348ull}};
struct PlateAt { uint64_t owner = 0, plate = 0, parts = 0; };
template <typename R, typename... A> R call(int which, A... a) { return reinterpret_cast<R (*)(A...)>(base() + kPlateCode[which].at)(a...); }
bool plateCode() {
    static int ok = -1;
    if (ok < 0) {
        ok = base() ? 1 : 0;
        uint64_t b = 0;
        for (const auto& f : kPlateCode) if (ok && (!get(base() + f.at, &b) || b != f.starts)) ok = 0;
    }
    return ok == 1;
}
bool findPlate(Vehicle* v, PlateAt* out) {
    NC_TRY {
        const uint64_t veh = call<uint64_t>(kVehicleOf, v);
        uint32_t id = 0;
        if (!veh || !get(veh + 0x9C, &id)) return false;
        const uint64_t look = call<uint64_t>(kLookOf, id);
        out->parts = call<uint64_t>(kPartsOf, id);
        uint64_t model = 0;
        if (!look || !out->parts || !get(look + 8, &out->owner) || !out->owner) return false;
        if (!get((out->owner & ~15ull) + 0x28, &model) || !model) return false;  // not drawn now
        out->plate = call<uint64_t>(kPlateOf, out->owner);
        return out->plate != 0;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return false;
}
bool plateOf(const Vehicle& car, PlateAt* out) {
    Vehicle v = car;
    uint64_t font = 0;
    return plateCode() && game::exists(car) && findPlate(&v, out) && get(out->plate + 0x88, &font) && font > 0x10000;  // no font: no plate
}
bool plateSays(const PlateAt& p, char* out) {  // the signs on it, as letters
    uint8_t s[8], m[3];
    uint64_t font = 0, info = 0;
    if (!get(p.plate + 0x80, &s) || !get(p.plate + 0x88, &font) || !get(font + 0x10, &info) || !get(info + 0x54, &m)) return false;  // where 0, A and space are
    for (int i = 0; i < 8; ++i) {
        const int digit = s[i] - m[0], letter = s[i] - m[1];
        out[i] = digit >= 0 && digit < 10 ? char('0' + digit) : letter >= 0 && letter < 26 ? char('A' + letter) : ' ';
    }
    out[8] = 0;
    return true;
}
bool showPlate(uint64_t owner, uint64_t plate) {
    NC_TRY { call<void>(kShow, owner, plate); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return false;
}
bool writePlate(uint64_t plate, const char* text) {
    NC_TRY { call<int>(kWrite, plate, text, 0, 8); return true; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return false;
}
void setPlate(const std::string& text) {
    const Vehicle car = inCar();
    PlateAt p;
    if (!car.valid()) return util::notify("Get in a vehicle first");
    if (!plateOf(car, &p)) return util::notify("This vehicle has no plate that can be changed");
    std::string t;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') c = char(c - 32);
        if (t.size() < 8 && ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == ' ')) t += c;
    }
    if (t.empty()) return util::notify("Letters, numbers and spaces only, 8 at most");
    if (std::none_of(g_plates.begin(), g_plates.end(), [&](const Plate& o) { return o.car == car; })) {
        Plate was{car, {}, 0, 0};
        if (!get(p.plate + 0x80, &was.signs) || !get(p.parts + 0x508, &was.text) || !get(p.parts + 0x510, &was.flag)) return util::notify("Couldn't read the plate");
        g_plates.push_back(was);
        if (g_plates.size() > 32) g_plates.erase(g_plates.begin());
    }
    char now[9] = {};
    uint8_t flag = 0;
    if (!writePlate(p.plate, t.c_str()) || !showPlate(p.owner, p.plate)) return util::notify("The game didn't take it");
    g_plateText = t;
    if (plateSays(p, now) && get(p.parts + 0x510, &flag)) {  // the car's own note of it, as the game keeps it
        uint64_t note = 0;
        std::copy(now, now + 8, reinterpret_cast<char*>(&note));
        put(p.parts + 0x508, note);
        put(p.parts + 0x510, uint8_t(flag | 1));
    }
}
void plateBack(const Plate& was) {
    PlateAt p;
    if (!plateOf(was.car, &p) || !put(p.plate + 0x80, was.signs)) return;
    showPlate(p.owner, p.plate);
    put(p.parts + 0x508, was.text);
    put(p.parts + 0x510, was.flag);
}
void oldPlate() {
    const Vehicle car = inCar();
    for (size_t i = 0; i < g_plates.size(); ++i)
        if (g_plates[i].car == car) {
            plateBack(g_plates[i]);
            g_plates.erase(g_plates.begin() + long(i));
            return;
        }
    util::notify("This vehicle still has its own plate");
}

// ---- magnet car ----
int g_magnet = 0;
float g_reach = 30.f, g_pull = 20.f;
double g_magnetNext = 0, g_magnetLast = 0;
std::vector<Vehicle> g_caught;
Vector3 g_magnetWas{}, g_mySpeed{};
Vehicle g_magnetCar;
bool leaveAlone(const Vehicle& v) {
    const Ped d = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1);
    if (!game::exists(d)) return false;
    if (d == game::me() || d == game::basePed() || bodyguards::isBodyguard(d)) return true;
    const Entity who = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(d);
    if (!who.valid()) return false;
    const uint32_t name = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(who));
    return name == util::joaat("player_jason") || name == util::joaat("player_lucia");
}
void catchCars(const Vehicle& car, const Vector3& at) {  // the 10 nearest in reach
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    std::vector<std::pair<float, Vehicle>> found;
    for (int i = 0; i < n; ++i) {
        if (all[i] == car || !game::exists(all[i])) continue;
        const float d = game::dist(game::coords(all[i]), at);
        if (d <= g_reach) found.push_back({d, all[i]});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g_caught.clear();
    for (const auto& f : found)
        if (g_caught.size() < 10 && yes(ENTITY::IS_ENTITY_VISIBLE(f.second)) && !leaveAlone(f.second)) g_caught.push_back(f.second);
}
void magnetTick(double now) {
    const Vehicle car = inCar();
    if (!car.valid() || !game::driverSeat()) { g_caught.clear(); g_magnetCar = Vehicle{}; return; }
    const Vector3 at = game::coords(car);
    const float dt = float(now - g_magnetLast);
    g_magnetLast = now;
    if (!(car == g_magnetCar) || dt <= 0.f || dt > 0.25f) { g_magnetCar = car; g_mySpeed = Vector3{}; g_magnetNext = 0; g_magnetWas = at; return; }
    const float k = std::min(1.f, 10.f * dt);  // no native tells which way a car moves: worked out from where it was
    g_mySpeed = game::vec(g_mySpeed.x + ((at.x - g_magnetWas.x) / dt - g_mySpeed.x) * k, g_mySpeed.y + ((at.y - g_magnetWas.y) / dt - g_mySpeed.y) * k,
                          g_mySpeed.z + ((at.z - g_magnetWas.z) / dt - g_mySpeed.z) * k);
    g_magnetWas = at;
    if (now >= g_magnetNext) { g_magnetNext = now + 0.25; catchCars(car, at); }
    for (const Vehicle& v : g_caught) {
        if (!game::exists(v)) continue;
        const Vector3 p = game::coords(v);
        const float d = std::max(0.1f, game::dist(p, at));
        if (d > g_reach * 1.3f) continue;
        if (g_magnet == 1) {  // towards you; from 5 m on it only keeps up with you
            const float s = std::clamp((d - 5.f) * 3.f, 0.f, g_pull) / d;
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec(g_mySpeed.x + (at.x - p.x) * s, g_mySpeed.y + (at.y - p.y) * s, std::clamp(g_mySpeed.z + (at.z + 0.3f - p.z) * 2.f, -10.f, 10.f)));
        } else {
            const float s = g_pull * std::clamp(1.2f - d / g_reach, 0.f, 1.f) / d;
            ENTITY::SET_ENTITY_VELOCITY(v, game::vec((p.x - at.x) * s, (p.y - at.y) * s, 2.f));
        }
    }
}

std::function<void()> needs(uint64_t native, bool* b, const char* what) {
    return [native, b, what] { if (*b && !need(native, what)) *b = false; };
}
std::function<void()> needsBuild(bool* b, const char* what) {
    return [b, what] { if (*b && !base()) { *b = false; util::notify("%s isn't available in this game build", what); } };
}
}  // namespace

bool nocatSign(const Vehicle& v, const char* text) {  // the plate of a car you aren't in (the skybase's show cars): not kept, it goes with the car
    PlateAt p;
    char now[9] = {};
    uint8_t flag = 0;
    if (!plateOf(v, &p) || !writePlate(p.plate, text) || !showPlate(p.owner, p.plate) || !plateSays(p, now) || !get(p.parts + 0x510, &flag)) return false;
    uint64_t note = 0;
    std::copy(now, now + 8, reinterpret_cast<char*>(&note));
    return put(p.parts + 0x508, note) && put(p.parts + 0x510, uint8_t(flag | 1));
}
int buildVisionMenu() {
    const int near_ = ui::create("Interiors Near You", "nocat_interiors");
    ui::get(near_).noSearch = true;  // it looks through the whole map: only when you open it
    ui::get(near_).rebuild = [](ui::Menu& m) {
        m.action("Go Back Outside", "Puts you where you stood before the first one.", [] { goOut(); });
        const std::vector<Room> all = rooms(3000.f, 40);
        for (size_t i = 0; i < all.size(); ++i) {
            const Room r = all[i];
            m.action(util::fmt("Interior %d", int(i + 1)), "Puts you inside, if the game finds a floor there.", [r] { goIn({r}); })
                .noSave()
                .val([r] { return util::fmt("%.0f m %s", double(r.away), direction(r.at)); });
        }
        if (all.empty()) m.info("None near you", "Go somewhere with buildings and open this page again.");
    };
    const int id = ui::create("Visions & Screen", "nocat_visions");
    ui::get(id)
        .toggle("Hide Minimap", &g_noMap, "No minimap. Your own setting is back when it's off.", needsBuild(&g_noMap, "Hide Minimap"))
        .noSave()
        .toggle("Big Minimap", &g_bigMap, "The bigger minimap, all the time.", needsBuild(&g_bigMap, "Big Minimap"))
        .noSave()
        .action("Skip Cutscene", "Holds the game's own skip button for you. Scenes the game won't skip play on.", [] { skip(); })
        .toggle("Skip Every Cutscene", &g_skipAll, "Does that for each one that starts.", needs(kCutscene, &g_skipAll, "Skip Every Cutscene"))
        .noSave()
        .real("Water Level", &g_water, -20.f, 150.f, 1.f, "%+.0f m", "Floods the map, or drains it. 0 is the game's own.",
              [] { if (g_water != 0.f && !need(kWater, "Water Level")) g_water = 0.f; })
        .noSave()
        .action("Into the Nearest Interior", "Puts you inside the closest building that has one, locked or not.", [] { nearestRoom(); })
        .exp()
        .link("Interiors Near You", near_, "Pick one, nearest first.")
        .action("Back Outside", "Puts you where you stood before.", [] { goOut(); });
    return id;
}

int buildRadioMenu() {
    const int id = ui::create("Radio, Plate & Magnet", "nocat_radio");
    ui::get(id)
        .toggle("Radio Anywhere", &g_anywhere, "The radio plays on foot too. With the earbuds on, hold left on the D-pad to pick a station, as in a car.", [] { radio::set(g_anywhere); }).noSave()
        .toggle("Wear Headphones", &g_phones, "Puts the game's own earbuds on you for Radio Anywhere. They bring the game's own radio buttons. Off: just the music.", [] { radio::phones(g_phones); })
        .action("Next Radio Track", "Skips ahead on every station.", [] { radio::track(); })
        .action("Next Station", "Tunes the car you're in to the next one.", [] { g_noRadio = g_radioCut = false; radio::station(1); })
        .action("Last Station", "The one before.", [] { g_noRadio = g_radioCut = false; radio::station(-1); })
        .toggle("Radio Off", &g_noRadio, "Stays off in every car you get in.", needs(kRadioIsOn, &g_noRadio, "Radio Off"))
        .noSave()
        .action("Plate Text", "Up to 8 letters and numbers, for the car you're in.", [] {
            if (!inCar().valid()) return util::notify("Get in a vehicle first");
            ui::textInput("Plate text (8 letters or numbers at most):", g_plateText, [](const std::string& s) { setPlate(s); });
        })
        .exp()
        .action("Old Plate Back", "The plate it had before.", [] { oldPlate(); })
        .list("Magnet Car", &g_magnet, {"Off", "Pull", "Push Away"}, "Cars near yours stick to it, or fly off. While you drive.")
        .noSave()
        .real("Magnet Reach", &g_reach, 10.f, 80.f, 5.f, "%.0f m", "How far it reaches.")
        .real("Magnet Strength", &g_pull, 5.f, 60.f, 5.f, "%.0f m/s", "How fast they come or go.");
    return id;
}

bool movesSea(float* level) {  // powershare.cpp
    const bool on = g_water != 0.f || g_waterSent != 0.f;
    if (on) *level = g_waterAt;
    return on;
}

void tick(double now) {
    if (g_noMap || g_mapHeld || g_bigMap || g_bigHeld) mapTick(now);
    if (g_noHud || g_hudWant.load(std::memory_order_relaxed)) hudTick(now);
    if (g_skipAll || g_skipUntil > now) skipTick(now);
    if (g_water != 0.f || g_waterSent != 0.f) waterTick(now);
    else g_waterLast = now;
    if (g_noRadio || g_radioCut) radioTick(now);
    radio::tick(now);
    if (g_magnet) magnetTick(now);
}

void off() {
    const double now = util::now();
    g_magnet = 0;
    g_noMap = g_bigMap = g_noHud = g_skipAll = g_noRadio = g_anywhere = false;
    g_skipUntil = 0;
    g_stopGoing = true;  // a trip into an interior ends where you started
    g_caught.clear();
    if (g_mapHeld || g_bigHeld) { g_mapNext = 0; mapTick(now); }
    g_hudWant = false;
    hudBack();
    waterBack();
    radio::off();
    if (g_radioCut) radioTick(now);
    for (const Plate& p : g_plates) plateBack(p);
    g_plates.clear();
    if (!g_going.load()) unpin();
}

// What the game itself says about the thing a row changes.
bool check(const char* label, std::string* what) {
    const std::string s = label ? label : "";
    if (!what || !game::exists(game::me())) return false;
    const auto any = [&](std::initializer_list<const char*> l) { for (const char* c : l) if (s == c) return true; return false; };
    if (any({"Hide Minimap", "Big Minimap"})) {
        const uint64_t at = displaySettings();
        uint32_t which = 0, big = 0;
        if (!at || !get(at + 0x330, &which) || !get(at + 0x33C, &big)) return false;
        *what = util::fmt("minimap setting %u, bigger one %u", which, big);
        return true;
    }
    if (s == "Hide the Whole HUD") {
        uint64_t all[2];
        const int n = layers(all);
        int gone = 0;
        for (int i = 0; i < n; ++i) { Layer l{}; if (get(all[i] + kLayerAsk, &l) && l.away) ++gone; }
        if (n) *what = util::fmt("%d of %d interface layers put away", gone, n);
        return n > 0;
    }
    if (any({"Skip Cutscene", "Skip Every Cutscene"})) {
        if (!game::nativeOk(kCutscene)) return false;
        *what = cutscene() ? "a cutscene is playing" : "no cutscene";
        return true;
    }
    if (s == "Water Level") {
        float f = 0;
        if (!base() || !get(base() + 0xA91D744, &f)) return false;
        *what = util::fmt("water moved by %.1f m", double(f));
        alignas(16) float h[4] = {};
        if (game::nativeOk(kWaterHeight) && yes(WATER::GET_WATER_HEIGHT_NO_WAVES(game::coords(game::me()), reinterpret_cast<Any>(h))))
            *what += util::fmt(", its surface here at %.1f m", double(h[0]));
        return true;
    }
    if (any({"Into the Nearest Interior", "Back Outside", "Go Back Outside", "Interiors Near You"})) {
        if (!game::nativeOk(kFromEntity)) return false;
        const int in = insideOf();
        *what = (in ? util::fmt("in interior %d", in) : std::string("outside")) + util::fmt(", %d listed within 3 km", int(rooms(3000.f, 100000).size()));
        return true;
    }
    if (any({"Next Radio Track", "Next Station", "Last Station", "Radio Off"})) {
        const Vehicle v = inCar();
        if (!v.valid() || !game::nativeOk(kRadioIsOn) || !game::nativeOk(kStation)) return false;
        *what = util::fmt("radio %s, station %d", yes(vh::invoke<BOOL>(kRadioIsOn)) ? "on" : "off", AUDIO::GET_PLAYER_RADIO_STATION_INDEX());
        if (game::nativeOk(kSong)) *what += util::fmt(", song %08X", unsigned(vh::invoke<int>(kSong, v)));
        return true;
    }
    if (s == "Radio Anywhere") return radio::check(what);
    if (any({"Plate Text", "Old Plate Back"})) {
        PlateAt p;
        char t[9] = {};
        if (!plateOf(inCar(), &p) || !plateSays(p, t)) return false;
        *what = util::fmt("plate [%s]", t);
        return true;
    }
    if (s == "Magnet Car") {
        const Vehicle car = inCar();
        if (!car.valid()) return false;
        static Entity all[1024];
        const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
        int close = 0;
        float best = 1e9f;
        for (int i = 0; i < n; ++i) {
            if (all[i] == car || !game::exists(all[i])) continue;
            const float d = game::dist(game::coords(all[i]), game::coords(car));
            best = std::min(best, d);
            if (d < 10.f) ++close;
        }
        *what = best < 1e8f ? util::fmt("%d cars within 10 m, the nearest at %.1f m", close, double(best)) : std::string("no other cars loaded");
        return true;
    }
    return false;
}
}  // namespace extrasn
}  // namespace nocat
