// Flying the camera in the game's own Photo Studio. #included by ported_photo.cpp, which names where it comes from.
// The follow camera's update (slot 32 of its method table) runs through ours: with the Photo Studio's own flags set, the sticks fly the lens.
// The game's scripts, and so our tick, stand still in the Photo Studio: everything here happens on the camera's own update, without natives.
namespace studio {
constexpr double kPi = 3.14159265358979323846;
struct V { double x = 0, y = 0, z = 0; };
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(V v, double k) { return {v.x * k, v.y * k, v.z * k}; }
double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double response(double value, double dead) {
    const double m = std::clamp((std::abs(value) - dead) / (1.0 - dead), 0.0, 1.0);
    return std::copysign(m * (0.35 + 0.65 * m), value);
}
struct Basis {
    V right, forward, up;
    bool ok() const {
        constexpr double t = 0.005;
        return std::abs(dot(right, right) - 1.0) < t && std::abs(dot(forward, forward) - 1.0) < t && std::abs(dot(up, up) - 1.0) < t &&
               std::abs(dot(right, forward)) < t && std::abs(dot(right, up)) < t && std::abs(dot(forward, up)) < t;
    }
};
struct Packed {  // how the game keeps a place: 32 m cells and what's left over
    float x, y, z;
    uint32_t cells;
    V world() const { return {x + int16_t(uint16_t(cells)) * 32.0, y + int16_t(uint16_t(cells >> 16)) * 32.0, z}; }
    static bool pack(V p, Packed* out) {
        const double cx = std::trunc(p.x / 32.0), cy = std::trunc(p.y / 32.0);
        if (!(cx >= -32768.0 && cx <= 32767.0 && cy >= -32768.0 && cy <= 32767.0) || !std::isfinite(p.z)) return false;
        *out = {float(p.x - cx * 32.0), float(p.y - cy * 32.0), float(p.z), uint32_t(uint16_t(int16_t(cx))) | uint32_t(uint16_t(int16_t(cy))) << 16};
        return true;
    }
};
static_assert(sizeof(Packed) == 16, "the game's layout");
struct Input { V move; double yaw = 0, pitch = 0, zoom = 0, roll = 0; };
struct Fly {
    bool on = false;
    V lens;
    double yaw = 0, pitch = 0, zoom = 0, roll = 0;
    static Basis level(double yaw, double pitch) {
        const double sy = std::sin(yaw), cy = std::cos(yaw), sp = std::sin(pitch), cp = std::cos(pitch);
        return {{cy, -sy, 0.0}, {sy * cp, cy * cp, sp}, {-sy * sp, -cy * sp, cp}};
    }
    void start(V at, const Basis& b) { *this = Fly{true, at, std::atan2(b.forward.x, b.forward.y), std::asin(std::clamp(b.forward.z, -1.0, 1.0))}; }
    Basis advance(const Basis& game, const Input& in, double dt, double speed) {
        constexpr double turn = 2.0 * kPi, deg = kPi / 180.0;
        const double s = std::clamp(dt, 0.0, 0.1);
        yaw = std::remainder(yaw + in.yaw * (90.0 * deg * s), turn);
        pitch = std::remainder(pitch + in.pitch * (70.0 * deg * s), turn);
        roll = std::remainder(roll + in.roll * (34.0 * deg * s), turn);
        const Basis up = level(yaw, pitch), flat = level(std::atan2(game.forward.x, game.forward.y), std::asin(std::clamp(game.forward.z, -1.0, 1.0)));
        const double r = roll + std::atan2(dot(game.right, flat.up), dot(game.right, flat.right)), sr = std::sin(r), cr = std::cos(r);
        const Basis b{up.right * cr + up.up * sr, up.forward, up.up * cr - up.right * sr};
        const V m = in.move * (1.0 / std::max(1.0, std::sqrt(dot(in.move, in.move))));
        lens = lens + (b.right * (m.x * 4.0) + b.forward * (m.y * 6.0) + V{0.0, 0.0, m.z * 2.6}) * (s * speed);
        zoom = std::clamp(zoom + in.zoom * s * speed * 0.58, -1.2, 3.0);
        return b;
    }
    float fov(float stock) const {
        if (zoom == 0 || !std::isfinite(stock) || stock <= 0) return stock;
        return std::clamp(float(stock * std::exp(-zoom)), 2.25f, 110.0f);
    }
};
struct HideButton {  // Y let go hides or shows the Photo Studio's own menu; with it hidden the d-pad is the camera's
    bool down = true, armed = false, hidden = false;  // Y still held from coming in doesn't count
    bool dpad(bool now, bool locked) {
        if (locked) armed = false;
        else if (now && !down) armed = true;
        else if (!now && down && armed) hidden = !hidden, armed = false;
        down = now;
        return hidden && !now && !locked;
    }
};

constexpr uintptr_t kDirector = 0x098C14C8, kDirectorTable = 0x063D97E0, kCameraTable = 0x063D96D0, kUpdate = 0x03222D50, kSlot = kCameraTable + 32 * 8;
constexpr uintptr_t kReadAxis = 0x00A33560, kReadButton = 0x00B1AFB0, kDisable = 0x04BED290, kMutex = 0x0AAD44E0, kLock = 0x00004B40, kUnlock = 0x04D9DAB0;
constexpr uint8_t kUpdateSig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57}, kAxisSig[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x89, 0xD6};
constexpr uint32_t kMoveX = 0x4D8FB4C1, kMoveY = 0xFDA83190, kLookX = 0xA987235F, kLookY = 0xD2047988, kLeftTrigger = 0x26E9DC00, kRightTrigger = 0x8CC9CD42;
constexpr uint32_t kUp = 0x911CB09E, kDown = 0x4403F97F, kLeft = 0xAD7FCC5B, kRight = 0x65F9EC5B, kHide = 0xD596CFB0, kReset = 0xA8F6DE66;
constexpr size_t kLens = 0x50, kFov = 0x70, kRightAt = 0x20, kForwardAt = 0x30, kUpAt = 0x40;

bool g_on = false, g_in = false;
uintptr_t g_base = 0;
void (*g_was)(uint8_t*) = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;
uint8_t* g_camera = nullptr;
Fly g_fly;
HideButton g_hide;
ULONGLONG g_lastUs = 0;
std::atomic<int> g_inside{0};
std::atomic<bool> g_broken{false};

template <class T> T at(const uint8_t* p, size_t o) { T v; memcpy(&v, p + o, sizeof v); return v; }
V vec(const uint8_t* p, size_t o) { float f[3]; memcpy(f, p + o, sizeof f); return {f[0], f[1], f[2]}; }
void put(uint8_t* p, size_t o, V v) { const float f[3] = {float(v.x), float(v.y), float(v.z)}; memcpy(p + o, f, sizeof f); }
float axis(uint32_t c) {
    const float v = reinterpret_cast<float (*)(int, uint32_t)>(g_base + kReadAxis)(2, c);
    return std::isfinite(v) ? std::clamp(v, -1.f, 1.f) : 0.f;
}
bool held(uint32_t c) { return reinterpret_cast<bool (*)(int, uint32_t)>(g_base + kReadButton)(2, c) || axis(c) > 0.5f; }
void lockInput(bool on) { reinterpret_cast<void (*)(void*)>(g_base + (on ? kLock : kUnlock))(reinterpret_cast<void*>(g_base + kMutex)); }

Input read(bool locked, bool* reset, bool* holding) {  // holding: the game's input lock is ours (let go again if something faults)
    uint32_t pad = 0;
    const bool own = pads::layerButtons(&pad);  // the real buttons, also those kept from the game below
    lockInput(true);
    *holding = true;
    const bool dpad = g_hide.dpad(own ? (pad & 0x8000) != 0 : held(kHide), locked);
    Input in;
    if (!locked) {
        *reset = held(kReset);
        in.move.x = response(axis(kMoveX), 0.12);
        in.move.y = -response(axis(kMoveY), 0.12);
        in.move.z = response(axis(kRightTrigger) - axis(kLeftTrigger), 0.04);
        in.yaw = response(axis(kLookX), 0.12);
        in.pitch = -response(axis(kLookY), 0.12);
        if (dpad) {
            if (own) {
                in.zoom = int((pad & 1) != 0) - int((pad & 2) != 0);
                in.roll = int((pad & 4) != 0) - int((pad & 8) != 0);
            } else {
                in.zoom = int(held(kUp)) - int(held(kDown));
                in.roll = int(held(kLeft)) - int(held(kRight));
            }
            // the Photo Studio's menu doesn't move meanwhile. It lapses by itself a quarter of a second after the last time
            if (!own || !pads::guardPad(0xF, 0, 0)) for (uint32_t c : {kUp, kDown, kLeft, kRight}) reinterpret_cast<void (*)(int, uint32_t, bool)>(g_base + kDisable)(2, c, true);
        }
    }
    lockInput(false);
    *holding = false;
    return in;
}
uint8_t* director() {
    uint8_t* d = nullptr;
    uintptr_t table = 0;
    return peek(g_base + kDirector, &d, 8) && d && peek(uintptr_t(d), &table, 8) && table == g_base + kDirectorTable ? d : nullptr;
}
void after(uint8_t* cam, const uint8_t* d, bool reset, bool* holding) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    const ULONGLONG us = ULONGLONG(double(c.QuadPart) * 1e6 / double(f.QuadPart));
    bool again = false;
    const Input in = read(at<uint32_t>(d, 0x430) != 0, &again, holding);
    const Basis game{vec(cam, kRightAt), vec(cam, kForwardAt), vec(cam, kUpAt)};
    Packed p;
    if (reset || again) g_fly = Fly{};
    else if (!g_fly.on && game.ok()) {
        const V lens = at<Packed>(cam, kLens).world();
        if (Packed::pack(lens, &p)) g_fly.start(lens, game);
    }
    if (g_fly.on) {
        if (game.ok()) {
            const float speed = at<float>(d, 0x3AC);  // the Photo Studio's own speed setting
            const Basis b = g_fly.advance(game, in, g_lastUs ? double(us - g_lastUs) / 1e6 : 0.0, std::isfinite(speed) && speed >= 0.f && speed <= 1.f ? speed : 1.f);
            put(cam, kRightAt, b.right);
            put(cam, kForwardAt, b.forward);
            put(cam, kUpAt, b.up);
        }
        if (Packed::pack(g_fly.lens, &p)) memcpy(cam + kLens, &p, sizeof p);
        const float fov = g_fly.fov(at<float>(cam, kFov));
        memcpy(cam + kFov, &fov, sizeof fov);
    }
    g_lastUs = us;
}
void forget(uint8_t* cam) { g_fly = Fly{}; g_hide = HideButton{}; g_camera = cam; g_lastUs = 0; }
void update(uint8_t* cam) {  // the camera's thread
    ++g_inside;
    uint8_t* const d = g_broken ? nullptr : director();
    uint8_t *mine = nullptr, flags[3] = {}, camFlags = 0;
    const bool ours = d && peek(uintptr_t(d) + 0x2D0, &mine, 8) && mine == cam && peek(uintptr_t(d) + 0x434, flags, 3) && (flags[0] & 2) && (flags[1] & 4);
    const bool reset = ours && ((flags[2] & 8) || (peek(uintptr_t(cam) + 0xC4, &camFlags, 1) && (camFlags & 8)));
    g_was(cam);
    AcquireSRWLockExclusive(&g_lock);
    if (!ours) { if (g_camera) forget(nullptr); }
    else {
        if (g_camera != cam) forget(cam);
        volatile bool failed = false;
        static bool s_holding = false;  // under g_lock
        s_holding = false;
        NC_TRY { after(cam, d, reset, &s_holding); } NC_EXCEPT(0) { failed = true; }
        if (failed) {
            g_broken = true;
            if (s_holding) { NC_TRY { lockInput(false); } NC_EXCEPT(0) {} }
            util::log("photo studio: a fault: the game's own camera again until the game restarts");
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    --g_inside;
}

bool swapSlot(uintptr_t from, uintptr_t to) {
    DWORD old = 0, no = 0;
    void* const at = reinterpret_cast<void*>(g_base + kSlot);
    if (!VirtualProtect(at, 8, PAGE_READWRITE, &old)) return false;
    const LONG64 was = InterlockedCompareExchange64(static_cast<volatile LONG64*>(at), LONG64(to), LONG64(from));
    VirtualProtect(at, 8, old, &no);
    return uintptr_t(was) == from;
}
bool ready(const char** why) {
    static const uint8_t lock[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28}, unlock[] = {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0x00, 0x00};
    g_base = base();
    uintptr_t slot = 0;
    uint8_t at[12] = {};  // a launcher may have put a jump to a lock of its own there: calling it is the same
    const bool jump = g_base && peek(g_base + kLock, at, sizeof at) && (at[0] == 0xE9 || (at[0] == 0xFF && at[1] == 0x25) || (at[0] == 0x48 && at[1] == 0xB8 && at[10] == 0xFF && at[11] == 0xE0));
    *why = !g_base ? "not game build 1.0.2.1" : !same(g_base + kUpdate, kUpdateSig, sizeof kUpdateSig) ? "the camera's code differs" :
           !same(g_base + kReadAxis, kAxisSig, sizeof kAxisSig) ? "the pad reading's code differs" :
           !((jump || same(g_base + kLock, lock, sizeof lock)) && same(g_base + kUnlock, unlock, sizeof unlock)) ? "the input lock's code differs" :
           !peek(g_base + kSlot, &slot, 8) || slot != g_base + kUpdate ? "another mod has the camera" : nullptr;
    return !*why;
}
void out() {
    if (!g_in) return;
    if (!swapSlot(uintptr_t(&update), g_base + kUpdate)) util::log("photo studio: the camera couldn't be given back");
    g_in = false;
    for (int i = 0; i < 50 && g_inside; ++i) Sleep(1);
    AcquireSRWLockExclusive(&g_lock);
    forget(nullptr);
    ReleaseSRWLockExclusive(&g_lock);
}
void tick() {
    if (g_on == g_in) return;
    if (!g_on) return out();
    const char* why = nullptr;
    if (ready(&why)) {
        g_was = reinterpret_cast<void (*)(uint8_t*)>(g_base + kUpdate);
        g_in = swapSlot(g_base + kUpdate, uintptr_t(&update));
        if (g_in) return;
        why = "the camera's table can't be written";
    }
    g_on = false;
    util::log("photo studio: off: %s", why);
    util::toast("Fly in Photo Studio can't run in this game: %s", why);
}
}  // namespace studio
