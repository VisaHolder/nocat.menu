// The one place where the picture is changed: DriveView (netscaper-74, d60cfa8, MIT), src/hook.cpp. Once a frame the game makes its main viewport from its
// camera, with a single call. The direction, place and width of the view are changed for that call and put back after it, so the game's own camera never moves:
// aiming, the right stick, Field of View (camfov.cpp, another spot), First Person and the Drift Camera (it places the camera itself, before this) go on working.
// Different from the source: our midhook before and after the call in place of its own redirect. What the call leads to (the game or a launcher) isn't touched.
namespace pic {
struct Packed { float x, y, z; int16_t sx, sy; };  // a place as the game keeps it: metres inside a 32 m square, and which square
struct Axis { float x, y, z, pad; };
struct Pose { Axis r, f, u; Packed at; };           // the start of a camera's frame, and +0x40 of a car or a person
static_assert(sizeof(Pose) == 0x40, "three axes and a packed place");
constexpr size_t kFov = 0x50;
Axes axes(const Pose& p) { return {{p.r.x, p.r.y, p.r.z}, {p.f.x, p.f.y, p.f.z}, {p.u.x, p.u.y, p.u.z}}; }
bool bodyAxes(const Pose& p, Axes* out) {  // of a person or a vehicle: another body size makes them longer
    *out = axes(p);
    for (Vec* v : {&out->r, &out->f, &out->u}) { const float n = sums::length(*v); if (!(n > 0.2f && n < 6.f)) return false; *v = *v * (1 / n); }
    return sums::sound(*out);
}
void put(Pose& p, const Axes& a) { const auto to = [](Axis& x, Vec v) { x.x = v.x, x.y = v.y, x.z = v.z; }; to(p.r, a.r), to(p.f, a.f), to(p.u, a.u); }
Packed packed(Vec v) { const float sx = std::floor(v.x / 32), sy = std::floor(v.y / 32); return {v.x - sx * 32, v.y - sy * 32, v.z, int16_t(sx), int16_t(sy)}; }
Vec between(const Packed& a, const Packed& b) { return {b.x - a.x + 32.f * float(b.sx - a.sx), b.y - a.y + 32.f * float(b.sy - a.sy), b.z - a.z}; }
Packed moved(Packed p, Vec d) {  // the square changes only when the place leaves it
    const auto along = [](float& v, int16_t& square, float by) {
        const bool inside = v >= 0;
        v += by;
        while (v >= 32) v -= 32, square++;
        while (v < (inside ? 0 : -32)) v += 32, square--;
    };
    along(p.x, p.sx, d.x), along(p.y, p.sy, d.y);
    p.z += d.z;
    return p;
}

constexpr uintptr_t kCall = 0x4A24896, kAfter = kCall + 5, kGameMs = 0xABBEF40, kEntityId = 0x9C;
constexpr uintptr_t kHair = 0x3B073B, kCameraPlace = 0xA02CF70;
constexpr uint32_t kStaleMs = 400;

struct Word {  // what the script says on each of its frames
    uint32_t ms = 0;
    double at = 0;       // s, the clock below
    bool corners = false, body = false, drone = false;
    float strength = 1;
    sums::Drive drive;
    uintptr_t on = 0;    // the person or the vehicle the chest camera hangs on
    uint32_t id = 0;
    Vec chest;           // along its axes
    float ahead = 0.28f, roll = 0, pitch = 0, far_ = 60;
    bool aims = false;
    sums::Drone fly;
    sums::Sticks sticks;
};
Word g_word;
std::atomic_flag g_lock = ATOMIC_FLAG_INIT, g_busy = ATOMIC_FLAG_INIT;
std::atomic<bool> g_stop{false}, g_cutBack{false};
std::atomic<int> g_frames{0}, g_bodyFrames{0}, g_droneFrames{0}, g_lost{0};
std::atomic<float> g_yaw{0}, g_fov{0}, g_wide{0}, g_apart{0}, g_miss{0};  // for the lab: the corner's yaw; the view's height as the game had it and as shown; chest to camera; crosshair off, degrees
double clock() {
    static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / double(f.QuadPart); }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) * k;
}
void say(const Word& w) { while (g_lock.test_and_set(std::memory_order_acquire)) {} g_word = w; g_lock.clear(std::memory_order_release); }
Word heard() { while (g_lock.test_and_set(std::memory_order_acquire)) {} const Word w = g_word; g_lock.clear(std::memory_order_release); return w; }

__m128i* g_shown = nullptr;               // where hair reads the camera's place from, once the line below is changed
std::atomic<bool> g_known{false};
void show(const Packed& p) { if (g_shown) { _mm_store_si128(g_shown, _mm_loadu_si128(reinterpret_cast<const __m128i*>(&p))); g_known = true; } }

struct Kept { uint8_t* frame = nullptr; DWORD thread = 0; Pose pose; float fov = 0; } g_kept;  // the game's own, for after the call
struct Mine { sums::Corner corner; double last = 0; float aim = 0, roll = 0, pitch = 0; Vec chest; bool body = false; } g_mine;  // only the camera's thread uses it

void change(uint8_t* frame) {
    Mine& m = g_mine;
    const double now = clock();
    const float dt = float(std::clamp(now - m.last, 0.0, 0.1));
    m.last = now;
    Pose p;
    float fov = 0;
    if (!peek(uintptr_t(frame), &p, sizeof p) || !peek(uintptr_t(frame) + kFov, &fov, 4)) return;
    const Axes game = axes(p);
    const Word w = heard();
    uint32_t ms = 0;
    peek(base() + kGameMs, &ms, 4);
    const bool fresh = ms - w.ms <= kStaleMs;  // the game's clock: in a pause the view stays as it is
    if (g_cutBack.exchange(false)) m.corner.reset();
    if (!std::isfinite(fov) || !sums::sound(game)) { show(p.at); return; }
    const Pose was = p;
    float shown = fov;
    bool touched = false;
    if (w.drone) {
        // The game lets the script in on some frames only; the flight goes on by its own sums on the others.
        sums::Drone d = w.fly;
        g_apart = sums::length(between(packed(d.at), p.at));
        if (g_apart < 3.f + 0.5f * sums::length(d.speed)) {  // any other picture is another camera's
            d.step(w.sticks, float(std::clamp(now - w.at, 0.0, 0.1)));
            const sums::Eye e = d.eye();
            put(p, sums::axesOf(e));
            p.at = packed(e.at);
            touched = true;
            ++g_droneFrames;
        } else ++g_lost;
        m.corner.reset();
        m.body = false;
    } else {
        sums::Drive d = w.drive;
        d.live = d.live && w.corners && fresh;
        const sums::Shift s = m.corner.step(d, w.strength, dt);
        g_yaw = s.yaw;
        Axes a = game;
        if (!m.corner.still()) {
            sums::turn(a, s);
            p.at = moved(p.at, sums::orbit(game, a, s.reach));
            shown = sums::widerBy(shown, s.fov);
            touched = true;
        }
        Pose body;
        Axes own;
        uint32_t id = 0;
        const bool on = w.body && fresh && fov > 24.f && w.on && peek(w.on + kEntityId, &id, 4) && id == w.id && peek(w.on + 0x40, &body, sizeof body) && bodyAxes(body, &own);  // (a scope keeps its own view)
        if (on) {
            if (!m.body) m.chest = w.chest, m.aim = w.aims ? 1.f : 0.f, m.roll = m.pitch = 0;
            const float k = sums::share(dt, 0.035f);
            m.chest = m.chest + (w.chest - m.chest) * k;
            m.roll += (w.roll - m.roll) * k;
            m.pitch += (w.pitch - m.pitch) * k;
            m.aim += ((w.aims ? 1.f : 0.f) - m.aim) * sums::share(dt, 0.06f);
            Packed eye = moved(body.at, own.r * m.chest.x + own.f * m.chest.y + own.u * m.chest.z);
            const Vec flat = sums::unit({a.f.x, a.f.y, 0});
            eye = moved(eye, flat * w.ahead);
            const Vec to = between(was.at, eye);  // from the game's camera
            g_apart = sums::length(to);
            if (sums::length(to) < 30.f) {
                const Axes v = sums::chestView(a, to, w.far_, m.aim, m.roll, m.pitch);
                if (sums::sound(v)) {
                    a = v;
                    p.at = eye;
                    shown = sums::widerBy(shown, 24.f * (1 - m.aim));
                    touched = true;
                    ++g_bodyFrames;
                    if (w.aims) g_miss = std::acos(std::clamp(sums::dot(v.f, sums::unit(game.f * w.far_ - to)), -1.f, 1.f)) * sums::kDeg;
                }
            } else ++g_lost;
        }
        m.body = on;
        if (touched) put(p, a);
    }
    g_fov = fov;
    g_wide = shown;
    if (touched && sums::sound(axes(p)) && std::isfinite(p.at.x) && std::isfinite(p.at.y) && std::isfinite(p.at.z)) {
        g_kept = {frame, GetCurrentThreadId(), was, fov};
        if (!poke(uintptr_t(frame), &p, sizeof p) || !poke(uintptr_t(frame) + kFov, &shown, 4)) return;
        show(p.at);
        ++g_frames;
    } else show(was.at);
}
void before(nocat::mid::Context& c) {
    if (g_stop.load(std::memory_order_relaxed) || !c.rdx || g_busy.test_and_set(std::memory_order_acquire)) return;
    g_kept.frame = nullptr;
    change(reinterpret_cast<uint8_t*>(c.rdx));
    if (!g_kept.frame) g_busy.clear(std::memory_order_release);  // nothing to put back: free again at once
}
void after(nocat::mid::Context& c) {
    const Kept k = g_kept;
    if (!k.frame || k.thread != GetCurrentThreadId() || uint64_t(c.rdi) != uint64_t(uintptr_t(k.frame))) return;
    poke(uintptr_t(k.frame), &k.pose, sizeof k.pose);
    poke(uintptr_t(k.frame) + kFov, &k.fov, 4);
    g_kept.frame = nullptr;
    g_busy.clear(std::memory_order_release);
}

// Hair and beards are placed from the game's camera and drawn with the viewport: they came loose from the head by as much as the view had moved. The one line that
// reads the camera's place for them reads the place shown instead (DriveView's hair fix, the same way: the last byte of the address stays, the rest is written at once).
const uint8_t kHairLine[] = {0xC5, 0x79, 0x6F, 0x05};
int32_t g_hairWas = 0, g_hairNow = 0;
bool g_hairIn = false;
bool hairWrite(int32_t from, int32_t to) {
    uint8_t* const block = reinterpret_cast<uint8_t*>(base() + kHair + 5);
    static_assert(((kHair + 5) & 7) == 0, "eight bytes in one write");
    int32_t now = 0;
    if (!peek(base() + kHair + 4, &now, 4) || now != from) return false;
    DWORD old, tmp;
    if (!VirtualProtect(block, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    LONG64 want;
    memcpy(&want, block, 8);
    memcpy(&want, reinterpret_cast<const uint8_t*>(&to) + 1, 3);
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(block), want);
    VirtualProtect(block, 8, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), block, 8);
    return true;
}
uint8_t* pageNear(uintptr_t by) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity, at = by & ~(step - 1);
    for (uintptr_t far_ = step; far_ < 0x70000000; far_ += step)
        for (const uintptr_t p : {at - far_, at + far_}) {
            MEMORY_BASIC_INFORMATION mi;
            if (p < 0x10000 || (p > at) != (p == at + far_) || !VirtualQuery(reinterpret_cast<void*>(p), &mi, sizeof mi) || mi.State != MEM_FREE) continue;
            if (void* got = VirtualAlloc(reinterpret_cast<void*>(p), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<uint8_t*>(got);
        }
    return nullptr;
}
void hairTick() {  // once a picture has said where the view is
    static bool s_done = false;
    if (s_done || !g_shown || !g_known) return;
    s_done = true;
    const uintptr_t line = base() + kHair, next = line + 8;
    const int64_t to = int64_t(reinterpret_cast<uintptr_t>(g_shown)) - int64_t(next);
    int32_t is = 0;
    if (!sig(kHair, kHairLine) || !peek(line + 4, &is, 4) || next + int64_t(is) != base() + kCameraPlace || to != int32_t(to) || uint8_t(to) != uint8_t(is) || !hairWrite(is, int32_t(to))) {
        g_shown = nullptr;
        return util::log("views: hair keeps to the game's own camera (its code isn't what's expected)");
    }
    g_hairWas = is; g_hairNow = int32_t(to); g_hairIn = true;
}

nocat::mid::Hook g_hook[2];
bool g_in = false, g_cant = false;
void takeOut() {
    g_stop = true;
    if (g_hairIn && hairWrite(g_hairNow, g_hairWas)) g_hairIn = false;
    if (!g_hook[0] && !g_hook[1]) return;
    g_hook[0].reset();   // the one before the call first: what it changed is still put back
    Sleep(30);
    g_hook[1].reset();
    const int r = nocat::mid::restore();
    g_in = false;
    util::log("views: the game's own picture code back (%d)", r);
}
bool code() {
    const uint8_t lead[] = {0x48, 0x89, 0xF1, 0x48, 0x89, 0xFA, 0x48, 0x89, 0x86, 0x70, 0x08, 0x00, 0x00, 0xE8}, then[] = {0xC5, 0xF8, 0x28, 0x74, 0x24, 0x30};
    uint32_t ms = 0;
    return sig(kCall - 13, lead) && sig(kAfter, then) && peek(base() + kGameMs, &ms, 4) && std::abs(int(ms) - MISC::GET_GAME_TIMER()) < 1000;
}
bool ready() {  // put in when it is first asked for, and left there passing straight through until the menu is unloaded
    if (g_in || g_cant) return g_in;
    static bool s_tried = false;
    static uint64_t s_at = 0;
    static int s_failed = 0;
    if (!s_tried) {
        s_tried = true;
        const bool good = code();
        if (good) {
            g_hook[0] = nocat::mid::prepare(base() + kCall, before);
            g_hook[1] = nocat::mid::prepare(base() + kAfter, after);
        }
        if (!g_hook[0] || !g_hook[1]) {
            g_hook[0].reset(); g_hook[1].reset();
            g_cant = true;
            util::log("views: %s", good ? "the picture's code can't be hooked" : "the picture's code isn't where 1.0.2.1 has it, or another mod has it");
            return false;
        }
        if (uint8_t* const room = pageNear(base() + kHair)) g_shown = reinterpret_cast<__m128i*>(room + (kCameraPlace & 0xFF));
    }
    if (GetTickCount64() < s_at) return false;
    if (const int r = nocat::mid::waiting() ? nocat::mid::install() : 1; r > 0) { g_in = true; util::log("views: ready"); return true; }
    if (++s_failed >= 5) { g_cant = true; util::log("views: the game's code can't be changed"); }
    s_at = GetTickCount64() + 1000;
    return false;
}
}  // namespace pic
