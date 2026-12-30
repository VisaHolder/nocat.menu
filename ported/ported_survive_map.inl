// Zombie City Survival: where you can walk. Included by ported_survive.cpp. Built once behind the loading screen, with rays only: from where you stand,
// step by step over every bit of street that can be reached on foot. Zombies appear and shops stand nowhere else, so none is ever behind a fence.
constexpr float kCell = 4.f;
// walls, ways: bit 0 to 3, something solid that way, or you can walk on that way (east, north, west, south). sky: nothing overhead. open: how many of the 49
// places round it can be walked on too. light: how near the city's lamps are.
struct Cell { short x, y; float z; short steps; uint8_t walls, ways = 0, open = 0; bool sky = false; float light = 0; };
std::vector<Cell> g_cells;
Vector3 g_origin{};  // the middle of the first
std::vector<short> g_grid;  // which of them is where, 256 by 256
std::vector<short> g_way;   // how far each is from you on foot, in places; -1 not at all
std::vector<int> g_ring;    // the ones at the right distance for a zombie
int cellIndex(int x, int y) { return g_grid.empty() || x < -128 || x > 127 || y < -128 || y > 127 ? -1 : g_grid[size_t(y + 128) * 256 + size_t(x + 128)]; }
int g_mapRays = 0;
constexpr int kDx[] = {1, 0, -1, 0}, kDy[] = {0, 1, 0, -1};
Vector3 cellAt(const Cell& c) { return game::vec(g_origin.x + kCell * float(c.x), g_origin.y + kCell * float(c.y), c.z); }
// Whatever stops a body stops this too: a chain-link fence, bars, glass. (Without that "true" the game looks through all three.)
bool solidBetween(const Vector3& a, const Vector3& b, float up, Vector3* hit = nullptr) { ++g_mapRays; return game::ray(game::vec(a.x, a.y, a.z + up), game::vec(b.x, b.y, b.z + up), game::me(), true, hit, nullptr) == 1; }
// A body's width, not a line: thin bars and gaps count. Worker fiber, a frame or two. No answer: free, the rays have looked already.
int g_wideAsked = 0, g_wideMute = 0;
bool bodyFits(const Vector3& a, const Vector3& b) {  // feet
    constexpr uint64_t kCapsule = 0x7075537FD7A862E4ull;
    if (!game::nativeOk(kCapsule) || (g_wideMute >= 5 && g_wideMute == g_wideAsked)) return true;
    ++g_wideAsked;
    const int id = SHAPETEST::START_SHAPE_TEST_CAPSULE(game::vec(a.x, a.y, a.z + 0.95f), game::vec(b.x, b.y, b.z + 0.95f), 0.3f, 1 | 2 | 16, game::me(), 4);  // the world, vehicles, objects
    if (id <= 0) { ++g_wideMute; return true; }
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, entity[2] = {};
    for (int i = 0; i < 4; ++i) {
        if (i) WAIT(0);
        const int got = int(SHAPETEST::GET_SHAPE_TEST_RESULT(id, reinterpret_cast<Any>(hit), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal), reinterpret_cast<Any>(entity), FALSE));
        if (got == 2) return !(hit[0] & 0xFF);
        if (got != 1) break;
    }
    ++g_wideMute;
    return true;
}
// The game's own way for a person on foot. Worker fiber. Metres; -1: it has none that ends there; -2: no answer at all.
int g_pathOk = 0, g_pathAsked = 0, g_pathLong = 0;  // g_pathLong: frames the slowest answer took
float footWay(const Vector3& from, const Vector3& to) {
    for (const uint64_t n : {0x5DBFBFC6CB70DEE3ull, 0xBEF1499677FF8891ull, 0xF8FC2DD02B8F8DA1ull, 0x51A93756BCF07CE6ull}) if (!game::nativeOk(n)) return -2.f;
    if (g_pathAsked >= 4 && !g_pathOk) return -2.f;  // it doesn't answer here
    ++g_pathAsked;
    const int id = PATHFIND::NAVMESH_REQUEST_PATH(game::me(), game::vec(from.x, from.y, from.z + 1.f), game::vec(to.x, to.y, to.z + 1.f), 0);
    if (!id) return -2.f;
    bool found = false;
    int waited = 0;
    for (const int most = g_pathOk ? std::max(4, g_pathLong * 2) : 24; waited < most && !found; ++waited) WAIT(0), found = yes(PATHFIND::_NAVMESH_REQUESTED_PATH_WAYPOINTS_FOUND(id));
    float way = g_pathOk ? -1.f : -2.f;
    if (const int n = found ? PATHFIND::_NAVMESH_REQUESTED_PATH_NUM_WAYPOINTS(id) : 0; n > 0 && n < 512) {
        float sum = 0;
        Vector3 at = from;
        for (int i = 0; i < n; ++i) { const Vector3 p = PATHFIND::_NAVMESH_REQUESTED_PATH_WAYPOINT_BY_INDEX(id, i); sum += flat(at, p), at = p; }
        if (std::isfinite(sum)) { const float left = flat(at, to); way = left < 2.5f ? sum + left : -1.f; if (left < 2.5f) ++g_pathOk, g_pathLong = std::max(g_pathLong, waited); else if (!g_pathOk) way = -2.f; }
    }
    if (game::nativeOk(0x00888BD299E44E1Eull)) PATHFIND::_NAVMESH_CLEAR_REQUESTED_PATH(id);
    return way;
}
const Cell* cellNear(const Vector3& p) {  // the one you stand in, or nearly
    const int i = cellIndex(int(std::lround((p.x - g_origin.x) / kCell)), int(std::lround((p.y - g_origin.y) / kCell)));
    return i < 0 ? nullptr : &g_cells[size_t(i)];
}
void flood(int from, std::vector<short>* way) {  // on foot from there to everywhere
    static std::vector<int> s_line;
    way->assign(g_cells.size(), -1);
    if (from < 0 || from >= int(g_cells.size())) return;
    s_line.clear(), s_line.push_back(from), (*way)[size_t(from)] = 0;
    for (size_t i = 0; i < s_line.size(); ++i) {
        const Cell& c = g_cells[size_t(s_line[i])];
        for (int k = 0; k < 4; ++k) if (c.ways & (1 << k)) if (const int to = cellIndex(c.x + kDx[k], c.y + kDy[k]); to >= 0 && (*way)[size_t(to)] < 0) (*way)[size_t(to)] = short((*way)[size_t(s_line[i])] + 1), s_line.push_back(to);
    }
}
bool buildMap(uint32_t epoch) {  // worker fiber. false: stopped, or hardly anything to stand on
    g_cells.clear(), g_way.clear(), g_ring.clear();
    g_grid.assign(256 * 256, -1);
    g_mapRays = 0;
    g_origin = g_start;
    g_cells.push_back({0, 0, g_start.z, 0, 0});
    g_grid[128 * 256 + 128] = 0;
    double slice = util::now();
    const double from = slice;
    const auto rest = [&] {  // false: stopped
        if (util::now() - slice > 0.006) { WAIT(0); slice = util::now(); }
        return epoch == g_epoch && !g_cancel;
    };
    for (size_t i = 0; i < g_cells.size() && g_cells.size() < 6000; ++i) {
        for (int k = 0; k < 4; ++k) {
            const Cell c = g_cells[i];
            const Vector3 a = cellAt(c);
            const int x = c.x + kDx[k], y = c.y + kDy[k], known = cellIndex(x, y);
            if (x < -127 || x > 126 || y < -127 || y > 126) continue;
            Vector3 b = game::vec(a.x + kCell * float(kDx[k]), a.y + kCell * float(kDy[k]), a.z);
            const bool wall = solidBetween(a, b, 1.1f);
            if (wall) { g_cells[i].walls |= uint8_t(1 << k); continue; }
            if (solidBetween(a, b, 0.55f)) continue;
            if (known >= 0) { if (std::fabs(g_cells[size_t(known)].z - a.z) <= 1.1f) g_cells[i].ways |= uint8_t(1 << k); continue; }
            float z;
            ++g_mapRays;
            if (!zplace::floor(b.x, b.y, &z) || std::fabs(z - a.z) > 1.1f) continue;
            g_cells[i].ways |= uint8_t(1 << k);
            g_grid[size_t(y + 128) * 256 + size_t(x + 128)] = short(g_cells.size());
            g_cells.push_back({short(x), short(y), z, short(c.steps + 1), 0});
        }
        if (!rest()) return false;
    }
    readLamps();
    int under = 0;
    for (size_t i = 0; i < g_cells.size(); ++i) {
        Cell& c = g_cells[i];
        const Vector3 at = cellAt(c);
        ++g_mapRays;
        c.sky = game::ray(game::vec(at.x, at.y, at.z + 1.5f), game::vec(at.x, at.y, at.z + 45.f), game::me(), false, nullptr, nullptr) != 1;
        under += !c.sky;
        for (int y = -3; y <= 3; ++y) for (int x = -3; x <= 3; ++x) c.open += cellIndex(c.x + x, c.y + y) >= 0;
        c.light = lightAt(at);
        if (!rest()) return false;
    }
    // You begin in the light: the brightest open bit of street within 80 m, if it is clearly brighter than here.
    int best = 0;
    float top = g_cells[0].light * 1.4f + 0.15f;
    for (size_t i = 0; i < g_cells.size(); ++i) if (const Cell& c = g_cells[i]; c.sky && c.open >= 34 && c.steps <= 20 && !c.walls && c.light > top) top = c.light, best = int(i);
    if (best) g_start = cellAt(g_cells[size_t(best)]);
    std::vector<short> way;
    flood(best, &way);
    for (size_t i = 0; i < g_cells.size(); ++i) g_cells[i].steps = way[i] < 0 ? short(9999) : way[i];
    util::log("survive: %zu places of 4 m can be reached on foot, %d of them under a roof, %d rays, %.1f s; you begin %d m from where you came in, light %.2f (there %.2f)", g_cells.size(), under, g_mapRays, util::now() - from, int(game::dist(g_start, g_origin)), g_cells[size_t(best)].light, g_cells[0].light);
    return g_cells.size() >= 80;
}
bool visible(const Vector3& feet) {  // in the picture with nothing solid in between; people don't count as solid
    float x, y;
    const Vector3 head = game::vec(feet.x, feet.y, feet.z + 1.5f), mid = game::vec(feet.x, feet.y, feet.z + 0.7f);
    if (!game::worldToScreen(head, &x, &y) && !game::worldToScreen(mid, &x, &y)) return false;
    const Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD();
    for (const Vector3& to : {head, mid}) {
        Vector3 at = from, hit;
        Entity skip = game::me(), what;
        for (int i = 0; ; ++i) {
            if (game::ray(at, to, skip, false, &hit, &what) != 1) return true;
            if (i == 2 || !what.valid() || !game::exists(what) || !yes(ENTITY::IS_ENTITY_A_PED(what))) break;
            skip = what, at = hit;
        }
    }
    return false;
}
void wayTick(double now) {  // how far everything is from you, once a second
    static double s_next = 0;
    if (g_cells.empty() || (now < s_next && s_next - now < 2.0 && !g_way.empty())) return;
    s_next = now + 1.0;
    const Vector3 you = game::coords(game::me());
    const Cell* c = cellNear(you);
    if (!c) c = cellNear(g_safe);
    if (!c) return;
    static int s_from = -1;
    const int from = int(c - g_cells.data());
    if (from == s_from && g_way.size() == g_cells.size()) return;
    s_from = from;
    flood(from, &g_way);
    g_ring.clear();
    for (size_t i = 0; i < g_cells.size(); ++i) if (g_way[i] >= 6 && g_way[i] <= 17 && flat(cellAt(g_cells[i]), you) >= 20.f) g_ring.push_back(int(i));
}
// A place for one of them: out of sight, 25 to 45 m on foot from you, round a corner or behind you, and not where the last ones came from. beside: close to
// that place, for the others of a group.
float g_from[2] = {-999.f, -999.f};  // the directions of the last two groups
bool placeFor(Vector3* out, const Vector3* beside, bool close) {  // close: 25 to 35 m on foot
    if (g_ring.empty()) return false;
    const Vector3 you = game::coords(game::me());
    struct Try { float score; int cell; };
    static std::vector<Try> s_try;
    s_try.clear();
    for (int i = 0; i < (close ? 120 : 48); ++i) {
        const int n = g_ring[std::min(g_ring.size() - 1, size_t(rnd(0.f, float(g_ring.size()))))];
        const Cell& c = g_cells[size_t(n)];
        const Vector3 at = cellAt(c);
        const float way = kCell * float(g_way[size_t(n)]), d = flat(at, you);
        if ((beside && flat(at, *beside) > 9.f) || (close && way > 36.f)) continue;
        float score = rnd(0.f, 10.f) + (c.walls ? 5.f : 0.f) + (c.sky ? 6.f : 0.f) - (way > kSpawnFar ? (way - kSpawnFar) * 1.5f : 0.f) - (d < kSpawnNear ? 14.f : 0.f);
        if (!beside) for (const float f : g_from) if (f > -900.f) { const float turn = std::fabs(std::remainder(faceTo(you, at) - f, 360.f)); if (turn < 70.f) score -= (70.f - turn) * 0.25f; }
        for (const Dead& z : g_z) if (!z.down && flat(z.last, at) < 3.f) score -= 12.f;
        s_try.push_back({score, n});
    }
    std::sort(s_try.begin(), s_try.end(), [](const Try& a, const Try& b) { return a.score > b.score; });
    for (size_t i = 0; i < s_try.size() && i < 7; ++i) {
        const Vector3 at = cellAt(g_cells[size_t(s_try[i].cell)]);
        if (visible(at)) continue;
        *out = game::vec(at.x + rnd(-0.8f, 0.8f), at.y + rnd(-0.8f, 0.8f), at.z);
        return true;
    }
    return false;
}
float wayFrom(const Vector3& at, float straight) {  // how far one of them has to go to you, on foot
    const Cell* c = cellNear(at);
    const size_t i = c ? size_t(c - g_cells.data()) : 0;
    return !c || i >= g_way.size() || g_way[i] < 0 ? straight : std::max(straight, kCell * float(g_way[i]));
}
bool nextStep(const Vector3& at, Vector3* to) {  // three places on, along the way that is known to be free
    const Cell* c = nullptr;
    for (int r = 0; r < 9 && !c; ++r) c = cellNear(game::vec(at.x + kCell * float(r % 3 == 2 ? -1 : r % 3), at.y + kCell * float(r / 3 == 2 ? -1 : r / 3), at.z));
    if (!c || g_way.size() != g_cells.size()) return false;
    size_t i = size_t(c - g_cells.data());
    if (g_way[i] < 0) return false;
    for (int step = 0; step < 3; ++step) {
        const Cell& one = g_cells[i];
        for (int k = 0; k < 4; ++k) if (one.ways & (1 << k)) if (const int n = cellIndex(one.x + kDx[k], one.y + kDy[k]); n >= 0 && g_way[size_t(n)] >= 0 && g_way[size_t(n)] < g_way[i]) { i = size_t(n); break; }
    }
    *to = cellAt(g_cells[i]);
    return true;
}

// ---- the shops ----
float priceShare(const Place& p) { return p.kind == kGunWall && hasGun(p.what) ? 1.f / 3.f : 1.f; }
// The wall beside this bit of street: is there room for a case at its foot and for you before it, and does nothing lie on the way there?
bool roomAt(const Cell& c, Place* p) {
    const Vector3 at = cellAt(c);
    for (int k = 0; k < 4; ++k) {
        if (!(c.walls & (1 << k))) continue;
        const float ex = float(kDx[k]), ey = float(kDy[k]);
        Vector3 hit;
        if (!solidBetween(at, game::vec(at.x + kCell * ex, at.y + kCell * ey, at.z), 1.1f, &hit)) continue;
        const float d = flat(hit, at) - 0.45f;
        if (d < 0.3f) continue;
        const Vector3 mark = game::vec(at.x + ex * d, at.y + ey * d, at.z), stand = game::vec(mark.x - ex * 1.1f, mark.y - ey * 1.1f, at.z);
        float zm, zs;
        if (!zplace::floor(mark.x, mark.y, &zm) || !zplace::floor(stand.x, stand.y, &zs) || std::fabs(zm - at.z) > 0.45f || std::fabs(zs - at.z) > 0.45f) continue;
        bool free_ = true;
        const Vector3 end = game::vec(mark.x + ex * 0.1f, mark.y + ey * 0.1f, at.z);
        for (const float side : {-0.4f, 0.f, 0.4f}) for (const float up : {0.35f, 0.9f}) free_ = free_ && !solidBetween(game::vec(at.x + ey * side, at.y + ex * side, at.z), game::vec(end.x + ey * side, end.y + ex * side, at.z), up);
        for (const Vector3& o : {mark, stand}) for (const float up : {0.3f, 1.0f, 1.6f}) free_ = free_ && !solidBetween(game::vec(o.x - ey * 0.45f, o.y - ex * 0.45f, at.z), game::vec(o.x + ey * 0.45f, o.y + ex * 0.45f, at.z), up);
        if (!free_) continue;
        p->at = at;
        p->mark = game::vec(mark.x, mark.y, zm + 1.f), p->stand = game::vec(stand.x, stand.y, zs + 1.f);
        p->heading = faceTo(p->mark, at);
        return true;
    }
    return false;
}
// Out on the street, with nothing beside it: the case stands free, and you can come to it from every side.
bool roomOpen(const Cell& c, Place* p) {
    const Vector3 at = cellAt(c);
    for (int k = 0; k < 4; ++k) {
        if (!(c.ways & (1 << k))) continue;
        const Vector3 stand = game::vec(at.x + float(kDx[k]) * 1.1f, at.y + float(kDy[k]) * 1.1f, at.z);
        float zm, zs;
        if (!zplace::floor(at.x, at.y, &zm) || !zplace::floor(stand.x, stand.y, &zs) || std::fabs(zm - at.z) > 0.3f || std::fabs(zs - at.z) > 0.3f) continue;
        bool free_ = true;
        for (const Vector3& o : {at, stand}) for (const float up : {0.3f, 1.0f, 1.6f}) free_ = free_ && !solidBetween(game::vec(o.x - 0.7f, o.y, at.z), game::vec(o.x + 0.7f, o.y, at.z), up) && !solidBetween(game::vec(o.x, o.y - 0.7f, at.z), game::vec(o.x, o.y + 0.7f, at.z), up);
        if (!free_) continue;
        p->at = game::vec(at.x + float(kDx[k]) * kCell, at.y + float(kDy[k]) * kCell, at.z);
        p->mark = game::vec(at.x, at.y, zm + 1.f), p->stand = game::vec(stand.x, stand.y, zs + 1.f);
        p->heading = faceTo(p->mark, p->stand);
        return true;
    }
    return false;
}
bool underSky(const Vector3& p) { return game::ray(game::vec(p.x, p.y, p.z + 0.6f), game::vec(p.x, p.y, p.z + 44.f), game::me(), false, nullptr, nullptr) != 1; }
int clearSides(const Vector3& mark) {  // of eight: from how many can you see it at 5 m? mark: 1 m over the ground
    int n = 0;
    for (int i = 0; i < 8; ++i) { const float a = 0.7854f * float(i); const Vector3 o = game::vec(mark.x + std::cos(a) * 5.f, mark.y + std::sin(a) * 5.f, mark.z - 1.f), m = game::vec(mark.x, mark.y, mark.z - 1.f); n += !solidBetween(m, o, 0.9f) && !solidBetween(m, o, 1.6f); }
    return n;
}
// Can a person really get there? Its place and the one it is reached from in the width of a body, and the game's own way from where you begin.
const char* unreached(const Cell& c, const Place& p) {  // worker fiber. nullptr: yes, or not known
    const Vector3 stand = game::vec(p.stand.x, p.stand.y, p.stand.z - 1.f), at = cellAt(c);
    if (flat(at, stand) > 0.4f && !bodyFits(at, stand)) return "something narrow before it";
    bool in_ = false;
    for (int k = 0; k < 4 && !in_; ++k) if (c.ways & (1 << k)) if (const int n = cellIndex(c.x + kDx[k], c.y + kDy[k]); n >= 0 && g_cells[size_t(n)].steps < c.steps) in_ = bodyFits(cellAt(g_cells[size_t(n)]), at);
    if (!in_) return "a fence or bars on the way";
    const float way = footWay(g_start, stand), ours = kCell * float(c.steps);
    if (way > ours * 1.6f + 14.f) return "the game's way there is much longer";
    return nullptr;
}
// The city is always the same: these are places known to be reachable. No ray knows a chain-link fence here, so places
// that are only searched for can stand behind one, as the two at 2216 -6539 and 2221 -6539 did: nothing within 12 m of those. dark: gets a floodlight.
struct Spot { float x, y; bool dark; };
constexpr Spot kSpots[] = {
    {2193, -6607, false}, {2157, -6599, false}, {2185, -6571, false}, {2141, -6603, false}, {2217, -6607, false}, {2173, -6630, false}, {2211, -6623, false},
    {2181, -6650, false}, {2237, -6599, false}, {2221, -6562, false}, {2125, -6607, false}, {2204, -6647, false}, {2263, -6599, true},  {2185, -6671, false},
    {2097, -6599, true},  {2170, -6511, true},  {2097, -6615, true},  {2265, -6583, false}, {2234, -6659, true},  {2241, -6543, false}, {2257, -6563, false},
    {2221, -6519, true},  {2133, -6595, false}};
float spotWay(const Vector3& at) {  // on foot from where you begin
    const Cell* c = cellNear(at);
    return c && c->steps < 9000 ? std::max(flat(g_start, at), kCell * float(c->steps)) : flat(g_start, at) * 1.25f;
}
bool spotPlace(const Spot& s, Place* p, bool force) {  // as it was laid out when it was walked up to; from another grid of places: the clearest side of it
    const auto near_ = [&](const Vector3& m) { return std::hypot(m.x - s.x, m.y - s.y) < 1.2f; };
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
        const Cell* c = cellNear(game::vec(s.x + kCell * float(x), s.y + kCell * float(y), g_start.z));
        if (!c) continue;
        Place q = *p;
        if ((roomAt(*c, &q) && near_(q.mark)) || (roomOpen(*c, &q) && near_(q.mark))) { *p = q; return true; }
    }
    float zm;
    if (!zplace::floor(s.x, s.y, &zm)) { if (!force) return false; zm = g_start.z; }
    const Vector3 mark = game::vec(s.x, s.y, zm);
    float top = -1;
    for (int i = 0; i < 8; ++i) {
        const float a = 0.7854f * float(i), ex = std::cos(a), ey = std::sin(a);
        const Vector3 stand = game::vec(s.x + ex * 1.1f, s.y + ey * 1.1f, zm);
        float zs;
        if (!zplace::floor(stand.x, stand.y, &zs) || std::fabs(zs - zm) > 0.45f) { if (!force) continue; zs = zm; }
        bool free_ = true;
        for (const float side : {-0.4f, 0.f, 0.4f}) for (const float up : {0.35f, 1.0f, 1.6f}) free_ = free_ && !solidBetween(game::vec(mark.x - ey * side, mark.y + ex * side, zm), game::vec(s.x + ex * 2.f - ey * side, s.y + ey * 2.f + ex * side, zm), up);
        if (!free_ && !force) continue;
        const Vector3 far_ = game::vec(s.x + ex * 6.f, s.y + ey * 6.f, zm);
        Vector3 hit;
        const float room = (free_ ? 10.f : 0.f) + (solidBetween(mark, far_, 1.0f, &hit) ? flat(mark, hit) : 6.f);
        if (room <= top) continue;
        top = room;
        p->at = game::vec(s.x + ex * 3.f, s.y + ey * 3.f, zm), p->mark = game::vec(s.x, s.y, zm + 1.f), p->stand = game::vec(stand.x, stand.y, zs + 1.f), p->heading = faceTo(p->mark, p->stand);
    }
    return top >= 0;
}
void layPlaces() {  // the known places first, each shop at about its distance on foot, the cheap ones near. A search only where they don't do
    struct Want { PlaceKind kind; int what; float way; };
    std::vector<Want> want = {{kAmmoBox, 0, 24.f}, {kArmourBox, 0, 48.f}, {kCrate, 0, 40.f}, {kAmmoBox, 0, 104.f}, {kRounds, 0, 110.f}, {kPerkSpot, kWind, 36.f}, {kPerkSpot, kBreath, 64.f}, {kPerkSpot, kThick, 76.f}, {kPerkSpot, kFeet, 92.f}, {kPerkSpot, kHands, 104.f}};
    float way = 16.f;
    for (int i = 0; i < int(std::size(kGuns)); ++i) if (kGuns[i].wall) want.push_back({kGunWall, i, way}), way += 15.f;
    std::sort(want.begin(), want.end(), [](const Want& a, const Want& b) { return a.way < b.way; });
    g_places.clear();
    g_wideAsked = g_wideMute = g_pathAsked = g_pathOk = g_pathLong = 0;
    const double from = util::now(), searchEnd = from + 4.0;
    std::map<std::string, int> no;
    std::set<int> bad;  // full of rubbish, or a car stands there
    enum : uint8_t { kFree, kBlocked, kUsed };
    uint8_t spot[std::size(kSpots)] = {};
    float ways[std::size(kSpots)];
    for (size_t i = 0; i < std::size(kSpots); ++i) ways[i] = spotWay(game::vec(kSpots[i].x, kSpots[i].y, g_start.z));
    const auto room = [&](const Vector3& at) { float n = 40.f; for (const Place& o : g_places) n = std::min(n, flat(o.mark, at)); return n; };
    const auto known = [&](const Want& w, Place* p, bool force) {
        for (;;) {
            int best = -1;
            float top = 1e9f;
            for (size_t i = 0; i < std::size(kSpots); ++i) {
                if (spot[i] == kUsed || (spot[i] == kBlocked && !force) || room(game::vec(kSpots[i].x, kSpots[i].y, 0.f)) < 10.f) continue;
                if (const float off_ = std::fabs(ways[i] - w.way); off_ < top) top = off_, best = int(i);
            }
            if (best < 0) return false;
            const bool ok = spotPlace(kSpots[best], p, force) && (force || bodyFits(p->at, game::vec(p->stand.x, p->stand.y, p->stand.z - 1.f)));
            spot[best] = ok || force ? kUsed : kBlocked;
            if (ok) { p->dark = kSpots[best].dark; return true; }
            if (!force) util::log("survive: the place at %.0f %.0f isn't free now", kSpots[best].x, kSpots[best].y);
        }
    };
    const auto search = [&](const Want& w, Place* p) {
        while (util::now() < searchEnd) {
            int best = -1;
            float top = -1e9f;
            for (const int open : {30, 22}) {
                for (size_t i = 0; i < g_cells.size(); ++i) {
                    const Cell& c = g_cells[i];
                    const float off_ = std::fabs(float(c.steps) * kCell - w.way);
                    if (!c.sky || c.open < open || off_ > 36.f || c.steps < 3 || bad.count(int(i))) continue;
                    const Vector3 at = cellAt(c);
                    const float near_ = room(at);
                    if (near_ < 13.f || std::hypot(at.x - 2218.f, at.y + 6539.f) < 14.f) continue;
                    const float score = near_ * 0.6f - off_ * 0.9f + std::min(c.light, 1.8f) * 50.f + (c.walls ? 8.f : 0.f);
                    if (score > top) top = score, best = int(i);
                }
                if (best >= 0) break;
            }
            if (best < 0) return false;
            const Cell& c = g_cells[size_t(best)];
            const char* why = !(roomAt(c, p) || roomOpen(c, p)) ? "no room" : !underSky(p->mark) || !underSky(p->stand) ? "under a roof" : clearSides(p->mark) < 5 ? "hidden" : unreached(c, *p);
            if (!why) return true;
            bad.insert(best), ++no[why];
        }
        return false;
    };
    int fromTable = 0, found = 0, forced = 0;
    std::vector<Want> late;
    const auto put = [&](const Want& w, int pass) {
        Place p;
        p.kind = w.kind, p.what = w.what;
        const bool ok = pass == 0 ? known(w, &p, false) : pass == 1 ? search(w, &p) : known(w, &p, true);
        if (ok) g_places.push_back(p), ++(pass == 0 ? fromTable : pass == 1 ? found : forced);
        return ok;
    };
    for (const Want& w : want) if (!put(w, 0)) late.push_back(w);
    for (const Want& w : late) if (!put(w, 1) && !put(w, 2)) util::log("survive: no place for a shop at %.0f m", w.way);
    std::string said;
    for (const auto& [why, n] : no) said += util::fmt(" %d %s;", n, why.c_str());
    util::log("survive: shops: %d at known places, %d searched for, %d at a known place that didn't look free, %.1f s; turned down:%s a body's width asked %d times (%d without an answer), the game's own way %d times (%d found)", fromTable, found, forced, util::now() - from, said.empty() ? " none;" : said.c_str(), g_wideAsked, g_wideMute, g_pathAsked, g_pathOk);
}
void makeThings(uint32_t epoch) {  // worker fiber: a case, a bag, and a small lamp on either side, so they are found in the dark
    static const char* const kThing[] = {"prop_am_guncase_01a", "prop_am_gun_bag_pile_01a", "prop_am_pu_player_armour_01a", "prop_am_guncase_07a", "prop_am_gun_bag_pile_01a", "prop_am_com_bag_firstaid_01a"};
    const auto put = [](const char* name, const Vector3& at, float heading) {
        const uint64_t key = util::modelKey(name);
        Object o;
        if (!game::modelValid(key) || !game::loadModel(key, 1500) || !game::createObject(key, at, &o) || !game::exists(o)) return Object{};
        game::releaseModel(key);
        ENTITY::SET_ENTITY_HEADING(o, heading);
        ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
        return o;
    };
    int made = 0, floods = 0;
    std::vector<size_t> dark;  // the darkest get a floodlight on a mast, the game's own (survive_light: it lights a whole yard)
    for (size_t i = 0; i < g_places.size(); ++i) if (g_places[i].dark || lightAt(g_places[i].mark) < 1.4f) dark.push_back(i);
    std::sort(dark.begin(), dark.end(), [](size_t a, size_t b) { return lightAt(g_places[a].mark) < lightAt(g_places[b].mark); });
    if (dark.size() > 6) dark.resize(6);
    for (size_t i = 0; i < g_places.size(); ++i) {
        Place p = g_places[i];
        const Vector3 foot = game::vec(p.mark.x, p.mark.y, p.mark.z - 0.97f);
        p.thing = put(kThing[p.kind], foot, p.heading);
        const float r = p.heading * 0.01745f, sx = std::cos(r), sy = std::sin(r);  // to its side
        p.lamp = put("prop_am_roadcone_light_02a", game::vec(foot.x + sx * 0.8f, foot.y + sy * 0.8f, foot.z), 0.f), p.lamp2 = put("prop_am_roadcone_light_02a", game::vec(foot.x - sx * 0.8f, foot.y - sy * 0.8f, foot.z), 0.f);
        made += p.thing.valid() + p.lamp.valid() + p.lamp2.valid();
        if (std::find(dark.begin(), dark.end(), i) != dark.end()) for (const float side : {2.4f, -2.4f}) {  // to one side, turned to where you stand and fight
            const Vector3 at = game::vec(foot.x + sx * side, foot.y + sy * side, foot.z);
            float z;
            if (solidBetween(foot, at, 1.0f) || solidBetween(foot, at, 2.2f) || !zplace::floor(at.x, at.y, &z) || std::fabs(z - foot.z) > 0.6f) continue;
            const Vector3 to = game::vec(foot.x - sy * 5.f, foot.y + sx * 5.f, foot.z);
            p.flood = put("prop_am_floodlight_01b", game::vec(at.x, at.y, z), faceTo(at, to));
            floods += p.flood.valid();
            break;
        }
        g_places[i].flood = p.flood, g_places[i].thing = p.thing, g_places[i].lamp = p.lamp, g_places[i].lamp2 = p.lamp2;
        coverStep(0.66f + 0.18f * float(i + 1) / float(g_places.size()));
        if (epoch != g_epoch || g_cancel) return;
    }
    util::log("survive: %zu shops, %d things made, %d floodlights at the darkest", g_places.size(), made, floods);
}
void placesGone() {
    for (Place& p : g_places) { gone(p.thing); gone(p.lamp); gone(p.lamp2); gone(p.flood); }
    g_places.clear();
}
