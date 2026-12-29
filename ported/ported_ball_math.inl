// Rolling Ball, the sums: GTAmari's mod/core/*.lua (vec, roll, size, stick, camera, goal, knock, map), StackOwOFlow, a68d692 (MIT).
// Angles are radians. Euler order is the game's rotation order 2: R = Rz * Rx * Ry.
constexpr double kPi = 3.14159265358979323846;
struct V { double x = 0, y = 0, z = 0; };
struct M { double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; };
struct D { V lo, hi; };  // a box in the thing's own frame
V operator+(const V& a, const V& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V operator-(const V& a, const V& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V operator*(const V& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot(const V& a, const V& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(const V& a) { return std::sqrt(dot(a, a)); }
double dist(const V& a, const V& b) { return len(a - b); }
double flat(const V& a, const V& b) { return std::hypot(a.x - b.x, a.y - b.y); }
V forward(double heading) { return {-std::sin(heading), std::cos(heading), 0}; }
double wrap(double a) { a = std::fmod(a + kPi, 2 * kPi); return (a < 0 ? a + 2 * kPi : a) - kPi; }
M mul(const M& a, const M& b) {
    M r;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
    return r;
}
M turned(const M& a) { M r; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[j][i]; return r; }  // the other way round
V apply(const M& a, const V& v) {
    return {a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z, a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z, a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z};
}
M axisAngle(const V& u, double angle) {
    const double c = std::cos(angle), s = std::sin(angle), t = 1 - c;
    return {{{t * u.x * u.x + c, t * u.x * u.y - s * u.z, t * u.x * u.z + s * u.y}, {t * u.x * u.y + s * u.z, t * u.y * u.y + c, t * u.y * u.z - s * u.x}, {t * u.x * u.z - s * u.y, t * u.y * u.z + s * u.x, t * u.z * u.z + c}}};
}
M fromEuler(const V& r) {
    const double cx = std::cos(r.x), sx = std::sin(r.x), cy = std::cos(r.y), sy = std::sin(r.y), cz = std::cos(r.z), sz = std::sin(r.z);
    return {{{cz * cy - sz * sx * sy, -sz * cx, cz * sy + sz * sx * cy}, {sz * cy + cz * sx * sy, cz * cx, sz * sy - cz * sx * cy}, {-cx * sy, sx, cx * cy}}};
}
V toEuler(const M& a) {
    const double s = std::clamp(a.m[2][1], -1.0, 1.0);
    if (std::fabs(s) > 0.99999999) return {s > 0 ? kPi / 2 : -kPi / 2, 0, std::atan2(a.m[1][0], a.m[0][0])};
    return {std::asin(s), std::atan2(-a.m[2][0], a.m[2][2]), std::atan2(-a.m[0][1], a.m[1][1])};
}
M squared(const M& q) {  // many small turns add rounding errors
    V a{q.m[0][0], q.m[0][1], q.m[0][2]}, b{q.m[1][0], q.m[1][1], q.m[1][2]};
    a = a * (1 / len(a));
    b = b + a * -dot(a, b);
    b = b * (1 / len(b));
    return {{{a.x, a.y, a.z}, {b.x, b.y, b.z}, {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}}};
}

// ---- rolling ----
constexpr double kGap = 0.55;            // m between your middle and the ball's surface
constexpr double kPace = 4.5;            // m/s, plus 1 for each m of radius
double swing(double a, double heading, double radius, double dt) { const double most = 9.0 / (radius + kGap) * dt; return wrap(a + std::clamp(wrap(heading - a), -most, most)); }
V beside(const V& player, double a, double radius) { return player + forward(a) * (radius + kGap); }
double steer(double a, double heading, double dt, double* off) { const double most = 3.6 * dt, d = wrap(heading - a); *off = std::fabs(d); return wrap(a + std::clamp(d, -most, most)); }
double paced(double now, double much, bool sprint, double radius, double off, double dt) {
    const double want = std::min(14.0, kPace + radius) * much * (sprint ? 1.6 : 1.0) * std::max(0.15, std::cos(off));
    return want + (now - want) * std::exp(-5.0 * dt);
}
struct Hit { V normal; double room; };  // room: how far the ball's surface is from the wall
V slide(const V& move, const std::vector<Hit>& hits, double most) {  // the move without the part that goes into walls
    V m{move.x, move.y, 0};
    for (int twice = 0; twice < 2; ++twice)  // in a corner the second wall can push back into the first
        for (const Hit& h : hits) {
            V n{h.normal.x, h.normal.y, 0};
            const double l = len(n);
            if (l <= 0.3) continue;
            n = n * (1 / l);
            const double into = -dot(m, n) - (most > 0 ? std::max(h.room, -most) : h.room);
            if (into > 0) m = m + n * into;
        }
    return m;
}
M spin(const M& rot, const V& move, double radius) {
    const double d = std::hypot(move.x, move.y);
    if (d < 1e-6) return rot;
    return squared(mul(axisAngle({-move.y / d, move.x / d, 0}, d / radius), rot));  // the top goes the way the ball goes
}
double climb(double radius) { return radius * 0.35 + 0.2; }  // a rise up to here is climbed; more is a wall
double follow(double z, double want, double dt) { return z + std::clamp(want - z, -6.0 * dt, 6.0 * dt); }
constexpr double kDived = 1.0;  // m under the surface: you're diving, and the ball comes down with you
bool pushBack(const V& p, const V& ball, double radius, V* to) {  // where you must stand so the ball isn't on top of you
    const V d{p.x - ball.x, p.y - ball.y, 0};
    const double l = len(d), want = radius + kGap * 0.6;
    if (l >= want - 0.2 || l < 1e-4) return false;
    *to = {ball.x + d.x / l * want, ball.y + d.y / l * want, p.z};
    return true;
}

// ---- sizes ----
V sides(const D& d) { return d.hi - d.lo; }
double longest(const D& d) { const V s = sides(d); return std::max({s.x, s.y, s.z}); }
double thinnest(const D& d) { const V s = sides(d); return std::min({s.x, s.y, s.z}); }
double volume(const D& d) { const V s = sides(d); return s.x * s.y * s.z; }
double bulk(const D& d) { return std::cbrt(std::max(0.0, volume(d))); }  // the side of a cube as big, so a thin sign counts as small
double sizeOf(const D& d) { return bulk(d) / 2; }
bool sane(const D& d) { const V s = sides(d); return s.x > 0 && s.y > 0 && s.z > 0 && s.x < 150 && s.y < 150 && s.z < 150; }
bool sticks(const D& d, double radius) { return bulk(d) <= radius * 2 * 0.75; }
bool speck(const D& d, double radius, double slow) {  // next to a big ball nobody would see it: it counts, but isn't shown. slow: 0 to 1, how slow the game is
    if (radius < 3) return false;
    return longest(d) < radius * std::min(1.0, (radius - 2) / 10) * (0.2 + 0.2 * slow);
}
double slowness(double slow, double frame, double dt) { return frame > 30 ? std::min(1.0, slow + dt) : frame < 24 ? std::max(0.0, slow - dt / 4) : slow; }
constexpr double kCoreLeast = 0.75;
double coreFor(double radius, double average) { return std::max(radius * 0.88, std::min(radius, average)); }
double grow(double radius, const D& d, double share, double* more) {  // the ball's volume plus a share of the thing's box, at most 15% more
    const double add = std::min(share * volume(d) * 3 / (4 * kPi), 0.15 * radius * radius * radius);
    if (more) *more = add;
    return std::cbrt(radius * radius * radius + add);
}
double shrink(double radius, double more) { return std::cbrt(std::max(0.0, radius * radius * radius - more)); }
std::string sizeText(double radius) { const int mm = int(radius * 2000 + 0.5); return mm < 1000 ? util::fmt("%d cm", mm / 10) : util::fmt("%d.%02d m", mm / 1000, mm % 1000 / 10); }

// ---- where a thing sits on the ball, in the ball's own frame ----
constexpr double kSink = 0.3;  // the share of its shortest side that goes under the surface
void place(const V& ball, const M& ballRot, double radius, const V& pos, const V& rot, const D& d, V* off, V* offRot) {
    const M back = turned(ballRot), own = fromEuler(rot);
    const V mid = (d.lo + d.hi) * 0.5;
    V away = pos + apply(own, mid) - ball;
    double l = len(away);
    if (l < 1e-3) { away = {0, 0, 1}; l = 1; }
    const double at = std::min(l, radius + thinnest(d) * (0.5 - kSink));  // never further out than it was
    const M rel = mul(back, own);
    *off = apply(back, away) * (at / l) - apply(rel, mid);
    *offRot = toEuler(rel);
}
double lift(V* off, const V& rot, const D& d, double core) {  // the ball itself is drawn with radius core: on it, not in it. Gives how far out its middle is
    const V mid = *off + apply(fromEuler(rot), (d.lo + d.hi) * 0.5);
    const double l = len(mid), least = core + thinnest(d) * (0.5 - kSink);
    if (l < 1e-3) return l;
    const double to = std::max(least, std::min(l, least + core * 0.12));
    *off = *off + mid * (to / l - 1);
    return to;
}
bool touches(const V& ball, double radius, const V& pos, const V& rot, const D& d) {
    const V c = apply(turned(fromEuler(rot)), ball - pos);
    const V near_{std::clamp(c.x, d.lo.x, d.hi.x), std::clamp(c.y, d.lo.y, d.hi.y), std::clamp(c.z, d.lo.z, d.hi.z)};
    return dist(c, near_) <= radius + 0.05;
}
bool inBox(const V& at, const V& pos, const V& rot, const D& d, double pad) {
    const V c = apply(turned(fromEuler(rot)), at - pos);
    return c.x > d.lo.x - pad && c.x < d.hi.x + pad && c.y > d.lo.y - pad && c.y < d.hi.y + pad && c.z > d.lo.z - pad && c.z < d.hi.z + pad;
}

// ---- the camera ----
double ease(double a, double want, double dt, double rate = 3.0) { return want + (a - want) * std::exp(-rate * dt); }
double camDistance(double radius) { return 3.2 + 3.0 * radius; }
V camLook(const V& rot) { return apply(fromEuler(rot), {0, 1, 0}); }
V camTilt(V rot, double by) { if (by > 0) rot.x = std::min(rot.x, std::max(-1.35, rot.x - by)); return rot; }

// ---- goals: a size to reach before the clock runs out, then the next one with more time ----
struct Level { double size; int time; };
constexpr Level kLevels[] = {{2, 240}, {4, 240}, {7, 300}, {12, 600}, {20, 900}, {40, 1200}};
constexpr int kLevelCount = int(sizeof kLevels / sizeof kLevels[0]);
struct Goal { int level = 0; double left = kLevels[0].time; };
double target(const Goal& g) { return g.level < kLevelCount ? kLevels[g.level].size / 2 : 0; }  // the radius; 0 after the last
int goalStep(Goal* g, double radius, double dt) {  // 1 reached, -1 out of time, 0 neither
    const double want = target(*g);
    if (want <= 0) return 0;
    g->left = std::max(0.0, g->left - dt);
    if (radius >= want) { if (++g->level < kLevelCount) g->left += kLevels[g->level].time; return 1; }
    return g->left <= 0 ? -1 : 0;
}
std::string clockText(double left) { const int s = int(std::ceil(left)); return util::fmt("%d:%02d", s / 60, s % 60); }

// ---- hard hits: how many things that costs, and where they fly ----
double impact(const V& vel, const V& away) { const double l = len(away); return l < 1e-6 ? 0 : std::max(0.0, -dot(vel, away) / l); }
int lost(double speed, int have) { return speed <= 5 || !have ? 0 : std::max(1, int(have * std::min(0.15, (speed - 5) * 0.05) + 0.5)); }
V wayOut(const V& away, int i) { const double turn = 0.8 + 0.2 * (i / 2 % 3); return forward(std::atan2(-away.x, away.y) + (i % 2 ? -turn : turn)); }

// ---- the fixed parts of the map ----
constexpr double kMapLongest = 400, kMapGrowth = 0.1;
constexpr uint32_t kMapRow = 30;  // a longer row of the same piece is left alone: every one of them needs a copy
struct Piece {
    uint64_t e = 0, key = 0;      // the game's entity, the model
    uint32_t i = 0, n = 1;        // which one of its row, and how many the row has
    V pos, rot;
    D d;
    Entity copy;                  // its stand-in, for a row that was split
    bool hasCopy = false;
    M back;                       // the world as it sees it
    V mid;                        // its box's middle in the world, and how far its corners are from there
    double wide = 0;
    std::pair<uint64_t, uint32_t> id() const { return {e, i}; }
};
bool holds(const Piece& p, const V& at) {  // is that in its space? There the game still has an invisible wall when it is gone
    const V o = at - p.mid;
    if (dot(o, o) > (p.wide + 0.5) * (p.wide + 0.5)) return false;
    const V c = apply(p.back, at - p.pos);
    return c.x > p.d.lo.x - 0.25 && c.x < p.d.hi.x + 0.25 && c.y > p.d.lo.y - 0.25 && c.y < p.d.hi.y + 0.25 && c.z > p.d.lo.z - 0.25 && c.z < p.d.hi.z + 0.25;
}
bool pieceFits(const Piece& p, double radius, double feet, bool sea, double seaTop, double seaBed) {  // small enough, and nothing you stand on
    if (p.n > kMapRow) return false;
    const V s = sides(p.d);
    if (s.x <= 0 || s.y <= 0 || s.z <= 0 || longest(p.d) > kMapLongest) return false;
    if (bulk(p.d) > radius * 2 * 1.5 || longest(p.d) > radius * 2 * 7) return false;
    const M r = fromEuler(p.rot);
    const V mid = p.pos + apply(r, (p.d.lo + p.d.hi) * 0.5);
    const double half = (std::fabs(r.m[2][0]) * s.x + std::fabs(r.m[2][1]) * s.y + std::fabs(r.m[2][2]) * s.z) / 2, low = std::min(s.x, s.y);
    if (sea && mid.z + half < seaTop) feet = seaBed;
    const double rise = mid.z + half - feet;
    if (rise < 0.3) return false;
    const bool slab = half * 2 < low * 0.22;
    if (mid.z - half > feet + 0.5) return !slab || low < 12;  // a slab overhead: a roof or an awning, not a street
    return rise >= low * 0.15 && !slab;
}
double reachOf(const D& d, const V& off, const V& rot) {  // how far from the ball's middle it sticks out
    const M r = fromEuler(rot);
    double far_ = 0;
    for (int i = 0; i < 8; ++i) far_ = std::max(far_, len(off + apply(r, {i & 1 ? d.hi.x : d.lo.x, i & 2 ? d.hi.y : d.lo.y, i & 4 ? d.hi.z : d.lo.z})));
    return far_;
}
