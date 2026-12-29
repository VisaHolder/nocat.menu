// The radio's volume on the radio wheel. #included by ported_photo.cpp, which names where it comes from.
// Six of the game's own script functions run through ours, so the wheel shows its volume button for cars and headphones alike and what's picked there sets
// the game's music volume while you listen. Your own setting is written to a small file first: after a crash it's put back the next time the game runs.
namespace wheel {
constexpr uintptr_t kVolume = 0x9F15E98, kCreateText = 0x37589B0;
constexpr uint32_t kScript = 0x5B5EEFFEu, kModel = 0xAAE9639Cu;
constexpr uintptr_t kTab = 0x08, kLabel = 0x78, kShown = 0x80, kEnabled = 0x81, kText = 0x88;
constexpr uint32_t kLabels[3] = {0xD1B837ABu, 0xBEC691C8u, 0xEC91ED5Eu};
constexpr float kLoud[3] = {0.25f, 0.75f, 1.0f};
constexpr int32_t kSetting[3] = {3, 8, 10};
const wchar_t* const kFile = L"radio_volume.txt";

struct Frame { uint64_t* args; uint64_t* result; int32_t count; };
using Handler = void(Frame*);
struct Shared {
    std::atomic<uint64_t> a{0}, b{0};
    void set(const Entity& e) { a = e.a; b = e.b; }
    bool is(const Entity& e) const { return e.a && e.a == a.load(std::memory_order_relaxed) && e.b == b.load(std::memory_order_relaxed); }
};
enum Which { kOther, kCar, kPhones };
bool g_on = false, g_in = false;
uintptr_t g_base = 0, g_size = 0;
Handler *g_changed = nullptr, *g_cleared = nullptr, *g_appended = nullptr, *g_tune = nullptr, *g_loudness = nullptr, *g_setVolume = nullptr;
int g_ids[6] = {};
std::atomic<int> g_slot{-1}, g_tabs{0}, g_which{kOther}, g_tier{1};
std::atomic<uintptr_t> g_block{0};
std::atomic<bool> g_wearing{false};
Entity g_wheelOf;
Shared g_ped, g_car;

bool poke(uintptr_t to, const void* from, size_t n) {
    NC_TRY { memcpy(reinterpret_cast<void*>(to), from, n); return true; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t threadIn(uintptr_t slots, int i) {
    uintptr_t block = 0, thread = 0, table = 0;
    return peek(slots + uintptr_t(i) * 8, &block, 8) && block > 0x10000 && peek(block + 0x1478, &thread, 8) && thread > 0x10000 && peek(thread, &table, 8) && table >= g_base &&
           table < g_base + g_size ? thread : 0;
}
uint32_t runningScript() {
    const uintptr_t slots = uintptr_t(__readgsqword(0x58));
    const int known = g_slot.load(std::memory_order_relaxed);
    uintptr_t thread = known >= 0 ? threadIn(slots, known) : 0;
    for (int i = 0; known < 0 && !thread && i < 128; ++i)
        if ((thread = threadIn(slots, i))) g_slot = i;
    uintptr_t owner = 0;
    uint32_t hash = 0;
    return thread && peek(thread + 8, &owner, 8) && owner > 0x10000 && peek(owner + 0x2B8, &hash, 4) ? hash : 0;
}
int tierOf(float v) { return v < 0.5f ? 0 : v < 0.875f ? 1 : 2; }
Entity entityIn(const Frame* f) { return f->count >= 2 ? Entity{f->args[0], f->args[1]} : Entity{}; }
bool ownPhones(const Entity& e) { return g_wearing.load(std::memory_order_relaxed) && g_ped.is(e) && runningScript() == kScript; }
int wheelTier() {
    if (g_which == kPhones) return g_tier;
    uint64_t args[2] = {g_wheelOf.a, g_wheelOf.b}, result = 0;
    Frame f{args, &result, 2};
    g_loudness(&f);
    float v = 0;
    memcpy(&v, &result, 4);
    return tierOf(v);
}
void tell(uintptr_t field) {
    uint64_t args[2] = {kModel, field}, result = 0;
    Frame f{args, &result, 2};
    g_changed(&f);
}
bool radioTab(uintptr_t block) { int32_t tab = -1; return peek(block + kTab, &tab, 4) && tab == g_tabs - 2; }  // the one before the last; the others have their own buttons there
void rowOn(uintptr_t block, uint8_t on) { poke(block + kShown, &on, 1); poke(block + kEnabled, &on, 1); }
void rowTell(uintptr_t block) { tell(block + kShown); tell(block + kEnabled); }
bool ofWheel(const Frame* f, uintptr_t* at) {
    if (f->count < 2 || uint32_t(f->args[0]) != kModel) return false;
    *at = uintptr_t(f->args[1]);
    return true;
}
void changed(Frame* f) {
    const uintptr_t block = g_block;
    uintptr_t field = 0;
    if (!block || g_which == kOther || !ofWheel(f, &field) || (field - block != kLabel && field - block != kTab)) return g_changed(f);
    const bool label = field - block == kLabel, tab = radioTab(block);
    if (label && tab) rowOn(block, 1);
    g_changed(f);
    if (label && tab) {
        rowTell(block);
        uint64_t args[3] = {0, kLabels[wheelTier()], 0}, text = 0;
        Frame t{args, &text, 3};
        reinterpret_cast<Handler*>(g_base + kCreateText)(&t);
        if (text && poke(block + kText, &text, 8)) tell(block + kText);
    } else if (!label && !tab) {
        rowOn(block, 0);
        rowTell(block);
    }
}
void cleared(Frame* f) {
    uintptr_t at = 0;
    if (ofWheel(f, &at)) { g_block = at; g_tabs = 0; }
    g_cleared(f);
}
void appended(Frame* f) {
    uintptr_t at = 0;
    if (ofWheel(f, &at) && at == g_block) ++g_tabs;
    g_appended(f);
}
void tuned(Frame* f) {
    const Entity e = entityIn(f);
    if (e.a && runningScript() == kScript) {
        g_wheelOf = e;
        g_which = g_ped.is(e) ? (g_wearing ? kPhones : kOther) : g_car.is(e) ? kCar : kOther;
    }
    g_tune(f);
}
void loudness(Frame* f) {
    if (!ownPhones(entityIn(f))) return g_loudness(f);
    uint64_t cell = 0;
    memcpy(&cell, &kLoud[g_tier], 4);
    *f->result = cell;
}
void setVolume(Frame* f) {
    if (f->count < 3 || !ownPhones(entityIn(f))) return g_setVolume(f);
    float v = 0;
    memcpy(&v, &f->args[2], 4);
    g_tier = tierOf(v);
    *f->result = 1;
}

// ---- the setting itself, and the way back ----
bool g_swapped = false, g_checked = false;
int32_t g_yours = 0, g_ours = 0;
bool setting(int32_t* v) { return base() && peek(base() + kVolume, v, 4) && *v >= 0 && *v <= 10; }
void set(int32_t v) { if (v >= 0 && v <= 10) poke(base() + kVolume, &v, 4); }
bool note() { return util::writeFile(util::dataDir() + kFile, util::fmt("%d %d\n", g_yours, g_ours)); }
void unnote() { DeleteFileW((util::dataDir() + kFile).c_str()); }
void giveBack() {
    if (!g_swapped) return;
    int32_t live = 0;
    if (setting(&live) && live == g_ours) set(g_yours);
    g_swapped = false;
    unnote();
}
void hold(int tier) {
    int32_t live = 0;
    if (tier < 0) return giveBack();
    if (!setting(&live)) return;
    const int32_t want = kSetting[tier];
    const bool theirs = !g_swapped || live != g_ours;  // you changed it in the game's settings, or in this menu, meanwhile
    if (!theirs && live == want) return;
    const int32_t yours = g_yours, ours = g_ours;
    if (theirs) g_yours = live;
    g_ours = want;
    if (!note()) { g_yours = yours; g_ours = ours; return; }  // no way back after a crash: then it isn't touched
    g_swapped = true;
    if (live != want) set(want);
}
void recover() {  // once: the game went down while the wheel's volume was on
    if (g_checked || !base()) return;
    g_checked = true;
    const std::wstring path = util::dataDir() + kFile;
    int yours = -1, ours = -1;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        const int n = fscanf(f, "%d %d", &yours, &ours);
        fclose(f);
        int32_t live = 0;
        if (n == 2 && yours >= 0 && yours <= 10 && setting(&live) && live == ours && live != yours) {
            set(yours);
            util::log("radio wheel: your music volume is back at %d (it was left at %d)", yours, ours);
        }
        unnote();
    }
}

struct Site { uintptr_t rva; uint32_t at; uint64_t name; Handler* ours; Handler** was; };  // at: where the function carries its own 8-byte name
const Site kSites[6] = {
    {0x44CC950, 0x3D, 0x329EE9EE5730DA8Cull, &changed, &g_changed}, {0x44CC810, 0x3D, 0x94A25E5BB1EDF88Eull, &cleared, &g_cleared},
    {0x44CC770, 0x3D, 0x11C13DD5C42EF056ull, &appended, &g_appended}, {0x4BF0D50, 0xB6, 0x0EBE4BD680AD8903ull, &tuned, &g_tune},
    {0x4BF4060, 0x57, 0x93D7D93C96518E53ull, &loudness, &g_loudness}, {0x4BF8A10, 0x5B, 0x3ABE57D595F9AD3Full, &setVolume, &g_setVolume}};
bool carries(uintptr_t rva, uint32_t about, uint64_t name) {  // the name within a few bytes of there: an instruction's own bytes may come first
    uint8_t code[32];
    if (!peek(g_base + rva + about - 8, code, sizeof code)) return false;
    for (size_t i = 0; i + 8 <= sizeof code; ++i) if (!memcmp(code + i, &name, 8)) return true;
    return false;
}
bool ready(std::string* why) {
    g_base = base();
    uint32_t pe = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || !peek(g_base + pe + 0x50, &size, 4)) { *why = "not game build 1.0.2.1"; return false; }
    g_size = size;
    if (!hookFns().hook || !hookFns().unhook) { *why = "ViceHook is too old"; return false; }
    for (const Site& s : kSites) if (!carries(s.rva, s.at, s.name)) { *why = util::fmt("the code at %llX differs", (unsigned long long)s.rva); return false; }
    if (!carries(kCreateText, 0x57, 0x2383CE86E9D52467ull)) { *why = "the text function differs"; return false; }
    int32_t v = 0;
    if (!setting(&v)) { *why = "the volume setting isn't where it should be"; return false; }
    if (!nocat::headphones::supported() || !game::nativeOk(0x2D6C7D8A73506B74ull) || !game::nativeOk(0x93D7D93C96518E53ull)) { *why = "something it needs is missing"; return false; }
    return true;
}
void unhook() {
    for (int& id : g_ids) { if (id) hookFns().unhook(id); id = 0; }
    g_in = false;
}
void out() {
    giveBack();
    if (g_in) unhook();
    g_which = kOther;
    g_block = 0;
}
bool in(std::string* why) {
    if (!ready(why)) return false;
    HMODULE self = g_module;
    for (int i = 0; i < 6; ++i) {
        uint8_t now[16];
        void* const at = reinterpret_cast<void*>(g_base + kSites[i].rva);
        if (!peek(g_base + kSites[i].rva, now, sizeof now) ||
            !(g_ids[i] = hookFns().hook(self, at, reinterpret_cast<void*>(kSites[i].ours), reinterpret_cast<void**>(kSites[i].was), now, sizeof now))) {
            *why = util::fmt("%llX can't be hooked", (unsigned long long)kSites[i].rva);
            unhook();
            return false;
        }
    }
    return g_in = true;
}
void tick(const Ped& me, double now) {
    static double s_next = 0;
    if (!g_checked) recover();
    if (!g_on) { if (g_in || g_swapped) out(); return; }
    if (!g_in) {
        std::string why;
        if (!in(&why)) {
            g_on = false;
            util::log("radio wheel: off: %s", why.c_str());
            return util::toast("Radio Volume Button can't run in this game: %s", why.c_str());
        }
    }
    if (yes(CAM::IS_SCREEN_FADED_OUT())) return giveBack();
    if (now < s_next) return;
    s_next = now + 0.1;
    const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    g_ped.set(me);
    g_car.set(car);
    const bool wearing = nocat::headphones::state(me, nullptr);
    g_wearing = wearing;
    int tier = -1;
    if (wearing) tier = g_tier;
    else if (car.valid() && yes(vh::invoke<BOOL>(0x2D6C7D8A73506B74ull, car, FALSE))) tier = tierOf(vh::invoke<float>(0x93D7D93C96518E53ull, car));
    hold(tier);
}
}  // namespace wheel
