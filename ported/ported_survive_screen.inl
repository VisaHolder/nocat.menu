// Zombie City Survival: all that is drawn. Included by ported_survive.cpp. Everything goes through the menu's own overlay, which stays on the screen
// when a tick of ours is missed: nothing flickers. Sizes are pixels of a screen 1080 high, so it looks the same at any resolution.
float K() { return std::clamp(0.70f + 0.55f * ui::settings.menuSize, 0.85f, 1.3f); }  // the HUD follows the menu's size, within reason
float px(float v) { return v / 1080.f / std::max(0.5f, ui::winAspect()); }
float py(float v) { return v / 1080.f; }
uint32_t fade(uint32_t c, float by) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFFu) * std::clamp(by, 0.f, 1.f) + 0.5f); }
constexpr uint32_t kInk = 0xF1EFEAFFu, kSoft = 0xB9B7B1FFu, kRed = 0xC23B36FFu, kBack = 0x08090AFFu;
void say(int face, const std::string& s, float x, float cy, float size, uint32_t c, int align = 0) {  // readable on anything: its own dark edge, no box
    const float d = std::max(1.2f, size * 0.055f);
    ui::nocatFace(face, s, x + px(d), cy + py(d), py(size), fade(0x000000C0u, float(c & 0xFFu) / 255.f), align);
    ui::nocatFace(face, s, x, cy, py(size), c, align);
}
std::string clockText(double s) { const int n = std::max(0, int(s)); return n >= 3600 ? util::fmt("%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60) : util::fmt("%d:%02d", n / 60, n % 60); }
std::string thousands(int n) { std::string s = std::to_string(n); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), " "); return s; }

// ---- the loading screen, and the black one under the result ----
struct Cover {
    bool on = false;
    double since = 0, leave = 0, last = 0;
    float want = 0, shown = 0;
    const char *line = "", *foot = "";
} g_cover;
void coverIn(const char* line, const char* foot) { g_cover = Cover{}; g_cover.on = true, g_cover.line = line, g_cover.foot = foot, g_cover.since = g_cover.last = util::now(); }
void coverStep(float to, const char* line = nullptr) { g_cover.want = std::max(g_cover.want, to); if (line) g_cover.line = line; }
void coverOut(double wait = 0.35) { if (g_cover.on && g_cover.leave <= 0) g_cover.leave = util::now() + wait, g_cover.want = 1.f; }
bool covered() { return g_cover.on && g_cover.leave <= 0 && util::now() - g_cover.since > 0.40; }
void coverDraw(double now) {
    Cover& c = g_cover;
    if (!c.on) return;
    if (c.leave <= 0 && now - c.since > 75.0) c.leave = now;  // whatever happens
    const float out = c.leave > 0 ? float(std::clamp((now - c.leave) / 0.9, 0.0, 1.0)) : 0.f;
    if (out >= 1.f) { c.on = false; return; }
    const float dt = float(std::clamp(now - c.last, 0.0, 0.1));
    c.last = now;
    c.shown = std::min(c.want, c.shown + std::max(0.15f, (c.want - c.shown) * 5.f) * dt);
    if (ui::hidden()) return;
    const float a = float(std::clamp((now - c.since) / 0.3, 0.0, 1.0)) * (1.f - out * out * (3.f - 2.f * out)), left = px(108.f), right = 1.f - left;
    ui::rect(0.f, 0.f, 1.f, 1.f, fade(kBack, a));
    ui::nocatFace(2, "Zombie City Survival", left, 0.715f, 0.070f, fade(kInk, a * a), 0);
    ui::nocatFace(0, c.line, left, 0.800f, 0.0215f, fade(0x9C9B98FFu, a * a), 0);
    ui::rect(left, 0.832f, right - left, std::max(ui::PY(2.f), 0.0028f), fade(0x242526FFu, a * a));
    ui::rect(left, 0.832f, (right - left) * c.shown, std::max(ui::PY(2.f), 0.0028f), fade(0x8C1F1FFFu, a * a));
    ui::nocatFace(0, c.foot, left, 0.880f, 0.0185f, fade(0x6A6A68FFu, a * a), 0);
}

// ---- in the picture ----
struct Big { std::string line, under; double since = 0, stays = 0; } g_big;
void big(const std::string& line, const std::string& under, double stays = 2.6) { g_big = {line, under, util::now(), stays}; }
struct Gain { int n = 0; double at = -1e9; } g_gain;
float button(const char* padKey, const char* key, float x, float cy, float size, float a) {  // a button's picture, or its name. How wide it was
    const bool pad = ui::usingPad();
    if (const float w = ui::nocatButton(pad ? padKey : key, pad, x, cy, py(size), a); w > 0.f) return w;
    say(1, pad ? padKey : key, x, cy, size * 0.8f, fade(kInk, a));
    return ui::textWidth(pad ? padKey : key, py(size * 0.8f));
}
const char* padWord(int which) {  // 0 the one that buys, 1 again, 2 leave
    static const int kBits[] = {0x4000, 0x1000, 0x2000};
    static std::string s_name[3];
    std::string& s = s_name[std::clamp(which, 0, 2)];
    s = util::upper(ui::padButtonName(kBits[std::clamp(which, 0, 2)]));  // the menu's own names, by where the button is
    return s.c_str();
}
void shade(int face, const std::string& s, float x, float cy, float size, float a) {  // a soft dark shadow round big words, so a lit sign behind them doesn't matter
    const float base = std::max(5.f, size * 0.10f);
    for (int ring = 3; ring >= 1; --ring) for (int i = 0; i < 8; ++i) {
        const float w = 0.7854f * float(i) + (ring & 1 ? 0.39f : 0.f), r = base * float(ring) * 0.62f;
        ui::nocatFace(face, s, x + px(std::cos(w) * r), cy + py(std::sin(w) * r), py(size), fade(ring == 3 ? 0x00000014u : ring == 2 ? 0x00000022u : 0x00000038u, a), 1);
    }
}
void bigDraw(double now) {
    const double t = now - g_big.since;
    if (g_big.line.empty() || t < 0 || t > g_big.stays) return;
    const float a = float(std::min({1.0, t / 0.25, (g_big.stays - t) / 0.6})), k = K();
    shade(2, g_big.line, 0.5f, 0.225f, 74.f * k, a);
    if (!g_big.under.empty()) shade(0, g_big.under, 0.5f, 0.225f + py(80.f * k), 22.f * k, a);
    say(2, g_big.line, 0.5f, 0.225f, 74.f * k, fade(kInk, a), 1);
    if (!g_big.under.empty()) say(0, g_big.under, 0.5f, 0.225f + py(80.f * k), 22.f * k, fade(kSoft, a), 1);
}
void hudDraw(double now) {
    if (ui::hidden() || g_cover.on || (g_state != kCalm && g_state != kWave && g_state != kDown) || (ui::isOpen() && ui::settings.menuSide != 1)) return;  // the menu opens where this stands
    const float k = K(), left = px(44.f), base = 800.f - 30.f * (k - 1.f);  // above the game's map, which ends 206 from the bottom
    if (g_state == kDown) ui::rect(0.f, 0.f, 1.f, 1.f, 0x12000078u);
    const std::string n = std::to_string(std::max(1, g_state == kCalm && !g_made ? g_wave + 1 : g_wave));
    say(2, n, left, py(base), 84.f * k, g_state == kCalm && int(now * 2.0) % 2 == 0 && now > g_nextWave - 3.0 ? kRed : kInk);
    const float x = left + px((46.f * float(n.size()) + 20.f) * k);
    say(1, thousands(g_points), x, py(base - 16.f * k), 30.f * k, kInk);
    if (const double t = now - g_gain.at; t < 1.1) say(1, util::fmt("+%d", g_gain.n), x + ui::textWidth(thousands(g_points), py(30.f * k)) + px(14.f * k), py(base - 16.f * k - 10.f * float(t)), 20.f * k, fade(0xD9A441FFu, float(1.1 - t)));
    std::string under;
    const int left_ = standing() + g_queue;
    if (g_state == kCalm) under = util::fmt("Next wave in %d", std::max(0, int(std::ceil(g_nextWave - now))));
    else if (left_ < 10 && g_state == kWave) under = left_ == 1 ? "1 left" : util::fmt("%d left", left_);
    if (!under.empty()) say(0, under, x, py(base + 18.f * k), 20.f * k, kSoft);
    float y = base - 66.f * k;
    for (int i = 0; i < kDrops; ++i) if (const double t = g_until[i] - now; t > 0) {
        say(1, util::fmt("%s %d", kDropList[i].name, int(std::ceil(t))), left, py(y), 20.f * k, t < 4 && int(now * 4) % 2 ? fade(kDropList[i].colour, 0.35f) : kDropList[i].colour);
        y -= 28.f * k;
    }
    // Your health, only while something is missing. The game's own bar shows about the same.
    const float most = healthMost(), w = px(210.f * k), top = py(base + 47.f * k), h = std::max(py(4.f * k), ui::PY(2.f));
    if (g_hp < most - 0.5f) {
        const bool low = g_hp < most * 0.35f;
        ui::rect(left, top, w, h, 0x00000090u);
        ui::rect(left, top, w * std::clamp(g_hp / most, 0.f, 1.f), h, low ? kRed : kInk);
        if (low && g_state != kDown) {  // the edges of the picture, plain and steady
            const uint32_t red = fade(0x7A1512B0u, 1.f - g_hp / (most * 0.35f) * 0.6f);
            const float e = py(7.f), s = px(7.f);
            ui::rect(0.f, 0.f, 1.f, e, red), ui::rect(0.f, 1.f - e, 1.f, e, red), ui::rect(0.f, e, s, 1.f - 2 * e, red), ui::rect(1.f - s, e, s, 1.f - 2 * e, red);
        }
    }
    if (g_armour > 0.5f) ui::rect(left, top + py(9.f * k), w * (g_armour / kArmourMost), h, 0x6C8FC7FFu);
    bigDraw(now);
}
void placeMarks(double now) {  // the places where you can buy, and what lies on the ground
    if (ui::hidden() || g_cover.on || ui::isOpen() || (g_state != kCalm && g_state != kWave)) return;
    const float k = K();
    const Vector3 you = game::coords(game::me());
    static double s_was = 0;
    const float dt = float(std::clamp(now - std::exchange(s_was, now), 0.0, 0.1));
    // The nearest first; a name that would lie on another one, or on the middle where you aim, isn't there. They come and go softly.
    struct Mark { size_t i; float d, x, y; };
    std::vector<Mark> marks;
    for (size_t i = 0; i < g_places.size(); ++i) {
        const float d = game::dist(g_places[i].mark, you);
        float x, y;
        if (d < kLabelFar && game::worldToScreen(game::vec(g_places[i].mark.x, g_places[i].mark.y, g_places[i].mark.z + 0.35f), &x, &y) && x > 0.02f && x < 0.98f && y > 0.05f && y < 0.95f) marks.push_back({i, d, x, y});
        else g_places[i].shown = 0;
    }
    std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.d < b.d; });
    struct Box { float x0, y0, x1, y1; };
    std::vector<Box> taken;
    for (const Mark& m : marks) {
        Place& p = g_places[m.i];
        const float share = std::clamp(1.f - (m.d - 6.f) / (kLabelFar - 6.f), 0.f, 1.f), size = (15.f + 5.f * share) * k;
        const std::string name = placeName(p);
        const bool price = m.d < 14.f;
        const float half = ui::textWidth(name, py(size)) * 0.55f + px(8.f);
        const Box b{m.x - half, m.y - py(32.f * k), m.x + half, m.y + py(price ? 32.f * k : 10.f * k)};
        bool want = int(m.i) != g_near && (g_state == kCalm || p.seen);
        for (const Box& o : taken) want = want && (b.x1 < o.x0 || b.x0 > o.x1 || b.y1 < o.y0 || b.y0 > o.y1);
        if (want) taken.push_back(b);
        p.shown = std::clamp(p.shown + (want ? dt : -dt) / 0.2f, 0.f, 1.f);
        const float a = p.shown * (p.seen ? 0.45f + 0.55f * share : 0.16f + 0.24f * share), r = 3.5f + 2.f * share;
        if (a <= 0.01f) continue;
        ui::nocatDot(m.x, m.y, py((r + 1.5f) * k), fade(0x000000B0u, a)), ui::nocatDot(m.x, m.y, py(r * k), fade(p.kind == kGunWall ? 0xD9A441FFu : p.kind == kPerkSpot ? 0x6C8FC7FFu : kInk, a));
        say(1, name, m.x, m.y - py(19.f * k), size, fade(kInk, a), 1);
        if (price) say(0, priceText(p), m.x, m.y + py(19.f * k), 16.f * k, fade(g_points >= priceOf(p) ? kSoft : kRed, a), 1);
    }
    for (const Lying& l : g_lying) {
        float x, y;
        if (!game::worldToScreen(game::vec(l.at.x, l.at.y, l.at.z + 0.95f + 0.06f * float(std::sin(now * 2.2))), &x, &y)) continue;
        const double left = l.until - now;
        if (left < 6 && int(now * 4) % 2) continue;
        const DropInfo& o = kDropList[l.what];
        const float r = std::clamp(190.f / std::max(4.f, game::dist(l.at, you)), 13.f, 30.f) * k;
        ui::nocatDot(x, y, py(r + 2.5f), 0x000000B0u), ui::nocatDot(x, y, py(r), o.colour);
        ui::nocatFace(2, o.sign, x, y, py(r * 1.25f), 0x0B0B0CFFu, 1);
        say(1, o.name, x, y + py(r + 15.f * k), 18.f * k, kInk, 1);
    }
}
void promptDraw() {  // the one you stand at: what it is, what it costs, the button to hold
    if (g_near < 0 || g_near >= int(g_places.size()) || ui::hidden() || g_cover.on || ui::isOpen()) return;
    const Place& p = g_places[size_t(g_near)];
    const float k = K(), y = 0.665f;  // clear of the game's own line of buttons at the bottom
    if (!g_spin.empty()) return say(2, g_spin, 0.5f, y, 40.f * k, kInk, 1);
    const std::string name = placeName(p), more = placeText(p), price = priceText(p);
    say(2, name, 0.5f, y, 36.f * k, kInk, 1);
    if (!more.empty()) say(0, more, 0.5f, y + py(31.f * k), 19.f * k, kSoft, 1);
    const char* no = whyNot(p);
    const float line = y + py(64.f * k);
    if (no) return say(1, std::string(no), 0.5f, line, 20.f * k, no == kTooDear ? kRed : kSoft, 1);
    if (g_gameDraws) return;  // the button and its ring are the game's own (ported_survive_prompt.inl)
    const std::string word = "Hold   " + price;
    const float bw = ui::usingPad() ? px(30.f * k) : px(30.f * k), tw = ui::textWidth(word, py(21.f * k)), x = 0.5f - (bw + px(10.f * k) + tw) * 0.5f;
    button(padWord(0), "E", x, line, 28.f * k, 1.f);
    say(1, word, x + bw + px(10.f * k), line, 21.f * k, kInk);
    if (g_held > 0.f) ui::rect(x, line + py(22.f * k), (bw + px(10.f * k) + tw) * std::min(1.f, g_held), std::max(py(3.f), ui::PY(2.f)), kInk);
}
void resultDraw(double now) {
    if (g_state != kOver) return;
    const float t = float(now - g_overAt), a = std::clamp((t - 0.9f) / 2.0f, 0.f, 1.f);
    if (ui::hidden()) return;
    ui::rect(0.f, 0.f, 1.f, 1.f, fade(kBack, a));
    if (a < 1.f) return;
    const float in = std::clamp((t - 2.9f) / 0.4f, 0.f, 1.f), left = px(108.f), k = std::clamp(K(), 0.9f, 1.15f);
    ui::nocatFace(2, util::fmt("Wave %d", g_result.wave), left, 0.27f, py(118.f * k), fade(kInk, in), 0);
    ui::nocatFace(1, g_result.best ? "Your best run" : g_result.why, left, 0.27f + py(86.f * k), py(24.f * k), fade(g_result.best ? 0xD9A441FFu : 0x9C9B98FFu, in), 0);
    const std::pair<const char*, std::string> rows[] = {{"Time", clockText(g_result.time)}, {"Kills", thousands(g_result.kills)}, {"Headshots", thousands(g_result.heads)}, {"Points earned", thousands(g_result.earned)},
        {"Best so far", g_result.bestWave ? util::fmt("Wave %d, %s", g_result.bestWave, clockText(g_result.bestTime).c_str()) : std::string("None yet")}};
    float y = 0.50f;
    for (const auto& r : rows) {
        ui::nocatFace(0, r.first, left, y, py(24.f * k), fade(0x9C9B98FFu, in), 0);
        ui::nocatFace(1, r.second, left + px(270.f * k), y, py(24.f * k), fade(kInk, in), 0);
        y += py(42.f * k);
    }
    ui::nocatFace(0, kLevels[g_result.level].name, left, y + py(8.f), py(19.f * k), fade(0x6A6A68FFu, in), 0);
    float x = left;
    x += button(padWord(1), "ENTER", x, 0.88f, 34.f, in) + px(12.f);
    ui::nocatFace(1, "Again", x, 0.88f, py(24.f), fade(kInk, in), 0);
    x += ui::textWidth("Again", py(24.f)) + px(48.f);
    x += button(padWord(2), "BACKSPACE", x, 0.88f, 34.f, in) + px(12.f);
    ui::nocatFace(1, "Leave", x, 0.88f, py(24.f), fade(kInk, in), 0);
}
