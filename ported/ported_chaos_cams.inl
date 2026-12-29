// ==== Street cameras: find the security cameras around you, look through them, jump from one to the next and to dashcams ====
// Patchbay, abyssalcurse (MIT), 9e77586, lib/patchbay_cams.luau without its safes, cash machines and alarm panels. What belongs to the map
// is found by sight: rays go out from your eye, and whatever they hit is asked for its model. The game's list of objects is looked through
// as well, in the place of the source's nearest-object question, which never found one in the game (its own note).
namespace cams {
namespace {
bool g_want = false;
constexpr float kSight = 120.f, kTether = 240.f, kWide = 60.f, kClose = 12.f;
constexpr int kRays = 4;  // a frame; the source sends up to 11
const char* const kNames[] = {
    "prop_am_cctv_camera_01a", "prop_am_cctv_camera_01b", "prop_am_cctv_camera_02a", "prop_am_cctv_camera_03a", "prop_am_cctv_camera_04a", "prop_am_cctv_camera_04b",
    "prop_am_cctv_camera_05a", "prop_am_cctv_camera_06a", "prop_am_cctv_camera_07a", "prop_am_cctv_camera_07b", "prop_am_cctv_camera_07c", "prop_am_cctv_camera_08a",
    "prop_am_cctv_camera_09a", "prop_am_cctv_camera_10a", "prop_am_cctv_camera_12a", "prop_am_cctv_camera_residential_01a", "prop_am_cctv_camprison_01a",
    "prop_am_cctv_pole_01a", "prop_am_cctv_pole_02a", "prop_am_cctv_pole_03a", "prop_am_cctv_pole_03b", "prop_am_cctv_pole_04a", "prop_am_cctv_pole_06a", "prop_am_cctv_pole_07a"};
struct Model { uint64_t key; bool pole; float up; };
std::vector<Model> g_models;
struct Cam { int id = 0; Entity e; Vector3 origin, at, eye; float yaw = 0; bool aimed = false, wall = false; };
std::vector<Cam> g_all;
int g_nextId = 1;
void prepare() {
    if (!g_models.empty()) return;
    for (const char* n : kNames) g_models.push_back({util::modelKey(n), std::strstr(n, "_pole_") != nullptr, -1.f});
}
Model* modelOf(uint64_t key) { for (Model& m : g_models) if (m.key == key) return &m; return nullptr; }
Cam* find(int id) { for (Cam& c : g_all) if (c.id == id) return &c; return nullptr; }
// How high the camera on a pole is: its top, less a hand's breadth.
float topOf(Model& m) {
    if (m.up >= 0.f) return m.up;
    m.up = 4.5f;
    alignas(16) float lo[8] = {}, hi[8] = {};
    vh::invoke<void>(0x2FAB58182347222Aull, m.key, reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));  // GET_MODEL_DIMENSIONS, the whole key
    for (int step : {2, 1}) {  // floats apart: 8 bytes or 4, whichever gives a size
        bool fine = true;
        for (int i = 0; i < 3; ++i) { const float size = hi[i * step] - lo[i * step]; fine = fine && size > (i == 2 ? 0.01f : 0.03f) && size < 60.f; }
        if (fine) { m.up = std::max(0.f, hi[2 * step] - 0.3f); break; }
    }
    return m.up;
}
// What a ray hits first: whether anything, what, and where.
bool probe(const Vector3& from, const Vector3& to, int how, Entity* e = nullptr, Vector3* at = nullptr) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, game::me(), how);
    if (h <= 0) return false;
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return false;  // GET_SHAPE_TEST_RESULT
    if (e) { e->a = ent[0]; e->b = ent[1]; }
    if (at) std::memcpy(at, end, sizeof *at);
    return true;
}
// where: the spot a ray hit it. That is on the camera itself, while its origin may be up in the ceiling.
void note(const Entity& e, Model& m, const Vector3* where) {
    const Vector3 o = game::coords(e);
    for (Cam& c : g_all) if (game::dist(c.origin, o) < 0.6f) { c.e = e; return; }  // the game may have made it anew
    Cam c;
    c.id = g_nextId++;
    c.e = e;
    c.origin = c.at = o;
    if (m.pole) c.at.z += topOf(m); else if (where) c.at = *where;
    g_all.push_back(c);
    if (g_all.size() <= 8) util::log("street cameras: %s found by %s", util::fmt("0x%016llX", (unsigned long long)m.key).c_str(), where ? "sight" : "the list");
}
// How far from the middle each ray goes at most, in radians: down the middle, close round it, all over the picture; the last one all around.
constexpr float kCones[] = {0, 0.02f, 0.02f, 0.07f, 0.07f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, -1};
constexpr int kConeCount = int(sizeof(kCones) / sizeof(*kCones));
int g_ray = 0, g_turns[4] = {};
bool g_through = false;
struct Asked { Entity e; bool camera; };
std::vector<Asked> g_asked;  // what is hit is asked for its model only once
void look(const Vector3& eye, float pitch, float yaw) {
    prepare();
    for (int i = 0; i < kRays; ++i) {
        const float cone = kCones[g_ray];
        if (++g_ray >= kConeCount) { g_ray = 0; g_through = !g_through; }  // every other round through windows
        int& n = g_turns[cone < 0 ? 0 : cone < 0.05f ? 1 : cone < 0.1f ? 2 : 3];
        ++n;
        const double a = double(n) * 0.7548776662, b = double(n) * 0.5698402910;  // two numbers that fill a square evenly
        const float turn = float(a - std::floor(a)) * kTau, part = float(b - std::floor(b)), off = std::max(0.f, cone) * std::sqrt(part);
        const Vector3 d = cone < 0 ? way(part * 1.2f - 0.1f, turn) : way(pitch + std::sin(turn) * off, yaw + std::cos(turn) * off / std::max(0.3f, std::cos(pitch)));
        Entity e;
        Vector3 at;
        if (!probe(game::vec(eye.x + d.x * 0.6f, eye.y + d.y * 0.6f, eye.z + d.z * 0.6f), game::vec(eye.x + d.x * kSight, eye.y + d.y * kSight, eye.z + d.z * kSight), g_through ? 7 : 0, &e, &at)) continue;
        if (!e.valid()) continue;
        const auto known = std::find_if(g_asked.begin(), g_asked.end(), [&](const Asked& x) { return x.e == e; });
        if (known != g_asked.end() && !known->camera) continue;
        Model* m = game::exists(e) && yes(ENTITY::IS_ENTITY_AN_OBJECT(e)) ? modelOf(game::modelOf(e)) : nullptr;
        if (known == g_asked.end()) { if (g_asked.size() >= 400) g_asked.clear(); g_asked.push_back({e, m != nullptr}); }
        if (m) note(e, *m, &at);
    }
}
// The game's list of objects, a few hundred a frame, every 5 s.
std::vector<Entity> g_list;
size_t g_listAt = 0;
double g_listNext = 0;
void sweep(double now, const Vector3& c) {
    if (g_listAt >= g_list.size()) {
        if (now < g_listNext) return;
        g_listNext = now + 5;
        g_all.erase(std::remove_if(g_all.begin(), g_all.end(), [&](const Cam& x) {  // far away, or broken off
            const float d = game::dist(x.origin, c);
            return d > 300.f || (d < 60.f && !game::exists(x.e));
        }), g_all.end());
        g_list.resize(8192);
        const int n = nocatAll(VH_WORLD_OBJECTS, g_list.data(), int(g_list.size()));
        g_list.resize(size_t(std::clamp(n, 0, 8192)));
        g_listAt = 0;
    }
    prepare();
    for (int i = 0; i < 200 && g_listAt < g_list.size(); ++i) {
        const Entity e = g_list[g_listAt++];
        if (!game::exists(e)) continue;
        if (Model* m = modelOf(game::modelOf(e))) note(e, *m, nullptr);
    }
}
// Nothing says which way a camera points. It looks where there is most to see, and with a wall right behind it, it can't turn all the way round.
void aim(Cam& c) {
    if (c.aimed) return;
    float sx = 0, sy = 0;
    int shut = 0;
    for (int i = 0; i < 12; ++i) {
        const Vector3 d = way(0, float(i) * kPi / 6.f);
        float far_ = 0;
        for (float reach : {2.f, 8.f, 25.f}) {
            if (probe(game::vec(c.at.x + d.x * 0.5f, c.at.y + d.y * 0.5f, c.at.z), game::vec(c.at.x + d.x * reach, c.at.y + d.y * reach, c.at.z - reach * 0.1f), 4)) break;
            far_ = reach;
        }
        if (far_ == 0.f) ++shut;
        sx += d.x * far_; sy += d.y * far_;
    }
    if (sx * sx + sy * sy < 9.f) { const Vector3 p = game::coords(game::me()); sx = p.x - c.at.x; sy = p.y - c.at.y; }  // the same on all sides: at you
    c.yaw = std::atan2(-sx, sy);
    c.wall = shut >= 3;
    const Vector3 d = way(0, c.yaw);
    c.eye = game::vec(c.at.x + d.x * 0.45f, c.at.y + d.y * 0.45f, c.at.z - 0.1f);
    c.aimed = true;
}
// ---- looking through one ----
struct Mark { int cam = -1; Vehicle car; Vector3 at; float dist = 0; };
int g_now = -1;      // the camera's id; -1: a dashcam
Cam g_through1;      // a copy: the list may drop it meanwhile
float g_fov = kWide, g_static = 0;
double g_lookAt = 0;
std::vector<Mark> g_marks;
Mark g_pick;
bool g_picked = false;
void dashEye(const Vehicle& v, Vector3* at, float* yaw) {  // just above the bonnet
    const Vector3 c = game::coords(v);
    *yaw = game::heading(v);
    const Vector3 d = way(0, *yaw);
    *at = game::vec(c.x + d.x * 0.9f, c.y + d.y * 0.9f, c.z + 1.3f);
}
void zoom(float fov) { if (fov != g_fov) { g_fov = fov; CAM::SET_CAM_FOV(view::g_cam, fov); } }
bool open(int id, const Vehicle& car) {
    Vector3 at;
    float yaw = 0, pitch = -0.05f;
    if (id < 0) {
        if (!game::exists(car)) return false;
        dashEye(car, &at, &yaw);
    } else {
        Cam* c = find(id);
        if (!c) return false;
        aim(*c);
        g_through1 = *c;
        at = c->eye; yaw = c->yaw; pitch = -0.3f;
    }
    if (view::g_mode != view::kStreet) {
        if (!view::open(view::kStreet, at, pitch, yaw)) return false;
        g_fov = kWide;
    } else {  // from one to the next the picture just jumps
        view::g_at = at; view::g_pitch = pitch; view::g_yaw = yaw; view::g_look = 0;
        zoom(kWide);
    }
    view::g_ride = id < 0 ? car : Vehicle{};
    g_now = id;
    g_static = 0.35f;
    g_picked = false;
    g_marks.clear();
    g_lookAt = 0;
    return true;
}
void lookForMore() {  // the others in the picture; the one nearest to its middle can be jumped to
    const Vector3 d = way(view::g_pitch, view::g_yaw), me = game::coords(game::me()), from = view::g_at;
    float top = 0.92f + 0.07f * (1.f - g_fov / kWide);
    g_marks.clear();
    g_picked = false;
    auto consider = [&](Mark m, float reach, float gain) {
        const float ox = m.at.x - from.x, oy = m.at.y - from.y, oz = m.at.z - from.z, dist = std::sqrt(ox * ox + oy * oy + oz * oz);
        if (dist < 3.f || dist > reach || std::hypot(m.at.x - me.x, m.at.y - me.y) > kTether) return;
        const float facing = (ox * d.x + oy * d.y + oz * d.z) / dist;
        if (facing < 0.6f) return;
        m.dist = dist;
        if (facing + gain > top) {
            if (g_picked && g_marks.size() < 11) g_marks.push_back(g_pick);
            top = facing + gain; g_pick = m; g_picked = true;
        } else if (g_marks.size() < 11) g_marks.push_back(m);
    };
    for (const Cam& c : g_all) if (c.id != g_now) { Mark m; m.cam = c.id; m.at = c.at; consider(m, 130.f, 0.015f); }
    static Entity all[1024];
    const int n = std::clamp(nocatAll(1, all, 1024), 0, 1024);
    for (int i = 0; i < n; ++i) {
        if (!game::exists(all[i]) || all[i] == view::g_ride) continue;
        Mark m;
        m.car = all[i];
        m.at = game::coords(all[i]);
        m.at.z += 0.8f;
        if (game::dist(m.at, from) < 70.f) consider(m, 70.f, 0.f);
    }
}
}  // namespace

bool any() { return g_want; }
int count() { return int(g_all.size()); }
// Once a frame while the finder is on.
void find(double now) {
    if (!g_want && view::g_mode != view::kStreet) return;
    if (loading()) return;
    Vector3 eye;
    float pitch, yaw;
    view::eye(&eye, &pitch, &yaw);
    sweep(now, eye);
    look(eye, pitch, yaw);
}
// Once a frame while you look through one. False when it is lost.
bool run(float dt) {
    g_static = std::max(0.f, g_static - dt);
    if (g_now < 0) {
        if (!game::exists(view::g_ride)) return false;
        float h;
        dashEye(view::g_ride, &view::g_at, &h);
        view::g_yaw = wrap(h + view::g_look);
    } else if (g_through1.wall) {
        view::g_look = std::clamp(view::g_look, -1.9f, 1.9f);
        view::g_yaw = wrap(g_through1.yaw + view::g_look);
    }
    if (ui::isOpen()) { g_picked = false; g_marks.clear(); return true; }
    const float push = std::clamp(g_hands.rt - g_hands.lt + keys('S', 'W'), -1.f, 1.f);
    if (push != 0) zoom(std::clamp(g_fov - push * 45.f * dt, kClose, kWide));
    const double now = util::now();
    if (now >= g_lookAt) { g_lookAt = now + 0.12; lookForMore(); }
    if (g_picked && (g_hands.hit(kA) || ui::keyPressed(VK_RETURN))) { const Mark m = g_pick; return open(m.cam, m.car); }
    return true;
}
void draw() {
    if (ui::hidden() || ui::isOpen()) return;
    const float px = ui::PX(1.f), py = ui::PY(1.f);
    for (int i = 0; i < 4; ++i) {  // the frame
        const bool r = i & 1, b = i & 2;
        const float x = r ? 1.f - 40 * px : 40 * px, y = b ? 1.f - 40 * py : 40 * py;
        ui::rect(r ? x - 60 * px : x, b ? y - 3 * py : y, 60 * px, 3 * py, 0xF2F6FFB0u);
        ui::rect(r ? x - 3 * px : x, b ? y - 60 * py : y, 3 * px, 60 * py, 0xF2F6FFB0u);
    }
    const double now = util::now();
    if (g_static > 0)
        for (int i = 1; i <= 12; ++i) {  // the picture breaks up for a moment
            const int k = int(now * 24) % 4096 * 37 + i * 101;
            ui::rect(float(k * 7 % 1920) * px, float(k * 13 % 1080) * py, float(160 + k % 520) * px, float(4 + k % 26) * py, i % 3 ? 0x0B0B1090u : 0xF2F6FF60u);
        }
    ui::text(g_now < 0 ? std::string("DASHCAM") : util::fmt("CAMERA %d", g_now), 66 * px, 73 * py, 0.0215f, kText, 0);
    if (std::fmod(now, 1.2) < 0.7) ui::rect(66 * px, 98 * py, 12 * px, 12 * py, kRed);
    ui::text(util::fmt("REC %02d:%02d", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES()), 94 * px, 104 * py, 0.0165f, kText, 0);
    const bool pad = ui::usingPad();
    ui::text(util::fmt("%s / %s: Zoom    %s: Leave", pad ? ui::padButtonName(ui::kPadRT).c_str() : "W", pad ? ui::padButtonName(ui::kPadLT).c_str() : "S", pad ? ui::padButtonName(kB).c_str() : "Backspace"),
             0.5f, 1.f - 64 * py, 0.0165f, kSoft, 1);
    if (g_fov < kWide) ui::text(util::fmt("x%.1f", kWide / g_fov), 1.f - 66 * px, 73 * py, 0.0215f, kText, 2);
    float x, y;
    for (const Mark& m : g_marks)
        if (game::worldToScreen(m.at, &x, &y)) {
            if (m.cam < 0) ui::rect(x - 2 * px, y - 2 * py, 5 * px, 5 * py, 0xF2F6FF99u);
            else ui::rect(x - 6 * px, y - 6 * py, 12 * px, 12 * py, ui::accent());
        }
    if (!g_picked) return;
    Vector3 at = g_pick.at;
    if (g_pick.cam < 0 && game::exists(g_pick.car)) { at = game::coords(g_pick.car); at.z += 0.8f; }  // it has moved on since
    if (!game::worldToScreen(at, &x, &y)) return;
    for (const auto& e : {std::pair<float, float>{-20, -20}, {6, 17}}) ui::rect(x + e.first * px, y + e.second * py, 14 * px, 3 * py, ui::accent());
    for (const auto& e : {std::pair<float, float>{-20, -20}, {17, 6}}) ui::rect(x + e.first * px, y + e.second * py, 3 * px, 14 * py, ui::accent());
    ui::text(util::fmt("%s  %.0f m    %s: Jump", g_pick.cam < 0 ? "Dashcam" : "Camera", g_pick.dist, pad ? ui::padButtonName(kA).c_str() : "Enter"), x + 30 * px, y, 0.0165f, ui::accent(), 0);
}
void nearest() {  // from the menu
    if (const char* why = blocked()) return util::notify("%s", why);
    const Vector3 c = game::coords(game::me());
    const Cam* best = nullptr;
    for (const Cam& x : g_all) if (game::dist(x.at, c) < kTether && (!best || game::dist(x.at, c) < game::dist(best->at, c))) best = &x;
    if (best) { open(best->id, Vehicle{}); return; }
    if (g_want) return util::notify("No street camera found yet: look around for one");
    g_want = true;
    util::notify("Looking for street cameras: look around, then try again");
}
void off() {
    g_want = false;
    g_all.clear();
    g_asked.clear();
    g_list.clear();
    g_listAt = 0;
    g_marks.clear();
    g_picked = false;
}
}  // namespace cams

namespace hacks {
namespace {
bool dash(const Vehicle& v) { return cams::open(-1, v); }
bool lookThrough(int cam) { return cams::open(cam, Vehicle{}); }
void findTargets() {
    Vector3 eye;
    float pitch, yaw;
    view::eye(&eye, &pitch, &yaw);
    const Vector3 d = way(pitch, yaw);
    g_targets.clear();
    auto add = [&](Target t) {
        const float ox = t.at.x - eye.x, oy = t.at.y - eye.y, oz = t.at.z - eye.z;
        t.dist = std::sqrt(ox * ox + oy * oy + oz * oz);
        if (t.dist < 0.5f || t.dist > kRange + 8.f) return;
        const float facing = (ox * d.x + oy * d.y + oz * d.z) / t.dist;
        if (facing < 0.8f) return;
        t.score = facing - t.dist / 400.f;  // the near one of two you look at
        g_targets.push_back(t);
    };
    for (const Vehicle& v : game::nearbyVehicles(kRange, 64)) if (free_(v)) { Target t; t.v = v; t.at = game::coords(v); add(t); }
    if (cams::g_want) for (const cams::Cam& c : cams::g_all) { Target t; t.cam = c.id; t.at = c.at; add(t); }
    std::sort(g_targets.begin(), g_targets.end(), [](const Target& a, const Target& b) { return a.score > b.score; });
}
}  // namespace
int build() {
    const int id = ui::create("Take Over Cars");
    ui::get(id)
        .toggle("Quick List", &g_want, "With the menu closed, hold LB and press {Up} (or H): it opens a list for the car you look at. The D-pad picks, {A} does it, {B} closes it. While you drive with Air Suspension on, only H opens it.")
        .action("Stall It", "The car you look at loses its power. Again starts it.", [] { onAimed(stallIt); })
        .action("Set Off Its Alarm", "Its lights flash and people walk over to look.", [] { onAimed(alarm); })
        .action("Floor It", "The car you look at races off.", [] { onAimed(surge); })
        .action("Make It Swerve", "It picks up speed and pulls to the side.", [] { onAimed(swerveIt); })
        .action("Drive It From Here", "You drive the car you look at, over a camera behind it. RT, LT and the left stick drive, {B} leaves.", [] { onAimed(driveIt); })
        .action("Look Through Its Dashcam", "RT and LT zoom, {A} jumps to another car, {B} leaves.", [] { onAimed(dash); })
        .action("Stall Traffic", "Up to 20 cars around you lose their power for 20 seconds.", [] { each(around(20, [](const Vehicle& v) { return taken(v) && !stalledNow(v); }), stall20, "No cars to stall", "cars stalled"); })
        .action("Speed Up Traffic", "Up to 12 drivers around you floor it.", [] {
            each(around(12, [](const Vehicle& v) { bool driven = false; return taken(v, &driven) && driven && !jobOf(v); }), surge, "No drivers to speed up", "drivers on the gas");
        })
        .action("Car Alarms Around You", "Up to 12 alarms go off and people come to look.", [] {
            each(around(12, [](const Vehicle& v) { return std::none_of(g_rang.begin(), g_rang.end(), [&](const Rang& r) { return r.v == v && g_clock - r.at <= 10; }); }), alarm, "No alarms to set off", "alarms set off");
        })
        .action("Give Cars Back", "Everything here ends at once: engines, alarms and drivers go back to normal.", [] { const bool want = g_want; off(); g_want = want; util::notify("The cars are their own again"); });
    return id;
}
}  // namespace hacks
