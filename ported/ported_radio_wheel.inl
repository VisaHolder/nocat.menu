// The radio wheel's stations in your order, its file, and how it's drawn. From gta6-radio-wheel src/stations.h, wheelshape.h and
// drawWheel in src/plugin.cpp (see ported_radio.cpp); drawn with our own calls. In ported_radio's anonymous namespace.

// ======== your order, favorites, and where each podcast was left: Kerosene\radio_wheel.ini ========
struct Pref { uint32_t id = 0; bool fav = false; };
std::vector<Pref> g_prefs;
util::Ini g_ini;
bool g_loaded = false;
bool g_noWrite = false;  // a lab check: nothing of it is kept
const char* const kHeader = "# Radio Wheel: the stations in your order (id:1 is a favorite), and where each podcast was left\n";
std::wstring fileName() { return util::dataDir() + L"radio_wheel.ini"; }
Pref* prefOf(uint32_t id) { for (Pref& p : g_prefs) if (p.id == id) return &p; return nullptr; }
void loadFile() {
    if (g_loaded) return;
    g_loaded = true;
    if (!g_ini.load(fileName())) return;
    for (const std::string& s : util::split(g_ini.get("order"), ',')) {
        unsigned id = 0, fav = 0;
        if (sscanf(s.c_str(), "%8X:%u", &id, &fav) >= 1 && id && !prefOf(id)) g_prefs.push_back({id, fav != 0});
    }
    for (int i = 0; i < kEpisodes; ++i) {
        float at = 0, len = 0;
        if (sscanf(g_ini.get(util::fmt("episode%d", kEpisode[i].number)).c_str(), "%f %f", &at, &len) == 2 && len > 0 && len < 1e6f && at >= 0 && at < len) g_podMem[i].at = at, g_podMem[i].len = len;
    }
    for (int s = 0; s < kShows; ++s) {
        const int number = g_ini.geti(util::fmt("show%d", kShowNumber[s]), 0);
        for (int i = 0; i < kEpisodes; ++i) if (kEpisode[i].number == number && number / 1000 == kShowNumber[s]) g_podPick[s] = i;
    }
}
void write() { if (!g_noWrite) g_ini.saveSoon(fileName(), kHeader); }
void keepOrder() {
    std::string s;
    for (const Pref& p : g_prefs) s += util::fmt("%s%08X:%d", s.empty() ? "" : ",", p.id, p.fav);
    g_ini.set("order", s);
    write();
}
void savePods(bool now) {  // every ten seconds while one plays
    static uint64_t s_next = 0;
    const uint64_t t = GetTickCount64();
    if (!g_podDirty || !g_loaded || (!now && t < s_next)) return;
    s_next = t + 10000;
    g_podDirty = false;
    for (int i = 0; i < kEpisodes; ++i)
        if (g_podMem[i].len > 0) g_ini.set(util::fmt("episode%d", kEpisode[i].number), util::fmt("%.0f %.0f", g_podMem[i].at, g_podMem[i].len));
    for (int s = 0; s < kShows; ++s) if (g_podPick[s] >= 0) g_ini.seti(util::fmt("show%d", kShowNumber[s]), kEpisode[g_podPick[s]].number);
    write();
}
void place(uint32_t id, uint32_t by, bool after) {  // right after another station, or right before it
    const Pref* from = prefOf(id);
    if (!from || id == by || !prefOf(by)) return;
    const Pref s = *from;
    g_prefs.erase(g_prefs.begin() + (from - g_prefs.data()));
    g_prefs.insert(g_prefs.begin() + (prefOf(by) - g_prefs.data()) + (after ? 1 : 0), s);
}

// ======== the wheel ========
struct Slot {
    int station = kOff;
    std::string label;
    uint32_t id = 0;  // the station's name hash, 0 for off and podcasts
    bool fav = false;
    int show = -1;    // on the podcast page
    std::vector<std::string> lines;  // the label on its badge
    float letter = 0;                // and how high its letters are, 1 being the badge
};
enum { kFavPage, kAllPage, kPodPage };
struct Wheel {
    bool open = false, aimed = false, edited = false, moved = false, power = false;
    int page = kAllPage, sel = 0, current = kOff, touched = -1;
    uint32_t carried = 0, dropped = 0;  // the station being moved; the one just put down: letting go there doesn't tune to it
    uint64_t at = 0, skipAt[2] = {0, 0};
    std::vector<Slot> slots;
};
extern Wheel g_w;
int g_lastMusic = 0;  // picked when the stations come up from the podcasts

// The label in one to three lines, whichever way makes its letters biggest inside the round badge.
void layOut(Slot& s) {
    std::vector<std::string> w;
    for (const std::string& x : util::split(s.label, ' ')) if (!x.empty()) w.push_back(x);
    if (w.empty()) return;
    const int n = std::min(int(w.size()), 8);
    const float aspect = ui::winAspect();
    const auto join = [&](int a, int b) { std::string o; for (int i = a; i < b; ++i) o += (i > a ? " " : "") + w[i]; return o; };
    const auto fits = [&](const std::vector<std::string>& l) {
        float size = 0.21f;
        for (int pass = 0; pass < 3; ++pass)
            for (size_t i = 0; i < l.size(); ++i) {
                const float off = std::fabs(float(i) - (l.size() - 1) / 2.f) * 1.08f * size + size * 0.40f;
                const float half = off < 0.47f ? std::sqrt(0.47f * 0.47f - off * off) : 0.02f;
                const float wide = ui::textWidth(l[i], 1.f) * aspect * size;  // in badges
                if (wide > half * 1.9f) size *= half * 1.9f / wide;
            }
        return size;
    };
    const auto tryIt = [&](std::vector<std::string> l) { const float f = fits(l); if (f > s.letter * 1.04f) s.letter = f, s.lines = std::move(l); };
    tryIt({join(0, n)});
    for (int a = 1; a < n; ++a) {
        tryIt({join(0, a), join(a, n)});
        for (int b = a + 1; b < n; ++b) tryIt({join(0, a), join(a, b), join(b, n)});
    }
}
bool fill(int page) {  // puts a page on the wheel, what plays picked. False: nothing to show there
    std::vector<Slot> next(1);
    next[0].label = words(0x9D0E24FD, false);
    if (next[0].label.empty()) next[0].label = "Radio Off";
    size_t pick = 0;
    if (page == kPodPage) {
        if (!podsOk()) return false;
        const PodNow p = podNow();
        for (int i = 0; i < kShows; ++i) {
            const std::vector<int> all = podEpisodes(i);
            if (all.empty()) continue;
            int& ep = g_podPick[i];
            if (std::find(all.begin(), all.end(), ep) == all.end()) ep = all.front();
            if (std::find(all.begin(), all.end(), p.ep) != all.end()) ep = p.ep, pick = p.playing ? next.size() : pick;
            Slot s;
            s.label = podText(all.front(), 'A');
            s.show = i;
            next.push_back(s);
        }
        if (next.size() < 2) return false;
        if (!pick && g_w.current != kOff) pick = 1;  // not on Off: letting go would turn the radio off
    } else {
        const int n = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
        if (n <= 0 || n >= 64) return false;
        const int want = g_w.current == kOff || (g_w.current >= 0 && g_w.current < n) ? g_w.current : std::clamp(g_lastMusic, 0, n - 1);
        std::vector<uint32_t> ids;
        for (int i = 0; i < n; ++i) ids.push_back(uint32_t(AUDIO::GET_RADIO_STATION_NAME(i)));
        for (int i = 0; i < n; ++i) {  // new ones go after the one the game has before them
            if (!ids[i] || prefOf(ids[i])) continue;
            const Pref* before = i ? prefOf(ids[i - 1]) : nullptr;
            g_prefs.insert(before ? g_prefs.begin() + (before - g_prefs.data()) + 1 : g_prefs.begin(), Pref{ids[i], false});
        }
        bool any = false;
        for (const Pref& p : g_prefs)
            for (int i = 0; i < n; ++i) {
                if (ids[i] != p.id || (page == kFavPage && !p.fav && i != want)) continue;  // what plays is always there
                Slot s;
                s.station = i, s.id = p.id, s.fav = p.fav, s.label = stationName(i, p.id);
                if (i == want) pick = next.size();
                next.push_back(s);
                any = any || p.fav;
            }
        if (next.size() < 2 || (page == kFavPage && !any)) return false;
    }
    for (Slot& s : next) layOut(s);
    g_w.slots = std::move(next);
    g_w.sel = int(pick);
    g_w.page = page;
    g_w.carried = g_w.dropped = 0;
    return true;
}
bool anyFavorite() { return std::any_of(g_prefs.begin(), g_prefs.end(), [](const Pref& p) { return p.fav; }); }
constexpr float kPi = 3.14159265f;
int pickOf(int n, float x, float y) {  // 0 at the bottom, then clockwise
    float a = std::atan2(y, x) - kPi / 2;
    if (a < 0) a += 2 * kPi;
    return int(std::floor(a / (2 * kPi) * n + 0.5f)) % n;
}

// ======== drawing ========
struct Pics { int back = -1, badge = -1, picked = -1, star = -1; uint32_t accent = 0; } g_pics;
uint32_t pixel(uint32_t rgb, float a) {  // premultiplied
    a = std::clamp(a, 0.f, 1.f);
    const auto k = [&](int s) { return uint32_t(((rgb >> s) & 0xFF) * a + 0.5f) << s; };
    return uint32_t(a * 255 + 0.5f) << 24 | k(16) | k(8) | k(0);
}
void disc(int* id, int n, uint32_t rgb) {
    std::vector<uint32_t> px(size_t(n) * n);
    const float r = n / 2.f;
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) px[size_t(y) * n + x] = pixel(rgb, r - 1 - std::hypot(x + 0.5f - r, y + 0.5f - r) + 0.5f);
    *id = *id < 0 ? pixtex::create(px.data(), n, n) : pixtex::update(*id, px.data(), n, n);
}
void starPic(int* id, int n) {  // white, five points, on a dark dot
    std::vector<uint32_t> px(size_t(n) * n);
    float sx[10], sy[10];
    for (int i = 0; i < 10; ++i) { const float r = i % 2 ? 0.15f : 0.36f, a = -kPi / 2 + i * kPi / 5; sx[i] = 0.5f + r * std::cos(a), sy[i] = 0.52f + r * std::sin(a); }
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        int in = 0;
        for (int k = 0; k < 16; ++k) {
            const float u = (x + (k % 4 + 0.5f) / 4) / n, v = (y + (k / 4 + 0.5f) / 4) / n;
            bool odd = false;
            for (int i = 0, j = 9; i < 10; j = i++) if ((sy[i] > v) != (sy[j] > v) && u < (sx[j] - sx[i]) * (v - sy[i]) / (sy[j] - sy[i]) + sx[i]) odd = !odd;
            in += odd;
        }
        const float a = std::clamp(n / 2.f - 1 - std::hypot(x + 0.5f - n / 2.f, y + 0.5f - n / 2.f) + 0.5f, 0.f, 1.f);
        const uint32_t g = 0x10 + (0xFF - 0x10) * in / 16;
        px[size_t(y) * n + x] = pixel(g << 16 | g << 8 | g, a);
    }
    *id = pixtex::create(px.data(), n, n);
}
void pictures() {
    const uint32_t accent = ui::accent() >> 8;
    if (g_pics.back < 0) disc(&g_pics.back, 512, 0x0C0C0E), disc(&g_pics.badge, 160, 0x232326), starPic(&g_pics.star, 64);
    if (g_pics.picked < 0 || g_pics.accent != accent) g_pics.accent = accent, disc(&g_pics.picked, 192, accent);
}
uint32_t ink(uint32_t rgb, float a) { return rgb << 8 | uint32_t(std::clamp(a, 0.f, 1.f) * 255 + 0.5f); }
std::string clock(float s) { const int t = int(std::max(0.f, s)); return t >= 3600 ? util::fmt("%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60) : util::fmt("%d:%02d", t / 60, t % 60); }
const char* button(int b) {  // as the button pictures are called: Y X B A RB RS
    static const char* const k[3][6] = {{"Y", "X", "B", "A", "RB", "RS"}, {"TRIANGLE", "SQUARE", "CIRCLE", "CROSS", "R1", "R3"}, {"X", "Y", "A", "B", "R", "RIGHT STICK"}};
    const int f = util::padFamily();
    return k[f >= 0 && f < 3 ? f : 0][b];
}
void hintBar() {
    const Wheel& w = g_w;
    std::vector<std::pair<std::string, std::string>> v;
    const Slot& s = w.slots[w.sel];
    const bool favs = anyFavorite(), pods = podsOk();
    if (w.carried) v.push_back({button(1), "Let Go to Drop"});
    else {
        if (w.page != kPodPage) {
            if (s.id) v.push_back({button(0), s.fav ? "Unfavorite" : "Favorite"}), v.push_back({button(1), "Hold to Move"});
            v.push_back({button(2), w.current == kOff ? "Radio On" : "Radio Off"});
        } else if (s.show >= 0) {
            v.push_back({button(1), "Play or Pause"});
            v.push_back({button(4), "Previous"}), v.push_back({button(0), "Next"});
            v.push_back({button(2), "15 s Back"}), v.push_back({button(3), "15 s Ahead"});
        }
        static const char* const kPages[] = {"Favorites", "All Stations", "Podcasts"};
        for (int k = 1; k < 3; ++k) {
            const int p = (w.page + k) % 3;
            if ((p == kFavPage && !favs) || (p == kPodPage && !pods)) continue;
            v.push_back({button(5), kPages[p]});
            break;
        }
    }
    nocat::gearhint::bar("Radio", v);
}
void draw(uint64_t t) {
    pictures();
    const Wheel& w = g_w;
    const float aspect = ui::winAspect(), scale = g_size / 100.f, cx = 0.5f, cy = 0.47f, R = 0.32f * scale, shown = std::min(float(t - w.at) / 120.f, 1.f);
    const int n = int(w.slots.size());
    // past two dozen stations the badges shrink to stay clear of each other; a short page gets bigger ones
    const float fit = scale * std::min(w.page != kAllPage ? 1.6f : 1.f, 2 * R / scale * std::sin(kPi / std::max(n, 2)) / 0.080f), small = 0.078f * fit, large = 0.090f * fit;
    const auto image = [&](int tex, float x, float y, float size, float a) { if (tex >= 0) drawImage(tex, x - size / 2 / aspect, y - size / 2, size / aspect, size, a); };
    image(g_pics.back, cx, cy, 2 * (R + large / 2 + 0.022f * scale), 0.72f * shown);
    const uint32_t acc = g_pics.accent;
    const bool bright = ((acc >> 16 & 0xFF) * 3 + (acc >> 8 & 0xFF) * 6 + (acc & 0xFF)) / 10 > 150;
    const auto badge = [&](int i) {
        const Slot& s = w.slots[i];
        const bool sel = i == w.sel;
        const float a = kPi / 2 + 2 * kPi * i / n, x = cx + R * std::cos(a) / aspect, y = cy + R * std::sin(a), h = sel ? large : small;
        image(sel ? g_pics.picked : g_pics.badge, x, y, h, shown);
        const float size = s.letter * h;
        for (size_t k = 0; k < s.lines.size(); ++k)
            ui::text(s.lines[k], x, y + (float(k) - (s.lines.size() - 1) / 2.f) * 1.08f * size, size, ink(sel ? (bright ? 0x101012 : 0xFFFFFF) : 0xC9C9CE, shown), 1);
        if (s.fav) image(g_pics.star, x + 0.36f * h / aspect, y - 0.36f * h, h * 0.36f, shown);
    };
    for (int i = 0; i < n; ++i) if (i != w.sel) badge(i);
    badge(w.sel);

    // the middle: the station, who, what, and how far into it
    const Slot& s = w.slots[w.sel];
    std::string top = s.label, who, what;
    float at = 0, len = 0;
    if (s.show >= 0) {
        const int ep = g_podPick[s.show];
        const PodNow p = podNow();
        if (ep >= 0) {
            what = podText(ep, 'S');
            at = podAt(ep, p), len = p.ep == ep ? p.len : g_podMem[ep].len;
            if (kEpisode[ep].number == kAlbum && p.ep == ep && p.playing) { const Song& g = songOn(podStation(), kPodStation); what = g.title, who = g.artist; }
            if (p.ep == ep) who = p.playing ? who : "Paused";
        }
    } else if (s.station != kOff) {
        const Song& g = songOn(s.station, s.id);
        who = g.artist, what = g.title, at = g.at, len = g.len;
    }
    const float room = (2 * (R - large / 2) - 0.05f * scale) / aspect;
    struct Line { std::string s; float size; uint32_t c; };
    std::vector<Line> lines;
    const auto add = [&](const std::string& l, float size, uint32_t c) {
        if (l.empty()) return;
        size *= scale;
        const float wide = ui::textWidth(l, size);
        if (wide > room) size *= std::max(room / wide, 0.62f);
        lines.push_back({ui::fitText(l, room, size), size, c});
    };
    add(top, 0.040f, 0xFFFFFF);
    add(who, 0.028f, 0xC9C9CE);
    add(what, 0.028f, 0xFFFFFF);
    float high = len > 0 ? 0.050f * scale : 0;
    for (const Line& l : lines) high += l.size * 1.35f;
    float y = cy - high / 2;
    for (const Line& l : lines) {
        ui::text(l.s, cx, y + l.size * 0.675f, l.size, ink(l.c, shown), 1);
        y += l.size * 1.35f;
    }
    if (len > 0) {
        const float bw = room * 0.72f, bh = 0.0045f * scale, by = y + 0.016f * scale, x0 = cx - bw / 2, part = std::clamp(at / len, 0.f, 1.f);
        ui::rect(x0, by, bw, bh, ink(0x4A4A50, shown));
        if (part > 0) ui::rect(x0, by, bw * part, bh, ink(acc, shown));
        ui::text(clock(at), x0, by + 0.022f * scale, 0.018f * scale, ink(0xC9C9CE, shown), 0);
        ui::text(clock(len), x0 + bw, by + 0.022f * scale, 0.018f * scale, ink(0xC9C9CE, shown), 2);
    }
    if (g_hints) hintBar();
}
