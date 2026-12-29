// Trains you spawn and drive (metro, passenger, freight), and more vehicle controls: Keep Engine Running, single windows, a page of seats.
// From Kerosene pull request #330 (Vehicle and Transportation), mokkamokacaffe, ACDevkit and the Kerosene contributors, b26853e, MIT.
// Full licence text: licenses/ported/trains.txt. Needs the changes in src/ (vspawn::missionTrain and the hooks beside it).
// Left out there: station automation, metro benches, the walk-through door prompts, carriage paint and wheels.
#include "kerosene.h"
#include "engine.h"
#include "seh.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 peds, 1 vehicles
namespace vspawn {
extern void (*nocatTrainLate)(const Entity& lead);
bool missionTrain(uint32_t config, Vector3 pos, float heading, Vehicle* out, std::string* why);
}
namespace game {
extern bool (*nocatTrainHas)(const Entity& e);
extern int (*nocatTrainDelete)(const Entity& e);
}
namespace nocat::ported_trains {
void off();
namespace {
constexpr uint64_t kIsTrain = 0x3E120E8B03F73707ull, kOnTrack = 0x4B42F2AA7A8534F5ull, kCount = 0xA357B0379CABDC2Aull, kModel = 0x60660F2A720A095Eull,
                   kRoom = 0x45D0C48719C61BB6ull, kCreate = 0xD726B338CE1546BFull, kRemove = 0xF8174A8FF2C9CF04ull, kCarriage = 0xB3246CD32F04F6C5ull,
                   kLeadOf = 0x5E32AF5A98E5F836ull, kCarCount = 0x3CED96829F482E23ull, kSpeedNow = 0x0833504420459440ull, kCruise = 0x169486C3FEFDE14Dull,
                   kWhistle = 0x9CA33D4D301EDD13ull, kDoorThere = 0x668E1BDBC2DA5019ull, kDoorHurt = 0x1CCF9BB8A9653CFAull, kDoorAngle = 0x098A5D55219FEBD4ull,
                   kDoorOpen = 0x5B98DBEDAAF31C6Dull, kDoorShut = 0xE02F15F695C3DB46ull, kDoorCount = 0x187C68171888220Cull, kLights = 0x6AD351829D60F5F1ull,
                   kCabin = 0x0A0EB658A09199B2ull, kKeep = 0x17C5DC7CEAB64580ull, kWinUp = 0xDA11EA31D6B94BA3ull, kWinDown = 0x295C2A6C00FD3840ull,
                   kExiting = 0x9FEA8FB799F9C643ull, kSeats = 0x00C5E83C65A878C9ull, kTransportSeat = 0xE5C12AEA0013B4F5ull, kFlagGet = 0x376D4AEC811ACEE7ull,
                   kFlagSet = 0x40BE3B9CE6EC01B3ull, kWarpOut = 0x44C88ED01F49E127ull, kAttached = 0x75A99B7EA928EC77ull, kLocal = 0xD3651963B68394E5ull;
constexpr float kMph = 0.44704f, kStill = 0.15f;
constexpr int kMostCars = 32;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool ask(uint64_t id, const Entity& e) { return game::nativeOk(id) && (vh::invoke<uint64_t>(id, e) & 0xFF) != 0; }
bool busyCamera() { return noclip::active() || freecam::active() || spooner::active(); }
int pageOf(const char* title) { for (int i = 0, n = ui::menuCount(); i < n; ++i) if (ui::get(i).title == title) return i; return -1; }
bool alive(const Entity& e) { return game::exists(e) && !yes(ENTITY::IS_ENTITY_DEAD(e)); }
bool isTrain(const Entity& v) {  // the whole 64-bit model key
    if (!game::exists(v) || !game::nativeOk(kIsTrain) || !yes(ENTITY::IS_ENTITY_A_VEHICLE(v))) return false;
    const uint64_t key = game::modelOf(v);
    return key && (vh::invoke<uint64_t>(kIsTrain, key) & 0xFF) != 0;
}
bool isLead(uint64_t key) {
    static const uint64_t k[] = {util::modelKey("metrotrain2"), util::modelKey("metromule"), util::modelKey("train"), util::modelKey("freight")};
    return key && std::find(std::begin(k), std::end(k), key) != std::end(k);
}
bool isMetro(const Entity& v) { static const uint64_t k = util::modelKey("metrotrain2"); return game::modelOf(v) == k; }
bool stopped(const Vehicle& v) { const float s = ENTITY::GET_ENTITY_SPEED(v); return std::isfinite(s) && std::fabs(s) < kStill; }
Ped sitter(const Vehicle& v, int seat) {
    Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
    if (!p.valid() && game::nativeOk(kTransportSeat) && isTrain(v)) p = AITRANSPORT::_GET_PED_IN_TRANSPORT_SEAT(v, seat);
    return p;
}
bool exiting(const Ped& p, const Vehicle& v) { return game::nativeOk(kExiting) && yes(AITRANSPORT::IS_PED_EXITING_TRANSPORT(p, v)); }
bool driving(const Vehicle& v) { return v.valid() && game::vehicle() == v && sitter(v, -1) == game::me() && !exiting(game::me(), v); }
Vector3 localOf(const Entity& car, const Vector3& at) { return ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(car, at); }
int seatsOf(const Vehicle& v) { return game::nativeOk(kSeats) ? std::clamp(vh::invoke<int>(kSeats, game::modelOf(v)), 0, 16) : 0; }

// ======== the pad, while the menu is closed ========
struct In { bool pad = false; unsigned lt = 0, rt = 0; uint32_t b = 0, was = 0; bool hit(uint32_t m) const { return (b & m) == m && (was & m) != m; } };
In g_in;
unsigned g_fakeLt = 0, g_fakeRt = 0;  // the lab's triggers
constexpr uint32_t kLeft = 4, kRight = 8, kL3 = 0x40, kLB = 0x100, kRB = 0x200, kY = 0x8000;
void readPad() {
    const uint32_t was = g_in.b;
    g_in = In{};
    if (ui::isOpen() || ui::textInputActive() || ui::capturingKey() || busyCamera()) { g_in.b = g_in.was = 0xFFFF; return; }  // what's held when the menu shuts isn't a press
    util::Pad p{};
    if (util::padState(&p)) { g_in.pad = true; g_in.lt = p.leftTrigger; g_in.rt = p.rightTrigger; g_in.b = p.buttons; }
    if (ui::keyDown('W')) g_in.rt = 255;
    if (ui::keyDown('S')) g_in.lt = 255;
    g_in.lt = std::max(g_in.lt, g_fakeLt);
    g_in.rt = std::max(g_in.rt, g_fakeRt);
    g_in.was = was;
}

// ======== a train and its cars ========
enum Kind { kMetro, kPassenger, kFreight };
const char* const kKindNames[] = {"Metro", "Passenger Train", "Freight Train"};
struct Plan { uint32_t config = 0; std::vector<uint64_t> keys; int kind = 0; };
struct Spot { Vector3 p{}; float yaw = 0; double seen = 0; };
struct Train { Plan plan; Vehicle lead; std::vector<Vehicle> cars, before; bool settled = false; };
Train g_train;               // the one we spawned
bool g_have = false, g_busy = false, g_waiting = false, g_outside = false;
Vehicle g_late;              // one the game finished long after we gave up on it: deleted when it shows
double g_lateUntil = 0;
unsigned g_round = 0;        // off() raises it: a job under way ends
struct Job { Job() { g_busy = true; } ~Job() { g_busy = false; } };
bool in(const std::vector<Vehicle>& l, const Entity& v) { return std::find(l.begin(), l.end(), v) != l.end(); }

bool supported() {
    static const int ok = [] {
        if (getGameVersion() != KEROSENE_GAME_BUILD) { util::log("trains: not game build 1.0.2.1: left off"); return 0; }
        for (uint64_t id : {kCreate, kModel, kCount, kRoom, kRemove, kOnTrack, kCarriage, kLeadOf, kSpeedNow, kCruise, kIsTrain, kLocal})
            if (!game::nativeOk(id)) { util::log("trains: native %016llX is missing: left off", (unsigned long long)id); return 0; }
        return 1;
    }();
    return ok != 0;
}
bool lookup(Plan* out, int kind, const char* name, const std::vector<const char*>& want) {
    const uint32_t config = util::joaat(name);
    const uint32_t n = vh::invoke<uint32_t>(kCount, config);
    if (n != want.size()) { util::log("trains: %s has %u cars here, not %d", name, n, int(want.size())); return false; }
    Plan p{config, {}, kind};
    for (int i = 0; i < int(n); ++i) {
        const uint64_t key = vh::invoke<uint64_t>(kModel, config, i);
        if (!key || key != util::modelKey(want[i])) { util::log("trains: %s car %d is %016llX, not %s", name, i, (unsigned long long)key, want[i]); return false; }
        p.keys.push_back(key);
    }
    *out = p;
    return true;
}
bool readPlan(Plan* p, int kind) {
    if (kind == kMetro) {
        const std::vector<const char*> cars(4, "metrotrain2");
        return lookup(p, kind, "metrotrain2_config0", cars) || lookup(p, kind, "metrotrain_config0", cars);
    }
    if (kind == kFreight)
        return lookup(p, kind, "ambient_freight_config0", {"freight", "freightcar", "freightcar", "freightcar", "freightcar", "freightgrain", "freightgrain", "freightgrain", "tankercar", "tankercar"});
    return lookup(p, kind, "passenger_config0", {"train", "traincar2", "traincar2", "traincar2"});
}
// The cars hanging on a lead, in order. The list can start at 0 or 1, and can name the lead itself first.
std::vector<Vehicle> chain(const Vehicle& lead) {
    std::vector<Vehicle> cars;
    if (!isTrain(lead)) return cars;
    cars.push_back(lead);
    for (int i = 0; i < kMostCars; ++i) {
        const Vehicle v = VEHICLE::GET_TRAIN_CARRIAGE(lead, i);
        if (!v.valid()) { if (!i) continue; break; }
        if (!isTrain(v)) break;
        if (!in(cars, v)) cars.push_back(v);
    }
    return cars;
}
bool complete(const Train& t, const std::vector<Vehicle>& cars) {
    if (cars.size() != t.plan.keys.size() || cars.empty() || !(cars[0] == t.lead)) return false;
    for (size_t i = 0; i < cars.size(); ++i) if (game::modelOf(cars[i]) != t.plan.keys[i] || in(t.before, cars[i])) return false;
    return true;
}
// Standing on the rails one behind the other, as the game puts a whole train.
bool inLine(const Train& t, const std::vector<Vehicle>& cars) {
    for (size_t i = 0; i < cars.size(); ++i) {
        if (!ask(kOnTrack, cars[i]) || !stopped(cars[i])) return false;
        if (!i) continue;
        const Vector3 a = game::coords(cars[i - 1]), b = game::coords(cars[i]);
        const float h = game::heading(cars[i]), turn = std::cos(h - game::heading(cars[i - 1])), gap = game::dist(a, b);
        const float along = (b.y - a.y) * std::cos(h) - (b.x - a.x) * std::sin(h), across = (b.x - a.x) * std::cos(h) + (b.y - a.y) * std::sin(h);
        if (!(gap >= 6.f && gap <= 36.f && std::fabs(b.z - a.z) <= 3.f && std::fabs(turn) >= .8f) || std::fabs(along) < 5.f || std::fabs(across) > std::fabs(along) * .35f) return false;
        if (t.plan.kind == kMetro && turn > -.8f) return false;  // metro cars stand back to back
    }
    return true;
}
// Which car drives this one's train. A metro's cars are all of one model, and the game's answer can name a coach there.
Vehicle leadOf(const Vehicle& v) {
    if (g_have && in(g_train.cars, v)) return g_train.lead;
    if (!isTrain(v)) return {};
    const Vehicle other = VEHICLE::_GET_TRAIN_CAR(v);
    if (!isTrain(other) || other == v || !isLead(game::modelOf(other))) return v;
    if (isLead(game::modelOf(v))) {
        const int n = game::nativeOk(kCarCount) ? VEHICLE::_GET_TRAIN_CARRIAGE_TRAILER_NUMBER(v) : 0;
        if (n > 0 ? int(chain(v).size()) == n : VEHICLE::GET_TRAIN_CARRIAGE(v, 0) == v) return v;
    }
    return other;
}
std::vector<Vehicle> carsOf(const Vehicle& lead) { return g_have && lead == g_train.lead && !g_train.cars.empty() ? g_train.cars : chain(lead); }
std::vector<Vehicle> allCars() {
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    std::vector<Vehicle> out;
    for (int i = 0; i < n; ++i) if (game::exists(all[i])) out.push_back(all[i]);
    return out;
}
void brake(const Vehicle& lead) {
    if (!isTrain(lead)) return;
    VEHICLE::SET_TRAIN_CRUISE_SPEED(lead, 0.f);
    VEHICLE::SET_TRAIN_SPEED(lead, 0.f);
}

// ======== doors: which panels are on which side is known for the metro car and the passenger coach ========
int panels(const Vehicle& car) { return game::nativeOk(kDoorCount) ? std::clamp(VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS(car), 0, 12) : 0; }
int sideOf(const Vehicle& car, int count, int slot) {  // -1 left, 1 right, in the car's own frame
    static const uint64_t coach = util::modelKey("traincar2");
    if (count == 12 && isMetro(car)) return slot == 0 || slot == 1 || slot == 6 || slot == 8 ? -1 : slot == 2 || slot == 3 || slot == 9 || slot == 11 ? 1 : 0;
    if (count == 4 && game::modelOf(car) == coach) return slot == 0 ? -1 : slot == 2 ? 1 : 0;
    return 0;
}
float angleOf(const Vehicle& car, int slot) {  // 0 shut, 1 open, -1 no such door or it's broken
    if (!yes(_UNNAMED::_0x668E1BDBC2DA5019(car, slot)) || yes(VEHICLE::_0x1CCF9BB8A9653CFA(car, slot))) return -1.f;
    const float a = VEHICLE::_0x098A5D55219FEBD4(car, slot);
    return a >= 0.f && a <= 1.f ? a : -1.f;
}
bool doorsKnown() { return game::nativeOk(kDoorThere) && game::nativeOk(kDoorHurt) && game::nativeOk(kDoorAngle) && game::nativeOk(kDoorOpen) && game::nativeOk(kDoorShut); }
struct Hold { Vehicle car; int slot = 0; bool open = false; int tries = 0; double next = 0; };
std::vector<Hold> g_holds;  // panels still on their way
bool g_open = false;
void moveDoor(const Vehicle& car, int slot, bool open) {
    if (open) VEHICLE::SET_VEHICLE_DOOR_OPEN(car, slot, FALSE, FALSE);
    else VEHICLE::SET_VEHICLE_DOOR_SHUT(car, slot, FALSE);
}
// side -1 left, 1 right (as the driver looks), 0 all; how 0 shut, 1 open, 2 the other way round. How many panels.
int doors(const Vehicle& lead, int side, int how) {
    if (!isTrain(lead) || !doorsKnown()) return 0;
    struct P { Vehicle car; int slot; float a; };
    std::vector<P> list;
    const float h = game::heading(lead);
    for (const Vehicle& car : carsOf(lead)) {
        if (!isTrain(car)) continue;
        const float face = std::cos(game::heading(car) - h);
        const int turn = car == lead || face > .7f ? 1 : face < -.7f ? -1 : 0, count = panels(car);
        for (int s = 0; s < count; ++s) {
            if (side && (!turn || sideOf(car, count, s) != side * turn)) continue;
            const float a = angleOf(car, s);
            if (a >= 0.f) list.push_back({car, s, a});
        }
    }
    const bool any = std::any_of(list.begin(), list.end(), [](const P& p) {
        return p.a > .01f || std::any_of(g_holds.begin(), g_holds.end(), [&](const Hold& x) { return x.car == p.car && x.slot == p.slot && x.open; });
    });
    const bool open = how == 2 ? !any : how == 1;
    const double now = util::now();
    for (const P& p : list) {
        g_holds.erase(std::remove_if(g_holds.begin(), g_holds.end(), [&](const Hold& x) { return x.car == p.car && x.slot == p.slot; }), g_holds.end());
        moveDoor(p.car, p.slot, open);
        g_holds.push_back({p.car, p.slot, open, 0, now + 1.25});
    }
    if (open && !list.empty()) g_open = true;
    if (!open && !side) g_open = false;
    return int(list.size());
}
void doorsTick(double now) {
    for (size_t i = 0; i < g_holds.size();) {
        Hold& h = g_holds[i];
        bool done = !isTrain(h.car);
        if (!done && now >= h.next) {
            const float a = angleOf(h.car, h.slot);
            done = a < 0.f || (h.open ? a >= .99f : a <= .01f) || ++h.tries > 3 || (h.open && !stopped(h.car));
            if (!done) { moveDoor(h.car, h.slot, h.open); h.next = now + 1.25; }
        }
        if (done) g_holds.erase(g_holds.begin() + long(i)); else ++i;
    }
}
void doorsAsked(int side);

// ======== driving ========
Vehicle g_cab;               // the lead we're driving
bool g_cruise = false, g_back = false, g_noLimit = false;
int g_target = 25, g_cabinWant = 0, g_side = 0;
double g_lastPedal = 0, g_nextCruise = 0, g_nextSeat = 0, g_shutBy = 0;
float g_along = 0;
std::vector<Vehicle> g_lit;
struct Kicked { Ped p; Vehicle lead; float speed = 0; bool flag = false; double at = 0; };
Kicked g_kicked;             // the game's own driver of a train we took over: back to the wheel after us
struct Exit { bool on = false; Vehicle car; double since = 0, clear = -1; float along = 0; };
Exit g_exit;
struct Drop { bool on = false; Vector3 p{}; double until = 0; };
Drop g_drop;

bool holdSeat(const Ped& p, bool on) {  // flag 51: the game doesn't move them over to the wheel. True: changed
    if (!game::exists(p) || !game::nativeOk(kFlagGet) || !game::nativeOk(kFlagSet) || yes(PED::GET_PED_CONFIG_FLAG(p, 51)) == on) return false;
    PED::SET_PED_CONFIG_FLAG(p, 51, on ? TRUE : FALSE);
    return true;
}
float wanted() { return (g_back ? -1.f : 1.f) * kMph * float(g_target); }
void lightsOff() {
    for (const Vehicle& c : g_lit) if (isTrain(c)) { VEHICLE::SET_VEHICLE_INTERIORLIGHT(c, FALSE); VEHICLE::SET_VEHICLE_LIGHTS(c, 0); }
    g_lit.clear();
}
void cabinLights() {
    lightsOff();
    if (!g_cabinWant || !g_cab.valid()) return;
    if (!game::nativeOk(kCabin) || !game::nativeOk(kLights)) { g_cabinWant = 0; return util::notify("The train's lights can't be set in this game build"); }
    const bool metro = isMetro(g_cab);
    for (const Vehicle& c : carsOf(g_cab)) {
        VEHICLE::SET_VEHICLE_INTERIORLIGHT(c, g_cabinWant == 2);
        if (metro || !(c == g_cab)) VEHICLE::SET_VEHICLE_LIGHTS(c, g_cabinWant);  // these cars' lamps hang on the same switch
        g_lit.push_back(c);
    }
}
void driverBack() {  // the driver we moved to a passenger seat takes the wheel again
    const Kicked k = g_kicked;
    g_kicked = {};
    if (!alive(k.p)) return;
    if (k.flag) holdSeat(k.p, false);
    if (!isTrain(k.lead) || sitter(k.lead, -1).valid()) return;
    PED::SET_PED_INTO_VEHICLE(k.p, k.lead, -1);
    if (k.speed > 1.f) VEHICLE::SET_TRAIN_CRUISE_SPEED(k.lead, k.speed);
}
void letGo() {  // not driving any more
    if (!g_cab.valid()) return;
    if (g_cruise && isTrain(g_cab)) { const Ped d = sitter(g_cab, -1); if (!d.valid() || d == game::me()) VEHICLE::SET_TRAIN_CRUISE_SPEED(g_cab, 0.f); }
    lightsOff();
    g_cabinWant = 0;
    g_cruise = g_back = false;
    g_shutBy = 0;
    if (g_kicked.p.valid()) g_kicked.at = util::now() + 4.0;
    g_cab = {};
}
void takeCab(const Vehicle& lead) {
    if (g_cab == lead) return;
    letGo();
    g_exit = {};
    g_cab = lead;
    g_cruise = g_back = false;
    g_nextSeat = 0;
    util::notify("RT drives, LT brakes, L3 is the horn. Standing still: D-pad left and right work the doors, {Y} gets you out");
}
// Gas and brake, 0 to 255, as the triggers give them.
void pedals(unsigned lt, unsigned rt, double now) {
    const auto press = [](unsigned raw) { return raw <= 30 ? 0.f : float(raw - 30) / 225.f; };
    const double dt = now - g_lastPedal;
    g_lastPedal = now;
    if ((!press(lt) && !press(rt)) || dt <= 0 || dt > .25) return;
    const float is = ENTITY::GET_ENTITY_SPEED(g_cab);
    if (!std::isfinite(is)) return;
    if (g_cruise) { g_cruise = false; VEHICLE::SET_TRAIN_CRUISE_SPEED(g_cab, 0.f); }
    if (press(rt) && !press(lt) && g_open) doors(g_cab, 0, 0);  // it doesn't leave with its doors open
    const float rate = press(lt) > 0 ? -5.f * press(lt) : 2.5f * press(rt);
    float next = std::max(0.f, std::fabs(is) + rate * float(std::min(dt, .1)));
    if (!g_noLimit) next = std::min(next, 100.f * kMph);
    VEHICLE::SET_TRAIN_SPEED(g_cab, g_back ? -next : next);
}
bool shut(const Vehicle& lead) {
    if (!doorsKnown()) return true;
    for (const Vehicle& c : carsOf(lead)) for (int s = 0, n = panels(c); s < n; ++s) if (angleOf(c, s) > .1f) return false;  // a shut panel may rest a little open
    return true;
}
double g_lastCruise = 0;
void cruiseGo() {
    VEHICLE::SET_TRAIN_CRUISE_SPEED(g_cab, 0.f);  // with a cruise speed of its own the game holds back the speed we set
    g_nextCruise = 0;
    g_lastCruise = util::now();
}
void cruiseSet() {
    if (!g_cruise) { g_shutBy = 0; if (driving(g_cab)) brake(g_cab); return; }
    if (!driving(g_cab)) { g_cruise = false; return util::notify("Sit at the front of a train first"); }
    if (shut(g_cab)) { g_shutBy = 0; return cruiseGo(); }
    doors(g_cab, 0, 0);
    g_shutBy = util::now() + 5.0;
}
void cruiseTick(double now) {
    if (!g_cruise || now < g_nextCruise) return;
    if (g_shutBy) {
        g_nextCruise = now + .5;
        if (shut(g_cab)) { g_shutBy = 0; return cruiseGo(); }
        if (now > g_shutBy) { g_shutBy = 0; g_cruise = false; util::notify("A door won't shut. Cruise is off"); }
        return;
    }
    // The cruise speed alone doesn't move a train you sit in: it's held every frame, the way the gas does it.
    const double dt = now - g_lastCruise;
    g_lastCruise = now;
    const float is = ENTITY::GET_ENTITY_SPEED(g_cab), to = std::fabs(wanted());
    if (!std::isfinite(is) || dt <= 0) return;
    const float step = 2.5f * float(std::min(dt, .1));
    VEHICLE::SET_TRAIN_SPEED(g_cab, std::copysign(std::fabs(is) + std::clamp(to - std::fabs(is), -2.f * step, step), wanted()));
}
void horn() {
    if (!driving(g_cab)) return util::notify("Sit at the front of a train first");
    if (!game::nativeOk(kWhistle)) return util::notify("The horn isn't available in this game build");
    VEHICLE::_TRIGGER_TRAIN_WHISTLE(g_cab, int(util::joaat("passing")), TRUE, FALSE);
}
void doorsAsked(int side) {
    const Vehicle lead = g_cab.valid() ? g_cab : g_have ? g_train.lead : Vehicle{};
    if (!isTrain(lead)) return util::notify("Drive a train first");
    if (!stopped(lead)) return util::notify("Stop the train first");
    if (!doors(lead, side, 2)) util::notify("This train has no doors that open there");
}

// ======== getting out: solid ground beside the car, room to stand, nobody in the way ========
bool standable(engine::Handle owner) {
    if (!owner.valid()) return true;
    const Entity e = toEntity(owner);
    return game::exists(e) && yes(ENTITY::IS_ENTITY_AN_OBJECT(e)) && yes(ENTITY::IS_ENTITY_STATIC(e));
}
bool landing(const Vehicle& car, int side, float y, Vector3* out) {
    using engine::world::Probe;
    const Ped me = game::me();
    const auto cast = [&](engine::Vec3 a, engine::Vec3 b, engine::Vec3* at, engine::Handle* who) { return engine::world::probe(a, b, toHandle(me), at, who); };
    const engine::Vec3 base = toVec3(game::offset(car, float(side) * 3.f, y, 0.f));
    float first = 0;
    bool have = false;
    for (const auto& d : {engine::Vec3{0, 0, 0}, engine::Vec3{.28f, 0, 0}, engine::Vec3{-.28f, 0, 0}, engine::Vec3{0, .28f, 0}, engine::Vec3{0, -.28f, 0}}) {
        engine::Vec3 hit{};
        engine::Handle who{};
        const engine::Vec3 from{base.x + d.x, base.y + d.y, base.z + 2.25f};
        if (cast(from, {from.x, from.y, base.z - 1.5f}, &hit, &who) != Probe::Hit || !standable(who) || hit.z > base.z + 1.6f) return false;
        if (have && std::fabs(first - hit.z) > .18f) return false;
        if (!have) { first = hit.z; have = true; }
        if (cast({hit.x, hit.y, hit.z + .1f}, {hit.x, hit.y, hit.z + 2.f}, nullptr, nullptr) != Probe::Clear) return false;
    }
    *out = game::vec(base.x, base.y, first + 1.f);
    for (const Ped& o : game::pedsNear(me, 48)) if (game::exists(o) && game::dist(game::coords(o), *out) < .95f) return false;
    for (const Vehicle& o : game::vehiclesNear(me, 48)) {
        if (o == car || !game::exists(o)) continue;
        if (!isTrain(o)) { if (game::dist(game::coords(o), *out) < 3.2f) return false; continue; }
        const Vector3 at = localOf(o, *out);
        if (std::fabs(at.x) < 2.2f && std::fabs(at.y) < 14.f && std::fabs(at.z) < 5.f) return false;
    }
    return true;
}
bool besideCar(const Vehicle& car, float along) {  // Automatic: the higher ground of the two sides, which is the platform
    const float metroAt[] = {7.8f, 0.f, -7.8f}, locoAt[] = {along, along - 1.4f, along + 1.4f};
    const float* ys = isMetro(car) ? metroAt : locoAt;
    Vector3 best{};
    bool have = false;
    for (int side : {-1, 1}) {
        if ((g_side == 1 && side == 1) || (g_side == 2 && side == -1)) continue;
        for (int i = 0; i < 3; ++i) {
            Vector3 at{};
            if (!landing(car, side, ys[i], &at)) continue;
            if (!have || at.z > best.z + .3f) best = at, have = true;
            break;
        }
    }
    if (have) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), best, FALSE, FALSE, FALSE, -1.f);
    return have;
}
bool intoAisle(const Vehicle& car) {  // no ground beside a metro (a bridge): the aisle behind the cab
    using engine::world::Probe;
    const Ped me = game::me();
    for (float y : {7.71f, 2.5f, -2.5f}) {
        const engine::Vec3 from = toVec3(game::offset(car, -.22f, y, 2.14f));
        engine::Vec3 hit{};
        engine::Handle who{};
        if (engine::world::probe(from, {from.x, from.y, from.z - 1.85f}, toHandle(me), &hit, &who) != Probe::Hit || !(toEntity(who) == car)) continue;
        if (!(from.z - hit.z > .45f && from.z - hit.z < 1.8f)) continue;
        if (engine::world::probe({hit.x, hit.y, hit.z + .12f}, {hit.x, hit.y, hit.z + 1.9f}, toHandle(me), nullptr, nullptr) != Probe::Clear) continue;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, game::vec(hit.x, hit.y, hit.z + 1.f), FALSE, FALSE, FALSE, -1.f);
        return true;
    }
    return false;
}
void exitTick(double now) {
    if (!g_exit.on) return;
    const Ped me = game::me();
    if (now - g_exit.since > 5.0 || !alive(me) || !isTrain(g_exit.car) || !stopped(g_exit.car)) { g_exit = {}; return; }
    const bool clear = !game::vehicle().valid() && !exiting(me, g_exit.car) && !(game::nativeOk(kAttached) && ENTITY::GET_ENTITY_ATTACHED_TO(me).valid());
    if (!clear) { g_exit.clear = -1; return; }
    if (g_exit.clear < 0) { g_exit.clear = now; return; }
    if (now - g_exit.clear < .08) return;
    const Exit e = g_exit;
    g_exit = {};
    if (game::dist(game::coords(me), game::coords(e.car)) > 20.f) return;  // teleported away
    if (!besideCar(e.car, e.along) && !(isMetro(e.car) && intoAisle(e.car))) util::log("trains: no clear ground beside the train, the game's own way out stays");
}

// ======== away with it ========
int aboardCar(const std::vector<Vehicle>& cars) {
    const Vehicle v = game::vehicle();
    const Vector3 at = game::coords(game::me());
    for (size_t i = 0; i < cars.size(); ++i) {
        if (!game::exists(cars[i])) continue;
        if (v == cars[i]) return int(i);
        if (v.valid() || game::dist(at, game::coords(cars[i])) > 24.f) continue;
        const Vector3 q = localOf(cars[i], at);
        if (std::fabs(q.x) <= 1.55f && std::fabs(q.y) <= 13.f && q.z > .15f && q.z < 6.f) return int(i);
    }
    return -1;
}
void outOfSeat(const Ped& p) {
    if (game::nativeOk(kWarpOut)) PED::_WARP_PED_OUT_OF_VEHICLE(p);
    if (PED::GET_VEHICLE_PED_IS_USING(p, FALSE).valid()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
}
// The whole train at once, without waiting: everyone out of their seats, you beside it, then the game's own delete.
std::vector<Vehicle> removeNow() {
    if (!g_have) return {};
    const Train t = g_train;
    std::vector<Vehicle> cars = t.cars;
    if (cars.empty()) for (const Vehicle& c : chain(t.lead)) if (!in(t.before, c)) cars.push_back(c);
    g_have = false;
    g_train = {};
    g_exit = {};
    g_holds.clear();
    g_open = false;
    if (g_cab == t.lead) letGo();
    if (!game::exists(t.lead)) { util::log("trains: its front car is gone already"); return cars; }
    brake(t.lead);
    const Ped me = game::me();
    const int at = game::exists(me) ? aboardCar(cars) : -1;
    bool drop = false;
    Vector3 where{};
    for (const Vehicle& c : cars) for (int s = -1, n = std::max(1, seatsOf(c)); s < n; ++s) if (const Ped p = sitter(c, s); game::exists(p)) outOfSeat(p);
    if (at >= 0 && !besideCar(cars[size_t(at)], g_along)) { drop = true; where = game::coords(cars[size_t(at)]); where.z += 1.f; }
    Vehicle ref = t.lead;
    VEHICLE::DELETE_MISSION_TRAIN(reinterpret_cast<Any>(&ref));
    if (drop) {  // no ground beside it: onto the track it stood on
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, where, FALSE, FALSE, FALSE, -1.f);
        g_drop = {true, where, util::now() + 2.0};
    }
    util::log("trains: deleted a train of %d cars", int(cars.size()));
    return cars;
}
void dropTick(double now) {  // the seat can let go of you a moment later than asked
    if (!g_drop.on) return;
    if (now > g_drop.until || !alive(game::me())) { g_drop = {}; return; }
    if (game::vehicle().valid()) return;
    if (game::dist(game::coords(game::me()), g_drop.p) > 4.f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(game::me(), g_drop.p, FALSE, FALSE, FALSE, -1.f);
    g_drop = {};
}
bool removeWait(std::string* why) {  // worker
    const Train t = g_train;
    const std::vector<Vehicle> cars = removeNow();
    for (int i = 0; i < 20; ++i) {
        WAIT(100);
        if (std::none_of(cars.begin(), cars.end(), [](const Vehicle& v) { return game::exists(v); })) return true;
    }
    if (game::exists(t.lead) && !g_have) { g_train = t; g_have = true; }
    *why = "The train is still there. Try again";
    return false;
}
void deleteRow() {
    if (!g_have) return util::notify("You haven't spawned a train");
    if (g_busy) return util::notify("Wait a moment, a train is still being worked on");
    jobs::post("Deleting the train", [] {
        if (g_busy || !g_have) return;
        Job job;
        std::string why;
        util::notify("%s", removeWait(&why) ? "Train deleted" : why.c_str());
    });
}

// ======== spawning ========
std::vector<Spot> g_seen[2];  // where trains went by lately: other tracks, the metro's
void watchTracks(double now) {
    static double s_next = 0;
    if (now < s_next) return;
    s_next = now + .4;
    for (const Vehicle& v : game::vehiclesNear(game::me(), 48)) {
        if (!isTrain(v) || !isLead(game::modelOf(v)) || !ask(kOnTrack, v)) continue;
        auto& list = g_seen[isMetro(v)];
        const Vector3 p = game::coords(v);
        const auto old = std::find_if(list.begin(), list.end(), [&](const Spot& s) { return game::dist(s.p, p) < 2.f; });
        if (old != list.end()) { old->seen = now; continue; }
        if (list.size() >= 128) list.erase(list.begin());
        list.push_back({p, game::heading(v), now});
    }
}
Spot pick(bool metro) {  // a track seen there, else the place 6 m ahead, across your view: the game finds the rails itself
    const Ped me = game::me();
    const Vector3 aim = game::offset(me, 0.f, 6.f, 0.f), here = game::coords(me);
    const double now = util::now();
    Spot best{aim, std::remainder(game::heading(me) + 1.570796327f, 6.28318531f), now};
    float limit = 12.f;
    for (const Spot& s : g_seen[metro]) {
        const float d = game::dist(aim, s.p);
        if (now - s.seen > 300. || d >= limit || std::fabs(here.z - s.p.z) > 3.5f) continue;
        best = s;
        limit = d;
    }
    return best;
}
bool inWay(const Vector3& p, const Spot& s, bool rail, bool freight) {
    const float x = p.x - s.p.x, y = p.y - s.p.y, c = std::cos(s.yaw), n = std::sin(s.yaw), along = y * c - x * n, across = x * c + y * n;
    const float len = freight ? (rail ? 210.f : 185.f) : (rail ? 145.f : 110.f);
    return std::fabs(p.z - s.p.z) < 6.f && std::fabs(along) < len && std::fabs(across) < (rail ? 6.f : 3.5f);
}
bool clearTrack(const Spot& s, bool freight, const std::vector<Vehicle>& all, const std::vector<Vehicle>& skip) {
    const Ped me = game::me();
    if (inWay(game::coords(me), s, false, freight)) return false;
    for (const Vehicle& v : all) if (!in(skip, v) && isTrain(v) && inWay(game::coords(v), s, true, freight)) return false;
    for (const Vehicle& v : game::vehiclesNear(me, 96)) if (!in(skip, v) && game::exists(v) && !isTrain(v) && inWay(game::coords(v), s, false, freight)) return false;
    for (const Ped& p : game::pedsNear(me, 96)) if (game::exists(p) && inWay(game::coords(p), s, false, freight)) return false;
    return true;
}
bool onFoot() { return alive(game::me()) && !game::vehicle().valid(); }
bool sit(const Vehicle& v, int seat) {  // worker
    PED::SET_PED_INTO_VEHICLE(game::me(), v, seat);
    for (const double until = util::now() + 1.0; util::now() < until; WAIT(0)) if (sitter(v, seat) == game::me()) return true;
    return false;
}
const char* const kNoTrack = "No track here. Stand about 6 m from one and look across it";
// Worker. Empty: it stands on the rails, all its cars on.
std::string make(int kind) {
    const unsigned round = g_round;
    const bool freight = kind == kFreight;
    std::string why;
    if (!supported()) return "Trains need game build 1.0.2.1";
    if (g_waiting) return "The last train never came. Restart the game before you spawn another";
    if (!onFoot()) return "Get out first, and stand next to a track";
    if (g_have && !removeWait(&why)) return why;
    Plan plan;
    if (!readPlan(&plan, kind)) return "The game has no such train here";
    struct Models { std::vector<uint64_t> k; ~Models() { for (uint64_t m : k) game::releaseModel(m); } } models;
    for (uint64_t m : plan.keys) {
        if (std::find(models.k.begin(), models.k.end(), m) != models.k.end()) continue;
        models.k.push_back(m);
        if (!game::loadModel(m, 5000)) return "The train didn't load. Try again";
    }
    if (round != g_round || !onFoot()) return "Cancelled";
    const Spot spot = pick(kind == kMetro);
    const std::vector<Vehicle> before = allCars();
    if (!clearTrack(spot, freight, before, {})) return "Something is on the track. Wait until it's clear";
    if (!(vh::invoke<uint64_t>(kRoom, plan.config) & 0xFF)) return "The game has no room for another train right now";
    Vehicle lead{};
    if (!vspawn::missionTrain(plan.config, spot.p, spot.yaw, &lead, &why)) {
        g_waiting = vspawn::lastTimedOut();
        util::log("trains: %s: %s", kKindNames[kind], why.c_str());
        return g_waiting ? "The game is still making the train" : kNoTrack;
    }
    if (in(before, lead)) { util::log("trains: the game answered with a train that was there before"); return kNoTrack; }
    if (round != g_round) { g_late = lead; g_lateUntil = util::now() + 3.0; return "Cancelled"; }  // switched off meanwhile: tick() deletes it
    g_train = {plan, lead, {}, before, false};
    g_have = true;
    for (int i = 0; i < 10 && !game::exists(lead); ++i) WAIT(100);
    std::vector<Vector3> was;
    int still = 0;
    bool looked = false;
    const char* wrong = "The train didn't come together here. Try a straighter piece of track";
    for (int i = 0; i < (freight ? 65 : 40) && still < 10; ++i) {
        if (i) WAIT(200);
        if (round != g_round || !g_have || !(g_train.lead == lead)) return "Cancelled";  // off() took it
        const std::vector<Vehicle> cars = chain(lead);
        if (!complete(g_train, cars)) { still = 0; continue; }
        g_train.cars = cars;
        const Vector3 at = game::coords(lead);
        const float far_ = game::dist(at, spot.p);
        if (!looked) {
            looked = true;
            util::log("trains: %s, %d cars, %.0f m from where it was asked for", kKindNames[kind], int(cars.size()), far_);
            if (far_ > 60.f) { wrong = kNoTrack; break; }
            if (far_ > 18.f && !clearTrack({at, game::heading(lead), 0}, freight, before, cars)) { wrong = "Something is on the track. Wait until it's clear"; break; }
        }
        bool ok = inLine(g_train, cars);
        if (was.size() == cars.size()) for (size_t c = 0; c < cars.size(); ++c) ok = ok && game::dist(was[c], game::coords(cars[c])) < .15f;
        was.clear();
        for (const Vehicle& c : cars) was.push_back(game::coords(c));
        still = ok ? still + 1 : 0;
    }
    if (still < 10) { std::string no; removeWait(&no); return wrong; }
    for (const Vehicle& c : g_train.cars) ENTITY::SET_ENTITY_VISIBLE(c, TRUE);
    g_train.settled = true;
    return {};
}
void spawnRow(int kind) {
    if (g_busy) return util::notify("Wait a moment, a train is still being worked on");
    jobs::post("Spawning a train", [kind] {
        if (g_busy) return;
        Job job;
        const unsigned round = g_round;
        const std::string no = make(kind);
        if (!no.empty()) return util::notify("%s", no.c_str());
        if (g_outside || !onFoot() || round != g_round) return util::notify("%s ready. Press {Y} at its front to drive it", kKindNames[kind]);
        if (sit(g_train.lead, -1)) takeCab(g_train.lead);
        else util::notify("The train is here, but you didn't get in. Press {Y} at its front");
    });
}

// ======== taking a train over ========
// Its driver to a free passenger seat, in this car or the next ones. Worker.
bool moveDriver(const Ped& driver, const Vehicle& lead, const std::vector<Vehicle>& cars, bool* flag) {
    *flag = holdSeat(driver, true);
    for (const Vehicle& c : cars)
        for (int s = 0, n = seatsOf(c); s < n - 1; ++s) {
            if (sitter(c, s).valid() || !yes(VEHICLE::IS_VEHICLE_SEAT_FREE(c, s))) continue;
            PED::SET_PED_INTO_VEHICLE(driver, c, s);
            int sure = 0;
            for (const double until = util::now() + 1.5; util::now() < until; WAIT(0)) {
                sure = sitter(c, s) == driver && !sitter(lead, -1).valid() ? sure + 1 : 0;
                if (sure >= 2) return true;
            }
            if (!(sitter(lead, -1) == driver)) break;  // on their way somewhere: don't push them about any more
        }
    return !sitter(lead, -1).valid();
}
std::string takeOver(const Vehicle& lead) {  // worker. Empty: you're driving it
    if (!alive(game::me()) || !isTrain(lead)) return "No train there";
    if (driving(lead)) { takeCab(lead); return {}; }
    if (game::vehicle().valid()) return "Get out first";
    const Ped driver = sitter(lead, -1);
    Kicked k{driver, lead, ENTITY::GET_ENTITY_SPEED(lead)};
    if (driver.valid()) {
        if (yes(PED::IS_PED_A_PLAYER(driver))) return "Its driver can't be moved";
        if (!moveDriver(driver, lead, carsOf(lead), &k.flag)) {
            if (k.flag) holdSeat(driver, false);
            if (!stopped(lead)) return "No free seat for its driver. Wait until it stands still";
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(driver, FALSE, FALSE);
            for (const double until = util::now() + 1.5; util::now() < until && sitter(lead, -1).valid(); ) WAIT(0);
            k.flag = false;
            if (sitter(lead, -1).valid()) return "Its driver won't leave the seat";
        }
    }
    if (!isTrain(lead) || !alive(game::me()) || !sit(lead, -1)) { if (driver.valid()) { g_kicked = k; driverBack(); } return "You didn't get in. Try again"; }
    takeCab(lead);
    if (driver.valid()) g_kicked = k;
    return {};
}
Vehicle nearestTrain(float within) {
    const Vector3 at = game::coords(game::me());
    Vehicle best;
    for (const Vehicle& v : allCars()) {
        const float d = game::dist(game::coords(v), at);
        if (d < within && isTrain(v)) within = d, best = v;
    }
    return best;
}
void takeOverJob(const Vehicle& lead) {
    if (g_busy) return;
    jobs::post("Getting into the train", [lead] {
        if (g_busy) return;
        Job job;
        const std::string no = takeOver(lead);
        if (!no.empty()) util::notify("%s", no.c_str());
    });
}
void driveNearest() {
    if (!supported()) return util::notify("Trains need game build 1.0.2.1");
    if (driving(g_cab)) return util::notify("You're driving one already");
    const Vehicle lead = leadOf(nearestTrain(60.f));
    if (!lead.valid() || !isLead(game::modelOf(lead))) return util::notify("No train within 60 m");
    takeOverJob(lead);
}
void getOut() {
    const Vehicle v = game::vehicle();
    if (!isTrain(v)) return util::notify("You're not in a train");
    g_cruise = false;
    if (driving(v)) brake(v);
    jobs::post("Getting out of the train", [v] {
        for (const double until = util::now() + 3.0; util::now() < until && !stopped(v); ) WAIT(0);
        if (!game::exists(v) || !(game::vehicle() == v)) return;
        if (!stopped(v)) return util::notify("The train is still moving");
        TASK::TASK_LEAVE_ANY_VEHICLE(game::me(), 0, 0);
        for (const double until = util::now() + 4.0; util::now() < until && game::vehicle().valid(); ) WAIT(0);
        if (game::vehicle() == v) outOfSeat(game::me());
    });
}
void trainTick(double now) {
    if (g_late.valid()) {
        if (game::exists(g_late)) {
            util::log("trains: one the game made late, deleted");
            VEHICLE::DELETE_MISSION_TRAIN(reinterpret_cast<Any>(&g_late));
            g_late = {};
        } else if (now > g_lateUntil) g_late = {};
    }
    static double s_look = 0;
    if (g_have && !g_busy && now >= s_look) {
        s_look = now + .5;
        if (!game::exists(g_train.lead)) { util::log("trains: ours is gone (the game took it)"); g_have = false; g_train = {}; g_holds.clear(); g_open = false; }
    }
    dropTick(now);
    exitTick(now);
    if (g_kicked.p.valid() && g_kicked.at > 0 && now > g_kicked.at && !g_cab.valid()) driverBack();
    if (!g_have && !g_cab.valid()) return;
    readPad();
    if (g_have && !g_cab.valid() && !g_busy && driving(g_train.lead)) takeCab(g_train.lead);
    if (g_cab.valid()) {
        if (!driving(g_cab)) {
            const Vehicle was = g_cab;
            letGo();
            if (alive(game::me()) && isTrain(was) && ENTITY::GET_ENTITY_SPEED(was) < .5f && !g_drop.on) g_exit = {true, was, now, -1, g_along};
            return;
        }
        if (now >= g_nextSeat) { g_nextSeat = now + .5; const float y = localOf(g_cab, game::coords(game::me())).y; if (std::fabs(y) < 15.f) g_along = std::clamp(y, -6.f, 6.f); }
        pedals(g_in.lt, g_in.rt, now);
        cruiseTick(now);
        const bool plain = !(g_in.b & (kLB | kRB));
        if (plain && g_in.hit(kL3)) horn();
        if (!ui::isOpen() && !g_cruise && stopped(g_cab)) {
            if (plain) pads::block(VH_BLOCK_PAD_NAV);  // the D-pad is the doors' while it stands
            if (plain && g_in.hit(kLeft)) doorsAsked(-1);
            else if (plain && g_in.hit(kRight)) doorsAsked(1);
        }
    } else if (!g_busy && !g_exit.on && !g_drop.on && g_in.hit(kY) && onFoot() && game::exists(g_train.lead)) {  // Y beside the front of our own train: in
        const Vector3 at = localOf(g_train.lead, game::coords(game::me()));
        if (std::fabs(at.x) < 5.f && at.y > -10.f && at.y < 14.f && std::fabs(at.z) < 4.f) {
            const auto cars = game::nearbyVehicles(5.f, 12);
            if (std::all_of(cars.begin(), cars.end(), [](const Vehicle& v) { return isTrain(v); })) takeOverJob(g_train.lead);
        }
    }
}
#include "ported_trains_car.inl"
#include "ported_trains_menu.inl"
}  // namespace

void install() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    vspawn::nocatTrainLate = [](const Entity& lead) {
        g_waiting = false;
        if (lead.valid()) { g_late = lead; g_lateUntil = util::now() + 3.0; }
    };
    game::nocatTrainHas = [](const Entity& e) { return g_have && (e == g_train.lead || in(g_train.cars, e)); };
    game::nocatTrainDelete = [](const Entity& e) {  // 0 not ours, 1 the whole train is gone, -1 no: you're in it (Clear Area while you drive)
        if (!g_have || (!(e == g_train.lead) && !in(g_train.cars, e))) return 0;
        if (aboardCar(g_train.cars) >= 0 || game::vehicle() == g_train.lead) return -1;
        removeNow();
        return 1;
    };
    rows();
    util::onPluginUnload(&off);
}
void tick(double now) {
    const bool page = ui::isOpen() && g_page >= 0 && (ui::currentMenu() == g_page || ui::currentMenu() == g_seatPage);
    if (!page && !g_have && !g_cab.valid() && !g_late.valid() && !g_exit.on && !g_drop.on && !g_kicked.p.valid() && g_holds.empty() && !carLive()) return;
    if (!game::exists(game::me())) return;  // no natives before you are in the world
    if (page && ui::currentMenu() == g_page) watchTracks(now);
    trainTick(now);
    if (!g_holds.empty()) doorsTick(now);
    carTick(now);
}
void off() {
    ++g_round;
    g_outside = g_noLimit = false;
    g_side = 0;
    g_target = 25;
    if (game::exists(game::me())) {
        if (g_have) removeNow();
        if (g_cab.valid()) {  // a train of the game's own: it stands still, and you can get out
            if (driving(g_cab)) brake(g_cab);
            letGo();
        }
        if (g_kicked.p.valid()) driverBack();
        if (g_late.valid() && game::exists(g_late)) VEHICLE::DELETE_MISSION_TRAIN(reinterpret_cast<Any>(&g_late));
        for (const Hold& h : g_holds) if (h.open && isTrain(h.car)) moveDoor(h.car, h.slot, false);
        carOff();
    }
    g_late = {};
    g_holds.clear();
    g_open = g_cruise = g_back = false;
    g_seen[0].clear();
    g_seen[1].clear();
}
}  // namespace nocat::ported_trains
