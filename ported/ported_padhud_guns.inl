// Compare Guns: WeaponCompare by JGtm, 6b5d995 (MIT), src/weapon_compare.cpp and rating.h, from VISE to ViceHook.
// The game's gun card can already draw a difference: the workshop does when a part is tried. This fills the same fields when the game
// leaves them empty. Two of the game's functions have ours in front of them, both reached by the shop's script: "this field of the
// interface changed" tells where the card's four bars are, "effects of this item" which gun it is about. What the ratings are made of is
// asked from the game. Only the card's own fields are written: nothing in the inventory, the money or the save.
// Left out: the second way to compare ("as sold") and its button, French, the settings file.
namespace guns {
typedef unsigned char u8; typedef unsigned u32; typedef unsigned long long u64;
enum Mode { WITH_PARTS, STOCK, OFF, MODES };
struct Ratings { int v[4]; };  // damage, accuracy, handling, range
inline bool operator==(const Ratings& a, const Ratings& b) { for (int i = 0; i < 4; i++) if (a.v[i] != b.v[i]) return false; return true; }

// Which rating an item effect changes; -1: none.
static int rating_of(unsigned effect_type) {
    switch (effect_type) { case 0x274FD2E4: return 0; case 0x923A16FE: return 1; case 0x0E0EA75B: return 2; case 0x1D7F9A9E: return 3; }
    return -1;
}

struct Shown { unsigned weapon; Ratings now, stock; bool part_preview, changed; };  // the card of the game; stock: that weapon as sold; changed: a weapon of the player, given parts at the workshop
struct Mine { unsigned weapon; Ratings worn, stock; };                     // the weapon of the same type the player carries

// What the card shows, and what it is compared with; false: the card stays as the game draws it. "As sold" takes the parts off both weapons.
static bool reference(Mode mode, const Shown& s, const Mine* m, Ratings* now, Ratings* out) {
    *now = s.now; if (mode == OFF || !m || s.part_preview) return false;  // a part being tried keeps the game's green and red
    if (mode == STOCK && s.changed) *now = s.stock;
    *out = mode == STOCK ? m->stock : m->worn; return true;
}

// One bar. The game draws "from -> to" by itself; colour -1 none, 1 red, 2 the blue of nitro. The arrow goes with the blue.
struct Bar { float from, to, change; int colour; bool arrow; };
static Bar bar(int now, int ref, int max) {
    if (ref < 0) ref = 0; if (ref > max) ref = max;
    const int d = now - ref;
    return {ref / 10.0f, now / 10.0f, d / 10.0f, d > 0 ? 2 : d < 0 ? 1 : -1, d > 0};
}

static std::string short_name(const std::string& n) {  // "Fortune & Son Moreland 850": the model is enough
    const size_t a = n.find(" & "), b = a == std::string::npos ? a : n.find(' ', a + 3); return n.size() > 18 && b != std::string::npos ? n.substr(b + 1) : n;
}
#include "ported_padhud_gundata.inc"

bool g_want = false;
std::atomic<int> g_within{0};  // game threads in ours
static void say(const char* f, ...) {
    constexpr int kMost = 60;
    static std::atomic<int> s_lines{0}; if (++s_lines > kMost) return;
    char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); util::log("guns: %s", b);
}
// Copies memory without raising an exception: the runner logs every access violation.
static bool peek(u64 a, void* to, size_t n) { SIZE_T got = 0; return a >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void*)a, to, n, &got) && got == n; }
template <class T> static bool get(u64 a, T* to) { return peek(a, to, sizeof(T)); }

// ---- the game's functions ----
typedef u64 (*Changed)(void* registry, u64 field, const u32* what, u32 phase);  // what: FIELD and phase 2 when the script tells that a field changed
typedef u64 (*Effects)(u32 item, u64 out, u32 flags);
static const u64 R_CHANGED = 0x1517F60, R_EFFECTS = 0x3E9DE50; static const u32 FIELD = 0x3E97B7D7;
static const u8 S_CHANGED[20] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68, 0x80, 0xB9, 0x10, 0x2B, 0x08, 0x00, 0x01, 0x0F};
static const u8 S_EFFECTS[14] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD7, 0x89, 0xCA, 0x48, 0x8B, 0x0D};
static const u64 N_NOTIFY = 0x635B9DBEC306DF1DULL;
static const u64 N_EFFECTS = 0x23AA44196C86419FULL, N_EFFECT = 0xD802E54030D2C9F2ULL, N_UI_DATA = 0x2398539F4790833DULL, N_TAG = 0xA52A97A900A04A9FULL;
static const u64 N_VALID = 0xA30CCB4C6C838EE9ULL, N_GROUP = 0xAE6600DA1235EB35ULL, N_LINKED = 0x5908565E92A7BEBFULL;
static const u64 N_PED = 0x6471F11FF69D8A77ULL, N_SPEED = 0x5ACC207E04945AEFULL, N_INVENTORY = 0x5C09919CEC2DCB5DULL, N_ROOT = 0x3A4F8A203A40DC55ULL;
static const u64 N_HOLDER = 0x1CBF7518D855D957ULL, N_SLOT_ITEM = 0x4DA0A53541FEDA8EULL, N_CHILD = 0xD4C7C4BB3265B7A0ULL;
static const u64 N_HAND = 0x465FE2ABC5781BB4ULL, N_ITEM_DATA = 0x4FC0409EFDA5E4E0ULL;
static const u32 SLOT_HOLDER = 0x23C538BE, SLOT_WEAPONS = 0x7A78C04D, SLOT_ASIDE = 0xB0D77466, TAG_VARIANT = 0x3AA8CD12, NAME_OF_ITEM = 0x73186832;
static Changed g_changed = 0; static Effects g_effects = 0; static void* g_registry = 0;  // registry: only while the script is in our hook
static std::atomic<DWORD> g_script{0};  // the thread of the scripts: the other callers are none of our business
static __thread bool g_inside = false;  // our own calls go through the hooks too
struct Inside { bool was; Inside() : was(g_inside) { g_inside = true; } ~Inside() { g_inside = was; } };
static SRWLOCK g_lock = SRWLOCK_INIT;  // everything below: the script's thread and our tick
struct Lock { Lock() { AcquireSRWLockExclusive(&g_lock); } ~Lock() { ReleaseSRWLockExclusive(&g_lock); } };
struct TryLock { bool ok; TryLock() : ok(TryAcquireSRWLockExclusive(&g_lock) != 0) {} ~TryLock() { if (ok) ReleaseSRWLockExclusive(&g_lock); } };  // in the hooks: the game holds a lock of its own there, waiting could block both

static bool native(u64 id, std::initializer_list<u64> a, u64* out = 0) {  // in the tick only
    nativeInit(id); for (u64 v : a) nativePush64(v); const uint64_t* r = nativeCall(); if (!r) return false;
    if (out) { out[0] = r[0]; out[1] = r[1]; }
    return true;
}
static bool yes(u64 id, std::initializer_list<u64> a) { u64 r[2] = {0, 0}; return native(id, a, r) && (r[0] & 0xFF); }
// An array of the script: number of items +8, size of one item +10h, items from +28h. Read at once: the script can move it later.
template <class T> static std::vector<T> items(u64 array) {
    std::vector<T> r; u32 n = 0, step = 0; if (!array || !get(array + 8, &n) || !get(array + 0x10, &step) || n > 256 || step < sizeof(T) || step > 256) return r;
    for (u32 i = 0; i < n; i++) { T v; if (!get(array + 0x28 + (u64)i * step, &v)) break; r.push_back(v); }
    return r;
}

// ---- ratings ----
static std::map<u32, Ratings> g_effect_sum;  // by item: the database does not change during the game
static Ratings effects_of(u32 item) {
    auto f = g_effect_sum.find(item); if (f != g_effect_sum.end()) return f->second;
    Ratings r = {}; u64 list = 0;
    if (item && yes(N_EFFECTS, {item, (u64)&list, 0}))
        for (u32 id : items<u32>(list)) {
            u32 e[16] = {}; if (!yes(N_EFFECT, {id, (u64)e, 0})) continue;
            int k = rating_of(e[1]); if (k >= 0) r.v[k] += (int)e[2];
        }
    return g_effect_sum[item] = r;
}
static void add(Ratings* a, const Ratings& b) { for (int i = 0; i < 4; i++) a->v[i] += b.v[i]; }

// The words the game shows for a label, those set by a mod included: read as the game reads them.
// "Does this label exist" shows the way: the lock of the texts, the function that finds the words, the end of the lock.
static const u64 R_EXISTS = 0x1CD5270; static const int ANY = -1;
static const short S_EXISTS[0x42] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x3D, ANY, ANY, ANY, ANY, 0x89, 0xCE, 0x48, 0x89, 0xF9, 0xE8, ANY, ANY, ANY, ANY, 0x48, 0xB8, 0, 0, 0, 0, 0xFF, 0xFF,
    0xFF, 0xFF, 0x48, 0x8D, 0x4C, 0x24, 0x28, 0x89, 0xF2, 0x41, 0xB0, 0x01, 0x48, 0x89, 0x01, 0xE8, ANY, ANY, ANY, ANY, 0x48, 0x85, 0xC0, 0x48, 0x89, 0xF9, 0x0F, 0x95, 0xC3, 0xE8, ANY, ANY, ANY, ANY};
static struct { bool looked; void* texts; void (*lock)(void*); void (*unlock)(void*); const char* (*words)(u64* table, u32 label, bool); } g_text = {};
static void find_text() {
    if (g_text.looked) return; g_text.looked = true; const u64 image = base(); u8 c[sizeof S_EXISTS / sizeof *S_EXISTS];
    bool ok = image && peek(image + R_EXISTS, c, sizeof c); for (size_t k = 0; ok && k < sizeof c; k++) ok = S_EXISTS[k] == ANY || S_EXISTS[k] == c[k];
    if (ok) {
        auto to = [&](u32 at) { int d; memcpy(&d, c + at, 4); return image + R_EXISTS + at + 4 + d; };
        g_text.texts = (void*)to(0x0A); *(u64*)&g_text.lock = to(0x14); *(u64*)&g_text.words = to(0x30); *(u64*)&g_text.unlock = to(0x3E);
    }
    say("names: %s", ok ? "as the game shows them" : "the original ones, the function of the game was not found");
}
static bool shown_words(u32 label, char* out, u32 size) {  // in the tick only: the thread of the scripts
    if (!g_text.words) return false; bool ok = false, fault = false; g_text.lock(g_text.texts);
    NC_TRY {
        u64 any = 0xFFFFFFFF00000000ULL; const char* t = g_text.words(&any, label, true);
        if (t) { u32 n = 0; while (n + 1 < size && t[n]) { out[n] = t[n]; n++; } out[n] = 0; ok = n && !t[n]; }
    } NC_EXCEPT(0) { fault = true; }
    g_text.unlock(g_text.texts); if (fault) { g_text.words = 0; say("names: error in the function of the game, the original ones from now on"); } return ok;
}
struct Info { bool weapon; u32 group; Ratings stock; std::string name; int tries; u32 label; };
static std::map<u32, Info> g_info;
static std::string name_of(u32 item, u32* its) {
    u64 data[8] = {}; u32& label = *its; label = 0;
    if (yes(N_UI_DATA, {item, (u64)data, 0})) {
        if (!data[1] && !data[2]) label = item;  // as the shop does: no words of its own, the item is the label
        for (u64 pair : items<u64>(data[2])) if ((u32)(pair >> 32) == NAME_OF_ITEM) { label = (u32)pair; break; }
    }
    char t[256] = ""; find_text(); if (label && shown_words(label, t, sizeof t)) return t;
    for (auto& g : NAMES) if (g.weapon == item) return g.name;
    say("weapon %08X: no name (label %08X)", item, label); return "";
}
static void name_again(u32 item) { Info& k = g_info[item]; char t[256]; if (k.label && shown_words(k.label, t, sizeof t)) k.name = t; }  // another mod can change it at any time
static const Info& learn(u32 item) {
    auto f = g_info.find(item); if (f != g_info.end()) { Info& k = f->second; if (k.weapon && k.name.empty() && k.tries++ < 3) k.name = name_of(item, &k.label); return k; }  // the text can be loaded later
    Info i = {}; u64 r[2] = {};
    if (item && yes(N_VALID, {item}) && native(N_GROUP, {item}, r)) {
        i.weapon = true; i.group = (u32)r[0]; i.stock = effects_of(item); i.name = name_of(item, &i.label);
        u64 list = 0; for (auto& p : PRESETS) if (p[0] == item) { native(N_LINKED, {p[1], (u64)&list}); break; }
        for (u32 part : items<u32>(list)) add(&i.stock, effects_of(part));
        say("weapon %08X \"%s\" type %08X, as sold: %d %d %d %d", item, i.name.c_str(), i.group, i.stock.v[0], i.stock.v[1], i.stock.v[2], i.stock.v[3]);
    }
    return g_info[item] = i;
}

#pragma pack(push, 1)
struct Record { u64 guid[2]; u32 item; u8 a[0x10]; u32 slot; u8 on; u8 b[0xF]; u32 children; u8 c[4]; };  // an item of the inventory, as the game hands it out
#pragma pack(pop)
static_assert(sizeof(Record) == 64 && offsetof(Record, on) == 0x28 && offsetof(Record, children) == 0x38, "inventory record");
struct Room : Record { u8 spare[0xC0]; };  // the game is given more room than it needs
static const Variant* variant_of(u32 item) { for (auto& v : VARIANTS) if (item && v.item == item) return &v; return 0; }
struct Carried { u32 weapon, slot; Ratings worn; std::string parts; u64 guid[2]; bool wheel; int twice[4]; u32 place; };  // wheel: on the character, neither put aside nor left in the trunk
static std::vector<Carried> g_carried; static ULONGLONG g_carried_at = 0;
static void add_parts(u64 inventory, const Record& of, int depth, std::vector<u32>* seen, Carried* c, u32* variant, bool* parts) {
    for (u32 i = 0; i < of.children && i < 64; i++) {
        Room r = {}; if (!yes(N_CHILD, {inventory, (u64)of.guid, i, (u64)&r}) || !r.item) continue;
        const bool skin = yes(N_TAG, {r.item, TAG_VARIANT, 0}); if (r.on) { if (!skin) *parts = true; else if (!*variant) *variant = r.item; }
        const bool twice = std::find(seen->begin(), seen->end(), r.item) != seen->end(); const Ratings e = effects_of(r.item);
        char b[80]; snprintf(b, sizeof b, " %08X%s(%d %d %d %d)", r.item, !r.on ? "-off" : twice ? "-twice" : "", e.v[0], e.v[1], e.v[2], e.v[3]); if (c->parts.size() < 380) c->parts += b;
        if (r.on && !twice) { seen->push_back(r.item); add(&c->worn, e); }
        if (depth < 3) add_parts(inventory, r, depth + 1, seen, c, variant, parts);
    }
}
// The weapons are not under the character itself but under a holder of their own; in it, a weapon in the hand, on the back or put away has not the same slot. All are read.
static const char* find_holder(u64* id, u64 holder[2]) {  // 0: found; otherwise what is missing
    u64 ped[2] = {}, inv[2] = {}, root[2] = {};
    if (!native(N_PED, {}, ped) || !ped[0]) return "no character";
    if (!native(N_INVENTORY, {ped[0], ped[1]}, inv) || (u32)inv[0] == 0xFFFFFFFF) return "no inventory";
    *id = (u32)inv[0]; if (yes(N_HOLDER, {*id, 1, (u64)holder}) && (holder[0] || holder[1])) return 0;
    Room r = {}; if (!native(N_ROOT, {*id, (u64)root}) || (!root[0] && !root[1])) return "no root";
    if (!yes(N_SLOT_ITEM, {*id, (u64)root, SLOT_HOLDER, 0, (u64)&r})) return "no weapon holder";
    holder[0] = r.guid[0]; holder[1] = r.guid[1]; return 0;
}
// The weapons left in the trunk are in the same slot as those on the character. The game's scripts tell them apart by the place in the data of the weapon (+10h): the inventory of the character, 0 in the trunk.
// The game cannot be asked: all of them, as before.
static bool on_character(u64 inventory, const Record& w, u32* place) {
    u64 r[2] = {}; *place = 0xFFFFFFFF; if (!native(N_ITEM_DATA, {inventory, (u64)w.guid}, r)) return true;
    return r[0] && get(r[0] + 0x10, place) && *place == (u32)inventory;
}
static void read_carried() {
    g_carried_at = GetTickCount64(); std::vector<Carried> v; u64 id = 0, holder[2] = {}; u32 seen_items = 0; const char* missing = find_holder(&id, holder);
    for (u32 i = 0; !missing && i < 128; i++) {
        Room w = {}; if (!yes(N_CHILD, {id, (u64)holder, i, (u64)&w})) break;
        seen_items++; if (!w.item || !learn(w.item).weapon) continue; name_again(w.item);
        u32 place = 0; const bool here = on_character(id, w, &place);
        Carried c = {w.item, w.slot, effects_of(w.item), "", {w.guid[0], w.guid[1]}, here && w.slot != SLOT_ASIDE, {}, place}; std::vector<u32> seen; u32 variant = 0; bool parts = false;
        add_parts(id, w, 0, &seen, &c, &variant, &parts);
        if (!parts) {  // never changed at the workshop: the inventory only names the variant, its parts come with the model
            const Variant* k = variant_of(variant); if (k && k->weapon != w.item) k = 0;
            c.worn = k ? effects_of(w.item) : g_info[w.item].stock; if (k) for (int j = 0; j < 4; j++) c.worn.v[j] += k->adds[j];
            char b[60]; snprintf(b, sizeof b, " parts of %s %08X", k ? "the variant" : "the stock model, variant", variant); c.parts += b;
        }
        else if (const Variant* k = variant_of(variant)) if (k->weapon == w.item) memcpy(c.twice, k->adds, sizeof c.twice);
        v.push_back(c);
    }
    auto rank = [](const Carried& c) { return (c.wheel ? 0 : 3) + (c.slot == SLOT_WEAPONS ? 0 : c.slot == SLOT_ASIDE ? 2 : 1); };  // of the same type: those on the character first
    std::stable_sort(v.begin(), v.end(), [&](const Carried& a, const Carried& b) { return rank(a) < rank(b); });
    static std::string last = "?"; std::string now = missing ? missing : ""; char b[200];
    for (auto& c : v) { snprintf(b, sizeof b, "%08X %08X%d \"%s\" %d %d %d %d", c.weapon, c.slot, c.wheel, g_info[c.weapon].name.c_str(), c.worn.v[0], c.worn.v[1], c.worn.v[2], c.worn.v[3]); now += b; now += c.parts + "\n"; }
    if (now != last) { last = now; say("carried: %d weapons among %u items%s%s", (int)v.size(), seen_items, missing ? ", " : "", missing ? missing : ""); for (auto& c : v) say("  %08X \"%s\" in %08X, place %08X%s, with its parts: %d %d %d %d; parts:%s", c.weapon, g_info[c.weapon].name.c_str(), c.slot, c.place, c.wheel ? "" : " (not on the character)", c.worn.v[0], c.worn.v[1], c.worn.v[2], c.worn.v[3], c.parts.c_str()); }
    g_carried = v;
}

// ---- the card ----
// Offsets from the start of the script's objects. A bar: label 8, difference C, value 10, lowest 14, highest 18, from 1C, to 20, colour 2C, arrow 30 and 31.
static const u32 LABELS[4] = {0x11C4AAB3, 0xE6802F30, 0xF0F0D04D, 0x7E67E7AB};
struct Card {
    u64 bar[4], head; int now[4], change[4], max[4]; int row; u8 got; bool complete, applied, fresh; Bar want[4]; std::vector<u32> asked; u32 weapon;
};
static Card g_card = {}; static std::vector<u32> g_asked;  // items whose effects were asked since the last card
static Mode g_mode = WITH_PARTS; static bool g_armed = false; static ULONGLONG g_seen = 0;
static u32 g_lost = 0;  // fields left to look at for a card whose place is not known
static u64 g_panel = 0, g_shop = 0, g_before = 0, g_maybe = 0; static ULONGLONG g_title = 0;

template <class T> static void put(u64 field, T v) { *(T*)field = v; if (g_registry) g_changed(g_registry, field, &FIELD, 2); else native(N_NOTIFY, {field}); }  // as the script does: write, then tell the interface
static bool bars_there(const Card& c) {
    for (int i = 0; i < 4; i++) { u64 h; u32 l; if (!get(c.bar[i], &h) || h != c.head || !get(c.bar[i] + 8, &l) || l != LABELS[i]) return false; }
    return true;
}
// The four bars held by a panel: list 98h -> array 8 -> item -> bar. The script makes new bars for each card and can move them: the panel knows where they are.
static bool bars_of(u64 panel, u64 head, u64 out[4]) {
    u64 list, array; u32 n, step; if (!get(panel + 0x98, &list) || !get(list + 0x10, &n) || n < 4 || n > 64 || !get(list + 8, &array) || !get(array + 0x10, &step) || step < 8 || step > 64) return false;
    for (int i = 0; i < 4; i++) {
        u64 at = array + 0x28 + (u64)i * step, tries[2] = {0, 0}, h; u32 l; bool ok = false;
        if (get(at, &tries[0])) get(tries[0] + 8, &tries[1]);
        for (u64 b : tries) if (!ok && get(b, &h) && h == head && get(b + 8, &l) && l == LABELS[i]) { out[i] = b; ok = true; }
        if (!ok) return false;
    }
    return true;
}
static bool same_bars(u64 panel, const Card& c) { u64 b[4]; return bars_of(panel, c.head, b) && !memcmp(b, c.bar, sizeof b); }
static bool preview(const Card& c) { return c.change[0] || c.change[1] || c.change[2] || c.change[3]; }  // a part being tried
// The weapon of the player the card is about, if any. Two of the same model: the one with these ratings.
static u32 g_hand = 0;  // the weapon in the hand
// The weapon wheel keeps its card at 168h; 162h: it shows it; FCh: the place the player is on, 10 when the wheel is closed. Two fields only the wheel has tell it is the one.
static u64 g_root = 0; static bool g_wheel = false;
static bool is_wheel(u64 at, u64 panel) { u32 a, b; u64 p; return get(at + 0x168, &p) && p == panel && get(at + 0x140, &a) && a == 0xDD5535F5 && get(at + 0x188, &b) && b == 0xA4D062D4; }
static bool wheel_there() {
    u64 p; u8 shown, bars; int place; if (!g_root || !g_panel) return false;
    if (!get(g_root + 0x168, &p)) { g_root = 0; return false; }
    return p == g_panel && get(g_root + 0x162, &shown) && shown == 1 && get(g_root + 0xFC, &place) && place >= 0 && place < 10 && get(g_panel + 0x90, &bars) && bars;
}
static const Carried* own_of(const Card& c) {
    const Carried* first = 0; for (auto& w : g_carried) if (w.weapon == c.weapon) { bool same = true; for (int i = 0; i < 4; i++) same = same && w.worn.v[i] == c.now[i]; if (same) return &w; if (!first) first = &w; }
    return first;
}
static u32 g_tried = 0;  // the weapon of the player whose parts are being tried: until another weapon, its card is the game's
static bool left_alone(const Card& c) { return own_of(c) && (preview(c) || g_tried == c.weapon); }
// The weapons the card can be compared with, without the one on the card: those of its type on the character in the wheel, all those the player owns elsewhere (buying is not only for what is carried). Never those the game puts aside: they have no owner.
static std::map<u32, std::pair<u64, u64>> g_choice;  // by type: the one chosen with the button, until another weapon is taken in the hand
static std::vector<const Carried*> rivals(const Card& c) {
    std::vector<const Carried*> r; auto s = g_info.find(c.weapon); if (s == g_info.end()) return r; const Carried* own = own_of(c);
    for (auto& w : g_carried) if (&w != own && w.slot != SLOT_ASIDE && (w.wheel || !g_wheel) && g_info[w.weapon].group == s->second.group) r.push_back(&w);
    return r;
}
static std::map<u32, std::pair<u64, u64>> g_wheel_choice;  // the same for the wheel, until it is closed: it opens on the weapon in the hand
static std::map<u32, std::pair<u64, u64>>& choices() { return g_wheel ? g_wheel_choice : g_choice; }
// The one chosen; otherwise the one in the hand; otherwise the first. -1: the wheel is on the weapon in the hand, nothing to compare.
static int chosen(const Card& c, const std::vector<const Carried*>& r) {
    auto f = choices().find(g_info[c.weapon].group); if (f != choices().end()) for (size_t i = 0; i < r.size(); i++) if (r[i]->guid[0] == f->second.first && r[i]->guid[1] == f->second.second) return (int)i;
    if (g_wheel && c.weapon == g_hand) return -1;
    for (size_t i = 0; i < r.size(); i++) if (r[i]->weapon == g_hand) return (int)i;
    return 0;
}
static const Carried* rival(const Card& c) { auto r = rivals(c); const int i = r.empty() ? -1 : chosen(c, r); return i < 0 ? 0 : r[i]; }
static bool variant_sold(u32 weapon, const Ratings& now) {
    for (auto& v : VARIANTS) if (v.weapon == weapon) { Ratings r = effects_of(weapon); for (int i = 0; i < 4; i++) r.v[i] += v.adds[i]; if (r == now) return true; }
    return false;
}
// The card of the wheel adds the parts of the variant to those that took their place. The shop does not: its ratings are the right ones.
static bool counted_twice(const Card& c, const Carried* own) {
    if (!own || preview(c)) return false; bool any = false;
    for (int i = 0; i < 4; i++) { if (c.now[i] != own->worn.v[i] + own->twice[i]) return false; any |= own->twice[i] != 0; }
    return any;
}
static Shown shown_of(const Card& c) {
    Shown s = {c.weapon, {}, g_info[c.weapon].stock, preview(c), false}; for (int i = 0; i < 4; i++) s.now.v[i] = c.now[i];
    if (const Carried* own = own_of(c)) if (counted_twice(c, own)) s.now = own->worn;
    s.changed = own_of(c) && !(s.now == s.stock) && !variant_sold(c.weapon, s.now); return s;
}
static void tried(const Card& c) { if (preview(c) && own_of(c)) g_tried = c.weapon; else if (c.weapon != g_tried) g_tried = 0; }
static Mode way() { return g_wheel && g_mode != OFF ? WITH_PARTS : g_mode; }  // the wheel: the weapons as they are
static bool compared(const Card& c, Ratings* now, Ratings* ref) {
    if (g_info.find(c.weapon) == g_info.end() || left_alone(c)) return false;
    const Carried* m = rival(c); if (!m) return false;
    const Mine my = {m->weapon, m->worn, g_info[m->weapon].stock}; return reference(way(), shown_of(c), &my, now, ref);
}
static void write_bar(u64 b, const Bar& w) {
    put<float>(b + 0x1C, w.from); put<float>(b + 0x20, w.to); put<float>(b + 0x10, w.to); put<float>(b + 0xC, w.change);
    put<int>(b + 0x2C, w.colour); put<u8>(b + 0x31, w.arrow); put<u8>(b + 0x30, w.arrow);
}
// Draws the difference, or takes back the one drawn before. False: the bars are not where they were.
static bool apply() {
    Card& c = g_card; if (!c.complete) return false;
    Ratings now, ref; const bool on = compared(c, &now, &ref); if (!on && !c.applied) return true;
    { u64 b[4]; if (g_panel && bars_of(g_panel, c.head, b)) memcpy(c.bar, b, sizeof b); }
    if (!bars_there(c)) return false;
    Inside in; for (int i = 0; i < 4; i++) { c.want[i] = bar(on ? now.v[i] : c.now[i], on ? ref.v[i] : c.now[i], c.max[i]); write_bar(c.bar[i], c.want[i]); }
    c.applied = on; return true;
}

// Which weapon the card is about: the last one whose effects were asked. Known weapons only; the tick learns the others.
static bool find_weapon(Card& c) {
    if (c.asked.empty()) return c.weapon != 0;  // same card drawn again
    for (size_t i = c.asked.size(); i--;) { auto f = g_info.find(c.asked[i]); if (f == g_info.end()) return false; if (f->second.weapon) { c.weapon = c.asked[i]; return true; } }
    return c.weapon = 0, false;
}

static u64 g_recent[64]; static u32 g_recents = 0;  // the last fields that changed: the start of the card or of the screen is a little before one of them
static void look_for_shop(u64 field) {  // a button of the shop changed: go back to the start of the object and check it holds our panel
    static const u32 BUTTONS[] = {0x78, 0x79, 0x7C, 0x70, 0x71, 0x74, 0x68, 0x69, 0x6C, 0x80, 0x81, 0x84, 0x90, 0x91, 0x94, 0xA0, 0xA4, 0xB4, 0xC0, 0xC4, 0x31, 0x38, 0x39, 0x3C, 0x54, 0x58, 0x60, 0x88, 0xB0, 0xB1, 0xD8, 0xE0, 0xE4, 0xE5, 0x100};
    for (u32 b : BUTTONS) {
        u64 at = field - b, panel; if (at & 7 || !get(at + 0x108, &panel) || panel != g_panel) continue;
        if (at + 0x110 > g_panel && at < g_panel + 0x100) continue;  // two objects do not overlap: something else points to the card
        if (is_wheel(at - 0x60, g_panel)) { g_root = at - 0x60; continue; }
        g_shop = at; say("shop found at %p (from its field %X)", (void*)at, b); return;
    }
}

static bool card_from(u64 field) {  // the screens of the player's own weapons write fewer fields than the shop: any known field of the card will do
    static const u32 FIELDS[] = {0x30, 0x2C, 0x29, 0x90, 0x48, 0xF8, 0x40, 0xC, 0x10, 9};
    for (u32 f : FIELDS) { const u64 at = field - f; if (at & 7 || !same_bars(at, g_card)) continue; g_panel = at; g_shop = 0; say("card found at %p (from its field %X)", (void*)at, f); return true; }
    return false;
}
static bool screen_there();
// The wheel is made once, far from its card and before it: looked for around the card, a little at each tick.
static void look_for_wheel() {
    static u64 around = 0; static int step = 0; static ULONGLONG again = 0; static std::vector<u64> block(0x20000);
    if (!g_panel || (g_root && is_wheel(g_root, g_panel)) || screen_there()) return;  // another game loaded: another wheel, looked for again
    if (around != g_panel) { around = g_panel; step = 0; again = 0; } if (GetTickCount64() < again) return;
    for (int n = 0; n < 4; n++, step++) {
        if (step >= 64) { step = 0; again = GetTickCount64() + 10000; return; }  // 32 MB on both sides
        const u64 base = (g_panel & ~0xFFFFFULL) + (u64)(long long)((step & 1 ? -(step + 1) / 2 : step / 2) * 0x100000LL);
        for (u64 piece = 0; piece < 0x100000; ) {
            size_t size = 0x100000; if (piece || !peek(base, block.data(), size)) { size = 0x10000; if (!peek(base + piece, block.data(), size)) { piece += size; continue; } }
            for (size_t i = 0; i < size / 8; i++) if (block[i] == g_panel && is_wheel(base + piece + i * 8 - 0x168, g_panel)) { g_root = base + piece + i * 8 - 0x168; say("wheel found at %p", (void*)g_root); return; }
            piece += size;
        }
    }
}
static void look_back() { for (u32 i = 0; i < 64 && !g_shop; i++) if (g_recent[i]) look_for_shop(g_recent[i]); }
static void look_for_card() {
    u64 of_wheel; if (g_root && get(g_root + 0x168, &of_wheel) && same_bars(of_wheel, g_card)) { g_panel = of_wheel; g_shop = 0; }
    else if (g_maybe && same_bars(g_maybe, g_card)) { g_panel = g_maybe; g_shop = 0; say("card found at %p", (void*)g_panel); }
    else { bool found = false; for (u32 i = 0; i < 64 && !found; i++) if (g_recent[i]) found = card_from(g_recent[i]); if (!found) { g_panel = g_shop = 0; g_lost = 400; return; } }  // the screen known until now is not this one
    g_lost = 0; look_back();
}

static bool screen_there() {  // the screen of the shop shows our card: its own test before it shows a command
    u64 panel; u8 hidden; int state; return g_shop && get(g_shop + 0x108, &panel) && panel == g_panel && get(g_shop + 8, &hidden) && !hidden && get(g_shop + 0x3C, &state) && (state == 1 || state == 3);
}

// Before the game takes a changed field into account.
static void on_notify(u64 p) {
    Card& c = g_card; const u64 before = g_before; g_before = p; u32 label = 0; g_recent[g_recents++ & 63] = p;
    if (!(p & 7)) label = *(u32*)p;
    if (label) for (int r = 0; r < 4; r++) if (label == LABELS[r]) {
        const u64 b = p - 8;
        if (!r) { c.complete = c.applied = false; c.got = 0; c.head = *(u64*)b; }
        c.bar[r] = b; c.row = r; return;
    }
    if (g_panel && p == g_panel + 0x29) { g_title = GetTickCount64(); return; }  // the title changes: another card, whose bars should follow
    if (g_panel && p == g_panel + 0x90 && !*(u8*)p) { c.complete = c.applied = false; return; }  // no bars on this one
    if (before == p + 0xB0) g_maybe = p - 0x48;  // F8h then 48h: the header of a card, its bars come next
    const u64 b = c.bar[c.row & 3];
    if (b && !c.complete && p == b + 0xC) {
        c.now[c.row] = (int)lroundf(*(float*)(b + 0x20) * 10); c.change[c.row] = (int)lroundf(*(float*)p * 10); c.max[c.row] = (int)lroundf(*(float*)(b + 0x18) * 10); c.got |= 1 << c.row;
        if (c.row == 3 && c.got == 15) {
            c.complete = c.fresh = true; g_armed = true; g_seen = GetTickCount64(); c.asked.swap(g_asked); g_asked.clear(); g_title = 0;
            g_lost = 0; if (!g_panel || !same_bars(g_panel, c)) look_for_card();
            g_wheel = wheel_there(); if (find_weapon(c)) { tried(c); apply(); }
        }
        return;
    }
    if (c.applied) for (int i = 0; i < 4; i++) {  // the script puts these three back after the values of each bar
        if (p == c.bar[i] + 0x2C) { *(int*)p = c.want[i].colour; return; }
        if (p == c.bar[i] + 0x30 || p == c.bar[i] + 0x31) { *(u8*)p = c.want[i].arrow; return; }
    }
    if (g_lost && c.complete) { g_lost--; if (card_from(p)) { g_lost = 0; look_back(); } }
    if (g_armed && g_panel && !g_shop) look_for_shop(p);
}
static __attribute__((noinline)) void guarded_notify(u64 p) { NC_TRY { on_notify(p); } NC_EXCEPT(0) { static int n = 0; g_inside = false; g_card.complete = g_card.applied = false; if (n++ < 5) say("error while reading a field"); } }
struct Within { Within() { ++g_within; } ~Within() { --g_within; } };
static u64 my_changed(void* registry, u64 field, const u32* what, u32 phase) {
    const Within w;
    if (phase == 2 && field && what && *what == FIELD && g_script == GetCurrentThreadId() && !g_inside) {
        TryLock l; if (l.ok) { g_registry = registry; guarded_notify(field); g_registry = 0; }
    }
    return g_changed(registry, field, what, phase);
}
static u64 my_effects(u32 item, u64 out, u32 flags) {
    const Within w;
    if (!g_inside && item) { g_script = GetCurrentThreadId(); TryLock l; if (l.ok) { if (g_asked.size() >= 64) g_asked.erase(g_asked.begin()); g_asked.push_back(item); } }
    return g_effects(item, out, flags);
}


// ---- the line above the card, its button, and the switch ----
static bool can_switch() { u64 b[4]; return g_card.complete && bars_of(g_panel, g_card.head, b) /* not the next page of the card, with the magazine */ && !left_alone(g_card) && rival(g_card) && (g_wheel || screen_there()); }
static u32 g_same = 0, g_other = 0;  // for the lab: cards whose numbers were ours too, and not
static void check(const Card& c) {  // the game's own numbers against ours: the proof that the ratings are worked out as it does
    const Info& i = g_info[c.weapon]; const Carried *own = own_of(c), *m = rival(c); if (preview(c)) return;
    const Ratings& r = own ? own->worn : i.stock; const Ratings now = {{c.now[0], c.now[1], c.now[2], c.now[3]}};
    static std::string last; char b[240]; snprintf(b, sizeof b, "card: \"%s\" %d %d %d %d, worked out %s: %d %d %d %d, %s; compared with %s", i.name.c_str(), now.v[0], now.v[1], now.v[2], now.v[3], own ? "with my parts" : "as sold", r.v[0], r.v[1], r.v[2], r.v[3], now == r ? "same" : counted_twice(c, own) ? "the variant counted twice by the game" : !own && variant_sold(c.weapon, now) ? "a variant" : "DIFFERENT", m ? g_info[m->weapon].name.c_str() : "nothing (none of this type)");
    if (last != b) { last = b; say("%s", b); ++(now == r || counted_twice(c, own) || (!own && variant_sold(c.weapon, now)) ? g_same : g_other); }
}
static std::string g_line;  // what stands above the card
static bool button_down() {  // the wheel is held open with LB: there it's the left stick's click
    util::Pad p{};
    if (util::padState(&p) && (p.buttons & (g_wheel ? 0x0040 : 0x0100))) return true;
    return ui::keyDown(g_wheel ? 'G' : VK_TAB);
}
static void show_line() {
    g_line.clear(); if (!can_switch() || ui::isOpen() || ui::textInputActive()) return;
    Ratings now, ref; if (!compared(g_card, &now, &ref)) return;
    const auto r = rivals(g_card); const int i = chosen(g_card, r); if (i < 0) return;
    const std::string& n = g_info[r[i]->weapon].name; g_line = "Against " + (n.empty() ? std::string("your gun") : short_name(n));
    if (r.size() > 1) g_line += util::fmt(" (%d of %d)", i + 1, int(r.size()));
    static const char* const kPad[2][3] = {{"LB", "L1", "L"}, {"LS", "L3", "LEFT STICK"}};
    const std::string key = r.size() < 2 ? "" : ui::usingPad() ? kPad[g_wheel][std::clamp(util::padFamily(), 0, 2)] : g_wheel ? "G" : "TAB";
    if (!ui::hidden()) ui::hudPrompt(key, g_line);
}
static void step() {
    static bool down = true; static ULONGLONG moving = 0, last = 0; const ULONGLONG now = GetTickCount64(); g_line.clear();
    if (!g_armed) { down = true; return; }
    Card& c = g_card; u64 v[2] = {};
    // Walking, and the screen is gone: the shop is left. The button is the game's again until the next card.
    u64 ped[2] = {}; float speed = 0; if (native(N_PED, {}, ped) && native(N_SPEED, {ped[0], ped[1]}, v)) memcpy(&speed, v, 4);
    if (speed <= 1.0f) moving = 0; else if (!moving) moving = now;
    { const bool was = g_wheel; g_wheel = wheel_there(); if (!g_wheel) g_wheel_choice.clear();
      u64 r[2] = {}, hand = 0; const u32 held = g_hand; if (native(N_HAND, {ped[0], ped[1], (u64)&hand, 0, 0}, r)) g_hand = (r[0] & 0xFF) ? (u32)hand : 0;
      static u32 last = 0; if (g_hand && g_hand != last && g_info.count(g_hand) && g_info[g_hand].stock.v[0] > 0) { if (last) g_choice.clear(); last = g_hand; }  // another weapon taken in the hand: it is the one compared with again
      if ((g_wheel != was || g_hand != held) && c.complete && !c.fresh) apply(); }
    if (c.complete && !g_wheel) look_for_wheel();
    if ((moving && now - moving > 500 && now - g_seen > 500 && !g_wheel && !screen_there()) || now - g_seen > 600000) { say("card closed"); g_armed = false; c.complete = c.applied = false; g_tried = 0; return; }
    if (c.fresh && c.complete) {
        c.fresh = false; { Inside in; for (u32 k : c.asked) learn(k); if (!g_carried_at || now - g_carried_at >= 1000) read_carried(); }
        if (find_weapon(c)) { tried(c); check(c); if (!apply()) say("the bars moved: drawn at the next card"); }
    }
    const bool there = can_switch() && !ui::isOpen(), d = there ? button_down() : true;  // held before the card opened: does not count
    const bool hit = there && d && !down && now - last > 200; down = d; if (hit) last = now;
    Ratings shown, ref; if (hit && compared(c, &shown, &ref)) {
        const auto r = rivals(c); if (r.size() > 1) {
            const int i = (chosen(c, r) + 1) % (int)r.size(); choices()[g_info[c.weapon].group] = {r[i]->guid[0], r[i]->guid[1]};
            if (!apply()) say("the bars moved: drawn at the next card");
        }
    }
    if (g_title && now - g_title > 150) { g_title = 0; if (!same_bars(g_panel, c)) c.complete = c.applied = false; }  // a card without bars: the game has emptied its list. The wheel gives the title after the bars
    show_line();
}
static __attribute__((noinline)) void safe_step() { NC_TRY { step(); } NC_EXCEPT(0) { static int n = 0; g_armed = false; g_card.complete = g_card.applied = false; g_panel = g_shop = g_root = 0; g_wheel = false; if (n++ < 5) say("error in the tick"); } }

static int g_ids[2] = {0, 0};
static void forget() {
    g_card = Card{}; g_asked.clear(); g_carried.clear(); g_carried_at = 0; g_choice.clear(); g_wheel_choice.clear(); memset(g_recent, 0, sizeof g_recent);
    g_armed = g_wheel = false; g_panel = g_shop = g_root = g_before = g_maybe = 0; g_title = 0; g_lost = g_tried = g_hand = 0; g_script = 0; g_line.clear();
}
static void out() {  // the card as the game drew it, then the hooks
    if (!g_ids[0] && !g_ids[1]) return;
    { Lock l; Inside in; g_mode = OFF; NC_TRY { if (g_card.applied) apply(); } NC_EXCEPT(0) { } }
    static const auto unhook = viceHook<BOOL (*)(int)>("hookRemove");
    for (int& id : g_ids) if (id && unhook) { unhook(id); id = 0; }
    Lock l; forget();
}
static bool in() {
    static const auto hook = viceHook<int (*)(HMODULE, void*, void*, void**, const void*, int)>("hookInstall");
    for (const u64 n : {N_NOTIFY, N_EFFECTS, N_EFFECT, N_UI_DATA, N_TAG, N_VALID, N_GROUP, N_LINKED, N_PED, N_SPEED, N_INVENTORY, N_ROOT, N_HOLDER, N_SLOT_ITEM, N_CHILD, N_HAND, N_ITEM_DATA})
        if (!game::nativeOk(n)) return say("the game has no %llX", n), false;
    if (!hook || !codeIs(u32(R_EFFECTS), S_EFFECTS, sizeof S_EFFECTS) || !codeIs(u32(R_CHANGED), S_CHANGED, sizeof S_CHANGED)) return say("the code isn't what's expected"), false;
    { Lock l; forget(); g_mode = WITH_PARTS; }
    g_ids[0] = hook(g_module, (void*)(base() + R_EFFECTS), (void*)my_effects, (void**)&g_effects, S_EFFECTS, sizeof S_EFFECTS);
    if (g_ids[0]) g_ids[1] = hook(g_module, (void*)(base() + R_CHANGED), (void*)my_changed, (void**)&g_changed, S_CHANGED, sizeof S_CHANGED);
    if (g_ids[1]) return true;
    say("a hook was refused (error %lu)", GetLastError()); out(); return false;
}
static void tick() {
    const bool is = g_ids[1] != 0;
    if (!g_want) { if (is) out(); return; }
    if (!is) {
        const Ped me = game::me(); if (!me.valid() || !game::exists(me)) return;  // not before you are in the world
        if (!in()) { g_want = false; util::notify("Compare Guns doesn't work in this game version"); return; }
    }
    Lock l; Inside i; safe_step();
}
}  // namespace guns
