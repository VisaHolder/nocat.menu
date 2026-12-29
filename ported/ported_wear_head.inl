// ======== Keep Hat and Glasses (Keep-Hat-And-Glasses-GTA-VI, Yuskay0, 0e83b65, MIT) ========
// The game's five routines that knock something off a head. For the one you play they do nothing, outside cutscenes; everybody else loses theirs as always.
bool g_keepHat = false;
bool g_hooked = false;
std::atomic<uint32_t> g_myHandle{kNobody};  // kept by the tick: the routines run on the game's own threads and ask nothing there
std::atomic<bool> g_inCutscene{false};
std::atomic<int> g_kept{0};
using Knock = void (*)(void*, const void*, void*, void*, void*);
bool stays(const void* pedRef) {
    const uint32_t mine = g_myHandle.load(std::memory_order_relaxed);
    if (mine == kNobody || g_inCutscene.load(std::memory_order_relaxed) || !pedRef) return false;
    if (get<uint32_t>(reinterpret_cast<uintptr_t>(pedRef) + 8) != mine) return false;
    ++g_kept;
    return true;
}
constexpr int kKnocks = 5;
Knock g_was[kKnocks] = {};
int g_ids[kKnocks] = {};
template <int I> void knock(void* a, const void* pedRef, void* c, void* d, void* e) {
    if (!stays(pedRef) && g_was[I]) g_was[I](a, pedRef, c, d, e);
}
struct KnockAt { uint32_t rva; uint8_t size[4]; Knock ours; };  // `size`: the last four bytes, the only ones that differ
const KnockAt kKnock[kKnocks] = {
    {0x27AD520, {0x08, 0x01, 0, 0}, &knock<0>}, {0x27ADA50, {0xF8, 0, 0, 0}, &knock<1>}, {0x27ADD20, {0xF8, 0, 0, 0}, &knock<2>},
    {0x27ADFF0, {0xF8, 0, 0, 0}, &knock<3>},    {0x27AE2C0, {0x88, 0x01, 0, 0}, &knock<4>},
};
// The game's own flag for it (310, CanLosePropsOnDamage; from menyoo-dx12 through ported_fight_body.inl's Never Lose Hat) is held off too.
constexpr uint64_t kFlagGet = 0x376D4AEC811ACEE7ull, kFlagSet = 0x40BE3B9CE6EC01B3ull;
Ped g_hatPed;  // the flag on them was the other way
double g_nextHatFlag = 0;
void hatFlagBack() {
    if (g_hatPed.valid() && game::exists(g_hatPed)) PED::SET_PED_CONFIG_FLAG(g_hatPed, 310, TRUE);
    g_hatPed = Ped{};
    g_nextHatFlag = 0;
}
void hatBack() {
    g_myHandle = kNobody;
    hatFlagBack();
    if (!g_hooked) return;
    for (int& id : g_ids) if (id) { hooks().unhook(id); id = 0; }
    g_hooked = false;
}
bool hatHook() {
    if (g_hooked) return true;
    if (!base() || !hooks().hook || !hooks().unhook) return util::log("Keep Hat and Glasses: off, another game version or no hookInstall"), false;
    uint8_t want[kKnocks][19];
    for (int i = 0; i < kKnocks; ++i) {
        const uint8_t head[15] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC};
        memcpy(want[i], head, 15);
        memcpy(want[i] + 15, kKnock[i].size, 4);
        uint8_t now[19];
        if (peek(base() + kKnock[i].rva, now, 19) && !memcmp(now, want[i], 19)) continue;
        util::log("Keep Hat and Glasses: off, the game's code at 0x%X isn't what's expected", kKnock[i].rva);
        return false;
    }
    g_hooked = true;
    for (int i = 0; i < kKnocks; ++i) {
        g_ids[i] = hooks().hook(g_module, reinterpret_cast<void*>(base() + kKnock[i].rva), reinterpret_cast<void*>(kKnock[i].ours), reinterpret_cast<void**>(&g_was[i]), want[i], 19);
        if (g_ids[i]) continue;
        util::log("Keep Hat and Glasses: off, the routine at 0x%X can't be hooked", kKnock[i].rva);
        hatBack();
        return false;
    }
    return true;
}
void hatChanged() {
    if (!g_keepHat) return hatBack();
    if (hatHook()) return;
    g_keepHat = false;
    util::notify("Keep Hat and Glasses doesn't work in this game version");
}
void hatTick(double now, const Ped& me, bool there) {
    if (!g_keepHat) { if (g_hooked) hatBack(); return; }
    if (!g_hooked) return hatChanged();  // switched on by Remember Options
    Pool p;
    const uintptr_t you = there && poolAt(kPeople, &p) ? get<uintptr_t>(base() + 0xAB56E38) : 0;  // the one you play
    g_inCutscene = there && cutscene();
    g_myHandle = you ? shortHandle(p, you) : kNobody;
    if (!there || (now < g_nextHatFlag && now > g_nextHatFlag - 5)) return;
    g_nextHatFlag = now + 0.5;
    if (g_hatPed.valid() && !(g_hatPed == me)) hatFlagBack();
    if (game::nativeOk(kFlagGet) && game::nativeOk(kFlagSet) && yes(PED::GET_PED_CONFIG_FLAG(me, 310))) {
        PED::SET_PED_CONFIG_FLAG(me, 310, FALSE);
        g_hatPed = me;
    }
}

// ======== Hat, Mask and Glasses Together (Wear-Hat-Mask-Glasses-Together-GTA-VI, Yuskay0, 988f40b, MIT) ========
// The game keeps a list per kind of clothing of the kinds it takes off. Between hats, masks, glasses and headphones the entries become 0, which the
// game skips. A hat still replaces a hat. Every entry changed is remembered and goes back.
bool g_together = false;
enum class Slot : uint8_t { None, Hat, Mask, Glasses, Headphones };
Slot slotOf(uint32_t cat) {
    switch (cat) {
        case 0x9925C067u: case 0x61D8263Eu: case 0x119F1244u: case 0x00B19AC8u: case 0x23AC2E68u: case 0x28E4D6B1u: case 0x413206B0u: case 0x4BAA2031u:
        case 0x53CB1C5Bu: case 0x5438003Cu: case 0x8F3C8C41u: case 0x92DEC5FBu: case 0x94963F77u: case 0x96F19E96u: case 0xB0BE5649u: case 0xB6BA6E2Du:
        case 0xBB08BA88u: case 0xC2CC64DAu: case 0xE3390305u: case 0xE531555Au: case 0xE6B2C0ACu: case 0xF60651B8u: return Slot::Hat;
        case 0x7505EF42u: case 0x32A8F717u: case 0xBF718B3Au: case 0xB8F8D0AEu: case 0x64BB5389u: case 0x3C7B74FDu: case 0xE8557FB3u: case 0x9224B029u:
        case 0x9F21BEE6u: case 0x6A1BFB9Cu: case 0x835F2DA3u: case 0x1BB140AEu: case 0x4CFE5A18u: case 0x131AFE49u: case 0x27EF0B02u: return Slot::Mask;
        case 0xD49A5421u: case 0x7A4CDFC3u: case 0xD8AED89Du: case 0xAA762282u: case 0x3A58AEB3u: return Slot::Glasses;
        case 0xBCC9A791u: case 0x27E2D10Cu: case 0x62D32E3Du: return Slot::Headphones;
        default: return Slot::None;
    }
}
struct Kind { uint32_t cat, pad; uint64_t a; uint32_t cap, count; uintptr_t data; uint64_t b; };
static_assert(sizeof(Kind) == 40);
struct Cleared { uintptr_t at; uint32_t was; };
std::vector<Cleared> g_cleared;
uintptr_t g_table = 0;
uint16_t g_tableCount = 0;
bool tableNow(uintptr_t* table, uint16_t* count) {
    if (!base()) return false;
    *table = get<uintptr_t>(base() + 0xAB567F8);
    *count = get<uint16_t>(base() + 0xAB56800);
    return *table > 0x10000 && *count >= 1000;
}
void togetherBack() {
    uintptr_t t = 0;
    uint16_t n = 0;
    if (!g_cleared.empty() && tableNow(&t, &n) && t == g_table && n == g_tableCount)  // a table the game has replaced holds nothing of ours
        for (const Cleared& c : g_cleared) if (uint32_t now = 1; peek(c.at, &now, 4) && !now) put<uint32_t>(c.at, c.was);
    g_cleared.clear();
    g_table = 0;
}
int togetherOn() {  // how many entries were taken out; 0: no table yet, -1: it isn't what's expected
    uintptr_t t = 0;
    uint16_t n = 0;
    if (!base()) return -1;
    if (!tableNow(&t, &n)) return 0;
    if (t == g_table && n == g_tableCount) return int(g_cleared.size());
    g_cleared.clear();  // of a table that's gone
    g_table = 0;
    std::vector<Kind> kinds(n);
    if (!peek(t, kinds.data(), size_t(n) * sizeof(Kind))) return 0;
    std::vector<Cleared> found;
    int known = 0;
    std::vector<uint32_t> list;
    for (const Kind& k : kinds) {
        const Slot mine = slotOf(k.cat);
        if (mine == Slot::None) continue;
        ++known;
        if (!k.data || !k.count) continue;
        if (k.count > 4096 || k.count > k.cap) return -1;
        list.assign(k.count, 0);
        if (!peek(k.data, list.data(), size_t(k.count) * 4)) return -1;
        for (uint32_t j = 0; j < k.count; ++j)
            if (const Slot other = slotOf(list[j]); other != Slot::None && other != mine) found.push_back({k.data + j * 4ull, list[j]});
    }
    if (known < 30 || found.empty()) return -1;  // 45 of them in the build it was made for
    g_table = t;
    g_tableCount = n;
    for (const Cleared& c : found) {
        if (!put<uint32_t>(c.at, 0)) { togetherBack(); return -1; }
        g_cleared.push_back(c);
    }
    util::log("Hat, Mask and Glasses Together: %zu rules of the game's set aside", g_cleared.size());
    return int(g_cleared.size());
}
double g_nextTable = 0;
void togetherChanged() {
    g_nextTable = 0;
    if (!g_together) togetherBack();
}
void togetherTick(double now, bool there) {
    if (!g_together) { if (!g_cleared.empty()) togetherBack(); return; }
    if (!there || (now < g_nextTable && now > g_nextTable - 5)) return;
    g_nextTable = now + 2;  // the game can load the table anew
    if (togetherOn() >= 0) return;
    g_together = false;
    util::log("Hat, Mask and Glasses Together: off, the game's clothing table isn't what's expected");
    util::notify("Hat, Mask and Glasses Together doesn't work in this game version");
}

// ======== Jacket Back After Armour (auto-jacket-restore, kAly, 3bd29dd and 5d8d7d6, MIT) ========
// Twice a second, for you and for your partner: which one jacket you wear, and when armour took it off. The armour gone and no other jacket on: that same jacket goes back on, through
// the menu's own way of putting a piece on (metaped) instead of the source's changes to the game's script code.
bool g_jacket = false;
bool jacketKind(uint32_t c) {
    static const uint32_t k[] = {0xB82D0DBAu, 0xAD664D61u, 0x53D302D9u, 0xE06D30CEu, 0xECE2D351u, 0x9DEBFCC2u, 0x485EE834u, 0x52B16A2Eu, 0x995B4F19u, 0xAC641C9Au, 0x69BE105Fu, 0x58FED40Cu};
    return std::find(std::begin(k), std::end(k), c) != std::end(k);
}
bool armourKind(uint32_t c) { return c == 0xF8BB65BEu || c == 0xD61925EEu || c == 0x67C09EC8u; }
struct Jacket {
    Ped who;
    uint64_t model = 0;
    int body = -1, outer = 0;     // how many jackets were on: only a single one comes back
    metaped::Worn piece;
    double seen = -100;           // when it was last on, without armour
    bool armour = false;
    int tries = 0;                // over 0: it's being put back on
    double last = -100;           // the last look
};
Jacket g_coats[2];
double g_nextCoat = 0;
void jacketForget() { g_coats[0] = g_coats[1] = Jacket{}; }
Ped jacketPartner(const Ped& me) {  // whichever of the two you aren't, while they are around
    constexpr uint32_t kJason = 0x072B3FF4, kLucia = 0xD058819F;
    const int lead = game::lead();
    if (lead < 0) return Ped{};  // as a model or an NPC you have no partner here
    const Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(lead == 1 ? kLucia : kJason));
    return game::exists(p) && !(p == me) ? p : Ped{};
}
bool jacketKey(const Ped& me, const metaped::Worn& w, metaped::PieceKey* key) {
    if (w.keyAt >= 0) { *key = w.key; return key->lo != 0; }
    return metaped::pieceKey(me, w.item, key);
}
void jacketLook(Jacket& g_coat, double now, const Ped& me) {
    if (yes(ENTITY::IS_ENTITY_DEAD(me))) return;
    static std::vector<metaped::Worn> s_on;
    if (!metaped::worn(me, &s_on)) return;
    const uint64_t model = game::modelOf(me);
    const int body = metaped::bodyGender(me);
    if (!(g_coat.who == me) || g_coat.model != model || g_coat.body != body || now - g_coat.last > 10) { g_coat = Jacket{}; g_coat.who = me; g_coat.model = model; g_coat.body = body; }
    g_coat.last = now;
    bool armour = false;
    int outer = 0;
    metaped::Worn coat;
    for (const metaped::Worn& w : s_on) {
        if (armourKind(w.cat)) armour = true;
        if (jacketKind(w.cat) && w.item) { ++outer; coat = w; }
    }
    if (armour) {
        if (!g_coat.armour && g_coat.tries <= 0 && now - g_coat.seen > 2.2) g_coat.outer = 0;  // it was off before the armour came: your own doing. Not when it was still on its way back
        g_coat.armour = true;
        g_coat.tries = 0;
        return;
    }
    if (g_coat.armour) {
        g_coat.armour = false;
        if (g_coat.outer == 1 && !outer) g_coat.tries = 12;
        else g_coat.outer = 0;
    }
    if (outer) { g_coat.tries = 0; g_coat.outer = outer; g_coat.piece = coat; g_coat.seen = now; return; }
    if (g_coat.tries <= 0) { if (now - g_coat.seen > 2.2) g_coat.outer = 0; return; }
    metaped::PieceKey key;
    if (--g_coat.tries == 0 || !jacketKey(me, g_coat.piece, &key)) {
        util::log("Jacket Back After Armour: the jacket 0x%08X didn't go back on", g_coat.piece.item);
        g_coat.tries = g_coat.outer = 0;
        return;
    }
    if (metaped::pieceLoaded(key) == 1) metaped::wearPiece(me, key);
    else metaped::requestPiece(key);
}
void jacketTick(double now, const Ped& me) {
    if (!g_jacket || (now < g_nextCoat && now > g_nextCoat - 5)) return;
    g_nextCoat = now + 0.5;
    if (cutscene()) return;
    const Ped both[2] = {me, jacketPartner(me)};  // each keeps their own memory when you change places
    int at[2] = {-1, -1};
    for (int i = 0; i < 2; ++i) for (int k = 0; k < 2; ++k) if (both[i].valid() && g_coats[k].who == both[i]) at[i] = k;
    if (at[0] < 0) at[0] = at[1] == 0 ? 1 : 0;
    if (at[1] < 0) at[1] = 1 - at[0];
    for (int i = 0; i < 2; ++i) if (both[i].valid()) jacketLook(g_coats[at[i]], now, both[i]);
}
