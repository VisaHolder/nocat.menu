// Hide Carried Guns, Hold to Keep Firing. Included by ported_fight.cpp. (No Auto-Holster and Fast Reloads are flags on you: ported_fight_body.inl.)

// ---- Hide Carried Guns ----
// A ped carries its weapons on 18 spots, and the game keeps one bit for each, all shown at first. Spots 0 and 1 are the hands and never touched: the
// gun you draw is there, and out of sight again once it's back in its place. No native reads the bits, so "shown" is what goes back.
constexpr uint64_t kShowSpot = 0xA3F368F3981DE533ull;
bool g_hideGuns = false;
double g_nextHide = 0;
Ped g_hidden;
void showGuns(const Ped& p, bool shown) { for (int spot = 2; spot < 18; ++spot) vh::invoke<void>(kShowSpot, p, spot, BOOL(shown ? TRUE : FALSE)); }
void gunsBack() {
    if (game::exists(g_hidden)) showGuns(g_hidden, true);
    g_hidden = Ped{};
    g_nextHide = 0;
}
void hideTick(double now, const Ped& me) {
    if (g_hidden.valid() && (!g_hideGuns || !(g_hidden == me))) gunsBack();
    if (!g_hideGuns || (now < g_nextHide && g_nextHide - now < 1.0)) return;
    g_nextHide = now + 0.5;  // twice a second, in case a new gun or outfit shows them again
    showGuns(me, false);
    g_hidden = me;
}

// ---- Hold to Keep Firing ----
// item + 0x74 is the flags of a gun's item, a bit set. With bit 1 the game doesn't wait for the fire animation before the next shot, so a single-shot
// gun keeps firing while you hold. The flags belong to a kind of gun, whoever holds one, so only the kind in your hands is changed, one at a time. Only
// that one bit is changed, and each write is a compare-and-swap of the flags just read.
constexpr uintptr_t kItemFn = 0x0081790, kItemHash = 0x20, kItemFlags = 0x74;
constexpr uint32_t kAutomatic = 1u << 1;
bool g_holdFire = false;
double g_nextGun = 0;
uint32_t g_odd = 0;  // the last gun left alone (logged once)
struct Gun {
    uint32_t weapon = 0;
    uintptr_t item = 0;
    bool automatic = false;  // the flag is ours
};
Gun g_gun;
bool swap32(uintptr_t at, uint32_t from, uint32_t to) {
    NC_TRY { return uint32_t(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), LONG(to), LONG(from))) == from; } NC_EXCEPT(0) { return false; }
    return false;
}
uintptr_t itemOf(uint32_t weapon) {
    if (!base()) return 0;
    NC_TRY { return reinterpret_cast<uintptr_t (*)(uint32_t)>(base() + kItemFn)(weapon); } NC_EXCEPT(0) { return 0; }
    return 0;
}
bool isItem(uintptr_t item, uint32_t w) {  // still that weapon's: checked before every write
    uint32_t hash = 0;
    return item >= 0x10000 && peek(item + kItemHash, &hash, 4) && hash == w;
}
void setAutomatic(bool on_) {
    uint32_t flags = 0;
    if (!on_ && !g_gun.automatic) return;  // an automatic of the game's stays one
    if (!isItem(g_gun.item, g_gun.weapon) || !peek(g_gun.item + kItemFlags, &flags, 4)) return;
    const uint32_t want = on_ ? flags | kAutomatic : flags & ~kAutomatic;
    if (want != flags && !swap32(g_gun.item + kItemFlags, flags, want)) return;
    g_gun.automatic = on_ && (g_gun.automatic || want != flags);
}
bool gunBack() {  // false: the game wrote the flags just then, each time. The gun is kept, and the next tick tries again
    for (int i = 0; i < 3 && g_gun.automatic; ++i) setAutomatic(false);
    if (g_gun.automatic && isItem(g_gun.item, g_gun.weapon)) return false;
    g_gun = Gun{};
    return true;
}
void keepFiring(uint32_t w) {  // 0: no gun, or the row is off
    if (w != g_gun.weapon || (w && !isItem(g_gun.item, w))) {
        if (!gunBack() || !w) return;
        const uintptr_t item = itemOf(w);
        if (!isItem(item, w)) {
            if (w != g_odd) util::log("hold to keep firing: weapon 0x%08X left alone: its item isn't what's expected", w);
            g_odd = w;
            return;
        }
        g_gun.weapon = w;
        g_gun.item = item;
    }
    if (w) setAutomatic(true);
}
void holdTick(double now, const Ped& me) {
    if (!g_holdFire && !g_gun.weapon) return;
    if (now < g_nextGun && g_nextGun - now < 1.0) return;
    g_nextGun = now + 0.25;
    const uint32_t w = g_holdFire ? engine::weapon::held(toHandle(me)) : 0;
    keepFiring(engine::weapon::isGun(w) ? w : 0);
}
