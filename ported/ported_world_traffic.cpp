// The streets' half of ported_world.cpp: drivers who wait in line behind you, and Smart Traffic. Both on World > Traffic & Peds.
//   Cars Wait Behind You   Wait Your Turn, dydrmr, 39a5cde (MIT)              github.com/dydrmr/WaitYourTurn
//                          core/scene.h, core/scene.cpp and vicehook/game.cpp; its debug view is left out
//   Smart Traffic          Kronos True Traffic, KronosQC, 5362a57 (MIT)       github.com/KronosQC21/Kronos-True-Traffic
//                          its logic.h, lanes.cpp, traffic.cpp and sound.cpp; its police ticket is left out. Takes the place of the one from
//                          1f6e7d7 in ported_modes2.cpp: the same page, new rows
// The licences are in licenses/ported/world.txt.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

extern "C" int nocatAll(int kind, Entity* out, int cap);  // pools.cpp: 0 peds, 1 vehicles
namespace nocat::ported_world {
namespace {
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
}  // namespace

// ==== Cars Wait Behind You (Wait Your Turn) ====
namespace wait {
namespace world {

// A car or a person in the game.
struct Id {
    uint64_t a = 0, b = 0;
    bool operator==(const Id& o) const { return a == o.a && b == o.b; }
};

// Where a car is and which way it faces (a unit vector on the ground plane).
struct Pose {
    float x = 0, y = 0, z = 0;
    float forwardX = 0, forwardY = 1;
    float speed = 0;
};

struct Player {
    bool driving = false;  // at the wheel, and nothing (a wanted level, say) that should let traffic go
    Pose pose;
};

struct Car {
    Id id;
    Pose pose;
    bool traffic = false;     // ordinary traffic: an NPC at the wheel, not police, not a mission's, not after the player
    bool atRedLight = false;  // the game says its driver is held at a red light
};

}  // namespace world

namespace scene {

// What the game says about the light at the player's side of the junction.
enum class Light { Unknown, Green, Amber, Red };

// How near a driver held at a red light has to be to say something about the player's light.
constexpr float kWitnessRange = 25.0f;

struct Settings {
    float stopSpeed = 1.0f;         // the player counts as stopped below this...
    float goSpeed = 2.0f;           // ...until they go faster than this
    float laneHalfWidth = 1.8f;     // how far to the side a car's centre may be and still be in the player's lane
    float aheadRange = 14.0f;       // a car in front counts up to here, centre to centre
    float honkRange = 50.0f;        // drivers are quiet this far back
    float honkGraceSeconds = 2.0f;  // they stay quiet this long after the way is clear...
    float passGraceSeconds = 5.0f;  // ...and wait behind the player this long
    float stopSignSeconds = 30.0f;  // at a stop sign they do both for at most this long, from when the player stops
};

// One update's findings.
struct Findings {
    bool stopped = false;
    bool carAhead = false;
    float carAheadDistance = 0;
    int ownLaneAtRed = 0;    // drivers the game holds at a red light, in the player's lane...
    int nextLanesAtRed = 0;  // ...and in the lanes beside it
    bool red = false;        // the verdict from the light and those drivers together
    bool atCrossing = false; // the railroad crossing in front of the player is closed
    bool atStopSign = false; // the player is first in line at a stop sign...
    float stopSignLeft = 0;  // ...and the others put up with it for so many seconds more
    bool heldUp = false;     // the player has stopped for a light, a crossing, a stop sign or a car in front
    bool noHonking = false;  // held up, or only just not any more
    bool noPassing = false;  // the same, with its own time
};

class Scene {
public:
    explicit Scene(Settings settings = {}) : settings_(settings) {}

    // Once a frame. `cars` are all cars near the player, with and without a driver. `crossingClosed`: a train
    // is about to pass the railroad crossing ahead, or does. `stopSign`: the player's road has one right here. Nothing
    // tells when it is the player's turn, so it counts for a set time.
    const Findings& update(const world::Player& player, const std::vector<world::Car>& cars, Light light,
                           uint32_t nowMs, bool crossingClosed = false, bool stopSign = false);
    const Findings& findings() const { return now_; }
    Settings& settings() { return settings_; }
    // The cars whose drivers have to be quiet now.
    const std::vector<world::Id>& quiet() const { return quiet_; }

private:
    void look(const world::Pose& player, const std::vector<world::Car>& cars, Light light);

    Settings settings_;
    Findings now_;
    uint32_t heldUpAt_ = 0;  // when the player was last held up, while either of the two still lasts
    bool closedSeen_ = false;    // the crossing has been closed since the player stopped...
    uint32_t closedAt_ = 0;  // ...and this is when it last was
    bool signSeen_ = false, signOver_ = false;  // the player has stood first at a stop sign since they stopped, and for too long
    uint32_t signAt_ = 0;    // when that began
    std::vector<world::Id> quiet_;
};

}  // namespace scene

namespace scene {
namespace {

constexpr float kSameWay = 0.82f;       // cosine of 35 degrees
constexpr float kMaxHeight = 3.0f;      // further up or down is another road
constexpr float kNextLanes = 5.5f;      // how far to the side the lanes beside the player's reach
constexpr float kStillSpeed = 0.5f;
constexpr float kQueueSpeed = 3.0f;     // a car in front that is faster than this is driving off
constexpr float kInFront = 3.0f;        // nearer than this it is beside the player: two cars can't be in one place
constexpr uint32_t kOpenAgainMs = 1000;    // not seen closed for this long, a crossing is open again
constexpr float kWitnessAhead = 15.0f;  // further on is past the junction

// Where a car is, seen from the player's.
struct Relative {
    float ahead, side, up;
    float sameWay;  // 1: facing the player's way, -1: the opposite way
};

Relative relativeTo(const world::Pose& player, const world::Pose& car) {
    const float dx = car.x - player.x, dy = car.y - player.y;
    return {dx * player.forwardX + dy * player.forwardY, std::fabs(dx * player.forwardY - dy * player.forwardX),
            std::fabs(car.z - player.z), player.forwardX * car.forwardX + player.forwardY * car.forwardY};
}

}  // namespace

const Findings& Scene::update(const world::Player& player, const std::vector<world::Car>& cars, Light light,
                              uint32_t nowMs, bool crossingClosed, bool stopSign) {
    Findings before = now_;
    now_ = {};
    quiet_.clear();
    if (!player.driving) {
        closedSeen_ = signSeen_ = signOver_ = false;
        return now_;
    }

    now_.stopped = player.pose.speed < (before.stopped ? settings_.goSpeed : settings_.stopSpeed);
    if (now_.stopped) {
        look(player.pose, cars, light);
        if (crossingClosed) {
            closedSeen_ = true;
            closedAt_ = nowMs;
        }
        // An open crossing is no reason to wait. A single look can miss the thin arm.
        now_.atCrossing = closedSeen_ && nowMs - closedAt_ < kOpenAgainMs;
        now_.atStopSign = stopSign && !now_.carAhead;
        if (now_.atStopSign && !signSeen_) {
            signSeen_ = true;
            signAt_ = nowMs;
        }
        if (now_.atStopSign && !signOver_) {
            now_.stopSignLeft = std::max(0.0f, settings_.stopSignSeconds - static_cast<float>(nowMs - signAt_) / 1000);
            // The time is up: they may honk and pass right now, without the times that follow a clear way.
            if (now_.stopSignLeft <= 0) {
                signOver_ = true;
                before.noHonking = before.noPassing = false;
            }
        }
        now_.heldUp = now_.heldUp || now_.atCrossing || now_.stopSignLeft > 0;
    } else {
        closedSeen_ = signSeen_ = signOver_ = false;
    }
    if (now_.heldUp) heldUpAt_ = nowMs;
    const float clearFor = static_cast<float>(nowMs - heldUpAt_) / 1000;
    now_.noHonking = now_.heldUp || (before.noHonking && clearFor < settings_.honkGraceSeconds);
    now_.noPassing = now_.heldUp || (before.noPassing && clearFor < settings_.passGraceSeconds);

    if (!now_.noHonking) return now_;
    // By distance and not by lane, so that the road may bend. Oncoming drivers have nothing to honk about.
    for (const world::Car& car : cars) {
        const Relative at = relativeTo(player.pose, car.pose);
        if (car.traffic && at.ahead < 0 && at.sameWay > 0 && std::hypot(at.ahead, at.side) < settings_.honkRange)
            quiet_.push_back(car.id);
    }
    return now_;
}

// Why the player stands still.
void Scene::look(const world::Pose& player, const std::vector<world::Car>& cars, Light light) {
    for (const world::Car& car : cars) {
        const Relative at = relativeTo(player, car.pose);
        if (at.up >= kMaxHeight) continue;
        const bool ownLane = at.side < settings_.laneHalfWidth;
        // Going the player's way, or standing in the way however it is turned.
        const bool queued = (at.sameWay > kSameWay && car.pose.speed < kQueueSpeed) || car.pose.speed < kStillSpeed;
        if (ownLane && queued && at.ahead > kInFront && at.ahead < settings_.aheadRange &&
            (!now_.carAhead || at.ahead < now_.carAheadDistance)) {
            now_.carAhead = true;
            now_.carAheadDistance = at.ahead;
        }
        if (car.traffic && car.atRedLight && at.sameWay > kSameWay && at.ahead < kWitnessAhead &&
            at.ahead > -kWitnessRange) {
            if (ownLane)
                ++now_.ownLaneAtRed;
            else if (at.side < kNextLanes)
                ++now_.nextLanesAtRed;
        }
    }
    // The next lanes may have a light of their own (a turn arrow), so they only count when the light can't be read.
    now_.red = light == Light::Red || now_.ownLaneAtRed > 0 || (light == Light::Unknown && now_.nextLanesAtRed > 0);
    // Who stops at an amber light waits for the red, and the cars behind would go round until then.
    now_.heldUp = now_.red || now_.carAhead || light == Light::Amber;
}

}  // namespace scene

// ---- Everything that asks the game ----
namespace {

constexpr uint32_t kRefreshMs = 333;
constexpr uint32_t kSpreadMs = 250;   // a list's cars are looked at over this long
constexpr uint32_t kLocateMs = 100;
constexpr int kMostCalls = 80;        // to the game in one frame for looking at cars, about eight near ones
constexpr size_t kHornsAFrame = 3;
constexpr uint32_t kLightMs = 200;
constexpr float kLookAhead = 8.0f;  // from the middle of the player's car towards the stop line
constexpr uint32_t kRepeatMs = 1000;  // what is switched off or on is told to the game again after this

constexpr uint64_t kJunctionIdAt = 0x59B3347D71B7FBF2ull;     // (coords, int* id) -> bool
constexpr uint64_t kJunctionEntranceAt = 0x9504A68AF6E55DABull;  // (id, coords) -> the entrance within 30 m, or -1
constexpr uint64_t kJunctionEntranceInfo = 0xC20997AF2658F6ADull;  // (id, entrance, 0x40-byte struct*) -> bool
constexpr uint64_t kStopHorn = 0xF11E7CCD193A47CCull;         // (vehicle)
constexpr uint64_t kStopSpeaking = 0xAADF1C2C629B28BFull, kSpeechDisabled = 0x95D3C0006CD3D2F6ull;
constexpr uint64_t kStopSpeech = 0x90F124F047413F35ull;
constexpr int kSeats = 4;  // the driver's is -1
constexpr uint64_t kSetHornEnabled = 0xF7A6B2F189297C3Eull;
constexpr uint64_t kStoppedAtLights = 0xA6F8F9EADD35F464ull;
constexpr uint64_t kForceOthersToStop = 0x45EDAF98C943DDEDull;  // SET_VEHICLE_WILL_FORCE_OTHER_VEHICLES_TO_STOP(vehicle, on)
// In that struct: the entrance's place first, then this.
constexpr int kInfoHeading = 0x10 / 4;  // degrees, the way cars drive in
constexpr int kInfoLight = 0x30 / 4;    // 0 green, 1 amber, 2 red, 3 none
constexpr float kSameDirection = 0.6f;

// The crossing.
constexpr uint64_t kGateModels[] = {0xF4E2F709C3C8A837ull, 0x542481A9CAEF9406ull, 0xBDD70A07B5CBEAAFull};  // prop_am_barrier_train_01a, b, c
// A drawbridge's gates are of other models: prop_am_barrier_bridge_01a_r, b_l, b_r, c_r, a_l, c_l.
constexpr uint64_t kBridgeGateModels[] = {0x7D893C06583C94EAull, 0x913C7345011FF3BFull, 0xE841789F4AE6D65Cull, 0x4A791538CEDCC2E5ull,
                                          0xB2A8CF3979A35C15ull, 0x57190221094D24CFull};
constexpr uint64_t kNodeHasFlag = 0x6A8C223DC7097FB8ull;     // (id, bit below 25) -> bool
constexpr uint64_t kFindNode = 0x079672557DDCDDD8ull;        // (struct*) -> node id
constexpr uint64_t kNodeValid = 0x0B0F4C34A7D65FD5ull;       // (id) -> bool
constexpr uint64_t kNodePosition = 0xDB211E0471728D00ull;    // (id, 16-byte aligned coords*)
constexpr uint64_t kModelOf = 0x6DEF2C9A2589560Cull;         // (entity) -> model key
constexpr uint64_t kIsTrain = 0x3E120E8B03F73707ull;         // (model key) -> bool
constexpr uint64_t kRay = 0x5CE1AA79C886F927ull;             // (from, to, flags, ignored entity, options) -> handle
constexpr uint64_t kRayResult = 0xAEF704E212175383ull;       // (handle, hit*, end*, normal*, entity*, bool) -> 2 when done
constexpr int kNodeWater = 3, kNodeJunction = 4, kNodeStop = 29, kNodeRailwayCrossing = 34, kNodeDrawbridge = 37;  // bits of the game's ePathNodeFlags
// Set on the road nodes of a drawbridge or a railroad crossing while it is closed to cars: some 15 s before a bridge's gate is down.
constexpr int kNodeBridgeClosed = 21, kNodeCrossingClosed = 18;
constexpr float kGatePost = 1.2f;  // a ray this near the foot of a bridge's gate hit its post, which stands there when it is open too
constexpr uint32_t kCrossingMs = 500, kRayMs = 200, kTrainMs = 500;
constexpr float kTrainClose = 60.0f, kTrainAround = 150.0f, kTrainHeight = 10.0f;
constexpr float kCrossingAhead = 25.0f, kCrossingSide = 12.0f, kCrossingHeight = 4.0f;
constexpr uint32_t kStopSignMs = 500;
constexpr float kSignAhead = 14.0f, kSignBehind = 8.0f, kSignSide = 8.5f;  // from the middle of the player's car
constexpr float kJunctionsAround = 12.0f;
constexpr float kSignToEntrance = 15.0f, kSignAtEntrance = 6.0f, kSignToJunction = 24.0f, kJunctionSide = 10.0f, kPastSign = 1.0f;
// From the middle of the player's car. At a drawbridge the line to stop at is further from the gate than at a crossing.
constexpr float kRayLength = 25.0f, kTrainGateReach = 16.0f;
constexpr int kRays = 8;
constexpr float kLowestRay = 0.0f, kRayStep = 0.15f;  // above the middle of the car, so about 0.45 to 1.5 m above the road

struct Point { float x = 0, y = 0, z = 0; };

float floatAt(const uint32_t* words, int index) {
    float value;
    std::memcpy(&value, words + index, sizeof(value));
    return value;
}
Entity entityOf(const world::Id& id) {
    Entity e;
    e.a = id.a;
    e.b = id.b;
    return e;
}
world::Id idOf(const Entity& e) { return {e.a, e.b}; }
Vector3 vectorOf(float x, float y, float z) { return ::game::vec(x, y, z); }
bool exists(const Entity& e) { return yes(ENTITY::DOES_ENTITY_EXIST(e)); }

world::Pose poseOf(Entity e, const Vector3& at) {
    const Vector3 forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    world::Pose pose;
    pose.x = at.x;
    pose.y = at.y;
    pose.z = at.z;
    const float length = std::sqrt(forward.x * forward.x + forward.y * forward.y);
    if (length > 0.01f) {
        pose.forwardX = forward.x / length;
        pose.forwardY = forward.y / length;
    }
    pose.speed = ENTITY::GET_ENTITY_SPEED(e);
    return pose;
}
world::Pose poseOf(Entity e) { return poseOf(e, ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

// Every vehicle in the game, from our own reading of its pool (Wait Your Turn puts two of ViceHook's lists together).
void vehicles(std::vector<Entity>& out) {
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i)
        if (all[i].valid()) out.push_back(all[i]);
}

// An ordinary driver. Police with the siren on, mission cars and anyone fleeing or after the player go where they like.
bool isTraffic(Vehicle vehicle, Ped me) {
    const Ped driver = VEHICLE::GET_DRIVER_OF_VEHICLE(vehicle);
    return driver.valid() && driver != me && !yes(PED::IS_PED_DEAD_OR_DYING(driver, TRUE)) && ::game::streetEntity(vehicle) &&
           !yes(VEHICLE::IS_VEHICLE_SIREN_ON(vehicle)) && !yes(PED::IS_PED_FLEEING(driver)) && !yes(PED::IS_PED_IN_COMBAT(driver, me));
}

uint32_t timeMs() { return static_cast<uint32_t>(MISC::GET_GAME_TIMER()); }

world::Player readPlayer() {
    world::Player player;
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return player;
    const Vehicle vehicle = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!vehicle.valid() || VEHICLE::GET_DRIVER_OF_VEHICLE(vehicle) != me) return player;
    player.pose = poseOf(vehicle);
    player.driving = PLAYER::GET_PLAYER_WANTED_LEVEL(me) <= 0;
    return player;
}

// The junction natives have no names, so a fault in one of them only switches the lights and signs off.
bool g_canReadLight = true;
template <class F> bool careful(F&& ask) {
    if (!g_canReadLight) return false;
    NC_TRY { return ask(); } NC_EXCEPT(0) {
        g_canReadLight = false;
        util::log("cars wait: asking about a junction faulted: traffic lights aren't read any more");
        return false;
    }
    return false;
}
bool junctionAt(const Vector3& at, int* id) {
    return careful([&] {
        alignas(16) int out[8] = {};
        const bool ok = vh::invoke<bool>(kJunctionIdAt, at, reinterpret_cast<Any>(out));
        *id = out[0];
        return ok;
    });
}
int entranceAt(int id, const Vector3& at) {
    int index = -1;
    careful([&] { index = vh::invoke<int>(kJunctionEntranceAt, id, at); return true; });
    return index;
}
bool entranceInfo(int id, int entrance, uint32_t (&info)[16]) {
    return careful([&] {
        alignas(16) uint32_t out[64] = {};  // more room than the 0x40 bytes it needs
        if (!vh::invoke<bool>(kJunctionEntranceInfo, id, entrance, reinterpret_cast<Any>(out))) return false;
        std::memcpy(info, out, sizeof(info));
        return true;
    });
}

// All cars near the player, parked and police ones too (Car::traffic says which are ordinary traffic). They are listed and
// their drivers checked three times a second, and positions are read ten times; in between the cars are moved along by
// their speed. The work is spread over the frames: all of it in one frame could make the game stutter.
class Traffic {
public:
    // Up to `range` metres away. `askAtRed`: fill in Car::atRedLight for the cars that are near enough to matter.
    // After clear() it takes a few frames until all are there, the nearest first.
    const std::vector<world::Car>& read(const world::Player& player, float range, bool askAtRed, uint32_t nowMs);
    void clear();

private:
    void list();
    int check(const world::Id& id, const world::Pose& player, float range, bool askAtRed, uint32_t nowMs);
    void forget(size_t index);

    std::vector<world::Car> cars_;
    std::vector<uint32_t> locatedAt_;  // when each of them was last read
    std::vector<world::Id> waiting_;   // the last list; those from next_ on are still to be checked
    size_t next_ = 0;
    bool fresh_ = false, hurry_ = false;
    uint32_t listedAt_ = 0, movedAt_ = 0;
};

void Traffic::clear() {
    cars_.clear();
    locatedAt_.clear();
    waiting_.clear();
    next_ = 0;
    fresh_ = false;
}

void Traffic::forget(size_t index) {
    cars_.erase(cars_.begin() + index);
    locatedAt_.erase(locatedAt_.begin() + index);
}

// Which cars to look at next.
void Traffic::list() {
    const world::Id mine = idOf(PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE));
    std::vector<Entity> found;
    vehicles(found);
    waiting_.clear();
    next_ = 0;
    for (const world::Car& car : cars_) waiting_.push_back(car.id);  // those known already come along
    const size_t known = waiting_.size();
    for (const Entity& e : found) {
        const world::Id id = idOf(e);
        if (!(id == mine) && std::find(waiting_.begin(), waiting_.begin() + known, id) == waiting_.begin() + known) waiting_.push_back(id);
    }
}

// All there is to know about one car. Gives about how many calls to the game it took.
int Traffic::check(const world::Id& id, const world::Pose& player, float range, bool askAtRed, uint32_t nowMs) {
    const Entity e = entityOf(id);
    const size_t index = std::find_if(cars_.begin(), cars_.end(), [&](const world::Car& c) { return c.id == id; }) - cars_.begin();
    const bool there = exists(e);
    const Vector3 at = there ? ENTITY::GET_ENTITY_COORDS(e, FALSE) : Vector3{};
    const float distance = std::hypot(at.x - player.x, at.y - player.y);
    if (!there || distance > range) {
        if (index < cars_.size()) forget(index);
        return 2;
    }
    world::Car car{id, poseOf(e, at), isTraffic(e, PLAYER::PLAYER_PED_ID()), false};
    car.atRedLight = askAtRed && car.traffic && distance <= scene::kWitnessRange && ::game::nativeOk(kStoppedAtLights) &&
                     yes(VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(e));
    if (index == cars_.size()) {
        cars_.push_back(car);
        locatedAt_.push_back(nowMs);
    } else {
        cars_[index] = car;
        locatedAt_[index] = nowMs;
    }
    return 11;
}

const std::vector<world::Car>& Traffic::read(const world::Player& player, float range, bool askAtRed, uint32_t nowMs) {
    const float seconds = static_cast<float>(nowMs - movedAt_) / 1000;
    movedAt_ = nowMs;
    for (world::Car& car : cars_) {
        car.pose.x += car.pose.forwardX * car.pose.speed * seconds;
        car.pose.y += car.pose.forwardY * car.pose.speed * seconds;
    }

    if (!fresh_ || (next_ == waiting_.size() && nowMs - listedAt_ >= kRefreshMs)) {
        hurry_ = !fresh_;
        list();
        fresh_ = true;
        listedAt_ = nowMs;
    }
    // Evenly over the time until the next list, but the first one as fast as the most calls in a frame allow.
    const size_t due = hurry_ ? waiting_.size()
                              : std::min(waiting_.size(), waiting_.size() * (nowMs - listedAt_) / kSpreadMs + 1);
    for (int calls = 0; next_ < due && calls < kMostCalls; ++next_)
        calls += check(waiting_[next_], player.pose, range, askAtRed, nowMs);

    // Each car has its own time to be read again, so they don't all come up in the same frame.
    for (size_t i = cars_.size(); i-- > 0;) {
        if (nowMs - locatedAt_[i] < kLocateMs) continue;
        const Entity e = entityOf(cars_[i].id);
        if (!exists(e)) {
            forget(i);
            continue;
        }
        cars_[i].pose = poseOf(e);
        locatedAt_[i] = nowMs;
    }
    return cars_;
}

// The light at the player's side of the junction ahead, read five times a second.
class Junction {
public:
    scene::Light read(const world::Player& player, uint32_t nowMs);
    void clear();
    // The entrance's place. FALSE without an entrance for the player's direction.
    bool position(Point* out) const;
    // The place of the entrance when it is one for oncoming cars: the player is on that road on the way out. FALSE otherwise.
    bool oncoming(Point* out) const;

private:
    bool lookUp(const world::Pose& player, float ahead);
    bool fresh_ = false;
    uint32_t readAt_ = 0;
    int state_ = -1;
    uint32_t info_[16] = {};
    bool ours_ = false;      // the entrance leads the way the player faces...
    bool oncoming_ = false;  // ...or the opposite way
};

void Junction::clear() {
    fresh_ = false;
    ours_ = oncoming_ = false;
    state_ = -1;
    std::memset(info_, 0, sizeof(info_));
}

// The entrance nearest a point that far ahead of the player. TRUE when it leads the way the player faces.
bool Junction::lookUp(const world::Pose& player, float ahead) {
    clear();
    const Vector3 at = vectorOf(player.x + player.forwardX * ahead, player.y + player.forwardY * ahead, player.z);
    int id = 0;
    if (!junctionAt(at, &id)) return false;
    const int entrance = entranceAt(id, at);
    if (entrance < 0 || !entranceInfo(id, entrance, info_)) return false;
    state_ = static_cast<int>(info_[kInfoLight]);
    const float heading = floatAt(info_, kInfoHeading) * 3.14159265f / 180;
    const float sameWay = -std::sin(heading) * player.forwardX + std::cos(heading) * player.forwardY;
    ours_ = sameWay > kSameDirection;
    oncoming_ = sameWay < -kSameDirection;
    return ours_;
}

scene::Light Junction::read(const world::Player& player, uint32_t nowMs) {
    if (!fresh_ || nowMs - readAt_ >= kLightMs) {
        // On the far side of a narrow junction the nearest entrance can be the oncoming one: look again, nearer.
        if (!lookUp(player.pose, kLookAhead)) lookUp(player.pose, 0);
        fresh_ = true;
        readAt_ = nowMs;
    }
    if (!ours_) return scene::Light::Unknown;
    switch (state_) {
        case 0: return scene::Light::Green;
        case 1: return scene::Light::Amber;
        case 2: return scene::Light::Red;
        default: return scene::Light::Unknown;  // 3: a junction without lights, mostly
    }
}

bool Junction::position(Point* out) const {
    if (!ours_) return false;
    *out = {floatAt(info_, 0), floatAt(info_, 1), floatAt(info_, 2)};
    return true;
}

bool Junction::oncoming(Point* out) const {
    if (oncoming_) *out = {floatAt(info_, 0), floatAt(info_, 1), floatAt(info_, 2)};
    return oncoming_;
}

// The nearest road node within the radius that has the flag (any node when it is negative), or -1. Two readings of the
// struct exist: the wanted flags from byte 0x14 on, or from 0x18 on.
int nodeWith(const Vector3& at, float radius, int flag, int layout) {
    alignas(16) unsigned char wishes[128] = {};
    const float head[5] = {at.x, at.y, at.z, 0, radius};
    std::memcpy(wishes, head, sizeof(head));
    if (flag >= 0) {
        const uint64_t bits = 1ull << flag;
        std::memcpy(wishes + layout, &bits, sizeof(bits));
    }
    const int id = vh::invoke<int>(kFindNode, reinterpret_cast<Any>(wishes));
    return id != -1 && (id & 0xFFFF) != 0xFFFF && vh::invoke<bool>(kNodeValid, id) ? id : -1;
}

Point nodeAt(int id) {
    alignas(16) float at[4] = {};
    vh::invoke<void>(kNodePosition, id, reinterpret_cast<Any>(at));
    return {at[0], at[1], at[2]};
}

float flatDistance(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// The entrance to a junction nearest to a place, and the way cars drive in there as a unit vector. FALSE without one.
// The game gives the entrances of one junction only, the one whose middle is nearest. Halfway between two junctions the
// nearest entrance can be the other one's, so those around are asked too.
bool entranceNear(const Point& at, Point* entrance, float* dirX, float* dirY) {
    constexpr float kAround[][2] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    const Vector3 place = vectorOf(at.x, at.y, at.z);
    int asked[5];
    int count = 0;
    bool found = false;
    for (const auto& side : kAround) {
        int id = 0;
        if (!junctionAt(vectorOf(at.x + side[0] * kJunctionsAround, at.y + side[1] * kJunctionsAround, at.z), &id)) continue;
        if (std::find(asked, asked + count, id) != asked + count) continue;
        asked[count++] = id;
        const int index = entranceAt(id, place);
        uint32_t info[16] = {};
        if (index < 0 || !entranceInfo(id, index, info)) continue;
        const Point here = {floatAt(info, 0), floatAt(info, 1), floatAt(info, 2)};
        if (found && flatDistance(here, at) >= flatDistance(*entrance, at)) continue;
        found = true;
        *entrance = here;
        const float heading = floatAt(info, kInfoHeading) * 3.14159265f / 180;
        *dirX = -std::sin(heading);
        *dirY = std::cos(heading);
    }
    return found;
}

// Finds out where the search takes its flags, once. FALSE while that isn't known.
bool knowLayout(const world::Pose& player, int& layout) {
    if (layout != 0) return true;
    if (!::game::nativeOk(kFindNode) || !::game::nativeOk(kNodeValid) || !::game::nativeOk(kNodePosition)) return false;
    // The search obeys the flags when it finds a node here, but no water node. 0x14 has to be first: tried at 0x18
    // while 0x14 is right, the flag would mean another one, and the test would pass.
    constexpr float kNear = 15;
    const Vector3 here = vectorOf(player.x, player.y, player.z);
    if (nodeWith(here, kNear, -1, 0x14) == -1) return false;
    for (const int at : {0x14, 0x18})
        if (layout == 0 && nodeWith(here, kNear, kNodeWater, at) == -1) layout = at;
    return layout != 0;
}

// In front of the player, near enough to be what they wait for.
bool inFront(const world::Pose& player, const Point& at) {
    const float dx = at.x - player.x, dy = at.y - player.y, ahead = dx * player.forwardX + dy * player.forwardY;
    return ahead > 0 && ahead < kCrossingAhead && std::fabs(dx * player.forwardY - dy * player.forwardX) < kCrossingSide &&
           std::fabs(at.z - player.z) < kCrossingHeight;
}

// The railroad crossing ahead. It is closed when any of these says so:
// - rays along the lane hit the gate (works in the game, but not every crossing lowers one);
// - the game counts the player's car as held at a light, near a crossing. In a log it did so from 2 s before the gate was
//   down until 1 s after, and not while the crossing was open;
// - a train is as near as it was in that log, and the crossing is marked on the road;
// - the road mark itself says that it is closed.
// A drawbridge is read the same way, with its own gates and its own mark.
class Crossing {
public:
    // Whether it is closed.
    bool read(const world::Player& player, uint32_t nowMs);
    void clear();

private:
    struct Place {
        bool found = false, closed = false;
    };
    Place findNode(const world::Pose& player, int flag, int closedFlag);
    void castRays(const world::Player& player);
    void findTrain(const world::Pose& player, uint32_t nowMs);

    bool fresh_ = false, trainRead_ = false;
    uint32_t foundAt_ = 0, rayAt_ = 0, trainAt_ = 0;
    bool oddRays_ = false, down_ = false;
    Place node_, bridge_;  // the road marks of a railroad crossing and of a drawbridge
    struct Seen {
        world::Id id;
        bool train;
    };
    std::vector<Seen> vehicles_;  // those around at the last search for trains
    float train_ = -1;       // how far the nearest train is, negative without one
    bool heldByGame_ = false;
    int layout_ = 0;  // where the search for a node takes its flags: 0 not known yet, else a byte offset
};

void Crossing::clear() {
    if (!fresh_) return;
    const int layout = layout_;
    std::vector<Seen> seen = std::move(vehicles_);  // so that not all are asked again at each stop
    *this = {};
    layout_ = layout;
    vehicles_ = std::move(seen);
}

Crossing::Place Crossing::findNode(const world::Pose& player, int flag, int closedFlag) {
    Place place;
    if (!knowLayout(player, layout_)) return place;
    const Vector3 middle = vectorOf(player.x + player.forwardX * kCrossingAhead / 2,
                                    player.y + player.forwardY * kCrossingAhead / 2, player.z);
    const int id = nodeWith(middle, kCrossingAhead / 2 + 3, flag, layout_);
    place.found = id != -1 && inFront(player, nodeAt(id));
    place.closed = place.found && ::game::nativeOk(kNodeHasFlag) && vh::invoke<bool>(kNodeHasFlag, id, closedFlag);
    return place;
}

// Level with the road, at eight heights, and halfway between those every other time: the gate's arm is thin.
void Crossing::castRays(const world::Player& player) {
    down_ = false;
    if (!::game::nativeOk(kRay) || !::game::nativeOk(kRayResult) || !::game::nativeOk(kModelOf)) return;
    const Vehicle mine = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE);
    const Vector3 forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(mine);
    const float length = std::sqrt(forward.x * forward.x + forward.y * forward.y), rise = length > 0.5f ? forward.z / length : 0;
    oddRays_ = !oddRays_;
    for (int i = 0; i < kRays && !down_; ++i) {
        const float up = kLowestRay + kRayStep * (static_cast<float>(i) + (oddRays_ ? 0.5f : 0.0f));
        const Vector3 from = vectorOf(player.pose.x, player.pose.y, player.pose.z + up);
        const Vector3 to = vectorOf(from.x + player.pose.forwardX * kRayLength, from.y + player.pose.forwardY * kRayLength, from.z + rise * kRayLength);
        constexpr int kEverything = -1, kGlassStops = 4;
        const int handle = vh::invoke<int>(kRay, from, to, kEverything, mine, kGlassStops);
        if (handle == 0) return;  // the game has only a few results to give out at a time
        alignas(16) uint64_t hit[2] = {};
        alignas(16) float at[4] = {}, normal[4] = {};
        alignas(16) Entity entity[1] = {};
        const int state = vh::invoke<int>(kRayResult, handle, reinterpret_cast<Any>(hit), reinterpret_cast<Any>(at),
                                          reinterpret_cast<Any>(normal), reinterpret_cast<Any>(entity), TRUE);
        if (state != 2) return;
        if (static_cast<uint32_t>(hit[0]) == 0 || !entity[0].valid()) continue;
        const uint64_t model = vh::invoke<uint64_t>(kModelOf, entity[0]);
        const auto isOneOf = [model](const auto& models) { return std::find(std::begin(models), std::end(models), model) != std::end(models); };
        bool bridgeGate = isOneOf(kBridgeGateModels);
        if (bridgeGate) {
            const Vector3 foot = ENTITY::GET_ENTITY_COORDS(entity[0], FALSE);
            bridgeGate = std::hypot(at[0] - foot.x, at[1] - foot.y) > kGatePost;
        }
        down_ = bridgeGate || (isOneOf(kGateModels) && std::hypot(at[0] - from.x, at[1] - from.y) < kTrainGateReach);
    }
}

// The nearest car of a train, on this level.
void Crossing::findTrain(const world::Pose& player, uint32_t nowMs) {
    if (trainRead_ && nowMs - trainAt_ < kTrainMs) return;
    trainRead_ = true;
    trainAt_ = nowMs;
    train_ = -1;
    if (!::game::nativeOk(kIsTrain) || !::game::nativeOk(kModelOf)) return;
    std::vector<Entity> found;
    vehicles(found);
    // What is a train stays one, so each vehicle is only asked once while it is on the list.
    std::vector<Seen> before;
    before.swap(vehicles_);
    for (const Entity& e : found) {
        const world::Id id = idOf(e);
        const auto known = std::find_if(before.begin(), before.end(), [&](const Seen& v) { return v.id == id; });
        if (known == before.end() && !exists(e)) continue;
        const bool train = known != before.end() ? known->train : vh::invoke<bool>(kIsTrain, vh::invoke<uint64_t>(kModelOf, e));
        vehicles_.push_back({id, train});
        if (!train || !exists(e)) continue;
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        if (std::fabs(at.z - player.z) > kTrainHeight) continue;
        const float distance = std::hypot(at.x - player.x, at.y - player.y);
        if (distance <= kTrainAround && (train_ < 0 || distance < train_)) train_ = distance;
    }
}

bool Crossing::read(const world::Player& player, uint32_t nowMs) {
    if (!fresh_ || nowMs - foundAt_ >= kCrossingMs) {
        node_ = findNode(player.pose, kNodeRailwayCrossing, kNodeCrossingClosed);
        bridge_ = findNode(player.pose, kNodeDrawbridge, kNodeBridgeClosed);
        foundAt_ = nowMs;
    }
    if (!fresh_ || nowMs - rayAt_ >= kRayMs) {
        castRays(player);
        heldByGame_ = ::game::nativeOk(kStoppedAtLights) &&
                      yes(VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE)));
        rayAt_ = nowMs;
    }
    fresh_ = true;
    if (node_.found || heldByGame_) findTrain(player.pose, nowMs);
    if (down_) return true;                                                                    // by the gate
    if (node_.closed || bridge_.closed) return true;                                           // by the road
    if (heldByGame_ && (node_.found || bridge_.found || (train_ >= 0 && train_ < kTrainAround))) return true;  // by the game
    return node_.found && train_ >= 0 && train_ < kTrainClose;                                       // by a train
}

// A stop sign at the player's side of the junction ahead. The signs themselves can't be searched for, but the game marks
// the road node in front of a junction where drivers have to stop. The mark doesn't say in which direction it counts, so
// either of these has to show that the player is on the way in, not out:
// - the game's own entrance at the mark (nearest to it, and no more than 6 m away) leads the way the player faces. If it
//   leads another way, the mark isn't for the player, whatever the rest says;
// - the game's entrance to the junction ahead of the player is near the mark and leads the way the player faces;
// - the junction's road node nearest to the mark is beyond it. Not enough alone: another junction's can be nearer.
// An entrance for oncoming cars right at the mark says that the player is on the way out, whatever the nodes say.
class StopSign {
public:
    // `junction` has to be read before, for the same player.
    bool read(const world::Player& player, const Junction& junction, uint32_t nowMs);
    void clear();

private:
    bool here() const { return marked_ && !wayOut_ && (atEntrance_ || beyond_); }
    bool fresh_ = false, marked_ = false;
    bool atEntrance_ = false;  // an entrance for the player's direction near the mark
    bool wayOut_ = false;      // the entrance at the mark is for oncoming cars
    bool beyond_ = false;      // a junction's node near the mark, and beyond it
    uint32_t readAt_ = 0;
    int layout_ = 0;  // as in Crossing
};

void StopSign::clear() {
    const int layout = layout_;
    *this = {};
    layout_ = layout;
}

bool StopSign::read(const world::Player& player, const Junction& junction, uint32_t nowMs) {
    if (fresh_ && nowMs - readAt_ < kStopSignMs) return here();
    clear();
    fresh_ = true;
    readAt_ = nowMs;
    const world::Pose& p = player.pose;
    if (!knowLayout(p, layout_)) return false;
    const auto along = [&](const Point& at) { return (at.x - p.x) * p.forwardX + (at.y - p.y) * p.forwardY; };
    const auto aside = [&](const Point& at) { return std::fabs((at.x - p.x) * p.forwardY - (at.y - p.y) * p.forwardX); };

    constexpr float kMiddle = (kSignAhead - kSignBehind) / 2, kReach = (kSignAhead + kSignBehind) / 2;
    const int sign = nodeWith(vectorOf(p.x + p.forwardX * kMiddle, p.y + p.forwardY * kMiddle, p.z), kReach + 2, kNodeStop, layout_);
    if (sign == -1) return false;
    const Point mark = nodeAt(sign);
    const float ahead = along(mark);
    marked_ = ahead > -kSignBehind && ahead < kSignAhead && aside(mark) < kSignSide && std::fabs(mark.z - p.z) < kCrossingHeight;
    if (!marked_) return false;

    Point own;
    float dirX = 0, dirY = 0;
    const bool atMark = entranceNear(mark, &own, &dirX, &dirY) && flatDistance(own, mark) < kSignAtEntrance;
    if (atMark) {
        wayOut_ = dirX * p.forwardX + dirY * p.forwardY <= kSameDirection;
        atEntrance_ = !wayOut_;
    } else if (junction.position(&own)) {
        atEntrance_ = flatDistance(own, mark) < kSignToEntrance && std::fabs(own.z - mark.z) < kCrossingHeight;
    }
    Point other;
    if (!atMark) wayOut_ = junction.oncoming(&other) && flatDistance(other, mark) < kSignAtEntrance;
    const int middle = nodeWith(vectorOf(mark.x, mark.y, mark.z), kSignToJunction, kNodeJunction, layout_);
    if (middle == -1) return here();
    const Point beyond = nodeAt(middle);
    beyond_ = along(beyond) > kPastSign && along(beyond) - ahead > kPastSign && aside(beyond) < kJunctionSide &&
              std::fabs(beyond.z - p.z) < kCrossingHeight;
    return here();
}

// Turns horns off and silences the people in those cars, until a car is no longer on the list.
class Horns {
public:
    // Every frame, with all the cars that have to be quiet. A few are done in each, but all that no longer have to be
    // are given their horn back at once.
    void apply(const std::vector<world::Id>& muted, uint32_t nowMs);
    size_t count() const { return muted_.size(); }

private:
    struct Muted {
        world::Id id;
        uint32_t at;
        std::vector<world::Id> people;  // the ones this has silenced
    };
    static void silence(Muted& muted);
    std::vector<Muted> muted_;
};

// Someone a mission has already told to be silent is left alone, so that they aren't given their voice back here.
void Horns::silence(Muted& muted) {
    if (!::game::nativeOk(kStopSpeaking) || !::game::nativeOk(kSpeechDisabled)) return;
    const Vehicle vehicle = entityOf(muted.id);
    for (int seat = -1; seat < kSeats - 1; ++seat) {
        const Ped ped = VEHICLE::GET_PED_IN_VEHICLE_SEAT(vehicle, seat);
        if (!ped.valid() || yes(AUDIO::IS_AMBIENT_SPEECH_DISABLED(ped))) continue;
        if (::game::nativeOk(kStopSpeech)) AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(ped, 0);
        AUDIO::STOP_PED_SPEAKING(ped, TRUE);
        const world::Id id = idOf(ped);
        if (std::find(muted.people.begin(), muted.people.end(), id) == muted.people.end()) muted.people.push_back(id);
    }
}

void Horns::apply(const std::vector<world::Id>& muted, uint32_t nowMs) {
    for (auto it = muted_.begin(); it != muted_.end();) {
        const bool stays = std::find(muted.begin(), muted.end(), it->id) != muted.end();
        if (!stays) {
            const Vehicle vehicle = entityOf(it->id);
            if (exists(vehicle)) AUDIO::SET_HORN_ENABLED(vehicle, TRUE);
            for (const world::Id& person : it->people)
                if (exists(entityOf(person))) AUDIO::STOP_PED_SPEAKING(entityOf(person), FALSE);
            it = muted_.erase(it);
        } else {
            ++it;
        }
    }
    size_t done = 0;  // the rest has its turn in the next frames: each car takes about a dozen calls to the game
    for (const world::Id& id : muted) {
        if (done == kHornsAFrame) break;
        auto it = std::find_if(muted_.begin(), muted_.end(), [&](const Muted& m) { return m.id == id; });
        const bool isNew = it == muted_.end();
        if (!isNew && nowMs - it->at < kRepeatMs) continue;
        const Vehicle vehicle = entityOf(id);
        if (!exists(vehicle)) continue;
        if (isNew && ::game::nativeOk(kStopHorn)) vh::invoke<void>(kStopHorn, vehicle);  // it may be honking already
        AUDIO::SET_HORN_ENABLED(vehicle, FALSE);
        if (isNew) {
            muted_.push_back({id, nowMs, {}});
            it = muted_.end() - 1;
        }
        it->at = nowMs;
        silence(*it);
        ++done;
    }
}

// Marks the player's car as one that other cars have to stop for. What the native does isn't written down anywhere, only
// its name says so. In the game cars wait with it on and go round when it's switched off.
class StopForMe {
public:
    void set(bool on, uint32_t nowMs);  // every frame; the car is unmarked when it is off or the player changes cars
    bool marked() const { return marked_.a != 0 || marked_.b != 0; }

private:
    world::Id marked_;
    uint32_t at_ = 0;
};

void StopForMe::set(bool on, uint32_t nowMs) {
    if (!on && !marked()) return;
    const Vehicle mine = on ? PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE) : Vehicle{};
    const Vehicle before = entityOf(marked_);
    if (before.valid() && !(before == mine)) {
        if (exists(before)) vh::invoke<void>(kForceOthersToStop, before, FALSE);
        marked_ = {};
    }
    if (!mine.valid() || (before == mine && nowMs - at_ < kRepeatMs)) return;
    vh::invoke<void>(kForceOthersToStop, mine, TRUE);
    marked_ = idOf(mine);
    at_ = nowMs;
}

// ---- the switch ----
bool g_on = false, g_noHonking = true;
int g_signSeconds = 30;
bool g_running = false;
scene::Scene g_scene;
Traffic g_traffic;
Junction g_junction;
Crossing g_crossing;
StopSign g_stopSign;
Horns g_horns;
StopForMe g_stopForMe;
scene::Light g_light = scene::Light::Unknown;
size_t g_cars = 0;

bool able() {
    static const bool ok = [] {
        g_canReadLight = ::game::nativeOk(kJunctionIdAt) && ::game::nativeOk(kJunctionEntranceAt) && ::game::nativeOk(kJunctionEntranceInfo);
        if (!g_canReadLight) util::log("cars wait: this game build can't be asked for its traffic lights, only the drivers there are looked at");
        return ::game::nativeOk(kForceOthersToStop);
    }();
    return ok;
}
void stop() {
    if (!g_running) return;
    g_running = false;
    g_stopForMe.set(false, 0);
    g_horns.apply({}, timeMs());
    g_scene = scene::Scene();
    g_traffic.clear();
    g_junction.clear();
    g_crossing.clear();
    g_stopSign.clear();
    g_light = scene::Light::Unknown;
    g_cars = 0;
}
// Drivers behind the player have to wait in line right now (Smart Traffic doesn't send them around then).
bool holding() { return g_running && g_scene.findings().noPassing; }

void tick(bool pause) {
    if (!g_on || pause) return stop();
    if (!able()) {
        g_on = false;
        return util::notify("Cars Wait Behind You isn't available in this game build");
    }
    g_running = true;
    scene::Settings& set = g_scene.settings();
    set.stopSignSeconds = static_cast<float>(g_signSeconds);
    // A bit further than drivers are quiet, so that a car that comes up is known by then, and never short of the car in front.
    const float range = std::max(set.honkRange + 5, 35.0f);
    const uint32_t now = timeMs();
    const world::Player player = readPlayer();
    const bool slow = player.driving && player.pose.speed < set.goSpeed;
    bool closed = false, sign = false;
    g_light = scene::Light::Unknown;
    if (slow) {
        if (g_canReadLight) g_light = g_junction.read(player, now);
        closed = g_crossing.read(player, now);
        // Where the player's side has a traffic light, that is what counts.
        if (g_light == scene::Light::Unknown && g_signSeconds > 0) sign = g_stopSign.read(player, g_junction, now);
        else g_stopSign.clear();
    } else {
        g_junction.clear();
        g_crossing.clear();
        g_stopSign.clear();
    }
    // The cars also matter while the player drives off and those behind are still quiet.
    // The drivers at a red light are asked too unless the light says red already: a turn arrow isn't in the reading.
    static const std::vector<world::Car> none;
    static const std::vector<world::Id> nobody;
    const bool look = slow || (player.driving && g_scene.findings().noHonking);
    if (!look) g_traffic.clear();
    const std::vector<world::Car>& cars = look ? g_traffic.read(player, range, g_light != scene::Light::Red, now) : none;
    g_cars = cars.size();
    const scene::Findings& findings = g_scene.update(player, cars, g_light, now, closed, sign);
    g_stopForMe.set(findings.noPassing, now);
    g_horns.apply(g_noHonking && ::game::nativeOk(kSetHornEnabled) ? g_scene.quiet() : nobody, now);
}

}  // namespace
}  // namespace wait

// ==== Smart Traffic: Kronos True Traffic ====
// The flash's chime is made here, so there is no file to install.
namespace sound {
namespace {
constexpr int kRate = 44100;
constexpr int kSamples = kRate * 32 / 100;

// A 16-bit mono WAV file in memory.
std::vector<uint8_t> MakeChime()
{
    struct Header {
        char riff[4] = {'R', 'I', 'F', 'F'};
        uint32_t size = 36 + kSamples * 2;
        char wave[8] = {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '};
        uint32_t formatSize = 16;
        uint16_t format = 1, channels = 1;
        uint32_t rate = kRate, bytesPerSecond = kRate * 2;
        uint16_t blockSize = 2, bits = 16;
        char data[4] = {'d', 'a', 't', 'a'};
        uint32_t dataSize = kSamples * 2;
    } header;
    static_assert(sizeof(Header) == 44, "a WAV header is 44 bytes");

    std::vector<uint8_t> wav(sizeof header + kSamples * 2);
    std::memcpy(wav.data(), &header, sizeof header);
    for (int i = 0; i < kSamples; i++) {
        const float t = static_cast<float>(i) / kRate;
        const bool second = t >= 0.22f;
        const float since = second ? t - 0.22f : t;
        const float fade = (since < 0.004f ? since / 0.004f : 1.0f) * std::exp(-since * 45.0f); // no click at the start
        const float pitch = second ? 1760.0f : 1320.0f;
        const auto sample = static_cast<int16_t>(9000.0f * fade * std::sin(6.2831853f * pitch * since));
        std::memcpy(wav.data() + sizeof header + i * 2, &sample, 2);
    }
    return wav;
}
bool g_playing = false;
} // namespace

// Two short rising notes, in time with the two headlight flashes.
void Flash()
{
    static const std::vector<uint8_t> chime = MakeChime();
    g_playing = true;
    PlaySoundA(reinterpret_cast<const char*>(chime.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
// Silences it: we must not unload while the sound is still being read.
void Stop()
{
    if (g_playing) PlaySoundA(nullptr, nullptr, 0);
    g_playing = false;
}
} // namespace sound

// Decisions that need neither the game nor ViceHook, so they can be tested on their own.

namespace logic {

struct Vec2 { float x, y; };

// Where `point` is seen from `from` facing the unit vector `forward`: metres ahead and metres to the right.
inline void Relative(Vec2 from, Vec2 forward, Vec2 point, float& ahead, float& right)
{
    const float dx = point.x - from.x, dy = point.y - from.y;
    ahead = dx * forward.x + dy * forward.y;
    right = dx * forward.y - dy * forward.x;
}

// ---- Driver personalities ------------------------------------------------------------------------------------------

enum class Personality { Calm, Normal, Aggressive };

struct Style {
    float speed;       // times the speed the road allows
    float reaction;    // seconds before they answer
    float signalTime;  // seconds of indicator before they move
    float nerve;       // SET_DRIVER_AGGRESSIVENESS
    float ability;     // SET_DRIVER_ABILITY
};

inline Style StyleOf(Personality p)
{
    switch (p) {
    case Personality::Calm: return {0.90f, 0.5f, 1.5f, 0.0f, 1.0f};
    case Personality::Aggressive: return {1.15f, 1.5f, 0.6f, 1.0f, 0.8f};
    default: return {1.00f, 1.0f, 1.0f, 0.4f, 0.9f};
    }
}

// The same car always gets the same number.
inline uint32_t Roll(uint64_t a, uint64_t b, uint64_t salt)
{
    uint64_t h = a ^ (b * 0x9E3779B97F4A7C15ull) ^ salt;
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBull;
    h ^= h >> 31;
    return static_cast<uint32_t>(h % 100);
}

inline Personality PersonalityOf(uint64_t a, uint64_t b, int calmPercent, int aggressivePercent)
{
    const int roll = static_cast<int>(Roll(a, b, 1));
    if (roll < aggressivePercent)
        return Personality::Aggressive;
    return roll < aggressivePercent + calmPercent ? Personality::Calm : Personality::Normal;
}

// ---- Weather and night ---------------------------------------------------------------------------------------------

// rain, snow, fog: 0..1. Returns the factor careful drivers put on their speed.
inline float CautionFactor(float rain, float snow, float fog, int hour)
{
    auto unit = [](float v) { return v < 0 ? 0.0f : v > 1 ? 1.0f : v; };
    float f = 1.0f - 0.20f * unit(rain) - 0.30f * unit(snow) - 0.20f * unit(fog);
    if (hour >= 20 || hour < 6)
        f -= 0.08f;
    return f < 0.6f ? 0.6f : f;
}

// ---- Crashes -------------------------------------------------------------------------------------------------------

// Hard braking is about 1 g. Losing speed at twice that, and more than a little of it, is a hit.
inline bool IsCrash(float speedBefore, float speedNow, float seconds)
{
    const float lost = speedBefore - speedNow;
    return seconds > 0.0f && seconds < 0.5f && lost > 2.5f && lost / seconds > 20.0f;
}

// ---- Route speeds --------------------------------------------------------------------------------------------------

constexpr int kMaxPoints = 35;

// What was last written to a route, by road node, so a factor is always put on the game's own speed and never twice.
struct SpeedMemory {
    struct Point { uint32_t node; float original, written; };
    Point point[kMaxPoints];
    int count = 0;
};

// Scales the speeds (m/s) of a route in place. A factor of 1 puts the game's own speeds back.
inline void ScaleSpeeds(const uint32_t* node, float* speed, int n, float factor, SpeedMemory& memory)
{
    if (n > kMaxPoints)
        n = kMaxPoints;
    float original[kMaxPoints];
    for (int i = 0; i < n; i++) {
        original[i] = speed[i];
        for (int j = 0; j < memory.count; j++)
            if (memory.point[j].node == node[i] && std::fabs(memory.point[j].written - speed[i]) < 1e-3f)
                original[i] = memory.point[j].original;
    }
    SpeedMemory next;
    for (int i = 0; i < n; i++) {
        const float base = original[i];
        if (!(base > 1.0f && base < 70.0f)) // points without a speed of their own hold a huge number
            continue;
        float f = factor;
        if (factor > 1.0f) { // a point slower than the road around it is a bend: no extra speed there
            float top = base;
            for (int j = i > 4 ? i - 4 : 0; j < n && j <= i + 4; j++)
                if (original[j] < 70.0f && original[j] > top)
                    top = original[j];
            const float straight = (base / top - 0.6f) / 0.35f;
            f = 1.0f + (factor - 1.0f) * (straight < 0 ? 0 : straight > 1 ? 1 : straight);
        }
        float to = base * f;
        if (factor > 1.0f && to > 54.0f)
            to = base > 54.0f ? base : 54.0f;
        speed[i] = to;
        if (std::fabs(to - base) > 1e-3f)
            next.point[next.count++] = {node[i], base, to};
    }
    memory = next;
}

} // namespace logic
// Lane changes and route speeds, through the game's memory. GTA VI 1.0.2.1 (build 1794606036) only.

namespace lanes {

enum class Result {
    Started,  // the new lane is in the car's plan
    Keeping,  // the game was changing to that side by itself: now it stays there
    Busy,     // the game is changing to the other side
    NoLane,   // no lane on that side that goes on long enough
    NoRoute,  // not an ambient traffic car, or its route can't be read
    Failed,   // a game function faulted: lanes are off until the plugins reload
};

// False on an unknown game build; `why` then says what did not match.
bool Init(char* why, size_t capacity);
bool Ready();

// True when the lane on that side (1 right, -1 left) goes on for at least `metres` beside the car.
bool HasLane(const Entity& car, const Vector3& position, int side, float metres);
// side: 1 right, -1 left. The change begins `lead` metres ahead and is done `length` metres after that.
Result ChangeLane(const Entity& car, const Vector3& position, int side, float lead, float length);
// The side the game is changing this car to by itself: 1, -1, or 0 for none.
int GameChange(const Entity& car, const Vector3& position);
// Cancels a change the game started toward `side`, so a car that made room does not come straight back.
void StayOut(const Entity& car, const Vector3& position, int side);
// Where the road has no lane to the right, takes the car half a lane that way, so half off the road, easing out from
// `lead` metres ahead over `length`. Call again while it stays out there: road it has reached since is added.
// False when there is no such road ahead or its route can't be read.
bool PullOver(const Entity& car, const Vector3& position, float lead, float length);
// Eases a car that pulled over back into its lane over `length` metres.
void PullBack(const Entity& car, const Vector3& position, float length);

// Scales the speeds of the car's route until it is set back to 1.
void SetSpeed(const Entity& car, float factor);
// Call every frame: the game rebuilds routes all the time, so speeds and lane curves have to be put back.
void Tick();
// Gives the car its own speeds back and forgets it.
void Release(const Entity& car);
void ReleaseAll();

}  // namespace lanes

// Every entry of a car's node list (AI part +0x5D0: 8 bytes each, +0 road node, +4 link, +6 lane counted from the left)
// says which lane it drives in from there on. The game builds the route from that list, so a lane written there becomes
// the car's own plan: its line, bends, brakes and who it minds all follow. A route point's +0xA4 is a part of a lane on
// top of that; it turns the step into a curve. The route has its point count at +0x15F0 and 0xA0-byte points:
// +0x20 lane centre, +0x68 road node, +0x78 speed m/s, +0x8C lane width, +0xAD planned lane (high half).

namespace lanes {
namespace {

constexpr uint32_t kBuild = 1794606036u; // Xbox Series 1.0.2.1

struct Function { uintptr_t rva; uint8_t start[8]; };
constexpr Function kResolve{0x00D35050, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22}};   // vehicle* (Entity*)
constexpr Function kComponent{0x04FE39F0, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}}; // ai* (uint32 index)
constexpr Function kFindTask{0x04F3EA40, {0x44, 0x8B, 0x41, 0x10, 0x41, 0x83, 0xF8, 0xFF}};  // task* (manager*, uint32)
constexpr Function kMind{0x04E24670, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D}};      // AI part* (uint32 index)
constexpr Function kPickLanes{0x002F4CC0, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x4C}}; // (list*, int from, vec*)
constexpr Function kFromList{0x002F4B70, {0x48, 0x83, 0xEC, 0x38, 0x44, 0x8A, 0x89, 0x14}};  // (route*, vehicle*, list*)
constexpr Function kRebuild{0x002F4B10, {0x45, 0x31, 0xC0, 0xE9, 0x08, 0x00, 0x00, 0x00}};   // (route*, vehicle*)
constexpr uintptr_t kRouteTable = 0x063CD510;
constexpr uintptr_t kRoads = 0x0A9E88C0;
constexpr uintptr_t kTrafficTaskTable = 0x066BE710;
constexpr uint32_t kTrafficTask = 0x204;
constexpr uint64_t kStride = 0xA0;
constexpr int kMax = logic::kMaxPoints;

uintptr_t g_base = 0;
bool g_ready = false;
int g_faults = 0;

// The game's memory is read and written directly: this runs thousands of times a second, and a guard costs nothing
// until something faults. Vodka logs a whole stack for every fault, so a few of them switch the module off.
bool Copy(void* to, const void* from, size_t size)
{
    NC_TRY {
        std::memcpy(to, from, size);
        return true;
    } NC_EXCEPT(0) {
        if (++g_faults == 4) {
            g_ready = false;
            util::log("smart traffic: reading the game faulted; lane changes and speed control are off until the game restarts");
        }
        return false;
    }
}

bool Usable(uintptr_t address) { return address >= 0x10000 && address <= 0x7FFFFFFFFFFFull; }
bool Read(uintptr_t address, void* out, size_t size) { return Usable(address) && Copy(out, reinterpret_cast<const void*>(address), size); }

template <class T> T Get(uintptr_t address)
{
    T value{};
    return Read(address, &value, sizeof value) ? value : T{};
}

template <class T> void Put(uintptr_t address, T value)
{
    if (Usable(address))
        Copy(reinterpret_cast<void*>(address), &value, sizeof value);
}

template <class F> F Game(const Function& f) { return reinterpret_cast<F>(g_base + f.rva); }

struct Point { float x, y; };

// A route's points, read in one go: this runs for every managed car in every frame.
struct Points {
    uint8_t bytes[0x20 + kMax * kStride];
    bool Load(uintptr_t route, int n) { return Read(route, bytes, 0x20 + n * kStride); }
    template <class T> T At(int i, size_t offset) const
    {
        T value;
        std::memcpy(&value, bytes + offset + i * kStride, sizeof value);
        return value;
    }
    Point Centre(int i) const { return At<Point>(i, 0x20); }
    uint32_t Node(int i) const { return At<uint32_t>(i, 0x68); }
};

struct Car { uintptr_t vehicle, route; int n; };

bool FindCar(const Entity& entity, Car& car)
{
    alignas(16) Entity handle = entity;
    car.vehicle = Game<uintptr_t (*)(Entity*)>(kResolve)(&handle);
    if (!car.vehicle)
        return false;
    const auto ai = Game<uintptr_t (*)(uint32_t)>(kComponent)(Get<uint32_t>(car.vehicle + 0x9C));
    const auto manager = ai ? Get<uintptr_t>(ai + 0x78) : 0;
    if (!manager)
        return false;
    const auto task = Game<uintptr_t (*)(uintptr_t, uint32_t)>(kFindTask)(manager, kTrafficTask);
    if (!task || Get<uintptr_t>(task) != g_base + kTrafficTaskTable)
        return false;
    car.route = Get<uintptr_t>(task + 0x268);
    car.n = car.route ? Get<int>(car.route + 0x15F0) : 0;
    return car.n >= 4 && car.n <= kMax;
}

// A car's node list and route, as far as they match.
struct Plan {
    Car car;
    uintptr_t mind, list;
    int count, at;    // list entries, the piece the car is on
    float s[kMax];    // metres along the lane's middle
    float here;       // where the car is
};

bool ReadPlan(const Entity& entity, const Vector3& position, Plan& p)
{
    if (!FindCar(entity, p.car) || Get<uintptr_t>(p.car.route) != g_base + kRouteTable)
        return false;
    p.mind = Game<uintptr_t (*)(uint32_t)>(kMind)(Get<uint32_t>(p.car.vehicle + 0x9C));
    if (!p.mind)
        return false;
    p.list = p.mind + 0x5D0;
    p.count = Get<int>(p.list + 0x12C);
    if (p.count < 4 || p.count > kMax || p.car.n > p.count)
        return false;
    Points points;
    uint8_t entries[kMax * 8];
    if (!points.Load(p.car.route, p.car.n) || !Read(p.list, entries, p.car.n * 8ull))
        return false;
    for (int i = 0; i < p.car.n; i++)
        if (std::memcmp(entries + i * 8, points.bytes + 0x68 + i * kStride, 4) != 0)
            return false;
    float best = 1e9f;
    p.at = 0;
    p.here = 0;
    p.s[0] = 0;
    for (int i = 0; i + 1 < p.car.n; i++) {
        const Point a = points.Centre(i), b = points.Centre(i + 1);
        const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
        p.s[i + 1] = p.s[i] + len;
        if (len < 0.1f)
            continue;
        float t = ((position.x - a.x) * dx + (position.y - a.y) * dy) / len;
        t = t < 0 ? 0 : t > len ? len : t;
        const float ex = a.x + dx * t / len - position.x, ey = a.y + dy * t / len - position.y, d = ex * ex + ey * ey;
        if (d < best) {
            best = d;
            p.at = i;
            p.here = p.s[i] + t;
        }
    }
    return best < 15.0f * 15.0f;
}

// How many lanes go the car's way on the piece after list entry i. 0: not known.
int LaneCount(uintptr_t list, int i)
{
    const uint32_t region = Get<uint32_t>(list + i * 8ull) & 0xFFFF;
    const int link = Get<int16_t>(list + i * 8ull + 4);
    if (region > 0x12BF || link < 0)
        return 0;
    const auto roads = Get<uintptr_t>(g_base + kRoads);
    const auto part = roads ? Get<uintptr_t>(roads + region * 8ull + 0xC30) : 0;
    if (!part || link >= Get<uint16_t>(part + 0x18))
        return 0;
    const auto links = Get<uintptr_t>(part + 0x10);
    return links ? Get<uint8_t>(links + link * 0x20ull + 0x1B) : 0;
}

int LaneAt(uintptr_t list, int i) { return Get<int8_t>(list + i * 8ull + 6); }
void SetLane(uintptr_t list, int i, int lane) { Put(list + i * 8ull + 6, static_cast<int8_t>(lane)); }

// Is there a lane on that side of the car's own at list entry i?
bool NextTo(uintptr_t list, int i, int side)
{
    const int lane = LaneAt(list, i) + side;
    return lane >= 0 && lane < LaneCount(list, i);
}

// How far the lane on one side goes on beside the car's own, in metres from the car.
float Beside(const Plan& p, int side)
{
    int i = p.at;
    while (i + 1 < p.car.n && NextTo(p.list, i, side))
        i++;
    const float d = p.s[i] - p.here;
    return d > 0 ? d : 0;
}

// The game's own change of lanes under way: 0 none, else its side. A change toward `keep` becomes the car's plan
// instead of a visit; a change toward `drop` is turned back to the car's own lane.
int Passing(const Plan& p, int keep, int drop)
{
    const uintptr_t m = p.mind + 0x130;
    const int n = Get<int>(m + 0x47C);
    const auto all = Get<uintptr_t>(m + 0x110);
    int side = 0;
    for (int i = 0; all && i < n && i < 16; i++) {
        const uintptr_t e = all + Get<uint8_t>(m + 0x480 + i) * 0xD8ull;
        const int from = Get<int16_t>(e + 4), len = Get<int>(e + 0xC);
        const auto at = Get<uintptr_t>(e + 0x10);
        if (Get<uint8_t>(e + 0xD2) || !Get<uint8_t>(e + 0xD5) || !(Get<uint8_t>(e + 0xD3) & 1) || !at || len <= 0 || len > kMax)
            continue;
        for (int j = 0; j < len; j++) {
            const int k = from + j;
            const uintptr_t slot = at + j * 16ull;
            const int to = Get<uint8_t>(slot + 0xC) & 0xF;
            if (k < p.at || k >= p.car.n || to == 0xF)
                continue;
            const int own = Get<uint8_t>(p.car.route + k * kStride + 0xAD) >> 4;
            if (to == own || own == 0xF)
                continue;
            side = to > own ? 1 : -1;
            if (drop == side)
                Put(slot + 0xC, static_cast<uint8_t>((Get<uint8_t>(slot + 0xC) & 0xF0) | own));
            if (keep == side) // the lane it would go back to afterwards
                Put(slot + 0xD, static_cast<uint8_t>(to));
        }
    }
    return side;
}

// The curve of a lane change: how much of a lane is still missing at each road node.
struct Ramp { uint32_t node[kMax]; float part[kMax]; int n = 0; };

struct Tracked {
    Entity car;
    float factor = 1.0f;
    logic::SpeedMemory speeds;
    Ramp ramp;
    bool shoulder = false; // the ramp holds it off the road
};

std::map<std::pair<uint64_t, uint64_t>, Tracked> g_tracked;

Tracked& Track(const Entity& car)
{
    Tracked& t = g_tracked[{car.a, car.b}];
    t.car = car;
    return t;
}

// Writes the curve where the route lost it. True: something was written.
bool ApplyRamp(const Car& car, const Ramp& r)
{
    Points points;
    if (!points.Load(car.route, car.n))
        return false;
    bool wrote = false;
    for (int i = 0; i < car.n; i++) {
        const uint32_t node = points.Node(i);
        const float part = points.At<float>(i, 0xA4);
        for (int j = 0; j < r.n; j++)
            if (r.node[j] == node && std::fabs(part - r.part[j]) > 0.01f) {
                Put(car.route + 0xA4 + i * kStride, r.part[j]);
                wrote = true;
            }
    }
    return wrote;
}

void ApplySpeeds(const Car& car, Tracked& t)
{
    if (t.factor == 1.0f && t.speeds.count == 0)
        return;
    Points points;
    if (!points.Load(car.route, car.n))
        return;
    uint32_t node[kMax];
    float speed[kMax], before[kMax];
    for (int i = 0; i < car.n; i++) {
        node[i] = points.Node(i);
        before[i] = speed[i] = points.At<float>(i, 0x78);
    }
    logic::ScaleSpeeds(node, speed, car.n, t.factor, t.speeds);
    for (int i = 0; i < car.n; i++)
        if (speed[i] != before[i])
            Put(car.route + 0x78 + i * kStride, speed[i]);
}

void Reapply(Tracked& t)
{
    Car car{};
    if (!FindCar(t.car, car))
        return;
    ApplySpeeds(car, t);
    if (t.ramp.n && ApplyRamp(car, t.ramp))
        Game<void (*)(uintptr_t, uintptr_t)>(kRebuild)(car.route, car.vehicle);
}

float Ease(float t) { return t <= 0 ? 0.0f : t >= 1 ? 1.0f : 0.5f - 0.5f * std::cos(t * 3.14159265f); }

Result Change(const Entity& entity, const Vector3& position, int side, float lead, float length, Ramp& r)
{
    Plan p{};
    if (!ReadPlan(entity, position, p))
        return Result::NoRoute;
    const int own = Passing(p, side, 0);
    if (own)
        return own == side ? Result::Keeping : Result::Busy;

    const float start = p.here + lead;
    int k = p.at + 1;
    while (k < p.car.n && p.s[k] <= start)
        k++;
    if (Beside(p, side) < lead + length + 8.0f || k >= p.car.n - 1)
        return Result::NoLane;
    int b = k;
    while (b < p.count - 1 && NextTo(p.list, b, side))
        b++;
    for (int i = k; i < b; i++)
        SetLane(p.list, i, LaneAt(p.list, i) + side);
    if (b == p.count - 1) // the end of the list: no road after it yet
        SetLane(p.list, b, LaneAt(p.list, b - 1));
    else // another road: the game picks the lanes that follow from this one
        Game<void (*)(uintptr_t, int, void*)>(kPickLanes)(p.list, b, nullptr);
    Put<uint32_t>(p.list + 0x120, 0); // the lanes' checksum, to be made again

    for (int i = k; i < b && p.s[i] < start + length; i++) {
        float done = Ease((p.s[i] - start) / length);
        const float t = i == k ? (p.here - p.s[k - 1]) / (p.s[k] - p.s[k - 1] + 0.01f) : 0.0f;
        if (t > 0.05f && done * t > 0.12f) // the line is straight from the point behind the car to this one: no jolt
            done = 0.12f / t;
        r.node[r.n] = Get<uint32_t>(p.list + i * 8ull);
        r.part[r.n++] = -2.0f * static_cast<float>(side) * (1.0f - done);
    }
    Game<void (*)(uintptr_t, uintptr_t, uintptr_t)>(kFromList)(p.car.route, p.car.vehicle, p.list);
    p.car.n = Get<int>(p.car.route + 0x15F0);
    if (r.n && p.car.n > 0 && p.car.n <= kMax && ApplyRamp(p.car, r))
        Game<void (*)(uintptr_t, uintptr_t)>(kRebuild)(p.car.route, p.car.vehicle);
    return Result::Started;
}

// A part of 1 is half a lane to the right. Nodes already in the ramp keep theirs.
bool Shoulder(const Entity& entity, const Vector3& position, float lead, float length, Ramp& r)
{
    Plan p{};
    if (!ReadPlan(entity, position, p))
        return false;
    const bool starting = r.n == 0;
    Ramp next;
    bool out = false;
    for (int i = 0; i < p.car.n; i++) {
        const uint32_t node = Get<uint32_t>(p.list + i * 8ull);
        int j = 0;
        while (j < r.n && r.node[j] != node)
            j++;
        float part = 0;
        if (j < r.n)
            part = r.part[j];
        else if (LaneCount(p.list, i) > 0 && !NextTo(p.list, i, 1))
            part = starting ? Ease((p.s[i] - p.here - lead) / length) : 1.0f;
        next.node[next.n] = node;
        next.part[next.n++] = part;
        out = out || part > 0;
    }
    if (!out)
        return false;
    r = next;
    if (ApplyRamp(p.car, r))
        Game<void (*)(uintptr_t, uintptr_t)>(kRebuild)(p.car.route, p.car.vehicle);
    return true;
}

void Return(const Entity& entity, const Vector3& position, float length, Ramp& r)
{
    Plan p{};
    const bool read = ReadPlan(entity, position, p);
    for (int j = 0; j < r.n; j++) {
        float left = 0;
        for (int i = 0; read && i < p.car.n; i++)
            if (Get<uint32_t>(p.list + i * 8ull) == r.node[j])
                left = 1.0f - Ease((p.s[i] - p.here) / length);
        r.part[j] *= left;
    }
    if (read && ApplyRamp(p.car, r))
        Game<void (*)(uintptr_t, uintptr_t)>(kRebuild)(p.car.route, p.car.vehicle);
}

int Sidestep(const Entity& car, const Vector3& position, int drop)
{
    Plan p{};
    return ReadPlan(car, position, p) ? Passing(p, 0, drop) : 0;
}

void Fault()
{
    g_ready = false;
    util::log("smart traffic: a game function faulted; lane changes and speed control are off until the game restarts");
}

} // namespace

bool Init(char* why, size_t capacity)
{
    g_ready = false;
    g_faults = 0;
    g_tracked.clear();
    if (getGameVersion() != kBuild) {
        std::snprintf(why, capacity, "game build %u is not 1.0.2.1", getGameVersion());
        return false;
    }
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    for (const auto& f : {kResolve, kComponent, kFindTask, kMind, kPickLanes, kFromList, kRebuild}) {
        uint8_t start[8]{};
        if (!g_base || !Read(g_base + f.rva, start, 8) || std::memcmp(start, f.start, 8) != 0) {
            std::snprintf(why, capacity, "the game's code at 0x%llX is not the known one", static_cast<unsigned long long>(f.rva));
            return false;
        }
    }
    g_ready = true;
    return true;
}

bool Ready() { return g_ready; }

bool HasLane(const Entity& car, const Vector3& position, int side, float metres)
{
    if (!g_ready)
        return false;
    NC_TRY {
        Plan p{};
        return ReadPlan(car, position, p) && Beside(p, side) >= metres;
    } NC_EXCEPT(0) {
        Fault();
        return false;
    }
}

Result ChangeLane(const Entity& car, const Vector3& position, int side, float lead, float length)
{
    if (!g_ready)
        return Result::NoRoute;
    Ramp ramp;
    Result result;
    NC_TRY {
        result = Change(car, position, side, lead, length, ramp);
    } NC_EXCEPT(0) {
        Fault();
        return Result::Failed;
    }
    if (result == Result::Started) {
        Tracked& t = Track(car);
        t.ramp = ramp;
        t.shoulder = false;
    }
    return result;
}

bool PullOver(const Entity& car, const Vector3& position, float lead, float length)
{
    if (!g_ready)
        return false;
    const auto found = g_tracked.find({car.a, car.b});
    Ramp ramp;
    if (found != g_tracked.end() && found->second.shoulder)
        ramp = found->second.ramp;
    bool out;
    NC_TRY {
        out = Shoulder(car, position, lead, length, ramp);
    } NC_EXCEPT(0) {
        Fault();
        return false;
    }
    if (out) {
        Tracked& t = Track(car);
        t.ramp = ramp;
        t.shoulder = true;
    }
    return out;
}

void PullBack(const Entity& car, const Vector3& position, float length)
{
    const auto found = g_tracked.find({car.a, car.b});
    if (!g_ready || found == g_tracked.end() || !found->second.shoulder)
        return;
    found->second.shoulder = false;
    NC_TRY {
        Return(car, position, length, found->second.ramp);
    } NC_EXCEPT(0) {
        Fault();
    }
}

int GameChange(const Entity& car, const Vector3& position)
{
    if (!g_ready)
        return 0;
    NC_TRY {
        return Sidestep(car, position, 0);
    } NC_EXCEPT(0) {
        Fault();
        return 0;
    }
}

void StayOut(const Entity& car, const Vector3& position, int side)
{
    if (!g_ready)
        return;
    NC_TRY {
        Sidestep(car, position, side);
    } NC_EXCEPT(0) {
        Fault();
    }
}

void SetSpeed(const Entity& car, float factor)
{
    if (!g_ready || (factor == 1.0f && !g_tracked.count({car.a, car.b})))
        return;
    Track(car).factor = factor;
}

static bool Guarded(Tracked& t)
{
    NC_TRY {
        Reapply(t);
        return true;
    } NC_EXCEPT(0) {
        Fault();
        return false;
    }
}

void Tick()
{
    for (auto& entry : g_tracked)
        if (!g_ready || !Guarded(entry.second))
            return;
}

void Release(const Entity& car)
{
    const auto found = g_tracked.find({car.a, car.b});
    if (found == g_tracked.end())
        return;
    found->second.factor = 1.0f;
    if (found->second.shoulder) // written back as zeros, or it would stay off the road
        for (float& part : found->second.ramp.part)
            part = 0;
    else
        found->second.ramp.n = 0;
    if (g_ready)
        Guarded(found->second);
    g_tracked.erase(found);
}

void ReleaseAll()
{
    while (!g_tracked.empty())
        Release(Entity(g_tracked.begin()->second.car));
}

} // namespace lanes
// What the traffic does: sirens, flash to pass, personalities, weather, crashes, indicators and density.

namespace traffic {

struct Settings {
    bool enabled = false;
    bool flash = true, sirens = true, signals = true, personalities = true, caution = true, crashes = true;
    int flashCars = 2, reach = 200;    // flash to pass: cars per flash, metres
    bool flashSound = false;
    bool shoulder = true;              // with no lane to move to, pull half off the road
    bool cops = false;                 // an officer flashed at too often comes after you
    int copFlashes = 3;
    int calm = 30, aggressive = 20;    // percent of drivers
    int parked = 100;   // percent
    int speed = 100;                   // percent of the speed the road allows
};

struct Counts { int drivers, changing, crashes, shoulder; };
// What the addon costs: milliseconds per frame on average, and the longest frame, over the last few seconds.
struct Cost { float average, worst; };
Cost Spent();

// Only the nearest drivers are managed: each one costs time in every frame.
constexpr int kMaxManaged = 24;

// Call every frame; `now` is in seconds and only needs to grow.
void Update(const Settings& settings, double now);
// The player flashes the headlights.
void Flash(const Settings& settings, double now);
// Undoes what was done to the game and forgets everything.
void Stop();
Counts Status();

} // namespace traffic

namespace traffic {
namespace {

using logic::Personality;

constexpr double kScanEvery = 0.25;
constexpr double kCheckDriverEvery = 5.0;
constexpr int kGameChecksPerScan = 6; // looking for the game's own lane changes reads a car's whole plan
constexpr double kCrashLasts = 30.0;
constexpr Hash kFullBeam = 0xE3A0BAC9, kLowBeam = 0xC6A2C4F2;
constexpr int kHazards = 2;

enum class Phase { Idle, Waiting, Signalling, Changing, Holding };
enum class Reason { Flash, Crash, Siren };

// A vehicle as seen in the last scan.
struct Seen { Entity car; Vector3 position; logic::Vec2 forward; float speed; };

struct Driver {
    Seen at{};
    Entity ped;
    bool eligible = false, managed = false;
    float distance = 0; // from the player
    double checkedAt = -10, sampledAt = -10, gameCheckedAt = -10;
    float sampledSpeed = 0;
    Vector3 sampledPosition;
    Personality kind = Personality::Normal;
    int appliedKind = -1;

    Phase phase = Phase::Idle;
    Reason reason = Reason::Flash;
    int side = 0, gameSide = 0;
    bool triedOtherSide = false;
    double phaseAt = 0, giveUpAt = 0, cooldownUntil = 0, sirenRetryAt = 0;

    double hazardUntil = 0, crashedUntil = 0, slowUntil = 0, boostUntil = 0;
    int flashSeen = 0;
    bool shoulder = false; // pulling half off the road, there being no lane to move to
    int lamps = 0; // the indicators we set: 0 none, -1 left, 1 right, 2 both
    float factor = 1.0f;
    uint32_t scan = 0;
};

struct Site { Entity car; logic::Vec2 position; double until; };
struct Blink { Entity car; double start; bool full, low; };
struct Annoyance { int flashes = 0; double last = 0; }; // one officer's patience
struct Chaser { Entity car; double since; };

using Key = std::pair<uint64_t, uint64_t>;
Key KeyOf(const Entity& e) { return {e.a, e.b}; }

std::map<Key, Driver> g_drivers;
std::vector<Seen> g_seen;      // every vehicle in range, also those we leave alone
std::vector<Seen> g_emergency; // sirens going
std::vector<Site> g_sites;
std::vector<Blink> g_blinks;
std::map<Key, Annoyance> g_annoyed;
std::vector<Chaser> g_chasers; // officers whose siren we switched on
double g_flashedAt = -10;
Driver g_player;               // only the speed samples are used
Seen g_playerCar{};
bool g_driving = false;
double g_scannedAt = -10, g_weatherAt = -10;
float g_caution = 1.0f;
double g_flashUntil = 0;
int g_flash = 0, g_flashAnswered = 0;
uint32_t g_scan = 0;
int g_gameChecks = 0;

// Time spent, summed over a few seconds.
struct Meter { double list = 0, cars = 0, decide = 0, lane = 0, worst = 0, since = 0; int frames = 0; };
Meter g_meter;
Cost g_cost{0, 0};

using Clock = std::chrono::steady_clock;
double Since(Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }

// ---- Natives that natives.h only knows by hash ----------------------------------------------------------------------

bool IsCop(const Entity& ped) { return yes(vh::invoke<BOOL>(0xCC532654BF7AE433ull, ped)); }
bool IsPoliceCar(const Entity& car) { return yes(vh::invoke<BOOL>(0x1A222320871FDED3ull, car)); }
bool LightsOn(const Entity& car, Hash group) { return yes(vh::invoke<BOOL>(0x67AB7A0838693A63ull, car, group)); }
void SetLights(const Entity& car, Hash group, bool on) { vh::invoke<void>(0x322DBCF7D628E999ull, car, group, on, 0, 0); }
void ReleaseLights(const Entity& car, Hash group) { vh::invoke<void>(0xE4DD7ADCA161102Bull, car, group, false, 0, 0); }
void SetSiren(const Entity& car, bool on) { vh::invoke<void>(0x1B9107B9A2DDFF65ull, car, on ? TRUE : FALSE); }

bool Exists(const Entity& e) { return e.valid() && yes(ENTITY::DOES_ENTITY_EXIST(e)); }

bool SirenGoing(const Entity& car) // lights alone are not a call
{
    return yes(VEHICLE::IS_VEHICLE_SIREN_ON(car)) && yes(VEHICLE::IS_VEHICLE_SIREN_AUDIO_ON(car));
}

float Dot(logic::Vec2 a, logic::Vec2 b) { return a.x * b.x + a.y * b.y; }
logic::Vec2 Flat(const Vector3& v) { return {v.x, v.y}; }

float Distance(const Vector3& a, const Vector3& b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

Seen Look(const Entity& car, const Vector3& position)
{
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
    const float len = std::sqrt(f.x * f.x + f.y * f.y);
    const logic::Vec2 forward = len > 0.01f ? logic::Vec2{f.x / len, f.y / len} : logic::Vec2{0, 1};
    return {car, position, forward, ENTITY::GET_ENTITY_SPEED(car)};
}

// An ordinary driver on an ordinary drive: nobody from a mission, no police, not the player.
bool Ordinary(const Entity& car, Entity& ped)
{
    ped = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);
    return Exists(ped) && yes(PED::IS_PED_HUMAN(ped)) && !yes(PED::IS_PED_A_PLAYER(ped)) && !yes(PED::IS_PED_DEAD_OR_DYING(ped, TRUE)) &&
           game::streetEntity(ped) && game::streetEntity(car) && !game::spawnedByKerosene(car) && !IsCop(ped) && !IsPoliceCar(car);
}

// ---- Indicators and headlights --------------------------------------------------------------------------------------

void Indicate(Driver& d, int lamps)
{
    if (lamps == d.lamps)
        return;
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(d.at.car, TRUE, lamps == -1 || lamps == kHazards); // left
    VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS(d.at.car, FALSE, lamps == 1 || lamps == kHazards); // right
    d.lamps = lamps;
}

void StartBlink(const Entity& car, double now)
{
    for (const Blink& b : g_blinks)
        if (b.car == car)
            return;
    g_blinks.push_back({car, now, LightsOn(car, kFullBeam), LightsOn(car, kLowBeam)});
}

void EndBlink(const Blink& b)
{
    if (!Exists(b.car))
        return;
    SetLights(b.car, kFullBeam, b.full);
    SetLights(b.car, kLowBeam, b.low);
    ReleaseLights(b.car, kFullBeam);
    ReleaseLights(b.car, kLowBeam);
}

// Two short flashes. By day the low beam blinks too, or nothing would show.
void Blinks(double now)
{
    for (size_t i = 0; i < g_blinks.size();) {
        const Blink& b = g_blinks[i];
        const double t = now - b.start;
        if (t >= 0.54 || !Exists(b.car)) {
            EndBlink(b);
            g_blinks.erase(g_blinks.begin() + i);
            continue;
        }
        const bool on = t < 0.12 || (t >= 0.22 && t < 0.34);
        SetLights(b.car, kLowBeam, on || b.low); // set every frame: the game may set it back
        SetLights(b.car, kFullBeam, on);
        i++;
    }
}

// ---- Police ----------------------------------------------------------------------------------------------------------

bool Officer(const Entity& car, const Entity& ped)
{
    return Exists(ped) && !yes(PED::IS_PED_A_PLAYER(ped)) && !yes(PED::IS_PED_DEAD_OR_DYING(ped, TRUE)) && IsCop(ped) &&
           game::streetEntity(ped) && game::streetEntity(car);
}

// Flash at the same officer often enough and he comes after you: one star, and the game's police take it from there.
void Provoke(const Settings& set, const Entity& me, const Entity& mine, double now)
{
    if (PLAYER::GET_PLAYER_WANTED_LEVEL(me) > 0)
        return;
    const auto own = std::find_if(g_seen.begin(), g_seen.end(), [&](const Seen& s) { return s.car == mine; });
    if (own == g_seen.end())
        return;
    std::vector<std::pair<float, Entity>> ahead;
    for (const Seen& s : g_seen) {
        float metres, right;
        logic::Relative(Flat(own->position), own->forward, Flat(s.position), metres, right);
        if (s.car != mine && metres > 0 && metres < 60.0f && std::fabs(right) < 8.0f &&
            std::fabs(s.position.z - own->position.z) < 6.0f)
            ahead.push_back({metres, s.car});
    }
    std::sort(ahead.begin(), ahead.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : ahead) {
        const Entity car = entry.second;
        const Entity driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);
        if (!Officer(car, driver))
            continue;
        Annoyance& a = g_annoyed[KeyOf(car)];
        if (now - a.last > 15.0)
            a.flashes = 0; // he has forgotten
        a.last = now;
        if (++a.flashes >= set.copFlashes) {
            a.flashes = 0;
            PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me, 1);
            SetSiren(car, true);
            g_chasers.push_back({car, now});
        }
        return; // only the nearest officer takes it personally
    }
}

void CallOff()
{
    for (const Chaser& c : g_chasers)
        if (Exists(c.car))
            SetSiren(c.car, false);
    g_chasers.clear();
}

// Once you have shaken them off, the siren we switched on goes off.
void EndChases(double now)
{
    if (!g_chasers.empty() && now - g_chasers.back().since > 3.0 && PLAYER::GET_PLAYER_WANTED_LEVEL(PLAYER::PLAYER_PED_ID()) == 0)
        CallOff();
}

// ---- Scanning -------------------------------------------------------------------------------------------------------

// Samples the speed and notes a crash site when it drops like only a hit drops it.
void Watch(Driver& d, const Seen& s, double now)
{
    const float seconds = static_cast<float>(now - d.sampledAt);
    const bool jumped = Distance(s.position, d.sampledPosition) > 15.0f; // teleported or spawned, not driven
    if (!jumped && logic::IsCrash(d.sampledSpeed, s.speed, seconds) && d.crashedUntil <= now) {
        d.crashedUntil = now + kCrashLasts;
        bool known = false;
        for (Site& site : g_sites) {
            const float x = site.position.x - s.position.x, y = site.position.y - s.position.y;
            known = known || x * x + y * y < 100.0f;
        }
        if (!known)
            g_sites.push_back({s.car, Flat(s.position), now + kCrashLasts});
    }
    d.sampledAt = now;
    d.sampledSpeed = s.speed;
    d.sampledPosition = s.position;
}

void Forget(Driver& d)
{
    if (d.lamps && Exists(d.at.car))
        Indicate(d, 0);
    lanes::Release(d.at.car);
}

// Stops managing a driver who stays in view.
void LetGo(Driver& d)
{
    Forget(d);
    d.managed = false;
    d.shoulder = false;
    d.phase = Phase::Idle;
    d.factor = 1.0f;
    d.gameSide = 0;
}

void Scan(const Settings& set, double now)
{
    static Entity all[1024];
    g_scan++;
    g_seen.clear();
    g_emergency.clear();
    g_driving = false;

    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!Exists(me))
        return;
    const Vector3 origin = ENTITY::GET_ENTITY_COORDS(me, TRUE);
    const Entity mine = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    const bool inCar = Exists(mine) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(mine, -1) == me;
    const float radius = static_cast<float>((std::max)(set.reach, 160));

    const Clock::time_point listing = Clock::now();
    int n = nocatAll(1, all, 1024);
    g_meter.list += Since(listing);
    n = n > 1024 ? 1024 : n;
    for (int i = 0; i < n; i++) {
        const Entity car = all[i];
        const Vector3 position = ENTITY::GET_ENTITY_COORDS(car, TRUE);
        const float distance = Distance(position, origin);
        if (distance > radius)
            continue;
        const Seen s = Look(car, position);
        g_seen.push_back(s);
        const bool siren = SirenGoing(car);
        if (siren)
            g_emergency.push_back(s);
        if (inCar && car == mine) {
            g_playerCar = s;
            g_driving = true;
            if (set.crashes)
                Watch(g_player, s, now);
            continue;
        }

        Driver& d = g_drivers[KeyOf(car)];
        d.at = s;
        d.distance = distance;
        d.scan = g_scan;
        if (now - d.checkedAt >= kCheckDriverEvery || siren) {
            d.checkedAt = now;
            const bool eligible = !siren && Ordinary(car, d.ped);
            if (d.eligible && !eligible) {
                LetGo(d);
                d.appliedKind = -1;
            }
            d.eligible = eligible;
        }
        d.kind = logic::PersonalityOf(car.a, car.b, set.calm, set.aggressive);
        if (set.crashes)
            Watch(d, s, now);
    }

    for (auto it = g_drivers.begin(); it != g_drivers.end();) {
        if (it->second.scan == g_scan) {
            ++it;
            continue;
        }
        Forget(it->second);
        it = g_drivers.erase(it);
    }
    g_sites.erase(std::remove_if(g_sites.begin(), g_sites.end(), [now](const Site& s) { return s.until <= now; }), g_sites.end());
}

// The game's hash of a name (joaat of the lower-case name).
constexpr Hash Joaat(const char* name)
{
    uint32_t h = 0;
    for (; *name; name++) {
        h += static_cast<uint8_t>(*name);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}

float Caution()
{
    static constexpr Hash kFog[] = {
        Joaat("am_fog"), Joaat("am_veryfoggy"), Joaat("am_seafog"), Joaat("am_misty"), Joaat("am_patchymist"),
        Joaat("am_fog_w"), Joaat("am_veryfoggy_w"), Joaat("am_seafog_w"), Joaat("am_misty_w"), Joaat("am_patchymist_w"),
        Joaat("am_fog_sp"), Joaat("am_veryfoggy_sp"), Joaat("am_seafog_sp"), Joaat("am_misty_sp"), Joaat("am_patchymist_sp"),
        Joaat("am_fog_au"), Joaat("am_veryfoggy_au"), Joaat("am_seafog_au"), Joaat("am_misty_au"), Joaat("am_patchymist_au"),
        Joaat("fog"), Joaat("misty")};
    const Hash now[] = {MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()};
    float fog = 0;
    for (Hash h : now)
        if (std::find(std::begin(kFog), std::end(kFog), h) != std::end(kFog))
            fog += 0.5f; // halfway while the weather turns
    return logic::CautionFactor(MISC::GET_RAIN_LEVEL(), MISC::GET_SNOW_LEVEL(), fog, CLOCK::GET_CLOCK_HOURS());
}

// ---- Lane changes ---------------------------------------------------------------------------------------------------

void GiveUp(Driver& d, double now)
{
    if (d.reason == Reason::Siren) {
        d.slowUntil = now + 3.0; // no lane to go to: let the emergency by
        d.sirenRetryAt = now + 5.0;
    }
    d.shoulder = false;
    d.phase = Phase::Idle;
    d.cooldownUntil = now + 5.0;
}

// No lane on the side tried. Flash to pass only ever goes right (the left lane is the fast one), off the road if it has
// to; others try left too.
void NoLane(const Settings& set, Driver& d, double now)
{
    if (d.reason == Reason::Flash && set.shoulder && !d.shoulder) {
        d.shoulder = true;
        d.phase = Phase::Waiting;
        d.phaseAt = now;
        return;
    }
    if (d.reason == Reason::Flash || d.triedOtherSide) {
        GiveUp(d, now);
        return;
    }
    d.side = -d.side;
    d.triedOtherSide = true;
    d.phase = Phase::Waiting;
    d.phaseAt = now;
}

// False when the driver cannot take it on now.
bool Ask(Driver& d, Reason reason, double now)
{
    const bool free = d.phase == Phase::Idle || (d.phase == Phase::Holding && reason == Reason::Siren && !d.shoulder);
    // A siren does not wait out the pause after another change, only after finding no lane for a siren.
    const double pausedUntil = reason == Reason::Siren ? d.sirenRetryAt : d.cooldownUntil;
    if (!free || !lanes::Ready() || d.crashedUntil > now || d.at.speed < 2.0f || now < pausedUntil)
        return false;
    const float reaction = reason == Reason::Siren ? 0.3f : logic::StyleOf(d.kind).reaction;
    d.phase = Phase::Waiting;
    d.reason = reason;
    d.side = 1;
    d.triedOtherSide = false;
    d.phaseAt = now + reaction;
    d.giveUpAt = now + reaction + 6.0;
    return true;
}

bool GapClear(const Driver& d)
{
    for (const Seen& o : g_seen) {
        if (o.car == d.at.car || Dot(o.forward, d.at.forward) < 0)
            continue;
        float ahead, right;
        logic::Relative(Flat(d.at.position), d.at.forward, Flat(o.position), ahead, right);
        const float beside = right * static_cast<float>(d.side);
        const float behindBy = 8.0f + (std::max)(0.0f, o.speed - d.at.speed) * 2.0f;
        const float aheadBy = 10.0f + (std::max)(0.0f, d.at.speed - o.speed) * 2.0f;
        if (beside > 1.5f && beside < 5.5f && ahead > -behindBy && ahead < aheadBy)
            return false;
    }
    return true;
}

// Nothing parked or driving where a car pulling off the road would go.
bool ShoulderClear(const Driver& d, float length)
{
    for (const Seen& o : g_seen) {
        if (o.car == d.at.car)
            continue;
        float ahead, right;
        logic::Relative(Flat(d.at.position), d.at.forward, Flat(o.position), ahead, right);
        if (right > 1.5f && right < 5.5f && ahead > -8.0f && ahead < length)
            return false;
    }
    return true;
}

// In line behind you while you're held up at a light, a sign, a crossing or a car (Cars Wait Behind You): not sent around you.
bool InLineBehindYou(const Driver& d)
{
    if (!wait::holding() || !g_driving)
        return false;
    float ahead, right;
    logic::Relative(Flat(g_playerCar.position), g_playerCar.forward, Flat(d.at.position), ahead, right);
    return Dot(g_playerCar.forward, d.at.forward) > 0.7f && ahead < 0 && ahead > -80.0f && std::fabs(right) < 5.5f;
}

void Step(const Settings& set, Driver& d, double now)
{
    if (d.reason == Reason::Crash && (d.phase == Phase::Waiting || d.phase == Phase::Signalling) && InLineBehindYou(d))
        GiveUp(d, now);
    const float v = d.at.speed;
    const float lead = (std::min)(2.0f + v * 0.2f, 59.0f);
    const float length = (std::min)((std::max)(v * 2.4f, 22.0f), 240.0f);
    const auto clear = [&] { return d.shoulder ? ShoulderClear(d, lead + length) : GapClear(d); };
    switch (d.phase) {
    case Phase::Idle:
        break;
    case Phase::Waiting:
        if (now < d.phaseAt)
            break;
        if (now > d.giveUpAt) {
            GiveUp(d, now);
        } else if (!d.shoulder && !lanes::HasLane(d.at.car, d.at.position, d.side, lead + length + 8.0f)) {
            NoLane(set, d, now); // before the indicator: nobody signals toward a lane that is not there
        } else if (clear()) {
            d.phase = Phase::Signalling;
            d.phaseAt = now + (set.signals ? logic::StyleOf(d.kind).signalTime : 0.0f);
        } else if (d.reason == Reason::Flash && !d.shoulder) {
            d.boostUntil = now + 0.5; // speed up to get in ahead of the car there
        }
        break;
    case Phase::Signalling: {
        if (!clear()) {
            d.phase = Phase::Waiting;
            d.phaseAt = now;
            break;
        }
        if (now < d.phaseAt)
            break;
        if (d.shoulder) {
            if (!lanes::PullOver(d.at.car, d.at.position, lead, length)) {
                GiveUp(d, now);
                break;
            }
            d.phase = Phase::Holding;
            d.phaseAt = now + 10.0;
            d.boostUntil = 0;
            break;
        }
        const lanes::Result result = lanes::ChangeLane(d.at.car, d.at.position, d.side, lead, length);
        if (result == lanes::Result::Started || result == lanes::Result::Keeping) {
            d.phase = Phase::Changing;
            d.phaseAt = now + (lead + length) / (std::max)(v, 5.0f) + 0.5;
        } else if (result == lanes::Result::Busy && now <= d.giveUpAt) {
            d.phaseAt = now + 0.3;
        } else if (result == lanes::Result::NoLane) {
            NoLane(set, d, now);
        } else {
            GiveUp(d, now);
        }
        break;
    }
    case Phase::Changing:
        if (now >= d.phaseAt) {
            d.phase = Phase::Holding;
            d.phaseAt = now + (d.reason == Reason::Siren ? 6.0 : 20.0);
        }
        break;
    case Phase::Holding:
        if (d.shoulder) { // until you are past, or it has waited long enough
            float ahead = 0, right;
            if (g_driving)
                logic::Relative(Flat(d.at.position), d.at.forward, Flat(g_playerCar.position), ahead, right);
            if (ahead > 8.0f || now >= d.phaseAt) {
                lanes::PullBack(d.at.car, d.at.position, length);
                d.shoulder = false;
                d.phase = Phase::Idle;
                d.cooldownUntil = now + 5.0;
            } else {
                lanes::PullOver(d.at.car, d.at.position, lead, length);
            }
            break;
        }
        lanes::StayOut(d.at.car, d.at.position, -d.side);
        if (now >= d.phaseAt) {
            d.phase = Phase::Idle;
            d.cooldownUntil = now + 5.0;
        }
        break;
    }
}

// ---- Decisions ------------------------------------------------------------------------------------------------------

// Is `d` in the lane of the vehicle `behind`, going the same way, within `reach` metres ahead of it?
bool InTheWay(const Driver& d, const Seen& behind, float reach, float& ahead)
{
    float right;
    logic::Relative(Flat(behind.position), behind.forward, Flat(d.at.position), ahead, right);
    return Dot(behind.forward, d.at.forward) > 0.7f && ahead > 3.0f && ahead < reach && std::fabs(right) < 2.2f &&
           std::fabs(behind.position.z - d.at.position.z) < 6.0f;
}

void AnswerFlash(const Settings& set, double now)
{
    if (now >= g_flashUntil || !g_driving)
        return;
    const float reach = (std::min)(static_cast<float>(set.reach), 60.0f + g_playerCar.speed * 5.0f);
    std::vector<std::pair<float, Driver*>> ahead;
    for (auto& entry : g_drivers) {
        Driver& d = entry.second;
        float metres;
        if (d.eligible && d.managed && d.flashSeen != g_flash && InTheWay(d, g_playerCar, reach, metres))
            ahead.push_back({metres, &d});
    }
    std::sort(ahead.begin(), ahead.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : ahead) {
        if (g_flashAnswered >= set.flashCars)
            break;
        Driver& d = *entry.second;
        const bool stubborn = set.personalities && d.kind == Personality::Aggressive && logic::Roll(d.at.car.a, d.at.car.b, 2) < 40;
        if (stubborn) { // flashes back and floors it
            StartBlink(d.at.car, now);
            d.boostUntil = now + 6.0;
        } else {
            const bool moving = d.phase == Phase::Waiting || d.phase == Phase::Signalling || d.phase == Phase::Changing;
            if (!moving && !Ask(d, Reason::Flash, now))
                continue; // cannot answer yet: the slot goes to the next car, and this one is tried again
        }
        d.flashSeen = g_flash;
        g_flashAnswered++;
    }
}

// The nearest drivers are managed, plus anyone in the middle of something or in the way of a flash.
void Choose(const Settings& set, double now)
{
    std::vector<std::pair<float, Driver*>> order;
    for (auto& entry : g_drivers) {
        Driver& d = entry.second;
        if (!d.eligible)
            continue;
        float metres;
        const bool first = d.phase != Phase::Idle ||
                           (set.flash && g_driving && now < g_flashUntil && InTheWay(d, g_playerCar, static_cast<float>(set.reach), metres));
        order.push_back({first ? -1.0f : d.distance, &d});
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < order.size(); i++) {
        Driver& d = *order[i].second;
        if (i < static_cast<size_t>(kMaxManaged))
            d.managed = true;
        else if (d.managed)
            LetGo(d);
    }
}

void Decide(const Settings& set, double now)
{
    Choose(set, now);
    if (set.flash)
        AnswerFlash(set, now);
    g_gameChecks = 0;
    for (auto& entry : g_drivers) {
        Driver& d = entry.second;
        if (!d.eligible || !d.managed)
            continue;

        if (set.sirens) {
            float metres;
            for (const Seen& e : g_emergency)
                if (e.car != d.at.car && InTheWay(d, e, 90.0f, metres))
                    Ask(d, Reason::Siren, now);
        }

        if (set.crashes) {
            if (d.crashedUntil > now)
                d.hazardUntil = d.crashedUntil;
            for (const Site& site : g_sites) {
                float ahead, right;
                logic::Relative(Flat(d.at.position), d.at.forward, site.position, ahead, right);
                if (site.car == d.at.car || ahead <= 0 || ahead > 80.0f || std::fabs(right) > 6.0f)
                    continue;
                d.slowUntil = (std::max)(d.slowUntil, now + 1.5);
                if (ahead < 35.0f)
                    d.hazardUntil = (std::max)(d.hazardUntil, now + 1.5);
                if (std::fabs(right) < 2.5f && ahead > 20.0f && !InLineBehindYou(d))
                    Ask(d, Reason::Crash, now);
            }
        }

        Step(set, d, now);

        if (!set.signals || (d.phase != Phase::Idle && d.phase != Phase::Holding)) {
            d.gameSide = 0;
        } else if (now - d.gameCheckedAt >= 1.0 && g_gameChecks < kGameChecksPerScan) {
            g_gameChecks++;
            d.gameCheckedAt = now;
            d.gameSide = lanes::GameChange(d.at.car, d.at.position);
        }
        int lamps = d.gameSide;
        if (set.signals && (d.phase == Phase::Signalling || d.phase == Phase::Changing || d.shoulder))
            lamps = d.side;
        if (d.hazardUntil > now)
            lamps = kHazards;
        Indicate(d, lamps);

        const logic::Style style = logic::StyleOf(set.personalities ? d.kind : Personality::Normal);
        float factor = static_cast<float>(set.speed) / 100.0f * style.speed * (set.caution ? g_caution : 1.0f);
        if (d.slowUntil > now || (d.shoulder && d.phase == Phase::Holding))
            factor *= 0.5f;
        if (d.boostUntil > now)
            factor *= 1.2f;
        factor = std::round((std::min)((std::max)(factor, 0.3f), 1.6f) * 100.0f) / 100.0f;
        if (factor != d.factor) {
            lanes::SetSpeed(d.at.car, factor);
            d.factor = factor;
        }

        const int kind = set.personalities ? static_cast<int>(d.kind) : -1;
        if (kind >= 0 && kind != d.appliedKind) {
            PED::SET_DRIVER_AGGRESSIVENESS(d.ped, style.nerve);
            PED::SET_DRIVER_ABILITY(d.ped, style.ability);
            d.appliedKind = kind;
        }
    }
}

void Density(const Settings& set)
{
    if (set.parked != 100)
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(static_cast<float>(set.parked) / 100.0f);
}

// Sums up what the frames cost, and writes it to ViceHook.log when it is enough to be felt.
void Measure(double frame, double now)
{
    Meter& m = g_meter;
    if (!m.frames)
        m.since = now;
    m.frames++;
    m.worst = (std::max)(m.worst, frame);
    if (now - m.since < 5.0)
        return;
    const double total = m.list + m.cars + m.decide + m.lane;
    g_cost = {static_cast<float>(total / m.frames), static_cast<float>(m.worst)};
    if (g_cost.average > 1.0f || g_cost.worst > 15.0f) {
        util::log("smart traffic: %.2f ms a frame, worst %.1f ms (car list %.2f, cars %.2f, decisions %.2f, lanes %.2f; "
                      "%d vehicles near)",
                      g_cost.average, g_cost.worst, m.list / m.frames, m.cars / m.frames, m.decide / m.frames, m.lane / m.frames,
                      static_cast<int>(g_seen.size()));
    }
    m = Meter{};
}

} // namespace

void Update(const Settings& set, double now)
{
    if (!set.enabled)
        return;
    Density(set);
    Blinks(now);
    if (now - g_weatherAt >= 1.0) {
        g_weatherAt = now;
        g_caution = Caution();
        EndChases(now);
    }
    const Clock::time_point frame = Clock::now();
    if (now - g_scannedAt >= kScanEvery) {
        g_scannedAt = now;
        const double listed = g_meter.list;
        Scan(set, now);
        g_meter.cars += Since(frame) - (g_meter.list - listed);
        const Clock::time_point deciding = Clock::now();
        Decide(set, now);
        g_meter.decide += Since(deciding);
    }
    const Clock::time_point lane = Clock::now();
    lanes::Tick();
    g_meter.lane += Since(lane);
    Measure(Since(frame), now);
}

void Flash(const Settings& set, double now)
{
    if (!set.enabled || !set.flash || now - g_flashedAt < 0.3) // one press can arrive as both a key and a button
        return;
    const Entity me = PLAYER::PLAYER_PED_ID();
    const Entity car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!Exists(car) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) != me)
        return;
    g_flashedAt = now;
    StartBlink(car, now);
    if (set.flashSound)
        sound::Flash();
    if (set.cops)
        Provoke(set, me, car, now);
    g_flash++;
    g_flashAnswered = 0;
    g_flashUntil = now + 4.0;
}

void Stop()
{
    for (auto& entry : g_drivers)
        if (entry.second.lamps && Exists(entry.second.at.car))
            Indicate(entry.second, 0);
    lanes::ReleaseAll();
    sound::Stop();
    for (const Blink& b : g_blinks)
        EndBlink(b);
    g_blinks.clear();
    CallOff();
    g_annoyed.clear();
    g_flashedAt = -10;
    g_drivers.clear();
    g_seen.clear();
    g_emergency.clear();
    g_sites.clear();
    g_player = Driver{};
    g_driving = false;
    g_scannedAt = g_weatherAt = -10;
    g_flashUntil = 0;
    g_meter = Meter{};
    g_cost = {0, 0};
}

Cost Spent() { return g_cost; }

Counts Status()
{
    Counts c{0, 0, static_cast<int>(g_sites.size()), 0};
    for (const auto& entry : g_drivers) {
        const Driver& d = entry.second;
        c.drivers += d.eligible && d.managed;
        c.shoulder += d.shoulder && d.phase == Phase::Holding;
        c.changing += d.phase == Phase::Waiting || d.phase == Phase::Signalling || d.phase == Phase::Changing;
    }
    return c;
}

} // namespace traffic

namespace smart {
namespace {
traffic::Settings g_set;
bool g_running = false, g_checked = false;
void tick(double now, bool pause) {
    if (!g_set.enabled || pause) {
        if (g_running) { traffic::Stop(); g_running = false; }
        return;
    }
    if (!g_checked) {
        g_checked = true;
        char why[160] = {};
        if (!lanes::Init(why, sizeof why)) {
            util::log("smart traffic: %s; no lane changes or speeds", why);
            util::notify("This game version is new to Smart Traffic: no lane changes or speeds, the rest works");
        }
    }
    g_running = true;
    traffic::Update(g_set, now);
    static bool s_was = true;
    static double s_first = -1;  // the first of two presses: one alone is the phone
    util::Pad pad{};
    const bool free = !ui::isOpen() && !ui::textInputActive() && game::driverSeat();
    const bool down = util::padState(&pad) && (pad.buttons & 0x0002) && !(pad.buttons & 0x0300);  // d-pad down alone: with LB or RB it's something else
    const bool press = down && !s_was, twice = press && now - s_first < 0.35 && now >= s_first;
    if (press) s_first = twice ? -1 : now;
    if (!free) s_first = -1;
    if (free && (twice || ui::keyPressed('B'))) traffic::Flash(g_set, now);
    s_was = down;
}
void off() { if (g_running) traffic::Stop(); g_running = false; }
void rows(int id) {
    ui::get(id).items.clear();  // the page is the one from ported_modes2.cpp: its rows and its engine are replaced by these
    ui::get(id)
        .toggle("Smart Traffic", &g_set.enabled, "Drivers near you change lanes with their signals on, make room and drive in their own way. Off gives them back.")
        .toggle("Flash to Pass", &g_set.flash, "Flash your lights while driving: cars ahead of you move right. Menu closed: {Down} twice, or B.")
        .toggle("Pull Onto the Shoulder", &g_set.shoulder, "With no lane to the right, cars you flash pull half off the road and slow down until you're past.")
        .toggle("Flash Sound", &g_set.flashSound, "A short chime when you flash your lights.")
        .integer("Cars per Flash", &g_set.flashCars, 1, 6, 1, "%d", "How many cars ahead answer one flash.")
        .integer("Flash Reach", &g_set.reach, 60, 260, 20, "%d m", "The farthest car that notices you at high speed.")
        .toggle("Police Take Offence", &g_set.cops, "Flash at a police car too often and it comes after you.")
        .integer("Flashes Before a Chase", &g_set.copFlashes, 2, 10, 1, "%d", "At the same officer, less than 15 seconds apart.")
        .toggle("Room for Sirens", &g_set.sirens, "Cars in front of a siren change lanes or slow down.")
        .toggle("Signals", &g_set.signals, "They use their indicators before a lane change.")
        .toggle("Personalities", &g_set.personalities, "Some are calm, some drive fast and hard. The same car always keeps its driver's ways.")
        .integer("Calm Drivers", &g_set.calm, 0, 50, 5, "%d%%", "How many are calm.")
        .integer("Aggressive Drivers", &g_set.aggressive, 0, 50, 5, "%d%%", "How many are in a hurry. Some of them won't let you by.")
        .toggle("Careful in Bad Weather", &g_set.caution, "Rain, snow, fog and night slow them down.")
        .toggle("Slow for Crashes", &g_set.crashes, "They put their hazard lights on, slow down and go around a crash.")
        .integer("Driving Speed", &g_set.speed, 50, 150, 5, "%d%%", "Of what the road allows.")
        .integer("Parked Cars", &g_set.parked, 0, 100, 10, "%d%%", "How many the game parks along the streets while Smart Traffic is on.")
        .info("Now", "Drivers it looks after, changing lanes now, and crashes near you.", [] {
            if (!g_running) return std::string("Off");
            const traffic::Counts c = traffic::Status();
            return util::fmt("%d drivers, %d changing, %d crashes", c.drivers, c.changing, c.crashes);
        });
}
}  // namespace
}  // namespace smart

// ==== both, for ported_world.cpp ====
void streetsInstall() {
    int page = -1, old = -1;
    for (int i = 0, n = ui::menuCount(); i < n; ++i) {
        if (ui::get(i).title == "Traffic & Peds") page = i;
        if (ui::get(i).title == "Smart Traffic") old = i;
    }
    const int id = old >= 0 ? old : ui::create("Smart Traffic");
    smart::rows(id);
    if (page < 0) return util::log("world: the page Traffic & Peds is missing");
    ui::Menu& m = ui::get(page);
    if (old < 0) m.link("Smart Traffic", id, "Drivers change lanes, make room when you flash your lights, and mind sirens, crashes and the weather.");
    m.toggle("Cars Wait Behind You", &wait::g_on, "Stop at a red light, a stop sign, a closed railroad crossing, an open drawbridge or behind a car, and the drivers behind you wait in line instead of going around you. Not while the police are after you.")
        .toggle("No Honking Behind You", &wait::g_noHonking, "With Cars Wait Behind You: they don't honk or yell while they wait.")
        .integer("Patience at Stop Signs", &wait::g_signSeconds, 0, 120, 10, "%d s", "With Cars Wait Behind You: how long they wait at a stop sign. 0 is not at all.");
}
void streetsTick(double now) {
    if (!smart::g_set.enabled && !smart::g_running && !wait::g_on && !wait::g_running) return;
    const Ped me = game::me();
    if (!me.valid()) return;
    const bool pause = !game::exists(me) || yes(CAM::IS_SCREEN_FADED_OUT()) || yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) || weatherfix::missionNow() == 1;  // a mission keeps the game's own streets
    wait::tick(pause);
    smart::tick(now, pause);
}
void streetsOff() {
    wait::g_on = false;
    wait::stop();
    smart::g_set.enabled = false;
    smart::off();
}

}  // namespace nocat::ported_world
