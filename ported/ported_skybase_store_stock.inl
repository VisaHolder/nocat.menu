// What the game's store menus sell up in the skybase: everything. A menu reads its stock from the game's item database: a store there is a tree of pages with items.
// While our menu is open the tree of the store it asks for gets the pages and items that are missing (pointers to our own longer lists; the game's pointers are put
// back when it closes), and the game's question "does this store sell this item, is it unlocked" is answered with yes for what is in that tree. Nothing of this is
// in the save: only the item bought is. Included by ported_skybase_store.inl.
// The database is at *(game+0xABB8E50): stores at +0x10 (count +0x18), 0x28 bytes each: id, +8 pages, +0x10 count, +0x18 items, +0x20 count. A page has 0x38 bytes:
// name, kind, +0x18 pages, +0x20 count, +0x28 items, +0x30 count. An item has 0x18 bytes, the item first. (Read from game+3E9B500, 3E9BF10, 333A7E0.)
namespace stock {
#include "ported_skybase_store_extra.inl"
constexpr uint32_t kGunStore = 0x15812A9B, kMen = 0x584369CB, kWomen = 0xD1F7F979, kMenShop = 0x39C5D33F, kWomenShop = 0x9D28EA9C;  // the wardrobe's lists are the fullest and have groups
constexpr uint32_t kClothing = 0x44C6B5A1, kAccessories = 0x022D877B, kArmour = 0x26DC3B8F, kParachute = 0xB918A251;                   // names of pages
struct Record { uint32_t v[6]; };
struct Was { uintptr_t at; uint64_t list; uint16_t count; };
std::vector<Was> g_was;                      // the game's own lists
uintptr_t g_title = 0;                       // the page whose name we changed
uint32_t g_titleWas = 0;
std::unordered_set<uint32_t> g_ours;         // every item of the open store
std::deque<std::vector<uint64_t>> g_pages;   // ours stay for good: a script may still hold one
std::deque<std::vector<Record>> g_items;
int g_yes[4] = {};                           // how often each question was answered for the game
std::vector<uint64_t> pagesOf(uintptr_t list) {  // list: where the pointer is, the count behind it
    std::vector<uint64_t> v(read<uint16_t>(list + 8));
    const auto p = read<uintptr_t>(list);
    for (size_t i = 0; i < v.size(); ++i) v[i] = read<uint64_t>(p + 8 * i);
    return v;
}
std::vector<Record> itemsOf(uintptr_t page) {
    std::vector<Record> v(read<uint16_t>(page + 0x30));
    const auto p = read<uintptr_t>(page + 0x28);
    for (size_t i = 0; i < v.size(); ++i) v[i] = read<Record>(p + sizeof(Record) * i);
    return v;
}
bool put(uintptr_t at, const void* list, size_t count) {
    if (count > 0xFFFF) return false;
    g_was.push_back({at, read<uint64_t>(at), read<uint16_t>(at + 8)});
    const uint64_t p = uint64_t(uintptr_t(list));
    const uint16_t n = uint16_t(count);
    return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &p, 8, nullptr) && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at + 8), &n, 2, nullptr);
}
uintptr_t storeAt(uint32_t id) {
    const auto db = read<uintptr_t>(reinterpret_cast<uintptr_t>(getGameBase()) + 0xABB8E50);
    const auto list = db ? read<uintptr_t>(db + 0x10) : 0;
    const unsigned n = list ? read<uint16_t>(db + 0x18) : 0;
    for (unsigned i = 0; i < n && i < 256; ++i) if (read<uint32_t>(list + 0x28ull * i) == id) return list + 0x28ull * i;
    return 0;
}
template <class F> void walk(uintptr_t list, const F& f, int deep = 0) {  // every page below
    if (deep > 8) return;
    for (const uint64_t p : pagesOf(list)) if (p > 0x10000) f(uintptr_t(p)), walk(uintptr_t(p) + 0x18, f, deep + 1);
}
uintptr_t pageAt(uintptr_t store, uint32_t name) { uintptr_t r = 0; if (store) walk(store + 8, [&](uintptr_t p) { if (!r && read<uint32_t>(p) == name) r = p; }); return r; }
void (*g_game[4])(void*) = {};
constexpr uint32_t kAsk[4] = {0x3E8E090, 0x44CB930, 0x44CB870, 0x4C17EA0};  // D790C2F4B1F419C5 sold here, UNLOCK_IS_VISIBLE, UNLOCK_IS_UNLOCKED, 455AEFACDC8EA909 switched on
template <int K> void answer(void* ctx) {
    struct Ctx { uint64_t* args; uint64_t* ret; int32_t count; };
    auto* c = static_cast<Ctx*>(ctx);
    g_game[K](ctx);
    if (c && c->args && c->ret && c->count >= 1 && !(*c->ret & 0xFF) && g_ours.count(uint32_t(c->args[0]))) *c->ret = 1, ++g_yes[K];
}
void off() {
    for (const uint32_t at : kAsk) nhook::detach(at);
    if (g_title) WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(g_title), &g_titleWas, 4, nullptr);
    for (size_t i = g_was.size(); i-- > 0;) {
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(g_was[i].at + 8), &g_was[i].count, 2, nullptr);
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(g_was[i].at), &g_was[i].list, 8, nullptr);
    }
    if (!g_was.empty() || !g_ours.empty()) util::log("store: the game's own stock is back (%zu lists); said yes for it: sold here %d, seen %d, unlocked %d, on %d", g_was.size(), g_yes[0], g_yes[1], g_yes[2], g_yes[3]);
    g_was.clear(), g_ours.clear(), g_title = 0;
    for (int& n : g_yes) n = 0;
}
// What belongs to something people pay for outside the game (the Vintage Vice City Pack, the Ultimate Edition) is not ours to give away: it is in the list only while the game
// itself calls it visible and unlocked, the two questions its own shops ask (shared 14408). Without the edition it leaves the list and no question about it is answered. The game's own marks for it, as its item page reads them (shared+616E58, +617431).
// The tags of a set (an outfit); the game's own question for a tag knows only single items. The sets are at *(game+0xABB9AA8): +0x18 the list, +0x20 how many, 0x40 bytes each
// and in order: the set, +0x10 its tags, +0x18 how many; 8 bytes each, the tag and its kind. (Read from game+33397F0 and 3E9D090.)
std::vector<uint32_t> tagsOf(uint32_t set) {
    const auto db = read<uintptr_t>(reinterpret_cast<uintptr_t>(getGameBase()) + 0xABB9AA8), list = db ? read<uintptr_t>(db + 0x18) : 0;
    std::vector<uint32_t> v;
    size_t from = 0, to = list ? read<uint16_t>(db + 0x20) : 0;
    while (from < to) {
        const size_t i = (from + to) / 2;
        const uintptr_t r = list + 0x40 * i;
        const uint32_t id = read<uint32_t>(r);
        if (id < set) from = i + 1;
        else if (id > set) to = i;
        else {
            const auto at = read<uintptr_t>(r + 0x10);
            for (uint32_t k = 0, n = std::min<uint32_t>(read<uint16_t>(r + 0x18), 64u); at && k < n; ++k) v.push_back(read<uint32_t>(at + 8ull * k));
            break;
        }
    }
    return v;
}
constexpr uint32_t kExclusive = uint32_t(-494517443);  // of a set: the shop shows it as sold out, for whoever has not bought the edition
bool edition(uint32_t item) {  // marked as part of one
    static std::unordered_map<uint32_t, bool> s_known;
    if (const auto k = s_known.find(item); k != s_known.end()) return k->second;
    constexpr uint32_t kPaid[] = {1074518694u, 1390997703u, uint32_t(-899907592)};
    bool is = false;
    for (const uint32_t tag : kPaid) is = is || ITEMDATABASE::_ITEMDATABASE_DOES_ITEM_HAVE_TAG(item, tag, 0);
    if (!is && ITEMDATABASE::_ITEMDATABASE_IS_BUNDLE_VALID(item, 0))
        for (const uint32_t t : tagsOf(item)) is = is || t == kExclusive || std::find(std::begin(kPaid), std::end(kPaid), t) != std::end(kPaid);
    return s_known[item] = is;
}
bool paid(uint32_t item) { return edition(item) && !(UNLOCK::UNLOCK_IS_VISIBLE(item, 0) && UNLOCK::UNLOCK_IS_UNLOCKED(item, 0)); }  // and not yours. Asked anew each time, before our answers are on
// One outfit (67192814) has no name of the kind the list shows, only the same text of the two other kinds, so its row was blank. While the store is open its names are our own list
// with that text as the third kind; put back with the rest. The names are at the sets' database +0xD8, how many +0xE0, 0x30 bytes each and in order: the set, +0x10 its names,
// +0x18 how many; 0x18 bytes each: the kind, +8 the texts, +0x10 how many. (Read from game+3E9EAF0 and 1A87D70.)
struct Name { uint32_t kind, pad; uint64_t texts; uint64_t count; };
bool nameIt(uint32_t set) {
    constexpr uint32_t kListName = 0x73186832, kLongName = 0x1E32A1BB;
    static std::deque<std::vector<Name>> s_names;  // ours stay for good, as the lists
    const auto db = read<uintptr_t>(reinterpret_cast<uintptr_t>(getGameBase()) + 0xABB9AA8), list = db ? read<uintptr_t>(db + 0xD8) : 0;
    const size_t n = list ? read<uint16_t>(db + 0xE0) : 0;
    for (size_t i = 0; i < n; ++i) {
        const uintptr_t r = list + 0x30 * i;
        if (read<uint32_t>(r) != set) continue;
        const auto at = read<uintptr_t>(r + 0x10);
        const size_t had = read<uint16_t>(r + 0x18);
        if (!at || !had || had > 16) return false;
        std::vector<Name> v(had);
        for (size_t k = 0; k < had; ++k) v[k] = read<Name>(at + sizeof(Name) * k);
        const auto of = [&](uint32_t kind) { return std::find_if(v.begin(), v.end(), [&](const Name& x) { return x.kind == kind; }); };
        const auto from = of(kLongName);
        if (of(kListName) != v.end() || from == v.end() || !(from->count & 0xFFFF)) return false;  // it has one, or there is nothing to take
        Name mine = *from;
        mine.kind = kListName;
        v.push_back(mine);
        s_names.push_back(std::move(v));
        return put(r + 0x10, s_names.back().data(), s_names.back().size());
    }
    return false;
}
uint32_t on(bool wear, int sex, bool answers = true) {  // sex: 1 Jason, 2 Lucia. Which store to open; 0: the lists are not as they should be, nothing is changed
    off();
    const uint32_t id = !wear ? kGunStore : sex == 1 ? kMen : kWomen;
    const auto store = storeAt(id), shop = storeAt(sex == 1 ? kMenShop : kWomenShop);
    if (!store || read<uint16_t>(store + 0x10) != 1) return util::log("store: the stock %X is not there", id), 0;
    if (wear) {
        const auto group = pageAt(store, kAccessories), armour = pageAt(shop, kArmour), chute = pageAt(shop, kParachute);
        if (!group || !armour || !chute) return util::log("store: a page is missing (%d %d %d)", group != 0, armour != 0, chute != 0), 0;
        auto pages = pagesOf(group + 0x18);
        pages.insert(pages.begin(), {uint64_t(armour), uint64_t(chute)});
        g_pages.push_back(std::move(pages));
        put(group + 0x18, g_pages.back().data(), g_pages.back().size());
        const uintptr_t root = uintptr_t(pagesOf(store + 8)[0]);
        int added = 0, dropped = 0, sold = 0, yours = 0;
        walk(store + 8, [&](uintptr_t p) {
            const uint32_t name = read<uint32_t>(p);
            auto items = itemsOf(p);
            const size_t had = items.size();
            if (!had) return;
            items.erase(std::remove_if(items.begin(), items.end(), [&](const Record& r) {
                if (paid(r.v[0])) return ++sold, true;
                return std::find(std::begin(kDrop), std::end(kDrop), r.v[0]) != std::end(kDrop);
            }), items.end());
            dropped += int(had - items.size());
            const Record like = items.empty() ? Record{} : items[0];
            const size_t kept = items.size();
            for (const Extra& e : kExtra) if (e.sex == sex && e.page == name && kept && !paid(e.item)) { items.push_back(like); items.back().v[0] = e.item; ++added; }
            for (const Record& r : items) yours += edition(r.v[0]);
            if (items.size() == had && kept == had) return;
            g_items.push_back(std::move(items));
            put(p + 0x28, g_items.back().data(), g_items.back().size());
        });
        if (sex == 2 && !nameIt(0x67192814)) util::log("store: 67192814 stays without a name");
        g_title = root, g_titleWas = read<uint32_t>(root);
        WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(root), &kClothing, 4, nullptr);
        util::log("store: stock %X: %d items added, %d left out, %d of them from an edition that isn't yours; %d in it from one that is", id, added, dropped, sold, yours);
    }
    else {
        int added = 0, dropped = 0;
        walk(store + 8, [&](uintptr_t p) {
            const uint32_t name = read<uint32_t>(p);
            auto items = itemsOf(p);
            const size_t had = items.size();
            if (!had) return;
            const Record like = items[0];
            items.erase(std::remove_if(items.begin(), items.end(), [](const Record& r) { return paid(r.v[0]); }), items.end());
            dropped += int(had - items.size());
            const size_t kept = items.size();
            for (const Extra& e : kGunExtra) if (e.page == name && ITEMDATABASE::_ITEMDATABASE_IS_KEY_VALID(e.item, 0) && !paid(e.item)) { items.push_back(like); items.back().v[0] = e.item; ++added; }
            if (items.size() == had && kept == had) return;
            g_items.push_back(std::move(items));
            put(p + 0x28, g_items.back().data(), g_items.back().size());
        });
        util::log("store: stock %X: %d items added, %d left out from a paid edition or pack", id, added, dropped);
    }
    walk(store + 8, [&](uintptr_t p) { for (const Record& r : itemsOf(p)) if (!paid(r.v[0])) g_ours.insert(r.v[0]); });
    int hooks = 0;
    if (answers) hooks = nhook::attach(kAsk[0], answer<0>, &g_game[0]) + nhook::attach(kAsk[1], answer<1>, &g_game[1]) + nhook::attach(kAsk[2], answer<2>, &g_game[2]) + nhook::attach(kAsk[3], answer<3>, &g_game[3]);
    util::log("store: stock %X holds %zu items, %d of 4 questions answered", id, g_ours.size(), hooks);
    return id;
}
}  // namespace stock
