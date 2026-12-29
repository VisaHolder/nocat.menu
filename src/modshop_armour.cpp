// Kerosene - an "Armor" tab in Mod Shop Here: the game's own bulletproof windows, tires and body
// armour, which no shop of the game sells. The mod shop's menu is a tree of the game's shop catalog (one node a tab, below it the
// categories, below those the slots of the car); while our menu runs it has one tab more. The parts have no article to be sold as, and
// the shop fits what an article stands for in the game's tables, so for the shop each is a motorcycle's part no car menu offers (its
// article, our name): the game's answers about the car say that one, and "fit" and "take off" go to the real part (with ViceHook's add
// where the car's kit refuses it). Everything is the game's own again when the menu closes; no game data changes.
#include "kerosene.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <vector>

#ifdef NOCAT_SEH
namespace modshopArmour {
namespace {
constexpr uint32_t kGlassSlot = 0xBF7DCC43, kBodySlot = 0x76694229, kTyreSlot = 0xC496B855;
// The part, its slot, and what stands for it in the shop: a motorcycle's part no car menu offers, with the article that one is sold as;
// then its name, a text of the game.
// The stand-ins are all of one motorcycle slot (parts of others move the camera, or the shop fits them as a whole kit): asked for the
// slot of one, the game says ours.
struct Part { uint32_t item, slot, stand, article, name; };
constexpr uint32_t kBulletproof = 0x199C3CE8;
constexpr Part kParts[] = {
    {0xB8F23806, kGlassSlot, 0x3F4A6782, 0x28E6762F, kBulletproof},
    {0x814A5969, kTyreSlot, 0x565BD799, 0x99D6475A, kBulletproof},
    {0xCDFB47AB, kBodySlot, 0x280C86E3, 0xD3B89CFC, 0xE74DDCC8},  // Level 1
    {0xDB37E224, kBodySlot, 0x68F8D5A2, 0xEC853E58, 0x9C661738},
    {0xF9951EE2, kBodySlot, 0x322E2292, 0x5F0E2A14, 0x2EF5DF59},
    {0x06F8B9A9, kBodySlot, 0x2A33F552, 0x3921509A, 0x5D50AF31},  // Maximum
};
constexpr uint32_t kLabelName = 0x1E32A1BB, kLabelNameToo = 0x73186832;
constexpr uint32_t kSlotsRva = 0x4A845C0, kFitRva = 0x4A7E390, kRemoveRva = 0x4A8CF40, kInSlotRva = 0x4A82780, kSlotOfRva = 0x4A86C40;
constexpr uint32_t kOnCarRva = 0x4A83780, kOnCarTooRva = 0x4A844F0, kOnCarSlotRva = 0x4A84490;
constexpr uintptr_t kShopCatalog = 0xABB8E50;
constexpr uint32_t kCarMenu = 0x497F3BBE, kModifications = 0x3CCEB8F5;  // the menu and its node with the tabs
// Nodes of the car menu the new ones are copied from; the keys of the new ones are texts of the game (its language).
constexpr uint32_t kLikeTab = 0x784F9A50, kLikeCategory = 0xEB774D14, kLikeWindows = 0x40710D59;
constexpr uint32_t kTabKey = 0xE9AE283E;  // "Armor"
constexpr uint32_t kGlassKey = 0x06FFDFCD, kTyreKey = 0x6818EF40, kBodyKey = 0xFDD36F4C;  // Glass, Tires, Chassis ("Bodywork" is the one name the game adds no "None" to)

constexpr uint64_t kIsBike = 0xDEDA33888CCE42E0ull;  // IS_THIS_MODEL_A_BIKE
struct Ctx { uint64_t* args; uint64_t* ret; int32_t count; };
void (*g_slots)(void*) = nullptr;
void (*g_fit)(void*) = nullptr;
void (*g_remove)(void*) = nullptr;
void (*g_inSlot)(void*) = nullptr;
void (*g_slotOf)(void*) = nullptr;
void (*g_onCar)(void*) = nullptr;
void (*g_onCarToo)(void*) = nullptr;
void (*g_onCarSlot)(void*) = nullptr;
bool g_on = false;
Vehicle g_car{};
std::set<uint32_t> g_tree;   // every key of the car menu
std::vector<uint32_t> g_fits;  // parts the menu wants on
// The menu may still hold one of these after its tab is gone, or after a reload: their memory is never given back.
struct Nodes { alignas(16) uint8_t node[8][0x40]; uintptr_t kids[8][16]; };
Nodes* const g_own = new Nodes{};
uintptr_t g_root = 0, g_rootKids = 0;
uint16_t g_rootCount = 0;

template <typename T> bool get(uintptr_t at, T& v) { return at && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), &v, sizeof v, nullptr); }
template <typename T> bool put(uintptr_t at, const T& v) { return at && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &v, sizeof v, nullptr); }
const Part* partOf(uint32_t item) {  // ours, or the one that stands for it
    for (const Part& p : kParts) if (item && (p.item == item || p.stand == item)) return &p;
    return nullptr;
}
bool ours(const uint64_t* a) { return a[0] == g_car.a && a[1] == g_car.b; }

uintptr_t findNode(uintptr_t node, uint32_t key, int depth = 0) {
    uint32_t k = 0;
    uintptr_t kids = 0;
    uint16_t n = 0;
    if (depth > 8 || !get(node, k)) return 0;
    if (!key) g_tree.insert(k);
    if (key && k == key) return node;
    if (!get(node + 0x18, kids) || !get(node + 0x20, n) || n > 512) return 0;
    for (int i = 0; i < n; ++i) {
        uintptr_t kid = 0;
        if (!get(kids + 8ull * i, kid)) return 0;
        if (const auto at = findNode(kid, key, depth + 1)) return at;
    }
    return 0;
}
uintptr_t carRoot() {
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    uintptr_t cat = 0, menus = 0, nodes = 0, node = 0;
    uint16_t n = 0, count = 0;
    if (!get(image + kShopCatalog, cat) || !get(cat + 0x10, menus) || !get(cat + 0x18, n) || n > 256) return 0;
    for (int i = 0; i < n; ++i) {
        uint32_t id = 0;
        if (!get(menus + 0x28ull * i, id) || id != kCarMenu) continue;
        if (!get(menus + 0x28ull * i + 8, nodes) || !get(menus + 0x28ull * i + 0x10, count) || count > 16) return 0;
        for (int k = 0; k < count; ++k) {
            uint32_t key = 0;
            if (get(nodes + 8ull * k, node) && get(node, key) && key == kModifications) return node;
        }
        return 0;
    }
    return 0;
}
// A copy of a node with another key and (unless none are given) other nodes below it.
uintptr_t copyNode(int at, uintptr_t like, uint32_t key, std::initializer_list<uintptr_t> kids) {
    uint8_t* n = g_own->node[at];
    if (!like || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(like), n, 0x38, nullptr)) return 0;
    memcpy(n, &key, 4);
    if (kids.size()) {
        int i = 0;
        for (const uintptr_t k : kids) { if (!k) return 0; g_own->kids[at][i++] = k; }
        const uintptr_t list = reinterpret_cast<uintptr_t>(g_own->kids[at]);
        const uint16_t c[2] = {uint16_t(i), uint16_t(i)};
        memcpy(n + 0x18, &list, 8);
        memcpy(n + 0x20, c, 4);
    }
    return reinterpret_cast<uintptr_t>(n);
}
void takeTab();
bool addTab() {
    g_root = carRoot();
    g_tree.clear();
    if (!g_root || !get(g_root + 0x18, g_rootKids) || !get(g_root + 0x20, g_rootCount) || g_rootCount < 1 || g_rootCount > 14) return g_root = 0, false;
    findNode(g_root, 0);
    const uintptr_t category = findNode(g_root, kLikeCategory);
    uintptr_t kids = 0, slot = 0;
    if (!category || !get(category + 0x18, kids) || !get(kids, slot)) return g_root = 0, false;
    const auto glass = copyNode(1, findNode(g_root, kLikeWindows), kGlassKey, {});
    const auto tyres = copyNode(2, category, kTyreKey, {copyNode(3, slot, kTyreSlot, {})});
    const auto body = copyNode(4, category, kBodyKey, {copyNode(5, slot, kBodySlot, {})});
    const auto tab = copyNode(0, findNode(g_root, kLikeTab), kTabKey, {body, glass, tyres});
    if (!tab) return g_root = 0, false;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(g_rootKids), g_own->kids[7], g_rootCount * size_t(8), nullptr)) return g_root = 0, false;
    g_own->kids[7][g_rootCount] = tab;
    const uint16_t n[2] = {uint16_t(g_rootCount + 1), uint16_t(g_rootCount + 1)};
    if (put(g_root + 0x18, reinterpret_cast<uintptr_t>(g_own->kids[7])) && put(g_root + 0x20, n)) return true;
    takeTab();
    return false;
}
void takeTab() {
    if (!g_root) return;
    const uint16_t n[2] = {g_rootCount, g_rootCount};  // the shorter list first, then where it is
    put(g_root + 0x20, n);
    put(g_root + 0x18, g_rootKids);
    g_root = 0;
}
// A list a native made for a script: its length at +8, room +0xC, entry size +0x10, the entries from +0x28.
uint8_t* listOf(uint64_t out) {
    uint64_t l = 0;
    uint32_t n = 0, size = 0;
    if (!get(out, l) || !get(l + 8, n) || !get(l + 0x10, size) || size != 4 || n > 4096) return nullptr;
    return reinterpret_cast<uint8_t*>(l);
}
uint32_t& countOf(uint8_t* l) { return *reinterpret_cast<uint32_t*>(l + 8); }
uint32_t* entries(uint8_t* l) { return reinterpret_cast<uint32_t*>(l + 0x28); }

// The car's slots: ours take the place of slots the menu has no page for.
void slotsStub(void* p) {
    auto* c = static_cast<Ctx*>(p);
    const bool mine = g_on && c->count >= 0 && ours(c->args);
    const uint64_t out = c->args[2];
    g_slots(p);
    uint8_t* l = mine ? listOf(out) : nullptr;
    if (!l) return;
    uint32_t* e = entries(l);
    const uint32_t n = countOf(l);
    int put = 0;
    for (const uint32_t slot : {kTyreSlot, kBodySlot}) {
        if (std::find(e, e + n, slot) != e + n) continue;
        for (uint32_t i = 0; i < n; ++i)
            if (!g_tree.count(e[i]) && e[i] != kTyreSlot && e[i] != kBodySlot) {
                e[i] = slot;
                ++put;
                break;
            }
    }
}
// What's on the car, as the shop knows it.
void named(uint64_t out) {
    uint8_t* l = listOf(out);
    if (!l) return;
    for (uint32_t i = 0; i < countOf(l); ++i)
        if (const Part* part = partOf(entries(l)[i])) entries(l)[i] = part->stand;
}
void onCar(void* p, void (*game)(void*), int at) {
    auto* c = static_cast<Ctx*>(p);
    const uint64_t out = g_on && c->count >= 0 && ours(c->args) ? c->args[at] : 0;
    game(p);
    if (out) named(out);
}
void onCarStub(void* p) { onCar(p, g_onCar, 2); }
void onCarTooStub(void* p) { onCar(p, g_onCarToo, 2); }
void onCarSlotStub(void* p) { onCar(p, g_onCarSlot, 3); }
void inSlotStub(void* p) {
    auto* c = static_cast<Ctx*>(p);
    const bool mine = g_on && c->count >= 0 && ours(c->args);
    g_inSlot(p);
    if (const Part* part = mine ? partOf(uint32_t(c->ret[0])) : nullptr) c->ret[0] = part->stand;
}
void slotOfStub(void* p) {
    auto* c = static_cast<Ctx*>(p);
    const Part* part = g_on && c->count >= 0 ? partOf(uint32_t(c->args[0])) : nullptr;
    g_slotOf(p);
    if (part) *reinterpret_cast<uint32_t*>(c->ret) = part->slot;
}
// On and off go to the real part.
void swapped(void* p, void (*game)(void*), bool fit) {
    auto* c = static_cast<Ctx*>(p);
    const uint64_t asked = c->count >= 0 ? c->args[2] : 0;
    const Part* part = c->count >= 0 && g_on && ours(c->args) ? partOf(uint32_t(asked)) : nullptr;
    if (part) c->args[2] = (asked & ~0xFFFFFFFFull) | part->item;
    game(p);
    if (!part) return;
    c->args[2] = asked;
    g_fits.erase(std::remove(g_fits.begin(), g_fits.end(), part->item), g_fits.end());
    if (fit) g_fits.push_back(part->item);
}
void fitStub(void* p) { swapped(p, g_fit, true); }
void removeStub(void* p) { swapped(p, g_remove, false); }
struct Hook { uint32_t rva; void (*stub)(void*); void (**game)(void*); };
const Hook kHooks[] = {{kSlotsRva, slotsStub, &g_slots}, {kFitRva, fitStub, &g_fit}, {kRemoveRva, removeStub, &g_remove}, {kInSlotRva, inSlotStub, &g_inSlot},
                       {kSlotOfRva, slotOfStub, &g_slotOf},
                       {kOnCarRva, onCarStub, &g_onCar}, {kOnCarTooRva, onCarTooStub, &g_onCarToo}, {kOnCarSlotRva, onCarSlotStub, &g_onCarSlot}};
void unhook() { for (const Hook& h : kHooks) nhook::detach(h.rva); }
}  // namespace

// Mod Shop Here's own hook on "the parts for a slot" asks here first. True: answered. `game` runs the game's handler.
bool partsFor(void* p, void (*game)(void*)) {
    auto* c = static_cast<Ctx*>(p);
    if (!g_on || !ours(c->args)) return false;
    const uint32_t slot = uint32_t(c->args[2]);
    if (slot != kGlassSlot && slot != kTyreSlot && slot != kBodySlot) return false;
    std::vector<uint32_t> list;
    const uint64_t asked = c->args[2], out = c->args[4];
    if (slot == kGlassSlot) {
        game(p);
        if (uint8_t* l = listOf(out)) {
            named(out);
            list.assign(entries(l), entries(l) + countOf(l));
        }
    }
    for (const Part& part : kParts)
        if (part.slot == slot && std::find(list.begin(), list.end(), part.stand) == list.end()) list.push_back(part.stand);
    // a list with room for ours: the game's answer for a slot with many parts, overwritten
    for (const uint32_t donor : {0x9BBFB64Cu, 0x5FBD8E4Du, 0x45080836u, 0x1966440Bu, 0x1B060A0Cu, 0x39D5E253u}) {
        c->args[2] = donor;
        game(p);
        c->args[2] = asked;
        uint8_t* l = listOf(out);
        if (!l || countOf(l) < list.size()) continue;
        memcpy(entries(l), list.data(), list.size() * 4);
        countOf(l) = uint32_t(list.size());
        return true;
    }
    game(p);
    return true;
}
// The game asks for the texts of an article (wardrobe.cpp has the hook): out + 16 holds a list of {text, label}.
bool texts(void* p, void (*game)(void*)) {
    if (!g_on) return false;
    auto* c = static_cast<Ctx*>(p);
    const uint32_t article = uint32_t(c->args[0]);
    const uint64_t out = c->args[1];
    game(p);
    const auto part = std::find_if(std::begin(kParts), std::end(kParts), [&](const Part& x) { return x.article == article; });
    if (part != std::end(kParts)) {
        uint64_t l = 0;
        uint32_t n = 0, size = 0;
        if (get(out + 16, l) && get(l + 8, n) && get(l + 16, size) && n <= 16 && size >= 8 && size <= 64)
            for (uint32_t i = 0; i < n; ++i) {
                uint32_t e[2] = {};
                const uintptr_t at = l + 0x28 + uint64_t(i) * size;
                if (get(at, e) && (e[1] == kLabelName || e[1] == kLabelNameToo)) put(at, part->name);
            }
    }
    return true;
}
void open(const Vehicle& car) {
    if (g_on) return;
    // motorcycles have a menu of their own, and the stand-ins are their parts
    const bool bike = game::nativeOk(kIsBike) && vh::invoke<BOOL>(kIsBike, game::modelOf(car)) != 0;
    if (bike) return util::log("armour tab: not for a motorcycle");
    g_car = car;
    g_fits.clear();
    int hooked = 0;
    for (const Hook& h : kHooks) hooked += nhook::attach(h.rva, h.stub, h.game);
    const bool names = wardrobe::uiTexts(), t = names && hooked == int(std::size(kHooks)) && addTab();
    util::log("armour tab: %d of %d answers, names %d, tab %d", hooked, int(std::size(kHooks)), names, t);
    g_on = t;
    if (!t) unhook();
}
void close() {
    if (!g_on) return;
    g_on = false;
    takeTab();
    unhook();
}
void tick() {
    if (g_fits.empty()) return;
    std::vector<uint32_t> fits;
    fits.swap(g_fits);
    if (!game::exists(g_car)) return;
    static const auto add = reinterpret_cast<BOOL (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ViceHook.dll"), "addVehiclePart")));
    for (const uint32_t item : fits) {
        const Part* part = partOf(item);
        const int64_t in = part ? vshop::readSlot(g_car, part->slot) : 0;
        const bool there = part && (in == int64_t(item) || (g_on && in == int64_t(part->stand)));
        const BOOL ok = there ? TRUE : add ? add(g_car, item) : FALSE;
        util::log("armour tab: fit %08X: %s", item, there ? "by the game" : ok ? "by ViceHook" : "FAILED");
    }
}
}  // namespace modshopArmour
#else
namespace modshopArmour {
bool partsFor(void*, void (*)(void*)) { return false; }
bool texts(void*, void (*)(void*)) { return false; }
void open(const Vehicle&) {}
void close() {}
void tick() {}
}  // namespace modshopArmour
#endif
