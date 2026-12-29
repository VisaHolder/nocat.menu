// Scopes in Third Person. NoForcedScope by Peron4TheWin, 3228c8b (MIT), src/NoForcedScope.cpp, changed: the search is done once, a
// little each picture, only in ordinary memory and at most 128 MB to each side; switched off, the scopes are as they were.
// The two long-range scopes' records have a switch the reflex sights have on: aim over the shoulder, the sights button for the scope.
constexpr uint32_t kCatalog = 0xA922FC0, kItemBase = 0xAB83EC0;  // the weapon catalog; what its offsets count from
constexpr uint32_t kRifle = 0xCF339C0D, kReticule = 0x94638209;   // the M306 TMR; both scopes' reticule
constexpr int kRecord = 0x48, kSwitch = 0x29;
constexpr uintptr_t kNear = 0x800000, kFarther = 0x8000000;
struct Scope { uint32_t name; float range; uint32_t fx; const char* what; uintptr_t at; uint8_t was; };
Scope g_scopeRec[] = {{0x23A99E1C, 250.f, 0x335EAA99, "250", 0, 0}, {0xD6AB8DD1, 400.f, 0x21DA0794, "400", 0, 0}};
bool g_scopeOn = false, g_scopeMine = false;  // mine: at least one record is changed
double g_scopeNext = 0;
int g_scopeSearches = 0;
struct Search { bool on = false; int round = 0; uintptr_t spec = 0, at = 0, end = 0; } g_search;

bool isScope(uintptr_t p, const Scope& s) {  // inside a guard
    const auto u = [p](int o) { return *reinterpret_cast<const uint32_t*>(p + o); };
    const auto f = [p](int o) { return *reinterpret_cast<const float*>(p + o); };
    return u(0) == s.name && u(4) == 0 && u(8) == 1 && u(0xC) == 1 && std::fabs(f(0x2C) - s.range) <= 0.01f && std::fabs(f(0x30) - 0.1f) <= 1e-4f && u(0x38) == kReticule && u(0x3C) == s.fx;
}
bool scopeThere(const Scope& s) { NC_TRY { return s.at && isScope(s.at, s) && *reinterpret_cast<const uint8_t*>(s.at + kSwitch) <= 1; } NC_EXCEPT(0) { return false; } return false; }
uintptr_t rifleSpec() {
    NC_TRY {
        const uintptr_t items = *reinterpret_cast<const uintptr_t*>(base() + kItemBase), cat = *reinterpret_cast<const uintptr_t*>(base() + kCatalog);
        if (items < 0x10000 || cat < 0x10000) return 0;
        const uint32_t n = *reinterpret_cast<const uint32_t*>(cat + 0x14);
        const uint32_t* const off = *reinterpret_cast<const uint32_t* const*>(cat + 0x18);
        if (!n || n > 100000 || !off) return 0;
        for (uint32_t i = 0; i < n; ++i) {
            const uintptr_t e = items + off[i];
            if (*reinterpret_cast<const uint32_t*>(e + 0x20) != kRifle) continue;
            const uintptr_t info = *reinterpret_cast<const uintptr_t*>(e + 0x28);
            return info > 0x10000 ? *reinterpret_cast<const uintptr_t*>(info + 0x10) : 0;
        }
    } NC_EXCEPT(0) { return 0; }
    return 0;
}
void scopeLook(uintptr_t from, uintptr_t to) {
    NC_TRY {
        for (uintptr_t p = from; p + kRecord <= to; p += 4) {
            const uint32_t v = *reinterpret_cast<const uint32_t*>(p);
            if (v != g_scopeRec[0].name && v != g_scopeRec[1].name) continue;
            for (Scope& s : g_scopeRec) if (!s.at && v == s.name && isScope(p, s) && *reinterpret_cast<const uint8_t*>(p + kSwitch) <= 1) s.at = p, s.was = *reinterpret_cast<const uint8_t*>(p + kSwitch);
        }
    } NC_EXCEPT(0) {}
}
bool scopesFound() { return g_scopeRec[0].at && g_scopeRec[1].at; }
void searchRound(int round) {
    const uintptr_t r = round ? kFarther : kNear, s = g_search.spec;
    g_search.round = round;
    g_search.at = (s > r + 0x10000 ? s - r : 0x10000) & ~uintptr_t(3);
    g_search.end = s + r;
}
bool searchOn() {  // about half a millisecond of looking; false once it is over
    LARGE_INTEGER hz, a, b;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&a);
    while (!scopesFound()) {
        if (g_search.at >= g_search.end) {
            if (g_search.round) return false;
            searchRound(1);
        }
        if (g_search.round && g_search.at >= g_search.spec - std::min(g_search.spec, kNear) && g_search.at < g_search.spec + kNear) g_search.at = g_search.spec + kNear;  // seen already
        MEMORY_BASIC_INFORMATION m;
        if (!VirtualQuery(reinterpret_cast<const void*>(g_search.at), &m, sizeof m)) return false;
        const uintptr_t end = reinterpret_cast<uintptr_t>(m.BaseAddress) + m.RegionSize;
        const bool plain = m.State == MEM_COMMIT && (m.Protect & 0xCC) && !(m.Protect & (PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE));  // written to and read as usual
        if (!plain) g_search.at = std::max(end, g_search.at + 0x1000);
        else {
            const uintptr_t to = std::min({end, g_search.end, g_search.at + 0x40000});
            scopeLook(g_search.at, to);
            g_search.at = to >= std::min(end, g_search.end) ? to : to - kRecord;  // a record across two looks isn't missed
        }
        QueryPerformanceCounter(&b);
        if ((b.QuadPart - a.QuadPart) * 2000 > hz.QuadPart) return true;
    }
    return false;
}
void scopeOff() {
    for (Scope& s : g_scopeRec) {
        if (scopeThere(s)) put<uint8_t>(s.at + kSwitch, s.was);
        s.at = 0;
    }
    g_scopeMine = false;
    g_search = {};
    g_scopeSearches = 0;
    g_scopeNext = 0;
}
void scopeTick(double now) {
    if (!g_scopeOn) return scopeOff();
    if (g_search.on) {
        if (searchOn()) return;
        g_search.on = false;
        int n = 0;
        for (Scope& s : g_scopeRec) if (scopeThere(s) && put<uint8_t>(s.at + kSwitch, 1)) ++n, util::log("screen: the %s scope's record at %p: %d > 1", s.what, reinterpret_cast<void*>(s.at), int(s.was));
        g_scopeMine = n > 0;
        if (!n) util::log("screen: no scope record found"), sorry(&g_scopeOn, "Scopes in Third Person"), scopeOff();
        return;
    }
    if (now < g_scopeNext || !game::exists(game::me())) return;
    g_scopeNext = now + 2;
    if (!base()) return sorry(&g_scopeOn, "Scopes in Third Person");
    if (g_scopeMine) {  // still there?
        bool lost = false;
        for (Scope& s : g_scopeRec) if (s.at) { if (!scopeThere(s)) s.at = 0, lost = true; else if (!get<uint8_t>(s.at + kSwitch)) put<uint8_t>(s.at + kSwitch, 1); }
        if (!lost) return;
        g_scopeMine = g_scopeRec[0].at || g_scopeRec[1].at;
    }
    if (g_scopeSearches >= 3) return;
    g_search.spec = rifleSpec();
    if (g_search.spec < 0x10000) return void(g_scopeNext = now + 5);  // the weapons aren't loaded yet
    ++g_scopeSearches;
    searchRound(0);
    g_search.on = true;
}
