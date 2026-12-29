// How the city looks and how its traffic drives.
//   City Look          Neon Night (vicehook, examples/neon-night), Ethan Aldrich, a7cead8 (MIT)
//   Extreme Traffic    MangoMenu (mango_storm.cpp, mango_storm.h, mango_traffic.h), Lorkydey and the Kerosene contributors, 9e0cb7a (MIT)
// The licences are in licenses/ported/scene.txt.
#include "kerosene.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <type_traits>
#include <vector>

namespace world { bool clockFrozen(); void clockBack(); }  // world.cpp
namespace nocat::ported_modes { bool clockHeld(); }
namespace nocat::ported_scene {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
struct Vars {  // what only newer ViceHooks have: null where it hasn't
    BOOL (*get)(uint32_t, float*) = nullptr;
    BOOL (*set)(uint32_t, float) = nullptr;
    void (*clear)(uint32_t) = nullptr;
    bool ok() const { return get && set && clear; }
};
const Vars& vars() {
    static const Vars k = [] {
        Vars f;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            const auto get = [m](auto& to, const char* name) { to = reinterpret_cast<std::remove_reference_t<decltype(to)>>(reinterpret_cast<void*>(GetProcAddress(m, name))); };
            get(f.get, "timecycleVarGet");
            get(f.set, "timecycleVarSet");
            get(f.clear, "timecycleVarClear");
        }
        return f;
    }();
    return k;
}

// ---- City Look: the game's own picture settings, held by ViceHook, at one hour with the clock standing ----
struct Value { const char* name; float to; };
struct Look { const char* name; int hour; float light; std::vector<Value> set; };
const std::vector<Look>& looks() {
    static const std::vector<Look> k = {
        {"Neon Night", 20, 1.f, {
            {"postfx_color_grading_enabled", 1.f},
            {"postfx_color_grading_shadows_gain_r", 0.95f}, {"postfx_color_grading_shadows_gain_b", 1.35f},
            {"postfx_color_grading_highlights_gain_r", 1.2f}, {"postfx_color_grading_highlights_gain_g", 0.88f}, {"postfx_color_grading_highlights_gain_b", 1.15f},
            {"postfx_color_grading_global_saturation_a", 1.35f},
            {"postfx_intensity_bloom", 0.45f},
            {"global_emissive_scale", 2.5f},
            {"minimum_wetness", 0.9f}}},
        {"Sunset 1986", 19, 0.f, {
            {"postfx_color_grading_enabled", 1.f},
            {"postfx_color_grading_global_gain_r", 1.18f}, {"postfx_color_grading_global_gain_g", 0.94f},
            {"postfx_color_grading_shadows_gain_r", 1.1f}, {"postfx_color_grading_shadows_gain_b", 1.3f},
            {"postfx_color_grading_global_saturation_a", 1.25f},
            {"postfx_intensity_bloom", 0.35f}, {"postfx_lens_flares_intensity", 2.f}}},
        {"Black and White", 20, 1.f, {
            {"postfx_color_grading_enabled", 1.f},
            {"postfx_color_grading_global_saturation_a", 0.f}, {"postfx_color_grading_global_contrast_a", 1.1f},
            {"postfx_vignette_intensity", 0.5f}, {"postfx_noise", 0.3f}, {"minimum_wetness", 0.9f}}}};
    return k;
}
int g_look = 0;      // the row
int g_shown = 0;     // the one that is on
int clockNow() { return CLOCK::GET_CLOCK_HOURS() * 3600 + CLOCK::GET_CLOCK_MINUTES() * 60 + CLOCK::GET_CLOCK_SECONDS(); }
struct Clock {       // the time before it, and whether the clock was standing then (Freeze Clock)
    int at = 0;
    bool stood = false, asked = false;
    double since = 0;
} g_clock;
// Night vision holds the same variable, at the weather's own value plus its light. So the light here goes on top of whatever is held,
// and it is put back when night vision went off (that gives the variable free) or changed.
struct Light {
    enum Step { None, Wait, Free, Held } step = None;
    double next = 0;
    float before = 0, other = 0, mine = 0, by = 0;
    int frames = 0;
} g_light;
uint32_t exposure() { static const uint32_t v = util::joaat("postfx_exposure"); return v; }
bool readLight(float* v) { return yes(vars().get(exposure(), v)) && std::isfinite(*v); }
void lightOff() {
    Light& l = g_light;
    float v = 0;
    if (l.step == Light::Held && readLight(&v)) {
        if (v > l.mine + 0.05f) vars().set(exposure(), v - l.by);                 // night vision went on after it, over this light
        else if (std::fabs(v - l.mine) <= 0.05f) {
            if (l.other != 0.f) vars().set(exposure(), l.mine - l.by);            // it was on before
            else vars().clear(exposure());
        }
    } else if (l.step == Light::Free && readLight(&v) && std::fabs(l.before - v) > 0.25f) vars().set(exposure(), l.before);  // stopped within the three frames below: night vision's back
    l = Light{};
}
void lightOn(double now, float by) { g_light = Light{}; if (by != 0.f) g_light.step = Light::Wait, g_light.by = by, g_light.next = now + 0.5; }  // the picture needs a moment for the new hour
void lightTick(double now) {
    Light& l = g_light;
    float v = 0;
    if (l.step == Light::None || (l.step != Light::Free && now < l.next)) return;
    if (l.step == Light::Wait) {          // what is it now, and what is it when nobody holds it?
        if (!readLight(&l.before)) { l = Light{}; return; }
        vars().clear(exposure());
        l.step = Light::Free, l.frames = 0;
    } else if (l.step == Light::Free) {
        if (++l.frames < 3) return;
        if (!readLight(&v)) { l = Light{}; return; }
        l.other = l.before - v;
        if (std::fabs(l.other) < 0.25f) l.other = 0.f;
        l.mine = v + l.other + l.by;
        if (!yes(vars().set(exposure(), l.mine))) { l = Light{}; return; }
        l.step = Light::Held, l.next = now + 0.5;
    } else {
        l.next = now + 0.5;
        if (readLight(&v) && v < l.mine - 0.05f) l.step = Light::Wait, l.next = now + 0.2;  // let go or set lower by the other: looked at again
    }
}
void varsOff(int look) {
    if (look < 1 || look > int(looks().size())) return;
    for (const Value& v : looks()[size_t(look - 1)].set) vars().clear(util::joaat(v.name));  // only these: others hold some too
}
int varsOn(int look) {
    int n = 0;
    for (const Value& v : looks()[size_t(look - 1)].set) if (yes(vars().set(util::joaat(v.name), v.to))) ++n; else util::log("city look: this game has no %s", v.name);
    return n;
}
void lookOff() {
    g_look = 0;
    g_clock.asked = false;
    if (!g_shown) return;
    const Look& l = looks()[size_t(g_shown - 1)];
    lightOff();
    varsOff(g_shown);
    if (CLOCK::GET_CLOCK_HOURS() == l.hour && CLOCK::GET_CLOCK_MINUTES() == 0)  // else you picked another hour since: that one stays
        CLOCK::SET_CLOCK_TIME(g_clock.at / 3600, g_clock.at / 60 % 60, 0, FALSE);
    g_shown = 0;
    if (!g_clock.stood) world::clockBack();
}
void lookTick(double now) {
    if (!g_look && !g_shown) { g_clock.asked = false; return; }
    if (g_look != g_shown) {
        if (!g_look) return lookOff();
        if (!vars().ok()) { g_look = 0; return util::notify("City Look needs a newer ViceHook"); }
        if (yes(CAM::IS_SCREEN_FADED_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())) return;
        if (!g_shown) {                   // is the clock running? If not, it's left standing afterwards
            if (!g_clock.asked) { g_clock = Clock{clockNow(), false, true, now}; return; }
            const bool ran = clockNow() != g_clock.at;
            if (!ran && now - g_clock.since < 1.5) return;
            g_clock.stood = !ran && !world::clockFrozen() && !nocat::ported_modes::clockHeld();  // by the game itself: ours give it back on their own
        } else {
            lightOff();
            varsOff(g_shown);
        }
        const Look& l = looks()[size_t(g_look - 1)];
        if (!varsOn(g_look)) {
            varsOff(g_look);
            util::notify("City Look doesn't work with this game version");
            if (g_shown) g_shown = g_look; else g_look = 0;
            return g_shown ? lookOff() : void();
        }
        CLOCK::SET_CLOCK_TIME(l.hour, 0, 0, FALSE);
        CLOCK::PAUSE_CLOCK(TRUE, FALSE);
        g_shown = g_look;
        lightOn(now, l.light);
        return;
    }
    lightTick(now);
}

// ---- Extreme Traffic ----
namespace streettraffic {
// Type 6 is common for live traffic in Vice Beach, but is not a general street population flag.
bool pairAllowed(unsigned vehicle, unsigned person) { return (vehicle >= 1 && vehicle <= 5 && person >= 1 && person <= 5) || (vehicle == 6 && person == 6); }
bool civilian(Ped p) {
    if (!game::isPed(p) || p == game::me() || p == game::basePed() || yes(PED::IS_PED_A_PLAYER(p)) || game::spawnedByKerosene(p) || bodyguards::isBodyguard(p) ||
        yes(PED::IS_PED_DEAD_OR_DYING(p, TRUE)) || !yes(PED::IS_PED_HUMAN(p))) return false;
    const auto id = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
    return !id.valid() || !PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(id);
}
bool passengers(Vehicle v, int count) {
    const int capacity = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(v);
    if (count < 0 || capacity < count || capacity > 16) return false;
    int seen = 0;
    for (int i = 0; i < capacity; ++i) {
        const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, i);
        if (!p.valid()) continue;
        if (!civilian(p)) return false;
        const unsigned group = ENTITY::GET_ENTITY_POPULATION_TYPE(p);
        if (group < 1 || group > 6) return false;
        ++seen;
    }
    return seen == count;
}
bool driver(Vehicle v, Ped p, Vehicle mine, Vehicle last) {
    if (!p.valid() || !game::exists(v) || !game::exists(p) || v == mine || v == last || game::spawnedByKerosene(v) || yes(ENTITY::IS_ENTITY_DEAD(v)) ||
        yes(ENTITY::IS_ENTITY_ATTACHED(v))) return false;
    if (!pairAllowed(ENTITY::GET_ENTITY_POPULATION_TYPE(v), ENTITY::GET_ENTITY_POPULATION_TYPE(p)) || !civilian(p)) return false;
    const int count = VEHICLE::GET_VEHICLE_NUMBER_OF_PASSENGERS(v);
    return !count || passengers(v, count);
}
}  // namespace streettraffic
bool g_fast = false;
int g_kmh = 300;
struct Traffic {
    Ped owner{};
    double last = 0;
    uint32_t previousMs = 0;
    bool timer = false;
    std::vector<Vehicle> cars;  // fresh script handles for this step
    size_t relay = 0;
} g_traffic;
int g_pushed = 0;               // cars pushed in the last step
void trafficClear() { g_traffic = Traffic{}; }
// The scene's streamed vehicles, wherever you are. The 60 x 68 world tiles are 512 m wide and centred at (-4096, 0). This asks for no
// streaming, takes nothing over and makes nothing.
bool loadedTraffic(std::vector<Vehicle>& out) {
    static const bool supported = game::nativeOk(0xCCDFF9A55E50E9F7ull) && game::nativeOk(0xEFAB646D8ED43960ull) && game::nativeOk(0xAC10A3892CF89A2Eull) &&
                                  game::nativeOk(0xF9ACE1E1A64A83B4ull) && game::nativeOk(0x539FE756AA0D1C8Aull) && game::nativeOk(0xF05489EDD8A5D1D3ull) &&
                                  game::nativeOk(0xE8C8E64C1A873751ull);
    if (!supported) return false;
    const int set = ITEMSET::CREATE_ITEMSET(TRUE);
    if (!set || !yes(ITEMSET::IS_ITEMSET_VALID(set))) return false;
    struct Release { int set; ~Release() { ITEMSET::DESTROY_ITEMSET(set); } } release{set};
    constexpr int vehicleType = 2;
    const int found = ENTITY::_GET_ENTITIES_NEAR_POINT(game::vec(-4096.f, 0, 0), 24000.f, set, vehicleType);
    const int count = ITEMSET::GET_ITEMSET_SIZE(set);
    if (found < 0 || count <= 0 || count > 16384) return false;  // not a real count
    out.reserve(size_t(count));
    for (int i = 0; i < count; ++i) {
        const auto v = MISC::_GET_VEHICLE_FROM_INDEXED_ITEM(ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET(i, set));
        if (v.valid()) out.push_back(Vehicle(v));
    }
    return !out.empty();
}
// Where there are no item sets: the other pedestrians' lists too, in turn, so a crowded junction can't take the whole scan.
void relayTraffic(std::vector<Vehicle>& out) {
    const auto peds = game::pedsNear(g_traffic.owner, 512);
    const auto n = std::min<size_t>(peds.size(), 6);
    for (size_t i = 0; i < n; ++i) {
        const Ped p = peds[g_traffic.relay++ % peds.size()];
        const auto riding = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
        if (riding.valid()) out.push_back(riding);
        const auto seen = game::vehiclesNear(p, 512);
        out.insert(out.end(), seen.begin(), seen.end());
    }
}
bool roadModel(Vehicle car) {
    const auto key = game::modelOf(car);
    if (!key) return false;
    const auto* model = models::find(models::VEHICLES, key);
    if (!model) return !game::modelIsBoat(key);
    const auto& group = model->category;
    if (group == "Boats" || group == "Helicopters" || group == "Planes" || group == "Trailers & Trains") return false;
    for (const char* name : {"buzzard", "cargobob", "crake", "lazer", "maverick", "polmav", "valkyrie", "coastguard"}) if (model->name == name) return false;
    return true;
}
bool forceTraffic(Vehicle car, Vehicle mine, Vehicle last) {  // whatever its speed is now, also at a red light
    const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);
    if (!p.valid() || p == g_traffic.owner || ENTITY::GET_ENTITY_POPULATION_TYPE(car) == 2 || yes(ENTITY::IS_ENTITY_IN_AIR(car)) || yes(ENTITY::IS_ENTITY_IN_WATER(car))) return false;
    if (!streettraffic::driver(car, p, mine, last)) return false;
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
    const float norm = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    if (!std::isfinite(norm) || norm < .001f) return false;
    const float speed = float(std::clamp(g_kmh, 100, 500)) / 3.6f, k = speed / norm;
    if (game::nativeOk(0x60ED09180606D50Bull)) VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, speed, FALSE);  // the wheels first, then over braking and drift
    ENTITY::SET_ENTITY_VELOCITY(car, game::vec(f.x * k, f.y * k, f.z * k));
    return true;
}
bool trafficWorks() {
    for (uint64_t n : {0x95BE623A0D24F67Eull, 0x91692E90E3664484ull, 0xA44F6468DBED263Full, 0x8F49AC9944BF22DDull, 0x8832864DA60C0E9Aull, 0xEA19D1F9563AA0E3ull})
        if (!game::nativeOk(n)) return false;
    return true;
}
void trafficTick(double now) {
    if (!g_fast) { if (g_traffic.owner.valid()) trafficClear(); return; }
    Traffic& t = g_traffic;
    const Ped p = game::me();
    if (yes(ENTITY::IS_ENTITY_DEAD(p)) || yes(CAM::IS_SCREEN_FADED_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) || !yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) ||
        noclip::active() || teleport::busy() || freecam::active() || spooner::active() || weatherfix::missionNow() == 1 || (t.owner.valid() && !(p == t.owner))) return trafficClear();
    t.owner = p;
    float dt = t.last ? float(now - t.last) : .016f;
    t.last = now;
    if (game::nativeOk(0x582C0998B0981713ull)) {  // the game's own time: nothing moves while it's paused
        const uint32_t ms = uint32_t(MISC::GET_GAME_TIMER());
        if (t.timer) dt = float(ms - t.previousMs) * .001f;
        t.previousMs = ms, t.timer = true;
    }
    if (dt <= 0) return;
    if (dt > .5f) return trafficClear();
    auto& cars = t.cars;
    cars.clear();
    const bool scene = loadedTraffic(cars);
    const auto nearby = game::vehiclesNear(p, 512);  // also a new one the scene's index doesn't have yet
    cars.insert(cars.end(), nearby.begin(), nearby.end());
    if (!scene) relayTraffic(cars);
    std::sort(cars.begin(), cars.end(), [](const Entity& a, const Entity& b) { return a.a < b.a || (a.a == b.a && a.b < b.b); });
    cars.erase(std::unique(cars.begin(), cars.end()), cars.end());
    const Vehicle mine = game::vehicle(), last = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    g_pushed = 0;
    for (const Vehicle& car : cars)
        if (!(car == mine) && game::exists(car) && yes(ENTITY::IS_ENTITY_A_VEHICLE(car)) && roadModel(car) && forceTraffic(car, mine, last)) ++g_pushed;
}

void letGo() { lookOff(); }  // everything held in the game goes back; pushed cars are the game's own and brake by themselves
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
template <class F> void on(const char* page, F&& rows) {
    if (const int m = pageOf(page); m >= 0) rows(ui::get(m));
    else util::log("ported_scene: no page %s", page);
}
}  // namespace

void install() {
    util::onPluginUnload(&letGo);
    on("Time & Weather", [](ui::Menu& m) {
        std::vector<std::string> names = {"Off"};
        for (const Look& l : looks()) names.push_back(l.name);
        m.list("City Look", &g_look, names, "Changes the colours and the light of the whole city. The clock stands still while a look is on; Off brings your time back.").noSave();
    });
    on("Traffic & Peds", [](ui::Menu& m) {
        m.toggle("Extreme Traffic", &g_fast, "Every car on the road races ahead, even at red lights. It waits during missions.", [] {
             trafficClear();
             if (g_fast && !trafficWorks()) g_fast = false, util::notify("Extreme Traffic doesn't work with this game version");
         }).noSave()
            .integer("Extreme Traffic Speed", &g_kmh, 100, 500, 25, "%d km/h", "How fast they go. It changes at once.");
    });
}

bool clockHeld() { return g_shown != 0; }  // for world::clockBack
void tick(double now) {
    if (!g_look && !g_shown && !g_fast && !g_traffic.owner.valid()) return;
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me)) { trafficClear(); return; }
    lookTick(now);
    trafficTick(now);
}

void off() {
    g_fast = false;
    trafficClear();
    lookOff();
}

}  // namespace nocat::ported_scene
