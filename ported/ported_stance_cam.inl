// Drift Camera: ViceUnleashed (placeCamera, lookHere, ruleHere in ViceUnleashed.cpp, the looks and the road's slope in gears.lua), Claus, 8ae93ce, MIT.
// Where the third-person cameras are finished, their fields and the director: FirstPersonRealism (watafoki), fp-drivecam (reqlay), ViceHook, all MIT, through the same.
// The game's own third-person camera is placed on every frame the game draws, from the car's place on that frame. Only the camera the director shows is touched.
// Different from the source: the hook is our own midhook at its two calls (each checked first), and its change of the lens is left out: camfov.cpp has that spot,
// so Field of View goes on working and the drift camera keeps the game's.
namespace dcam {
#include "ported_stance_chasefx.inl"
struct Vec { float x = 0, y = 0, z = 0; Vec operator+(Vec o) const { return {x + o.x, y + o.y, z + o.z}; } Vec operator*(float k) const { return {x * k, y * k, z * k}; } };
float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec unit(Vec a) { const float n = std::sqrt(dot(a, a)); return n > 1e-9f ? a * (1.f / n) : a; }
struct Packed { float x, y, z; int16_t sx, sy; };  // a place as the game keeps it: metres inside a 32 m square, and which square
struct Axis { float x, y, z, pad; Vec vec() const { return {x, y, z}; } void set(Vec v) { x = v.x, y = v.y, z = v.z; } };
struct Pose { Axis right, forward, up; Packed at; };  // the same in a camera (+0x20) and in a car (+0x40)
static_assert(sizeof(Pose) == 0x40, "three axes and a packed place");
bool sound(const Pose& p) {
    for (const Axis* a : {&p.right, &p.forward, &p.up}) { const float n = dot(a->vec(), a->vec()); if (!(n > 0.8f && n < 1.2f)) return false; }
    return std::fabs(dot(p.right.vec(), p.forward.vec())) < 0.05f && std::isfinite(p.at.x) && std::isfinite(p.at.y) && std::isfinite(p.at.z);
}
Packed moved(Packed p, Vec d) {  // the square changes only when the place leaves it
    const auto along = [](float& v, int16_t& square, float by) {
        const bool inside = v >= 0;
        v += by;
        if (v >= 32) v -= 32, square++;
        else if (v < (inside ? 0 : -32)) v += 32, square--;
    };
    along(p.x, p.sx, d.x), along(p.y, p.sy, d.y);
    p.z += d.z;
    return p;
}
Vec between(const Packed& from, const Packed& to) { return {to.x - from.x + 32.f * float(to.sx - from.sx), to.y - from.y + 32.f * float(to.sy - from.sy), to.z - from.z}; }

constexpr uintptr_t kCallA = 0xFBCEB5, kCallB = 0x3223153;  // the follow cameras' calls to the function that finishes a camera (0xFBCF70)
constexpr uintptr_t kDirector = 0x99FECE8, kGameMs = 0xABBEF40, kGameStep = 0xABBEF4C;
constexpr size_t kActive = 0x238;
constexpr uint32_t kStaleMs = 400, kBreakMs = 250;
constexpr float kEase = 0.35f, kFar = 60.f, kGrade = 0.6f, kRide = 0.45f, kSide = 1.5707963f;

struct View {  // what the script side says on each of its frames
    bool on = false;
    float dist = 5.5f, height = 1.6f, aim = 0.7f, gx = 0, gy = 0, look = 0, looks = 0.3f, tvx = 0, tvy = 0;
    chasefx::Settings set;
    uint32_t ms = 0;
};
View g_view;
std::atomic_flag g_lock = ATOMIC_FLAG_INIT, g_busy = ATOMIC_FLAG_INIT;
std::atomic<uintptr_t> g_car{0};
std::atomic<uint32_t> g_frames{0}, g_calls{0}, g_farOff{0};
std::atomic<float> g_weight{0.f}, g_aside{0.f};  // how far it is ours; the view's angle off the nose (for the lab)
std::atomic<bool> g_stop{false};
struct Chaser {  // only the game's camera thread uses it
    float w = 0, nose = 0;
    uint32_t ms = 0, ruleMs = 0;
    bool has = false;
    Pose wrote{};
    chasefx::Rule rule;
    chasefx::Look look;
    Packed was{};
} g_chaser;
View viewNow() { while (g_lock.test_and_set(std::memory_order_acquire)) {} const View v = g_view; g_lock.clear(std::memory_order_release); return v; }
void say(const View& v) { while (g_lock.test_and_set(std::memory_order_acquire)) {} g_view = v; g_lock.clear(std::memory_order_release); }

float ruleHere(Chaser& k, const View& v, const Pose& car, uint32_t ms, float step, float* took) {  // where the view looks, by the rule; TOOK 0: it didn't step
    const Vec f = car.forward.vec();
    if (f.x * f.x + f.y * f.y > 0.01f) k.nose = std::atan2(f.y, f.x);
    const uint32_t gap = ms - k.ruleMs;
    *took = 0;
    if (!k.rule.begun() || gap > 350) { k.ruleMs = ms, k.was = car.at; k.rule.start(k.nose, true, v.tvx, v.tvy); return k.rule.yaw(); }
    if (gap == 0) return k.rule.yaw();  // the same frame again, or paused
    float dt = std::isfinite(step) && step >= 0.0005f && step <= 0.25f ? step : float(gap) * 0.001f;
    if (float(gap) > dt * 1500.f + 1.5f) dt = float(gap) * 0.001f;
    k.ruleMs = ms;
    const Vec m = between(k.was, car.at);
    k.was = car.at;
    *took = dt;
    return k.rule.step(k.nose, m.x, m.y, dt, v.set);
}
float lookHere(Chaser& k, const View& v, const Pose& game, float rule, float dt, bool wanted, bool begins) {  // your look behind or to a side, swung round to, no cut
    const Vec g = game.forward.vec();
    const auto along = [&g](float yaw) { return g.x * std::cos(yaw) + g.y * std::sin(yaw); };
    const bool gameLooks = v.look != 0 && along(rule + v.look) > along(rule);
    float to = v.look;
    if (!wanted) to = gameLooks ? v.look : 0.f;
    else if (!(k.w >= 1)) { if (begins) k.look.set(gameLooks ? v.look : 0.f); to = k.look.at(); }
    if (!(v.looks > 0)) return k.look.set(to), k.look.at();
    return dt > 0 ? k.look.step(to, v.looks, dt, chasefx::wrap(rule - k.nose)) : k.look.at();
}
void place(uintptr_t cam) {
    Chaser& k = g_chaser;
    g_calls.fetch_add(1, std::memory_order_relaxed);
    const uintptr_t car = g_car.load(std::memory_order_acquire), game_ = base();
    const auto none = [&k] { k.w = 0, k.has = false, k.look.set(0); g_weight.store(0.f, std::memory_order_relaxed); };
    if (!car || !game_) return none();
    const View v = viewNow();
    uint32_t ms = 0;
    float step = 0;
    if (!peek(game_ + kGameMs, &ms, 4) || !peek(game_ + kGameStep, &step, 4)) return none();
    const bool wanted = v.on && ms - v.ms <= kStaleMs;
    if (!wanted && !(k.w > 0)) return none();
    uintptr_t director = 0, active = 0;
    if (!peek(game_ + kDirector, &director, 8) || !peek(director + kActive, &active, 8) || active != cam) return;  // not the camera that shows
    Pose game, p;
    if (!peek(cam + 0x20, &game, sizeof(game)) || !sound(game)) return;
    if (k.has && !memcmp(&game, &k.wrote, sizeof(Pose))) return;  // ours already: the second call of a frame
    if (ms - k.ms > kBreakMs) k.w = 0, k.rule.reset(), k.look.set(0);
    k.ms = ms;
    const bool begins = !(k.w > 0);
    const float dt = step > 0 ? std::min(step, 0.1f) : 0.f, d = v.dist;
    k.w = std::clamp(k.w + (wanted ? dt : -dt) / kEase, 0.f, 1.f);
    if (!(k.w > 0) || !peek(car + 0x40, &p, sizeof(p)) || !sound(p)) return none();
    float took = 0;
    float yaw = ruleHere(k, v, p, ms, step, &took);
    g_aside.store(chasefx::wrap(yaw - k.nose), std::memory_order_relaxed);
    yaw += lookHere(k, v, game, yaw, took, wanted, begins);
    Vec off{-d * std::cos(yaw), -d * std::sin(yaw), 0};
    off.z = v.height + std::clamp(v.gx * off.x + v.gy * off.y, -kGrade * d, kGrade * d);
    Vec f = unit(p.up.vec() * v.aim + off * -1.f);  // at the car's middle, AIM up
    const Packed ours = moved(p.at, off);
    const Vec gap = between(game.at, ours);
    if (!(dot(gap, gap) < kFar * kFar)) { g_farOff.fetch_add(1, std::memory_order_relaxed); return none(); }
    float e = k.w * k.w * (3 - 2 * k.w);
    if (dot(game.forward.vec(), f) < -0.5f) e = 1, k.w = 1;  // the two look opposite ways: nothing to ease between
    if (e < 1) f = unit(game.forward.vec() * (1 - e) + f * e);
    const Vec right = unit(cross(f, Vec{0, 0, 1}));
    Pose out = game;
    out.right.set(right), out.forward.set(f), out.up.set(cross(right, f));
    out.at = e < 1 ? moved(game.at, gap * e) : ours;
    if (!sound(out) || !poke(cam + 0x20, &out, sizeof(Pose))) return none();
    k.wrote = out, k.has = true;
    g_weight.store(e, std::memory_order_relaxed);
    g_frames.fetch_add(1, std::memory_order_relaxed);
}
void onFollow(nocat::mid::Context& c) {
    if (!c.rsi || g_stop.load(std::memory_order_relaxed) || !g_car.load(std::memory_order_relaxed) || g_busy.test_and_set(std::memory_order_acquire)) return;
    place(uintptr_t(c.rsi));
    g_busy.clear(std::memory_order_release);
}

nocat::mid::Hook g_hook[2];
bool g_in = false, g_cant = false, g_tried = false;
void shutdown() {
    g_stop = true;
    g_car = 0;
    if (!g_hook[0] && !g_hook[1]) return;
    g_hook[0].reset(); g_hook[1].reset();
    const int r = nocat::mid::restore();
    g_in = false;
    util::log("stance: the game's own camera code back (%d)", r);
}
bool ready() {  // put in when it is first asked for, and left there passing straight through until the menu is unloaded
    if (g_in || g_cant) return g_in;
    static uint64_t s_at = 0;
    static int s_failed = 0;
    if (!g_tried) {
        g_tried = true;
        const uint8_t a[] = {0xE8, 0xB6, 0x00, 0x00, 0x00}, b[] = {0xE8, 0x18, 0x9E, 0xD9, 0xFD};
        uintptr_t director = 0;
        uint32_t ms = 0;
        const bool code = sig(kCallA, a) && sig(kCallB, b);
        const bool data = code && peek(base() + kDirector, &director, 8) && director > 0x10000 && peek(base() + kGameMs, &ms, 4) && std::abs(int(ms) - MISC::GET_GAME_TIMER()) < 1000;
        if (data && util::onPluginUnload(shutdown)) {
            g_hook[0] = nocat::mid::prepare(base() + kCallA, onFollow);
            g_hook[1] = nocat::mid::prepare(base() + kCallB, onFollow);
        }
        if (!g_hook[0] || !g_hook[1]) {
            g_hook[0].reset(); g_hook[1].reset();
            g_cant = true;
            util::log("stance: no drift camera: %s", !code ? "the third-person camera isn't where 1.0.2.1 has it, or another mod has it" : !data ? "the camera director or the clock isn't where 1.0.2.1 has it" : "its code can't be hooked");
            return false;
        }
    }
    if (GetTickCount64() < s_at) return false;
    if (const int r = nocat::mid::waiting() ? nocat::mid::install() : 1; r > 0) { g_in = true; util::log("stance: the drift camera is ready"); return true; }
    if (++s_failed >= 5) { g_cant = true; util::log("stance: no drift camera: the game's code can't be changed"); }
    s_at = GetTickCount64() + 1000;
    return false;
}

// ---- the script's side
bool g_on = false, g_road = true, g_reverse = true;
float g_swing = 0.9f, g_lag = 5.f, g_dist = 5.5f, g_height = 1.6f;
std::map<uint64_t, float> g_rides;  // how high a model's middle sits, so the view is the same on a low car and a high one
struct Side {
    Vehicle v;
    uint64_t model = 0;
    float ride = kRide, tvx = 0, tvy = 0, gx = 0, gy = 0, gt = 0, nose = 0, rate = 0, look = 0, looks = 0.3f, back = 0, still = 0, lb = 0;
    double stopped = -100, backFrom = 0, out = 0;
    Vector3 at{};
    bool graded = false, begun = false, autoBack = false, rideDone = false;
    int side = 0;
    std::vector<float> rides;
} g_side;
void gradeTick(Side& s, const Now& d, float dt) {  // the road's slope, learnt a tenth of a metre at a time (gears.lua gradeTick)
    if (!g_road) { s.graded = false; s.gx = s.gy = 0; return; }
    const Vector3 p = d.at;
    if (!s.graded) { s.graded = true; s.gx = s.gy = s.gt = 0; s.at = p; return; }
    s.gt += dt;
    const float dx = p.x - s.at.x, dy = p.y - s.at.y, dz = p.z - s.at.z, d2 = dx * dx + dy * dy, most = 5.f + d.speed;
    if (!d.wheels || d2 > most * most) { s.at = p; s.gt = 0; if (d2 > most * most) s.gx = s.gy = 0; return; }
    if (d2 < 0.01f) return;
    const float l = std::sqrt(d2), rate = 3.f - 2.f * std::clamp((d.speed - 20.f) / 10.f, 0.f, 1.f), a = 1.f - std::exp(-std::min(l / 4.f, s.gt * rate));
    const float e = std::clamp(dz, -l, l) - (s.gx * dx + s.gy * dy), gx = s.gx + a * e * dx / d2, gy = s.gy + a * e * dy / d2, ux = dx / l, uy = dy / l, along = gx * ux + gy * uy, k = std::exp(-l / 30.f);
    s.gx = std::clamp(along * ux + (gx - along * ux) * k, -kGrade, kGrade);
    s.gy = std::clamp(along * uy + (gy - along * uy) * k, -kGrade, kGrade);
    s.at = p; s.gt = 0;
}
void rideTick(Side& s, const Now& d) {  // the median of sixty looks while it stands on its wheels at under 8 m/s
    if (s.rideDone || !d.wheels || d.speed > 8.f) return;
    const float h = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(d.v, TRUE);
    if (!(h >= 0.1f && h <= 1.5f)) return;
    s.rides.push_back(h);
    if (s.rides.size() < 60) return;
    std::sort(s.rides.begin(), s.rides.end());
    const float ride = std::floor(s.rides[30] * 20.f + 0.5f) / 20.f;
    s.rideDone = true;
    s.rides.clear();
    if (std::fabs(ride - s.ride) >= 0.075f) s.ride = ride;
    g_rides[s.model] = s.ride;
}
// Never together with another camera: ours is the game's own third-person view, so it stands aside for everything that is not that.
bool others() {
    return busy() || teleport::busy() || firstperson::on() || firstperson::mode() == 2 || !yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) || yes(CAM::IS_CINEMATIC_CAM_RENDERING()) || yes(CAM::IS_SCREEN_FADED_OUT()) ||
           yes(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
}
void letGo() { g_car.store(0, std::memory_order_release); g_side = Side{}; }
void tick(const Now& d, double now, float dt) {
    static bool s_told = false;
    if (!g_on && !g_side.v.valid()) return;
    if (!d.car || (g_side.v.valid() && !(g_side.v == d.v)) || others()) { if (g_side.v.valid()) letGo(); return; }
    if (g_on && !ready()) {
        if (g_cant) { g_on = false; if (!s_told) { s_told = true; util::notify("Drift Camera can't run on this game version"); } }
        return;
    }
    Side& s = g_side;
    vmods::Info in;
    if (!vmods::inspect(Entity(d.v), &in) || !in.vehicle) return letGo();
    if (!s.v.valid()) {
        s.v = d.v; s.model = game::modelOf(d.v);
        s.tvx = d.vx; s.tvy = d.vy; s.nose = d.nose;
        if (const auto it = g_rides.find(s.model); it != g_rides.end()) s.ride = it->second;
    }
    const float a = std::min(1.f, dt * 20.f);
    s.tvx += (d.vx - s.tvx) * a; s.tvy += (d.vy - s.tvy) * a;
    if (dt > 0) s.rate += (std::clamp(std::remainder(d.nose - s.nose, 2 * kPi) / dt, -6.f, 6.f) - s.rate) * std::min(1.f, dt * 10.f);
    s.nose = d.nose;
    gradeTick(s, d, dt);
    rideTick(s, d);
    // the looks: right stick to a side, R3 behind, and behind by itself while you back up on purpose
    float rx = 0;
    bool r3 = false, lb = false;
    util::Pad p{};
    if (!ui::isOpen() && util::padState(&p)) { rx = std::clamp(p.rx / 32767.f, -1.f, 1.f); r3 = (p.buttons & 0x0080) != 0; lb = (p.buttons & 0x0100) != 0; }
    s.lb = lb ? s.lb + dt : 0.f;
    if (std::fabs(rx) >= 0.6f) s.side = rx > 0 ? -1 : 1;
    else if (std::fabs(rx) < 0.35f) s.side = 0;
    const float tv = std::hypot(s.tvx, s.tvy), along = tv > 0.01f ? (s.tvx * d.fx + s.tvy * d.fy) / tv : 0.f;
    if (tv < 1.f) { s.still += dt; if (s.still >= 0.25f) s.stopped = now; } else s.still = 0;
    if (s.autoBack) { if ((along > 0.3f && tv > 1.f) || !g_reverse) s.autoBack = false, s.backFrom = 0; }
    else if (along < -0.7f && tv > 1.f && tv < 11.f && std::fabs(s.rate) < 1.f && (s.backFrom ? s.backFrom : now) - s.stopped < 2.5 && d.brake > 0.3f) {
        if (!s.backFrom) s.backFrom = now;
        if (g_reverse && now - s.backFrom >= 0.3) s.autoBack = true;
    } else s.backFrom = 0;
    const bool behind = r3 != s.autoBack;
    const float look = behind ? kPi : s.side ? float(s.side) * kSide : 0.f;
    if (look != s.look || !s.begun) { s.looks = behind || s.look == kPi ? 0.5f : 0.3f; s.look = look; s.begun = true; }
    const bool aims = yes(PLAYER::IS_PLAYER_FREE_AIMING(game::player())) || s.lb >= 0.15f || yes(PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE));  // aiming, the weapon wheel, the phone: the game's own view
    View v;
    v.on = g_on && !aims;
    if (g_on) s.out = 0;
    else if (!s.out) s.out = now;
    else if (now - s.out > 0.6) return letGo();  // switched off: eased back to the game's own view first
    v.dist = g_dist; v.height = g_height + kRide - s.ride; v.aim = 0.7f + kRide - s.ride;
    v.gx = s.gx; v.gy = s.gy; v.look = s.look; v.looks = s.looks; v.tvx = s.tvx; v.tvy = s.tvy;
    v.set.swing = g_swing; v.set.lag = g_lag;
    if (!peek(base() + kGameMs, &v.ms, 4)) return letGo();
    say(v);
    g_car.store(in.vehicle, std::memory_order_release);
}
}  // namespace dcam
