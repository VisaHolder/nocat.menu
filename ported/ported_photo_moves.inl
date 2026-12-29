// Camera points the freecam flies along, and a camera that looks held in the hand. #included by ported_photo.cpp, which names where they come from.
namespace moves {
struct Key { Vector3 pos; float yaw, pitch, fov; };
std::vector<Key> g_keys;
constexpr size_t kMost = 64;
float g_seconds = 4.f;
double g_started = -1;
bool g_loop = false, g_loaded = false;
int g_path = 0;  // 0 flows through every point, 1 stops at each
Key g_shot;      // where the freecam is
double g_shotAt = -10;
const wchar_t* const kFile = L"camera_track.ini";

float wrap(float a) { while (a > 180.f) a -= 360.f; while (a < -180.f) a += 360.f; return a; }
float toDeg(float v) { return game::rotIsDegrees() ? v : v * 57.2957795f; }
float toGame(float v) { return game::rotIsDegrees() ? v : v * 0.01745329252f; }
bool fine(const Key& k) {
    return std::isfinite(k.pos.x + k.pos.y + k.pos.z + k.yaw + k.pitch + k.fov) && std::fabs(k.yaw) <= 360.f && std::fabs(k.pitch) <= 90.f && k.fov >= 1.f && k.fov <= 160.f &&
           game::dist(k.pos, v3(0, 0, 0)) <= 30000.f;
}
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    if (!ini.load(util::dataDir() + kFile)) return;
    g_keys.clear();
    for (size_t i = 0; i < kMost; ++i) {
        Key k{};
        if (sscanf(ini.get(std::to_string(i)).c_str(), "%f%f%f%f%f%f", &k.pos.x, &k.pos.y, &k.pos.z, &k.yaw, &k.pitch, &k.fov) != 6 || !fine(k)) break;
        g_keys.push_back(k);
    }
}
void save() {
    util::Ini ini;
    for (size_t i = 0; i < g_keys.size(); ++i) {
        const Key& k = g_keys[i];
        ini.set(std::to_string(i), util::fmt("%.5f %.5f %.5f %.6f %.6f %.5f", k.pos.x, k.pos.y, k.pos.z, k.yaw, k.pitch, k.fov));
    }
    ini.saveSoon(util::dataDir() + kFile, "# nocat.menu's camera points: place, angles and field of view\n");
}
void stop() { g_started = -1; }
bool playing() { return g_started >= 0; }
void add() {
    load();
    if (g_keys.size() >= kMost) return util::notify("There's room for 64 camera points");
    stop();
    if (util::now() - g_shotAt < 0.5) g_keys.push_back(g_shot);
    else {
        const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2);
        const Key k{CAM::GET_GAMEPLAY_CAM_COORD(), wrap(toDeg(r.z)), toDeg(r.x), 60.f};
        if (!fine(k)) return util::notify("Not right now");
        g_keys.push_back(k);
    }
    save();
    util::notify("Camera point %d saved", int(g_keys.size()));
}
void undo() { load(); stop(); if (!g_keys.empty()) { g_keys.pop_back(); save(); } }
void wipe() { load(); stop(); g_keys.clear(); save(); util::notify("Camera points removed"); }
void play() {
    load();
    if (util::now() - g_shotAt >= 0.5) return util::notify("Turn on Detached Freecam first");
    if (g_keys.size() < 2) return util::notify("Save two camera points first");
    g_started = util::now();
    ui::close();
}

// A cubic through four points that keeps its speed at every point, also where they're far apart.
float hermite(float p0, float p1, float p2, float p3, float t0, float t1, float t2, float t3, float t) {
    const float du = t2 - t1;
    if (du < 0.0001f) return p1;
    const float m1 = t2 - t0 > 0.0001f ? (p2 - p0) / (t2 - t0) : 0.f, m2 = t3 - t1 > 0.0001f ? (p3 - p1) / (t3 - t1) : 0.f;
    const float u = std::clamp((t - t1) / du, 0.f, 1.f), u2 = u * u, u3 = u2 * u;
    return (2.f * u3 - 3.f * u2 + 1.f) * p1 + (u3 - 2.f * u2 + u) * du * m1 + (-2.f * u3 + 3.f * u2) * p2 + (u3 - u2) * du * m2;
}
float near_(float angle, float to) { while (angle - to > 180.f) angle -= 360.f; while (angle - to < -180.f) angle += 360.f; return angle; }
bool closed() {  // a loop whose last point is its first one again: no jolt where it starts over
    if (!g_loop || g_keys.size() < 3) return false;
    const Key &a = g_keys.front(), &b = g_keys.back();
    return game::dist(a.pos, b.pos) <= 1.f && std::fabs(b.pitch - a.pitch) <= 5.f && std::fabs(wrap(b.yaw - a.yaw)) <= 5.f && std::fabs(b.fov - a.fov) <= 2.f;
}
Key along(float u) {  // u: 0 is the first point, 1 the second...
    const int n = int(g_keys.size()), i = std::clamp(int(u), 0, n - 2);
    const bool ring = closed();
    const auto key = [&](int j) { return ring && j == n - 1 ? g_keys[0] : g_keys[size_t(j)]; };
    const Key a = key(i), b = key(i + 1);
    const auto mix = [](float x, float y, float k) { return x + (y - x) * k; };
    float k = std::clamp(u - float(i), 0.f, 1.f);
    if (g_path == 1) {
        k = k * k * (3.f - 2.f * k);
        return {v3(mix(a.pos.x, b.pos.x, k), mix(a.pos.y, b.pos.y, k), mix(a.pos.z, b.pos.z, k)), wrap(a.yaw + wrap(b.yaw - a.yaw) * k), mix(a.pitch, b.pitch, k), mix(a.fov, b.fov, k)};
    }
    int i0 = i - 1, i3 = i + 2;
    float t0 = float(i0), t3 = float(i3);
    if (ring) {
        const int round = n - 1;
        i0 = (i0 + round) % round;
        i3 = i3 % round;
    } else {
        i0 = std::max(i0, 0);
        i3 = std::min(i3, n - 1);
        t0 = float(i0);
        t3 = float(i3);
    }
    const Key p = key(i0), q = key(i3);
    const float t1 = float(i), t2 = float(i + 1), t = t1 + k, yaw = near_(b.yaw, a.yaw);
    const auto line = [&](float w, float x, float y, float z) { return hermite(w, x, y, z, t0, t1, t2, t3, t); };
    return {v3(line(p.pos.x, a.pos.x, b.pos.x, q.pos.x), line(p.pos.y, a.pos.y, b.pos.y, q.pos.y), line(p.pos.z, a.pos.z, b.pos.z, q.pos.z)),
            wrap(line(near_(p.yaw, a.yaw), a.yaw, yaw, near_(q.yaw, yaw))), std::clamp(line(p.pitch, a.pitch, b.pitch, q.pitch), -89.f, 89.f), mix(a.fov, b.fov, k)};
}
bool step(Key* k) {  // true: this frame's place is the track's
    if (!playing()) return false;
    util::Pad pad{};
    static bool s_b = true;
    const bool b = !ui::isOpen() && util::padState(&pad) && (pad.buttons & 0x2000);
    const bool pressed = b && !s_b;
    s_b = b;
    if (pressed || g_keys.size() < 2 || !game::me().valid()) { stop(); return false; }
    const float all = float(g_keys.size() - 1);
    float u = float(util::now() - g_started) / std::max(0.1f, g_seconds);
    if (u >= all) {
        if (g_loop) { g_started = util::now(); u = 0; }
        else { u = all; stop(); }
    }
    *k = along(u);
    return true;
}

// ---- held in the hand ----
struct Shake { const char* label; float amp, freq, speedAmp, speedFreq; };
const Shake kShakes[] = {{"Off", 0.f, 4.f, 0.f, 0.f}, {"A Little", 0.15f, 2.5f, 0.5f, 0.3f}, {"In the Hand", 0.4f, 4.f, 1.f, 0.5f}, {"In a Car", 0.7f, 6.f, 1.5f, 1.f}, {"Earthquake", 1.5f, 10.f, 0.f, 0.f}};
int g_shake = 0, g_tilt = 0;
bool g_still = false;  // no shake while the camera stands still
float g_phase = 0, g_motion = 0;
Vector3 g_last;
bool g_haveLast = false;
float g_offs[6] = {};
float noise(float t, float seed) { return std::sin(t + seed) * 0.5714f + std::sin(t * 2.03f + seed * 1.7f) * 0.2857f + std::sin(t * 4.11f + seed * 2.3f) * 0.1429f; }
void shake(const Vector3& at, float dt) {  // into g_offs: metres, then degrees of pitch, yaw and roll
    static const float seeds[6] = {17.31f, 41.07f, 73.59f, 11.27f, 53.83f, 97.41f};
    std::fill(g_offs, g_offs + 6, 0.f);
    const Shake& s = kShakes[std::clamp(g_shake, 0, 4)];
    const float speed = g_haveLast && dt > 0.0001f ? game::dist(at, g_last) / dt : 0.f;
    g_last = at;
    g_haveLast = true;
    if (s.amp <= 0.f) return;
    const float norm = std::clamp(speed / 30.f, 0.f, 1.f), freq = s.freq * (1.f + s.speedFreq * norm), amp = s.amp * (1.f + s.speedAmp * norm);
    if (g_still) {
        const float to = speed > 0.05f ? 1.f : 0.f;
        g_motion += (to - g_motion) * (1.f - std::exp(-dt * (to > g_motion ? 12.f : 4.f)));
    } else g_motion = 1.f;
    if (g_motion < 0.001f) return;
    constexpr float kTurn = 6.28318531f;
    g_phase += dt * freq * kTurn;
    if (g_phase > 1000.f * kTurn) g_phase -= 1000.f * kTurn;
    for (int i = 0; i < 6; ++i) g_offs[i] = noise(g_phase, seeds[i]) * amp * g_motion * (i < 3 ? 0.05f : 1.f);
}
void push(int cam, const Vector3& at, float yaw, float pitch) {  // after the freecam's own: tilt and shake on top
    if (!g_shake && !g_tilt) return;
    CAM::SET_CAM_COORD(cam, v3(at.x + g_offs[0], at.y + g_offs[1], at.z + g_offs[2]), FALSE);
    CAM::SET_CAM_ROT(cam, v3(toGame(pitch + g_offs[3]), toGame(float(g_tilt) + g_offs[5]), toGame(yaw + g_offs[4])), 2, FALSE);
}
}  // namespace moves
