// ==== Midas Touch (midas.cpp; the paints: vehicle/paints.cpp) ====
// On and off through ViceHook's part calls: the game's own fit call refuses a factory paint, so with that one a car's own paint never came back.
namespace midas {
constexpr int kSlots = 9;  // six layers of paint, three of finish
constexpr uint32_t kSlot[kSlots] = {0xFDB508CB, 0x96853611, 0x5A3D8325, 0xACE68306, 0x7F520968, 0x05271C29, 0xC22B0BD3, 0x1FD596CB, 0xDD9E4400};
struct Metal { const char* name; uint32_t paint[6]; };
constexpr Metal kMetals[] = {
    {"Gold", {0x86171A9, 0x5D1059C8, 0xB51C9EE9, 0x36E4CB68, 0x23525F0A, 0xE9790625}},
    {"Silver", {0x7AE9878C, 0xC10BA4AC, 0x5D9DBD0B, 0x6D0E5C30, 0xD398709A, 0xAD174A74}},
    {"Bronze", {0xF7FC7CC2, 0xA6A01A37, 0x16EE696F, 0x90CB6B55, 0x9AD58612, 0xD77C75AD}},
    {"Hot Pink", {0x666809C5, 0x824CE3FB, 0x446817D4, 0x143CC79C, 0xA387B615, 0x13107B2B}},
    {"Purple", {0x360CC493, 0x38EDD550, 0x41E31298, 0x615171DC, 0xB2AE679F, 0x65F27FF6}},
    {"Blue", {0xC96A60A8, 0x3AE00A85, 0xE9CBC7A0, 0x595AFE65, 0x631C7D41, 0xAF34A743}},
    {"Black", {0xCD483452, 0x7D72166D, 0x82B443E2, 0xD063CED8, 0x26C65390, 0xD9359958}},
};
constexpr uint32_t kChrome[3] = {0xD7D4FABA, 0xE82E4E98, 0x147395C8};
constexpr size_t kMost = 40;
using Parts = std::vector<uint32_t>;

struct Touched {
    Vehicle v;
    int metal = -1;
    Parts own;                      // every part it had before
    uint32_t put[kSlots] = {};      // ours, a layer each (0: left as it is)
    Parts aside;                    // parts of its own, outside these layers, that went when ours came on
    double lookAt = 0;              // when to see which those are
    double at = 0;                  // painted last: a change isn't on the list in the same frame
};
struct Returning { Vehicle v; Parts want, ours; double at = 0; int tries = 0; };
bool g_on = false, g_near = false;
int g_metal = 0;
std::vector<Touched> g_all;
std::vector<Returning> g_returning;
bool g_bad[kSlots] = {};  // a layer that once didn't come back exactly: never painted again
double g_next = 0;
Vehicle g_told;

std::vector<std::string> names() { std::vector<std::string> n; for (const Metal& m : kMetals) n.push_back(m.name); return n; }
bool any() { return g_on || !g_all.empty() || !g_returning.empty(); }
bool has(const Parts& p, uint32_t id) { return std::find(p.begin(), p.end(), id) != p.end(); }
Parts partsOf(const Vehicle& v) {  // empty: can't be read
    Parts p(512);
    const int n = game::exists(v) ? ::getVehicleParts(v, p.data(), int(p.size())) : -1;
    p.resize(n > 0 && n <= 512 ? size_t(n) : 0);
    return p;
}
int layerOf(uint32_t part) { const uint32_t s = vshop::slotOf(part); for (int i = 0; i < kSlots; ++i) if (kSlot[i] == s) return i; return -1; }

void paint(Touched& t, double now) {
    const Parts is = partsOf(t.v);
    if (is.empty()) return;
    const bool first = t.metal < 0;
    t.metal = g_metal;
    const bool fresh = now - t.at < 0.4;
    t.at = now;
    for (int i = 0; i < kSlots; ++i) {
        if (first ? g_bad[i] || vshop::readSlot(t.v, kSlot[i]) < 0 : !t.put[i] || (!fresh && !has(is, t.put[i]))) continue;  // no such layer, or you changed it since
        const uint32_t item = i < 6 ? kMetals[g_metal].paint[i] : kChrome[i - 6];
        if (has(is, item)) continue;  // on it already: its own, or ours
        if (::addVehiclePart(t.v, item) & 0xFF) t.put[i] = item;
    }
    if (first) t.lookAt = now + 0.4;
}
void look(Touched& t) {
    t.lookAt = 0;
    const Parts is = partsOf(t.v);
    if (is.empty()) return;
    for (const uint32_t p : t.own) if (!has(is, p) && layerOf(p) < 0) t.aside.push_back(p);
    for (const uint32_t p : t.aside) util::log("midas: %08X (slot %08X) went with the paint: it comes back with it", p, vshop::slotOf(p));
}
// What ours stands in for goes on again. A layer you changed yourself since then stays as you made it.
void back(Touched& t, double now) {
    const Parts is = partsOf(t.v);
    if (is.empty()) return;
    const bool fresh = now - t.at < 0.4;
    if (t.lookAt > 0) look(t);
    Returning r;
    r.v = t.v;
    bool mine[kSlots] = {};
    for (int i = 0; i < kSlots; ++i) if (t.put[i] && !has(t.own, t.put[i]) && (fresh || has(is, t.put[i]))) mine[i] = true, r.ours.push_back(t.put[i]);
    if (r.ours.empty()) return;
    std::vector<uint32_t> full;  // slots outside these layers that hold something now
    if (!t.aside.empty()) for (const uint32_t p : is) full.push_back(vshop::slotOf(p));
    for (const uint32_t p : t.aside) if (!has(is, p) && !has(full, vshop::slotOf(p))) r.want.push_back(p);  // first: one of them can bring layers of its own
    for (const uint32_t p : t.own) {
        const int i = layerOf(p);
        if (i >= 0 ? mine[i] : fresh && has(is, p) && vshop::slotOf(p) != 0xCF237743u) r.want.push_back(p);  // fresh: it may still go; not the nitrous bottle
    }
    for (const uint32_t p : r.ours) ::removeVehiclePart(t.v, p);
    for (const uint32_t p : r.want) if (layerOf(p) >= 0 || !has(is, p)) ::addVehiclePart(t.v, p);
    r.at = now + 0.3;
    g_returning.push_back(r);
}
// A change shows a frame later: looked at again until it is as it was.
void returning(double now) {
    for (size_t n = 0; n < g_returning.size();) {
        Returning& r = g_returning[n];
        if (now < r.at) { ++n; continue; }
        const Parts is = partsOf(r.v);
        int wrong = 0;
        if (!is.empty()) {
            const bool last = r.tries >= 5;
            for (const uint32_t p : r.ours) if (has(is, p)) { ++wrong; if (!last) ::removeVehiclePart(r.v, p); else if (const int i = layerOf(p); i >= 0) g_bad[i] = true; }
            for (const uint32_t p : r.want) if (!has(is, p)) {
                ++wrong;
                if (!last) { ::addVehiclePart(r.v, p); continue; }
                const int i = layerOf(p);
                if (i >= 0) g_bad[i] = true;
                util::log("midas: its own %08X (slot %08X) didn't come back: that layer is left alone from now on", p, vshop::slotOf(p));
            }
        }
        if (wrong && ++r.tries <= 5) { r.at = now + 0.3; ++n; continue; }
        g_returning.erase(g_returning.begin() + long(n));
    }
}
Touched* find(const Vehicle& v) { for (Touched& t : g_all) if (t.v == v) return &t; return nullptr; }
bool touch(const Vehicle& v, bool mine, double now) {  // false: there was nothing to do
    if (!game::exists(v)) return false;
    if (Touched* t = find(v)) { if (t->metal == g_metal) return false; paint(*t, now); return true; }
    for (const Returning& r : g_returning) if (r.v == v) return false;  // its own paint first
    if (g_all.size() >= kMost || isTrain(game::modelOf(v))) return false;
    if (kept(v, mine ? 5.0 : 30.0)) {
        if (mine && v != g_told) { g_told = v; if (yours(v)) util::notify("Midas Touch leaves your own cars as they are"); }
        return false;
    }
    if (vpresets::unmoddable(v)) return false;  // the paint calls would freeze the game
    Touched t;
    t.v = v;
    t.own = partsOf(v);
    if (t.own.empty()) return false;  // can't be read, so it couldn't be put back
    paint(t, now);
    g_all.push_back(t);
    return true;
}
void again() { g_next = 0; }
void tick(double now, const Ped& me) {
    returning(now);
    for (Touched& t : g_all) if (t.lookAt > 0 && now >= t.lookAt && game::exists(t.v)) look(t);
    if (now < g_next && g_next - now < 1) return;
    g_next = now + 0.2;  // one car each time: every layer is some work for the game
    if (!g_on) { if (!g_all.empty() && now - g_all.back().at >= 0.4) { back(g_all.back(), now); g_all.pop_back(); } g_next = now + 0.03; return; }
    g_all.erase(std::remove_if(g_all.begin(), g_all.end(), [](const Touched& t) { return !game::exists(t.v); }), g_all.end());
    if (!alive(me)) return;
    const Vehicle in = game::vehicle();
    if (in.valid() && touch(in, true, now)) return;
    if (g_near) for (const Vehicle& v : game::nearbyVehicles(25.f, 24)) if (v != in && touch(v, false, now)) return;
}
void off() {
    g_on = false;
    for (Touched& t : g_all) back(t, util::now());
    g_all.clear();
    g_told = Vehicle{};
}
}  // namespace midas
