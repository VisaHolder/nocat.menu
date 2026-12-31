// Buy & Equip away from every place the game knows. After a gun is bought and put on you the store's script tells the game where that was (shared+7D5C57 and its
// like): the shop's own place (2C6B60F41C27E554), or without one the first of the areas you are in (7D0EAC92549AC8DD). It takes that first one without a look at
// how many there are, and up in the skybase there are none: the game ended there. While a store of ours is open, that one question right after a shop without a
// place gets a list with one empty entry instead of an empty list; the game has no place for it (38C1AF6813EE286F gives nothing), as for any area without one.
// Every other question for the areas gets the game's own answer, and nothing is kept or saved. Included by ported_skybase_store.inl. Build 1.0.2.1 only.
namespace place {
constexpr uint32_t kOfShop = 0x4A83450, kAreas = 0x445DCA0, kMakeList = 0xAEB590;  // two handlers; the game's own maker of a list: how many, room for, their type
void (*g_shop)(void*) = nullptr;
void (*g_areas)(void*) = nullptr;
bool g_next = false;   // the shop had no place: the next question for the areas is that step's
double g_when = 0;     // that was the same moment, no later one
uint32_t g_id = 0;     // the shop it asked for
int g_helped = 0, g_seen = -2;
uintptr_t g_type = 0;  // of the game's own list, from one that was there
uint32_t g_size = 0;
double g_until = 0;    // the store is closed: two of the steps come some frames after the button, so the watch stays a little longer
int lengthOf(uint64_t list) { return list > 0x10000 && !(list & 7) ? read<int32_t>(uintptr_t(list) + 8) : -1; }
void ofShop(void* ctx) {
    auto* c = static_cast<nhook::Call*>(ctx);
    const uint32_t id = c && c->args && c->count >= 1 ? uint32_t(c->args[0]) : 0;
    g_shop(ctx);
    g_next = c && c->ret && !c->ret[0] && !c->ret[1], g_id = id, g_when = util::now();
}
void areas(void* ctx) {
    g_areas(ctx);
    const bool step = std::exchange(g_next, false) && util::now() - g_when < 0.5;
    auto* c = static_cast<nhook::Call*>(ctx);
    if (!c || !c->ret) return;
    const uint64_t list = c->ret[0];
    const int n = lengthOf(list);
    if (n != g_seen) util::log("store: areas you are in: %d%s", g_seen = n, n > 0 ? util::fmt(", the first %08X of the kind %08X", read<uint32_t>(uintptr_t(list) + 0x28), read<uint32_t>(uintptr_t(list) + 0x2C)).c_str() : "");
    if (n >= 0) g_type = read<uintptr_t>(uintptr_t(list) + 0x20), g_size = read<uint32_t>(uintptr_t(list) + 0x10);
    if (!step) return;
    util::log("store: the shop %08X has no place, asked for the areas: %d", g_id, n);
    if (n > 0) return;  // none at all is as bad as an empty one
    const uintptr_t type = g_type;
    const uint32_t size = g_size;
    if (type <= 0x10000 || size < 8 || size > 64) return util::log("store: a list of another shape (%u), left alone", size);
    const auto make = reinterpret_cast<uint64_t (*)(uint32_t, uint32_t, uintptr_t)>(reinterpret_cast<uintptr_t>(getGameBase()) + kMakeList);
    const uint64_t mine = make(1, 1, type);
    if (lengthOf(mine) != 1 || read<uint32_t>(uintptr_t(mine) + 0x10) != size) return util::log("store: no list with an empty entry");
    memset(reinterpret_cast<void*>(uintptr_t(mine) + 0x28), 0, size);
    c->ret[0] = mine, ++g_helped;
}
void off() {
    nhook::detach(kAreas), nhook::detach(kOfShop);
    if (g_helped) util::log("store: an empty entry given for the areas %d times", g_helped);
    g_next = false, g_helped = 0, g_seen = -2, g_until = 0;
}
void leave() { g_until = util::now() + 30.0; }
void tick(double now) {  // and as long as you are up there
    if (!g_until || now < g_until) return;
    if (game::coords(game::me()).z > 500.f) g_until = now + 5.0;
    else off();
}
bool on() {
    off();
    constexpr uint8_t kIs[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x85, 0xD2, 0x89, 0xCE, 0x0F, 0x44, 0xD1};
    const auto base = reinterpret_cast<uintptr_t>(getGameBase());
    bool same = base && getGameVersion() == kBuild;
    for (size_t i = 0; same && i < sizeof kIs; ++i) same = read<uint8_t>(base + kMakeList + i) == kIs[i];
    const bool ok = same && nhook::attach(kOfShop, ofShop, &g_shop) && nhook::attach(kAreas, areas, &g_areas);
    util::log("store: the areas are watched %d, the interior you are in %d", ok, int(INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me())));
    if (!ok) off();
    return ok;
}
}  // namespace place
