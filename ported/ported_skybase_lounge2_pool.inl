// The skybase: eight-ball against the guest at the table. The game's own pool is a piece of its story world, tied to its own bars and counting in its
// statistics, so it can't be begun here: this is ours, on the game's own table, balls and cue. Every ball is one of its props, put where it rolls each frame.
// The table's edges and pockets are measured from its model. Everything is in the table's own measure: x across, y along, the middle is 0, 0.
constexpr float kNoseX = 0.615f, kNoseY = 1.230f, kRollSlow = 0.20f, kRollDrag = 0.14f, kBallBounce = 0.955f, kNoseBounce = 0.76f, kHardest = 6.8f;
struct Ball { float x = 0, y = 0, vx = 0, vy = 0; bool down = false, dirty = true; float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; Object o{}; };
enum Phase { kAim, kStrike, kRolling, kThink, kDone };
struct Table {
    Ball b[16];
    Object cue{};
    bool racked = false, begun = false;
    Phase phase = kAim;
    int turn = 0, first = -1, winner = -1, said = 0;  // turn: 0 you, 1 the guest; first: the ball the white one met first
    int kind[2] = {0, 0};                             // 1 the full ones, 2 the striped
    std::vector<int> potted;
    bool fresh = true, over = false, view = false;    // fresh: nobody has broken yet
    float aim = -1.5707963f, power = 0, swing = 0, hard = 0;
    double at = 0, was = 0, noteTill = 0;
    std::string note;
} g_table;
struct Edge { float ax, ay, bx, by; };
const std::vector<Edge>& edges() {
    static const std::vector<Edge> all = [] {
        std::vector<Edge> v;
        constexpr Edge k[] = {{-0.526f, 1.230f, 0.526f, 1.230f}, {0.526f, 1.230f, 0.594f, 1.304f}, {0.614f, 0.090f, 0.614f, 1.140f}, {0.614f, 1.140f, 0.686f, 1.210f}, {0.614f, 0.090f, 0.626f, 0.078f}, {0.626f, 0.078f, 0.686f, 0.066f}};
        for (const float sx : {1.f, -1.f}) for (const float sy : {1.f, -1.f}) for (int i = 0; i < 6; ++i) if (i || sx > 0) v.push_back({k[i].ax * sx, k[i].ay * sy, k[i].bx * sx, k[i].by * sy});
        return v;
    }();
    return all;
}
constexpr Flat kHoles[6] = {{0.650f, 1.266f}, {-0.650f, 1.266f}, {0.650f, -1.266f}, {-0.650f, -1.266f}, {0.684f, 0.f}, {-0.684f, 0.f}};
int kindOf(int ball) { return ball == 0 || ball == 8 ? 0 : ball < 8 ? 1 : 2; }
int leftOf(int kind) { int n = 0; for (int i = 1; i < 16; ++i) n += kindOf(i) == kind && !g_table.b[i].down; return n; }

// ---- where a thing is, and how it is turned ----
void turned(const Object& o, const Vector3& local, const float m[3][3]) {  // m: its axes in the table's measure, as columns
    if (!o.valid() || !game::exists(o)) return;
    const float yaw = (g_yaw + kPlaces[kAtPool].yaw) * kDeg, c = std::cos(yaw), s = std::sin(yaw);
    float w[3][3];
    for (int i = 0; i < 3; ++i) w[0][i] = c * m[0][i] - s * m[1][i], w[1][i] = s * m[0][i] + c * m[1][i], w[2][i] = m[2][i];
    const float sx = std::clamp(w[2][1], -1.f, 1.f), k = game::rotIsDegrees() ? 1.f / kDeg : 1.f;  // yaw, then pitch, then roll: the game's order 2, as spin()
    const float pitch = std::asin(sx);
    float roll, turn;
    if (std::fabs(sx) < 0.9995f) roll = std::atan2(-w[2][0], w[2][2]), turn = std::atan2(-w[0][1], w[1][1]);
    else roll = 0, turn = std::atan2(w[1][0], w[0][0]);
    ENTITY::SET_ENTITY_ROTATION(o, v3(pitch * k, roll * k, turn * k), 2, TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(o, toWorld(from(kAtPool, local.x, local.y, local.z)), FALSE, FALSE, FALSE, -1.0f);
}
void showBalls() {
    for (Ball& b : g_table.b) if (std::exchange(b.dirty, false)) turned(b.o, b.down ? v3(b.x * 0.75f, b.y * 0.9f, 0.45f) : v3(b.x, b.y, kBallZ), b.m);  // one that is down lies inside the table
}
void showCue(float back) {  // behind the white ball, along the aim, its end a little up over the edge; below 0: laid down
    static constexpr float kUp = 0.105f;
    const Ball& w = g_table.b[0];
    float m[3][3];
    const float cx = std::cos(g_table.aim), cy = std::sin(g_table.aim), c = std::cos(kUp), s = std::sin(kUp);
    if (back < 0) {
        const float l[3][3] = {{1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
        return turned(g_table.cue, v3(kNoseX + 0.115f, 0.f, 0.8385f), l);  // on the wood of the long side
    }
    const float z[3] = {cx * c, cy * c, -s}, x[3] = {cy, -cx, 0};
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int i = 0; i < 3; ++i) m[i][0] = x[i], m[i][1] = y[i], m[i][2] = z[i];
    const float d = kBallR + 0.012f + back + 0.749f;
    turned(g_table.cue, v3(w.x - cx * c * d, w.y - cy * c * d, kBallZ + s * d), m);
}
bool poolReady() {
    if (!there2(kPoolTable) || !there2(kCue)) return false;
    for (int i = 0; i < 16; ++i) if (!there2(kBall0 + i)) return false;
    return true;
}
void rackUp() {
    Table t;
    t.racked = true, t.was = util::now(), t.view = g_table.view;
    t.cue = piece2(kCue);
    constexpr float kLoose = 0.0006f, kWide = 1.f + kLoose / (2 * kBallR);  // no rack is quite even: one that is hands the whole shot to its corners and stays a heap
    for (int i = 0; i < 16; ++i) {
        const Flat s = rackSpot(i), head = rackSpot(1);
        t.b[i].x = i ? s.x * kWide + (chance() - 0.5f) * kLoose : s.x, t.b[i].y = i ? head.y + (s.y - head.y) * kWide + (chance() - 0.5f) * kLoose : s.y, t.b[i].o = piece2(kBall0 + i);
    }
    g_table = t;
    showBalls();
}
// ---- how they roll ----
void into2(int i) {  // down a pocket
    Ball& b = g_table.b[i];
    b.down = b.dirty = true, b.vx = b.vy = 0;
    g_table.potted.push_back(i);
}
bool rollStep(float dt) {  // false: all lie still
    Table& t = g_table;
    bool any = false;
    for (Ball& b : t.b) {
        if (b.down) continue;
        const float v = std::hypot(b.vx, b.vy);
        if (v <= 0) continue;
        const float to = v - (kRollSlow + kRollDrag * v) * dt;
        if (to <= 0.004f) { b.vx = b.vy = 0; continue; }
        any = b.dirty = true;
        b.vx *= to / v, b.vy *= to / v;
        b.x += b.vx * dt, b.y += b.vy * dt;
        const float ax = -b.vy / to, ay = b.vx / to, a = to * dt / kBallR, c = std::cos(a), s = std::sin(a);  // it turns about the axis across its way
        for (int k = 0; k < 3; ++k) {
            const float x = b.m[0][k], y = b.m[1][k], z = b.m[2][k], d = (ax * x + ay * y) * (1 - c);
            b.m[0][k] = x * c + ay * z * s + ax * d, b.m[1][k] = y * c - ax * z * s + ay * d, b.m[2][k] = z * c + (ax * y - ay * x) * s;
        }
    }
    for (int i = 0; i < 16; ++i) for (int j = i + 1; j < 16; ++j) {
        Ball &p = t.b[i], &q = t.b[j];
        if (p.down || q.down || (!p.vx && !p.vy && !q.vx && !q.vy)) continue;
        const float dx = q.x - p.x, dy = q.y - p.y, d2 = dx * dx + dy * dy;
        if (d2 >= 4 * kBallR * kBallR || d2 < 1e-9f) continue;
        const float d = std::sqrt(d2), nx = dx / d, ny = dy / d, deep = (2 * kBallR - d) / 2, meet = (p.vx - q.vx) * nx + (p.vy - q.vy) * ny;
        p.x -= nx * deep, p.y -= ny * deep, q.x += nx * deep, q.y += ny * deep, p.dirty = q.dirty = true;
        if (meet <= 0) continue;
        if (!i && t.first < 0) t.first = j;
        const float push = meet * (1 + kBallBounce) / 2;
        p.vx -= nx * push, p.vy -= ny * push, q.vx += nx * push, q.vy += ny * push;
    }
    for (int i = 0; i < 16; ++i) {
        Ball& b = t.b[i];
        if (b.down || (!b.vx && !b.vy)) continue;
        for (const Flat& h : kHoles) if (std::hypot(b.x - h.x, b.y - h.y) < (h.y ? 0.064f : 0.058f)) { into2(i); break; }
        if (b.down) continue;
        if (std::fabs(b.x) > 0.75f || std::fabs(b.y) > 1.36f) { into2(i); continue; }  // it can only have gone out through one
        for (const Edge& e : edges()) {
            const float ex = e.bx - e.ax, ey = e.by - e.ay, k = std::clamp(((b.x - e.ax) * ex + (b.y - e.ay) * ey) / (ex * ex + ey * ey), 0.f, 1.f);
            const float dx = b.x - (e.ax + ex * k), dy = b.y - (e.ay + ey * k), d = std::hypot(dx, dy);
            if (d >= kBallR || d < 1e-5f) continue;
            const float nx = dx / d, ny = dy / d, meet = b.vx * nx + b.vy * ny;
            b.x += nx * (kBallR - d), b.y += ny * (kBallR - d);
            if (meet >= 0) continue;
            b.vx -= nx * meet * (1 + kNoseBounce), b.vy -= ny * meet * (1 + kNoseBounce);
            b.vx *= 0.985f, b.vy *= 0.985f;
        }
    }
    return any;
}
bool clearWay(float ax, float ay, float bx, float by, int not1, int not2) {  // a ball's width free between two points
    const float dx = bx - ax, dy = by - ay, l2 = std::max(1e-6f, dx * dx + dy * dy);
    for (int i = 0; i < 16; ++i) {
        const Ball& q = g_table.b[i];
        if (q.down || i == not1 || i == not2) continue;
        const float k = std::clamp(((q.x - ax) * dx + (q.y - ay) * dy) / l2, 0.f, 1.f);
        if (std::hypot(q.x - ax - dx * k, q.y - ay - dy * k) < 2 * kBallR - 0.001f) return false;
    }
    return true;
}
// ---- the rules: a plain eight-ball ----
void note(const char* s, double secs = 3.5) { g_table.note = i18n::tr(s), g_table.noteTill = util::now() + secs; }
bool mayHit(int who, int ball) {
    const Table& t = g_table;
    if (ball <= 0) return false;
    if (!t.kind[who]) return ball != 8;
    return leftOf(t.kind[who]) ? kindOf(ball) == t.kind[who] : ball == 8;
}
void whiteBack() {  // on its spot, or as near as there is room
    Ball& w = g_table.b[0];
    for (float r = 0; r < 0.6f; r += 0.04f) for (const float s : {1.f, -1.f}) if (const float x = r * s; clearWay(x, 0.615f, x + 0.0001f, 0.615f, 0, -1)) { w.x = x, w.y = 0.615f, w.vx = w.vy = 0, w.down = false, w.dirty = true; return; }
}
void judged(double now) {  // all lie still: what it was worth
    Table& t = g_table;
    const int who = t.turn, other = 1 - who;
    const bool white = t.b[0].down, eight = t.b[8].down;
    int mine = 0, before = 0;  // before: how many of yours were still there as you struck
    if (t.kind[who]) { before = leftOf(t.kind[who]); for (const int i : t.potted) before += kindOf(i) == t.kind[who], mine += kindOf(i) == t.kind[who]; }
    const bool meant = t.first > 0 && (!t.kind[who] ? t.first != 8 || t.fresh : before ? kindOf(t.first) == t.kind[who] : t.first == 8), foul = white || !meant;
    if (eight && t.fresh) t.b[8].down = false, t.b[8].x = 0, t.b[8].y = -0.615f, t.b[8].dirty = true;  // with the first shot: back on its spot
    else if (eight) {
        t.winner = t.kind[who] && !before && !foul ? who : other;
        t.over = true, t.phase = kDone, t.at = now;
        if (white) whiteBack();
        return;
    }
    if (!t.kind[who] && !foul && !t.fresh) for (const int i : t.potted) if (kindOf(i)) { t.kind[who] = kindOf(i), t.kind[other] = 3 - kindOf(i), mine = 1; note(who ? (kindOf(i) == 1 ? "You have the stripes" : "You have the solids") : kindOf(i) == 1 ? "You have the solids" : "You have the stripes"); break; }
    if (t.fresh && !foul) for (const int i : t.potted) mine += kindOf(i) != 0;
    if (white) whiteBack();
    if (foul) note(who ? "Foul. Your turn" : "Foul. The other one plays");
    if (foul || !mine) t.turn = other;
    t.fresh = false, t.potted.clear(), t.first = -1, t.power = t.swing = 0;
    t.phase = t.turn ? kThink : kAim, t.at = now;
    if (!t.turn) {  // to the nearest one you may hit, as a start
        float d = 9;
        for (int i = 1; i < 16; ++i) if (!t.b[i].down && mayHit(0, i)) if (const float is = std::hypot(t.b[i].x - t.b[0].x, t.b[i].y - t.b[0].y); is < d) d = is, t.aim = std::atan2(t.b[i].y - t.b[0].y, t.b[i].x - t.b[0].x);
    }
}
void think() {  // the guest looks for the easiest ball, and misses a little now and then
    Table& t = g_table;
    const Ball& w = t.b[0];
    float best = -1, aim = t.aim, hard = 2.6f;
    if (t.fresh) aim = std::atan2(t.b[1].y - w.y, t.b[1].x - w.x), hard = 6.2f, best = 1;
    else for (int i = 1; i < 16; ++i) if (!t.b[i].down && mayHit(1, i)) for (int h = 0; h < 6; ++h) {
        const float px = kHoles[h].x * (h < 4 ? 0.95f : 0.94f), py = kHoles[h].y * 0.975f, dx = px - t.b[i].x, dy = py - t.b[i].y, d = std::hypot(dx, dy);
        if (d < 0.01f || (h > 3 && std::fabs(dx) / d < 0.62f)) continue;
        const float gx = t.b[i].x - dx / d * 2 * kBallR, gy = t.b[i].y - dy / d * 2 * kBallR, ax = gx - w.x, ay = gy - w.y, a = std::hypot(ax, ay);
        if (a < 0.01f || std::fabs(gx) > kNoseX - kBallR || std::fabs(gy) > kNoseY - kBallR) continue;
        const float straight = (ax * dx + ay * dy) / (a * d);
        if (straight < 0.22f || !clearWay(w.x, w.y, gx, gy, 0, i) || !clearWay(t.b[i].x, t.b[i].y, px, py, i, 0)) continue;
        const float good = straight * straight / (0.35f + a + d);
        if (good > best) best = good, aim = std::atan2(ay, ax), hard = std::clamp((1.15f + 1.15f * d) / straight + 0.55f * a, 1.1f, 5.0f);
    }
    if (best < 0) {  // nothing goes in: at least one of its own
        float d = 9;
        for (int i = 1; i < 16; ++i) if (!t.b[i].down && mayHit(1, i)) {
            const float is = std::hypot(t.b[i].x - w.x, t.b[i].y - w.y) + (clearWay(w.x, w.y, t.b[i].x, t.b[i].y, 0, i) ? 0.f : 4.f);
            if (is < d) d = is, aim = std::atan2(t.b[i].y - w.y, t.b[i].x - w.x);
        }
    }
    t.aim = aim + (chance() + chance() + chance() - 1.5f) * 0.016f, t.hard = hard;
}
void strike(double now) {
    Table& t = g_table;
    t.b[0].vx = std::cos(t.aim) * t.hard, t.b[0].vy = std::sin(t.aim) * t.hard;
    t.first = -1, t.potted.clear(), t.phase = kRolling, t.at = now, t.begun = true;
}
// ---- what you see ----
void aimLine() {  // where the white ball goes, where it stops against another, and where that one goes
    const Table& t = g_table;
    const Ball& w = t.b[0];
    const float dx = std::cos(t.aim), dy = std::sin(t.aim), lx = kNoseX - kBallR, ly = kNoseY - kBallR;
    float far_ = 9;
    int hit = -1;
    if (dx) far_ = std::min(far_, ((dx > 0 ? lx : -lx) - w.x) / dx);
    if (dy) far_ = std::min(far_, ((dy > 0 ? ly : -ly) - w.y) / dy);
    for (int i = 1; i < 16; ++i) {
        if (t.b[i].down) continue;
        const float x = t.b[i].x - w.x, y = t.b[i].y - w.y, along = x * dx + y * dy, off_ = std::fabs(x * dy - y * dx);
        if (along <= 0 || off_ >= 2 * kBallR) continue;
        if (const float d = along - std::sqrt(4 * kBallR * kBallR - off_ * off_); d < far_) far_ = std::max(0.f, d), hit = i;
    }
    const auto dot = [](float x, float y, float r, uint32_t c) { float sx, sy; if (game::worldToScreen(toWorld(from(kAtPool, x, y, kBallZ)), &sx, &sy)) ui::nocatDot(sx, sy, r / 1080.f, c); };
    const uint32_t c = hit < 0 || mayHit(0, hit) || t.fresh ? 0xF2F2F0D0u : 0xE4572ED0u;
    for (float d = kBallR + 0.03f; d < far_; d += 0.045f) dot(w.x + dx * d, w.y + dy * d, 1.8f, c);
    const float gx = w.x + dx * far_, gy = w.y + dy * far_;
    for (int i = 0; i < 20; ++i) dot(gx + kBallR * std::cos(float(i) * 0.314159f), gy + kBallR * std::sin(float(i) * 0.314159f), 1.5f, c);
    if (hit < 0) return;
    const float nx = (t.b[hit].x - gx) / (2 * kBallR), ny = (t.b[hit].y - gy) / (2 * kBallR);
    for (float d = kBallR + 0.03f; d < 0.30f; d += 0.03f) dot(t.b[hit].x + nx * d, t.b[hit].y + ny * d, 1.8f, c);
}
void poolLook(float dt) {
    const Table& t = g_table;
    const Ball& w = t.b[0];
    const bool behind = !t.view && (t.phase == kAim || t.phase == kStrike) && !t.turn && !w.down;
    const float dx = std::cos(t.aim), dy = std::sin(t.aim), glide = 1.f - std::exp(-dt * (behind ? 9.f : 4.f));
    if (behind) g_l2cam.look(from(kAtPool, w.x - dx * 0.98f, w.y - dy * 0.98f, kBallZ + 0.46f), from(kAtPool, w.x + dx * 0.55f, w.y + dy * 0.55f, kBallZ), 48.f, glide);
    else g_l2cam.look(from(kAtPool, -1.80f, 0.f, 2.42f), from(kAtPool, 0.02f, 0.f, 0.70f), 52.f, glide);  // from the long side, under the lamp
}
void poolBegin(double now) {
    if (!g_table.racked || g_table.over) rackUp();
    for (int i = 0; i < 16; ++i) g_table.b[i].o = piece2(kBall0 + i), g_table.b[i].dirty = true;
    g_table.cue = piece2(kCue), g_table.was = now;
    if (g_table.phase == kStrike) g_table.phase = kAim;
    canAway();
    g_l2 = {kPool, now};
    const Ped me = game::me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, toWorld(from(kAtPool, kPoolYou[0], kPoolYou[1], kPoolYou[2])), FALSE, FALSE, FALSE, -1.0f);  // out of the picture, in the moment it changes
    ENTITY::SET_ENTITY_HEADING(me, facing(kPlaces[kAtPool].yaw + kPoolYou[3]));
    ENTITY::SET_ENTITY_VELOCITY(me, Vector3{});
    holdYou(true);
}
void poolEnd() {
    Table& t = g_table;
    if (t.phase == kRolling) for (int n = 0; n < 40000 && rollStep(1.f / 500.f); ++n) {}  // to where they would have come
    if (t.phase == kRolling) judged(util::now());
    t.swing = t.power = 0;
    showCue(-1), showBalls();
}
void poolTick(double now) {
    Table& t = g_table;
    const float dt = float(std::clamp(now - std::exchange(t.was, now), 0.0, 0.05));
    const Press p = pressed();
    if (p.view) t.view = !t.view;
    if (p.back && !(t.phase == kAim && t.swing > 0)) return loungeEnd();
    switch (t.phase) {
        case kAim: {
            if (!t.swing) t.aim -= p.x * std::fabs(p.x) * (p.fine ? 0.10f : 1.15f) * dt;
            if (p.back) t.swing = t.power = 0;  // not this one
            else if (!t.swing) { if (p.ok) t.swing = 0.0001f; }
            else if (p.okHeld) t.swing += dt / 1.15f, t.power = 1.f - std::fabs(std::fmod(t.swing, 2.f) - 1.f);
            else t.hard = 0.45f + (kHardest - 0.45f) * t.power * t.power, t.phase = kStrike, t.at = now;
            showCue(0.02f + 0.26f * t.power);
            break;
        }
        case kThink:
            if (now - t.at < 1.0) break;
            if (!t.said) think(), t.said = 1;
            t.power = std::min(1.f, float(now - t.at - 1.0) / 1.1f) * (0.3f + 0.7f * t.hard / kHardest);
            showCue(0.02f + 0.26f * t.power);
            if (now - t.at > 2.3) t.phase = kStrike, t.at = now, t.said = 0;
            break;
        case kStrike: {
            const float k = float(now - t.at) / 0.09f;
            showCue(std::max(0.f, (0.02f + 0.26f * t.power) * (1.f - k)));
            if (k >= 1.f) strike(now), t.swing = 0;
            break;
        }
        case kRolling: {
            const int n = std::max(1, int(dt * 900.f + 0.999f));
            bool any = false;
            for (int i = 0; i < n; ++i) any = rollStep(dt / float(n));
            if (now - t.at > 0.35) showCue(-1);
            if (!any && now - t.at > 0.5) judged(now);
            break;
        }
        case kDone:
            showCue(-1);
            if (p.ok && now - t.at > 0.6) rackUp();
            break;
    }
    showBalls();
    poolLook(dt);
    if (ui::hidden()) return;
    const float k = big(), size = 20.f * k;
    if (t.phase == kAim && !t.turn) aimLine();
    const std::string who = t.over ? i18n::tr(t.winner ? "You lost" : "You won") : now < t.noteTill ? t.note : t.turn ? std::string(kGuestRows[kShark].who) : i18n::tr("Your turn");
    std::string more;
    if (!t.over && t.kind[0]) more = leftOf(t.kind[0]) ? util::fmt("%s: %d", i18n::tr(t.kind[0] == 1 ? "Solids left" : "Stripes left").c_str(), leftOf(t.kind[0])) : i18n::tr("Now the eight");
    tell(2, who, 0.5f, 0.070f, 34.f * k, 0xF2F2F0FFu, 1);
    if (!more.empty()) tell(1, more, 0.5f, 0.070f + 32.f * k / 1080.f, size, 0xF2F2F0FFu, 1);
    if (t.phase == kAim && t.swing > 0) {
        const float w = pxOf(300.f * k), y = 0.905f, h = 8.f * k / 1080.f;
        ui::rect(0.5f - w / 2, y, w, h, 0x10131AB0u), ui::rect(0.5f - w / 2, y, w * t.power, h, t.power > 0.85f ? 0xE4572EFFu : 0xF2F2F0FFu);
        return hints({{kOkBit, "Space", "Let go to shoot"}, {kBackBit, "Q", "Not yet"}}, 0.955f, size);
    }
    if (t.phase == kDone) hints({{kOkBit, "Space", "Play again"}, {kBackBit, "Q", "Leave the table"}}, 0.955f, size);
    else if (t.phase == kAim) hints({{0, "A / D", "Aim"}, {ui::kPadLT, "Shift", "Fine"}, {kOkBit, "Space", "Hold for power"}, {kViewBit, "V", "View"}, {kBackBit, "Q", "Leave the table"}}, 0.955f, size);
    else hints({{kBackBit, "Q", "Leave the table"}}, 0.955f, size);
}
