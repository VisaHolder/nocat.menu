// Hits & Tracers, Objective Marker, Who Can See You, Take Screenshot. Included by ported_fight.cpp.

// ---- drawing ----
const std::vector<std::string> kColorNames{"White", "Yellow", "Orange", "Red", "Pink", "Purple", "Blue", "Cyan", "Green"};
constexpr uint32_t kColors[] = {0xFFFFFFFF, 0xFFE14AFF, 0xFF9A2EFF, 0xFF4848FF, 0xFF5FB0FF, 0xB45CFFFF, 0x4A8CFFFF, 0x35E0FFFF, 0x4CE06AFF};
uint32_t colorOf(int i) { return kColors[std::clamp(i, 0, int(std::size(kColors)) - 1)]; }
uint32_t alpha(uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFFu) * std::clamp(a, 0.f, 1.f) + 0.5f); }
float fadeStep(float a) { return std::round(std::clamp(a, 0.f, 1.f) * 16.f) / 16.f; }  // in steps: the overlay repaints for every change
void label(const std::string& s, float x, float cy, uint32_t c, float a = 1.f) {
    constexpr float kSize = 0.0135f;
    ui::text(s, x + ui::PX(1), cy + ui::PY(1), kSize, alpha(0x000000FF, 0.75f * a), 1);
    ui::text(s, x, cy, kSize, alpha(c, a), 1);
}
std::string metres(float d) { return d >= 1000.f ? util::fmt("%.1f km", d / 1000.f) : util::fmt("%.0f m", d); }

// ---- hit markers and bullet tracers ----
// A hit is someone whose health drops within a second of a shot of yours and whom the game has down as damaged by you; a kill when
// that leaves them dead. A tracer runs from the gun in your hand to where the crosshair's line ends.
struct Target { Ped p; int hp = 0; bool dead = false; };
struct Trail { Vector3 from, to; double at = 0; };
struct HitMark { double at = -10; bool kill = false, head = false; };
const std::vector<std::string> kTrailNames{"0.5 s", "1 s", "1.5 s", "2 s", "3 s", "5 s"};
constexpr float kTrailTimes[] = {0.5f, 1.f, 1.5f, 2.f, 3.f, 5.f};
bool g_hits = false, g_headshots = true, g_trails = false;
int g_hitColor = 0, g_trailColor = 1, g_trailTime = 2;
std::vector<Target> g_targets;
std::vector<Trail> g_trail;
HitMark g_hit;
double g_shotAt = -10, g_nextTrail = 0, g_nextTargets = 0;

bool killed(const Ped& p) { return engine::ped::isKilled(toHandle(p)); }
bool byHeadshot(const Ped& p) { return game::nativeOk(0xCA87839BF9056B37ull) && yes(PED::_PED_WAS_KILLED_BY_HEADSHOT(p)); }
void watchPed(const Ped& p) {
    if (!p.valid() || g_targets.size() >= 64) return;
    for (const Target& t : g_targets) if (t.p == p) return;
    if (game::exists(p)) g_targets.push_back({p, ENTITY::GET_ENTITY_HEALTH(p), killed(p)});
}
void addTrail(double now, const Ped& me) {
    Entity gun;
    if (game::nativeOk(0x650F4A03C4C6F56Cull)) gun = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(me, 0);  // 0: the right hand
    const Vector3 from = game::exists(gun) ? game::coords(gun) : game::offset(me, 0.25f, 0.3f, 0.45f);  // else your right shoulder
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD(), d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2)), end = v3(cam.x + d.x * 400.f, cam.y + d.y * 400.f, cam.z + d.z * 400.f);
    const Vehicle car = game::vehicle();
    engine::Vec3 at;
    const bool hit = engine::world::probe(toVec3(cam), toVec3(end), toHandle(car.valid() ? Entity(car) : Entity(me)), &at, nullptr) == engine::world::Probe::Hit;
    if (g_trail.size() >= 24) g_trail.erase(g_trail.begin());
    g_trail.push_back({from, hit ? toVector3(at) : end, now});
}
// The part of a line that's on screen: its ends, or the first and last of 17 points along it that are, closer together near `from`.
bool onScreen(const Trail& t, float* x0, float* y0, float* x1, float* y1) {
    const bool a = game::worldToScreen(t.from, x0, y0), b = game::worldToScreen(t.to, x1, y1);
    if (a && b) return true;
    int seen = 0;
    for (int i = 0; i <= 16; ++i) {
        const float k = float(i * i) / 256.f;
        float x, y;
        if (!game::worldToScreen(v3(t.from.x + (t.to.x - t.from.x) * k, t.from.y + (t.to.y - t.from.y) * k, t.from.z + (t.to.z - t.from.z) * k), &x, &y)) continue;
        if (!seen++) *x0 = x, *y0 = y;
        *x1 = x, *y1 = y;
    }
    return seen > 1;
}
void drawTrails(double now) {
    const float life = kTrailTimes[std::clamp(g_trailTime, 0, 5)];
    g_trail.erase(std::remove_if(g_trail.begin(), g_trail.end(), [&](const Trail& t) { return now - t.at > life; }), g_trail.end());
    for (const Trail& t : g_trail) {
        float x0, y0, x1, y1;
        if (onScreen(t, &x0, &y0, &x1, &y1)) nocat::line(x0, y0, x1, y1, 2.f, alpha(colorOf(g_trailColor), fadeStep(1.f - float(now - t.at) / life)));
    }
}
void drawHit(double now) {
    const float life = g_hit.kill ? 0.6f : 0.3f, age = float(now - g_hit.at);
    if (age > life) return;
    const float a = fadeStep(1.f - 0.7f * age / life), size = g_hit.kill ? 19.f : 14.f;
    const uint32_t c = g_hit.kill ? 0xFF4848FF : colorOf(g_hitColor);
    for (int arm = 0; arm < 4; ++arm) {
        const float dx = arm & 1 ? 0.7071f : -0.7071f, dy = arm & 2 ? 0.7071f : -0.7071f;
        const auto bar = [&](float r0, float r1, float px, uint32_t col) {  // pixels from the middle
            nocat::line(0.5f + ui::PX(dx * r0), 0.5f + ui::PY(dy * r0), 0.5f + ui::PX(dx * r1), 0.5f + ui::PY(dy * r1), px, col);
        };
        bar(6.f, size + 1.f, 5.f, alpha(0x000000FF, 0.6f * a));
        bar(7.f, size, 3.f, alpha(c, a));
    }
    if (g_hit.head) label("Headshot", 0.5f, 0.5f + ui::PY(size + 14.f), c, a);
}
void shotsTick(double now, const Ped& me) {
    if (!g_hits) g_targets.clear();
    if (!g_trails) g_trail.clear();
    if (!g_hits && !g_trails) return;
    if (yes(PED::IS_PED_SHOOTING(me))) {
        g_shotAt = now;
        if (g_trails && now >= g_nextTrail) g_nextTrail = now + 0.07, addTrail(now, me);  // at most 14 a second
    }
    if (g_hits) {
        if (now - g_shotAt < 1.0)
            for (Target& t : g_targets) {
                if (t.dead || !game::exists(t.p)) continue;
                const int hp = ENTITY::GET_ENTITY_HEALTH(t.p);
                if (hp < t.hp && yes(ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(t.p, me, TRUE, FALSE))) {
                    t.dead = killed(t.p);
                    g_hit = {now, t.dead, t.dead && g_headshots && byHeadshot(t.p)};
                }
                t.hp = hp;
            }
        if (now >= g_nextTargets) {  // the people near you, 4 times a second, and the one you aim at as soon as you do
            g_nextTargets = now + 0.25;
            std::vector<Target> was;
            was.swap(g_targets);
            for (const Near& n : around(now)) {
                if (g_targets.size() >= 48) break;
                const auto it = std::find_if(was.begin(), was.end(), [&](const Target& t) { return t.p == n.p; });
                if (it != was.end()) g_targets.push_back(*it); else watchPed(n.p);
            }
        }
        watchPed(toEntity(engine::world::aimedPed()));
    }
    if (ui::hidden()) return;
    if (g_trails) drawTrails(now);
    if (g_hits) drawHit(now);
}

// ---- where the mission's objective is ----
// No native lists the map's blips, so this looks through the list the game's own minimap draws from. It only reads. An objective is a blip in one of the
// styles the game has for them; of several it's the one the map's line leads to, else the nearest. No such blip but a line: the end of the line.
constexpr uint32_t kMainGoals[] = {0x1857A152u, 0x11E99D5Eu, 0xED9B5A10u};                   // blip_style_objective, .._kill_target, the one for an area
constexpr uint32_t kSideGoals[] = {0x25C1C0DDu, 0x3E772F40u, 0x0C19DA63u, 0x3EE98B8Eu};      // .._secondary, its area, .._minor, blip_style_loot_objective
constexpr uint32_t kBlips = 0x7BC6828, kLines = 0x7BC7E88;                                   // pointers in the game's image: its blips, the lines on the map
constexpr Code kGoalReaders[] = {{0xC1A91C, {0x48, 0x8B, 0x0D, 0x05, 0xBF, 0xFA, 0x06, 0x89}}, {0x936F40, {0x48, 0x8B, 0x15, 0x41, 0x0F, 0x29, 0x07, 0x48}}};
template <class T> T field(const uint8_t* p, size_t at) { T v; memcpy(&v, p + at, sizeof v); return v; }
template <size_t K> bool among(const uint32_t (&styles)[K], uint32_t s) { return std::find(styles, styles + K, s) != styles + K; }
float flat(const Vector3& a, const Vector3& b) { return std::hypot(a.x - b.x, a.y - b.y); }
bool goalReady() {
    static const bool ok = codeIs(kGoalReaders, "Teleport to Objective") && game::nativeOk(0x684259FCDFE3CE68ull) && game::nativeOk(0x41605FF979625534ull);
    return ok;
}
struct GoalBlip { int blip; bool main; };
std::vector<GoalBlip> goalsOnMap() {
    std::vector<GoalBlip> out;
    uintptr_t list = 0;
    uint8_t head[0x34];  // +0 the first blip, +8 a blip's size, +0xC how many fit, +0x28 a word for each, +0x30 its bits "in use"
    if (!peek(base() + kBlips, &list, sizeof list) || list < 0x10000 || !peek(list, head, sizeof head)) return out;
    const uint32_t size = field<uint32_t>(head, 8), fit = field<uint32_t>(head, 0xC), inUse = field<uint32_t>(head, 0x30);
    uint8_t b[0x150];  // a blip: +0x88 its style, +0x114 flags, +0x140 its id, +0x14A being removed
    if (size < sizeof b || size > 0x1000 || !fit || fit > 0x4000 || !inUse) return out;
    std::vector<uint32_t> words(fit);
    if (!peek(field<uintptr_t>(head, 0x28), words.data(), fit * sizeof(uint32_t))) return out;
    for (uint32_t i = 0; i < fit; ++i) {
        if ((words[i] & inUse) != inUse || !peek(field<uintptr_t>(head, 0) + uintptr_t(i) * size, b, sizeof b)) continue;
        if (b[0x14A] || (field<uint16_t>(b, 0x114) & 0x2023) != 3) continue;  // the minimap's own test
        const uint32_t style = field<uint32_t>(b, 0x88);
        const bool main = among(kMainGoals, style);
        if (main || among(kSideGoals, style)) out.push_back({field<int>(b, 0x140), main});
    }
    return out;
}
bool lineEnd(const Vector3& me, Vector3* out) {  // the far end of the line the map draws to a blip
    uintptr_t gps = 0, line = 0;
    int points = 0;
    float a[3], b[3];
    if (!yes(PATHFIND::GET_GPS_BLIP_ROUTE_FOUND()) || !peek(base() + kLines, &gps, sizeof gps) || gps < 0x10000 || !peek(gps + 0x30, &line, sizeof line) || line < 0x10000) return false;
    line += 0x2FB90 + 0x10;  // the second line's points (the first line is your waypoint's): how many, then from +0x90 on
    if (!peek(line, &points, sizeof points) || points < 2 || points > 2561 || !peek(line + 0x90, a, sizeof a) || !peek(line + 0x90 + 16 * size_t(points - 1), b, sizeof b)) return false;
    const Vector3 first = v3(a[0], a[1], a[2]), last = v3(b[0], b[1], b[2]);
    *out = flat(last, me) >= flat(first, me) ? last : first;
    return std::isfinite(out->x) && std::isfinite(out->y) && std::isfinite(out->z);
}
struct Goal { bool there = false; int blip = 0; Vector3 at{}; };  // blip 0: the line's end
Goal lookForGoal() {
    Goal g;
    const Vector3 me = game::coords(game::mover());
    g.there = lineEnd(me, &g.at);
    const Vector3 from = g.there ? g.at : me;
    float best = 0.f;
    bool main = false;
    for (const GoalBlip& f : goalsOnMap()) {
        if (visuals::ownBlip(f.blip)) continue;
        const float d = flat(HUD::GET_BLIP_COORDS(f.blip), from);
        if (g.blip && (f.main != main ? main : d >= best)) continue;
        g.there = true, g.blip = f.blip, main = f.main, best = d;
    }
    return g;
}
bool goalNow(Vector3* out) {
    static Goal s_goal;
    static double s_next = 0;
    const double now = util::now();
    if (now >= s_next || s_next - now > 1.0) s_next = now + 0.5, s_goal = goalReady() ? lookForGoal() : Goal{};
    if (!s_goal.there) return false;
    *out = s_goal.blip ? HUD::GET_BLIP_COORDS(s_goal.blip) : s_goal.at;
    return std::isfinite(out->x) && std::isfinite(out->y) && (out->x != 0.f || out->y != 0.f);  // 0, 0, 0: the blip is gone
}
void toGoal() {
    Vector3 at;
    if (!goalReady()) return util::notify("Teleport to Objective doesn't work in this game version");
    if (!goalNow(&at)) return util::notify("There's no mission objective on the map");
    teleport::Request r;
    r.to = at;
    r.mode = at.z == 0.f ? teleport::Mode::Ground : teleport::Mode::Exact;  // the game knows its height, indoors too; one without: the ground there
    r.onSurface = true;
    r.label = "the objective";
    teleport::go(r);
}
bool g_goal = false, g_goalFar = true, g_goalEdge = true;
int g_goalColor = 4;
void drawGoal(const Ped& me) {
    Vector3 w;
    if (ui::hidden() || !goalNow(&w)) return;
    const Vector3 at = game::coords(me);
    if (w.z == 0.f) w.z = at.z;
    const uint32_t c = colorOf(g_goalColor);
    const std::string far_ = metres(flat(w, at));
    float x, y;
    const bool seen = game::worldToScreen(v3(w.x, w.y, w.z + 2.f), &x, &y) && x > 0.f && x < 1.f && y > 0.f && y < 1.f;
    if (!seen) {
        if (!g_goalEdge) return;
        // where it lies from the way the camera looks, on an oval near the screen's edge
        const engine::Vec3 cam = engine::screen::cameraPosition();
        const float yaw = engine::screen::cameraYaw(), dx = w.x - cam.x, dy = w.y - cam.y, right = dx * std::cos(yaw) + dy * std::sin(yaw), ahead = -dx * std::sin(yaw) + dy * std::cos(yaw);
        const float len = std::max(0.01f, std::hypot(right, ahead));
        x = 0.5f + right / len * 0.42f;
        y = 0.5f - ahead / len * 0.38f;
    }
    for (int r = -7; r <= 7; ++r) {  // a diamond
        const float half = ui::PX(float(8 - std::abs(r)));
        ui::rect(x - half, y + ui::PY(float(r)), half * 2.f, ui::PY(1), r == -7 || r == 7 ? 0x000000FF : c);
    }
    label("Objective", x, y - ui::PY(16), c);
    if (g_goalFar) label(far_, x, y + ui::PY(18), c);
}

// ---- who can see you ----
// The people near you are judged five times a second. Somebody sees you when you're no farther off than the game says they see (45 m when it doesn't
// say), within 60 degrees of where they face or right beside them, and nothing stands between their eyes and your chest. That line costs the most, so it
// comes last: at most eight a look, whoever has waited longest first.
struct Watcher {
    Ped p;
    bool law = false, facing = false, clear = false, sees = false;
    double askedAt = -1000, sawAt = -1000;
};
constexpr float kReach = 80.f, kUsualSight = 45.f, kBeside = 3.f, kHalfView = 0.5f, kEyes = 0.62f, kChest = 0.3f, kOverHead = 1.15f;
constexpr double kKeepSeen = 0.5;
constexpr uint32_t kGreen = 0x4CE06AFF, kOrange = 0xFF9A2EFF, kRed = 0xFF4848FF;
bool g_seenCount = false, g_seenMarks = false, g_looked = false;
std::vector<Watcher> g_watchers;
int g_seen = 0, g_seenLaw = 0;

int kindOfPed(const Ped& p) {  // 1 police, soldiers and guards; 2 an animal; 0 anyone else. By model, worked out once
    static std::unordered_map<uint64_t, int> s_known;
    const uint64_t key = game::modelOf(p);
    if (const auto it = s_known.find(key); it != s_known.end()) return it->second;
    int k = 0;
    if (const models::Model* m = models::find(models::PEDS, key)) {
        const std::string& c = m->category;
        k = c == "Police & Law" || c == "SWAT & Tactical" || c == "Military & Coast Guard" || c == "Security & Guards" ? 1 : c == "Animals" ? 2 : 0;
    }
    if (k != 2 && !engine::ped::isHuman(toHandle(p))) k = 2;
    return s_known[key] = k;
}
bool ridesIn(const Ped& p, const Vehicle& car) { return car.valid() && inCar(p) && Entity(PED::GET_VEHICLE_PED_IS_USING(p, FALSE)) == car; }
bool nothingBetween(const Ped& p, const Ped& me, const Vector3& at, const Vehicle& car) {
    Vector3 from = game::coords(p);
    const Vector3 to = v3(at.x, at.y, at.z + kChest);
    from.z += kEyes;
    Entity skip = p;
    if (inCar(p)) {  // whoever sits in a car looks out of it
        skip = PED::GET_VEHICLE_PED_IS_USING(p, FALSE);
        const float k = 0.4f / std::max(1.f, game::dist(from, to));
        from = v3(from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k, from.z + (to.z - from.z) * k);
    }
    engine::Vec3 hitAt;
    engine::Handle h;
    switch (engine::world::probe(toVec3(from), toVec3(to), toHandle(skip), &hitAt, &h)) {
    case engine::world::Probe::Hit: {
        const Entity e = toEntity(h);
        return e == me || e == p || (car.valid() && e == car) || (e.valid() && game::exists(e) && game::isPed(e) && ridesIn(e, car)) || game::dist(toVector3(hitAt), to) < 0.3f;
    }
    default: return true;  // clear, or no answer
    }
}
void lookAround(double now, const Ped& me) {
    const Vector3 at = game::coords(me);
    const Vehicle car = inCar(me) ? game::vehicle() : Vehicle{};
    const Ped mine[] = {game::basePed(), otherLead()};
    std::vector<Watcher> before;
    before.swap(g_watchers);
    std::vector<size_t> due;
    for (const Near& n : around(now)) {
        if (n.d > kReach || g_watchers.size() >= 128) break;
        if (n.p == mine[0] || n.p == mine[1] || guarded(n.p) || !game::exists(n.p)) continue;
        const int kind = kindOfPed(n.p);
        if (kind == 2) continue;
        Watcher w;
        const auto known = std::find_if(before.begin(), before.end(), [&](const Watcher& o) { return o.p == n.p; });
        if (known != before.end()) w = *known;
        else w.p = n.p, w.law = kind == 1;
        const Vector3 pos = game::coords(n.p);
        const float h = game::heading(n.p), dx = at.x - pos.x, dy = at.y - pos.y, d = game::dist(pos, at);
        const bool turned = dy * std::cos(h) - dx * std::sin(h) >= kHalfView * std::sqrt(dx * dx + dy * dy);
        float sight = game::nativeOk(0x9D606DF3D4562840ull) ? PED::_GET_PED_SEEING_RANGE(n.p) : 0.f;
        if (!(sight > 1.f && sight < 300.f)) sight = kUsualSight;
        w.facing = d <= kBeside || (turned && d <= sight);
        if ((w.facing || w.sees) && (engine::ped::isDown(toHandle(n.p)) || engine::ped::isRagdoll(toHandle(n.p)) || ridesIn(n.p, car))) continue;
        if (w.facing && now - w.askedAt >= kKeepSeen) due.push_back(g_watchers.size());
        if (!w.facing && now - w.sawAt > kKeepSeen) w.clear = false, w.askedAt = -1000;  // turned away: asked anew when they turn back
        g_watchers.push_back(w);
    }
    std::stable_sort(due.begin(), due.end(), [](size_t a, size_t b) { return g_watchers[a].askedAt < g_watchers[b].askedAt; });
    if (due.size() > 8) due.resize(8);
    for (const size_t i : due) {
        Watcher& w = g_watchers[i];
        w.askedAt = now;
        w.clear = nothingBetween(w.p, me, at, car);
        if (!w.clear) w.sawAt = -1000;
    }
    g_seen = g_seenLaw = 0;
    for (Watcher& w : g_watchers) {
        if (w.facing && w.clear) w.sawAt = now;
        w.sees = now - w.sawAt <= kKeepSeen;  // half a second longer, so the count doesn't flicker at the edge of their view
        g_seen += w.sees;
        g_seenLaw += w.sees && w.law;
    }
    g_looked = true;
}
void eye(float x, float y, uint32_t c) {
    const float u = 0.0017f, v = u / ui::winAspect();
    const auto bar = [&](float halfW, float halfH, uint32_t rgba) { ui::rect(x - halfW * v, y - halfH * u, 2.f * halfW * v, 2.f * halfH * u, rgba); };
    bar(6.5f, 1.8f, 0x101018FF);
    bar(4.5f, 3.2f, 0x101018FF);
    bar(5.8f, 1.1f, c);
    bar(3.8f, 2.5f, c);
    bar(1.2f, 1.8f, 0x101018FF);
}
void seenTick(double now, const Ped& me) {
    static double s_next = 0;
    if (!g_seenCount && !g_seenMarks) {
        if (g_looked) g_looked = false, g_watchers.clear();
        return;
    }
    if (now >= s_next || s_next - now > 1.0) {
        s_next = now + 0.2;
        const bool ownView = !game::nativeOk(0xB7CB1BED799F158Eull) || yes(CAM::IS_GAMEPLAY_CAM_RENDERING()) || freecam::active();
        if (ownView && !yes(ENTITY::IS_ENTITY_DEAD(me))) lookAround(now, me);
        else g_looked = false, g_watchers.clear();  // a cutscene: nobody to hide from
    }
    if (!g_looked || ui::hidden()) return;
    if (g_seenCount) {
        const std::string s = g_seenLaw ? util::fmt("Seen by %d (%d police)", g_seen, g_seenLaw) : g_seen ? util::fmt("Seen by %d", g_seen) : "Nobody can see you";
        label(s, 0.5f, 0.06f, g_seenLaw ? kRed : g_seen ? kOrange : kGreen);
    }
    if (!g_seenMarks) return;
    for (const Watcher& w : g_watchers) {
        if (!w.sees || !game::exists(w.p)) continue;
        const Vector3 p = game::coords(w.p);
        float x, y;
        if (game::worldToScreen(v3(p.x, p.y, p.z + kOverHead), &x, &y)) eye(x, y, w.law ? kRed : kOrange);
    }
}

// ---- Take Screenshot: ViceHook takes the next frame, without the menu, and writes the file ----
struct ShotCalls { int (*take)(const char*, BOOL) = nullptr; int (*state)(int) = nullptr; };
const ShotCalls& shotCalls() {
    static const ShotCalls k = [] {
        ShotCalls c;
        if (const HMODULE m = GetModuleHandleW(L"ViceHook.dll")) {
            c.take = reinterpret_cast<int (*)(const char*, BOOL)>(reinterpret_cast<void*>(GetProcAddress(m, "captureScreen")));
            c.state = reinterpret_cast<int (*)(int)>(reinterpret_cast<void*>(GetProcAddress(m, "captureScreenState")));
        }
        return c;
    }();
    return k;
}
struct Shot { int id; std::string name; };
std::vector<Shot> g_shots;
int g_shotsSaved = 0;
void takeShot() {
    if (!shotCalls().take || !shotCalls().state) return util::notify("Take Screenshot needs a newer ViceHook");
    if (g_shots.size() >= 4) return;  // still writing the last ones
    const std::wstring dir = util::dataDir() + L"screenshots";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stamp[40];
    swprintf(stamp, std::size(stamp), L"%04d-%02d-%02d %02d-%02d-%02d-%03d.png", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    const int id = shotCalls().take(util::toUtf8(dir + L"\\" + stamp).c_str(), FALSE);
    if (id <= 0) return util::notify("Couldn't take a screenshot");
    g_shots.push_back({id, util::toUtf8(stamp)});
}
void screenshotTick() {
    for (size_t i = 0; i < g_shots.size();) {
        const int is = shotCalls().state(g_shots[i].id);
        if (!is) { ++i; continue; }
        if (is > 0) ++g_shotsSaved, util::notify("Screenshot saved: %s", g_shots[i].name.c_str());
        else util::notify("Couldn't save the screenshot");
        g_shots.erase(g_shots.begin() + std::ptrdiff_t(i));
    }
}
