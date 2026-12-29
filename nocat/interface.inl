// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// nocat.menu's interface: everything you see. Included by ui.cpp before tick().
// One panel, as the design picture had it: the photo, the page's name, the rows, what the row does, the buttons. Its numbers are that
// picture's pixels (2560x1440, Menu Size 0.60), scaled to the window and Menu Size. The pictures and fonts are in data\ui2 (see licenses/ported/look.txt).
namespace board {
constexpr float kW = 480.f, kHead = 112.f, kIn = 26.f, kList = 12.f, kRow = 47.f, kTitle = 68.f, kLine = 24.65f;  // the panel, the photo, text from its edges, the highlight from its edges, a row, the title's band, a line of the description
constexpr float kMock = 1.25f;                      // one of the picture's pixels, in pixels of a 1080p screen at Menu Size 1
constexpr float kEdge = 40.f, kFoot = 24.f;         // the menu from the screen's edges, and what stays free under it, at 1080p
constexpr float kDescTop = 16.f, kButtons = 60.f, kAsk = 146.f;   // above the description; the buttons' line with the room around it
constexpr int kMostRows = 13, kMostLines = 4;
constexpr uint32_t kBack = 0x16161AFF, kText = 0xE6E6EAFF, kDim = 0x85858FFF, kWhite = 0xFFFFFFFF, kSel = 0x2A2A31FF, kOff = 0x3B3B44FF, kTrack = 0x45454FFF, kSoft = 0xD5D5DCFF, kFaint = 0x62626CFF, kWell = 0x1E1E24FF, kWarn = 0xFF8B82FF;
int colour() { return std::max(1, std::min(4, settings.menuColor)); }
uint32_t tone() { static const uint32_t k[] = {0x8B6CF6FF, 0xE84A8FFF, 0x4F7DF0FF, 0xE2544CFF}; return k[colour() - 1]; }   // the look's accent colours
uint32_t light() { static const uint32_t k[] = {0xA48BFFFF, 0xFF7FB4FF, 0x86A8FFFF, 0xFF8B82FF}; return k[colour() - 1]; }  // ... and SOFT
uint32_t row() { static const uint32_t k[] = {0x54458DFF, 0x833658FF, 0x3A4C89FF, 0x803B3BFF}; return k[colour() - 1]; }     // the row you're on: tone() over kSel, white on it reads 6 to 1 and up

// ---- drawing ----------------------------------------------------------------------------------------------------------
enum { Regular, Medium, Title };
struct Face {  // text in one of the menu's own fonts (made with the theme: applyTheme, never while a frame is drawn)
    int keep = g_font;
    explicit Face(int which) { g_font = std::max(0, g_lookFont[which]); }
    ~Face() { g_font = keep; }
};
int tex(const std::string& name) {  // a picture in data\ui2
    static std::map<std::string, int> s_tex;
    auto at = s_tex.find(name);
    if (at == s_tex.end()) at = s_tex.emplace(name, loadTexture("ui2\\" + name + ".png")).first;
    return at->second;
}
size_t letters(const std::string& s) { size_t n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; }
std::string firstOf(const std::string& s, size_t n) {  // the first n letters
    size_t i = 0;
    for (; i < s.size(); ++i) if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80 && n-- == 0) break;
    return s.substr(0, i);
}
struct Pen {  // a box of the screen: its top left corner and how many window pixels one of our pixels is
    float ox, oy, k;
    float op = 1.f;
    float fx(float v) const { return v * k / g_winW; }
    float fy(float v) const { return v * k / g_winH; }
    float X(float v) const { return ox * g_winW + v * k; }  // in window pixels
    float Y(float v) const { return oy * g_winH + v * k; }
    uint32_t dim(uint32_t c) const { return WithA(c, uint32_t(float(c & 0xFF) * op)); }
    void box(float x, float y, float w, float h, uint32_t c) const { if (w > 0.f && h > 0.f) rect(ox + fx(x), oy + fy(y), fx(w), fy(h), dim(c)); }
    void frame(float x, float y, float w, float h, float t, uint32_t c) const { box(x, y, w, t, c); box(x, y + h - t, w, t, c); box(x, y + t, t, h - 2 * t, c); box(x + w - t, y + t, t, h - 2 * t, c); }
    RBox round(float x, float y, float w, float h, float top, float low) const {  // on whole pixels, the corners' radii above and below
        RBox b;
        b.x0 = std::round(X(x)), b.y0 = std::round(Y(y)), b.x1 = std::round(X(x + w)), b.y1 = std::round(Y(y + h));
        b.r[0] = b.r[1] = top * k, b.r[2] = b.r[3] = low * k;
        fitRadii(b);
        return b;
    }
    void pill(float x, float y, float w, float h, float r, uint32_t c) const { fillRounded(round(x, y, w, h, r, r), 0, dim(c), 0, 0); }
    void disc(float cx, float cy, float r, uint32_t c) const {  // as wide as it is tall, whatever the size
        const float d = std::max(2.f, std::round(r * 2.f * k)); RBox b;
        b.x0 = std::round(X(cx) - d * 0.5f), b.y0 = std::round(Y(cy) - d * 0.5f), b.x1 = b.x0 + d, b.y1 = b.y0 + d;
        for (float& v : b.r) v = d * 0.5f;
        fillRounded(b, 0, dim(c), 0, 0);
    }
    void corners(float x, float y, float w, float h, float r, uint32_t c) const {  // a picture's corners, covered in the colour behind it
        const RBox b = round(x, y, w, h, r, r);
        for (int i = 0; i < 4; ++i) { std::vector<float> q{i == 0 || i == 3 ? b.x0 : b.x1, i < 2 ? b.y0 : b.y1}; cornerArc(b, i, false, q); polyPx(q, Faded(dim(c))); }
    }
    void say(const std::string& s, float x, float cy, float size, uint32_t c, int align = 0) const {
        text(s, ox + fx(x), oy + fy(cy), fy(size), dim(c), align);
    }
    static float wide(const std::string& s, float size) {  // as the font in use really draws it
        if (s.empty()) return 0.f;
        const float k = unit() / g_winH;
        return textWidth(s, size * k) * g_winW / (k * g_winH);
    }
    static float unit() { return (settings.menuSize > 0.f ? settings.menuSize : 1.f) * kMock * g_winH / 1080.f; }
    static std::string cut(const std::string& s, float w, float size) {
        const float is = wide(s, size);
        if (is <= w) return s;
        size_t n = std::max<size_t>(1, size_t(float(letters(s)) * std::max(0.f, w) / is));
        auto to = [&](size_t many) { std::string o = firstOf(s, many); while (!o.empty() && o.back() == ' ') o.pop_back(); return o + "\xE2\x80\xA6"; };
        std::string out = to(n);
        while (n > 1 && wide(out, size) > w) out = to(--n);
        return out;
    }
    void pic(const std::string& n, float x, float y, float w, float h, float o = 1.f) const {
        const int id = tex(n);
        if (id < 0) return;
        g_drew = true;
        const float x0 = std::round(X(x)), y0 = std::round(Y(y));
        drawImage(id, x0 / g_winW, y0 / g_winH, (std::round(X(x + w)) - x0) / g_winW, (std::round(Y(y + h)) - y0) / g_winH, o * op);
    }
};
std::vector<std::string> fold(const std::string& s, float w, float size, size_t most) {  // words into lines no wider than w
    std::vector<std::string> out;
    std::string line, word;
    auto put = [&] {
        if (!line.empty() && Pen::wide(line + " " + word, size) > w) { out.push_back(line); line.clear(); }
        while (line.empty() && Pen::wide(word, size) > w) {  // a word longer than a line
            size_t n = letters(word);
            while (n > 1 && Pen::wide(firstOf(word, n), size) > w) --n;
            const std::string head = firstOf(word, n);
            if (head.size() >= word.size()) break;
            out.push_back(head);
            word.erase(0, head.size());
        }
        line += (line.empty() ? "" : " ") + word;
        word.clear();
    };
    for (char c : s + " ") { if (c == ' ' || c == '\n') { if (!word.empty()) put(); } else word += c; }
    if (!line.empty()) out.push_back(line);
    if (out.size() > most) { out.resize(most); out.back() = Pen::cut(out.back() + " ...", w, size); }
    return out;
}

// ---- the buttons' pictures ----------------------------------------------------------------------------------------------
#include "btnpics.inl"
const BtnPic* btnPic(std::string k, bool pad) {  // a controller's button, or a key; the other one when it has no such name
    for (char& c : k) c = char(toupper(static_cast<unsigned char>(c)));
    if (k == "\xE2\x97\x8B") k = "CIRCLE"; if (k == "\xE2\x9C\x95") k = "CROSS"; if (k == "\xE2\x86\x90 \xE2\x86\x92") k = "LEFT RIGHT"; if (k == "\xE2\x86\x92") k = "RIGHT";
    const int fam = util::padFamily(); const char* const mine = fam == 1 ? "ps|" : fam == 2 ? "sw|" : "xb|";
    auto it = kBtnPics.find((pad ? mine : "kb|") + k); if (it == kBtnPics.end()) it = kBtnPics.find((pad ? "kb|" : mine) + k);
    return it == kBtnPics.end() || tex(it->second.name) < 0 ? nullptr : &it->second;
}
std::vector<std::string> about(const Menu& m, const Item* cur, float w, float size, size_t most) {
    static std::string s_for;
    static float s_w = 0.f, s_k = 0.f;
    static size_t s_most = 0;
    static int s_font = -1;
    static std::vector<std::string> s_lines;
    std::string d = cur ? padWords(cur->desc) : "";
    if (!m.filter.empty()) d = "Filter: " + m.filter + ". " + d;
    if (cur && cur->badge == Badge::NA) d = "Not in this version of the game. " + d;
    if (d != s_for || w != s_w || settings.menuSize * g_winH != s_k || g_font != s_font || most != s_most) {
        s_for = d; s_w = w; s_k = settings.menuSize * g_winH; s_font = g_font; s_most = most;
        s_lines = fold(d, w, size, most);
    }
    return s_lines;
}
std::string headingOf(const Item& it) {  // a page's heading ("---- Name ----") without its dashes; "" for any other row
    if (it.type != Type::Info || it.label.size() < 11 || it.label.rfind("---- ", 0) != 0 || it.label.compare(it.label.size() - 5, 5, " ----") != 0) return "";
    return it.label.substr(5, it.label.size() - 10);
}
float glide(float to, int menu) {  // the highlight slides to its row; on another page, or far away, it's there at once
    static float s_at = 0.f;
    static int s_menu = -1;
    static double s_when = 0.0;
    const double now = util::now();
    const float dt = float(std::min(0.1, std::max(0.0, now - s_when)));
    if (menu != s_menu || std::fabs(to - s_at) > kRow * 2.5f || std::fabs(to - s_at) < 0.5f) s_at = to;
    else s_at += (to - s_at) * std::min(1.f, dt * 28.f);
    s_menu = menu, s_when = now;
    return s_at;
}

// ---- what just happened, and everything on the screen outside the menu: messages, button hints, car prompts and the gear. Each is one
// strip of the menu's own body and font. Sizes are pixels on a 1080p screen and don't grow with Menu Size.
float g_island = 0.f;
std::string g_islandText;
bool g_islandWarn = false;
void tickIsland(float dt) {
    std::lock_guard<std::mutex> lock(g_toastLock);
    for (Toast& t : g_toastList) t.shown += dt;
    g_toastList.erase(std::remove_if(g_toastList.begin(), g_toastList.end(), [](const Toast& t) { return t.shown >= t.life; }), g_toastList.end());
    const bool show = !g_toastList.empty() && !settings.cleanMode;
    if (show) {
        const Toast& t = g_toastList.back();  // the newest
        g_islandText = t.count > 1 ? t.text + util::fmt("  x%d", t.count) : t.text;
        g_islandWarn = t.warn;
    }
    g_island = show ? std::min(1.f, g_island + dt / 0.18f) : std::max(0.f, g_island - dt / 0.15f);
}
struct Place { float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f; bool on() const { return x1 > x0; } bool hits(float x, float y, float w, float h) const { return on() && x < x1 && x + w > x0 && y < y1 && y + h > y0; } };
Place g_menuAt, g_sideAt;  // the open menu and the window beside it, pixels at 1080p; draw() sets them
double g_dialSeen = -1.0;  // the speedometer is on the screen
Place placeOf(const Pen& p, float x, float y, float w, float h) { const float k = 1080.f / g_winH; return {p.X(x) * k, p.Y(y) * k, p.X(x + w) * k, p.Y(y + h) * k}; }
namespace hud {
constexpr float kSize = 16.f, kStrip = 36.f, kHint = 36.f, kEdge = 40.f, kRound = 10.f;
constexpr float kDialSize = 176.f, kDialLeft = 350.f, kDialFoot = 30.f;  // the speedometer: its size, from the left edge (the map ends at 333), from the bottom (as the map)
constexpr uint32_t kBody = kBack, kInk = kText, kDim = board::kDim, kLimit = 0xFF4A3DFF;
struct Scope {  // the menu's font, and nothing of the menu's fade or clipping
    TextScope theme{S(PRow)};
    Face face{Medium};
    float alpha = g_alpha;
    bool clip = g_clip.on;
    Scope() { g_alpha = 1.f; g_clip.on = false; }
    ~Scope() { g_alpha = alpha; g_clip.on = clip; }
};
Pen at(float ox, float oy, float op = 1.f) { Pen p{ox, oy, g_winH / 1080.f}; p.op = op; return p; }
float wide(const std::string& s, float size) { return textWidth(s, size / 1080.f) * g_winW * 1080.f / g_winH; }  // in our pixels, as the menu's font draws it
float inset() { return 14.f; }  // from a strip's edge to its words
uint32_t tint() { return light(); }  // a button without a picture
// A line of words and buttons. A button is its name in the menu's colour; the ones with a sign are drawn as it.
enum Sign { kWords, kGap, kCircle, kSquare, kCross, kTriangle, kUp, kDown, kLeft, kRight, kPic };
struct Bit { Sign sign; std::string s; uint32_t c; float w; const BtnPic* pic = nullptr; };
constexpr float kBtn = 24.f / 48.f;  // a button's picture is 48 px: 24 of ours
using Line = std::vector<Bit>;
void words(Line& v, const std::string& s, uint32_t c, float size = kSize) { if (!s.empty()) v.push_back({kWords, s, c, wide(s, size)}); }
void gap(Line& v, float w) { v.push_back({kGap, "", 0, w}); }
void buttons(Line& v, const std::string& keys) {  // "L1 + D-PAD RIGHT", "SPACE / CTRL", "CIRCLE"
    static const std::map<std::string, Sign> kSigns = {{"CIRCLE", kCircle}, {"SQUARE", kSquare}, {"CROSS", kCross}, {"TRIANGLE", kTriangle}, {"D-PAD UP", kUp}, {"D-PAD DOWN", kDown},
                                                       {"D-PAD LEFT", kLeft}, {"D-PAD RIGHT", kRight}, {"UP", kUp}, {"DOWN", kDown}};
    size_t from = 0;
    const bool pad = padHints();
    while (from <= keys.size()) {
        const size_t plus = keys.find(" + ", from), slash = keys.find(" / ", from), end = std::min(plus, slash);
        std::string k = keys.substr(from, end == std::string::npos ? end : end - from);
        const auto it = kSigns.find(k);
        if (k == "W A S D" && btnPic("W", false)) { for (const char* c : {"W", "A", "S", "D"}) { const BtnPic* b = btnPic(c, false); v.push_back({kPic, "", 0, b->w * kBtn, b}); } }
        else if (const BtnPic* b = btnPic(k, pad)) v.push_back({kPic, "", 0, b->w * kBtn, b});
        else if (it != kSigns.end()) v.push_back({it->second, "", tint(), kSize * 0.9f});
        else {
            if (k == "W A S D") k = "WASD";
            else if (k == "LEFT STICK") k = "LS";
            else if (k == "LEFT SHIFT") k = "Shift";
            else if (k.rfind("NUM ", 0) == 0) k = "Num " + k.substr(4);
            else if (k.size() > 2 && k != "WASD" && std::all_of(k.begin(), k.end(), [](unsigned char c) { return isupper(c); })) for (size_t i = 1; i < k.size(); ++i) k[i] = char(tolower(static_cast<unsigned char>(k[i])));  // SPACE: Space
            words(v, k, tint());
        }
        if (end == std::string::npos) break;
        gap(v, 5.f);
        words(v, end == plus ? "+" : "/", kDim);
        gap(v, 5.f);
        from = end + 3;
    }
}
float widthOf(const Line& v) { float w = 0.f; for (const Bit& b : v) w += b.w; return w; }
void stroke(const Pen& p, float x1, float y1, float x2, float y2, uint32_t c) { g_drew = true; ::drawLine(p.ox + p.fx(x1), p.oy + p.fy(y1), p.ox + p.fx(x2), p.oy + p.fy(y2), p.fy(1.7f), p.dim(c)); }
void sign(const Pen& p, Sign s, float cx, float cy, uint32_t c) {  // thin, the weight of the letters beside it
    const float r = kSize * 0.34f, t = 1.7f;
    if (s == kCircle) { p.pill(cx - r, cy - r, r * 2.f, r * 2.f, r, c); p.pill(cx - r + t, cy - r + t, (r - t) * 2.f, (r - t) * 2.f, r - t, kBody); }
    else if (s == kSquare) p.frame(cx - r * 0.9f, cy - r * 0.9f, r * 1.8f, r * 1.8f, t, c);
    else if (s == kCross) { stroke(p, cx - r * 0.85f, cy - r * 0.85f, cx + r * 0.85f, cy + r * 0.85f, c); stroke(p, cx - r * 0.85f, cy + r * 0.85f, cx + r * 0.85f, cy - r * 0.85f, c); }
    else if (s == kTriangle) { stroke(p, cx, cy - r, cx + r, cy + r * 0.8f, c); stroke(p, cx + r, cy + r * 0.8f, cx - r, cy + r * 0.8f, c); stroke(p, cx - r, cy + r * 0.8f, cx, cy - r, c); }
    else {  // an arrow: along dx, dy
        const float dx = s == kRight ? 1.f : s == kLeft ? -1.f : 0.f, dy = s == kDown ? 1.f : s == kUp ? -1.f : 0.f;
        stroke(p, cx - dx * r, cy - dy * r, cx + dx * r, cy + dy * r, c);
        stroke(p, cx + dx * r, cy + dy * r, cx + dx * r * 0.2f - dy * r * 0.75f, cy + dy * r * 0.2f - dx * r * 0.75f, c);
        stroke(p, cx + dx * r, cy + dy * r, cx + dx * r * 0.2f + dy * r * 0.75f, cy + dy * r * 0.2f + dx * r * 0.75f, c);
    }
}
void run(const Pen& p, const Line& v, float x, float cy) {
    for (const Bit& b : v) {
        if (b.sign == kPic) p.pic(b.pic->name, x, cy - b.pic->h * kBtn * 0.5f, b.w, b.pic->h * kBtn, 0.85f);
        else if (b.sign == kWords) p.say(b.s, x, cy, kSize, b.c);
        else if (b.sign != kGap) sign(p, b.sign, x + b.w * 0.5f, cy, b.c);
        x += b.w;
    }
}
// A message: a strip where the menu is: under it and as wide while it's open, else as wide as its words, at its edge below the game's health bars.
// `R1 + D-PAD UP` between ` ` is drawn as buttons.
void note(const std::string& all, float e, bool warn) {
    const Scope scope;
    const float k = g_winH / 1080.f, in = inset(), step = 22.f, menuW = kW * kMock * settings.menuSize, screen = g_winW / k;
    const uint32_t ink = warn ? kWarn : kInk;
    std::vector<Line> lines;
    const size_t q = all.find('`'), q2 = q == std::string::npos ? q : all.find('`', q + 1);
    if (q2 != std::string::npos) {
        Line l;
        std::string before = all.substr(0, q), after = all.substr(q2 + 1);  // the spaces around the buttons are ours
        while (!before.empty() && before.back() == ' ') before.pop_back();
        while (!after.empty() && after.front() == ' ') after.erase(0, 1);
        words(l, before, ink);
        if (!before.empty()) gap(l, 7.f);
        buttons(l, all.substr(q + 1, q2 - q - 1));
        if (!after.empty()) gap(l, 7.f);
        words(l, after, ink);
        lines.push_back(l);
    } else {
        for (const std::string& s : fold(all, (std::max(menuW, 340.f) - in * 2.f) * 0.97f, kSize, 4)) { Line l; words(l, s, ink); lines.push_back(l); }
    }
    float w = g_menuAt.on() ? menuW : 0.f;  // on its own it is only as wide as its words
    for (const Line& l : lines) w = std::max(w, widthOf(l) + in * 2.f);
    const float h = kStrip + step * float(std::max<size_t>(1, lines.size()) - 1);
    const bool rightSide = settings.menuSide == 1;
    float x = rightSide ? screen - kEdge - w : kEdge, y = 124.f;
    if (g_menuAt.on()) {
        x = rightSide ? g_menuAt.x1 - w : g_menuAt.x0;
        y = g_menuAt.y1 + 8.f;
        const bool dial = util::now() - g_dialSeen < 0.3 && x < kDialLeft + kDialSize + 8.f && x + w > kDialLeft - 8.f;
        if (y + h > 1080.f - (dial ? kDialFoot + kDialSize + 8.f : kFoot) || g_sideAt.hits(x, y, w, h)) {  // no room under it: beside it, below the window that is there
            x = rightSide ? g_menuAt.x0 - 8.f - w : g_menuAt.x1 + 8.f;
            y = g_sideAt.on() ? g_sideAt.y1 + 8.f : g_menuAt.y0;
        }
        x = std::max(8.f, std::min(x, screen - 8.f - w));
    }
    const Pen p = at(0.f, 0.f, e);
    p.pill(x, y, w, h, kRound, kBody);
    for (size_t i = 0; i < lines.size(); ++i) run(p, lines[i], x + in, y + kStrip * 0.5f + step * float(i));
}
}  // namespace hud

// ---- the menu ---------------------------------------------------------------------------------------------------------
const char* rowIcon(const Item& it) {  // the main menu's rows: their picture (data\ui\ic_*.png)
    static const std::pair<const char*, const char*> k[] = {{"Player", "person"}, {"Weapons", "target"}, {"Vehicle", "car"}, {"My Music", "music"}, {"Teleport", "pin"}, {"Spawner", "spawn"},
        {"World", "world"}, {"Unlocks", "unlock"}, {"Visuals", "eye"}, {"NPC Inspector", "people"}, {"Creator & Freecam", "camera"}, {"Builder", "build"},
        {"Sandbox", "fun"}, {"Favorites", "star"}, {"Settings", "gear"}, {"Search All", "search"}, {"Mission", "flag"}, {"Addons", "puzzle"}, {"Car Menu", "speed"}, {"Spawn a Car", "car"}, {"Mod Shop", "mod"}, {"My Garage", "garage"}, {"Repair & Protection", "shield"}, {"Boost & Tricks", "bolt"}, {"Performance", "speed"}, {"Car Controls", "key"}, {"Car HUD", "tune"}, {"Key Bindings", "keyboard"}, {"Quality of Life", "heart"}};
    for (const auto& [l, ic] : k) if (it.label == l || it.key == l) return ic;
    return nullptr;
}
// How many rows fit between the photo and the screen's foot with a full description under them: 13 up to Menu Size 0.80, 9 at 1.00.
float tall() { return (1080.f - kEdge - kFoot) / ((settings.menuSize > 0.f ? settings.menuSize : 1.f) * kMock); }  // the room, in the menu's own pixels
int rowsThatFit() { return std::max(4, std::min(kMostRows, int((tall() - kHead - kTitle - kDescTop - kLine * float(kMostLines) - kButtons) / kRow))); }
void chevron(const Pen& p, float x, float cy, bool left, uint32_t c) {  // 7 wide and 13 tall from x, one thin line with a sharp tip
    const float t = 0.8f, n = t * 0.7071f, m = t * 1.4142f, a = 0.9f, b = 6.1f, h = 5.3f;
    const float q[] = {a + n, -h - n, b + m, 0.f, a + n, h + n, a - n, h - n, b - m, 0.f, a - n, -h + n};
    std::vector<float> px; px.reserve(12);
    for (int i = 0; i < 6; ++i) px.push_back(p.X(left ? x + 7.f - q[i * 2] : x + q[i * 2])), px.push_back(p.Y(cy + q[i * 2 + 1]));
    polyPx(px, Faded(p.dim(c)));
}
void onOff(const Pen& p, float right, float cy, bool lit) {  // 42 x 25, the knob the same distance from every edge
    const float h = std::max(6.f, std::round(25.f * p.k)), w = std::round(42.f * p.k), in = std::max(1.f, std::round(3.f * p.k)), d = h - in * 2.f;
    RBox b; b.x1 = std::round(p.X(right)), b.x0 = b.x1 - w, b.y0 = std::round(p.Y(cy) - h * 0.5f), b.y1 = b.y0 + h;
    for (float& r : b.r) r = h * 0.5f;
    fillRounded(b, 0, p.dim(lit ? tone() : kOff), 0, 0);
    RBox c; c.x0 = lit ? b.x1 - in - d : b.x0 + in, c.x1 = c.x0 + d, c.y0 = b.y0 + in, c.y1 = c.y0 + d;
    for (float& r : c.r) r = d * 0.5f;
    fillRounded(c, 0, p.dim(kWhite), 0, 0);
}
float hint(const Pen& p, float x, float cy, const char* key, const std::string& what, float end) {  // a button and its word, quiet; where the next one goes
    const Face face(Regular);
    const BtnPic* b = btnPic(key, g_usingPad); const float k = 19.f / 48.f, bw = b ? b->w * k : Pen::wide(key, 16.f), room = end - x - bw - 8.f;
    if (room < 30.f) return x;
    if (b) p.pic(b->name, x, cy - b->h * k * 0.5f, bw, b->h * k, 0.5f); else p.say(key, x, cy, 16.f, kDim);
    const std::string s = Pen::cut(what, room, 16.f);
    p.say(s, x + bw + 8.f, cy, 16.f, kDim);
    return x + bw + 8.f + Pen::wide(s, 16.f) + 22.f;
}
uint32_t rareInk(const std::string& t, uint32_t plain) {  // a rare car's tier in its own colour (data/standouts.txt)
    if (t.rfind("GTA+", 0) == 0) return 0xFFC83DFF;
    if (t.rfind("Ultimate", 0) == 0) return 0xFF7FB4FF;
    if (t.rfind("One-time", 0) == 0) return 0x5FD9E6FF;
    if (t.rfind("Very rare", 0) == 0) return 0xA48BFFFF;
    if (t == "Rare" || t.find(" rare") != std::string::npos) return kSoft;
    return plain;
}
void drawRow(const Pen& p, const Item& it, float y, float tx, bool sel, bool icon, bool marked) {
    const float right = kW - kIn, cy = y + kRow * 0.5f, inner = right - tx;
    const bool off = it.badge == Badge::NA, info = it.type == Type::Info;
    const uint32_t soft = sel ? kSoft : kDim;
    if (const std::string head = headingOf(it); !head.empty()) { const Face face(Medium); p.say(Pen::cut(head, right - kIn, 16.f), kIn, y + kRow - 15.f, 16.f, sel ? kWhite : kDim); return; }
    if (icon) if (const char* ic = rowIcon(it)) {
        if (sel) p.pic(std::string("..\\ui\\ic_") + ic, kIn, cy - 11.f, 22.f, 22.f);
        else p.pic(std::string("..\\ui\\ic_") + ic, kIn, cy - 11.f, 22.f, 22.f, 0.66f);
    }
    if (marked) p.pill(16.f, cy - 8.f, 3.f, 16.f, 1.5f, light());  // a favorite
    float labelW = 0.f, used = 0.f;  // what the right end takes, the space before it included
    { const Face face(Medium); labelW = Pen::wide(it.label, 20.f); }
    const Face face(Regular);
    auto value = [&](std::string v, float extra) {  // cut so that both stay readable; the label keeps what the value leaves
        const float room = inner - extra - 16.f;
        return Pen::wide(v, 18.f) + labelW > room ? Pen::cut(v, std::max(room - labelW, room * 0.45f), 18.f) : v;
    };
    if (off) { p.say("N/A", right, cy, 16.f, kFaint, 2); used = Pen::wide("N/A", 16.f) + 16.f; }
    else if (it.type == Type::Toggle) { onOff(p, right, cy, it.b && *it.b); used = 58.f; }
    else if ((it.type == Type::Int || it.type == Type::Float) && (it.i || it.f)) {  // a slider: a thin track, the value after it in a place that doesn't move with every digit
        const float lo = it.type == Type::Int ? float(it.imin) : it.fmin, hi = it.type == Type::Int ? float(it.imax) : it.fmax, now = it.type == Type::Int ? float(*it.i) : *it.f;
        const float t = hi > lo ? std::clamp((now - lo) / (hi - lo), 0.f, 1.f) : 0.f;
        const std::string v = Pen::cut(valueText(it), 131.f, 18.f);
        const float slot = 59.f + 24.f * std::ceil(std::max(0.f, Pen::wide(v, 18.f) - 60.5f) / 24.f);
        const float track = std::clamp(inner - labelW - 18.f - slot - 13.f, 70.f, 130.f), x1 = right - slot - 13.f, x0 = x1 - track;
        p.pill(x0, cy - 2.5f, track, 5.f, 2.5f, kTrack);
        const float at = 8.5f + (track - 17.f) * t;  // the knob stays on the track, clear of the label and the value
        if (t > 0.f) p.pill(x0, cy - 2.5f, at, 5.f, 2.5f, kWhite);
        p.disc(x0 + at, cy, 8.5f, kWhite);
        p.say(v, right, cy, 18.f, soft, 2);
        used = slot + 13.f + track + 18.f;
    } else {
        std::string v = valueText(it);
        float x = right;
        if (it.type == Type::Link) { chevron(p, right - 7.f, cy, false, sel ? kWhite : kDim); x -= 20.f; }
        if (it.type == Type::List && !v.empty()) {  // a value between two chevrons
            v = value(v, 40.f);
            const float vw = Pen::wide(v, 18.f);
            chevron(p, right - 7.f, cy, false, soft); chevron(p, right - 40.f - vw, cy, true, soft);
            p.say(v, right - 20.f, cy, 18.f, sel ? kWhite : kText, 2);
            used = 40.f + vw + 16.f;
        } else {
            if (it.swatch) { p.pill(x - 40.f, cy - 11.f, 40.f, 22.f, 6.f, 0xFFFFFF50); p.pill(x - 39.f, cy - 10.f, 38.f, 20.f, 5.f, it.swatch()); x -= 50.f; }
            if (!v.empty()) { v = value(v, right - x); p.say(v, x, cy, 18.f, sel ? kWhite : rareInk(v, soft), 2); x -= Pen::wide(v, 18.f); }
            used = x < right ? right - x + 16.f : 0.f;
        }
    }
    const Face bold(Medium);
    p.say(Pen::cut(it.label, inner - used, 20.f), tx, cy, 20.f, off ? kFaint : sel ? kWhite : info ? kDim : kText);
}
void askText(const Pen& p) {  // something to type, in place of the rows
    const float h = kAsk, x = kList, w = kW - kList * 2.f, y = kHead + kTitle;
    p.pill(x, y, w, h, 14.f, kSel);
    { const Face face(Regular); p.say(Pen::cut(g_text.prompt, w - 28.f, 17.f), kIn, y + 27.f, 17.f, kSoft); }
    p.pill(kIn, y + 48.f, w - 28.f, 44.f, 8.f, kBack);
    {
        const Face face(Medium);
        textWithCaret(g_text.value, g_text.caret, g_text.all, std::fmod(util::now(), 1.06) < 0.53, p.ox + p.fx(kIn + 14.f), p.oy + p.fy(y + 70.f), p.fx(w - 56.f), p.fy(20.f), kWhite, 0xFFFFFF40);
    }
    float hx = hint(p, kIn, y + 119.f, "ENTER", "Save", kW - kIn);
    hint(p, hx, y + 119.f, "ESC", "Cancel", kW - kIn);
}
float drawPanel(const Pen& p) {  // returns how tall it is
    Frame& f = g_nav.back();
    Menu& m = get(f.menu);
    const int n = int(m.items.size()), vis = std::min(n, th::MaxVisible);
    if (n) clampScroll(f, n);  // Menu Size may just have changed how many rows there are
    const Item* cur = n ? &m.items[size_t(f.sel)] : nullptr;
    const float right = kW - kIn, listTop = kHead + kTitle, listH = kRow * float(std::max(1, vis));
    const bool asks = g_text.active && !g_text.live;

    // how tall: as many lines as the description has, on every page
    std::vector<std::string> lines;
    const int room = int((tall() - listTop - listH - kDescTop - kButtons) / kLine);
    { const Face face(Regular); lines = about(m, cur, kW - kIn * 2.f, 17.f, size_t(std::max(1, std::min(cur && cur->type == Type::Info ? 9 : 6, room)))); }
    const size_t rows = lines.size();
    const float descTop = listTop + listH + kDescTop, foot = descTop + kLine * float(rows) + 27.5f - (rows ? 0.f : 12.f), h = asks ? listTop + kAsk + kList : foot + 32.5f;

    // the panel under the photo: each has its own round corners, the photo's are in its picture
    const std::string photo = p.fx(kW) * g_winW > 500.f ? "banner2" : "banner1";
    const bool shown = tex(photo) >= 0;
    fillRounded(p.round(0.f, shown ? kHead : 0.f, kW, shown ? h - kHead : h, shown ? 0.f : 16.f, 16.f), 0, p.dim(kBack), 0, 0);
    if (shown) p.pic(photo, 0.f, 0.f, kW, kHead);

    // the page's name, the page before it, which row of how many
    const float ty = kHead + 36.8f, base = ty + 10.2f;
    const std::string count = n ? util::fmt("%d of %d", f.sel + 1, n) : std::string();
    float end = right;
    { const Face face(Regular); if (n) { p.say(count, right, base - 5.8f, 16.f, kDim, 2); end -= Pen::wide(count, 16.f) + 16.f; } }
    if (m.search) {  // what you type is beside the name
        const bool typing = g_text.active && g_text.live;
        const std::string& q = typing ? g_text.value : *m.search;
        float x = kIn;
        { const Face face(Title); p.say("Search", x, ty, 28.f, kText); x += Pen::wide("Search", 28.f) + 14.f; }
        const Face face(Regular);
        const float cy = base - 7.f;
        if (q.empty() && !typing) p.say("Type a name", x, cy, 19.f, kDim);
        textWithCaret(q, typing ? g_text.caret : q.size(), typing && g_text.all, typing && std::fmod(util::now(), 1.06) < 0.53, p.ox + p.fx(x), p.oy + p.fy(cy), p.fx(end - x), p.fy(19.f), kWhite, 0xFFFFFF40);
    } else {
        float x = kIn;
        { const Face face(Title); const std::string t = Pen::cut(f.menu == 0 ? std::string("Main Menu") : m.title, end - x, 28.f); p.say(t, x, ty, 28.f, kText); x += Pen::wide(t, 28.f) + 11.f; }
        const int up = g_nav.size() > 1 ? g_nav[g_nav.size() - 2].menu : 0;
        if (up != 0 && up != f.menu && end - x > 40.f) { const Face face(Regular); p.say(Pen::cut(get(up).title, end - x, 18.f), x, base - 6.5f, 18.f, kDim); }
    }

    if (asks) { askText(p); return h; }

    // the rows
    if (n == 0) { const Face face(Medium); p.say(m.filter.empty() && !m.search ? "Nothing here" : "Nothing by that name", kIn, listTop + kRow * 0.5f, 20.f, kDim); }
    else p.pill(kList, listTop + glide(float(f.sel - f.top) * kRow, f.menu), kW - kList * 2.f, kRow, 10.f, row());
    bool icons = false;
    for (int i = 0; i < vis && !icons; ++i) icons = (f.menu == 0 || f.menu == nocat::carmenu::root()) && rowIcon(m.items[size_t(f.top + i)]) != nullptr;
    for (int i = 0; i < vis; ++i) {
        const Item& it = m.items[size_t(f.top + i)];
        drawRow(p, it, listTop + kRow * float(i), icons ? kIn + 38.f : kIn, f.top + i == f.sel, icons, favorites::marked(f.menu, it));
    }
    if (n > vis) { const float track = listH - 12.f, thumb = std::max(30.f, track * float(vis) / float(n)); p.pill(kW - 8.f, listTop + 6.f + (track - thumb) * float(f.top) / float(n - vis), 3.f, thumb, 1.5f, kTrack); }

    // what the row does, then the buttons
    { const Face face(Regular); for (size_t i = 0; i < lines.size(); ++i) p.say(lines[i], kIn, descTop + 12.3f + kLine * float(i), 17.f, kDim); }
    const int fam = util::padFamily();
    float stop = right;
    if (jobs::busy()) { const Face face(Regular); p.say("Working\xE2\x80\xA6", right, foot, 16.f, light(), 2); stop -= Pen::wide("Working\xE2\x80\xA6", 16.f) + 16.f; }
    float hx = kIn; if (n) hx = hint(p, kIn, foot, g_usingPad ? (fam == 1 ? "CROSS" : fam == 2 ? "B" : "A") : "ENTER", "Select", stop);
    hx = hint(p, hx, foot, g_usingPad ? (fam == 1 ? "CIRCLE" : fam == 2 ? "A" : "B") : "BKSP", "Back", stop);
    if (cur && cur->onRight) hint(p, hx, foot, "RIGHT", cur->rightHint.empty() ? std::string("More") : cur->rightHint, stop);
    return h;
}

// ---- the window beside the menu: on the side with room, as tall as leaves a message its place under it ----------------------
bool beside(const Pen& p, float want, float* x, float* w) {
    const float gap = 10.f, edge = kEdge * 0.5f * g_winH / 1080.f, roomR = (g_winW - edge - p.X(kW)) / p.k - gap, roomL = (p.X(0.f) - edge) / p.k - gap;
    const bool left = settings.menuSide == 1 ? roomL >= std::min(want, roomR) : roomR < want && roomL > roomR;
    *w = std::min(want, left ? roomL : roomR);
    *x = left ? -gap - *w : kW + gap;
    return *w > 200.f;
}
float sideTall() { return tall() - 110.f / (std::max(0.5f, settings.menuSize) * kMock); }
// My Garage: the saved car you're on, turning in 3D (carview: drawn from the player's own game files; the game's own picture
// of its model until the first turn is ready, or if it can't be drawn)
bool garageWindow(const Pen& p) {
    const Frame& f = g_nav.back(); Menu& m = get(f.menu);
    if ((m.title != "My Garage" && m.title != "Replace a Car") || f.sel < 0 || f.sel >= int(m.items.size()) || m.items[size_t(f.sel)].type != Type::Action) { vsaved::nocatCarViewHide(); return false; }
    const std::string name = m.items[size_t(f.sel)].label;
    float x = 0.f, w = 0.f;
    if (name == "Save This Car" || name == "Save Changes" || name == "Save as Another Car" || !beside(p, 520.f, &x, &w)) { vsaved::nocatCarViewHide(); return false; }
    const std::vector<std::string> facts = vsaved::nocatFacts(name);
    const float in = 10.f, head = 58.f, factsH = facts.size() > 1 ? 22.f + 27.f * float(std::min<size_t>(4, facts.size() - 1)) : in;
    const float stage = std::min((w - in * 2.f) * 9.f / 16.f, sideTall() - head - factsH), h = head + stage + factsH;
    p.pill(x, 0.f, w, h, 16.f, kBack);
    g_sideAt = placeOf(p, x, 0.f, w, h);
    float end = x + w - 22.f;
    if (!facts.empty()) { const Face face(Regular); const std::string s = Pen::cut(facts[0], 170.f, 16.f); p.say(s, end, head * 0.5f + 2.f, 16.f, kDim, 2); end -= Pen::wide(s, 16.f) + 16.f; }
    { const Face face(Title); p.say(Pen::cut(name, end - x - 22.f, 23.f), x + 22.f, head * 0.5f + 1.f, 23.f, kText); }
    p.box(x + in, head, w - in * 2.f, stage, kWell);
    const float sx = std::round(p.X(x + in)), sy = std::round(p.Y(head)), sw = std::round(p.X(x + w - in)) - sx, sh = std::round(p.Y(head + stage)) - sy;
    if (vsaved::nocatCarView(name, sx / g_winW, sy / g_winH, sw / g_winW, sh / g_winH, float(g_winW), float(g_winH), p.op)) {
        g_drew = true;
    } else {  // building or loading (about 0.3 s), or it can't be drawn
        Card own;
        if (const Item& it = m.items[size_t(f.sel)]; it.thing) if (const auto fill = g_cardFill.find(it.thing->kind); fill != g_cardFill.end() && !fill->second(it.thing->id, &own)) own = Card{};
        if (own.tex >= 0) { const float ph = std::min(sh, sw / std::max(1.2f, own.aspect)), pw = std::min(sw, ph * std::max(1.2f, own.aspect)); g_drew = true; drawImage(own.tex, (sx + (sw - pw) * 0.5f) / g_winW, (sy + (sh - ph) * 0.5f) / g_winH, pw / g_winW, ph / g_winH, p.op); }
    }
    p.corners(x + in, head, w - in * 2.f, stage, 10.f, kBack);
    static const char* const kLabel[] = {"Stance", "Wheels", "Paint", "Parts"};
    for (int k = 0; k < 4 && size_t(k + 1) < facts.size(); ++k) {
        const float cy = head + stage + 25.f + 27.f * float(k);
        { const Face face(Regular); p.say(kLabel[k], x + 22.f, cy, 16.f, kDim); }
        const Face face(Medium); p.say(Pen::cut(facts[size_t(k + 1)], w - 44.f - 76.f, 16.f), x + 22.f + 76.f, cy, 16.f, kText);
    }
    return true;
}
void thingCard(const Pen& p) {  // the picture of the car, gun, person or thing you're on, its name and what kind it is under it
    Menu& m = get(g_nav.back().menu); const Frame& f = g_nav.back();
    const Item* it = f.sel >= 0 && f.sel < int(m.items.size()) ? &m.items[size_t(f.sel)] : nullptr;
    const auto fill = it && it->thing ? g_cardFill.find(it->thing->kind) : g_cardFill.end();
    Card c; float x = 0.f, w = 0.f;
    if (fill == g_cardFill.end() || !fill->second(it->thing->id, &c)) { g_cardShown = CardShown{}; return; }
    if (c.title.empty()) c.title = it->label;
    const std::string key = it->thing->kind + "|" + it->thing->id;
    if (c.loading && g_cardShown.key == key && g_cardShown.tex >= 0) c.tex = g_cardShown.tex;  // keep it while it reloads
    if (key != g_cardShown.key) g_cardShown = CardShown{key, c.tex, util::now()};
    else if (c.tex != g_cardShown.tex) g_cardShown.tex = c.tex, g_cardShown.since = util::now();
    const float come = std::min(1.f, float(util::now() - g_cardShown.since) / 0.20f), in = 10.f;
    if (!beside(p, kW, &x, &w)) return;
    std::string tags;
    for (const std::string& t : c.tags) if (!t.empty()) tags += (tags.empty() ? "" : "  \xC2\xB7  ") + t;
    const float under = tags.empty() ? 48.f : 74.f, aspect = std::clamp(c.aspect, 0.5f, 4.f);
    float iw = w - in * 2.f, ih = iw / aspect;
    if (const float most = sideTall() - in - under; ih > most) {  // a tall picture: a narrower window
        ih = most; iw = std::max(240.f, ih * aspect);
        const float now = std::min(w, iw + in * 2.f);
        if (x < 0.f) x += w - now;
        w = now, iw = w - in * 2.f;
    }
    const float h = in + ih + under;
    p.pill(x, 0.f, w, h, 16.f, kBack);
    g_sideAt = placeOf(p, x, 0.f, w, h);
    p.box(x + in, in, iw, ih, kWell);
    if (c.tex >= 0) {
        const float as = c.iconAspect > 0.f ? c.iconAspect : aspect, room = c.iconAspect > 0.f ? 0.86f : 1.f;  // inventory art stands in the middle, never stretched
        const float ph = std::min(ih * room, iw * room / as), pw = ph * as;
        const float x0 = std::round(p.X(x + in + (iw - pw) * 0.5f)), y0 = std::round(p.Y(in + (ih - ph) * 0.5f)), x1 = std::round(p.X(x + in + (iw + pw) * 0.5f)), y1 = std::round(p.Y(in + (ih + ph) * 0.5f));
        g_drew = true;
        drawImage(c.tex, x0 / g_winW, y0 / g_winH, (x1 - x0) / g_winW, (y1 - y0) / g_winH, p.op * come);
    } else if (c.loading || !c.note.empty()) { const Face face(Regular); p.say(Pen::cut(c.loading ? std::string("Loading\xE2\x80\xA6") : c.note, iw - 24.f, 16.f), x + w * 0.5f, in + ih * 0.5f, 16.f, kDim, 1); }
    p.corners(x + in, in, iw, ih, 10.f, kBack);
    { const Face face(Title); p.say(Pen::cut(c.title, w - 44.f, 22.f), x + 22.f, in + ih + 25.f, 22.f, kText); }
    if (!tags.empty()) { const Face face(Regular); p.say(Pen::cut(tags, w - 44.f, 16.f), x + 22.f, in + ih + 50.f, 16.f, kDim); }
}
void draw(float dt) {
    havePoly();  // finds the shape drawing the first time
    tickIsland(dt);
    th::MaxVisible = rowsThatFit();
    g_alpha = 1.f;
    g_clip.on = false;
    g_menuAt = g_sideAt = Place{};
    const TextScope plain(S(PRow));  // the theme's text settings; the fonts are ours (Face)
    const bool open = g_fade > 0.001f && !g_nav.empty(), asks = g_text.active && !g_text.live;
    if (open) {
        const float e = 1.f - (1.f - g_fade) * (1.f - g_fade), edge = kEdge * g_winH / 1080.f, wide = kW * Pen::unit(), slide = (1.f - e) * edge * 0.9f;
        const Pen p{std::round(settings.menuSide == 1 ? g_winW - wide - edge + slide : edge - slide) / g_winW, std::round(edge) / g_winH, Pen::unit(), e};
        const float h = drawPanel(p);
        g_menuAt = placeOf(p, 0.f, 0.f, kW, h);
        if (asks) vsaved::nocatCarViewHide();
        else if (!garageWindow(p)) thingCard(p);  // a saved car: its own window
    } else vsaved::nocatCarViewHide();  // carview lets go of everything at once
    if (g_island > 0.f) hud::note(g_islandText, 1.f - (1.f - g_island) * (1.f - g_island), g_islandWarn);
    g_menuBottom = open ? 1.f : 0.f;
}
}  // namespace board

void hudRow(const std::string& title, const std::vector<std::pair<std::string, std::string>>& v) {  // buttons and what they do, one line at the bottom; "Noclip 1.0x" before them
    using namespace board;
    const hud::Scope scope;
    const Pen p = hud::at(0.5f, 1.f);
    hud::Line l;
    const size_t sp = title.rfind(' ');
    if (sp != std::string::npos && sp + 1 < title.size() && isdigit(static_cast<unsigned char>(title[sp + 1]))) { hud::words(l, title.substr(0, sp), hud::kInk); hud::gap(l, 6.f); hud::words(l, title.substr(sp + 1), hud::kDim); }
    else hud::words(l, title, hud::kInk);
    for (const auto& it : v) {
        if (!l.empty()) hud::gap(l, 22.f);
        hud::buttons(l, it.first);
        hud::gap(l, 7.f);
        std::string what = it.second;
        if (!what.empty()) what[0] = char(toupper(static_cast<unsigned char>(what[0])));
        hud::words(l, what, hud::kInk);
    }
    const float in = hud::inset(), w = hud::widthOf(l) + in * 2.f, y = -hud::kEdge - hud::kHint, half = g_winW * 540.f / g_winH;
    float x = -w * 0.5f;
    if (g_menuAt.hits(x + half - 8.f, 1080.f + y, w + 16.f, hud::kHint)) x = settings.menuSide == 1 ? g_menuAt.x0 - half - 8.f - w : g_menuAt.x1 - half + 8.f;  // a long menu reaches down to it
    x = std::max(8.f - half, std::min(x, half - 8.f - w));
    p.pill(x, y, w, hud::kHint, hud::kRound, hud::kBody);
    hud::run(p, l, x + in, y + hud::kHint * 0.5f);
}
void hudPrompt(const std::string& keys, const std::string& what) {  // one offer, at the right edge: the buttons, then what they do
    using namespace board;
    const hud::Scope scope;
    const Pen p = hud::at(settings.menuSide == 1 ? 0.f : 1.f, 0.5f);
    hud::Line l;
    hud::buttons(l, keys);
    hud::gap(l, 8.f);
    hud::words(l, what, hud::kInk);
    const float in = hud::inset(), w = hud::widthOf(l) + in * 2.f, x = settings.menuSide == 1 ? hud::kEdge : -hud::kEdge - w;  // never on the menu's side
    float y = -hud::kStrip * 0.5f;
    if (g_sideAt.hits(settings.menuSide == 1 ? x : g_winW * 1080.f / g_winH + x, 540.f + y, w, hud::kStrip)) y = g_sideAt.y1 + 8.f - 540.f;  // under the window beside the menu
    p.pill(x, y, w, hud::kStrip, hud::kRound, hud::kBody);
    hud::run(p, l, x + in, y + hud::kStrip * 0.5f);
}
// The speedometer: a dark disc beside the game's map, as large as the map is tall. The speed in the middle, the gear under it, and the
// revs a thin band around them in the Menu Colour, red at the limit. The still parts are pictures (make_hud.py, which has the same
// numbers); what moves is drawn here: the band is whole in its picture, and a patch of the disc's colour hides what the revs haven't reached.
std::string g_gearDown, g_gearUp;  // the two buttons that shift, beside the gear (gearhint.cpp); empty: an automatic
void hudShift(const std::string& down, const std::string& up) { g_gearDown = down; g_gearUp = up; }
void hudGear(const std::string& gear, int speed, const char* unit, float revs) {
    using namespace board;
    const hud::Scope scope;
    constexpr float kAcross = hud::kDialSize, kLeft = hud::kDialLeft, kFoot = hud::kDialFoot, kDraw = 190.f;  // the last: the pictures' own size
    constexpr float kFrom = 135.f, kTurn = 270.f, kBand = 80.f, kHalf = 2.5f, kRad = 0.0174533f;
    const float K = g_winH / 1080.f;
    if (g_menuAt.hits(kLeft - 8.f, 1080.f - kFoot - kAcross - 8.f, kAcross + 16.f, kAcross) || g_sideAt.hits(kLeft - 8.f, 1080.f - kFoot - kAcross - 8.f, kAcross + 16.f, kAcross)) return;  // a long menu reaches down to it
    g_dialSeen = util::now();
    const Pen p{kLeft * K / g_winW, 1.f - (kFoot + kAcross) * K / g_winH, K * kAcross / kDraw};
    const bool limit = revs > 0.9f;
    const float at = kFrom + kTurn * std::max(0.f, std::min(1.f, revs)), cx = p.ox * g_winW + kDraw * 0.5f * p.k, cy = p.oy * g_winH + kDraw * 0.5f * p.k;  // the centre, in window pixels
    p.pic("hud_dial", 0.f, 0.f, kDraw, kDraw);
    p.pic(limit ? "hud_sweep0" : util::fmt("hud_sweep%d", std::max(1, std::min(4, settings.menuColor))).c_str(), 0.f, 0.f, kDraw, kDraw);
    if (havePoly() && at < kFrom + kTurn - 0.2f) {  // from the revs to the end of the band, a little wider than it
        const int n = std::max(1, int((kFrom + kTurn + 1.f - at) / 10.f) + 1);
        std::vector<float> px;
        for (int i = 0; i <= n; ++i) { const float a = (at + (kFrom + kTurn + 1.f - at) * float(i) / float(n)) * kRad; px.push_back(cx + std::cos(a) * (kBand + kHalf + 2.f) * p.k); px.push_back(cy + std::sin(a) * (kBand + kHalf + 2.f) * p.k); }
        for (int i = n; i >= 0; --i) { const float a = (at + (kFrom + kTurn + 1.f - at) * float(i) / float(n)) * kRad; px.push_back(cx + std::cos(a) * (kBand - kHalf - 2.f) * p.k); px.push_back(cy + std::sin(a) * (kBand - kHalf - 2.f) * p.k); }
        polyPx(px, kBack);
    }
    p.pic("hud_track", 0.f, 0.f, kDraw, kDraw);
    {   // where the revs are: a short white line across the band
        const float a = at * kRad, c = std::cos(a), sn = std::sin(a);
        g_drew = true;
        ::drawLine((cx + c * (kBand - 7.f) * p.k) / g_winW, (cy + sn * (kBand - 7.f) * p.k) / g_winH, (cx + c * (kBand + 5.f) * p.k) / g_winW, (cy + sn * (kBand + 5.f) * p.k) / g_winH, 2.f * p.k / g_winH, hud::kInk);
    }
    const float mid = kDraw * 0.5f;
    { const Face face(Title); p.say(util::fmt("%d", speed), mid, mid - 9.f, 52.f, hud::kInk, 1); }
    p.say(unit ? unit : "", mid, mid + 27.f, 14.f, hud::kDim, 1);
    p.say(gear, mid, mid + 64.f, 24.f, limit ? hud::kLimit : hud::kInk, 1);
    for (int side = 0; side < 2; ++side) {
        const std::string& k = side ? g_gearUp : g_gearDown;
        if (k.empty()) continue;
        hud::Line l;
        hud::buttons(l, k);
        const float w = hud::widthOf(l) * 0.8f, x = mid + (side ? 17.f : -17.f - w);
        hud::run(Pen{p.ox + p.fx(x), p.oy + p.fy(mid + 64.f), p.k * 0.8f, 0.9f}, l, 0.f, 0.f);
    }
}

