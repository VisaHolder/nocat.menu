// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// nocat.menu's interface: everything you see and how you move through it. Included by ui.cpp before tick().
// Two styles share it: the phone (a home screen of apps; every page is a list) and Classic (as mod menus look: a banner, a title
// bar, the rows, a footer, and what the row does in a box under it). Flat boxes; the pictures are ours (make_logo.py, make_banner.py). Sizes are pixels on a 1080p screen, times Menu Size. preview/new-mock.py draws the same
// without the game, from the numbers in this file.
namespace phone {
// Few colours, and all of them the logo's: purple is where you are, cyan is on, pink is yours (favorites).
constexpr uint32_t kInk = 0x0E0B16FF, kPaper = 0xFFFFFFFF, kText = 0xDAD6E6FF, kDim = 0x8F88A3FF, kBright = 0xB38CFFFF, kPurple = 0x6D33E8FF, kRed = 0xFF6B5EFF;
constexpr uint32_t kPink = 0xFF4D9EFF, kOn = 0x3EE0E8FF, kFaint = 0x625C75FF, kBand = 0x1B1628FF, kKey = 0xFFFFFF1E, kHead = 0x09070FFF, kEdge = 0x2B2340FF, kSoft = 0xB0AAC2FF, kSun = 0xFF2D85FF;
struct App { const char* key; const char* name; const char* icon; };
const App kApps[] = {
    {"Search All", "search", "search"}, {"Favorites", "favorites", "favorites"}, {"Player", "player", "player"}, {"Weapons", "weapons", "weapons"},
    {"Vehicle", "vehicle", "vehicle"}, {"Teleport", "teleport", "teleport"}, {"Spawner", "spawner", "spawner"}, {"World", "world", "world"},
    {"NPC Inspector", "npcs", "npc"}, {"Visuals", "visuals", "visuals"}, {"Creator & Freecam", "camera", "camera"}, {"Builder", "builder", "spooner"},
    {"Sandbox", "sandbox", "sandbox"}, {"Mission", "mission", "mission"}, {"Addons", "addons", "addons"}, {"Settings", "settings", "settings"},
};
const App* appFor(const Item& it) {
    for (const App& a : kApps) if (it.label == a.key || it.key == a.key) return &a;
    return nullptr;
}

// ---- drawing ----------------------------------------------------------------------------------------------------------
int tex(const char* name) {
    static std::map<std::string, int> s_tex;
    auto at = s_tex.find(name);
    if (at == s_tex.end()) at = s_tex.emplace(name, loadTexture(std::string("ui\\") + name + ".png")).first;
    return at->second;
}
float fade() { return g_fade; }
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
    uint32_t dim(uint32_t c) const { return WithA(c, uint32_t(float(c & 0xFF) * op)); }
    void box(float x, float y, float w, float h, uint32_t c) const { if (w > 0.f && h > 0.f) rect(ox + fx(x), oy + fy(y), fx(w), fy(h), dim(c)); }
    void frame(float x, float y, float w, float h, float t, uint32_t c) const { box(x, y, w, t, c); box(x, y + h - t, w, t, c); box(x, y + t, t, h - 2 * t, c); box(x + w - t, y + t, t, h - 2 * t, c); }
    void pill(float x, float y, float w, float h, float r, uint32_t c) const {
        RBox b;
        b.x0 = std::round(ox * g_winW + x * k); b.y0 = std::round(oy * g_winH + y * k);
        b.x1 = std::round(ox * g_winW + (x + w) * k); b.y1 = std::round(oy * g_winH + (y + h) * k);
        for (float& v : b.r) v = r * k;
        fitRadii(b);
        fillRounded(b, 0, dim(c), 0, 0);
    }
    void say(const std::string& s, float x, float cy, float size, uint32_t c, int align = 0) const { text(s, ox + fx(x), oy + fy(cy), fy(size), dim(c), align); }
    static float wide(const std::string& s, float size) { return float(letters(s)) * size * 0.55f; }  // one width for every letter
    static std::string cut(const std::string& s, float w, float size) {
        const size_t room = size_t(std::max(1.f, w / (size * 0.55f)));
        return letters(s) <= room ? s : firstOf(s, room > 2 ? room - 2 : 1) + "..";
    }
    void pic(const char* n, float x, float y, float w, float h, float o = 1.f) const {
        const int id = tex(n);
        if (id < 0) return;
        g_drew = true;
        drawImage(id, ox + fx(x), oy + fy(y), fx(w), fy(h), o * op);
    }
};
float unit() { return settings.menuSize * g_winH / 1080.f; }
std::vector<std::string> fold(const std::string& s, size_t width, size_t most) {  // words into lines of that many letters
    std::vector<std::string> out;
    std::string line, word;
    auto put = [&] { if (!line.empty() && letters(line) + 1 + letters(word) > width) { out.push_back(line); line.clear(); } line += (line.empty() ? "" : " ") + word; word.clear(); };
    for (char c : s + " ") { if (c == ' ' || c == '\n') { if (!word.empty()) put(); } else word += c; }
    if (!line.empty()) out.push_back(line);
    if (out.size() > most) { out.resize(most); out.back() = firstOf(out.back(), width - 2) + ".."; }
    return out;
}
std::string slug(const std::string& s) {  // "Health & Abilities" -> health_abilities
    std::string o;
    for (char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c >= 0x80 || isalnum(c)) o += char(c < 0x80 ? tolower(c) : c);
        else if (!o.empty() && o.back() != '_') o += '_';
    }
    while (!o.empty() && o.back() == '_') o.pop_back();
    return o;
}
std::string folder() {  // C:\nocat\player\wanted_level
    std::string p = "C:\\nocat";
    for (const Frame& f : g_nav) if (f.menu != 0) p += "\\" + slug(get(f.menu).title);
    return p;
}

// ---- where you are: Player / Wanted Level, the page itself in white ---------------------------------------------------------
void where(const Pen& p, float x, float cy, float size, float room) {
    std::string before, cur = "Home";
    const std::string* last = nullptr;
    for (const Frame& f : g_nav) {
        if (f.menu == 0) continue;
        if (last) before += *last + " / ";
        last = &get(f.menu).title;
    }
    if (last) cur = *last;
    if (!before.empty() && Pen::wide(before + cur, size) > room) {  // too long: only the page before stays, then none
        const size_t at = before.rfind(" / ", before.size() - 4);
        before = "../ " + (at == std::string::npos ? before : before.substr(at + 3));
        if (Pen::wide(before + cur, size) > room) before = "../ ";
    }
    cur = Pen::cut(cur, room - Pen::wide(before, size), size);
    p.say(before, x, cy, size, kDim);
    p.say(cur, x + Pen::wide(before, size), cy, size, kPaper);
}

// ---- the home screen --------------------------------------------------------------------------------------------------
constexpr int kCols = 4;
void layout(const Menu& m, std::vector<int>& grid, std::vector<int>& dock) {  // which rows are apps in the grid, which sit in the dock
    for (int i = 0; i < int(m.items.size()); ++i) {
        const std::string& k = m.items[size_t(i)].label;
        (k == "Search All" || k == "Favorites" || k == "Settings" ? dock : grid).push_back(i);
    }
}
bool atHome() { return on() && g_nav.size() == 1 && g_nav.back().menu == 0 && !g_pick; }

bool navigate() {  // arrows or d-pad over the apps, in every direction. True when it handled this frame's keys
    if (!atHome()) return false;
    Frame& f = g_nav.back();
    Menu& m = get(0);
    std::vector<int> grid, dock;
    layout(m, grid, dock);
    if (grid.empty() || dock.empty()) return false;
    if (menuKey(VK_OEM_2, VK_DIVIDE)) { search::open(true); return true; }
    static bool s_first = true;
    if (s_first) { s_first = false; f.sel = grid[0]; }
    const int before = f.sel, rows = (int(grid.size()) + kCols - 1) / kCols, nd = int(dock.size());
    const auto pos = std::find(grid.begin(), grid.end(), f.sel);
    const bool inDock = pos == grid.end();
    int row = inDock ? rows : int(pos - grid.begin()) / kCols;
    int col = inDock ? std::max(0, int(std::find(dock.begin(), dock.end(), f.sel) - dock.begin()) % nd) : int(pos - grid.begin()) % kCols;
    const int wide = inDock ? nd : kCols;
    if (g_btn[B_LEFT].fired) col = (col + wide - 1) % wide;
    if (g_btn[B_RIGHT].fired) col = (col + 1) % wide;
    if (g_btn[B_UP].fired || g_btn[B_DOWN].fired) {
        const int to = (row + (g_btn[B_UP].fired ? rows : 1)) % (rows + 1);
        if (to == rows) col = std::min(nd - 1, col * nd / kCols);
        else if (row == rows) col = std::min(kCols - 1, (col * 2 + 1) * kCols / (nd * 2));
        row = to;
    }
    f.sel = row == rows ? dock[size_t(std::min(col, nd - 1))] : grid[size_t(std::min(row * kCols + col, int(grid.size()) - 1))];
    if (f.sel != before) playSfx(SfxNav);
    if (g_btn[B_SELECT].pressed) { activate(m.items[size_t(f.sel)]); return true; }
    if (g_btn[B_BACK].pressed) pop();
    return true;
}
std::string clock() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return util::fmt("%d:%02d", t.wHour % 12 ? t.wHour % 12 : 12, t.wMinute);
}
void drawHome(const Pen& p) {
    Menu& m = get(0);
    const Frame& f = g_nav.back();
    std::vector<int> grid, dock;
    layout(m, grid, dock);
    SYSTEMTIME t;
    GetLocalTime(&t);
    static const char* kDays[] = {"sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday"};
    p.say(clock(), 40.f, 132.f, 100.f, kPaper);
    p.say(util::fmt("%s %02d/%02d", kDays[t.wDayOfWeek % 7], t.wMonth, t.wDay), 44.f, 198.f, 24.f, kDim);
    auto icon = [&](int idx, float cx, float cy) {
        const Item& it = m.items[size_t(idx)];
        const App* a = appFor(it);
        const bool sel = idx == f.sel;
        p.pic((std::string(sel ? "on_" : "app_") + (a ? a->icon : "addons")).c_str(), cx - 46.f, cy - 46.f, 92.f, 92.f);
        p.say(a ? a->name : Pen::cut(slug(it.label), 124.f, 20.f), cx, cy + 64.f, 20.f, sel ? kBright : kText, 1);
    };
    const bool four = grid.size() > 12;
    const float top = four ? 282.f : 296.f, pitch = four ? 132.f : 146.f;
    for (size_t i = 0; i < grid.size(); ++i) icon(grid[i], 86.f + 129.5f * float(i % kCols), top + pitch * float(i / kCols));
    p.box(40.f, 846.f, W - 80.f, 2.f, 0xFFFFFF30);
    for (size_t i = 0; i < dock.size(); ++i) icon(dock[i], W * (float(i) + 0.5f) / float(dock.size()), 906.f);
    if (f.sel >= 0 && f.sel < int(m.items.size())) {
        const Item& it = m.items[size_t(f.sel)];
        const auto lines = fold(it.desc, 44, 2);
        for (size_t i = 0; i < lines.size(); ++i) p.say(lines[i], 40.f, 752.f + 27.f * float(i), 20.f, kDim);
    }
}

// ---- a page: a listing, the way dir shows a folder --------------------------------------------------------------------
std::string button(int which) {  // 0 select, 1 back: the name on the pad or keyboard in use
    if (!g_usingPad) return which ? "Bksp" : "Enter";
    const int fam = util::padFamily();
    return fam == 1 ? (which ? "\xE2\x97\x8B" : "\xE2\x9C\x95") : fam == 2 ? (which ? "A" : "B") : which ? "B" : "A";
}
constexpr float kRow = 34.f, kSize = 22.f, kSmall = 18.f, kHint = 17.f;  // a row's height; the sizes of a row's text, the description, the key hints
constexpr float kWhere = 42.f, kMark = 15.f;                                // the where-am-I line; an on/off box
std::vector<std::string> about(const Menu& m, const Item* cur, size_t width) {
    static std::string s_for;
    static size_t s_w = 0;
    static std::vector<std::string> s_lines;
    std::string d = cur ? cur->desc : "";
    if (!m.filter.empty()) d = "filter \"" + m.filter + "\". " + d;
    if (cur && cur->badge == Badge::NA) d = "not in this version of the game. " + d;
    if (d != s_for || width != s_w) { s_for = d; s_w = width; s_lines = fold(d, width, cur && cur->type == Type::Info ? 9 : 6); }
    return s_lines;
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
float keyHint(const Pen& p, float x, float cy, const std::string& cap, const std::string& does, float end) {  // a key and what it does; returns where the next goes
    const float cw = Pen::wide(cap, kHint) + 14.f, dw = Pen::wide(does, kHint);
    if (x + cw + 8.f + dw > end) return x;
    p.box(x, cy - 12.f, cw, 24.f, kKey);
    p.say(cap, x + cw * 0.5f, cy, kHint, kText, 1);
    p.say(does, x + cw + 8.f, cy, kHint, kDim);
    return x + cw + 8.f + dw + 20.f;
}
// pad: how far the highlight reaches past the text on each side (the Classic window: to its edges). Returns where it ended.
float drawPage(const Pen& p, float x, float y, float w, float bottom, float kPad) {
    Frame& f = g_nav.back();
    Menu& m = get(f.menu);
    const int n = int(m.items.size()), vis = std::min(n, th::MaxVisible);
    const Item* cur = n ? &m.items[size_t(f.sel)] : nullptr;
    const float right = x + w;

    // where you are, and which row of how many
    const float wy = y + kWhere * 0.5f;
    const std::string count = util::fmt("%d/%d", n ? f.sel + 1 : 0, n);
    const float room = w - Pen::wide(count, kSmall) - 20.f;
    if (m.search) {  // Search All: what you type is the page
        const bool typing = g_text.active && g_text.live;
        const std::string& q = typing ? g_text.value : *m.search;
        const std::string head = "Search ";
        p.say(head, x, wy, kSize, kDim);
        const float tx = x + Pen::wide(head, kSize);
        if (q.empty() && !typing) p.say("type a name", tx, wy, kSize, kFaint);
        textWithCaret(q, typing ? g_text.caret : q.size(), typing && g_text.all, typing && std::fmod(util::now(), 1.06) < 0.53, p.ox + p.fx(tx), p.oy + p.fy(wy),
                      p.fx(room - Pen::wide(head, kSize)), p.fy(kSize), kPaper, 0xFFFFFF50);
    } else {
        where(p, x, wy, kSize, room);
    }
    if (n > vis) p.say(count, right, wy, kSmall, kFaint, 2);  // only where there is more than you see
    y += kWhere + 8.f;

    // the rows
    const float top = y;
    if (n == 0) { p.say(m.filter.empty() ? "nothing here" : "nothing by that name", x, y + kRow * 0.5f, kSize, kDim); y += kRow; }
    else p.box(x - kPad, top + glide(float(f.sel - f.top) * kRow, f.menu), w + kPad * 2.f, kRow, kPurple);
    for (int i = 0; i < vis; ++i, y += kRow) {
        const Item& it = m.items[size_t(f.top + i)];
        const bool sel = f.top + i == f.sel, off = it.badge == Badge::NA, info = it.type == Type::Info;
        const float cy = y + kRow * 0.5f;
        const uint32_t ink = sel ? kPaper : off || info ? kDim : kText, soft = sel ? kPaper : kDim;
        float used = 0.f;  // what the row's right end takes
        if (off) {
            p.say("n/a", right, cy, kSmall, soft, 2);
            used = Pen::wide("n/a", kSmall);
        } else if (it.type == Type::Toggle) {  // a box: full when on, empty when off
            const bool lit = it.b && *it.b;
            if (lit) p.box(right - kMark, cy - kMark * 0.5f, kMark, kMark, sel ? kPaper : kOn);
            else p.frame(right - kMark, cy - kMark * 0.5f, kMark, kMark, 2.f, sel ? kPaper : kFaint);
            used = kMark;
        } else {
            std::string v = valueText(it);
            if (it.type == Type::Link) {  // opens a page: an arrow, after what it's set to
                p.say(">", right, cy, kSize, sel ? kPaper : kFaint, 2);
                used = Pen::wide(">", kSize);
                if (!v.empty()) {
                    v = Pen::cut(v, w * 0.42f, kSize);
                    p.say(v, right - used - 10.f, cy, kSize, soft, 2);
                    used += 10.f + Pen::wide(v, kSize);
                }
            } else if (!v.empty()) {  // a value: its arrows show on the row you're on
                const bool arrows = sel && it.adjustable();
                v = Pen::cut(v, w * 0.46f - (arrows ? Pen::wide("<  >", kSize) : 0.f), kSize);
                if (arrows) v = "< " + v + " >";
                p.say(v, right, cy, kSize, it.adjustable() && !sel ? kText : soft, 2);
                used = Pen::wide(v, kSize);
            }
        }
        if (favorites::marked(f.menu, it)) p.box(x - kPad, y + 8.f, 4.f, kRow - 16.f, sel ? kPaper : kPink);
        p.say(Pen::cut(it.label, w - used - (used > 0.f ? 18.f : 0.f), kSize), x, cy, kSize, ink);
    }
    if (n > vis) {  // a long list: where its window is
        const float track = float(vis) * kRow, thumb = std::max(22.f, track * float(vis) / float(n));
        p.box(right + kPad - 3.f, top, 3.f, track, kKey);
        p.box(right + kPad - 3.f, top + (track - thumb) * float(f.top) / float(n - vis), 3.f, thumb, kDim);
    }

    // what the row does
    y += 8.f;
    const auto lines = about(m, cur, size_t(w / (kSmall * 0.495f)));
    for (size_t i = 0; i < lines.size(); ++i) p.say(lines[i], x, y + 23.f + 24.f * float(i), kSmall, kSoft);
    y += 24.f * float(std::max<size_t>(lines.size(), 2)) + 18.f;
    if (!settings.showHints && bottom <= 0.f && !jobs::busy()) return y + 4.f;

    // the keys
    const float hy = bottom > 0.f ? bottom - 16.f : y + 16.f;
    float end = right;
    if (jobs::busy()) { p.say("working...", right, hy, kHint, kBright, 2); end -= Pen::wide("working...", kHint) + 16.f; }
    if (settings.showHints) {
        const char* does = !cur || cur->type == Type::Info ? "select" : cur->type == Type::Link ? "open" : cur->type == Type::Toggle ? "switch" : "select";
        float hx = keyHint(p, x, hy, button(0), does, end);
        hx = keyHint(p, hx, hy, button(1), "back", end);
        if (cur && cur->adjustable() && cur->type != Type::Toggle) hx = keyHint(p, hx, hy, "\xE2\x86\x90 \xE2\x86\x92", "change", end);
        else if (cur && !cur->onRight && n > vis) hx = keyHint(p, hx, hy, "\xE2\x86\x90 \xE2\x86\x92", "page", end);  // a long list: a page at a time
        if (cur && cur->onRight) {
            const std::string what = cur->rightHint.empty() ? "more" : cur->rightHint;
            const float left = end - hx - Pen::wide("\xE2\x86\x92", kHint) - 22.f;
            if (left > kHint * 3.f) keyHint(p, hx, hy, "\xE2\x86\x92", Pen::cut(what, left, kHint), end);
        }
    }
    return hy + 16.f;
}
void askText(const Pen& p, float w, float cy) {  // something to type
    p.box(0.f, cy - 92.f, w, 184.f, kPaper);
    p.box(3.f, cy - 89.f, w - 6.f, 178.f, kInk);
    p.say(Pen::cut(g_text.prompt, w - 60.f, 23.f), 28.f, cy - 52.f, 23.f, kText);
    p.say(">", 28.f, cy - 4.f, 27.f, kPaper);
    textWithCaret(g_text.value, g_text.caret, g_text.all, std::fmod(util::now(), 1.06) < 0.53, p.ox + p.fx(52.f), p.oy + p.fy(cy - 4.f), p.fx(w - 84.f), p.fy(27.f), kBright,
                  0xFFFFFF50);
    p.say("Enter save   Esc cancel   Ctrl+V paste", 28.f, cy + 50.f, 20.f, kDim);
}

// ---- what just happened: the phone's island, or a line at the top of the screen ------------------------------------------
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
void drawIsland(const Pen& p, float cx, bool phoneOpen) {
    if (g_island <= 0.f) return;
    const float e = 1.f - (1.f - g_island) * (1.f - g_island), size = phoneOpen ? 21.f : 22.f;
    const auto lines = fold(g_islandText, phoneOpen ? 36 : 60, 3);
    size_t most = 0;
    for (const auto& l : lines) most = std::max(most, letters(l));
    const float w1 = float(most) * size * 0.55f + 84.f, h1 = 22.f + 27.f * float(std::max<size_t>(1, lines.size()));
    const float w = phoneOpen ? 118.f + (w1 - 118.f) * e : w1, h = phoneOpen ? 32.f + (h1 - 32.f) * e : h1, y = phoneOpen ? 24.f : 24.f - (h1 + 30.f) * (1.f - e);
    if (phoneOpen) p.pill(cx - w * 0.5f, y, w, h, std::min(h * 0.5f, 24.f), 0x000000FF);
    else { p.box(cx - w * 0.5f, y, w, h, 0x0E0B16F2); p.box(cx - w * 0.5f, y, 4.f, h, g_islandWarn ? kRed : kSun); }
    if (phoneOpen && e < 0.8f) return;
    p.pic("cat", cx - w * 0.5f + 18.f, y + h * 0.5f - 15.f, 30.f, 30.f);
    for (size_t i = 0; i < lines.size(); ++i)
        p.say(lines[i], cx - w * 0.5f + 62.f, y + h * 0.5f + 27.f * (float(i) - float(lines.size() - 1) * 0.5f), size, g_islandWarn ? kRed : kPaper);
}

// ---- Classic: banner, title bar, rows, footer, and what the row does in a box of its own -------------------------------
constexpr float kWinW = 600.f, kHeadH = 135.f, kIn = 22.f;  // its width, the banner (make_banner.py draws it for this box), text from its edges
constexpr float kCRow = 47.f, kCText = 26.f, kBarH = 46.f, kFootH = 34.f;
constexpr uint32_t kBlack = 0x0A0A0DFF, kBody = 0x141418F5, kNight = 0x111111FF;
std::string caps(std::string s) { for (char& c : s) if (static_cast<unsigned char>(c) < 0x80) c = char(toupper(static_cast<unsigned char>(c))); return s; }
uint32_t tone() { static const uint32_t k[] = {0x8E2DE2FF, 0xFF2E88FF, 0x5440E4FF, 0xE02470FF}; return k[std::max(1, std::min(4, settings.menuColor)) - 1]; }  // the switches, the same as the picture
void chevron(const Pen& p, float x, float cy, uint32_t c) { p.say("\xE2\x80\xBA", x, cy - 2.f, 32.f, c, 2); }
void arrowMark(const Pen& p, float cx, float cy, bool up, uint32_t c) {  // a small triangle of thin lines
    for (int i = 0; i < 6; ++i) { const float w = 2.f + float(up ? i : 5 - i) * 2.6f; p.box(cx - w * 0.5f, cy - 5.f + float(i) * 1.7f, w, 2.f, c); }
}
float drawClassic(const Pen& p) {
    Frame& f = g_nav.back();
    Menu& m = get(f.menu);
    const int n = int(m.items.size()), vis = std::min(n, th::MaxVisible);
    const Item* cur = n ? &m.items[size_t(f.sel)] : nullptr;
    const float w = kWinW, right = w - kIn;
    const std::string no = util::fmt("%d", std::max(1, std::min(4, settings.menuColor))), top_ = "banner" + no, pick = "select" + no;
    if (tex(top_.c_str()) >= 0) p.pic(top_.c_str(), 0.f, 0.f, w, kHeadH);
    else { p.box(0.f, 0.f, w, kHeadH, kSun); p.say("nocat", w * 0.5f, kHeadH * 0.5f, 70.f, kPaper, 1); }
    float y = kHeadH;

    // the title bar
    p.box(0.f, y, w, kBarH, kBlack);
    const float cy0 = y + kBarH * 0.5f;
    const std::string count = util::fmt("%d / %d", n ? f.sel + 1 : 0, n);
    const float room = w - kIn * 2.f - Pen::wide(count, 21.f) - 16.f;
    if (m.search) {
        const bool typing = g_text.active && g_text.live;
        const std::string& q = typing ? g_text.value : *m.search;
        const std::string headText = "SEARCH  ";
        p.say(headText, kIn, cy0, 22.f, kSun);
        const float tx = kIn + Pen::wide(headText, 22.f);
        if (q.empty() && !typing) p.say("type a name", tx, cy0, 22.f, kDim);
        textWithCaret(q, typing ? g_text.caret : q.size(), typing && g_text.all, typing && std::fmod(util::now(), 1.06) < 0.53, p.ox + p.fx(tx), p.oy + p.fy(cy0),
                      p.fx(room - Pen::wide(headText, 22.f)), p.fy(22.f), kPaper, 0xFFFFFF50);
    } else {
        p.say(Pen::cut(f.menu == 0 ? std::string("MAIN MENU") : caps(m.title), room, 22.f), kIn, cy0, 20.f, kPaper);
    }
    p.say(count, right, cy0, 19.f, 0x8C8C96FF, 2);
    y += kBarH;

    // the rows
    const float top = y;
    p.box(0.f, top, w, kCRow * float(std::max(1, vis)), kBody);
    if (n == 0) { p.say(m.filter.empty() ? "Nothing here" : "Nothing by that name", kIn, y + kCRow * 0.5f, kCText, kDim); y += kCRow; }
    else { const float at = top + glide(float(f.sel - f.top) * kCRow, f.menu); if (tex(pick.c_str()) >= 0) p.pic(pick.c_str(), 0.f, at, w, kCRow); else p.box(0.f, at, w, kCRow, tone()); }
    for (int i = 0; i < vis; ++i, y += kCRow) {
        const Item& it = m.items[size_t(f.top + i)];
        const bool sel = f.top + i == f.sel, off = it.badge == Badge::NA, info = it.type == Type::Info;
        const float cy = y + kCRow * 0.5f;
        const uint32_t ink = sel ? kPaper : off ? 0x6E6E78FF : info ? 0xA0A0AAFF : 0xE4E4EAFF, soft = sel ? kPaper : 0xA6A6B0FF;
        float used = 0.f;
        if (off) { p.say("N/A", right, cy, 19.f, sel ? soft : ink, 2); used = Pen::wide("N/A", 19.f); }
        else if (it.type == Type::Toggle) {  // a switch: lit and to the right when it's on
            const bool lit = it.b && *it.b;
            p.pill(right - 42.f, cy - 11.f, 42.f, 22.f, 11.f, sel ? (lit ? 0xFFFFFFFF : 0xFFFFFF50) : lit ? tone() : 0x3E3E46FF);
            p.pill(lit ? right - 20.f : right - 40.f, cy - 9.f, 18.f, 18.f, 9.f, sel && lit ? tone() : kPaper);
            used = 42.f;
        } else {
            std::string v = valueText(it);
            if (it.type == Type::Link) {
                chevron(p, right, cy, sel ? kPaper : 0x7C7C88FF);
                used = 14.f;
                if (!v.empty()) { v = Pen::cut(v, w * 0.40f, 21.f); p.say(v, right - used - 8.f, cy, 21.f, soft, 2); used += 8.f + Pen::wide(v, 21.f); }
            } else if (!v.empty()) {
                const bool arrows = sel && it.adjustable();
                v = Pen::cut(v, w * 0.46f - (arrows ? Pen::wide("<  >", kCText) : 0.f), kCText);
                if (arrows) v = "< " + v + " >";
                p.say(v, right, cy, kCText, soft, 2);
                used = Pen::wide(v, kCText);
            }
        }
        if (favorites::marked(f.menu, it)) p.box(0.f, y, 4.f, kCRow, tone());
        p.say(Pen::cut(it.label, w - kIn * 2.f - used - (used > 0.f ? 16.f : 0.f), kCText), kIn, cy, kCText, ink);
    }

    // more above or below: a thin bar at the right; under the rows only what's being worked on and the keys
    if (n > vis) { const float track = float(vis) * kCRow, thumb = std::max(28.f, track * float(vis) / float(n)); p.box(w - 3.f, top + (track - thumb) * float(f.top) / float(n - vis), 3.f, thumb, 0xFFFFFF60); }
    if (jobs::busy() || settings.showHints) {
        p.box(0.f, y, w, kFootH, kBlack);
        const float fy = y + kFootH * 0.5f;
        if (settings.showHints) { p.say(button(0) + " select", kIn, fy, 17.f, kDim); p.say(button(1) + " back", right, fy, 17.f, kDim, 2); }
        if (jobs::busy()) p.say("working...", w * 0.5f, fy, 18.f, kPaper, 1);
        y += kFootH;
    }

    // what the row does
    const auto lines = about(m, cur, size_t((w - kIn * 2.f) / (20.f * 0.475f)));
    if (!lines.empty()) {
        const float h = 26.f * float(lines.size()) + 20.f;
        p.box(0.f, y, w, h, kBody);
        p.box(0.f, y, w, 1.5f, 0x2C2C34FF);
        for (size_t i = 0; i < lines.size(); ++i) p.say(lines[i], kIn, y + 24.f + 26.f * float(i), 19.f, 0xA6A6B0FF);
        y += h;
    }
    return y;
}

// ---- a frame ----------------------------------------------------------------------------------------------------------
void bar(const Pen& p, float w, const std::string& title) {  // a window's title bar
    p.box(0.f, 0.f, w, 46.f, kPurple);
    p.pic("cat", 14.f, 9.f, 28.f, 28.f);
    p.say(title, 54.f, 23.f, 23.f, kPaper);
}
void draw(float dt) {
    havePoly();  // finds the shape drawing the first time
    tickIsland(dt);
    th::MaxVisible = on() ? 11 : 14;  // the Classic list has room for more
    g_alpha = 1.f;
    g_clip.on = false;
    TextScope mono(S(PRow));
    const bool open = g_fade > 0.001f && !g_nav.empty(), asks = g_text.active && !g_text.live;
    if (open && on()) {
        const Pen p{X(), Y(), unit()};
        const bool home = atHome();
        p.pic(home ? "phone_home" : "phone_page", 0.f, 0.f, W, H);
        p.say(clock(), 84.f, 41.f, 21.f, kPaper, 1);
        p.say("nocat", W - 84.f, 41.f, 21.f, kPaper, 1);
        if (home) drawHome(p);
        else drawPage(p, 34.f, 104.f, W - 68.f, H - 40.f, 14.f);
        if (asks) askText(Pen{p.ox + p.fx(12.f), p.oy, p.k}, W - 24.f, H * 0.45f);
        p.box(W * 0.5f - 62.f, H - 24.f, 124.f, 4.f, 0xFFFFFF90);
        drawIsland(p, W * 0.5f, true);
        if (!home && !asks) drawCard(get(g_nav.back().menu), g_nav.back(), menuX(), menuWidth(), menuY());
    } else if (open) {
        const float e = 1.f - (1.f - g_fade) * (1.f - g_fade);
        const float edge = 40.f * (g_winH / 1080.f) / g_winW, wide = kWinW * unit() / g_winW;
        const Pen p{settings.menuSide == 1 ? 1.f - wide - edge + (1.f - e) * 0.02f : edge - (1.f - e) * 0.02f, 40.f / 1080.f, unit(), e};
        const float s_h = drawClassic(p);
        if (asks) askText(p, kWinW, s_h * 0.5f);
        else drawCard(get(g_nav.back().menu), g_nav.back(), p.ox, p.fx(kWinW), p.oy);
    }
    if (!(open && on())) drawIsland(Pen{0.5f, 0.f, 0.58f * g_winH / 1080.f}, 0.f, false);  // a small line at the top
    g_menuBottom = open ? 1.f : 0.f;
}

// ---- the first start: phone or classic? --------------------------------------------------------------------------------
int g_pickSel = 0;
double g_pickIn = -1.0;
bool asking() { return settings.menuStyle == 0 && g_pickIn >= 0.0; }
bool ask(double now) {  // once you're in the world. True while it has the keys
    if (settings.menuStyle != 0 || (g_pickIn < 0.0 && !game::me().valid() && !g_btn[B_TOGGLE].pressed && !g_pressedNow['P'])) return false;
    if (g_pickIn < 0.0) g_pickIn = now;
    pads::block(pads::kBlockMenuKeys | VH_BLOCK_PAD_NAV);
    if (g_btn[B_LEFT].fired || g_btn[B_RIGHT].fired) { g_pickSel ^= 1; playSfx(SfxNav); }
    if (g_btn[B_SELECT].pressed) {
        setMenuStyle(g_pickSel + 1);
        settingsm::save();
        g_pickIn = -1.0;
        open();
    }
    return true;
}
void drawPicker() {
    havePoly();
    const float w = 1000.f, h = 640.f, k = g_winH / 1080.f;
    g_alpha = 1.f;
    g_clip.on = false;
    TextScope mono(S(PRow));
    const Pen p{0.5f - w * 0.5f * k / g_winW, 0.5f - h * 0.5f * k / g_winH, k};
    rect(0.f, 0.f, 1.f, 1.f, 0x000000A0);
    p.box(-2.f, -2.f, w + 4.f, h + 4.f, 0x3B2A63FF);
    p.box(0.f, 0.f, w, h, kInk);
    bar(p, w, "nocat");
    p.say("How do you want your menu?", 36.f, 86.f, 28.f, kPaper);
    for (int i = 0; i < 2; ++i) {
        const bool sel = i == g_pickSel;
        const float bx = i ? 516.f : 36.f, by = 128.f, bw = 448.f, bh = 420.f;
        p.box(bx, by, bw, bh, 0x1A1526FF);
        const Pen q{p.ox, p.oy, p.k, sel ? 1.f : 0.45f};
        if (i == 0) {  // a small phone
            const float px = bx + 134.f, py = by + 24.f, s = 180.f / W;
            q.pic("phone_page", px, py, 180.f, H * s);
            for (int a = 0; a < 12; ++a)
                q.pic((std::string(a == 2 ? "on_" : "app_") + kApps[2 + a].icon).c_str(), px + 15.f + 39.f * float(a % 4), py + 64.f + 46.f * float(a / 4), 32.f, 32.f);
            q.say(clock(), px + 14.f, py + 42.f, 28.f, kPaper);
        } else {  // a small window
            const float px = bx + 74.f, py = by + 50.f;
            q.box(px - 1.f, py - 1.f, 302.f, 262.f, 0x3B2A63FF);
            q.box(px, py, 300.f, 260.f, kInk);
            q.box(px, py, 300.f, 66.f, kHead);
            q.pic("logo_word", px + 12.f, py + 7.f, 146.f, 50.f);
            q.box(px, py + 61.f, 300.f, 2.f, kPink);
            q.box(px, py + 64.f, 300.f, 2.f, kOn);
            static const char* kRows[] = {"Player", "Weapons", "Vehicle", "Teleport", "Spawner", "World"};
            for (int r = 0; r < 6; ++r) {
                if (r == 2) q.box(px, py + 78.f + 28.f * float(r), 300.f, 26.f, kPurple);
                q.say(kRows[r], px + 14.f, py + 91.f + 28.f * float(r), 17.f, r == 2 ? kPaper : kText);
                q.say(">", px + 286.f, py + 91.f + 28.f * float(r), 17.f, r == 2 ? kPaper : kFaint, 2);
            }
        }
        p.box(bx, by + bh - 62.f, bw, 62.f, sel ? kPurple : 0x261E38FF);
        p.say(i ? "Classic" : "Phone", bx + 20.f, by + bh - 31.f, 26.f, sel ? kPaper : kText);
        p.say(i ? "a simple list" : "apps on a phone", bx + bw - 20.f, by + bh - 31.f, 19.f, sel ? 0xFFFFFFC0 : kDim, 2);
    }
    p.say("\xE2\x86\x90 \xE2\x86\x92 choose   " + button(0) + " pick   change it any time in settings", 36.f, 594.f, 21.f, kDim);
}
}  // namespace phone

void setMenuStyle(int style) {
    settings.menuStyle = style == 2 ? 2 : 1;
    g_snap = true;
}
