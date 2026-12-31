// The skybase: the game console. You sit down on the sofa, the picture goes to the TV, and what is played is drawn exactly on its screen. The game's own arcade
// machines can't be used for it: each runs as a story script of its own in a world of its own. So these four are ours, their names and looks too:
//   Tide Breaker     a ball, a board and a wall of bricks; every wall a little faster
//   Night Causeway   four lanes, the traffic comes at you, lamps to collect
//   Gator Tail       an alligator that grows with every fish
//   Dockside Rally   two bats and a ball, first to seven, against Cal: his bat is moved by this file, he sits beside you with the second pad
// The best results last until you leave. Everything is flat: rectangles and dots in one picture of 320 by 180.
struct Screen { float x = 0, y = 0, w = 1, h = 1; } g_tv;  // where the TV's screen is on yours
void tvRect(float x, float y, float w, float h, uint32_t c) { ui::rect(g_tv.x + x / 320.f * g_tv.w, g_tv.y + y / 180.f * g_tv.h, w / 320.f * g_tv.w, h / 180.f * g_tv.h, c); }
void tvDot(float x, float y, float r, uint32_t c) { ui::nocatDot(g_tv.x + x / 320.f * g_tv.w, g_tv.y + y / 180.f * g_tv.h, r / 180.f * g_tv.h, c); }
void tvWord(const std::string& s, float x, float y, float size, uint32_t c, int align = 0, int face = 2) { ui::nocatFace(face, s, g_tv.x + x / 320.f * g_tv.w, g_tv.y + y / 180.f * g_tv.h, size / 180.f * g_tv.h, c, align); }
float chance() { static std::mt19937 s_r{std::random_device{}()}; return std::uniform_real_distribution<float>(0.f, 1.f)(s_r); }
constexpr uint32_t kInkTv = 0x10131AFFu, kPaper = 0xF1EBDCFFu;

bool calHere() { const Ped& p = g_guests[kCal].p; return p.valid() && game::exists(p); }
struct Tide {
    static constexpr int kCols = 10, kRows = 5;
    float board = 160, bx = 160, by = 150, vx = 0, vy = 0;
    int left[kRows][kCols] = {}, bricks = 0, lives = 3, wall = 0, points = 0;
    bool held = true;
    void build() { bricks = 0; for (int r = 0; r < kRows; ++r) for (int c = 0; c < kCols; ++c) left[r][c] = r == 0 && wall > 1 ? 2 : 1, ++bricks; held = true; }
    void begin() { *this = Tide{}; build(); }
    bool step(const Press& p, float dt) {  // false: over
        board = std::clamp(board + p.x * 230.f * dt, 24.f, 296.f);
        if (held) { bx = board, by = 158; if (p.ok) held = false, vx = (chance() - 0.5f) * 70.f, vy = -(105.f + 14.f * float(std::min(wall, 7))); return true; }
        const int n = 1 + int(std::hypot(vx, vy) * dt / 2.f);
        for (int i = 0; i < n; ++i) {
            const float d = dt / float(n);
            bx += vx * d, by += vy * d;
            if (bx < 4 && vx < 0) vx = -vx;
            if (bx > 316 && vx > 0) vx = -vx;
            if (by < 18 && vy < 0) vy = -vy;
            if (vy > 0 && by > 161 && by < 168 && std::fabs(bx - board) < 25) {
                const float v = std::hypot(vx, vy), a = std::clamp((bx - board) / 25.f, -1.f, 1.f) * 1.05f;
                vx = v * std::sin(a), vy = -v * std::cos(a);
            }
            const int c = int((bx - 10) / 30.f), r = int((by - 28) / 10.f);
            if (by >= 28 && bx >= 10 && r < kRows && c < kCols && left[r][c]) {
                const float ox = bx - (10 + 30 * float(c) + 15), oy = by - (28 + 10 * float(r) + 5);
                if (std::fabs(ox) / 15.f > std::fabs(oy) / 5.f) vx = std::copysign(std::fabs(vx), ox); else vy = std::copysign(std::fabs(vy), oy);
                points += 10 * (kRows - r);
                if (!--left[r][c] && !--bricks) { ++wall, points += 200, build(); return true; }
            }
            if (by > 184) { held = true; return --lives > 0; }
        }
        return true;
    }
    void draw() const {
        tvRect(0, 0, 320, 180, 0x0E2A38FFu);
        for (int i = 0; i < 6; ++i) tvRect(0, 172 + float(i % 2) * 3, 320, 1.2f, 0x1D4A5CFFu);
        static const uint32_t k[kRows] = {0xE4572EFFu, 0xF2A541FFu, 0xF1EBDCFFu, 0x4FB0A5FFu, 0x2C7DA0FFu};
        for (int r = 0; r < kRows; ++r) for (int c = 0; c < kCols; ++c) if (left[r][c]) {
            tvRect(11 + 30 * float(c), 29 + 10 * float(r), 28, 8, k[r]);
            if (left[r][c] > 1) tvRect(13 + 30 * float(c), 32.2f + 10 * float(r), 24, 1.6f, 0x0E2A38FFu);
        }
        tvRect(board - 22, 164, 44, 4.5f, kPaper);
        tvDot(bx, by, 3.2f, 0xF2A541FFu);
        for (int i = 0; i < lives; ++i) tvDot(300 - 9 * float(i), 11, 2.6f, 0xF2A541FFu);
    }
} g_tide;
struct Causeway {
    struct Thing { float lane, y; int kind; };  // 0 a car, 1 a van, 2 a lamp
    std::vector<Thing> things;
    float lane = 1, at = 1, far_ = 0, next = 0, line = 0, speed = 90;
    int points = 0;
    void begin() { *this = Causeway{}; }
    static float laneX(float l) { return 88 + 48 * l; }
    bool step(const Press& p, float dt) {
        if (p.left) lane = std::max(0.f, lane - 1);
        if (p.right) lane = std::min(3.f, lane + 1);
        at += std::clamp(lane - at, -9.f * dt, 9.f * dt);
        speed = std::min(260.f, speed + 3.2f * dt);
        const float d = speed * (p.y > 0.55f ? 1.25f : p.y < -0.55f ? 0.75f : 1.f) * dt;
        far_ += d, line = std::fmod(line + d, 40.f), next -= d;
        if (next <= 0) {
            const int free_ = int(chance() * 3.999f);
            for (int l = 0; l < 4; ++l) if (l != free_ && chance() < 0.42f + speed * 0.0008f) things.push_back({float(l), -30.f - chance() * 22.f, chance() < 0.25f ? 1 : 0});
            if (chance() < 0.65f) things.push_back({float(free_), -34.f, 2});
            next = 78.f + chance() * 30.f + speed * 0.12f;
        }
        for (size_t i = 0; i < things.size();) {
            Thing& t = things[i];
            t.y += t.kind == 2 ? d : d * 0.72f;
            const float half = t.kind == 1 ? 15.f : 11.f;
            const bool hit = std::fabs(laneX(t.lane) - laneX(at)) < (t.kind == 2 ? 20.f : 17.f) && std::fabs(t.y - 148.f) < (t.kind == 2 ? 14.f : half + 10.f);
            if (hit && t.kind != 2) return false;
            if (hit) points += 50;
            if (hit || t.y > 205) { things.erase(things.begin() + long(i)); continue; }
            ++i;
        }
        return true;
    }
    int score() const { return points + int(far_ / 10.f); }
    static void car(float x, float y, float half, uint32_t c, bool mine) {
        tvRect(x - 9, y - half, 18, 2 * half, c);
        tvRect(x - 7, y + (mine ? -half * 0.35f : half * 0.05f), 14, half * 0.42f, kInkTv);
        for (const float s : {-1.f, 1.f}) tvRect(x + s * 6 - 1.8f, mine ? y + half - 2 : y - half, 3.6f, 2, 0xE4572EFFu), tvRect(x + s * 6 - 1.8f, mine ? y - half : y + half - 2, 3.6f, 2, 0xF7E7A1FFu);
    }
    void draw() const {
        tvRect(0, 0, 320, 180, 0x12384AFFu);
        tvRect(60, 0, 200, 180, 0x23262EFFu), tvRect(58, 0, 3, 180, kPaper), tvRect(259, 0, 3, 180, kPaper);
        for (int l = 1; l < 4; ++l) for (float y = line - 40; y < 180; y += 40) tvRect(63 + 48 * float(l), std::max(0.f, y), 2, std::min(16.f, 180 - y) + std::min(0.f, y), 0x5A5F6BFFu);
        for (float y = std::fmod(far_, 90.f) - 45; y < 190; y += 90) for (const float x : {40.f, 280.f}) if (y > 4 && y < 176) tvRect(x - 1, y - 4, 2, 8, 0x1D5068FFu), tvDot(x, y - 5, 3, 0xF2A541FFu);
        for (const Thing& t : things) if (t.y > -15 && t.y < 196) t.kind == 2 ? tvDot(laneX(t.lane), std::min(t.y, 175.f), 5, 0xF7C948FFu) : car(laneX(t.lane), std::min(t.y, 165.f), t.kind == 1 ? 15.f : 11.f, t.kind == 1 ? 0x8A93A5FFu : 0x4FB0A5FFu, false);
        car(laneX(at), 148, 12, 0xE4572EFFu, true);
    }
} g_causeway;
struct Gator {
    static constexpr int kW = 20, kH = 10;
    std::vector<std::pair<int, int>> body;
    int dx = 1, dy = 0, nx = 1, ny = 0, fx = 14, fy = 5, eaten = 0;
    float wait = 0;
    void begin() { *this = Gator{}; body = {{6, 5}, {5, 5}, {4, 5}}; }
    bool on(int x, int y) const { return std::find(body.begin(), body.end(), std::pair<int, int>(x, y)) != body.end(); }
    bool step(const Press& p, float dt) {
        if ((p.left || p.right) && !dx) nx = p.left ? -1 : 1, ny = 0;
        else if ((p.up || p.down) && !dy) nx = 0, ny = p.up ? -1 : 1;
        if ((wait += dt) < std::max(0.075f, 0.170f - 0.004f * float(eaten))) return true;
        wait = 0, dx = nx, dy = ny;
        const int x = body[0].first + dx, y = body[0].second + dy;
        const bool ate = x == fx && y == fy;
        const auto tail = body.back();
        if (!ate) body.pop_back();
        if (x < 0 || y < 0 || x >= kW || y >= kH || on(x, y)) { if (!ate) body.push_back(tail); return false; }
        body.insert(body.begin(), {x, y});
        if (ate) { ++eaten; if (int(body.size()) >= kW * kH - 4) return false; do fx = int(chance() * float(kW - 0.01f)), fy = int(chance() * float(kH - 0.01f)); while (on(fx, fy)); }
        return true;
    }
    void draw() const {
        constexpr float s = 15, ox = 10, oy = 20;
        tvRect(0, 0, 320, 180, 0x2B3A2EFFu), tvRect(ox, oy, s * kW, s * kH, 0x55744AFFu);
        for (int i = 0; i < 14; ++i) tvRect(ox + 8 + float((i * 67) % 280), oy + 6 + float((i * 41) % 138), 6, 1.2f, 0x64865AFFu);
        const float X = ox + (float(fx) + 0.5f) * s, Y = oy + (float(fy) + 0.5f) * s;
        tvDot(X - 1, Y, 4.6f, 0xF2A541FFu), tvRect(X + 2.6f, Y - 3.2f, 3, 6.4f, 0xF2A541FFu);
        for (size_t i = body.size(); i-- > 0;) {
            const float x = ox + float(body[i].first) * s, y = oy + float(body[i].second) * s;
            tvRect(x + 0.8f, y + 0.8f, s - 1.6f, s - 1.6f, i ? (i % 2 ? 0x1F3D2BFFu : 0x28503AFFu) : 0x16301FFFu);
            if (!i) for (const float e : {-1.f, 1.f}) tvDot(x + s / 2 + float(dx) * 2 + float(dy) * e * 3.6f, y + s / 2 + float(dy) * 2 + float(dx) * e * 3.6f, 1.7f, 0xF7E7A1FFu);
        }
    }
} g_gator;

struct Rally {
    static constexpr float kX[2] = {22.f, 298.f};
    float y[2] = {95, 95}, bx = 160, by = 95, vx = 0, vy = 0, wait = 1.2f, aimAt = 95, think = 0, speed = 0;
    int points[2] = {}, serve = 0;
    void begin() { *this = Rally{}; serve = chance() < 0.5f; }
    bool step(const Press& p, float dt) {  // false: one of you has seven
        y[0] = std::clamp(y[0] - p.y * 165.f * dt, 34.f, 160.f);
        if ((think -= dt) <= 0) {  // he looks a few times a second, and not quite right the faster it is
            think = 0.16f + chance() * 0.12f;
            float to = 97.f;
            if (vx > 0) {
                to = by + vy * (kX[1] - bx) / vx;
                while (to < 22 || to > 172) to = to < 22 ? 44 - to : 344 - to;
                to += (chance() - 0.5f) * (12.f + speed * 0.13f);
            }
            aimAt = to;
        }
        const float go = std::clamp(aimAt - y[1], -118.f * dt, 118.f * dt);
        y[1] = std::clamp(y[1] + go, 34.f, 160.f);
        if (wait > 0) {
            bx = 160, by = 95, vx = vy = 0;
            if ((wait -= dt) <= 0) speed = 118, vx = serve ? speed : -speed, vy = (chance() - 0.5f) * 90.f;
            return true;
        }
        const int n = 1 + int(speed * dt / 2.f);
        for (int i = 0; i < n; ++i) {
            bx += vx * dt / float(n), by += vy * dt / float(n);
            if ((by < 22 && vy < 0) || (by > 172 && vy > 0)) vy = -vy;
            for (int s = 0; s < 2; ++s) if ((s ? vx > 0 : vx < 0) && std::fabs(bx - kX[s]) < 5.f && std::fabs(by - y[s]) < 19.f) {
                speed = std::min(270.f, speed * 1.07f);
                const float a = std::clamp((by - y[s]) / 19.f, -1.f, 1.f) * 0.85f;
                vx = (s ? -1.f : 1.f) * speed * std::cos(a), vy = speed * std::sin(a);
            }
            if (bx < -6 || bx > 326) {
                const int won = bx < 0;
                ++points[won], serve = !won, wait = 1.1f, think = 0;
                return points[won] < 7;
            }
        }
        return true;
    }
    void draw() const {
        tvRect(0, 0, 320, 180, 0x1B2A3AFFu);
        for (float d = 24; d < 176; d += 14) tvRect(159, d, 2, 7, 0x3A4E62FFu);
        tvRect(0, 17, 320, 1.5f, kPaper), tvRect(0, 176, 320, 1.5f, kPaper);
        tvRect(kX[0] - 2.5f, y[0] - 16, 5, 32, 0xF2A541FFu), tvRect(kX[1] - 2.5f, y[1] - 16, 5, 32, 0x4FB0A5FFu);
        if (wait <= 0 || wait < 0.7f) tvDot(bx, by, 3.4f, kPaper);
        tvWord(util::fmt("%d", points[0]), 128, 38, 24, 0xF2A541FFu, 1, 1), tvWord(util::fmt("%d", points[1]), 192, 38, 24, 0x4FB0A5FFu, 1, 1);
        tvWord(calHere() ? "Cal" : "TV", 310, 9, 9, 0x4FB0A5FFu, 2);
    }
} g_rally;

constexpr int kGamesCount = 4, kVersus = 3;
constexpr const char* kGameNames[kGamesCount] = {"Tide Breaker", "Night Causeway", "Gator Tail", "Dockside Rally"};
constexpr uint32_t kGameInk[kGamesCount] = {0x2C7DA0FFu, 0xE4572EFFu, 0x55744AFFu, 0x2F6F68FFu};
void gameBegin(int i) { i == 0 ? g_tide.begin() : i == 1 ? g_causeway.begin() : i == 2 ? g_gator.begin() : g_rally.begin(); }
struct Games { enum Page { kMenu, kPlay, kOver } page = kMenu; int pick = 0, best[kGamesCount] = {}; bool record = false; double was = 0, over = 0; bool seated = false; } g_games;
int gameScore() { return g_games.pick == 0 ? g_tide.points : g_games.pick == 1 ? g_causeway.score() : g_games.pick == 2 ? g_gator.eaten * 10 : g_rally.points[0]; }
void gamesBegin(double now) {
    canAway();
    g_l2 = {kGames, now};
    g_games.page = Games::kMenu, g_games.was = now, g_games.seated = false;
    const Ped me = game::me();
    TASK::TASK_START_SCENARIO_AT_POSITION(me, kSitSofaMid, toWorld(from(kAtTv, -0.75f, -4.151f, 0.50f)), facing(kPlaces[kAtTv].yaw), -1, FALSE, TRUE, 0, -1.f, FALSE);  // you, on the free side of the sofa
    g_games.seated = true;
}
void gamesEnd() {
    const Ped me = game::me();
    if (!std::exchange(g_games.seated, false) || !game::exists(me)) return;
    if (g_on && !g_going && !g_leaving && !g_fly.on && !g_unloaded) TASK::CLEAR_PED_TASKS(me, TRUE, FALSE), g_upUntil = util::now() + 3.0;
    else TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE), g_upUntil = 0;
}
void tvLook() {  // straight at it, so near that it fills nine tenths of the picture; then where its screen is
    const float d = 2.2f * std::max(1.f, 1.72f / std::max(0.8f, ui::winAspect())), z = 1.720f;
    g_l2cam.look(from(kAtTv, 0, -0.198f - d, z), from(kAtTv, 0, -0.198f, z), 45.9f);
    float x0 = 9, y0 = 9, x1 = -9, y1 = -9;
    bool all = g_l2cam.id > 0;
    for (const float s : {-1.471f, 1.471f}) for (const float v : {-0.8285f, 0.8285f}) {
        float x, y;
        if (!game::worldToScreen(toWorld(from(kAtTv, s, -0.198f, z + v)), &x, &y)) { all = false; continue; }
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    }
    if (all && x1 - x0 > 0.3f && y1 - y0 > 0.3f && x1 - x0 < 1.2f) g_tv = {x0, y0, x1 - x0, y1 - y0};
    else { const float h = std::min(0.9f, 0.9f * ui::winAspect() / 1.7778f), w = h * 1.7778f / ui::winAspect(); g_tv = {0.5f - w / 2, 0.5f - h / 2, w, h}; }  // before the camera has moved
}
void gamesTick(double now) {
    Games& g = g_games;
    const float dt = float(std::clamp(now - std::exchange(g.was, now), 0.0, 0.05));
    const Press p = pressed();
    tvLook();
    if (now - g_l2.since < 0.12) return tvRect(0, 0, 320, 180, 0x000000FFu);  // the picture settles
    const float k = 20.f * big();
    if (g.page == Games::kMenu) {
        if (p.back) return loungeEnd();
        if (p.left || p.up) g.pick = (g.pick + kGamesCount - 1) % kGamesCount;
        if (p.right || p.down) g.pick = (g.pick + 1) % kGamesCount;
        tvRect(0, 0, 320, 180, kInkTv);
        tvWord(i18n::tr("Pick a game"), 24, 28, 13, kPaper);
        for (int i = 0; i < kGamesCount; ++i) {
            const float y = 52 + 28 * float(i);
            const bool is = i == g.pick;
            if (is) tvRect(0, y - 13, 320, 26, kGameInk[i]);
            tvWord(kGameNames[i], 24, y, is ? 17.f : 14.f, is ? kPaper : 0x8A93A5FFu);
            if (i == kVersus) tvWord(util::fmt("%s %s", i18n::tr("against").c_str(), calHere() ? "Cal" : "TV"), 296, y, 12, is ? kPaper : 0x8A93A5FFu, 2);
            else if (g.best[i]) tvWord(util::fmt("%d", g.best[i]), 296, y, 12, is ? kPaper : 0x8A93A5FFu, 2, 1);
        }
        hints({{kOkBit, "Space", "Play"}, {kBackBit, "Q", "Get up"}}, 0.965f, k);
        if (p.ok) { g.page = Games::kPlay, gameBegin(g.pick); }
        return;
    }
    if (p.back) { g.page = Games::kMenu; return; }
    if (g.page == Games::kPlay) {
        const bool on = g.pick == 0 ? g_tide.step(p, dt) : g.pick == 1 ? g_causeway.step(p, dt) : g.pick == 2 ? g_gator.step(p, dt) : g_rally.step(p, dt);
        if (!on) g.page = Games::kOver, g.over = now, g.record = g.pick == kVersus ? g_rally.points[0] > g_rally.points[1] : gameScore() > g.best[g.pick], g.best[g.pick] = std::max(g.best[g.pick], gameScore());
    }
    g.pick == 0 ? g_tide.draw() : g.pick == 1 ? g_causeway.draw() : g.pick == 2 ? g_gator.draw() : g_rally.draw();
    if (g.pick != kVersus) tvWord(util::fmt("%d", gameScore()), 10, 10.5f, 11, kPaper, 0, 1);
    if (g.page == Games::kPlay) {
        if (g.pick == 0 && g_tide.held) hints({{0, "A / D", "Move"}, {kOkBit, "Space", "Serve"}, {kBackBit, "Q", "Other games"}}, 0.965f, k);
        else hints({{0, g.pick == 2 ? "WASD" : g.pick == kVersus ? "W / S" : "A / D", g.pick == 2 ? "Turn" : g.pick == 1 ? "Change lanes" : "Move"}, {kBackBit, "Q", "Other games"}}, 0.965f, k);
        return;
    }
    tvRect(0, 62, 320, 56, kInkTv);
    const bool two = g.pick == kVersus;
    tvWord(two ? i18n::tr(g.record ? "You win" : "Game over") : i18n::tr(g.record ? "New best" : "Game over"), 160, 80, 17, kPaper, 1);
    tvWord(two ? util::fmt("%d : %d", g_rally.points[0], g_rally.points[1]) : util::fmt("%d", gameScore()), 160, 102, 14, 0xF2A541FFu, 1, 1);
    hints({{kOkBit, "Space", "Again"}, {kBackBit, "Q", "Other games"}}, 0.965f, k);
    if (p.ok && now - g.over > 0.5) { g.page = Games::kPlay, gameBegin(g.pick); }
}
