// Always Show: the game's own health, stamina, focus, cash and bank stay on screen. KeepMyHUD by neocromicon, 17d7d12 (MIT),
// src/components.rs and schema.rs, from Rust. The game asks for every part of its display "is there a reason to show it?"; for
// the chosen parts the answer is yes. Its reasons to hide one are asked as always and still win.
constexpr uint32_t kHudNode = 0x4DDA0F0, kHudRule = 0x4DDA160;   // a part (node, context); one of its reasons (rule, context)
constexpr uint32_t kHudAll = 0x78AEED0, kHudAsked = 0xA02D008;   // every part; the contexts they ask about
constexpr uint32_t kVtOr = 0x61B0E60, kVtOrKept = 0x61B0EB0, kVtOne = 0x61A71E0, kVtContext = 0x61A7140;
constexpr uint8_t kHudNodeIs[] = {65, 87, 65, 86, 65, 85, 65, 84, 86, 87, 83, 72, 131, 236, 32, 139, 121, 8, 68, 15, 183, 113, 24, 72, 137, 206, 77, 133, 246, 116, 43, 76};
constexpr uint8_t kHudRuleIs[] = {72, 139, 1, 76, 141, 5, 54, 0, 0, 0, 72, 139, 64, 56, 76, 57, 192, 15, 132, 41, 0, 0, 0, 76, 141, 5, 18, 1, 0, 0, 76, 57};
constexpr uint32_t kCtxA = 0x1E98871D, kCtxB = 0xA2299E97;       // the two contexts every "show" rule asks about

enum { kCash, kBank, kHealth, kStamina, kFocus, kAround, kParts };  // kAround: what health, stamina and focus sit in
struct Rule { uint32_t target, vtable; uint16_t children; uint32_t one; };
struct Part { uint32_t slot; int show, rules; Rule rule[3]; int context[2]; int bits; };
constexpr Part kPart[kParts] = {
    {5, 0, 1, {{4, kVtOr, 14, 0}}, {6, 7}, 1 << kCash},
    {7, 1, 2, {{2, kVtOr, 1, 0}, {4, kVtOr, 13, 0}}, {5, 6}, 1 << kBank},
    {62, 1, 2, {{2, kVtOr, 5, 0}, {4, kVtOr, 10, 0}}, {3, 4}, 1 << kHealth},
    {63, 2, 3, {{2, kVtOr, 3, 0}, {8, kVtOr, 2, 0}, {4, kVtOr, 11, 0}}, {3, 4}, 1 << kStamina},
    {60, 2, 3, {{2, kVtOr, 6, 0}, {8, kVtOne, 0, 2940582067u}, {4, kVtOr, 9, 0}}, {4, 5}, 1 << kFocus},
    {59, 1, 2, {{2, kVtOr, 32, 0}, {4, kVtOrKept, 11, 0}}, {3, 4}, 1 << kHealth | 1 << kStamina | 1 << kFocus},
};
bool g_show[5] = {};
int g_showBits = 0;                          // the parts that are held now
std::atomic<int> g_showLive{0};
std::atomic<int> g_scopes{0};                // threads that are inside one of these parts
std::atomic<uint32_t> g_shown[kParts] = {};  // how often a part got its yes
struct Held { int part; uintptr_t node, rule, context; };
__thread Held t_held = {-1, 0, 0, 0};
__thread bool t_inRule = false;
using HudAsk = uintptr_t (*)(uintptr_t, uintptr_t);
HudAsk g_hudNode = nullptr, g_hudRule = nullptr;

template <class T> T raw(uintptr_t p) { return *reinterpret_cast<const T*>(p); }  // inside a guard
int partOf(uint32_t slot) { for (int i = 0; i < kParts; ++i) if (kPart[i].slot == slot) return i; return -1; }
// The part's own "show" rule, 0 unless everything about it is as it was when this was found out.
uintptr_t showRule(uintptr_t node, int part) {
    NC_TRY {
        const uintptr_t b = base();
        const Part& p = kPart[part];
        const uintptr_t all = raw<uintptr_t>(b + kHudAll);
        if (!all || raw<uintptr_t>(all + 0x20 + p.slot * 8) != node || raw<uint32_t>(node + 0xC) != p.slot) return 0;
        const uintptr_t rules = raw<uintptr_t>(node + 0x10);
        if (raw<uint32_t>(node + 8) != 8 || raw<uint16_t>(node + 0x18) != p.rules || !rules) return 0;
        uintptr_t show = 0, list = 0;
        for (int i = 0; i < p.rules; ++i) {
            const Rule& r = p.rule[i];
            const uintptr_t entry = raw<uintptr_t>(rules + i * 8);
            if (!entry || raw<uint32_t>(entry) != r.target) return 0;
            const uintptr_t rule = raw<uintptr_t>(entry + 8);
            if (!rule || raw<uintptr_t>(rule) != b + r.vtable) return 0;
            if (r.children ? raw<uint16_t>(rule + 0x10) != r.children || !raw<uintptr_t>(rule + 8) : raw<uint32_t>(rule + 8) != r.one) return 0;
            if (i == p.show) show = rule, list = raw<uintptr_t>(rule + 8);
        }
        if (part == kAround) {
            const uintptr_t kids = raw<uintptr_t>(node + 0x20);
            if (raw<uint16_t>(node + 0x28) != 4 || !kids) return 0;
            const uint32_t slots[4] = {62, 64, 63, 60};
            for (int i = 0; i < 4; ++i) {
                const uintptr_t kid = raw<uintptr_t>(kids + i * 8);
                if (!kid || raw<uint32_t>(kid + 0xC) != slots[i] || raw<uintptr_t>(all + 0x20 + slots[i] * 8) != kid) return 0;
            }
        }
        const uintptr_t asked = raw<uintptr_t>(b + kHudAsked), table = asked ? raw<uintptr_t>(asked + 8) : 0;
        if (!table || !list) return 0;
        const uint32_t total = raw<uint16_t>(asked + 0x10), names[2] = {kCtxA, kCtxB};
        for (int i = 0; i < 2; ++i) {
            const uintptr_t c = raw<uintptr_t>(list + p.context[i] * 8);
            if (!c || raw<uintptr_t>(c) != b + kVtContext || raw<uint32_t>(c + 8) != names[i]) return 0;
            const uint32_t at = raw<uint32_t>(c + 0xC);
            if (at >= total || raw<uint32_t>(table + at * 8) != names[i]) return 0;
        }
        return show;
    } NC_EXCEPT(0) { return 0; }
    return 0;
}

// More parts: the clock, the compass, the weapon with its ammo and the car's readout. leaverets-qol by leaveret, e9ae0ff (MIT),
// src/permanent_hud.cpp. For these the answer is written after the game's own; what they sit in is only opened when it is hidden.
// Never while the game hides its whole display (scenes, menus) or the map.
struct More { uint32_t slot, parent, state; int bit; };
constexpr More kMore[] = {{116, 0, 1, 1 << 5}, {76, 0, 4, 1 << 6}, {88, 0, 4, 1 << 7}, {1, 38, 4, 1 << 8}, {2, 38, 4, 1 << 8}, {31, 68, 4, 1 << 9}};
constexpr int kMoreBits = 0x3E0, kMores = int(std::size(kMore));
constexpr uint32_t kHideAll = 0x85FE15E5, kHideMap = 0xE3EEEB5E, kClockModel = 0x74F8B18, kClockNow = 0x23B1790;
constexpr uint8_t kClockNowIs[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x8D, 0x7C, 0x24, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x89};
int g_clock = 0;                                // 0 off, 1 by the minimap, 2 in the corner
bool g_compass = false, g_gunInfo = false, g_carInfo = false;
std::atomic<int> g_moreLive{0};
std::atomic<uint32_t> g_moreShown[kMores] = {};
int moreWanted() { return (g_clock == 1) << 5 | (g_clock == 2) << 6 | int(g_compass) << 7 | int(g_gunInfo) << 8 | int(g_carInfo) << 9; }
void more(uintptr_t node, int live) {  // after the game's own answer
    const uint32_t slot = *reinterpret_cast<const uint32_t*>(node + 0xC);
    uint32_t& state = *reinterpret_cast<uint32_t*>(node + 4);
    for (int i = 0; i < kMores; ++i) if (kMore[i].bit & live) {
        if (slot == kMore[i].slot) { state = kMore[i].state; ++g_moreShown[i]; return; }
        if (kMore[i].parent && slot == kMore[i].parent) { if (state & 0xA) state = 4; return; }
    }
}
bool hudHidden() {  // true too when it can't be told
    NC_TRY {
        const uintptr_t asked = *reinterpret_cast<const uintptr_t*>(base() + kHudAsked), table = asked ? *reinterpret_cast<const uintptr_t*>(asked + 8) : 0;
        const uint32_t total = asked ? *reinterpret_cast<const uint16_t*>(asked + 0x10) : 0;
        if (!table || !total || total > 2048) return true;
        for (uint32_t i = 0; i < total; ++i) {
            const uint32_t* const e = reinterpret_cast<const uint32_t*>(table + i * 8);
            if ((e[0] == kHideAll || e[0] == kHideMap) && e[1]) return true;
        }
        return false;
    } NC_EXCEPT(0) { return true; }
    return true;
}
void moreTick(double now) {
    static double s_next = 0;
    static int s_was = 0;
    const int want = g_showBits & kMoreBits;
    if (!want) { g_moreLive = s_was = 0; return; }
    if (want == s_was && now < s_next && now > s_next - 1) return;
    s_was = want;
    s_next = now + 0.1;
    const bool hidden = hudHidden() || CAM::IS_SCREEN_FADED_OUT();
    static double s_clock = 0;
    if (!hidden && (want & 3 << 5) && (now >= s_clock || now < s_clock - 1)) {  // the clock only keeps time while the game shows it
        s_clock = now + 0.25;
        static const bool s_known = codeIs(kClockNow, kClockNowIs, sizeof kClockNowIs);
        const uintptr_t model = s_known ? get<uintptr_t>(base() + kClockModel) : 0;
        if (model) { NC_TRY { reinterpret_cast<void (*)(uintptr_t)>(base() + kClockNow)(model); } NC_EXCEPT(0) { } }
    }
    g_moreLive = hidden ? 0 : want;
}
uintptr_t onHudNode2(uintptr_t node, uintptr_t context);
uintptr_t onHudNode(uintptr_t node, uintptr_t context) {
    const Inside in;
    const uintptr_t v = onHudNode2(node, context);
    if (const int live = g_moreLive) more(node, live);
    return v;
}
uintptr_t onHudNode2(uintptr_t node, uintptr_t context) {
    const int live = g_showLive;
    const int part = live ? partOf(*reinterpret_cast<const uint32_t*>(node + 0xC)) : -1;
    const bool ours = part >= 0 && (kPart[part].bits & live);
    if (!ours && !g_scopes) return g_hudNode(node, context);
    const Held before = t_held;
    Held h = {-1, 0, 0, 0};  // a part inside a part: the outer one doesn't count for it
    if (ours && before.part < 0 && !t_inRule) if (const uintptr_t r = showRule(node, part)) h = {part, node, r, context};
    t_held = h;
    ++g_scopes;
    const uintptr_t v = g_hudNode(node, context);
    --g_scopes;
    t_held = before;
    return v;
}
uintptr_t onHudRule(uintptr_t rule, uintptr_t context) {
    const Inside in;
    if (!g_scopes || t_held.part < 0 || t_inRule) return g_hudRule(rule, context);
    const Held h = t_held;
    t_inRule = true;
    const uintptr_t v = g_hudRule(rule, context);  // the game's own answer first
    t_inRule = false;
    if ((v & 0xFF) || rule != h.rule || context != h.context || !(kPart[h.part].bits & g_showLive) || showRule(h.node, h.part) != rule) return v;
    ++g_shown[h.part];
    return (v & ~uintptr_t(0xFF)) | 1;
}
Front g_hudFront[] = {
    {kHudNode, kHudNodeIs, sizeof kHudNodeIs, reinterpret_cast<void*>(&onHudNode), reinterpret_cast<void**>(&g_hudNode), 0},
    {kHudRule, kHudRuleIs, sizeof kHudRuleIs, reinterpret_cast<void*>(&onHudRule), reinterpret_cast<void**>(&g_hudRule), 0},
};
int showWanted() { int bits = 0; for (int i = 0; i < 5; ++i) bits |= int(g_show[i]) << i; return bits | moreWanted(); }
bool showPut(int bits) {
    if (!g_showBits) {
        constexpr uint32_t kAsks[][2] = {{0x61B0E98, 0x4DDA1A0}, {0x61A7178, 0x4DDA220}, {0x61B0EE8, 0x1F6AF30}, {0x61A7218, 0x4DDA220}};
        for (const auto& a : kAsks) if (!base() || get<uintptr_t>(base() + a[0]) != base() + a[1]) return util::log("screen: the display's rules aren't what's expected (0x%X)", a[0]), false;
        if (!putIn(g_hudFront, int(std::size(g_hudFront)))) return false;
    }
    g_showLive = g_showBits = bits;
    return true;
}
void showNone() { std::fill(std::begin(g_show), std::end(g_show), false); g_clock = 0; g_compass = g_gunInfo = g_carInfo = false; }
void showOff() {
    if (!g_showBits) return;
    g_showLive = g_showBits = g_moreLive = 0;
    takeOut(g_hudFront, int(std::size(g_hudFront)));
}
