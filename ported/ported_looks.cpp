// Your face, your hair and how you stand.
//   Makeup Stays On            persistent-makeup, Vausito, 579e710 (MIT)
//   Tie Up / Untie Hair        hair-control, Vausito, e7bbd9a; untied stays untied at home: 1.1.0, c46962f (MIT)
//   Action Mode Walk, Unstick Me
//                              Kerosene pull request #512, maqrashi, 86a7b15 (MIT)
// The Here menus' tattoo fixes, Wearing Now's gear and the two wardrobe crash fixes are in src/.
// The licences are in licenses/ported/looks.txt.
#include "kerosene.h"
#include "seh.h"
#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

namespace nativeWardrobe {
}  // namespace nativeWardrobe

namespace nocat::ported_looks {
namespace {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
bool yes(BOOL b) { return (b & 0xFF) != 0; }  // some of the game's answers fill only the low byte
bool peek(u64 from, void* to, size_t n) {
    SIZE_T got = 0;
    return from > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from), to, n, &got) && got == n;
}
template <class T> bool get(u64 at, T& v) { return peek(at, &v, sizeof v); }
u64 fnv(const u8* p, unsigned n) { u64 x = 0xcbf29ce484222325ull; for (unsigned i = 0; i < n; ++i) x = (x ^ p[i]) * 0x100000001b3ull; return x; }
u8* base() {  // null: not the build these places were found in
    static u8* const b = [] {
        const u64 g = reinterpret_cast<u64>(getGameBase());
        u32 pe = 0, stamp = 0;
        return g && get(g + 0x3C, pe) && pe < 0x1000 && get(g + pe + 8, stamp) && stamp == KEROSENE_GAME_BUILD ? reinterpret_cast<u8*>(g) : nullptr;
    }();
    return b;
}
struct Sig { u64 at, hash; };  // fingerprint of 16 bytes
bool known(const Sig* s, size_t n, const char* what) {
    if (!base()) return util::log("ported_looks: %s off: not game build 1.0.2.1", what), false;
    for (size_t i = 0; i < n; ++i) {
        u8 q[16];
        if (!peek(u64(base()) + s[i].at, q, 16) || fnv(q, 16) != s[i].hash) return util::log("ported_looks: %s off: the game's code differs at %llX", what, (unsigned long long)s[i].at), false;
    }
    return true;
}
template <class F> F fn(u64 rva) { return reinterpret_cast<F>(base() + rva); }
constexpr u32 kLucia = 0xD058819Fu, kJason = 0x072B3FF4u;

// ---- Makeup Stays On ----
// Two calls inside the engine go through here while it is on (in memory only):
//  - "wear the makeup down to level N" (swimming, water, sweat, hits, a day passing): refused for Lucia. If her makeup is already worn,
//    it is set back to clean, with the same steps as the game's own wear function;
//  - "is she wearing makeup?" (asked by the sink, the shower and sleeping before they take it off): answered no.
// Missions are left alone: when a mission's own script makes the call, the game does what it wants. The mirror and the salon change
// makeup in another way, which is not touched.
namespace makeup {
bool g_want = false, g_on = false;
int g_ok = 0;  // 0 not looked at, 1 the game's code is as expected, -1 it isn't
constexpr u32 kMakeup = 0x636E10u, kWorn = 0x3DB5F65Au, kClean = 0x44E21C90u;  // item category, "worn outfit" slot, state "not worn"
constexpr u64 kStore = 0x78ABA10;  // the characters' records
// outfit from its number; worn makeup piece {id, state}; wear level of a state; set the state of a piece; game time; refresh the character
constexpr u64 kOutfit = 0x1143140, kPiece = 0x27C8A90, kLevelOf = 0x27C8BA0, kSet = 0x2777970, kTime = 0x27C2F60, kRefresh = 0x27C6390;
const Sig kSigs[] = {{kOutfit, 0x077223AD2B886419ull}, {kPiece, 0xBACD33F17FF062C0ull}, {kLevelOf, 0xD4F29CD95EFB17DEull},
                     {kSet, 0x0581822394150EF5ull}, {kTime, 0xF4F9B23C0C1A4976ull}, {kRefresh, 0x1127449930D6EF45ull}};
struct Site { u64 at, to; };
const Site kSites[2] = {{0x3E92996, 0x3E94D50},   // wear down (character, level)
                        {0x3E8C191, 0x3EA02F0}};  // is this category worn? (ped, category)
// Just before each native the script interpreter stores where it is in the top frame: [thread+0x48] -> {u64 code address, u64 program}.
// The running thread is in the game's TLS block. Program: name hash +0x10, code +0xE8, size +0xF8.
u32 callingScript(u32* at = nullptr) {  // 0: could not be read. at: how far into its code
    static int slot = -1;
    const u64* tls = reinterpret_cast<const u64*>(__readgsqword(0x58));
    if (!tls) return 0;
    for (int i = slot < 0 ? 0 : slot; i < (slot < 0 ? 128 : slot + 1); ++i) {
        u64 block, th, top, q[2], code;
        u32 prog, size;
        if (!get(u64(tls + i), block)) break;
        if (!block || !get(block + 0x1478, th) || !th || !get(th + 0x48, top) || !top) continue;
        if (!peek(top, q, 16) || !q[0] || !q[1] || !get(q[1] + 0x10, prog) || !get(q[1] + 0xE8, code) || !get(q[1] + 0xF8, size)) continue;
        if (!prog || q[0] < code || q[0] >= code + size) continue;
        slot = i;
        if (at) *at = u32(q[0] - code);
        return prog;
    }
    return 0;
}
bool everyday(u32 script) { return script == 0x08D17348u || script == 0x17CA1D94u; }  // the two scripts behind everyday wear and washing
struct Rec { u32 has, item, state, outfit; u64 at; };
Rec record() {
    Rec r = {};
    u64 p;
    u16 n;
    if (!get(u64(base()) + kStore, p) || !get(u64(base()) + kStore + 8, n) || !p || n > 64) return r;
    for (int i = 0; i < n; ++i, p += 0x948) {
        u8 e[0x40];
        if (!peek(p, e, sizeof e)) return r;
        u32 who;
        memcpy(&who, e, 4);
        if (who != kLucia) continue;
        r.has = 1, r.at = p;
        memcpy(&r.item, e + 0x30, 4);
        memcpy(&r.state, e + 0x34, 4);
        u16 c;
        u64 list;
        memcpy(&c, e + 0x18, 2);
        memcpy(&list, e + 0x10, 8);
        static thread_local u32 s[256][4];
        if (c && c <= 256 && peek(list, s, 16ull * c)) for (int k = 0; k < c; ++k) if (s[k][0] == kWorn) { r.outfit = s[k][1]; break; }
        return r;
    }
    return r;
}
int level(const Rec& r, u32* q) {  // wear level on her face, q = {piece, state}; -1: no makeup piece. The game's thread only.
    u32 n;
    if (!r.outfit || (r.outfit & 0xFFFF) == 0xFFFF) return -1;
    u8* o = fn<u8* (*)(u32)>(kOutfit)(r.outfit);  // checked first, like the game does: the next function needs an outfit
    if (!o || !get(u64(o) + 4, n) || !n) return -1;
    if (!fn<u8 (*)(u32, u32*)>(kPiece)(kLucia, q)) return -1;
    return int(fn<u32 (*)(u32)>(kLevelOf)(q[1]));
}
u32 g_keep = 0;  // makeup a mission wore down on purpose: not cleaned as long as it is worn
volatile LONG g_blocked = 0;
void clean() {  // the same steps as the game's wear function, with the state "not worn"
    const Rec r = record();
    u32 q[2] = {0, 0};
    const int l = r.item ? level(r, q) : -1;
    if (g_keep && (r.item != g_keep || l == 0)) g_keep = 0;
    if (l < 0 || g_keep || (l == 0 && r.state == kClean)) return;
    // After loading a save, the piece on her face is clean while the record still holds the old wear: only the record is set then,
    // once a minute at most.
    static DWORD last = 0;
    const DWORD now = GetTickCount();
    if (l == 0) { if (last && now - last < 60000) return; last = now ? now : 1; }
    u32 pair[2] = {q[0], kClean};
    if (l > 0 && !fn<u8 (*)(u32*, u32)>(kSet)(pair, r.outfit)) return;
    *reinterpret_cast<u32*>(r.at + 0x34) = kClean;
    *reinterpret_cast<u64*>(r.at + 0x38) = fn<u32 (*)(u32)>(kTime)(kLucia);
    fn<void (*)(u32)>(kRefresh)(kLucia);
}
void myWear(u32 who, u32 want) {
    const auto f = fn<void (*)(u32, u32)>(kSites[0].to);
    if (who != kLucia || !want || !g_on) return f(who, want);
    const u32 script = callingScript();
    if (everyday(script)) { InterlockedIncrement(&g_blocked); return clean(); }
    f(who, want);
    if (script) { const Rec r = record(); u32 q[2]; if (r.item && level(r, q) > 0) g_keep = r.item; }
}
u8 myWorn(void* ped, u32 cat) {
    const u8 r = fn<u8 (*)(void*, u32)>(kSites[1].to)(ped, cat);
    if (cat != kMakeup || !r || !g_on || !everyday(callingScript())) return r;
    InterlockedIncrement(&g_blocked);
    clean();
    return 0;
}
bool point(const Site& s, u64 from, u64 to) {  // the call's target, in one go (one cache line)
    u8* c = base() + s.at;
    u8 w[8];
    if (!peek(u64(c), w, 8) || w[0] != 0xE8) return false;
    int d;
    memcpy(&d, w + 1, 4);
    if (u64(c) + 5 + (long long)d != from) return false;
    const long long far_ = (long long)(to - (u64(c) + 5));
    if (far_ > 0x7FFFFFFFll || far_ < -0x7FFFFFFFll) return false;
    d = int(far_);
    memcpy(w + 1, &d, 4);
    LONG64 v;
    memcpy(&v, w, 8);
    DWORD old;
    if (!VirtualProtect(c, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchange64(reinterpret_cast<LONG64*>(c), v);
    VirtualProtect(c, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), c, 8);
    return true;
}
u8* jumps() {  // small jumps, close enough to the game for its 32-bit calls. Made once and kept: a thread may still be on its way through
    static u8* t = nullptr;
    if (t) return t;
    for (u64 d = 0x10000; d < 0x70000000 && !t; d += 0x10000)
        for (int s = 0; s < 2 && !t; ++s) t = static_cast<u8*>(VirtualAlloc(reinterpret_cast<void*>((u64(base()) + kSites[0].at + (s ? d : 0 - d)) & ~0xFFFFull), 256, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!t) return nullptr;
    void* const mine[2] = {reinterpret_cast<void*>(&myWear), reinterpret_cast<void*>(&myWorn)};
    const u8 j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    for (int i = 0; i < 2; ++i) memcpy(t + 16 * i, j, 6), memcpy(t + 16 * i + 6, &mine[i], 8);
    FlushInstructionCache(GetCurrentProcess(), t, 256);
    return t;
}
bool ready() {
    if (g_ok) return g_ok > 0;
    g_ok = -1;
    if (!known(kSigs, std::size(kSigs), "Makeup Stays On")) return false;
    for (const Site& s : kSites) {
        u8 q[5];
        int d = 0;
        if (!peek(u64(base()) + s.at, q, 5)) q[0] = 0;
        memcpy(&d, q + 1, 4);
        if (q[0] != 0xE8 || s.at + 5 + (long long)d != s.to) return util::log("ported_looks: Makeup Stays On off: the call at %llX isn't as expected", (unsigned long long)s.at), false;
    }
    g_ok = 1;
    return true;
}
void off();
void on() {
    if (g_on || !ready()) return;
    u8* const t = jumps();
    if (!t) return g_ok = -1, util::log("ported_looks: Makeup Stays On off: no memory near the game");
    g_on = true;
    int n = 0;
    for (int i = 0; i < 2; ++i) n += point(kSites[i], u64(base()) + kSites[i].to, u64(t + 16 * i));
    util::log("ported_looks: Makeup Stays On: %d of 2 calls go through us", n);
    if (n != 2) off(), g_ok = -1;  // both or none
}
void off() {
    if (!g_on) return;
    g_on = false;
    u8* const t = jumps();
    int n = 0;
    for (int i = 0; i < 2; ++i) n += point(kSites[i], u64(t + 16 * i), u64(base()) + kSites[i].to);
    util::log("ported_looks: Makeup Stays On: %d of 2 calls are the game's again", n);
}
void changed() {
    if (!g_want) return off();
    on();
    if (!g_on) g_want = false, util::notify("Makeup Stays On doesn't work on this game version");
}
}  // namespace makeup

// ---- Tie Up / Untie Hair ----
namespace tie {
constexpr u32 kLooks = 0x3DB5F65Au;  // body, hair, makeup (not the clothes)
constexpr u32 kHair = 0x864B03AEu, kTied = 0xC9DA2588u, kLoose = 0x44E21C90u;
constexpr u64 kOutfit = 0x1143140;   // (handle) -> outfit {.., +4 count, +8 pieces of 8 bytes}
constexpr u64 kStates = 0x3E46030;   // (table 0, piece, {room, count, list}) -> the states a piece offers
constexpr u64 kRedress = 0x27C6390;  // (character) -> asks the game's scripts to dress the character again
constexpr u64 kLock = 0xAAD44E0, kEnter = 0x4B40, kLeave = 0x4D9DAB0;  // the lock all these natives take
const Sig kSigs[] = {{kOutfit, 0x077223AD2B886419ull}, {kStates, 0xF7A947BAB736D51Eull}, {kRedress, 0x1127449930D6EF45ull}};
constexpr u64 kHandleOf = 0x0E21C2761D0FB0EBull, kCategoryOf = 0xDD880D8F2B9452E2ull, kChange = 0xE06C2F161AC98A65ull;
bool ready() {
    static const bool ok = known(kSigs, std::size(kSigs), "Tie Up Hair") && game::nativeOk(kHandleOf) && game::nativeOk(kCategoryOf) && game::nativeOk(kChange);
    return ok;
}
struct States { u32 n, e[40]; bool has(u32 x) const { for (u32 i = 0; i < n; ++i) if (e[i] == x) return true; return false; } };
bool statesLocked(u32 piece, void* s) {
    NC_TRY { return fn<u8 (*)(u8, u32, void*)>(kStates)(0, piece, s) != 0; } NC_EXCEPT (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
States states(u32 piece) {
    States r = {};
    struct { u32 room, n; u32* list; } s = {40, 0, r.e};
    fn<void (*)(void*)>(kEnter)(base() + kLock);
    const bool ok = statesLocked(piece, &s);
    fn<void (*)(void*)>(kLeave)(base() + kLock);
    r.n = ok && s.n <= 40 ? s.n : 0;
    return r;
}
struct Hair { u32 outfit, piece, state; int count; };  // count: hair pieces found (-1: looks not ready)
Hair hair(u32 who) {
    Hair c = {0, 0, 0, -1};
    c.outfit = vh::invoke<u32>(kHandleOf, who, kLooks);
    if (!c.outfit || (c.outfit & 0xFFFF) == 0xFFFF) return c;
    const u8* t = fn<u8* (*)(u32)>(kOutfit)(c.outfit);
    struct { u32 x, n; u64 list; } h;
    u32 p[128][2];
    if (!t || !peek(u64(t), &h, sizeof h) || !h.n || h.n > 128 || !peek(h.list, p, 8ull * h.n)) return c;
    c.count = 0;
    for (u32 i = 0; i < h.n; ++i) if (p[i][0] && vh::invoke<u32>(kCategoryOf, p[i][0]) == kHair && !c.count++) { c.piece = p[i][0]; c.state = p[i][1]; }
    return c;
}
u32 played() { const int l = game::lead(); return l == 1 ? kJason : l == 0 ? kLucia : 0; }
const char* blocked(u32 who) {  // null: nothing in the way
    if (!who) return "Only as Jason or Lucia";
    if (weatherfix::missionNow() == 1) return "Not during a mission";
    if (!yes(CAM::IS_SCREEN_FADED_IN()) || yes(ENTITY::IS_ENTITY_DEAD(game::me()))) return "Not right now";
    if (yes(PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE))) return "Only on foot";
    return nullptr;
}
// before: {piece, its state before we tied it}; choice: the piece you want tied (0: none); again: when to put it back;
// loose: the piece you let down, the game may not tie it (0: none)
struct Track { Hair seen; u32 before[2], choice; double again; int times; double since; volatile u32 loose; };
Track g_track[2] = {{{0, 0, 0, -1}}, {{0, 0, 0, -1}}};
Track& track(u32 who) { return g_track[who == kJason]; }
bool write(u32 who, const Hair& c, u32 want) {
    if (!yes(vh::invoke<BOOL>(kChange, c.outfit, u64(c.piece) | u64(want) << 32))) return false;
    Track& v = track(who);
    if (want == kTied && c.state != kTied) { v.before[0] = c.piece; v.before[1] = c.state; }
    v.seen = c;
    v.seen.state = want;
    fn<void (*)(u32)>(kRedress)(who);
    util::log("ported_looks: hair %08X, %08X -> %08X", c.piece, c.state, want);
    return true;
}
u32 untied(const Track& v, const Hair& c, const States& e) {  // the state to go back to: the one before we tied it, else loose, else any other. 0: none
    if (v.before[0] == c.piece && v.before[1] != kTied && e.has(v.before[1])) return v.before[1];
    if (e.has(kLoose)) return kLoose;
    for (u32 i = 0; i < e.n; ++i) if (e.e[i] != kTied) return e.e[i];
    return 0;
}
// At home the game ties the hair by itself (lounge clothes), all in one function of its script "gamemodes". It asks first which states
// the piece offers: for hair you let down the answer to that one question is "none", and it leaves it alone. In memory only, and only
// from the first time you let your hair down until everything is switched off.
const makeup::Site kAsk = {0x3E856C6, 0x3EB1F00};  // (table, piece) -> the list of its states, called under the game's lock
constexpr u32 kGameModes = 0x17CA1D94u, kAsks = 0x2181AF, kAsksEnd = 0x2181C0;
const Sig kAskSigs[] = {{0x3E856A0, 0x53B60073D4E4836Full}, {kAsk.to, 0xA4F6E261C2CE5B4Bull}};
bool g_guard = false;
volatile bool g_inMission = true;
volatile LONG g_kept = 0;
void* myList(u8 table, u32 piece) {  // short, and no log from here
    if (piece && !g_inMission && (piece == g_track[0].loose || piece == g_track[1].loose)) {
        u32 at = 0;
        if (makeup::callingScript(&at) == kGameModes && at >= kAsks && at <= kAsksEnd) { InterlockedIncrement(&g_kept); return nullptr; }
    }
    return fn<void* (*)(u8, u32)>(kAsk.to)(table, piece);
}
bool guard() {
    if (g_guard) return true;
    static int s_ok = 0;
    if (s_ok < 0) return false;
    u8* const t = known(kAskSigs, std::size(kAskSigs), "Untied hair at home") ? makeup::jumps() : nullptr;
    if (!t) return s_ok = -1, false;
    u8* const jump = t + 32;  // after the two of Makeup Stays On
    void* const mine = reinterpret_cast<void*>(&myList);
    const u8 j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(jump, j, 6), memcpy(jump + 6, &mine, 8);
    FlushInstructionCache(GetCurrentProcess(), jump, 16);
    g_guard = makeup::point(kAsk, u64(base()) + kAsk.to, u64(jump));
    s_ok = g_guard ? 1 : -1;
    return util::log("ported_looks: untied hair at home: %s", g_guard ? "kept" : "the game can still tie it"), g_guard;
}
void guardOff() {
    g_track[0].loose = g_track[1].loose = 0;
    if (!g_guard) return;
    g_guard = false;
    if (!makeup::point(kAsk, u64(makeup::jumps() + 32), u64(base()) + kAsk.to)) util::log("ported_looks: untied hair at home: the call isn't ours any more");
}
bool wrong(const Track& v, const Hair& c) { return c.state == kTied ? g_guard && c.piece == v.loose : c.piece == v.choice; }
const char* toggle() {  // what to tell you
    if (!ready()) return "Tying up hair doesn't work on this game version";
    const u32 who = played();
    if (const char* q = blocked(who)) return q;
    Track& v = track(who);
    const Hair c = hair(who);
    if (c.count < 1) return "Your hair isn't ready yet. Try again";
    const States e = states(c.piece);
    if (!e.has(kTied)) return "This hairstyle can't be tied up";
    u32 want = kTied;
    if (c.state == kTied) {
        want = untied(v, c, e);
        if (!want) return "This hairstyle is always tied up";
    }
    const u32 old = v.loose;
    if (want != kTied) { g_inMission = false; guard(); v.loose = c.piece; }  // before the change: the game may answer it at once
    else if (old == c.piece) v.loose = 0;
    if (!write(who, c, want)) { v.loose = old; return "The game wouldn't change your hair"; }
    v.choice = want == kTied ? c.piece : 0;
    v.again = 0;
    v.times = 0;
    return want == kTied ? "Hair tied up" : "Hair untied";
}
std::string now_() {  // the row's value, read once a second
    static double at = -10;
    static std::string s;
    if (util::now() - at < 1.0) return s;
    at = util::now();
    const u32 who = ready() ? played() : 0;
    const Hair c = who ? hair(who) : Hair{0, 0, 0, -1};
    return s = c.count < 1 ? "-" : i18n::tr(c.state == kTied ? "Tied Up" : "Loose");
}
void tick(double now) {  // did the game change it on its own? Your choice again: never in a mission, 3 times a minute at most
    if (!g_track[0].choice && !g_track[1].choice && !g_track[0].loose && !g_track[1].loose) return;
    static double s_next = 0;
    if (now < s_next) return;
    s_next = now + 0.5;
    g_inMission = weatherfix::missionNow() == 1;
    const u32 who = played();
    if (!who || !(track(who).choice || track(who).loose) || blocked(who)) return;
    Track& v = track(who);
    const Hair c = hair(who);
    if (c.count < 1) return;
    if (!wrong(v, c)) { v.again = 0; return; }
    if (v.again <= 0) { v.again = now + 1.0; return; }
    if (now < v.again) return;
    v.again = 0;
    const States e = states(c.piece);
    const u32 want = c.state == kTied ? untied(v, c, e) : e.has(kTied) ? kTied : 0;
    if (!want) return;
    if (now - v.since > 60) { v.since = now; v.times = 0; }
    if (v.times++ >= 3) { v.choice = v.loose = 0; return util::log("ported_looks: the game keeps changing the hair: left"); }
    write(who, c, want);
}
}  // namespace tie

// ---- Action Mode Walk ----
// The game's own combat stance. The game ends it by itself, so it's looked at twice a second. On already (a fight): the
// game's, left alone. Switched off, someone else now or before a reload: ours is turned off and the game decides again.
namespace stance {
bool g_actionMode = false;
Ped g_acting;  // who was put in it
double g_nextAction = 0;
bool ready() {  // IS_PED_USING_ACTION_MODE, SET_PED_USING_ACTION_MODE
    static const bool ok = game::nativeOk(0x2F7A08BAFF18CB97ull) && game::nativeOk(0x1F04AC9828A5330Aull);
    return ok;
}
void back() {
    if (g_acting.valid() && game::exists(g_acting)) PED::SET_PED_USING_ACTION_MODE(g_acting, FALSE, -1);
    g_acting = Ped{};
    g_nextAction = 0;
}
void tick(double now) {
    if (!g_actionMode && !g_acting.valid()) return;
    const Ped me = game::me();
    if (g_acting.valid() && g_acting != me) back();
    if (!g_actionMode || now < g_nextAction || !ready()) return;
    g_nextAction = now + 0.5;
    if (!game::exists(me) || yes(ENTITY::IS_ENTITY_DEAD(me)) || yes(PED::IS_PED_USING_ACTION_MODE(me))) return;
    PED::SET_PED_USING_ACTION_MODE(me, TRUE, -1);  // -1: until it's turned off
    g_acting = me;
}
}  // namespace stance

// ---- Unstick Me ----
// The teleport to a spot's ground (teleport.cpp), with your own place as the spot: from under the map up to its ground, and
// a building's roof gives way to the street beside it.
void unstick() {
    const Ped me = game::me();
    if (!game::exists(me)) return;
    teleport::Request r;
    r.to = game::coords(me);
    r.street = true;
    r.label = i18n::tr("the ground here");
    teleport::go(r);
}

// Everything changed in the game goes back; the switches stay as they are (Remember Options brings them back after a reload).
void letGo() {
    makeup::off();
    tie::guardOff();
    stance::back();
}
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
}  // namespace

void install() {
    util::onPluginUnload(&letGo);  // the game mustn't be left calling into a plugin that's gone
    const int face = ui::create("Face & Hair", "nocat_facehair");  // the Wardrobe links it (in src/)
    ui::get(face).action("Tie Up / Untie Hair", "Ties your hair up, or lets it down again. It stays that way, at home too. Only hairstyles that can be tied up.", [] { const char* t = tie::toggle(); util::notify("%s", i18n::tr(t).c_str()); })
        .val([] { return tie::now_(); })
        .toggle("Makeup Stays On", &makeup::g_want, "Lucia's makeup doesn't wear off in water, from sweat or overnight, and washing doesn't take it off.", [] { makeup::changed(); });
    if (const int m = pageOf("Movement"); m >= 0)
        ui::get(m).toggle("Action Mode Walk", &stance::g_actionMode, "You move as if in a fight all the time.", [] { if (!stance::g_actionMode) stance::back(); })
            .action("Unstick Me", "Stuck in a wall or under the map? Puts you on the ground there, or on the street beside the building.", [] { unstick(); });
    else util::log("ported_looks: no page Movement");
}

void tick(double now) {
    if (makeup::g_want && !makeup::g_on && makeup::g_ok >= 0) makeup::changed();  // brought back by Remember Options
    tie::tick(now);
    stance::tick(now);
}

void off() {
    makeup::g_want = stance::g_actionMode = false;
    tie::g_track[0].choice = tie::g_track[1].choice = 0;
    letGo();
}

}  // namespace nocat::ported_looks
