// Rolling Ball, the city itself: GTAmari's plugin/map.cpp, StackOwOFlow, a68d692 (MIT). Buildings, walls and trees are the map, not things: single
// pieces, and rows of the same piece drawn from one list of places. This finds the pieces near a place, hides them and shows them again. A row
// goes as a whole. And it draws the ball bigger: the place of that size in a thing's matrices was found by Modmee's character editor with data of
// KLVS and Z-ROX and written down by Kerosene (src/bodyshape.cpp).
namespace city {
constexpr uint64_t kStore = 0x0A024230;      // +0x38 slots, +0x40 their size, +0x44 how many
constexpr uint64_t kRows = 0x0659D760;       // what a placement that is a row of pieces starts with
constexpr uint64_t kRow = 0x062E6BF0;        // ... the thing that draws a row
constexpr uint64_t kBuilding = 0x062E3FE0;   // ... a piece placed by itself
constexpr uint64_t kSetHidden = 0x01400930;  // (piece, hidden, true): what the game's own model hide calls for each
constexpr uint64_t kAny = 0x004372D0;        // handle -> the thing itself
constexpr uint8_t kSetHiddenCode[8] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28};
constexpr uint8_t kAnyCode[8] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57};
constexpr uint32_t kSlot = 0x30;

bool peek(uint64_t from, void* to, size_t n) {
    if (from < 0x10000 || (from >> 47)) return false;
    SIZE_T got = 0;  // a bad address costs a guarded read some 50 us, and the map's lists have many; this one nothing
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from), to, n, &got) && got == n;
}
bool poke(uint64_t to, const void* from, size_t n) {
    if (to < 0x10000 || (to >> 47)) return false;
    NC_TRY { memcpy(reinterpret_cast<void*>(to), from, n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uint64_t g_size = 0;
uint64_t base() {  // 0: not the version these places were found in
    static const uint64_t b = [] {
        const uint64_t g = reinterpret_cast<uint64_t>(getGameBase());
        uint32_t pe = 0, stamp = 0, size = 0;
        if (!g || !peek(g + 0x3C, &pe, 4) || pe >= 0x1000 || !peek(g + pe + 8, &stamp, 4) || stamp != KEROSENE_GAME_BUILD || !peek(g + pe + 0x50, &size, 4) || size < 0x0B06D000u) return uint64_t(0);
        g_size = size;
        return g;
    }();
    return b;
}
template <size_t N> bool same(uint64_t rva, const uint8_t (&want)[N]) { uint8_t got[N] = {}; return base() && peek(base() + rva, got, N) && !memcmp(got, want, N); }
bool table(uint64_t rva) {  // a list of functions of the game: its first four point into its code
    uint64_t f[4] = {};
    if (!base() || !peek(base() + rva, f, sizeof f)) return false;
    for (uint64_t x : f) if (x < base() + 0x1000 || x >= base() + kBuilding) return false;
    return true;
}
bool mapOk() {  // buildings and walls can be taken
    static const bool ok = [] {
        uint64_t slots = 0;
        uint32_t dims[2] = {};
        const bool code = same(kSetHidden, kSetHiddenCode), lists = table(kRow) && table(kBuilding) && table(kRows);
        const bool store = base() && peek(base() + kStore + 0x38, &slots, 8) && peek(base() + kStore + 0x40, dims, 8) && slots > 0x10000 && dims[0] == kSlot && dims[1] > 0 && dims[1] <= 1000000;
        if (!code || !lists || !store) util::log("ball: buildings stay where they are: hide code %d, piece lists %d, map store %d (%u x %u)", code, lists, store, dims[0], dims[1]);
        return code && lists && store;
    }();
    return ok;
}
bool sizeOk() {  // the ball itself can be drawn bigger
    static const bool ok = [] { const bool good = same(kAny, kAnyCode); if (!good) util::log("ball: the game's own code for things differs: the ball in the middle keeps its size"); return good; }();
    return ok;
}

struct Placed {
    uint64_t section = 0, entity = 0, def = 0, rows = 0, key = 0;  // rows: a 3 x 4 matrix each, 0x40 bytes apart; 0 for a piece by itself
    float lo[3] = {}, hi[3] = {};                                  // of all of them
    float box[6] = {};                                             // the piece's own
    float one[12] = {};                                            // the matrix of a piece by itself
    uint32_t slot = 0, count = 0;
    uint64_t parent = 0;                                           // the stand-in for it from far away, 0: none
};
struct Taken {
    uint64_t section, entity, def, rows, key;
    uint32_t slot;
    float lo[3], hi[3];
    uint64_t upKey;  // its stand-in, to be found again when the game has let the piece itself go; 0: none
    float upLo[3], upHi[3];
};
struct Stretched { uint64_t at, entity, key; uint16_t was; };  // a distance of the game's that we changed
std::vector<Placed> g_placed;
std::unordered_map<uint64_t, uint32_t> g_where;  // piece -> its place in g_placed
std::vector<Taken> g_taken;
std::unordered_set<uint64_t> g_gone;             // the pieces in g_taken
std::vector<Stretched> g_stretched;
int g_faults = 0;

uint64_t parentOf(uint64_t entity) { uint64_t p = 0; return peek(entity + 0x80, &p, 8) ? p : 0; }
bool close(const float* lo, const float* hi, const Placed& p) {
    for (int k = 0; k < 3; ++k) if (std::fabs(lo[k] - p.lo[k]) > 0.3f || std::fabs(hi[k] - p.hi[k]) > 0.3f) return false;
    return true;
}
bool samePiece(const Taken& t, const Placed& p) { return t.key == p.key && !t.rows == !p.rows && close(t.lo, t.hi, p); }  // wherever the game has it in memory now
bool above(const Taken& t, const Placed& p) { return t.upKey == p.key && close(t.upLo, t.upHi, p); }
void extent(const float* m, const float* box, float* lo, float* hi) {
    for (int k = 0; k < 3; ++k) {
        lo[k] = hi[k] = m[k * 4 + 3];
        for (int j = 0; j < 3; ++j) {
            const float u = m[k * 4 + j] * box[j], v = m[k * 4 + j] * box[j + 3];
            lo[k] += std::min(u, v);
            hi[k] += std::max(u, v);
        }
    }
}
bool isPiece(uint64_t entity, uint64_t key) {  // still that one? The game may have something else there by now
    uint64_t kind = 0, model = 0, now = 0;
    return peek(entity, &kind, 8) && (kind == base() + kRow || kind == base() + kBuilding) && peek(entity + 0x20, &model, 8) && peek(model + 0x60, &now, 8) && now == key;
}
bool there(const Taken& t) {  // the game lets parts of the map go when you leave, and loads them again as they were made
    uint64_t slots = 0, section = 0, kind = 0, rows = 0, model = 0, key = 0;
    return t.entity && peek(base() + kStore + 0x38, &slots, 8) && peek(slots + uint64_t(t.slot) * kSlot, &section, 8) && section == t.section && peek(t.entity, &kind, 8) &&
           kind == base() + (t.rows ? kRow : kBuilding) && peek(t.entity + 0x20, &model, 8) && peek(model + 0x60, &key, 8) && key == t.key && (!t.rows || (peek(t.def + 0x90, &rows, 8) && rows == t.rows));
}
bool hidden(uint64_t entity) { uint8_t flags = 0; return peek(entity + 0x94, &flags, 1) && (flags & 0x80); }
void show(uint64_t entity, bool on) {
    if (g_faults > 3 && !on) return;
    NC_TRY { reinterpret_cast<void (*)(uint64_t, bool, bool)>(base() + kSetHidden)(entity, !on, true); } NC_EXCEPT(0) { if (!g_faults++) util::log("ball: a building couldn't be %s", on ? "shown" : "hidden"); }
}
const Placed* placed(uint64_t entity) { const auto i = entity ? g_where.find(entity) : g_where.end(); return i == g_where.end() ? nullptr : &g_placed[i->second]; }
void learn(Taken* t) {  // what its stand-in is, while it is there to ask
    const Placed* up = t->upKey ? nullptr : placed(parentOf(t->entity));
    if (up) { t->upKey = up->key; memcpy(t->upLo, up->lo, 12); memcpy(t->upHi, up->hi, 12); }
}
bool take(const Placed& p) {  // false: it isn't there any more, or hidden already
    Taken t{p.section, p.entity, p.def, p.rows, p.key, p.slot, {p.lo[0], p.lo[1], p.lo[2]}, {p.hi[0], p.hi[1], p.hi[2]}, 0, {}, {}};
    if (g_gone.count(p.entity) || !there(t)) return false;
    learn(&t);
    g_taken.push_back(t);  // first, so it comes back whatever happens
    g_gone.insert(t.entity);
    show(t.entity, false);
    return true;
}

// ---- looking through the map, a millisecond a frame ----
struct Look {
    bool on = false;
    float x = 0, y = 0, reach = 0;
    uint64_t slots = 0;
    std::vector<uint8_t> all;
    size_t copied = 0;
    uint32_t i = 0;
    uint64_t section = 0;
    std::vector<uint64_t> list;
    size_t k = 0;
    std::vector<Placed> out;
    std::unordered_multimap<uint64_t, Taken> gone;  // wanted however far away they are
    std::unordered_set<uint64_t> shared;
} g_look;
double g_lookMs = 0;  // what the last one took, over all its frames
void begin(float x, float y, float reach) {
    Look& l = g_look;
    if (l.on || !mapOk()) return;
    uint32_t dims[2] = {};
    if (!peek(base() + kStore + 0x38, &l.slots, 8) || !peek(base() + kStore + 0x40, dims, 8) || dims[0] != kSlot || dims[1] > 1000000) return;
    l.on = true;
    l.x = x; l.y = y; l.reach = reach;
    l.all.resize(size_t(dims[1]) * kSlot);
    l.copied = 0; l.i = 0; l.k = 0;
    l.list.clear(); l.out.clear(); l.gone.clear(); l.shared.clear();
    for (const Taken& t : g_taken) {
        l.gone.emplace(t.key, t);
        if (t.upKey) l.gone.emplace(t.upKey, t);
        if (const uint64_t up = there(t) ? parentOf(t.entity) : 0) l.shared.insert(up);
    }
    g_lookMs = 0;
}
void one(Look& l, uint64_t e) {
    uint64_t kind = 0, model = 0;
    float box[8];
    Placed p;
    if (!peek(e, &kind, 8) || (kind != base() + kBuilding && kind != base() + kRow) || !peek(e + 0x20, &model, 8) || !peek(model + 0x30, box, sizeof box) || !peek(model + 0x60, &p.key, 8)) return;
    p.section = l.section; p.entity = e; p.slot = l.i;
    memcpy(p.box, box, 12);
    memcpy(p.box + 3, box + 4, 12);
    if (kind == base() + kBuilding) {
        float t[15];  // the three axes, 16 bytes each, then the place in its 32 m square
        int16_t square[2];
        if (!peek(e + 0x40, t, sizeof t) || !peek(e + 0x7C, square, 4)) return;
        for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) p.one[k * 4 + j] = t[j * 4 + k];
        p.one[3] = t[12] + 32.0f * square[0];
        p.one[7] = t[13] + 32.0f * square[1];
        p.one[11] = t[14];
        p.count = 1;
        extent(p.one, p.box, p.lo, p.hi);
    } else {
        struct { float lo[4], hi[4]; uint64_t def; } b;
        uint16_t count = 0;
        if (!peek(e + 0xF0, &b, sizeof b) || !peek(b.def, &kind, 8) || kind != base() + kRows || !peek(b.def + 0x90, &p.rows, 8) || !peek(b.def + 0x98, &count, 2) || !p.rows || !count) return;
        p.def = b.def; p.count = count;
        memcpy(p.lo, b.lo, 12);
        memcpy(p.hi, b.hi, 12);
    }
    for (int k = 0; k < 3; ++k) if (!std::isfinite(p.lo[k]) || !std::isfinite(p.hi[k])) return;
    p.parent = parentOf(e);
    bool wanted = (p.lo[0] - l.reach < l.x && p.hi[0] + l.reach > l.x && p.lo[1] - l.reach < l.y && p.hi[1] + l.reach > l.y) || l.shared.count(e) || (p.parent && l.shared.count(p.parent));
    for (auto g = l.gone.equal_range(p.key); !wanted && g.first != g.second; ++g.first) wanted = samePiece(g.first->second, p) || above(g.first->second, p);
    if (wanted && l.out.size() < 60000) l.out.push_back(p);
}
// The details of a stand-in, and so not itself, are drawn up to this far: the camera of the biggest ball is well within.
constexpr uint16_t kFar = 901;
void stretch(const Placed& p, int off) {
    uint16_t now = 0;
    const uint64_t at = p.entity + uint64_t(off);
    if (!isPiece(p.entity, p.key) || !peek(at, &now, 2) || now >= kFar || !now) return;
    g_stretched.push_back({at, p.entity, p.key, now});
    poke(at, &kFar, 2);
}
// From far away the game draws a stand-in for a building, for that one and its neighbours another, and so on. Each goes when all it stands for is
// gone. While some of it is left, its details are drawn from further away instead. Also hides again what the game has loaded anew.
void settle() {
    std::unordered_set<uint64_t> want;
    for (const Taken& t : g_taken) { want.insert(t.key); if (t.upKey) want.insert(t.upKey); }
    std::unordered_multimap<uint64_t, const Placed*> keys;
    for (const Placed& p : g_placed) if (want.count(p.key)) keys.emplace(p.key, &p);
    for (Taken& t : g_taken) {
        if (there(t)) { if (!hidden(t.entity)) show(t.entity, false); continue; }  // loaded anew in the same memory
        g_gone.erase(t.entity);
        t.section = t.entity = 0;
        for (auto k = keys.equal_range(t.key); k.first != k.second; ++k.first) {
            const Placed& p = *k.first->second;
            Taken n = t;
            n.section = p.section; n.entity = p.entity; n.def = p.def; n.rows = p.rows; n.slot = p.slot;
            if (!samePiece(n, p) || g_gone.count(p.entity) || !there(n)) continue;
            t = n;
            g_gone.insert(n.entity);
            show(n.entity, false);
            break;
        }
    }
    for (int level = 0; level < 6; ++level) {
        std::unordered_map<uint64_t, int> gone;  // of each stand-in: how many of its details
        for (Taken& t : g_taken) {
            uint64_t up = 0;
            if (there(t)) { learn(&t); up = parentOf(t.entity); }
            else if (t.upKey) for (auto k = keys.equal_range(t.upKey); k.first != k.second; ++k.first) if (above(t, *k.first->second)) { up = k.first->second->entity; break; }
            if (up) ++gone[up];
        }
        bool more = false;
        std::unordered_set<uint64_t> part;
        for (const auto& g : gone) {
            uint16_t children = 0;
            if (g_gone.count(g.first) || !peek(g.first + 0x8C, &children, 2) || !children) continue;
            const Placed* p = placed(g.first);
            if (g.second < children) part.insert(g.first);
            else if (p && take(*p)) more = true;
        }
        if (more) continue;
        if (!part.empty())
            for (const Placed& p : g_placed) {
                if (part.count(p.entity)) stretch(p, 0x8A);
                if (p.parent && part.count(p.parent)) stretch(p, 0x88);
            }
        const size_t n = g_taken.size();
        for (size_t i = 0; i < n; ++i) {
            const Taken t = g_taken[i];
            for (auto k = keys.equal_range(t.key); k.first != k.second; ++k.first)
                if (samePiece(t, *k.first->second) && !hidden(k.first->second->entity)) take(*k.first->second);  // some stand there twice
        }
        break;
    }
}
void step() {  // every frame of a round
    Look& l = g_look;
    if (!l.on) return;
    const double began = util::now();
    for (uint32_t n = 0; util::now() - began < 0.001; ++n) {
        if (l.copied < l.all.size()) {
            const size_t c = std::min(size_t(0x10000), l.all.size() - l.copied);
            if (!peek(l.slots + l.copied, &l.all[l.copied], c)) memset(&l.all[l.copied], 0, c);
            l.copied += c;
            continue;
        }
        if (l.k < l.list.size()) {
            for (size_t e = std::min(l.list.size(), l.k + 16); l.k < e; ++l.k) one(l, l.list[l.k]);
            if (l.k >= l.list.size()) ++l.i;
            continue;
        }
        l.list.clear();
        l.k = 0;
        const uint32_t all = uint32_t(l.all.size() / kSlot);
        for (int look = 0; look < 64 && l.i < all && l.list.empty(); ++look) {
            struct { uint64_t vt, list; uint32_t count, slot; } h;
            memcpy(&l.section, &l.all[size_t(l.i) * kSlot], 8);
            if (l.section && peek(l.section, &h, sizeof h) && (h.slot & 0xFFFFFF) == l.i && h.count && h.count <= 5000) {
                l.list.resize(h.count);
                if (peek(h.list, l.list.data(), size_t(h.count) * 8)) break;
                l.list.clear();
            }
            ++l.i;
        }
        if (l.i < all) continue;
        g_placed.swap(l.out);
        l.out.clear();
        l.on = false;
        g_where.clear();
        for (uint32_t i = 0; i < g_placed.size(); ++i) g_where[g_placed[i].entity] = i;
        if (!g_taken.empty()) settle();
        break;
    }
    g_lookMs += (util::now() - began) * 1000;
}

// Drawn now, itself or its stand-in, and not itself a coarse stand-in for something far away.
bool real(uint64_t entity) {
    uint64_t drawn = 0;
    uint16_t takesOver = 1;
    if (!peek(entity + 0x8A, &takesOver, 2) || takesOver) return false;
    for (int i = 0; i < 3 && entity; ++i, entity = parentOf(entity)) if (peek(entity + 0x28, &drawn, 8) && drawn) return true;
    return false;
}
bool pieceOf(const Placed& p, uint32_t i, const float* m, Piece* out) {
    double c[3];
    for (int j = 0; j < 3; ++j) { c[j] = std::sqrt(double(m[j]) * m[j] + double(m[j + 4]) * m[j + 4] + double(m[j + 8]) * m[j + 8]); if (!(c[j] >= 0.5)) return false; }
    M r;
    for (int a = 0; a < 3; ++a) for (int j = 0; j < 3; ++j) r.m[a][j] = m[a * 4 + j] / c[j];
    out->e = p.entity; out->key = p.key; out->i = i; out->n = p.count;
    out->pos = {m[3], m[7], m[11]};
    out->rot = toEuler(r);
    out->d = {{p.box[0], p.box[1], p.box[2]}, {p.box[3], p.box[4], p.box[5]}};
    out->back = turned(r);
    out->mid = out->pos + apply(r, (out->d.lo + out->d.hi) * 0.5);
    out->wide = len(sides(out->d)) / 2;
    return true;
}
bool matrices(const Placed& p, std::vector<uint8_t>* rows) {
    rows->resize(size_t(p.count) * 0x40);
    if (!p.rows) { memcpy(rows->data(), p.one, sizeof p.one); return true; }
    return peek(p.rows, rows->data(), rows->size());
}
double g_nearMs = 0;  // what it takes, for the checks
int g_nearTimes = 0;
std::vector<Piece> near_(const V& c, double r, double least, double most) {  // the nearest first
    const struct Took { double at = util::now(); ~Took() { g_nearMs += (util::now() - at) * 1000; ++g_nearTimes; } } took;
    struct Found { const Placed* p; uint32_t i; float m[12], away; };
    static std::vector<Found> found;
    static std::vector<uint8_t> rows;
    found.clear();
    const float at[3] = {float(c.x), float(c.y), float(c.z)}, rr = float(r);
    for (const Placed& p : g_placed) {
        bool off = p.count > kMapRow || std::max({p.box[3] - p.box[0], p.box[4] - p.box[1], p.box[5] - p.box[2]}) < least;
        for (int k = 0; k < 3 && !off; ++k) off = p.lo[k] - rr > at[k] || p.hi[k] + rr < at[k] || p.box[k + 3] - p.box[k] > most;
        if (off || g_gone.count(p.entity) || !real(p.entity) || !matrices(p, &rows)) continue;
        for (uint32_t i = 0; i < p.count; ++i) {
            Found f{&p, i, {}, 0};
            float lo[3], hi[3];
            memcpy(f.m, &rows[size_t(i) * 0x40], sizeof f.m);
            extent(f.m, p.box, lo, hi);
            for (int k = 0; k < 3; ++k) { const float d = std::max({lo[k] - at[k], at[k] - hi[k], 0.0f}); f.away += d * d; }
            if (f.away <= rr * rr) found.push_back(f);
        }
    }
    const size_t n = std::min(found.size(), size_t(110));
    std::partial_sort(found.begin(), found.begin() + long(n), found.end(), [](const Found& a, const Found& b) { return a.away < b.away; });
    std::vector<Piece> out;
    for (size_t i = 0; i < n; ++i) { Piece p; if (pieceOf(*found[i].p, found[i].i, found[i].m, &p)) out.push_back(p); }
    return out;
}
std::vector<Piece> row(uint64_t entity) {  // all the pieces of one row
    std::vector<Piece> out;
    std::vector<uint8_t> rows;
    const Placed* p = placed(entity);
    if (!p || !p->rows || !isPiece(p->entity, p->key) || !matrices(*p, &rows)) return out;
    for (uint32_t i = 0; i < p->count; ++i) { float m[12]; memcpy(m, &rows[size_t(i) * 0x40], sizeof m); Piece q; if (pieceOf(*p, i, m, &q)) out.push_back(q); }
    return out;
}
bool hide(uint64_t entity) {
    const Placed* p = placed(entity);
    if (!p || !take(*p)) return false;
    uint16_t children = 0;  // its own stand-ins would show up in its place. Those it shares: settle()
    for (uint64_t up = p->parent; up && peek(up + 0x8C, &children, 2) && children == 1 && (p = placed(up)) && take(*p);) up = p->parent;
    return true;
}
std::vector<Taken> g_late;  // from the last round: some only show, or are only there again, a while later
double g_lateNext = 0, g_lateEnd = 0;
void late(double now) {  // each frame; for two minutes after a round
    if (g_late.empty() || now < g_lateNext) return;
    g_lateNext = now + 0.25;
    for (const Taken& t : g_late) if (!g_gone.count(t.entity) && there(t) && hidden(t.entity)) show(t.entity, true);
    if (now > g_lateEnd) g_late.clear();
}
int back() {  // everything as it was. Gives how many are still hidden (0)
    int left = 0;
    for (const Taken& t : g_taken) if (there(t)) { show(t.entity, true); left += hidden(t.entity); }
    g_late.insert(g_late.end(), g_taken.begin(), g_taken.end());
    g_lateNext = util::now() + 0.25;
    g_lateEnd = util::now() + 120;
    g_taken.clear();
    g_gone.clear();
    for (const Stretched& s : g_stretched) { uint16_t now = 0; if (isPiece(s.entity, s.key) && peek(s.at, &now, 2) && now == kFar) poke(s.at, &s.was, 2); }
    g_stretched.clear();
    g_look.on = false;
    std::vector<uint8_t>().swap(g_look.all);
    g_look.out.clear();
    g_placed.clear();
    g_where.clear();
    return left;
}

// ---- the ball's own size: the clear fourth numbers of a thing's matrices hold "size - 1" ----
bool wear(const Entity& e, float w) {  // false: nothing there looks like it
    if (!sizeOk()) return false;
    alignas(16) Entity h = e;
    uint64_t it = 0;
    NC_TRY { it = reinterpret_cast<uint64_t (*)(Entity*)>(base() + kAny)(&h); } NC_EXCEPT(0) { return false; }
    float mine[16];
    if (!it || !peek(it + 0x40, mine, sizeof mine)) return false;
    uint64_t a = 0, b = 0;
    peek(it + 0x28, &a, 8);
    peek(it + 0x38, &b, 8);
    bool done = false;
    for (const uint64_t m : {it + 0x40, a ? a + 0x160 : 0, a ? a + 0x1E0 : 0, b ? b + 0x50 : 0}) {
        float now[16];
        if (!m || !peek(m, now, sizeof now) || now[7] != now[11] || !(now[7] > -0.3f && now[7] < 100.f)) continue;
        if (std::fabs(now[12] - mine[12]) >= 1.f || std::fabs(now[13] - mine[13]) >= 1.f) continue;
        done |= poke(m + 0x1C, &w, 4) && poke(m + 0x2C, &w, 4);
    }
    return done;
}
}  // namespace city
