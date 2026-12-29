// Turn-by-turn directions: what to say about the route ahead. Better Directions 1.5.8 by ahhmaggieno, 91d16a1, MIT (licenses/ported/route.txt),
// src/better_directions.cpp. Where the route lies in memory: Route Arrows by SpysyWeeb, MIT; the street names: Street Names by DarthPotato, MIT.
// Taken over as it is but for: our street table, kilometres, the words' capitals, our log. #included by ported_route.cpp, in its anonymous namespace.


constexpr uintptr_t kGpsManagerPointerRva = 0x7BC7E88;
constexpr uintptr_t kGpsManagerRva = 0x7457D40;
constexpr uintptr_t kGpsSlotsOffset = 0x30;
constexpr uintptr_t kGpsSlotCountOffset = 0x38;
constexpr uintptr_t kGpsSlotSize = 0x2FB90;
constexpr uintptr_t kGpsCountOffset = 0x10;
constexpr uintptr_t kGpsPointsOffset = 0xA0;
constexpr int32_t kGpsPointCountMax = 2559;
constexpr int kPointsReadAtOnce = 256;
constexpr double kNamesNear = 1000.0;        // metres of road ahead whose names the game knows for sure
constexpr double kNameLookStep = 500.0;      // metres between looks at how far ahead the game knows road names
constexpr double kForkLookStep = 100.0;      // and further off than kNamesNear, for a road that changes its name
constexpr size_t kNamesKept = 8192;          // places whose names are remembered at the most
constexpr double kCarLookAhead = 700.0;      // metres of it searched for the car
constexpr float kOtherRouteNear = 50.0f;
constexpr float kMaxTurnDistance = 500.0f;
constexpr double kInterstateWarning = 800.0;  // metres: half a mile before an exit
constexpr double kRefreshSeconds = 0.25;
// The game empties a route's slot for a moment each time it plans that route
// anew: a slot counts as empty, and the card goes, only after this long.
constexpr uint64_t kRouteLostMs = 2000;
// After a missed exit the game can go back and forth between a route the way the
// car drives and one back, each for a second or two: one back waits this long.
constexpr uint64_t kRouteBackMs = 3000;
constexpr float kWayStep = 5.0f;     // metres the car moves before the way it drives is worked out anew
constexpr float kWayJump = 100.0f;   // more than this at once is no driving
constexpr double kWayBack = -0.7;    // cosine between that way and the route's below which it runs back
// Turn-name tiers by how far the turn changes the heading (see bendTurn). A
// plain street corner is about 90 degrees, so sharp starts well beyond that.
constexpr float kUTurnMinDegrees = 150.0f;
constexpr float kUTurnMaxDegrees = 220.0f;  // beyond this it is a loop, such as a cloverleaf's ramp
constexpr float kSharpMinDegrees = 120.0f;
constexpr float kTurnMinDegrees = 32.0f;
constexpr float kBearMinDegrees = 12.0f;
constexpr float kKeepMinDegrees = 10.0f;
constexpr float kKeepSpeed = 19.0f;         // m/s above which a slight split reads as "keep"
constexpr float kForkMinDegrees = 2.5f;     // a gentle split still counts when the road changes
constexpr double kHintWithin = 60.0;        // metres after a turn to add a "then" hint
constexpr float kArrivalDistance = 20.0f;   // metres from the route end
constexpr float kOffRouteDistance = 25.0f;  // metres from the route polyline
constexpr double kRouteNearStretch = 60.0;  // metres of route searched for the car, from where it first comes near
constexpr double kDegrees = 180.0 / 3.14159265358979323846;
constexpr double kBendWindow = 12.0;        // metres either side of a point its angle is measured over
constexpr double kRoutePieceMax = 30.0;     // the route's points mostly lie up to 28 metres apart
constexpr double kRouteStartsMost = 45.0;   // metres from the car to the first one left: on I-404 some are 37 apart
constexpr double kLeavesDistance = 12.0;    // metres from the route a car driving away has left it: a wide turn or
                                            // U-turn does not go that far
constexpr double kPathStep = 5.0;           // metres between the points kept of a maneuver's path
constexpr double kPathTolerance = 4.0;      // metres a new route may lie beside that path: about a lane
constexpr double kPathSlack = 15.0;         // metres a new route may be longer between two of its points
// Roundabouts: the route on one of the game's own (kRings) and turning left with it.
constexpr float kVertexCurvatureDegrees = 1.0f;  // a vertex turned this much still counts
constexpr double kRingSweepDegrees = 45.0;       // less of one than this is its first exit: a plain right turn
constexpr float kRingLane = 5.0f;                // metres a point on it lies from its lane at most, or above or below
constexpr double kRingBendGap = 15.0;            // metres between the ring and a bend into or out of it
constexpr double kRingBendLength = 40.0;         // metres of such a bend that belong to the roundabout
// Highways: "Continue on" cards, exits and the compass letter of a numbered road.
constexpr double kContinueRecheck = 250.0;      // metres driven before the road ahead is looked at again
constexpr double kStreetRecheck = 50.0;       // the same where that road is no highway, or not one yet
constexpr double kRoadLookStep = 28.5;          // metres between looks at a road's name along it
constexpr double kRoadGap = 60.0;               // metres without a road's name before the route has left it
constexpr double kUnnamedRampMax = 600.0;       // metres looked along a ramp with no name for the road it leads to
constexpr double kExitCornerDegrees = 60.0;     // a corner this tight is at a ramp's end, not where it splits off
constexpr double kExitTakenDistance = 120.0;    // metres before that corner the car is on the ramp already
constexpr double kMedianUTurnPeak = 75.0;       // degrees: a U-turn's tightest part is this at least, a ramp's far less
constexpr double kLastingNear = 25.0, kLastingFar = 45.0;  // metres from a bend the ways into and out of it are taken
constexpr double kLastingShort = 5.0;           // metres of route too short to tell its way from
constexpr double kLastingLeast = 45.0;          // degrees between them that make it a turn off a main street
constexpr char kExitFirst[] = "Exit, then ";    // so it says this until then
constexpr double kExitNear = 5.0;             // metres a ramp's route passes from the exit's place; its road is 12 off
constexpr double kExitPass = 40.0;            // metres from it the route is taken to pass it
constexpr float kExitHeight = 4.0f;           // metres above or below it: roads cross over each other there
constexpr double kExitHeading = 50.0;         // degrees off the ramp's own heading there
constexpr double kExitDriven = 20.0;          // metres past that place the exit's card goes
constexpr double kOnRamp = 8.0;               // metres from the ramp's middle a car on it is there at most
constexpr float kRampLongest = 1500.0f;       // metres from an exit its ramp can still go on
constexpr double kDirectionStretch = 1500.0;    // metres of a road its compass letter is worked out on
constexpr double kDirectionLeast = 100.0;       // metres it has to get somewhere in for a letter
// The text turns yellow as a maneuver comes up and green when it is due: so many
// seconds away at the car's speed, within these limits in metres.
constexpr double kSoonSeconds = 8.0, kSoonLeast = 90.0, kSoonMost = 300.0;
constexpr double kNowSeconds = 1.5, kNowLeast = 15.0, kNowMost = 45.0;
constexpr double kStageSlack = 5.0;             // metres the car may drift back without the colour going back

struct Point {
    float x, y, z;
};

struct Street {
    uint32_t code, label;
    const char* name;
};

const Street kStreets[] = {
#include "ported_play_streets.inc"
};

// A highway's exit: the place where its ramp has parted from the road.
// Not only ramps: an interstate that goes on under another name is not left by an exit.
enum ExitKind { Ramp, Keep, On };  // Keep: past a ramp on the other side; On: only its name changes

struct Exit {
    Point at;
    uint32_t road;       // the street hash of the highway
    int heading;         // the ramp's there, in degrees from east to north
    int since;           // metres since the ramp split off (On: since the name changed)
    bool left;
    const char* number;  // as on its signs ("6B"), or "" when they have none
    ExitKind kind = Ramp;
};

const Exit kExits[] = {
#include "ported_route_exits.inc"
};

// A roundabout: its middle, and how far its lane is from there. A route's shape does
// not tell one from a lane that jogs, or from a U-turn between the lanes of a wide road.
struct Ring {
    Point middle;
    float radius;
};

const Ring kRings[] = {
#include "ported_route_roundabouts.inc"
};

std::vector<Ring> g_rings(std::begin(kRings), std::end(kRings));

struct Instruction {
    char text[128] = {};
    char distance[32] = {};
    float metres = 0.0f;
    int turnDirection = 1;  // -1: left, 0: straight on, 1: right
    int kind = 0;           // 0: turn, 1: u-turn, 2: only words, 3: roundabout, 4: continue, 5: exit
    int stage = 0;          // 0: some way off yet, 1: coming up, 2: now
    uint32_t road = 0;      // kind 4: the road to continue on; kind 5: the one to leave
    char letter = 0;        // the compass letter that road is shown with (0: none)
};

struct RoundaboutSection {
    double entry;
    double exit;
    double sweep;
    double length;
};

std::vector<RoundaboutSection> g_roundabouts;
double g_namesTo = 0.0;  // metres along the route the game knows the roads' names for

// The instruction stays put while the car approaches its maneuver, so the card
// does not flip between tiers in the middle of a turn. It is kept with the path
// it was worked out on, from the car to past the bend: the game trims the
// route's points as the car passes them, and lays them all again on a reroute.
struct Maneuver {
    bool valid = false;
    std::vector<Point> path;
    std::vector<double> pathDistance;  // metres along the path of each of its points
    double anchor = 0.0;               // metres along the path where the card is due
    double bendEnd = 0.0;              // metres along the path where the maneuver's curve ends
    double car = 0.0;                  // metres along the path the car has reached
    double soonFrom = 0.0;             // metres before the anchor from which it is coming up,
    double nowFrom = 0.0;              // and from which it is now, once the car got that near
    bool driven = false;               // the car has passed its end
    bool atSpeed = false;              // "Continue": worked out at a speed at which slight forks count
    Instruction instruction;
};

Maneuver g_maneuver;
uint64_t g_maneuverMs = 0;  // when the route read last went the way of the held maneuver

// The way the car drives, from where it was a few metres ago: a car can also slide or reverse.
struct Way {
    bool started = false;
    Point from{};
    double x = 0.0, y = 0.0;  // of length 1, or 0 when it is not known
};

Way g_way;

// Many ramps have the name of the highway they leave, right up to the corner at
// their end: once the car has taken an exit, that name is no highway to stay on.
uint32_t g_rampRoad = 0;  // the highway left by the exit taken last (0: none, or the ramp is over)
Point g_rampFrom{};

Instruction g_instruction;
std::vector<Point> g_route;
std::vector<double> g_routeDistance;
std::vector<int64_t> g_routeStreet;  // the street hash at each route point (-1: not looked up yet)

// The names of places on the route, by their x and y.
struct NameAsked {
    uint32_t street = 0;
    uint32_t look = 0;  // the look at the route it was asked in (0: not yet)
    float z = 0.0f;
    bool nearby = false;  // with the car near there
};
std::unordered_map<uint64_t, NameAsked> g_namesAsked;
uint32_t g_look = 0;
Point g_lookFrom{};  // where the car was in that look

int g_followedSlot = -1;     // the route slot the card follows (-1: none yet)
uint64_t g_followedMs = 0;   // when that slot last held a route
uint64_t g_routeReadMs = 0;  // when a route was last read (0: not yet)

bool readMemory(uintptr_t address, void* destination, size_t bytes) {
    if (!destination || bytes == 0) return false;
    return peek(address, destination, bytes);  // ours: guarded, without a call into the system for each
}

template <class T>
bool readValue(uintptr_t address, T& value) {
    return readMemory(address, &value, sizeof value);
}

float flatDistance(Point a, Point b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

bool sanePoint(const float* values) {
    return std::isfinite(values[0]) && std::isfinite(values[1]) && std::isfinite(values[2]) &&
           std::fabs(values[0]) < 100000.0f && std::fabs(values[1]) < 100000.0f && std::fabs(values[2]) < 10000.0f;
}

// Select the same route-slot priority used by Route Arrows. Slot zero is the
// waypoint route; the other slots count only when their route starts nearby.
// A slot earlier in that order takes over at once, a later one only when the
// slot followed has been empty for longer than the game takes to plan anew.
bool selectedRoute(Point player, uint64_t nowMs, uintptr_t* routeSlot, int32_t* pointCount) {
    uint64_t manager = 0;
    uint64_t firstSlot = 0;
    uint16_t slotCount = 0;
    if (!readValue(g_base + kGpsManagerPointerRva, manager) ||
        manager != g_base + kGpsManagerRva ||
        !readValue(manager + kGpsSlotsOffset, firstSlot) || !firstSlot ||
        !readValue(manager + kGpsSlotCountOffset, slotCount) || slotCount == 0 || slotCount > 8) {
        return false;
    }

    // Game route priority from Route Arrows: waypoint, then the later route slots.
    constexpr int kPriority[] = {0, 3, 2, 1};
    bool followedIsEmpty = false;
    for (int index : kPriority) {
        if (index >= slotCount) continue;
        const uintptr_t slot = uintptr_t(firstSlot) + uintptr_t(index) * kGpsSlotSize;
        int32_t count = 0;
        float firstPoint[4] = {};
        // The points behind the car are gone: near the destination that one is all there is left of the route.
        const int least = index == g_followedSlot && nowMs - g_followedMs < kRouteLostMs ? 1 : 2;
        if (!readValue(slot + kGpsCountOffset, count) || count < least || count > kGpsPointCountMax ||
            !readMemory(slot + kGpsPointsOffset, firstPoint, sizeof firstPoint) || !sanePoint(firstPoint) ||
            (index != 0 &&
             flatDistance({firstPoint[0], firstPoint[1], firstPoint[2]}, player) > kOtherRouteNear)) {
            if (index == g_followedSlot) followedIsEmpty = true;
            continue;
        }
        if (followedIsEmpty && nowMs - g_followedMs < kRouteLostMs) return false;
        g_followedSlot = index;
        g_followedMs = nowMs;
        *routeSlot = slot;
        *pointCount = count;
        return true;
    }
    return false;
}

// Reads the route in a slot. One that cannot be read whole leaves the last one as it was.
bool loadRoute(uintptr_t slot, int32_t count, Point player, bool* complete) {
    std::vector<Point> route;
    std::vector<double> distance;
    route.reserve(size_t(count) + 1);
    distance.reserve(size_t(count) + 1);

    float chunk[kPointsReadAtOnce][4] = {};
    float firstRead[4] = {}, lastRead[4] = {};
    double travelled = 0.0;
    bool stopReading = false;
    for (int offset = 0; offset < count && !stopReading;) {
        const int n = std::min(kPointsReadAtOnce, count - offset);
        if (!readMemory(slot + kGpsPointsOffset + sizeof chunk[0] * size_t(offset), chunk,
                        sizeof chunk[0] * size_t(n))) {
            return false;
        }
        if (offset == 0) std::memcpy(firstRead, chunk[0], sizeof firstRead);
        std::memcpy(lastRead, chunk[n - 1], sizeof lastRead);
        for (int i = 0; i < n; ++i) {
            if (!sanePoint(chunk[i])) {
                stopReading = true;
                break;
            }
            const Point point{chunk[i][0], chunk[i][1], chunk[i][2]};
            if (!route.empty()) {
                const Point previous = route.back();
                const double dx = double(point.x) - previous.x;
                const double dy = double(point.y) - previous.y;
                const double dz = double(point.z) - previous.z;
                const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (length < 0.05) continue;
                travelled += length;
            }
            route.push_back(point);
            distance.push_back(travelled);
        }
        offset += n;
    }
    if (route.size() == 1 && flatDistance(route[0], player) <= 2.0 * kRoutePieceMax) {
        // Only the destination: the way there is from the car.
        const Point last = route[0];
        const double length = flatDistance(last, player);
        route.insert(route.begin(), length >= 1.0 ? player : Point{last.x - 1.0f, last.y, last.z});
        distance = {0.0, std::max(1.0, length)};
    }

    // The game may have laid another route while this one was read.
    int32_t countAfter = 0;
    float firstAfter[4] = {}, lastAfter[4] = {};
    const uintptr_t points = slot + kGpsPointsOffset;
    if (route.size() < 2 || !readValue(slot + kGpsCountOffset, countAfter) || countAfter != count ||
        !readMemory(points, firstAfter, sizeof firstAfter) ||
        !readMemory(points + sizeof lastAfter * size_t(count - 1), lastAfter, sizeof lastAfter) ||
        std::memcmp(firstAfter, firstRead, sizeof firstRead) != 0 ||
        (!stopReading && std::memcmp(lastAfter, lastRead, sizeof lastRead) != 0)) {
        return false;
    }

    // Mostly this is the route read last time, less the points passed since: the
    // streets looked up on it still hold, except where the game knew none yet.
    std::vector<int64_t> street(route.size(), -1);
    auto same = [](Point a, Point b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
    size_t old = 0;
    while (old < g_route.size() && !same(g_route[old], route[0])) ++old;
    if (old == g_route.size()) g_namesAsked.clear();
    for (size_t i = 0; i < route.size() && old < g_routeStreet.size() && same(g_route[old], route[i]); ++i, ++old) {
        if (g_routeStreet[old] > 0) street[i] = g_routeStreet[old];
    }
    g_route = std::move(route);
    g_routeDistance = std::move(distance);
    g_routeStreet = std::move(street);
    // The route's end is the destination only when every point was read, and the
    // game itself had room for all of them.
    *complete = !stopReading && count < kGpsPointCountMax;
    return true;
}

Point pointAlong(double distance) {
    if (distance <= 0.0) return g_route.front();
    if (distance >= g_routeDistance.back()) return g_route.back();
    auto next = std::upper_bound(g_routeDistance.begin(), g_routeDistance.end(), distance);
    const size_t high = size_t(next - g_routeDistance.begin());
    const size_t low = high - 1;
    const double span = g_routeDistance[high] - g_routeDistance[low];
    const double t = span > 0.0 ? (distance - g_routeDistance[low]) / span : 0.0;
    const Point a = g_route[low], b = g_route[high];
    return {float(a.x + t * (double(b.x) - a.x)), float(a.y + t * (double(b.y) - a.y)),
            float(a.z + t * (double(b.z) - a.z))};
}

// How far along the route the car is. The game trims the route behind the car,
// so that is the first stretch that comes near it: a later one that does is the
// way back, or a road the route crosses again. `firstNear` is where that
// stretch begins.
double nearestRouteDistance(Point player, double* minHorizontal, double* firstNear) {
    double bestLevelScore = 1e30;
    double bestAnyScore = 1e30;
    double bestLevelAlong = 0.0;
    double bestAnyAlong = 0.0;
    double nearest = 1e30;
    bool foundLevel = false;
    double lookTo = 1e30;
    *firstNear = 0.0;
    for (size_t i = 0; i + 1 < g_route.size() && g_routeDistance[i] <= std::min(lookTo, kCarLookAhead); ++i) {
        const Point a = g_route[i], b = g_route[i + 1];
        const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
        const double lengthSquared = dx * dx + dy * dy;
        if (lengthSquared < 1e-6) continue;
        const double t = std::clamp(((double(player.x) - a.x) * dx + (double(player.y) - a.y) * dy) /
                                        lengthSquared,
                                    0.0, 1.0);
        const double x = a.x + t * dx, y = a.y + t * dy, z = a.z + t * (double(b.z) - a.z);
        const double ox = double(player.x) - x, oy = double(player.y) - y;
        const double horizontal = std::sqrt(ox * ox + oy * oy);
        nearest = std::min(nearest, horizontal);
        if (horizontal <= kOffRouteDistance && lookTo == 1e30) {
            *firstNear = g_routeDistance[i];
            lookTo = g_routeDistance[i] + t * (g_routeDistance[i + 1] - g_routeDistance[i]) + kRouteNearStretch;
        }
        const double vertical = std::fabs(double(player.z) - z);
        const double score = horizontal + vertical * 3.0;
        const double along = g_routeDistance[i] + t * (g_routeDistance[i + 1] - g_routeDistance[i]);
        if (score < bestAnyScore) {
            bestAnyScore = score;
            bestAnyAlong = along;
        }
        if (vertical <= 8.0 && score < bestLevelScore) {
            foundLevel = true;
            bestLevelScore = score;
            bestLevelAlong = along;
        }
    }
    if (nearest == 1e30) nearest = flatDistance(g_route.front(), player);  // it goes straight up
    if (minHorizontal) *minHorizontal = nearest;
    return foundLevel ? bestLevelAlong : bestAnyAlong;
}

// The first route point at least so many metres along the route past this one. The route is never
// shorter than the straight line: whatever is that far away from here is no nearer before that point.
size_t pointPast(size_t index, double metres) {
    const auto from = g_routeDistance.begin() + std::ptrdiff_t(index);
    return size_t(std::lower_bound(from + 1, g_routeDistance.end(), *from + metres) - g_routeDistance.begin());
}

double turnAngle(Point before, Point at, Point after) {
    const double inX = double(at.x) - before.x;
    const double inY = double(at.y) - before.y;
    const double outX = double(after.x) - at.x;
    const double outY = double(after.y) - at.y;
    const double cross = inX * outY - inY * outX;
    const double dot = inX * outX + inY * outY;
    return std::atan2(cross, dot) * kDegrees;
}

// The game also calls four short pieces of other roads I-297: ramps of US-628 and a back road
// beside it. The interstate itself ends at y 6276, and they begin at 6888.
constexpr uint32_t kI297 = 0x75581B26u;
constexpr float kI297North = 6600.0f;

uint32_t askStreet(Point point, uint32_t* crossing) {
    alignas(16) uint64_t street[4] = {};
    alignas(16) uint64_t crossStreet[4] = {};
    PATHFIND::GET_STREET_NAME_AT_COORD(game::vec(point.x, point.y, point.z), Any(uintptr_t(street)), Any(uintptr_t(crossStreet)));
    auto real = [&](uint64_t code) {
        return uint32_t(code) == kI297 && point.y > kI297North ? 0u : uint32_t(code);
    };
    if (crossing) *crossing = real(crossStreet[0]);
    return real(street[0]);
}

// The street at a place. One look at a long route asks for the same places again and again, and so does
// the next look: the answers are kept. One got from far off is asked for once more near there, and none at
// all only counts for this look, as the game knows more names the nearer the car is.
uint32_t streetCodeAt(Point point, uint32_t* crossing) {
    if (crossing) return askStreet(point, crossing);
    uint32_t x = 0, y = 0;
    std::memcpy(&x, &point.x, sizeof x);
    std::memcpy(&y, &point.y, sizeof y);
    const bool nearby = flatDistance(point, g_lookFrom) <= kNamesNear;
    NameAsked& asked = g_namesAsked[uint64_t(x) << 32 | y];
    if (asked.look == 0 || asked.z != point.z ||
        (asked.look != g_look && (asked.street == 0 || (nearby && !asked.nearby)))) {
        asked = {askStreet(point, nullptr), g_look, point.z, nearby};
    }
    return asked.street;
}

const char* lookupStreet(uint32_t code) {
    if (!code) return nullptr;
    for (const Street& street : kStreets)
        if (street.code == code) return street.name;
    return nullptr;
}

// The street at a route point. The points lie on the roads themselves, so this
// tells roads that cross above each other apart better than a place between two.
uint32_t streetAtPoint(size_t index) {
    if (g_routeStreet[index] < 0) g_routeStreet[index] = streetCodeAt(g_route[index], nullptr);
    return uint32_t(g_routeStreet[index]);
}

// An interstate is only left by its exits: whatever bends on it is the road's own
// curve. The other highways have corners and crossings like any street.
enum class RoadKind { Street, Highway, Interstate };

// The number of a numbered road ("I-97", "US-7A", "SR-25", "CR 62"), or 0.
int roadNumber(const char* name) {
    if (!name) return 0;
    for (const char* prefix : {"I-", "US-", "SR-", "CR "}) {
        const size_t length = std::strlen(prefix);
        if (std::strncmp(name, prefix, length) == 0) return std::atoi(name + length);
    }
    return 0;
}

RoadKind roadKind(uint32_t code) {
    const char* name = lookupStreet(code);
    if (!name) return RoadKind::Street;
    if (roadNumber(name) != 0) return name[0] == 'I' ? RoadKind::Interstate : RoadKind::Highway;
    const size_t length = std::strlen(name);
    for (const char* ending : {" Hwy", " Cswy", " Pkwy"}) {
        const size_t endingLength = std::strlen(ending);
        if (length > endingLength && std::strcmp(name + length - endingLength, ending) == 0) return RoadKind::Highway;
    }
    return RoadKind::Street;
}

// Rounded the way a driver reads it: to 25 feet close by, then to 50, and to a tenth of a mile from about 1000 feet.
// Metric (ours): to 10 metres close by, then to 50, and to a tenth of a kilometre from about 1000 metres.
bool metric();  // as the speedometer
void formatDistance(double metres, char* out, size_t size) {
    if (metric()) {
        if (metres >= 975.0) { std::snprintf(out, size, "%.1f km", metres / 1000.0); return; }
        const int step = metres < 100.0 ? 10 : 50;
        std::snprintf(out, size, "%d m", std::max(10, int(std::lround(metres / step)) * step));
        return;
    }
    const double feet = metres * 3.280839895;
    if (feet >= 975.0) {
        std::snprintf(out, size, "%.1f mi", feet / 5280.0);
        return;
    }
    const int step = feet < 200.0 ? 25 : 50;
    std::snprintf(out, size, "%d ft", std::max(25, int(std::lround(feet / step)) * step));
}

// Distance along a line of points of its place nearest to `point`, looking only
// from `from` to `to` along it, and how far that place is from `point`.
double arcNearPoint(const std::vector<Point>& points, const std::vector<double>& along, Point point,
                    double from, double to, double* distance) {
    double best = 1e30;
    double bestArc = from;
    const size_t first = size_t(std::lower_bound(along.begin(), along.end(), from) - along.begin());
    for (size_t i = first > 0 ? first - 1 : 0; i + 1 < points.size() && along[i] <= to; ++i) {
        const Point a = points[i], b = points[i + 1];
        const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
        const double lengthSquared = dx * dx + dy * dy;
        const double span = along[i + 1] - along[i];
        if (lengthSquared < 1e-6 || span <= 0.0) continue;
        const double least = std::clamp((from - along[i]) / span, 0.0, 1.0);
        const double most = std::clamp((to - along[i]) / span, least, 1.0);
        const double t = std::clamp(((double(point.x) - a.x) * dx + (double(point.y) - a.y) * dy) /
                                        lengthSquared,
                                    least, most);
        const double ox = double(point.x) - (a.x + t * dx), oy = double(point.y) - (a.y + t * dy);
        const double d = std::sqrt(ox * ox + oy * oy);
        if (d < best) {
            best = d;
            bestArc = along[i] + t * span;
        }
    }
    if (distance) *distance = best;
    return bestArc;
}

// The instructions as they were worked out, the last ones: for the lab checks.
std::vector<std::string> g_said;
void logInstruction(const Instruction& instruction, const char* details) {
    (void)instruction, (void)details;
}

const char* tierName(double angle, float speed) {
    const double magnitude = std::fabs(angle);
    const bool left = angle > 0.0;
    if (magnitude >= kUTurnMinDegrees) return left ? "U-turn left" : "U-turn right";
    if (magnitude >= kSharpMinDegrees) return left ? "Sharp left" : "Sharp right";
    if (magnitude >= kTurnMinDegrees) return left ? "Turn left" : "Turn right";
    if (magnitude >= kKeepMinDegrees && speed > kKeepSpeed)
        return left ? "Keep left" : "Keep right";
    return left ? "Slight left" : "Slight right";
}

// Finds the route's roundabouts, no further along it than `to`: where its points lie
// on one of the game's rings, and turn left with it.
void findRoundabouts(double to) {
    g_roundabouts.clear();
    float west = 1e9f, east = -1e9f, south = 1e9f, north = -1e9f;
    for (const Point& point : g_route) {
        west = std::min(west, point.x);
        east = std::max(east, point.x);
        south = std::min(south, point.y);
        north = std::max(north, point.y);
    }
    auto turnAt = [](size_t i) { return turnAngle(g_route[i - 1], g_route[i], g_route[i + 1]); };
    for (const Ring& ring : g_rings) {
        const float reach = ring.radius + kRingLane;
        if (ring.middle.x < west - reach || ring.middle.x > east + reach || ring.middle.y < south - reach ||
            ring.middle.y > north + reach) {
            continue;
        }
        auto onRing = [&](size_t i) {
            return std::fabs(flatDistance(g_route[i], ring.middle) - ring.radius) <= kRingLane &&
                   std::fabs(g_route[i].z - ring.middle.z) <= kRingLane;
        };
        for (size_t i = 1; i + 1 < g_route.size() && g_routeDistance[i] <= to; ++i) {
            if (!onRing(i)) {
                const double off = double(flatDistance(g_route[i], ring.middle)) - reach;
                if (off > 1.0) i = pointPast(i, off - 1.0) - 1;
                continue;
            }
            const size_t first = i;
            double sweep = 0.0;
            for (; i + 1 < g_route.size() && onRing(i); ++i) sweep += std::max(0.0, turnAt(i));
            const size_t last = i - 1;
            if (last == first || sweep < kRingSweepDegrees) continue;
            // The bends into and out of the ring are part of it, not turns of their own.
            double entry = g_routeDistance[first], exit = g_routeDistance[last];
            for (size_t j = first; j-- > 1;) {
                const double at = g_routeDistance[j], turn = turnAt(j);
                if (g_routeDistance[first] - at > kRingBendLength || entry - at > kRingBendGap ||
                    turn >= kKeepMinDegrees) {
                    break;
                }
                if (turn <= -kVertexCurvatureDegrees) entry = at;
            }
            for (size_t j = last + 1; j + 1 < g_route.size(); ++j) {
                const double at = g_routeDistance[j], turn = turnAt(j);
                if (at - g_routeDistance[last] > kRingBendLength || at - exit > kRingBendGap ||
                    turn >= kKeepMinDegrees) {
                    break;
                }
                if (turn <= -kVertexCurvatureDegrees) exit = at;
            }
            g_roundabouts.push_back({entry, exit, sweep, g_routeDistance[last] - g_routeDistance[first]});
        }
    }
    std::sort(g_roundabouts.begin(), g_roundabouts.end(),
              [](const RoundaboutSection& a, const RoundaboutSection& b) { return a.entry < b.entry; });
}

// The side a roundabout is left on, seen from the road into it: left (-1), ahead (0) or
// right (1). Back the way it came is round to the left.
int sideOut(const RoundaboutSection& section) {
    const Point in = pointAlong(section.entry);
    const Point from = pointAlong(section.exit), to = pointAlong(section.exit + kBendWindow);
    const double angle = turnAngle(pointAlong(section.entry - kBendWindow), in,
                                   {in.x + to.x - from.x, in.y + to.y - from.y, in.z});
    return std::fabs(angle) < 45.0 ? 0 : angle < 0.0 && angle > -150.0 ? 1 : -1;
}

// Heading change at a place on the route, between the stretch before it and the
// stretch after it.
double windowAngle(double at) {
    return turnAngle(pointAlong(at - kBendWindow), pointAlong(at), pointAlong(at + kBendWindow));
}

// The same at a route point, without looking for its place: every one of a long route is asked.
double windowAngle(size_t index) {
    const double at = g_routeDistance[index], before = at - kBendWindow, after = at + kBendWindow;
    auto between = [](size_t high, double distance) {
        const Point a = g_route[high - 1], b = g_route[high];
        const double span = g_routeDistance[high] - g_routeDistance[high - 1];
        const double t = span > 0.0 ? (distance - g_routeDistance[high - 1]) / span : 0.0;
        return Point{float(a.x + t * (double(b.x) - a.x)), float(a.y + t * (double(b.y) - a.y)),
                     float(a.z + t * (double(b.z) - a.z))};
    };
    size_t low = index, high = index;
    while (low > 0 && g_routeDistance[low - 1] > before) --low;
    while (high < g_route.size() && g_routeDistance[high] <= after) ++high;
    return turnAngle(low > 0 ? between(low, before) : g_route.front(), g_route[index],
                     high < g_route.size() ? between(high, after) : g_route.back());
}

struct Bend {
    double start, end;  // metres along the route where it turns first and last
    double sweep;       // heading change of the whole bend
    double peak;        // the largest window angle in it
};

// The whole bend around the route point `index`: the points next to each other
// where the route turns tightly the same way.
Bend bendAt(size_t index) {
    const double angle = windowAngle(index);
    const double side = angle > 0.0 ? 1.0 : -1.0;
    auto turnAt = [&](size_t i) { return turnAngle(g_route[i - 1], g_route[i], g_route[i + 1]); };
    auto inBend = [&](size_t i, size_t neighbour) {
        return std::fabs(g_routeDistance[i] - g_routeDistance[neighbour]) <= kRoutePieceMax &&
               windowAngle(i) * side >= kKeepMinDegrees;
    };
    size_t first = index, last = index;
    while (first > 1 && inBend(first - 1, first)) --first;
    while (last + 2 < g_route.size() && inBend(last + 1, last)) ++last;

    Bend bend{0.0, 0.0, 0.0, angle};
    for (size_t i = first; i <= last; ++i) {
        const double window = windowAngle(i);
        if (std::fabs(window) > std::fabs(bend.peak)) bend.peak = window;
        bend.sweep += turnAt(i);
    }
    // The window reaches a corner from the straight road before and after it.
    while (first < last && std::fabs(turnAt(first)) < kVertexCurvatureDegrees) ++first;
    while (last > first && std::fabs(turnAt(last)) < kVertexCurvatureDegrees) --last;
    bend.start = g_routeDistance[first];
    bend.end = g_routeDistance[last];
    return bend;
}

uint32_t streetBefore(const Bend& bend) {
    return streetCodeAt(pointAlong(std::max(0.0, bend.start - 10.0)), nullptr);
}

uint32_t streetAfter(const Bend& bend) {
    return streetCodeAt(pointAlong(std::min(bend.end + 10.0, g_routeDistance.back())), nullptr);
}

// The bend's whole heading change, unless it is a loop or no more than its tightest part.
double wholeTurn(const Bend& bend) {
    if (bend.sweep * bend.peak <= 0.0 || std::fabs(bend.sweep) <= std::fabs(bend.peak) ||
        std::fabs(bend.sweep) > kUTurnMaxDegrees) {
        return bend.peak;
    }
    return bend.sweep;
}

// I-404 ends as a main street, with lights, side streets and driveways: that part is no motorway.
constexpr uint32_t kMainStreet = 0xC10DC0E0u;
constexpr float kMainStreetFrom = 2490.0f;  // north of this

bool onMainStreet(Point point, uint32_t code) { return code == kMainStreet && point.y > kMainStreetFrom; }

bool onMainStreet(const Bend& bend) {
    const Point at = pointAlong(bend.start);
    return at.y > kMainStreetFrom && (streetBefore(bend) == kMainStreet || streetAfter(bend) == kMainStreet);
}

// How far the route turns there in the end. At its lights the main street jogs a
// lane aside and back, in bends as tight as a corner's: they come to nothing.
double lastingTurn(const Bend& bend) {
    Point a = pointAlong(bend.start - kLastingFar), b = pointAlong(bend.start - kLastingNear);
    Point c = pointAlong(bend.end + kLastingNear), d = pointAlong(bend.end + kLastingFar);
    double x = double(b.x) - a.x, y = double(b.y) - a.y;
    if (flatDistance(a, b) < kLastingShort) {
        // The route behind the car is gone: that is the way it came.
        x = g_way.x;
        y = g_way.y;
        if (x == 0.0 && y == 0.0) {
            a = pointAlong(0.0);
            b = pointAlong(kLastingShort);
            x = double(b.x) - a.x;
            y = double(b.y) - a.y;
        }
    }
    if (flatDistance(c, d) < kLastingShort) {
        c = pointAlong(g_routeDistance.back() - kLastingShort);
        d = g_route.back();
    }
    const double after = std::atan2(double(d.y) - c.y, double(d.x) - c.x);
    return std::remainder((after - std::atan2(y, x)) * kDegrees, 360.0);
}

// Round through a gap in a road's median. A ramp can turn as far, but not as tightly.
bool isMedianUTurn(const Bend& bend) {
    return std::fabs(bend.sweep) >= kUTurnMinDegrees && std::fabs(bend.sweep) <= kUTurnMaxDegrees &&
           std::fabs(bend.peak) >= kMedianUTurnPeak;
}

// How far a bend turns, for its name. A bend onto another road is a turn of its
// whole heading change, however wide it is drawn; one that stays on its road is
// the road's own curve, and counts by how tight it is.
double bendTurn(const Bend& bend) {
    if (onMainStreet(bend) && !isMedianUTurn(bend)) return lastingTurn(bend);
    const double whole = wholeTurn(bend);
    if (whole == bend.peak) return whole;
    const uint32_t behind = streetBefore(bend), ahead = streetAfter(bend);
    return behind != 0 && ahead != 0 && behind != ahead ? whole : bend.peak;
}

// Whether a bend is only the highway's own curve, which needs no direction: any
// bend of an interstate or its ramps, and on another highway one that is no corner.
bool followsHighway(const Bend& bend) {
    if (onMainStreet(bend)) return !isMedianUTurn(bend) && std::fabs(lastingTurn(bend)) < kLastingLeast;
    const uint32_t behind = streetBefore(bend);
    if (behind == 0 && bend.start > g_namesTo) return std::fabs(bend.peak) < kTurnMinDegrees;  // at least no corner
    if (behind == 0 || behind != streetAfter(bend)) return false;
    const RoadKind kind = roadKind(behind);
    return (kind == RoadKind::Interstate && !isMedianUTurn(bend)) ||
           (kind == RoadKind::Highway && std::fabs(bend.peak) < kTurnMinDegrees &&
            std::fabs(bend.sweep) < kUTurnMinDegrees);
}

// Where the route leaves the road `code` between `from` and `to`: the first route
// point past it, and the road it leads to. A ramp can have no name, so that road
// can be a good way on; `next` is 0 when no name follows at all, as where the game
// does not know the roads that far away. `index` is the route's size when it stays.
struct RoadEnd {
    size_t index;
    uint32_t next;
};

RoadEnd roadEnd(uint32_t code, double from, double to) {
    size_t i = 0;
    while (i < g_route.size() && g_routeDistance[i] <= from) ++i;
    size_t first = i;  // no point before this one is off the road
    while (i < g_route.size() && g_routeDistance[i] <= to) {
        if (streetAtPoint(i) == code) {
            // Points can lie close together: a look every so often is enough.
            const double here = g_routeDistance[i];
            first = ++i;
            while (i + 1 < g_route.size() && g_routeDistance[i + 1] - here <= kRoadLookStep) ++i;
            continue;
        }
        while (i > first && streetAtPoint(i - 1) != code) --i;
        uint32_t next = 0;
        size_t j = i;
        for (; j < g_route.size() && streetAtPoint(j) != code; ++j) {
            const double past = g_routeDistance[j] - g_routeDistance[i];
            if (past > kRoadGap && (next != 0 || past > kUnnamedRampMax)) return {i, next};
            if (next == 0) next = streetAtPoint(j);
        }
        if (j == g_route.size()) return {i, next};
        first = i = j;  // the road goes on: that was one crossing it, or a gap in its name
    }
    return {g_route.size(), 0};
}

// The highway the car is on and the route follows, or 0. A road that crosses can
// be the nearest one to a single place, so more than one of them has to agree.
uint32_t highwayAhead(Point player, double carAlong) {
    const uint32_t shown = g_instruction.road;
    if (roadKind(shown) != RoadKind::Street &&
        roadEnd(shown, carAlong, carAlong + kRoadGap).index == g_route.size()) return shown;
    uint32_t next[3] = {};
    int count = 0;
    for (size_t i = 0; i < g_route.size() && count < 3; ++i) {
        if (g_routeDistance[i] > carAlong) next[count++] = streetAtPoint(i);
    }
    if (roadKind(next[0]) == RoadKind::Street || (next[0] != next[1] && next[0] != next[2])) return 0;
    return streetCodeAt(player, nullptr) == next[0] ? next[0] : 0;
}

// Where the route comes to a part of the interstate `code` that is no motorway, in metres along it: its main
// street, or a gap in its median to turn round in. 1e30 when it does not.
double motorwayEnd(uint32_t code, double carAlong) {
    for (size_t i = 1; i + 1 < g_route.size(); ++i) {
        const double at = g_routeDistance[i];
        if (at <= carAlong) continue;
        if (onMainStreet(g_route[i], code) && streetAtPoint(i) == code) return at;
        if (at < carAlong + 12.0 || std::fabs(windowAngle(i)) < kMedianUTurnPeak) continue;
        const Bend bend = bendAt(i);
        if (isMedianUTurn(bend) && streetBefore(bend) == code) return bend.start;
    }
    return 1e30;
}

// The compass letter a numbered road is signed with, for the way the route
// follows it from `from` on, or 0 when that is not clear. North is +y and east +x.
// Odd numbers are signed north and south, even ones east and west, those of three
// digits too. I-297 runs west from I-97 and back, and its signs call west north.
char roadDirection(uint32_t code, double from) {
    const int number = roadNumber(lookupStreet(code));
    if (number == 0) return 0;
    // A ramp without a name can come first.
    size_t first = 0;
    while (first < g_route.size() && (g_routeDistance[first] < from || streetAtPoint(first) != code)) {
        if (g_routeDistance[first] > from + kUnnamedRampMax) return 0;
        ++first;
    }
    if (first == g_route.size()) return 0;
    from = g_routeDistance[first];
    double to = std::min(from + kDirectionStretch, g_routeDistance.back());
    const RoadEnd end = roadEnd(code, from, to);
    if (end.index < g_route.size()) to = g_routeDistance[end.index];
    const Point a = pointAlong(from), b = pointAlong(to);
    const double east = double(b.x) - a.x, north = double(b.y) - a.y;
    const double length = std::sqrt(east * east + north * north);
    if (length < kDirectionLeast) return 0;
    const bool northSouth = number % 2 != 0;
    const double along = !northSouth ? east : number == 297 ? -east : north;
    if (std::fabs(along) < 0.25 * length) return 0;
    return northSouth ? (along > 0.0 ? 'N' : 'S') : (along > 0.0 ? 'E' : 'W');
}

// A road's name as its signs have it: "I-97 S", "NE 2nd St".
void roadLabel(uint32_t code, char letter, char* out, size_t size) {
    const char* name = lookupStreet(code);
    if (name && letter) std::snprintf(out, size, "%s %c", name, letter);
    else std::snprintf(out, size, "%s", name ? name : "the next street");
}

// Whether what the route turns at `arc` is a roundabout's: its angle is measured over that much either side.
bool isInsideRoundabout(double arc) {
    for (const RoundaboutSection& section : g_roundabouts) {
        if (arc >= section.entry - kBendWindow && arc <= section.exit + kBendWindow) return true;
    }
    return false;
}

// Whether the road can have another name after this route point than before it. Near the car it always can.
// Further off, a few places tell, the same ones each time: past the names the game knows, there is none.
bool nameCanChange(size_t index, double carAlong) {
    const double at = g_routeDistance[index], end = g_routeDistance.back();
    if (at - carAlong <= kNamesNear) return true;
    if (at > g_namesTo + kNameLookStep) return false;
    auto told = [&](size_t i) {
        return std::floor((end - g_routeDistance[i]) / kForkLookStep) !=
               std::floor((end - g_routeDistance[i - 1]) / kForkLookStep);
    };
    size_t before = index, after = index + 1;
    while (before > 1 && (at - g_routeDistance[before] < 10.0 || !told(before))) --before;
    while (after + 1 < g_route.size() && (g_routeDistance[after] - at < 10.0 || !told(after))) ++after;
    return streetAtPoint(before) != streetAtPoint(after);
}

// Keeps an instruction with the route's path from the car to `past` metres
// beyond the bend, which is as far as its wording depends on the route.
void holdManeuver(const Instruction& instruction, Point player, double carAlong, double anchor,
                  double bendEnd, double past) {
    g_maneuver.valid = true;
    g_maneuver.instruction = instruction;
    g_maneuver.car = 0.0;
    g_maneuver.driven = false;
    g_maneuver.soonFrom = 0.0;
    g_maneuver.nowFrom = 0.0;
    g_maneuver.path.clear();
    g_maneuver.pathDistance.clear();
    // With the points behind the car trimmed, the route can start ahead of it:
    // the path starts at the car all the same.
    double lead = 0.0;
    if (carAlong <= 0.0) {
        const Point a = g_route[0], b = g_route[1];
        const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
        const double length = std::sqrt(dx * dx + dy * dy);
        if (length > 0.0) lead = ((double(a.x) - player.x) * dx + (double(a.y) - player.y) * dy) / length;
        if (lead > 1.0) {
            g_maneuver.path.push_back(player);
            g_maneuver.pathDistance.push_back(0.0);
        } else {
            lead = 0.0;
        }
    }
    g_maneuver.anchor = lead + anchor - carAlong;
    g_maneuver.bendEnd = lead + bendEnd - carAlong;
    const double length = std::min(bendEnd + past, g_routeDistance.back()) - carAlong;
    for (double at = 0.0;; at += kPathStep) {
        const double along = std::min(at, length);
        g_maneuver.path.push_back(pointAlong(carAlong + along));
        g_maneuver.pathDistance.push_back(lead + along);
        if (along >= length) break;
    }
}

// Whether the route read now still goes the way the held instruction was made
// for: every point of its path ahead of the car lies on the route, in order and
// with no detour between them. The first is looked for on the whole stretch of
// route near the car, from `firstNear`: on a hairpin the nearest place can be on
// the other leg.
bool routeKeepsManeuver(double firstNear) {
    bool matched = false;
    double routeAt = firstNear;
    double pathAt = g_maneuver.car;
    for (size_t i = 0; i < g_maneuver.path.size(); ++i) {
        const double along = g_maneuver.pathDistance[i];
        if (along <= g_maneuver.car) continue;
        double distance = 0.0;
        const double slack = matched ? kPathSlack : kRouteNearStretch;
        const double arc = arcNearPoint(g_route, g_routeDistance, g_maneuver.path[i], routeAt,
                                        routeAt + (along - pathAt) + slack, &distance);
        if (distance > kPathTolerance) {
            // With the points behind the car trimmed, the route can start some
            // way ahead of it.
            if (matched || along - g_maneuver.car > kRouteStartsMost) return false;
            continue;
        }
        matched = true;
        routeAt = arc;
        pathAt = along;
    }
    return matched;
}

void followWay(Point player) {
    const double moved = g_way.started ? flatDistance(player, g_way.from) : 0.0;
    if (g_way.started && moved < kWayStep) return;
    const bool drove = g_way.started && moved <= kWayJump;
    g_way.x = drove ? (double(player.x) - g_way.from.x) / moved : 0.0;
    g_way.y = drove ? (double(player.y) - g_way.from.y) / moved : 0.0;
    g_way.from = player;
    g_way.started = true;
}

// Whether the route goes back where the car comes from.
bool routeRunsBack(double carAlong) {
    const Point a = pointAlong(carAlong), b = pointAlong(carAlong + kRoutePieceMax);
    const double length = flatDistance(a, b);
    return length > 0.0 &&
           (g_way.x * (double(b.x) - a.x) + g_way.y * (double(b.y) - a.y)) / length < kWayBack;
}

// With the points behind the car trimmed, the route can start further ahead than
// a car on it may be to its side.
bool routeStartsAhead(Point player) {
    const Point a = g_route[0], b = g_route[1];
    const double dx = double(b.x) - a.x, dy = double(b.y) - a.y;
    const double length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0) return false;
    const double ahead = ((double(a.x) - player.x) * dx + (double(a.y) - player.y) * dy) / length;
    const double aside = ((double(a.x) - player.x) * dy - (double(a.y) - player.y) * dx) / length;
    return ahead > 0.0 && ahead <= kRouteStartsMost && std::fabs(aside) <= kOffRouteDistance;
}

bool g_leftRoute = false;  // the car is driving away from the route

// Whether the car is leaving the route. After a missed turn the game
// keeps the old route for a few seconds, from about where the car went wrong:
// that is long before the car is far from it. It stays left until the car comes
// back to it, or there is a route from the car on. One that runs back from the
// car is none: driving back along a route, the game lays it on behind the car
// bit by bit.
bool leavesRoute(Point player, double nearest, double carAlong) {
    const bool wayKnown = g_way.x != 0.0 || g_way.y != 0.0;
    if (!wayKnown || (nearest <= kLeavesDistance && !routeRunsBack(carAlong))) return g_leftRoute = false;
    const Point there = pointAlong(carAlong);
    const double toward = nearest <= 0.0 ? 0.0 : (g_way.x * (double(there.x) - player.x) +
                                                  g_way.y * (double(there.y) - player.y)) / nearest;
    // Going past the start on the next street over is not coming back. Further on, a car
    // that drives beside the route is on it: a highway is wide.
    if (toward > 0.0 || (carAlong > kLeavesDistance && toward > kWayBack)) g_leftRoute = false;
    else if (toward < kWayBack && nearest > kLeavesDistance) g_leftRoute = true;
    return g_leftRoute;
}

// Moves the car along the held maneuver's path and fills in the instruction.
// False once the bend has been driven, or the car has left the path.
bool showManeuver(Point player, float speed, Instruction* found) {
    double away = 0.0;
    g_maneuver.car = arcNearPoint(g_maneuver.path, g_maneuver.pathDistance, player,
                                  std::max(0.0, g_maneuver.car - 15.0), g_maneuver.car + 40.0, &away);
    if (away > kOffRouteDistance) return false;
    *found = g_maneuver.instruction;
    const double distance = g_maneuver.anchor - g_maneuver.car;
    if (found->kind == 4) {  // where it ends is findInstruction's to see to
        if (found->metres >= 0.0f) {
            found->metres = float(std::max(0.0, distance));
            formatDistance(distance, found->distance, sizeof found->distance);
        }
        return true;
    }
    if (g_maneuver.car >= g_maneuver.bendEnd) {
        g_maneuver.driven = true;
        // Past a ramp's own fork there is no road: its name counts again, and so does where that changes.
        if (found->kind == 5 && away <= kOnRamp) {
            g_rampRoad = found->road;
            g_rampFrom = player;
        }
        return false;
    }

    // Braking for the turn shortens these: the colour does not go back for that.
    if (distance <= std::clamp(speed * kSoonSeconds, kSoonLeast, kSoonMost))
        g_maneuver.soonFrom = std::max(g_maneuver.soonFrom, distance + kStageSlack);
    if (distance <= std::clamp(speed * kNowSeconds, kNowLeast, kNowMost))
        g_maneuver.nowFrom = std::max(g_maneuver.nowFrom, distance + kStageSlack);
    found->stage = distance <= g_maneuver.nowFrom ? 2 : distance <= g_maneuver.soonFrom ? 1 : 0;
    found->metres = float(std::max(0.0, distance));
    if (found->stage == 2) std::snprintf(found->distance, sizeof found->distance, "Now");
    else formatDistance(distance, found->distance, sizeof found->distance);

    // By now the car has taken the exit, and only the turn at the ramp's end is left.
    constexpr size_t kExitFirstLength = sizeof kExitFirst - 1;
    if (distance < kExitTakenDistance && std::strncmp(found->text, kExitFirst, kExitFirstLength) == 0) {
        std::memmove(found->text, found->text + kExitFirstLength, std::strlen(found->text) - kExitFirstLength + 1);
        found->text[0] = char(std::toupper(static_cast<unsigned char>(found->text[0])));
    }
    return true;
}

// The card for while nothing is due: the road to stay on, on a highway or not, and how
// far it is to the next maneuver or the route's end, `distance` metres on (below
// 0: not known, and `distanceText` is shown). That one's own card takes over
// `warning` metres before it.
bool continueOn(Point player, float speed, double carAlong, uint32_t road, double distance, double warning,
                double recheck, const char* distanceText, Instruction* found) {
    // Signs keep a road's letter through its bends, and near its end too little of
    // it is left to tell: once shown, it stays.
    found->letter = g_instruction.road == road ? g_instruction.letter : char(0);
    if (found->letter == 0) found->letter = roadDirection(road, carAlong);
    // The name a ramp still has from the highway it left would send the driver back there.
    const bool named = lookupStreet(road) && road != g_rampRoad;
    if (named) {
        char label[64];
        roadLabel(road, found->letter, label, sizeof label);
        std::snprintf(found->text, sizeof found->text, "Continue on %s", label);
    } else {
        std::snprintf(found->text, sizeof found->text, "Continue straight");
    }
    std::snprintf(found->distance, sizeof found->distance, "%s", distanceText);
    found->metres = float(distance);
    found->turnDirection = 0;
    found->kind = 4;
    found->road = named ? road : 0;
    // Looked at again now and then, when the maneuver is due, and where the road's name ends.
    double until = carAlong + recheck;
    if (distance >= 0.0) until = std::min(until, carAlong + distance - warning);
    const RoadEnd end = roadEnd(road, carAlong, until);
    if (end.index < g_route.size()) until = std::min(until, g_routeDistance[end.index]);
    until = std::max(until, carAlong + 1.0);
    const double anchor = distance >= 0.0 ? carAlong + distance : until;
    holdManeuver(*found, player, carAlong, anchor, until, std::max(0.0, anchor - until));
    g_maneuver.atSpeed = speed > kKeepSpeed;
    char details[48];
    std::snprintf(details, sizeof details, "next in %.0f m", distance);
    logInstruction(*found, details);
    return showManeuver(player, speed, found);
}

// How far along the route the game knows the roads' names: past that a road without one may well have one.
// Near the car it knows them all.
double namesKnownTo(double carAlong) {
    double known = carAlong + kNamesNear;
    double next = carAlong;
    for (size_t i = 0; i < g_route.size(); ++i) {
        if (g_routeDistance[i] < next) continue;
        if (streetAtPoint(i) != 0) known = std::max(known, g_routeDistance[i]);
        next = g_routeDistance[i] + kNameLookStep;
    }
    return known;
}

// The road the route is on for the next metres: the name most points of it have, as a crossing gives its own to one.
uint32_t roadAhead(double carAlong, double within) {
    uint32_t names[4] = {};
    int most = 0;
    uint32_t road = 0;
    for (int i = 0; i < 4; ++i) {
        const double ahead = std::min(15.0 * (i + 1), std::max(0.0, within));
        names[i] = streetCodeAt(pointAlong(carAlong + ahead), nullptr);
        const int times = int(std::count(names, names + i + 1, names[i]));
        if (times > most) {
            most = times;
            road = names[i];
        }
    }
    return road;
}

// Nothing to do for the next `distance` metres (negative: no telling how many).
bool carryOn(Point player, float speed, double carAlong, uint32_t highway, double distance, double warning,
             Instruction* found) {
    const uint32_t road = highway != 0 ? highway : roadAhead(carAlong, distance < 0.0 ? 60.0 : distance);
    const double recheck = highway != 0 ? kContinueRecheck : kStreetRecheck;
    char atLeast[32] = {};  // the route is longer than the game has room for
    if (distance < 0.0) {
        std::snprintf(atLeast, sizeof atLeast, metric() ? "%.0f+ km" : "%.0f+ mi",
                      std::floor((g_routeDistance.back() - carAlong) / (metric() ? 1000.0 : 1609.344)));
    }
    return continueOn(player, speed, carAlong, road, distance, warning, recheck, atLeast, found);
}

// Off the route, until the game has planned another: where it is.
void headForRoute(double nearest, double carAlong, Instruction* found) {
    const uint32_t road = roadAhead(carAlong, 60.0);
    char label[64];
    roadLabel(road, 0, label, sizeof label);
    std::snprintf(found->text, sizeof found->text, "Head to %s", lookupStreet(road) ? label : "the route");
    formatDistance(nearest, found->distance, sizeof found->distance);
    found->metres = float(nearest);
    found->turnDirection = 0;
    found->kind = 2;
}

struct ExitAhead {
    const Exit* exit = nullptr;
    double along = 0.0;   // metres along the route of its place
    double target = 0.0;  // and of what its distance is to
};

// The next exit the route takes. Its ramp passes the exit's place, and the road it leaves does not.
ExitAhead nextExit(double carAlong, bool onInterstate) {
    ExitAhead next;
    const double end = g_routeDistance.back();
    for (const Exit& exit : kExits) {
        // A ramp can still have the interstate's name where it forks in turn, as those of exits 11A-B and 14A-B do.
        if (exit.kind != Ramp && !onInterstate && (exit.kind != Keep || exit.road != g_rampRoad)) continue;
        if (flatDistance(g_route.front(), exit.at) > float(end) + 50.0f) continue;
        // The route can pass the place more than once, as on a bridge over it: each time counts by itself.
        for (double from = std::max(0.0, carAlong); from < end;) {
            const double off = flatDistance(pointAlong(from), exit.at);
            if (off > kExitPass) {
                from += off - kExitPass / 2;
                continue;
            }
            double to = from, along = from, away = 0.0;
            do {
                to = std::min(to + 2 * kExitPass, end);
                along = arcNearPoint(g_route, g_routeDistance, exit.at, from, to, &away);
            } while (along > to - kExitPass / 2 && to < end);
            from = to;
            // A ramp's distance is to where it has parted from the road. Past one, the lane has to be right at the split.
            const double target = exit.kind == Ramp ? along : along - exit.since;
            if (away > kExitNear || target - carAlong < 12.0) continue;
            if (std::fabs(pointAlong(along).z - exit.at.z) > kExitHeight) continue;
            const Point before = pointAlong(along - 8.0), after = pointAlong(along + 8.0);
            const double heading = std::atan2(double(after.y) - before.y, double(after.x) - before.x) * kDegrees;
            if (std::fabs(std::remainder(heading - exit.heading, 360.0)) > kExitHeading) continue;
            if (!next.exit || target < next.target) next = {&exit, along, target};
            break;
        }
    }
    return next;
}

// The card for an exit: its number, and the road its ramp leads to. That far off
// yet, it is the highway to stay on until there.
bool takeExit(Point player, float speed, double carAlong, uint32_t highway, ExitAhead next, Instruction* found) {
    const Exit& exit = *next.exit;
    const double distance = next.target - carAlong;
    if (distance > kInterstateWarning) {
        return carryOn(player, speed, carAlong, highway, distance, kInterstateWarning, found);
    }
    char direction[48];
    // Exits are on the right: one that is not has it on its signs too.
    if (exit.kind == On) {
        std::snprintf(direction, sizeof direction, "Continue");
    } else if (exit.kind == Keep) {
        std::snprintf(direction, sizeof direction, "Keep %s", exit.left ? "left" : "right");
    } else if (exit.number[0]) {
        std::snprintf(direction, sizeof direction, "Take %sexit %s", exit.left ? "left " : "", exit.number);
    } else {
        std::snprintf(direction, sizeof direction, "Exit %s", exit.left ? "left" : "right");
    }
    // The road still has its old name there: where only the name changes, that is some way before.
    const double before = next.along - exit.since - (exit.kind == On ? kRoadGap / 2 : 0.0);
    const RoadEnd ramp = roadEnd(exit.road, std::max(carAlong, before), g_routeDistance.back());
    if (lookupStreet(ramp.next)) {
        char street[64];
        roadLabel(ramp.next, roadDirection(ramp.next, g_routeDistance[ramp.index]), street, sizeof street);
        const bool onto = exit.kind != Ramp || roadNumber(lookupStreet(ramp.next)) != 0;
        const char* to = onto ? "onto" : "to";
        std::snprintf(found->text, sizeof found->text, "%s %s %s", direction, to, street);
    } else {
        std::snprintf(found->text, sizeof found->text, "%s", direction);
    }
    found->turnDirection = exit.kind == On ? 0 : exit.left ? -1 : 1;
    found->kind = 5;
    found->road = exit.kind == Ramp ? exit.road : 0;  // only a ramp leaves the road
    found->letter = g_instruction.road == exit.road ? g_instruction.letter : char(0);
    holdManeuver(*found, player, carAlong, next.target, next.along + kExitDriven, kHintWithin);
    const char* from = lookupStreet(exit.road);
    char details[96];
    std::snprintf(details, sizeof details, "from %s, %.0f m", from ? from : "no name", distance);
    logInstruction(*found, details);
    return showManeuver(player, speed, found);
}

bool routeInstruction(Point player, float speed, uint64_t nowMs, Instruction* found) {
    uintptr_t slot = 0;
    int32_t count = 0;
    bool complete = false;
    if (!selectedRoute(player, nowMs, &slot, &count) || !loadRoute(slot, count, player, &complete)) {
        // Most likely the game is planning the route anew: keep the card.
        if (g_routeReadMs != 0 && nowMs - g_routeReadMs < kRouteLostMs) {
            if (g_maneuver.valid) {
                g_maneuver.valid = showManeuver(player, speed, found);
                if (g_maneuver.valid) return true;
                if (g_maneuver.driven) {  // still on the way: its card stays until there is a route again
                    *found = g_instruction;
                    return true;
                }
                *found = {};
                std::snprintf(found->text, sizeof found->text, "Rerouting");
                found->kind = 2;
                return true;
            }
            *found = g_instruction;
            return found->text[0] != '\0';
        }
        g_maneuver.valid = false;
        return false;
    }
    g_routeReadMs = nowMs;
    ++g_look;
    g_lookFrom = player;
    if (g_namesAsked.size() > kNamesKept) g_namesAsked.clear();

    double nearest = 0.0;
    double firstNear = 0.0;
    const double carAlong = nearestRouteDistance(player, &nearest, &firstNear);
    const bool left = leavesRoute(player, nearest, carAlong);

    // Keep the instruction that is already shown while the car approaches its
    // maneuver: the measured angle, and so the tier, can change while driving
    // through a bend. It expires once the bend has been driven, and it goes
    // when the route no longer takes the path it was made for.
    if (g_maneuver.valid) {
        if (showManeuver(player, speed, found)) {
            if (!routeKeepsManeuver(firstNear)) {
                // Past where it is due the route may well run back: that can be the U-turn itself.
                if (nowMs - g_maneuverMs < kRouteBackMs && g_maneuver.car < g_maneuver.anchor &&
                    routeRunsBack(carAlong)) {
                    return true;
                }
            } else if (!left && (found->kind != 4 || (g_maneuver.car < g_maneuver.bendEnd &&
                                                      g_maneuver.atSpeed == (speed > kKeepSpeed)))) {
                g_maneuverMs = nowMs;
                return true;
            }
        }
        g_maneuver.valid = false;
        *found = {};
    }
    g_maneuverMs = nowMs;

    if (left || (nearest > kOffRouteDistance && (carAlong > 0.0 || !routeStartsAhead(player)))) {
        headForRoute(nearest, carAlong, found);
        return true;
    }

    const double remaining = g_routeDistance.back() - carAlong;
    if (complete && remaining >= 0.0 && remaining < kArrivalDistance) {
        std::snprintf(found->text, sizeof found->text, "You have arrived");
        found->distance[0] = '\0';
        found->metres = float(remaining);
        found->kind = 2;
        return true;
    }

    // Look as far as the route was read, to say how long there is nothing to do.
    uint32_t highway = highwayAhead(player, carAlong);
    if (g_rampRoad != 0) {
        if (flatDistance(player, g_rampFrom) > kRampLongest || (highway != 0 && highway != g_rampRoad) ||
            (highway == 0 && streetCodeAt(player, nullptr) != g_rampRoad &&
             roadEnd(g_rampRoad, carAlong, carAlong + kRoadGap).index != g_route.size())) {
            g_rampRoad = 0;
        } else {
            highway = 0;
        }
    }
    const bool interstate = roadKind(highway) == RoadKind::Interstate;
    const double streetFrom = interstate ? motorwayEnd(highway, carAlong) : 1e30;
    // It is left as other roads are where it has become one before that.
    const bool onInterstate = interstate && (streetFrom == 1e30 ||
                                             roadEnd(highway, carAlong, streetFrom).index < g_route.size());
    const double warning = onInterstate ? kInterstateWarning : double(kMaxTurnDistance);
    const double range = g_routeDistance.back();
    g_namesTo = namesKnownTo(carAlong);
    findRoundabouts(range);
    // Whatever the route does before the next exit's ramp splits off comes first; the bend there is the ramp's.
    const ExitAhead exit = nextExit(carAlong, interstate);
    const double splitsOff = exit.exit ? exit.along - exit.exit->since : 0.0;
    const double reach = exit.exit ? std::min(range, splitsOff - carAlong - kBendWindow) : range;

    size_t turnIndex = 0;
    double turnAngleValue = 0.0;
    Bend bend{};
    bool fork = false;
    uint32_t exitTo = 0;       // on an interstate: the road its exit leads to
    bool unnamedExit = false;  // on an interstate: an exit to a ramp with no name
    if (onInterstate) {
        // It is left where its name ends, however little the route bends there.
        const RoadEnd end = roadEnd(highway, carAlong, exit.exit ? splitsOff - kRoadGap : g_routeDistance.back());
        bool stays = end.index == g_route.size();
        double leaves = stays ? remaining : g_routeDistance[end.index] - carAlong;
        if (!stays && end.next == 0 && leaves > kMaxTurnDistance && g_routeDistance[end.index] >= g_namesTo) {
            // Only the names end there, not the road. The exits do not need them.
            stays = true;
            leaves = remaining;
        }
        if (exit.exit && stays) return takeExit(player, speed, carAlong, highway, exit, found);
        // A ramp without a name leaves it.
        unnamedExit = !stays && end.next == 0;
        if (stays) {
            return carryOn(player, speed, carAlong, highway, complete ? remaining : -1.0, kArrivalDistance, found);
        }
        if (unnamedExit && leaves > kMaxTurnDistance) {
            return carryOn(player, speed, carAlong, highway, leaves, kMaxTurnDistance, found);
        }
        exitTo = end.next;
        for (size_t i = std::max<size_t>(1, end.index - 1); i + 1 < g_route.size(); ++i) {
            const double at = g_routeDistance[i];
            if (i > end.index && at - g_routeDistance[end.index] > 15.0) break;
            const double angle = windowAngle(i);
            if (turnIndex != 0 && std::fabs(angle) <= std::fabs(turnAngleValue)) continue;
            turnIndex = i;
            turnAngleValue = angle;
        }
        if (turnIndex == 0) turnIndex = std::min(end.index, g_route.size() - 1);
        const double at = g_routeDistance[turnIndex];
        bend = {at, at, turnAngleValue, turnAngleValue};
        fork = std::fabs(turnAngleValue) < kKeepMinDegrees;
        if (!fork) {
            bend = bendAt(turnIndex);
            turnAngleValue = wholeTurn(bend);
        }
    }

    // The first real turn outside any roundabout loop. At speed a gentle split
    // whose road name changes (a highway fork or exit) also counts: the route
    // bends only a little, but it leaves the road it was on.
    double lastForkCheck = -1e30;
    double curveEnd = -1e30;
    for (size_t i = 1; !onInterstate && i + 1 < g_route.size(); ++i) {
        const double at = g_routeDistance[i];
        const double distance = at - carAlong;
        if (distance < 12.0 || distance > reach || at < 12.0 || at + 12.0 > g_routeDistance.back()) {
            continue;
        }
        if (at <= curveEnd || isInsideRoundabout(at)) continue;
        const double angle = windowAngle(i);
        const double magnitude = std::fabs(angle);
        if (magnitude >= kKeepMinDegrees) {
            bend = bendAt(i);
            if (followsHighway(bend)) {
                curveEnd = bend.end;
                continue;
            }
            turnIndex = i;
            turnAngleValue = bendTurn(bend);
            break;
        }
        if (speed > kKeepSpeed && magnitude >= kForkMinDegrees && at - lastForkCheck >= 6.0) {
            lastForkCheck = at;
            if (!nameCanChange(i, carAlong)) continue;
            const Bend split{at, at, angle, angle};
            const uint32_t behind = streetBefore(split), ahead = behind != 0 ? streetAfter(split) : 0;
            // A road that crosses gives its name to one place only.
            if (ahead != 0 && behind != ahead &&
                streetCodeAt(pointAlong(std::min(at + 40.0, g_routeDistance.back())), nullptr) != behind) {
                turnIndex = i;
                bend = split;
                turnAngleValue = angle;
                fork = true;
                break;
            }
        }
    }

    // A slight bend right before a real turn (or a roundabout) is the
    // junction's own geometry, not a direction of its own: announce the real
    // maneuver instead.
    while (!onInterstate && turnIndex != 0 && std::fabs(turnAngleValue) < kTurnMinDegrees) {
        const double at = g_routeDistance[turnIndex];
        size_t nextIndex = 0;
        double nextAngle = 0.0;
        Bend nextBend{};
        for (size_t j = turnIndex + 1; j + 1 < g_route.size(); ++j) {
            const double atNext = g_routeDistance[j];
            if (atNext - at > kHintWithin) break;
            if (atNext - at < 12.0 || atNext <= bend.end) continue;
            if (isInsideRoundabout(atNext)) continue;
            if (std::fabs(windowAngle(j)) < kKeepMinDegrees) continue;
            nextBend = bendAt(j);
            if (followsHighway(nextBend)) continue;
            nextIndex = j;
            nextAngle = bendTurn(nextBend);
            break;
        }
        if (nextIndex != 0 && std::fabs(nextAngle) >= kTurnMinDegrees) {
            turnIndex = nextIndex;
            bend = nextBend;
            turnAngleValue = nextAngle;
            fork = false;
            continue;
        }
        bool roundaboutSoon = false;
        for (const RoundaboutSection& section : g_roundabouts) {
            if (section.entry >= at - 1.0 && section.entry - at <= kHintWithin) {
                roundaboutSoon = true;
                break;
            }
        }
        if (roundaboutSoon) {
            turnIndex = 0;
            turnAngleValue = 0.0;
        }
        break;
    }
    const double turnDistance = turnIndex != 0 ? std::max(0.0, bend.start - carAlong) : 1e30;

    // A roundabout is one instruction for the whole loop, given at its exit.
    size_t roundaboutIndex = 0;
    double roundaboutDistance = 1e30;
    for (size_t s = 0; !onInterstate && s < g_roundabouts.size(); ++s) {
        const double distance = g_roundabouts[s].exit - carAlong;
        if (distance < 12.0 || distance > reach) continue;
        roundaboutIndex = s + 1;
        roundaboutDistance = distance;
        break;
    }
    if (exit.exit && !onInterstate && turnIndex == 0 && roundaboutIndex == 0) {
        return takeExit(player, speed, carAlong, highway, exit, found);
    }
    if (std::min(turnDistance, roundaboutDistance) > warning) {
        const double next = std::min(turnDistance, roundaboutDistance);
        if (next < 1e30) return carryOn(player, speed, carAlong, highway, next, warning, found);
        return carryOn(player, speed, carAlong, highway, complete ? remaining : -1.0, kArrivalDistance, found);
    }
    if (roundaboutIndex != 0 && roundaboutDistance <= turnDistance) {
        const RoundaboutSection& section = g_roundabouts[roundaboutIndex - 1];
        const double past = std::min(section.exit + 10.0, g_routeDistance.back());
        uint32_t crossing = 0;
        uint32_t streetCode = streetCodeAt(pointAlong(past), &crossing);
        if (!lookupStreet(streetCode)) streetCode = crossing;
        char street[64];
        roadLabel(streetCode, roadDirection(streetCode, past), street, sizeof street);
        std::snprintf(found->text, sizeof found->text, "Roundabout: exit onto %s", street);
        found->turnDirection = sideOut(section);
        found->kind = 3;
        holdManeuver(*found, player, carAlong, section.exit, section.exit, kHintWithin);
        char details[64];
        std::snprintf(details, sizeof details, "sweep %.0f deg, %.0f m", section.sweep, section.length);
        logInstruction(*found, details);
        return showManeuver(player, speed, found);
    }
    if (turnIndex == 0) return false;

    uint32_t crossing = 0;
    const double past = std::min(bend.end + 10.0, g_routeDistance.back());
    uint32_t streetCode = exitTo;
    if (streetCode == 0) {
        streetCode = streetCodeAt(pointAlong(past), &crossing);
        // A side road without a name has no other: the one that crosses there is the road it leaves.
        const uint32_t behind = streetBefore(bend);
        if (!lookupStreet(streetCode)) streetCode = crossing != behind ? crossing : 0;
        // A road that crosses there gives its name to that one place: the route's own goes on past it.
        auto further = [&](double metres) {
            return streetCodeAt(pointAlong(std::min(bend.end + metres, g_routeDistance.back())), nullptr);
        };
        if (lookupStreet(behind) && further(40.0) == behind) {
            streetCode = behind;
        } else if (streetCode == behind && further(25.0) != behind && further(55.0) != behind) {
            // Nor does it stay on the road it was on: that one's name, or none, only reaches round the corner.
            streetCode = further(40.0);
        }
        if (streetCode == kMainStreet && behind == kMainStreet && !isMedianUTurn(bend) && onMainStreet(bend)) {
            // A left there first crosses its other lanes. A driveway has no name: the game gives the nearest road's.
            streetCode = 0;
            for (double metres : {25.0, 40.0, 55.0}) {
                const uint32_t code = further(metres);
                if (streetCode == 0 && code != kMainStreet) streetCode = code;
            }
        }
    }
    char street[64];
    roadLabel(streetCode, roadDirection(streetCode, past), street, sizeof street);
    const bool ontoInterstate = roadKind(streetCode) == RoadKind::Interstate;

    const double sweep = bend.sweep;
    double angle = turnAngleValue;
    // A U-turn is a bend that turns the heading most of the way round; the
    // 24-metre window alone under-reads a wide U-turn, so use the whole bend.
    // A ramp can turn as far, but a U-turn onto an interstate is one round its median.
    const bool uTurn = !onInterstate && (!ontoInterstate || isMedianUTurn(bend)) &&
                       std::fabs(sweep) >= kUTurnMinDegrees && std::fabs(sweep) <= kUTurnMaxDegrees;
    if ((onInterstate || ontoInterstate) && std::fabs(angle) >= kUTurnMinDegrees) angle = bend.peak;
    const char* side = angle > 0.0 ? "left" : "right";
    char direction[48];
    const char* onto = roadNumber(lookupStreet(streetCode)) != 0 ? "onto" : "at";
    int turnDirection = angle > 0.0 ? -1 : 1;
    bool exits = false;
    if (onInterstate) {
        onto = "onto";
        exits = !ontoInterstate;
        if (std::fabs(angle) < kVertexCurvatureDegrees) {
            // It bends too little there to tell which side the route takes.
            std::snprintf(direction, sizeof direction, "%s", ontoInterstate ? "Continue" : "Exit");
            turnDirection = 0;
        } else if (ontoInterstate) {
            std::snprintf(direction, sizeof direction, "Keep %s", side);
        } else if (std::fabs(bend.peak) >= kExitCornerDegrees || turnAngleValue >= kTurnMinDegrees) {
            // The interstate's name lasts to the end of its ramp: this is the
            // corner there, and exits are on the right whichever way that goes.
            std::snprintf(direction, sizeof direction, "%s%s", kExitFirst, tierName(angle, 0.0f));
            direction[sizeof kExitFirst - 1] = char(std::tolower(static_cast<unsigned char>(direction[sizeof kExitFirst - 1])));
            exits = false;
            onto = roadNumber(lookupStreet(streetCode)) != 0 ? "onto" : "at";
        } else {
            std::snprintf(direction, sizeof direction, "Exit %s", side);
        }
    } else if (fork) {
        std::snprintf(direction, sizeof direction, "Keep %s", side);
    } else if (uTurn) {
        turnDirection = sweep > 0.0 ? -1 : 1;
        std::snprintf(direction, sizeof direction, "U-turn %s", sweep > 0.0 ? "left" : "right");
    } else {
        std::snprintf(direction, sizeof direction, "%s", tierName(angle, speed));
    }

    // When the next turn follows quickly, say so, so the driver is not
    // surprised right after this one. It has to be a different bend: the
    // points still inside this bend are not another turn.
    char thenPart[32] = {};
    const double hintWithin = std::max(kHintWithin, double(speed) * 3.0);
    for (size_t j = turnIndex + 1; j + 1 < g_route.size(); ++j) {
        const double atNext = g_routeDistance[j];
        if (atNext - bend.end > hintWithin) break;
        if (atNext - bend.end < 12.0) continue;
        if (isInsideRoundabout(atNext)) continue;
        if (std::fabs(windowAngle(j)) < kKeepMinDegrees) continue;
        const Bend bendNext = bendAt(j);
        const double angleNext = bendTurn(bendNext);
        if (std::fabs(angleNext) < kTurnMinDegrees || followsHighway(bendNext)) continue;
        std::snprintf(thenPart, sizeof thenPart, ", then %s", angleNext > 0.0 ? "left" : "right");
        break;
    }

    if (unnamedExit) std::snprintf(found->text, sizeof found->text, "%s%s", direction, thenPart);
    else std::snprintf(found->text, sizeof found->text, "%s %s %s%s", direction, onto, street, thenPart);
    found->turnDirection = turnDirection;
    found->kind = uTurn ? 1 : exits ? 5 : 0;
    if (exits) found->road = highway;
    holdManeuver(*found, player, carAlong, bend.start, bend.end, hintWithin);
    const char* from = lookupStreet(onInterstate ? highway : streetBefore(bend));
    char details[128];
    std::snprintf(details, sizeof details, "from %s, %.0f deg, sweep %.0f, peak %.0f, %.0f m", from ? from : "no name",
                  angle, sweep, bend.peak, turnDistance);
    logInstruction(*found, details);
    return showManeuver(player, speed, found);
}

// As long as there is a route, there is something to say about it.
bool findInstruction(Point player, float speed, uint64_t nowMs, Instruction* found) {
    const float place[3] = {player.x, player.y, player.z};
    if (!sanePoint(place)) {  // no telling where the car is: the card stays for a moment
        *found = g_instruction;
        return found->text[0] != '\0' && nowMs - g_routeReadMs < kRouteLostMs;
    }
    if (!std::isfinite(speed)) speed = 0.0f;
    followWay(player);
    if (routeInstruction(player, speed, nowMs, found)) return true;
    if (g_routeReadMs != nowMs) return false;
    g_maneuver.valid = false;
    *found = {};
    std::snprintf(found->text, sizeof found->text, "Continue straight");
    found->metres = -1.0f;
    found->turnDirection = 0;
    found->kind = 4;
    return true;
}
