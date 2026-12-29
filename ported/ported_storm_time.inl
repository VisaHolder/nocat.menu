// Stop Time Except You (Kerosene #578). Included by ported_storm.cpp.
//
// The game has one speed for everybody, so the game runs on and everybody else is stopped:
//   - people on foot and vehicles are pinned (FREEZE_ENTITY_POSITION). A vehicle gets its speed back;
//   - a pinned person would still walk on the spot, so the pose is held too, in vehicles as well. Body Shape's hook on the game's pose
//     routine is used for it (bodyshape.cpp): it calls posed() after each skeleton;
//   - who is fighting you fires blanks, and as rarely as the game lets them, and nobody new notices you;
//   - things in the air, and the clock.
// It looks each frame: pinning does nothing for somebody without a body of their own yet, and one far away can get it later. So who
// moves again is pinned again. Water, smoke, sounds and a body that is already falling go on.
namespace timestop {

// ---- a held pose (timestop/pose_hold.h and hook.cpp) ----
// A skeleton's rows start at [+0], how many there are is at [+0x1D8], its parts are counted at [+0x14] with a pointer each from +0x18, and a
// part's bone count is the u16 at +0x6C. The rows are 48 bytes each: every bone's local pose, the root's, every bone's pose in the ped,
// then a u16 for each bone that says which row it has.
namespace posehold {
namespace {
constexpr int kRow = 0x30, kMostRows = 2048, kMostBones = 4096, kMostParts = 48, kMost = 640;
struct Layout {
    uint8_t* data = nullptr;
    int rows = 0, bones = 0;
    uint8_t* locals() const { return data; }
    uint8_t* poses() const { return data + size_t(rows + 1) * kRow; }
    const uint8_t* places() const { return poses() + poseBytes(); }
    size_t poseBytes() const { return size_t(rows) * kRow; }
    size_t placeBytes() const { return size_t(bones) * 2; }
};
bool read(uintptr_t skeleton, Layout* out) {  // false for one without bones, or numbers no skeleton has
    const auto* s = reinterpret_cast<const uint8_t*>(skeleton);
    if (!s) return false;
    int parts = 0;
    std::memcpy(&out->data, s, sizeof(out->data));
    std::memcpy(&out->rows, s + 0x1D8, sizeof(out->rows));
    std::memcpy(&parts, s + 0x14, sizeof(parts));
    if (!out->data || out->rows <= 0 || out->rows > kMostRows || parts <= 0 || parts > kMostParts) return false;
    out->bones = 0;
    for (int i = 0; i < parts; ++i) {
        const uint8_t* part = nullptr;
        std::memcpy(&part, s + 0x18 + size_t(i) * 8, sizeof(part));
        if (!part) return false;
        uint16_t count = 0;
        std::memcpy(&count, part + 0x6C, sizeof(count));
        out->bones += count;
    }
    return out->bones > 0 && out->bones <= kMostBones;
}
struct Still {  // one skeleton's pose, taken once and put back each frame
    bool taken = false;
    int rows = 0, bones = 0;
    std::vector<uint8_t> locals, poses, places;
    void take(const Layout& at) {
        rows = at.rows, bones = at.bones;
        locals.assign(at.locals(), at.locals() + at.poseBytes());
        poses.assign(at.poses(), at.poses() + at.poseBytes());
        places.assign(at.places(), at.places() + at.placeBytes());
        taken = true;
    }
    // False when the skeleton has other rows now (another detail level, or it's somebody else's): nothing is written.
    bool put(const Layout& at) const {
        if (!taken || at.rows != rows || at.bones != bones || std::memcmp(at.places(), places.data(), places.size())) return false;
        std::memcpy(at.locals(), locals.data(), locals.size());
        std::memcpy(at.poses(), poses.data(), poses.size());
        return true;
    }
};
SRWLOCK g_lock = SRWLOCK_INIT;  // the game poses on several threads, one skeleton each: they read together, changes wait for them
uintptr_t g_keys[kMost] = {};
std::unique_ptr<Still> g_all[kMost];
int g_n = 0;
std::atomic<int> g_count{0}, g_faults{0};
int indexOf(uintptr_t skeleton) {
    for (int i = 0; i < g_n; ++i) if (g_keys[i] == skeleton) return i;
    return -1;
}
__attribute__((noinline)) bool putBack(const Still* s, uintptr_t skeleton) {
    NC_TRY {
        Layout at;
        return read(skeleton, &at) && s->put(at);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        g_faults.fetch_add(1);
        return false;
    }
}
__attribute__((noinline)) void takeFrom(Still* s, uintptr_t skeleton) {
    s->taken = false;
    NC_TRY {
        Layout at;
        if (read(skeleton, &at)) s->take(at);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        s->taken = false;
        g_faults.fetch_add(1);
    }
}
}  // namespace
void posed(uintptr_t skeleton) {
    if (g_count.load(std::memory_order_relaxed) == 0) return;
    AcquireSRWLockShared(&g_lock);
    if (const int i = indexOf(skeleton); i >= 0 && !putBack(g_all[i].get(), skeleton)) takeFrom(g_all[i].get(), skeleton);  // the first time, and when its rows changed
    ReleaseSRWLockShared(&g_lock);
}
bool hold(uintptr_t skeleton) {
    AcquireSRWLockExclusive(&g_lock);
    bool ok = indexOf(skeleton) >= 0;
    if (!ok && skeleton && g_n < kMost) {
        g_all[g_n] = std::make_unique<Still>();
        g_keys[g_n++] = skeleton;
        g_count = g_n;
        ok = true;
    }
    ReleaseSRWLockExclusive(&g_lock);
    return ok;
}
void letGo(uintptr_t skeleton) {
    if (!skeleton) return;
    AcquireSRWLockExclusive(&g_lock);
    if (const int i = indexOf(skeleton); i >= 0) {
        --g_n;
        if (i != g_n) g_keys[i] = g_keys[g_n], g_all[i] = std::move(g_all[g_n]);
        g_keys[g_n] = 0;
        g_all[g_n].reset();
        g_count = g_n;
    }
    ReleaseSRWLockExclusive(&g_lock);
}
void letAllGo() {
    AcquireSRWLockExclusive(&g_lock);
    while (g_n) g_keys[--g_n] = 0, g_all[g_n].reset();
    g_count = 0;
    ReleaseSRWLockExclusive(&g_lock);
}
int held() { return g_count; }
int faults() { return g_faults; }
}  // namespace posehold

// ---- every person and vehicle the game has, straight from its two pools (timestop/pools.h) ----
// The lists we have elsewhere hold only who has a script handle (the author counted 397 of 569 vehicles), and who has none drove on.
// So here a handle is made for those too. A slot's u32 at [+0x28] changes when the slot goes to somebody else. An entity's place is at
// +0x70: three floats, then x and y in cells of 32 m.
namespace pools {
struct Header {
    uint64_t storage;
    uint32_t stride, capacity, used, reserved;
    uint64_t pages, freeHead, slots;
    uint32_t mask, pad;
};
static_assert(sizeof(Header) == 0x38);
struct Place { float x = 0, y = 0, z = 0; };
struct One { Entity e; Place at; };
using HandleOf = void (*)(uint64_t entity, uint64_t* out, int mode);  // the game's own; mode 0 looks a handle up, 2 makes one too
namespace {
bool good(const Entity& h) {
    for (const uint64_t c : {h.a, h.b})
        if (c == 0 || uint32_t(c) == 0xFFFFFFFFu || uint32_t(c >> 32) == 0xFFFFFFFFu) return false;
    return true;
}
bool sane(const Header& h) {
    constexpr uint64_t kEnd = 1ull << 47;
    return h.storage >= 0x10000 && h.storage < kEnd && h.slots >= 0x10000 && h.slots < kEnd && h.stride >= 0x80 && h.stride <= 0x8000 &&
           h.capacity && h.capacity <= 8192 && h.mask && h.used <= h.capacity;
}
// Making a handle takes a slot of another pool, and the game stops dead when that one is full: a good part of it stays free.
int spare(const Header& h) {
    if (!h.capacity || h.used > h.capacity) return 0;
    const int keep = int(std::max(h.capacity / 8, 256u)), left = int(h.capacity - h.used);
    return left > keep ? left - keep : 0;
}
Place placeOf(uint64_t entity) {
    float f[3];
    int16_t cell[2];
    std::memcpy(f, reinterpret_cast<const void*>(entity + 0x70), sizeof(f));
    std::memcpy(cell, reinterpret_cast<const void*>(entity + 0x7C), sizeof(cell));
    return {f[0] + 32.f * float(cell[0]), f[1] + 32.f * float(cell[1]), f[2]};
}
float apart(const Place& a, const Place& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}
struct Slot { uint32_t flags = 0; bool seen = false; Entity handle{}; };
struct Watch {  // one pool, looked at every frame. A slot's handle is asked for once and kept while the slot has the same entity
    int kind;   // the type byte its entities have at +0x30; -1: not checked (vehicles have several)
    std::vector<Slot> slots;
    uint64_t storage = 0;
    int made = 0;
    void look(const Header& h, HandleOf handleOf, int budget, const Place& you, float reach, std::vector<One>* out) {
        if (slots.size() != h.capacity || storage != h.storage) slots.assign(h.capacity, {}), storage = h.storage;
        const auto* flags = reinterpret_cast<const uint32_t*>(h.slots);
        for (uint32_t i = 0; i < h.capacity; ++i) {
            Slot& s = slots[i];
            const uint32_t f = flags[i];
            if ((f & h.mask) != h.mask) { s = {}; continue; }
            const uint64_t entity = h.storage + uint64_t(i) * h.stride;
            if (!s.seen || s.flags != f) { s = {f, true, {}}; continue; }  // new here: it may still be in the making, so it's left for one frame
            if (!good(s.handle)) {
                if (kind >= 0 && *reinterpret_cast<const uint8_t*>(entity + 0x30) != kind) continue;
                alignas(16) uint64_t is[2] = {};
                handleOf(entity, is, 0);
                Entity e{};
                e.a = is[0], e.b = is[1];
                if (!good(e)) {
                    if ((reach > 0 && apart(placeOf(entity), you) > reach) || budget <= 0) continue;
                    --budget, ++made;
                    is[0] = is[1] = 0;
                    handleOf(entity, is, 2);
                    e.a = is[0], e.b = is[1];
                    if (!good(e)) continue;
                }
                s.handle = e;
            }
            out->push_back({s.handle, placeOf(entity)});
        }
    }
};
Watch g_watch[2] = {{3}, {-1}};
const uint64_t *g_pool[2] = {}, *g_handles = nullptr;  // where the game keeps each pool's address
HandleOf g_handleOf = nullptr;
enum class State { Unknown, On, Off } g_state = State::Unknown;
int g_poolFaults = 0;

template <class T = const uint8_t> T* target(const uint8_t* disp) {  // what a rip-relative number at the end of an instruction points at
    int32_t d = 0;
    std::memcpy(&d, disp, 4);
    return reinterpret_cast<T*>(disp + 4 + d);
}
bool is(const uint8_t* at, std::initializer_list<uint8_t> bytes) { return std::equal(bytes.begin(), bytes.end(), at); }
// The pool handles are made in, along the game's own way there: the handle function's call at +0x73, the jump at +0x6B of that, and the pool that
// function takes a slot of (it compares its free list with the end, 0xFFFFFE, and stops the game there).
const uint64_t* handlePool(const uint8_t* handleOf) {
    if (!is(handleOf + 0x73, {0xE8})) return nullptr;
    const uint8_t* const make = target(handleOf + 0x74);
    if (!is(make + 0x6B, {0xE9})) return nullptr;
    const uint8_t* const add = target(make + 0x6C);
    if (!is(add + 0x32, {0x48, 0x8B, 0x0D}) || !is(add + 0x47, {0x3D, 0xFE, 0xFF, 0xFF, 0x00, 0x0F, 0x84})) return nullptr;
    return target<const uint64_t>(add + 0x35);
}
bool prepare() {
    if (g_state != State::Unknown) return g_state == State::On;
    g_state = State::Off;
    const uint8_t* const b = static_cast<const uint8_t*>(getGameBase());
    if (!b || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    const uint8_t* const f = b + 0x2A6520;  // as pools.cpp
    NC_TRY {
        if (is(f, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x57, 0xC0, 0x48, 0x89, 0xD6, 0x48, 0x89, 0xCF, 0xC5, 0xF8, 0x29, 0x44, 0x24,
                   0x20, 0x41, 0x83, 0xF8, 0x02, 0x74, 0x20, 0x41, 0x83, 0xF8, 0x01, 0x75, 0x1E}))
            g_handles = handlePool(f);
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        g_handles = nullptr;
    }
    if (!g_handles) { util::log("stop time: the game's handle code isn't the expected one: only who has a handle is held"); return false; }
    g_pool[0] = reinterpret_cast<const uint64_t*>(b + 0xABB6918);
    g_pool[1] = reinterpret_cast<const uint64_t*>(b + 0xABBE8C8);
    g_handleOf = reinterpret_cast<HandleOf>(const_cast<uint8_t*>(f));
    g_state = State::On;
    return true;
}
bool header(const uint64_t* where, Header* h) {
    if (!*where) return false;
    std::memcpy(h, reinterpret_cast<const void*>(*where), sizeof(*h));
    return true;
}
__attribute__((noinline)) bool look(int kind, const Place& you, float reach, std::vector<One>* out) {
    NC_TRY {
        Header h{}, handles{};
        if (header(g_pool[kind], &h) && sane(h) && header(g_handles, &handles))
            g_watch[kind].look(h, g_handleOf, std::min(64, spare(handles)), you, reach, out);  // some each frame: a stop on a busy street isn't one long one
        return true;
    } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace
int made() { return g_watch[0].made + g_watch[1].made; }
// All people or vehicles there are now, where they are now.
const std::vector<One>& everyone(int kind, const Place& you, float reach) {
    static std::vector<One> s_all[2];
    std::vector<One>& all = s_all[kind];
    all.clear();
    if (prepare()) {
        if (look(kind, you, reach, &all)) return all;
        all.clear();
        if (++g_poolFaults >= 5) g_state = State::Off, util::log("stop time: the game's pools can't be read: only who has a handle is held");
    }
    static Entity s_seen[1024];
    const int n = std::clamp(nocatAll(kind, s_seen, 1024), 0, 1024);
    for (int i = 0; i < n; ++i)
        if (game::exists(s_seen[i])) { const Vector3 p = game::coords(s_seen[i]); all.push_back({s_seen[i], {p.x, p.y, p.z}}); }
    return all;
}
}  // namespace pools
using pools::apart;
using pools::Place;

// ---- who and what stands still (timestop_rules.h) ----
namespace {
enum class Part { Free, Pose, Whole };  // left alone; held in its pose only (it goes where its vehicle goes); and pinned in place
struct Someone {
    bool you = false;        // you, your story character while you're another ped
    bool withYou = false;    // holding you or held by you (a grab, a takedown)
    bool inVehicle = false;
    bool yourRide = false;   // the vehicle you're getting into: whoever sits there has to make room
};
Part partOf(const Someone& s) {
    if (s.you || s.withYou || (s.inVehicle && s.yourRide)) return Part::Free;
    return s.inVehicle ? Part::Pose : Part::Whole;
}
// A vehicle you drive is yours. One you only ride in, or are still getting into, stands still like the rest. A parked one is left alone.
bool vehicleStops(bool youDrive, bool hasDriver, float speed) { return !youDrive && (hasDriver || speed > 0.1f); }
// Who is held already stays so a little past the edge, or somebody standing right on it would stop and go.
bool inside(float area, float metres, bool held) { return area <= 0 || metres <= area + (held ? std::max(3.f, area * 0.05f) : 0.f); }
// Near you each frame, far away less often: there the game often moves them without a body that could be pinned.
double pinAgainAfter(float metres) { return metres < 150.f ? 0 : metres < 400.f ? 0.25 : 1; }
// What flies or rolls, not what's near enough to be in your hands.
bool thingStops(bool attached, float speed, float metres) { return !attached && speed > 0.5f && metres > 1.5f; }

const float kAreas[] = {10.f, 25.f, 50.f, 100.f, 200.f, 500.f, 0.f};  // 0: everyone there is
const char* const kAreaNames[] = {"10 m", "25 m", "50 m", "100 m", "200 m", "500 m", "Everywhere"};
constexpr float kThingReach = 80.f, kPoseReach = 300.f;
constexpr double kScan = 0.1;      // the things, the clock, and who notices you
constexpr int kThingsAScan = 32;   // the loaded objects are many: some of them each time
constexpr int kPeopleATick = 8;    // what they do is asked again in turn
constexpr float kArm = 4.f;        // who is this near can be grabbed or pulled out of a car
constexpr float kCreep = 0.2f;     // moved this far since it was pinned: it isn't, so again
constexpr float kFlap = 0.01f;     // and an animal, put back
constexpr double kPushFor = 0.3;   // a speed set once is sometimes lost
enum Kind { kPed, kVehicle, kThing };

struct Held {
    Entity e{};
    int kind = kPed;
    bool train = false;       // one that runs on rails
    bool slides = false;      // far traffic drives on without a body that could be pinned: put back too
    bool animal = false;      // a bird flies on whatever pins it: it's put back where it was instead
    bool pinned = false, quiet = false, stiff = false, known = false, listed = false;
    double pinnedAt = 0;      // when it was last pinned again
    Place at{};               // where it stands
    Vector3 speed{};
    uintptr_t skeleton = 0;   // its pose is held
};
struct Push { Entity e; Vector3 speed; double until; };
struct KeyHash { size_t operator()(const Entity& h) const { return size_t((h.a ^ (h.b * 0x9E3779B97F4A7C15ull)) * 0xFF51AFD7ED558CCDull >> 20); } };
struct KeySame { bool operator()(const Entity& x, const Entity& y) const { return x.a == y.a && x.b == y.b; } };
bool g_want = false, g_on = false, g_poses = false;
int g_area = 4;
double g_next = 0;
size_t g_thing = 0, g_person = 0;
int g_again = 0, g_putBack = 0, g_scans = 0;
double g_scanMs = 0, g_worstMs = 0;  // what looking costs, for the log
std::unordered_map<Entity, Held, KeyHash, KeySame> g_held;
std::vector<Push> g_pushes;
std::vector<Entity> g_things;
int g_clockAt = -1;
bool g_clockOurs = false;            // it ran until we stopped it

Vector3 speedOf(const Entity& e) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, e, FALSE); }  // GET_ENTITY_SPEED_VECTOR
float length(const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// Its skeleton is asked for again each time: another outfit or detail level can bring another one.
void holdPose(Held& h) {
    if (!g_poses) return;
    const uintptr_t now = bodyshape::nocatSkeleton(h.e);
    if (now == h.skeleton) return;
    posehold::letGo(h.skeleton);
    h.skeleton = now && posehold::hold(now) ? now : 0;
}
void dropPose(Held& h) { posehold::letGo(h.skeleton); h.skeleton = 0; }

bool isTrain(const Entity& v) {
    constexpr uint64_t kIs = 0x3E120E8B03F73707ull;  // ported_trains.cpp's kIsTrain
    const uint64_t key = game::nativeOk(kIs) ? game::modelOf(v) : 0;
    return key && (vh::invoke<uint64_t>(kIs, key) & 0xFF) != 0;
}
// A train goes along its rails whatever pins it: its own speed has to be 0, and stays so once it is.
Vehicle leadOf(const Entity& v) { const Vehicle lead = VEHICLE::_GET_TRAIN_CAR(v); return lead.valid() && isTrain(lead) ? lead : Vehicle(v); }  // the car that drives it
void haltTrain(const Entity& car) { const Vehicle v = leadOf(car); VEHICLE::SET_TRAIN_CRUISE_SPEED(v, 0.f); VEHICLE::SET_TRAIN_SPEED(v, 0.f); }
void pin(Held& h) {
    if (h.pinned || yes(ENTITY::_IS_ENTITY_FROZEN(h.e))) return;  // the game's own, and what another feature froze, stay theirs
    h.speed = h.kind == kPed ? Vector3{} : speedOf(h.e);
    if (h.kind == kVehicle && isTrain(h.e)) h.train = true, haltTrain(h.e);
    ENTITY::FREEZE_ENTITY_POSITION(h.e, TRUE);
    h.pinned = true;
}
// It moved although it's pinned: it had nothing to pin before, or the game let it go. Its first speed is the one it gets back.
void pinAgain(Held& h, float metres, double now) {
    if (now - h.pinnedAt < pinAgainAfter(metres)) return;
    h.pinnedAt = now;
    ++g_again;
    if (h.kind != kPed && !(length(h.speed) > 0.3f)) h.speed = speedOf(h.e);
    if (h.train) return haltTrain(h.e);
    ENTITY::FREEZE_ENTITY_POSITION(h.e, TRUE);
    if (h.kind != kPed) ENTITY::SET_ENTITY_VELOCITY(h.e, Vector3{});
}
void unpin(Held& h, bool push, double now) {
    if (!h.pinned) return;
    h.pinned = false;
    if (sandbox::nocatFrozen(h.e)) return;  // the Freeze Gun has it too: it stays
    ENTITY::FREEZE_ENTITY_POSITION(h.e, FALSE);
    if (h.train) {  // the game has no way to ask for the cruise speed it had: its own trains go about 12 m/s in town
        const float was = length(h.speed);
        const Vehicle lead = leadOf(h.e);
        VEHICLE::SET_TRAIN_CRUISE_SPEED(lead, std::max(was, 12.f));
        if (was > 0.5f) VEHICLE::SET_TRAIN_SPEED(lead, was);
        return;
    }
    if (!push || !(length(h.speed) > 0.3f)) return;
    ENTITY::SET_ENTITY_DYNAMIC(h.e, TRUE);
    PHYSICS::ACTIVATE_PHYSICS(h.e);
    ENTITY::SET_ENTITY_VELOCITY(h.e, h.speed);
    g_pushes.push_back({h.e, h.speed, now + kPushFor});
}
// 100 is a ped's own shoot rate and 1 the least the game takes.
void quiet(Held& h, bool on) {
    if (h.quiet == on) return;
    h.quiet = on;
    PED::SET_PED_SHOOT_RATE(h.e, on ? 1 : 100);
    WEAPON::SET_PED_CHANCE_OF_FIRING_BLANKS(h.e, on ? 1.f : 0.f, on ? 1.f : 0.f);
}
// Somebody you hurt meanwhile stays up and falls when time goes on.
void stiff(Held& h, bool on) {
    if (h.stiff == on) return;
    h.stiff = on;
    PED::SET_PED_CAN_RAGDOLL(h.e, on ? FALSE : TRUE);
}
void letGo(Held& h, bool push, double now) {
    if (!h.pinned && !h.quiet && !h.stiff && !h.skeleton) return;
    dropPose(h);
    if (!game::exists(h.e)) return;
    if (h.kind == kPed) stiff(h, false), quiet(h, false);
    unpin(h, push, now);
}
Held& take(const Entity& e, int kind) {
    Held& h = g_held[e];
    h.e = e, h.kind = kind;
    return h;
}

// ---- everybody ----
struct You {
    Ped me{}, base{};
    Vehicle ride{};          // the vehicle you're in or getting into
    Entity trailer{};        // what it pulls
    bool drives = false, boarding = false;
    Vector3 at{};
};
You you() {
    You y;
    y.me = game::me();
    y.base = game::basePed();
    y.at = game::coords(y.me);
    y.ride = game::vehicle();
    if (!y.ride.valid() || !game::exists(y.ride)) { y.ride = {}; return y; }
    y.boarding = !yes(PED::IS_PED_IN_ANY_VEHICLE(y.me, FALSE, FALSE, FALSE));
    y.drives = !y.boarding && Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(y.ride, -1)) == y.me;
    alignas(16) uint64_t t[2] = {};
    if (y.drives && yes(VEHICLE::GET_VEHICLE_TRAILER_VEHICLE(y.ride, reinterpret_cast<Any>(t)))) y.trailer.a = t[0], y.trailer.b = t[1];
    return y;
}
void person(const You& y, Held& h, double now) {
    const Ped p = h.e;
    const float metres = apart(h.at, {y.at.x, y.at.y, y.at.z});
    Someone s;
    s.you = p == y.me || p == y.base || yes(PED::IS_PED_A_PLAYER(p));
    if (!s.you) {
        s.withYou = metres < 2 * kArm && (yes(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(p, y.me)) || yes(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(y.me, p)));
        s.inVehicle = yes(PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE));
        s.yourRide = s.inVehicle && y.boarding && Entity(PED::GET_VEHICLE_PED_IS_USING(p, FALSE)) == y.ride;
    }
    const Part part = partOf(s);
    if (part == Part::Free) return letGo(h, false, now);
    if (part == Part::Whole) pin(h);
    else unpin(h, false, now);
    if (yes(PED::IS_PED_RAGDOLL(p)) || metres > kPoseReach) {
        dropPose(h);  // a body moves by itself: its pose isn't the animation's. And too far to see it walk on the spot
    } else {
        holdPose(h);
        if (!bodyguards::isBodyguard(p)) stiff(h, true);
    }
    if (yes(PED::IS_PED_IN_COMBAT(p, y.me))) quiet(h, true);
}
void car(const You& y, Held& h, bool moved, double now) {
    // What hangs on your vehicle goes with it.
    const bool drives = y.drives && (h.e == y.ride || (y.trailer.valid() && h.e == y.trailer) || yes(ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(h.e, y.ride)));
    if (drives) return unpin(h, false, now);  // you took it: it's yours, and it starts from standing
    if (h.pinned) return;
    const Ped driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(h.e, -1);
    if (vehicleStops(drives, moved || (driver.valid() && game::exists(driver)), length(speedOf(h.e)))) pin(h);
}
void things(const You& y) {
    if (g_thing >= g_things.size()) {  // all of them had their turn: who is there now
        static Entity s_all[4096];
        const int n = std::clamp(worldGetAll(VH_WORLD_OBJECTS, s_all, 4096), 0, 4096);
        g_things.assign(s_all, s_all + n);
        g_thing = 0;
    }
    for (int i = 0; i < kThingsAScan && g_thing < g_things.size(); ++i) {
        const Entity e = g_things[g_thing++];
        if (!game::exists(e) || g_held.count(e)) continue;
        const Vector3 at = game::coords(e);
        const float metres = game::dist(at, y.at);
        if (metres > kThingReach || !inside(kAreas[g_area], metres, false)) continue;
        if (!thingStops(yes(ENTITY::IS_ENTITY_ATTACHED(e)), length(speedOf(e)), metres)) continue;
        Held& h = take(e, kThing);
        h.at = {at.x, at.y, at.z};
        pin(h);
    }
}

// Each frame. Who is new is stopped at once, who moved is stopped again, and the rest cost nothing but a look in the game's memory.
void scan(double now) {
    const You y = you();
    static std::vector<Held*> s_people;
    s_people.clear();
    for (auto& [key, h] : g_held) h.listed = h.kind == kThing;
    const Place mine{y.at.x, y.at.y, y.at.z};
    for (const int kind : {kPed, kVehicle}) {
        const std::vector<pools::One>& all = pools::everyone(kind, mine, kAreas[g_area]);
        if (all.empty())  // couldn't be read this time, or there is none: nobody is let go for that
            for (auto& [key, h] : g_held)
                if (h.kind == kind) h.listed = game::exists(h.e);
        for (const pools::One& one : all) {
            Held& h = take(one.e, kind);
            h.listed = true;
            const float metres = apart(one.at, mine);
            if (!inside(kAreas[g_area], metres, h.known)) {  // it left the area, or the area left it: it goes on
                if (h.known) letGo(h, true, now), h.known = false;
                continue;
            }
            const bool fresh = !h.known;
            if (fresh && !game::exists(h.e)) continue;  // not one yet for scripts: it's new again next time
            h.known = true;
            const bool moved = !fresh && apart(one.at, h.at) > kCreep;
            // A vehicle's place stays the one it was last looked at, or one that starts slowly would never have moved.
            if (kind == kPed && fresh) h.animal = !yes(PED::IS_PED_HUMAN(h.e));
            if (kind == kPed && h.pinned && moved && metres > kArm && apart(one.at, h.at) < 30.f) h.slides = true;  // so does somebody the game moves without a body
            const bool flies = (h.animal || h.slides) && kind == kPed && h.pinned && !fresh && metres < kPoseReach && !yes(PED::IS_PED_RAGDOLL(h.e)) && !yes(PED::IS_PED_DEAD_OR_DYING(h.e, TRUE));
            if (flies) {
                if (apart(one.at, h.at) > kFlap) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(h.e, game::vec(h.at.x, h.at.y, h.at.z), FALSE, FALSE, FALSE, -1.f), ++g_putBack;
                if (metres < kArm) person(y, h, now);
                else s_people.push_back(&h);
                continue;
            }
            if (kind == kVehicle && h.pinned && !fresh && !h.train && metres < kPoseReach && !(h.e == y.ride) && !(y.trailer.valid() && h.e == y.trailer) &&
                apart(one.at, h.at) > (h.slides ? kFlap : kCreep) && apart(one.at, h.at) < 30.f) {
                if (!std::exchange(h.slides, true)) pinAgain(h, metres, now);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(h.e, game::vec(h.at.x, h.at.y, h.at.z), FALSE, FALSE, FALSE, -1.f), ++g_putBack;
                continue;
            }
            if (fresh || moved || (kind == kPed && !h.pinned)) h.at = one.at;
            if (kind == kPed) {
                if (fresh || metres < kArm) person(y, h, now);  // within your reach: each frame
                else s_people.push_back(&h);
                if (moved && h.pinned) pinAgain(h, metres, now);
            } else if (fresh || h.e == y.ride || (y.trailer.valid() && h.e == y.trailer)) {
                car(y, h, moved, now);
            } else if (moved) {
                const bool was = h.pinned;
                car(y, h, true, now);  // it was parked, or somebody else's to hold, and drives now. Or it hangs on yours
                if (was && h.pinned) pinAgain(h, metres, now);
            }
        }
    }
    for (int i = 0; i < kPeopleATick && i < int(s_people.size()); ++i) person(y, *s_people[g_person++ % s_people.size()], now);
    for (auto it = g_held.begin(); it != g_held.end();) {  // gone since
        Held& h = it->second;
        const bool there = h.listed && (h.kind != kThing || game::exists(h.e));
        const bool out = there && h.kind == kThing && !inside(kAreas[g_area], apart(h.at, mine), true);  // a thing goes on where the area ends, as everybody does
        if (there && !out) { ++it; continue; }
        letGo(h, out, now);
        it = g_held.erase(it);
    }
}
void pushOn(double now) {
    for (size_t i = 0; i < g_pushes.size();) {
        const auto h = g_held.find(g_pushes[i].e);  // stopped again since
        if (now > g_pushes[i].until || (h != g_held.end() && h->second.pinned) || !game::exists(g_pushes[i].e)) {
            g_pushes[i] = g_pushes.back();
            g_pushes.pop_back();
            continue;
        }
        ENTITY::SET_ENTITY_VELOCITY(g_pushes[i].e, g_pushes[i].speed);
        ++i;
    }
}
// The clock stops with them, and runs again only if it ran before: Freeze Clock, a City Look or an always-night game may hold it.
int clockNow() { return CLOCK::GET_CLOCK_HOURS() * 3600 + CLOCK::GET_CLOCK_MINUTES() * 60 + CLOCK::GET_CLOCK_SECONDS(); }
void clockTick() {
    const int t = clockNow();
    if (g_clockAt >= 0 && t != g_clockAt) CLOCK::PAUSE_CLOCK(TRUE, FALSE), g_clockOurs = true;
    g_clockAt = clockNow();
}
void clockBack() {
    if (g_clockOurs) world::clockBack();  // stays still for whoever began to hold it meanwhile
    g_clockOurs = false;
    g_clockAt = -1;
}
bool cutscene() { return yes(AUDIO::_0x5729033625EDA6F2()); }  // IS_CUTSCENE_PLAYING
const char* blocked() {
    const Ped me = game::me();
    if (!me.valid() || !game::exists(me) || loading()) return "Not while the game is loading";
    if (yes(PED::IS_PED_DEAD_OR_DYING(me, TRUE)) || cutscene()) return "Not while you're down or in a cutscene";
    return mission() ? "Not during a mission" : nullptr;
}
std::string tally() {
    int people = 0, vehicles = 0, pinned = 0;
    for (const auto& [key, h] : g_held) {
        if (h.kind != kThing && !h.known) continue;  // outside the area
        people += h.kind == kPed, vehicles += h.kind == kVehicle, pinned += h.pinned;
    }
    std::string s = util::fmt("%s: %d people, %d vehicles, %d pinned, %d poses, %d handles made, pinned again %d times, %d birds put back, %d unreadable", kAreaNames[g_area], people, vehicles, pinned,
                              posehold::held(), pools::made(), g_again, g_putBack, posehold::faults());
    return g_scans ? s + util::fmt("; %.2f ms a look, %.1f at most", g_scanMs / g_scans, g_worstMs) : s;
}
void start() {
    if (const char* why = blocked()) { g_want = false; return util::notify("%s", why); }
    std::string no;
    if (g_poses = bodyshape::nocatPoseHook(&no); !g_poses) util::log("stop time: poses can't be held: %s", no.c_str());
    g_on = g_want = true;
    g_next = 0;
    g_thing = g_things.size();
    g_again = g_putBack = g_scans = 0;
    g_scanMs = g_worstMs = 0;
    g_pushes.clear();
    player::nocatUnnoticed(true);
    g_clockAt = -1, g_clockOurs = false;
    clockTick();
    const double now = util::now();
    const Vector3 at = game::coords(game::me());
    for (const int kind : {kPed, kVehicle}) pools::everyone(kind, {at.x, at.y, at.z}, kAreas[g_area]);  // who is new is left for one look: that was it
    scan(now);
    util::log("stop time: on, %s", tally().c_str());
    util::toast(g_poses ? "Time stopped, except for you" : "Time stopped. People may keep moving on the spot");
}
}  // namespace

void finish(const char* why, bool push) {
    g_want = false;
    if (!g_on) return;
    g_on = false;
    const std::string held = tally();
    const double now = util::now();
    posehold::letAllGo();
    for (auto& [key, h] : g_held) letGo(h, push, now);
    g_held.clear();
    g_things.clear();
    clockBack();
    player::nocatUnnoticed(false);
    util::log("stop time: off (%s), %s", why, held.c_str());
}
bool any() { return g_on || !g_pushes.empty(); }

void tick(double now) {
    if (!g_pushes.empty()) pushOn(now);
    if (!g_on) return;
    if (const char* why = blocked()) {
        finish(why, true);
        return util::toast("Time goes on");
    }
    LARGE_INTEGER a, b, f;
    QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a);
    scan(now);
    QueryPerformanceCounter(&b);
    const double ms = double(b.QuadPart - a.QuadPart) * 1000.0 / double(f.QuadPart);
    ++g_scans, g_scanMs += ms, g_worstMs = std::max(g_worstMs, ms);
    if (now < g_next) return;
    g_next = now + kScan;
    things(you());
    clockTick();
    player::nocatUnnoticed(true);
}

void rows(ui::Menu& m) {
    m.toggle("Stop Time Except You", &g_want, "Everyone and everything around you stands still, and you move, drive and shoot as always. It ends when you die or a mission starts.",
             [] { if (g_want) start(); else finish("menu", true); }).noSave()
        .list("Stop Time Area", &g_area, std::vector<std::string>(std::begin(kAreaNames), std::end(kAreaNames)), "How far around you time stands still. It moves with you.");
}
}  // namespace timestop
