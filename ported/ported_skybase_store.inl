// The game's own store menus, up in the skybase: Ammu-Nation's, the clothing store's and the gunsmith's. Appended to native_wardrobe.cpp (it uses that file's way
// of calling the story's script). A store's menu is a controller of the shared script (guns 0x4B21, clothes 0x1C4B, gunsmith 0x2D34), a sibling of the barber's
// (0x2B93). The script "worldshops" makes one inside a real store; the makers 0x7957D2 and 0x78AAA7 take services the story has anyway, so here one is made
// the same way, as vccMake does for the mod shop. The gunsmith's is always there. Prices are 0 while a menu is open (barberfree). Build 1.0.2.1 only.
#include <deque>
#include <unordered_set>
namespace nativeWardrobe {
namespace store {
enum Kind { Guns, Wear, Kits };
struct Info { const char* name; uint32_t index; uint64_t hash; uint32_t maker, prepare, start, ready, session; };
constexpr Info kInfo[3] = {{"guns", 0x4B21, 0xA84CCF68DB45DABEull, 0x7957D2, 0x3C8A8E, 0x704DF4, 0x3C8B46, 0x120},
                           {"clothes", 0x1C4B, 0x3F8F10A2FE2014E0ull, 0x78AAA7, 0x65F0D0, 0x16C08E, 0x16C142, 0x148},
                           {"gunsmith", 0x2D34, 0x65ED24553548C745ull, 0, 0x6A1284, 0x23C83A, 0, 0xE0}};
#include "ported_skybase_store_stock.inl"
#include "ported_skybase_store_place.inl"
struct Service { uint32_t index; uint64_t hash; };
constexpr Service kPlace{0x462E, 0x9D6D6D55C807C912ull}, kSeen{0x1550, 0x305AC2F7B315B8BEull}, kSeenA{0x67A0, 0xE7B7234B18AF2F79ull}, kSeenB{0x27CD, 0x59CB85A841E557FCull};
bool isA(ScriptContext s, uint64_t o, Service k) { const auto t = typeRecord(s.shared, k.index, k.hash); return t && o > 0x10000 && !(o & 7) && uintptr_t(read<uint64_t>(uintptr_t(o)) & kObjectTypeMask) == t; }
struct Story { uintptr_t image = 0, prog = 0, scope = 0, list = 0, barber = 0; ScriptContext s; std::vector<uint64_t> all; };
uint64_t in(const Story& st, Service k) { const auto t = typeRecord(st.s.shared, k.index, k.hash); for (const uint64_t o : st.all) if (t && uintptr_t(read<uint64_t>(uintptr_t(o)) & kObjectTypeMask) == t) return o; return 0; }
bool story(Story* st, std::string* why) {  // the story's own scope: the one whose list has the barber controller
    st->image = reinterpret_cast<uintptr_t>(getGameBase()), st->s = currentStoryScript();
    if (vmUncertain) return *why = "restart the game first", false;
    if (!st->image || getGameVersion() != kBuild || !compatibleEntry(st->image + kScriptCall)) return *why = "not this build of the game", false;
    if (!st->s.shared) return *why = "the story is not ready", false;
    unsigned n = 0;
    std::vector<uintptr_t> barbers, scopes;
    findOfType(st->image, st->s, kBarberIndex, kBarberHash, &n, &barbers);
    for (const uintptr_t b : barbers) {
        const auto prog = read<uintptr_t>(uintptr_t(read<uint64_t>(read<uintptr_t>(b + 0x18)) & kObjectTypeMask) + 0x50);
        scopes.clear();
        findOfType(st->image, st->s, 0x89C, 0xFE6A149559940832ull, &n, &scopes, prog);
        for (const uintptr_t o : scopes) {
            const auto list = read<uintptr_t>(read<uintptr_t>(o + 8) + 8), arr = list ? read<uintptr_t>(list + 8) : 0;
            const auto count = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
            std::vector<uint64_t> all;
            for (uint32_t i = 0; i < count; ++i) if (const auto x = read<uint64_t>(arr + 0x28 + 8 * i)) all.push_back(x);
            if (std::find(all.begin(), all.end(), b) == all.end()) continue;
            const Service kits{kInfo[Kits].index, kInfo[Kits].hash};  // the story has a gunsmith's too; a store near by has its own scope without one or without the wardrobe
            Story t = *st;
            t.all = all;
            if (!in(t, kits) || !in(t, {0x1BFF, 0x3EDA3A7ABD0045D0ull}) || all.size() <= st->all.size()) continue;
            st->all = all, st->scope = o, st->list = list, st->prog = prog, st->barber = b;
        }
    }
    util::log("store: %zu barbers, the story's list has %zu parts", barbers.size(), st->all.size());
    if (!st->scope) return *why = "the story's shops were not found", false;
    return true;
}
bool call(const Story& st, uint32_t at, std::initializer_list<uint64_t> with, uint32_t returns = 0, uint64_t* r = nullptr, uintptr_t program = 0) {
    uint64_t a[16] = {}, none[4] = {};
    std::copy(with.begin(), with.end(), a);
    FunctionRef f{at, 0, program ? program : st.s.shared};
    return callOnStoryScript(st.image + kScriptCall, st.s, &f, uint32_t(with.size()), a, returns, r ? r : none);
}
uint64_t fresh(const Story& st, Service k) { const auto t = typeRecord(st.s.shared, k.index, k.hash); return t ? newObject(st.image, t) : 0; }
uintptr_t listed(const Story& st, Kind kind, bool* old) {  // the store's controller in the story's list. The collector moves a young one: its address stays once it is old
    const auto rec = typeRecord(st.s.shared, kInfo[kind].index, kInfo[kind].hash);
    const auto arr = read<uintptr_t>(st.list + 8);
    const auto n = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
    for (uint32_t i = n; rec && i-- > 0;) {
        const auto o = read<uintptr_t>(arr + 0x28 + 8 * i);
        if (!o || uintptr_t(read<uint64_t>(o) & kObjectTypeMask) != rec) continue;
        const auto young = read<uintptr_t>(st.image + 0xABCE178);  // the collector's own test (game+1C3E80): the young ones live in the 2 MB from here
        *old = young && (o < young || o > young + 0x1FFFFF);
        return o;
    }
    return 0;
}
std::string typeText(uint64_t o) {
    if (o < 0x10000 || (o & 7)) return util::fmt("%llX", (unsigned long long)o);
    const auto t = uintptr_t(read<uint64_t>(uintptr_t(o)) & kObjectTypeMask);
    return typeOk(t) ? util::fmt("%X/%016llX", read<uint32_t>(t + 0x1C), (unsigned long long)read<uint64_t>(t + 0x10)) : "no object";
}
uintptr_t partOf(const Story& st, uintptr_t ctl, uint32_t index, uint64_t hash) {  // a controller's list of parts, as shopLock reads it
    const auto rec = typeRecord(st.s.shared, index, hash);
    const auto list = read<uintptr_t>(read<uintptr_t>(ctl + 0x10) + 8), items = list ? read<uintptr_t>(list + 8) : 0;
    const auto n = items ? (std::min)(read<uint32_t>(items + 8), 64u) : 0u;
    for (uint32_t i = 0; rec && i < n; ++i) if (const auto o = read<uintptr_t>(items + 0x28 + 8 * i); o > 0x10000 && !(o & 7) && uintptr_t(read<uint64_t>(o) & kObjectTypeMask) == rec) return o;
    return 0;
}
// What a store's menu is made with are services of the story, and the story has given the very same ones to its own barber and wardrobe: they are read there. Each
// has to be of the type build 1.0.2.1 has in that place, else nothing is made.
bool make(const Story& st, Kind kind, std::string* why) {
    const auto b = st.barber, w = uintptr_t(in(st, {0x1BFF, 0x3EDA3A7ABD0045D0ull}));
    const auto when = partOf(st, b, 0x51AF, 0xB726B229B2A7A1F3ull), kept = partOf(st, b, 0x3C07, 0x866DE8415D61EBE7ull);
    enum { A1, A2, A3, A4, Hidden, Names, Show, Payer, Dress, Look, When, Kept, Count };
    const struct { const char* name; uint64_t o; uint32_t index; } got[Count] = {
        {"a1", read<uint64_t>(b + 0x98), 0}, {"a2", read<uint64_t>(b + 0xA0), 0}, {"a3", read<uint64_t>(b + 0xA8), 0}, {"a4", read<uint64_t>(b + 0xB0), 0}, {"25037", read<uint64_t>(b + 0xB8), 24165},
        {"5787", read<uint64_t>(b + 0xD8), 1544}, {"26817", read<uint64_t>(b + 0xD0), 5590}, {"27849", read<uint64_t>(b + 0xE0), 27085}, {"21068", read<uint64_t>(b + 0xC8), 329},
        {"look", read<uint64_t>(w + 0xD8), 1233}, {"24682", when ? read<uint64_t>(when + 8) : 0, 18726}, {"15460", kept ? read<uint64_t>(kept + 0x18) : 0, 865}};
    bool all = true;
    for (const auto& g : got) {
        const auto t = g.o > 0x10000 && !(g.o & 7) ? uintptr_t(read<uint64_t>(uintptr_t(g.o)) & kObjectTypeMask) : 0;
        const bool good = t && typeOk(t) && (!g.index || read<uint32_t>(t + 0x1C) == g.index);
        util::log("store: service %s %s: %s", g.name, good ? "is there" : "is NOT as it should be", typeText(g.o).c_str());
        all &= good;
    }
    if (!all) return *why = "a part of the game's shops is not where it should be", false;
    const auto o = [&](int i) { return got[i].o; };
    uint64_t r[4] = {};
    const bool ok = kind == Guns ? call(st, kInfo[Guns].maker, {st.scope, o(A1), o(A2), o(A3), o(A4), o(Names), o(Look), o(When), o(Show), o(Payer), o(Look), o(Kept), 0, o(Hidden), 0}, 1, r)
                                 : call(st, kInfo[Wear].maker, {st.scope, o(A1), o(A2), o(A3), o(A4), o(When), o(Names), o(Dress), o(Show), o(Payer), o(Kept), 0, o(Hidden)}, 1, r);
    if (!ok || !isA(st.s, r[0], {kInfo[kind].index, kInfo[kind].hash})) return *why = "the game's maker failed", false;
    const bool added = call(st, 0x22047, {st.list, r[0]}, 0, nullptr, st.prog);  // keeps it alive, and the story runs it with its other parts
    util::log("store: %s made at %llX, added %d", kInfo[kind].name, (unsigned long long)r[0], added);
    return added || (*why = "the story did not take the shop", false);
}
enum class Step { Off, Start, Wait, Open } g_step = Step::Off;
Kind g_kind = Guns;
uintptr_t g_ctl = 0;
double g_since = 0;
uint32_t g_stock = 0;  // another store's stock than the usual one (lab)
uint32_t g_flags[2] = {0, 0x52};
double g_shutAt = 0;  // asked to close from outside
bool alive() { return g_ctl && (read<uintptr_t>(g_ctl + 0x68) || read<uintptr_t>(g_ctl + kInfo[g_kind].session)); }
std::string state() {
    if (!g_ctl) return "off";
    const auto t = read<uintptr_t>(g_ctl + 8);
    return util::fmt("asked %X, task %u, app %d, session %d, flag88 %u", read<uint32_t>(g_ctl + 0x20), t ? read<uint32_t>(t + 8) : 0, read<uintptr_t>(g_ctl + 0x68) != 0, read<uintptr_t>(g_ctl + kInfo[g_kind].session) != 0, read<uint32_t>(g_ctl + 0x90) & 0xFF);
}
void over() {
    if (g_vccSlot && g_vccWas && g_vcc == Vcc::Off && read<uintptr_t>(g_vccSlot) == g_ctl) put64(g_vccSlot, g_vccWas);
    if (g_vcc == Vcc::Off) g_vccSlot = g_vccWas = 0;
    stock::off();
    place::leave();
    barberfree::freeOff();
    loadLimitOff();
    g_ctl = 0, g_step = Step::Off, g_shutAt = 0;
}
void unloading() {  // this copy of the menu goes: the prices back; a menu that is up stays the game's to close
    if (g_step == Step::Off) return;
    if (!alive()) return over();
    stock::off(), place::off(), barberfree::freeOff(), loadLimitOff();
}
// Where the clothes are tried on: the game shows you some 4 m before the camera, facing it. At a counter the camera would stand behind whoever works there, so the nearest
// place is taken with that much room before you, and room around you; the way you stand if that is free.
float freeWay(const Vector3& from, float dx, float dy, float len) {  // how far nothing stands in the way, anybody counts
    const Vector3 a = game::vec(from.x, from.y, from.z), b = game::vec(from.x + dx * len, from.y + dy * len, from.z);
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a, b, -1, game::me(), 7);
    alignas(16) uint32_t hit[4] = {}, ent[4] = {};
    alignas(16) float end[4] = {}, normal[4] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return len;  // GET_SHAPE_TEST_RESULT
    return std::hypot(end[0] - from.x, end[1] - from.y);
}
void roomFor(Vector3* p, float* head) {  // p: the middle of the body
    constexpr float kNeed = 4.2f;
    const Vector3 was = *p;
    const float own = camRad() ? *head * 57.29578f : *head;
    float best = -1.f, bestHead = own, bestWay = 0.f;
    constexpr float kRays[][2] = {{0.f, 0.25f}, {0.f, 0.6f}, {0.f, -0.2f}, {-0.35f, 0.25f}, {0.35f, 0.25f}, {-0.35f, 0.6f}, {0.35f, 0.6f}, {-0.62f, 0.25f}, {0.62f, 0.25f}, {-0.62f, 0.6f}, {0.62f, 0.6f}, {-0.35f, -0.2f},
        {0.35f, -0.2f}, {-0.9f, 0.25f}, {0.9f, 0.25f}, {-0.9f, 0.6f}, {0.9f, 0.6f}, {0.f, -0.65f}, {-0.45f, -0.65f}, {0.45f, -0.65f}};  // to the side, up; the last three: at the knees
    for (const size_t rays : {std::size(kRays), std::size(kRays) - 3}) if (best < 0.f)  // free down to the knees, or else from the waist up
    for (float out = 0.f; out < 3.6f && best < 0.f; out += 0.6f)
        for (int d = 0; d < (out > 0.f ? 12 : 1); ++d) {
            const float a = float(d) * 0.5235988f, ox = std::cos(a), oy = std::sin(a);
            if (out > 0.f && freeWay(game::vec(was.x, was.y, was.z + 0.2f), ox, oy, out + 0.45f) < out + 0.4f) continue;
            const Vector3 at = game::vec(was.x + ox * out, was.y + oy * out, was.z);
            for (int k = 0; k < 16; ++k) {
                const float yaw = own + float((k + 1) / 2) * (k & 1 ? 22.5f : -22.5f), rad = yaw * 0.0174532925f, dx = -std::sin(rad), dy = std::cos(rad);
                float way = kNeed;
                for (size_t i = 0; i < rays && way > bestWay; ++i) way = std::min(way, freeWay(game::vec(at.x + dy * kRays[i][0], at.y - dx * kRays[i][0], at.z + kRays[i][1]), dx, dy, kNeed));
                if (way <= bestWay) continue;
                if (freeWay(at, -dx, -dy, 0.5f) < 0.5f || freeWay(at, dy, -dx, 0.5f) < 0.5f || freeWay(at, -dy, dx, 0.5f) < 0.5f) continue;
                bestWay = way, *p = at, bestHead = yaw;
                if (way >= kNeed) { best = out; break; }
            }
            if (best >= 0.f) break;
        }
    *head = camRad() ? bestHead * 0.0174532925f : bestHead;
    util::log("store: tried on %.1f m from where you stand, turned %.0f, %.1f m free before the camera", std::hypot(p->x - was.x, p->y - was.y), bestHead - own, bestWay);
}
struct Place { Vector3 at{}; float head = 0; bool on = false; } g_place;  // a place known to be free, for the next menu that is opened
bool begin(Kind kind, std::string* why) {  // worker fiber, on foot as Jason or Lucia
    if (g_step != Step::Off || nocatShopUp()) return *why = "a menu is already open", false;
    const Ped me = game::me();
    const Vector3 began = game::coords(me);
    const int lead = game::lead();
    if (lead != 0 && lead != 1) return *why = "only as Jason or Lucia", false;
    Story st;
    if (!story(&st, why)) return false;
    static const bool s_unload = util::onPluginUnload(&unloading);
    (void)s_unload;
    const Service k{kInfo[kind].index, kInfo[kind].hash};
    uintptr_t ctl = uintptr_t(in(st, k));
    if (!ctl) {
        if (!make(st, kind, why)) return false;
        bool old = false;
        const double from = util::now();
        while ((!(ctl = listed(st, kind, &old)) || !old) && util::now() < from + 25.0) WAIT(0);
        util::log("store: %s at %llX, settled %d after %.1f s", kInfo[kind].name, (unsigned long long)ctl, old, util::now() - from);
        if (!ctl || !old) return *why = "the shop did not settle", false;
    }
    g_kind = kind, g_ctl = ctl;
    if (alive()) return g_ctl = 0, *why = "the shop is still closing", false;
    if (kind != Kits && !vccEnlist(st.image, st.s, ctl)) return over(), *why = "the story does not run the shop", false;
    g_step = Step::Start;
    const shopLock::Lock lock = shopLock::of(st.s, ctl);
    if (lock == shopLock::Lock::Held) return over(), *why = "the game keeps its shops closed right now", false;
    loadLimitOn(st.s.shared);
    barberfree::freeOn();
    if (!place::on()) return over(), *why = "the shop's place could not be prepared", false;
    const uint32_t from = kind == Kits ? 0 : stock::on(kind == Wear, lead == 1 ? 1 : 2);
    if (kind != Kits && !from) return over(), *why = "the stock is not as it should be", false;
    uint64_t r[4] = {};
    if (!call(st, kInfo[kind].prepare, {ctl}, 1, r)) return over(), *why = "the shop did not get ready", false;
    if (kInfo[kind].ready) {  // its scenes have to be there first
        const double from = util::now();
        for (r[0] = 0; !(r[0] & 0xFF) && util::now() < from + 20.0; WAIT(0)) if (!call(st, kInfo[kind].ready, {ctl}, 1, r)) break;
        util::log("store: %s: its scenes %s after %.1f s", kInfo[kind].name, (r[0] & 0xFF) ? "there" : "NOT there", util::now() - from);
        if (!(r[0] & 0xFF)) return over(), *why = "the shop did not load", false;
    }
    Vector3 p = game::coords(me);
    if (!(me == game::me()) || game::dist(p, began) > 3.f || std::fabs(p.z - began.z) > 1.f) return over(), *why = "you walked away", false;  // it would hold you wherever you are now, in the air too
    float head = game::heading(me);
    const float floor = p.z - floorBelow(me);
    const Place known = std::exchange(g_place, Place{});
    if (known.on && game::dist(known.at, p) < 4.f) p.x = known.at.x, p.y = known.at.y, head = known.head, util::log("store: %s at the counter's own place", kind == Wear ? "tried on" : "shown");
    else if (kind == Wear) roomFor(&p, &head);
    const float rad = camRad() ? head : head * 0.0174532925f;
    auto bits = [](float f) { uint32_t u; memcpy(&u, &f, 4); return u; };
    bool ok = false;
    if (kind == Wear) {
        uint32_t what[8] = {}, where[12] = {bits(p.x), bits(p.y), bits(floor), bits(p.x), bits(head), g_flags[1], lead == 1 ? kJason : kLucia, 0xA5B6815Eu};
        what[3] = what[4] = g_stock ? g_stock : from;
        uint64_t a[11] = {ctl}, none[2] = {};
        memcpy(a + 1, what, sizeof what), memcpy(a + 5, where, sizeof where);
        if (lock == shopLock::Lock::Pastime) shopLock::pass(st.s, ctl);
        FunctionRef f{kInfo[kind].start, 0, st.s.shared};
        ok = callOnStoryScript(st.image + kScriptCall, st.s, &f, 11, a, 1, none);
    } else {
        const uint64_t at = fresh(st, kPlace);  // where the gun is shown: an arm's length before you
        if (!at) return over(), *why = "no place for the shop", false;
        const float pos[4] = {p.x - std::sin(rad) * 1.2f, p.y + std::cos(rad) * 1.2f, floor + 1.05f, 0.f};
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at + 8), pos, sizeof pos, nullptr);
        const uint32_t view[1] = {0xB33AC0DCu};
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at + 0x18), &head, 4, nullptr);
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at + 0x40), view, 4, nullptr);
        uint32_t what[14] = {};
        what[2] = kind == Guns ? (g_stock ? g_stock : from) : util::joaat("Default");
        what[9] = g_flags[0];
        uint64_t a[10] = {ctl}, none[2] = {};
        memcpy(a + 1, what, sizeof what);
        a[8] = at;
        if (kind == Guns) {  // what you have looked at: two empty lists
            const uint64_t seen = fresh(st, kSeen), s1 = fresh(st, kSeenA), s2 = fresh(st, kSeenB);
            if (!seen || !s1 || !s2 || !call(st, 0x566516, {s1, 0}) || !call(st, 0x1F12CC, {s2, 0})) return over(), *why = "the shop's lists were not made", false;
            put64(seen + 8, s1), put64(seen + 0x10, s2);
            if (!isA(st.s, seen, kSeen) || !isA(st.s, s1, kSeenA) || !isA(st.s, s2, kSeenB) || !isA(st.s, at, kPlace)) return over(), *why = "try again", false;  // moved in between
            a[9] = seen;
        }
        if (lock == shopLock::Lock::Pastime) shopLock::pass(st.s, ctl);
        FunctionRef f{kInfo[kind].start, 0, st.s.shared};
        ok = callOnStoryScript(st.image + kScriptCall, st.s, &f, kind == Guns ? 10 : 9, a, 1, none);
    }
    if (!ok) return over(), *why = "the shop did not start", false;
    g_step = Step::Wait, g_since = util::now();
    util::log("store: %s started, lock %d: %s", kInfo[kind].name, int(lock), state().c_str());
    return true;
}
void shut() {  // closed from outside, as the game does it: the menu's own way out. Worker fiber
    if (g_step != Step::Wait && g_step != Step::Open) return;
    Story st;
    st.image = reinterpret_cast<uintptr_t>(getGameBase()), st.s = currentStoryScript();
    if (!g_ctl || !st.s.shared || vmUncertain) return;
    util::log("store: asked to close from outside, %d: %s", call(st, 0x1F07EC, {g_ctl}), state().c_str());  // as its own back button
    g_shutAt = util::now();
}
void tick(double now) {  // from barberTick's place, every frame
    place::tick(now);
    if (g_step != Step::Wait && g_step != Step::Open) return;
    static std::string s_was;
    if (const std::string is = state(); is != s_was) util::log("store: %.2f s: %s", now - g_since, (s_was = is).c_str());
    static double s_look = 0, s_other = 0;  // a save was loaded with the menu up: what stands at that address is no shop of this story any more, and alive() can't tell
    if (now >= s_look || s_look - now > 2.0) {
        s_look = now + 0.5;
        const ScriptContext s = currentStoryScript();
        const bool other = !game::exists(game::me()) || (s.shared && typeRecord(s.shared, kInfo[g_kind].index, kInfo[g_kind].hash) && !isA(s, g_ctl, {kInfo[g_kind].index, kInfo[g_kind].hash}));
        if (!other) s_other = 0;
        else if (!s_other || s_other < g_since) s_other = now;
        else if (now - s_other > 2.0) return util::log("store: another story runs: the shop is no longer ours"), s_other = 0, over();
    }
    shopLock::tick();
    if (read<uintptr_t>(g_ctl + 0x68)) g_step = Step::Open;
    if (g_shutAt && alive() && now - g_shutAt > 6.0) {  // it did not go: broken off
        g_shutAt = now + 1e6;
        jobs::post("Skybase shop", [] {
            Story st;
            st.image = reinterpret_cast<uintptr_t>(getGameBase()), st.s = currentStoryScript();
            if (g_ctl && st.s.shared && !vmUncertain) util::log("store: broken off, %d", call(st, 0x60F43B, {g_ctl}, 1));
        });
    }
    if (alive() || (g_step == Step::Wait && now - g_since < 12.0)) return;
    util::log("store: %s over after %.1f s%s", kInfo[g_kind].name, now - g_since, g_step == Step::Wait ? ", it never came" : "");
    over();
}
}  // namespace store
bool storeOpen(int kind, std::string* why) { return store::begin(store::Kind(kind), why); }
int storeUp() { return store::g_step == store::Step::Off ? 0 : store::g_step == store::Step::Open ? 2 : 1; }
void storeShut() { store::shut(); }
void storePlace(const Vector3& at, float head) { store::g_place = {at, head, true}; }  // where the clothes are tried on, the next time
void storeTick(double now) { store::tick(now); }
}  // namespace nativeWardrobe
