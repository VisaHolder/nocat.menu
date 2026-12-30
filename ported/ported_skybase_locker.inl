// The skybase: the storage locker and the ammo crate. Included by ported_skybase_shop.inl. The locker is a file of our own beside the menu's settings, with a
// copy of the one before it; the game's save, your trunk and the lockers at home are never written. A gun leaves you only after the file with it in has been
// read back from the disk, and leaves the file only once you carry it. One you took out is remembered until the next start of the game: did the game not
// save it with you, it is back in the locker.
struct Stored { uint32_t w = 0; char is = 'i'; int who = -1; std::string kit; };  // is: i in here, o taken out just now, r taken out before this start: to be looked at, b off you for a moment, to come back
struct Wear { int who = -1; std::string name, list; };
struct Locker { std::vector<Stored> guns; std::vector<Wear> wears; bool read = false; } g_locker;
constexpr size_t kLockerMost = 1000;
constexpr const char* kLockerHead = "nocat skybase locker 1";
std::wstring lockerPath() { return util::dataDir() + L"skybase_locker.ini"; }

template <class F> bool waitFor(double secs, F f) { for (const double end = util::now() + secs; util::now() < end; WAIT(0)) if (f()) return true; return f(); }  // worker fiber
bool onYou(const Ped& p, uint32_t w) { const std::vector<uint32_t> v = weapons::carriedList(p); return std::find(v.begin(), v.end(), w) != v.end(); }
std::string gunName(uint32_t w);
std::string kitLine(uint32_t w, const std::string& kit);
const char* session() {  // this run of the game: the menu loaded again within it is still the same one
    static const std::string s = [] { FILETIME a{}, b, c, d; GetProcessTimes(GetCurrentProcess(), &a, &b, &c, &d); return util::fmt("%lu-%08lX%08lX", GetCurrentProcessId(), a.dwHighDateTime, a.dwLowDateTime); }();
    return s.c_str();
}
std::string lockerText(const Locker& l) {
    std::string s = util::fmt("%s\nsession=%s\n", kLockerHead, session());
    for (const Stored& g : l.guns) s += util::fmt("gun=%c|%d|%08X|%s\n", g.is, g.who, g.w, g.kit.c_str());
    for (const Wear& w : l.wears) s += util::fmt("wear=%d|%s|%s\n", w.who, w.name.c_str(), w.list.c_str());
    return s + util::fmt("end=%zu\n", l.guns.size() + l.wears.size());  // a file cut short has none
}
bool onDisk(const std::wstring& path, std::string* text) {  // what is really there, not what is still to be written
    text->clear();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) text->append(b, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}
bool lockerParse(const std::string& text, Locker* l) {
    *l = Locker{};
    const std::vector<std::string> lines = util::split(text, '\n');
    if (lines.empty() || util::trim(lines[0]) != kLockerHead) return false;
    bool same = false, whole = false;
    for (const std::string& line : lines) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), val = util::trim(line.substr(eq + 1));
        const std::vector<std::string> v = util::split(val, '|');
        if (key == "session") same = val == session();
        else if (key == "gun" && v.size() >= 4 && !v[0].empty()) { Stored g; g.is = v[0][0] == 'o' && !same ? 'r' : v[0][0], g.who = atoi(v[1].c_str()), g.w = uint32_t(strtoul(v[2].c_str(), nullptr, 16)), g.kit = v[3]; if (g.w) l->guns.push_back(g); }
        else if (key == "wear" && v.size() >= 3) l->wears.push_back({atoi(v[0].c_str()), v[1], v[2]});
        else if (key == "end") whole = size_t(atoi(val.c_str())) == l->guns.size() + l->wears.size();
    }
    return whole;
}
void lockerRead() {
    if (g_locker.read) return;
    std::string text;
    Locker l;
    const std::wstring path = lockerPath();
    const bool there = onDisk(path, &text);
    if (!(there && lockerParse(text, &l))) {
        const bool copy = onDisk(path + L".bak", &text) && lockerParse(text, &l);
        if (there) CopyFileW(path.c_str(), (path + L".broken").c_str(), FALSE), util::log("skybase: the locker's file can't be read: %s", copy ? "the copy of it is used" : "it is kept as .broken, the locker starts empty");
        if (!copy) l = Locker{};
    }
    l.read = true;
    g_locker = l;
}
bool lockerWrite() {  // true: it is on the disk, read back and the same
    const std::wstring path = lockerPath();
    std::string was, is;
    Locker l;
    if (onDisk(path, &was) && lockerParse(was, &l)) CopyFileW(path.c_str(), (path + L".bak").c_str(), FALSE);  // only a whole one becomes the copy
    const std::string text = lockerText(g_locker);
    const bool ok = util::writeFile(path, text) && onDisk(path, &is) && is == text;
    if (!ok) util::log("skybase: the locker's file could not be written");
    return ok;
}
bool g_putting = false;  // guns are off you for a moment
void lockerSettle() {  // what was taken out before this start: with you, or back in here
    lockerRead();
    const int who = game::lead();
    if (who < 0 || g_putting) return;
    int back_ = 0;
    bool any = false;
    std::vector<Stored>& v = g_locker.guns;
    for (size_t i = 0; i < v.size();) {
        if ((v[i].is != 'r' && v[i].is != 'b') || v[i].who != who) { ++i; continue; }
        any = true;
        if (onYou(game::me(), v[i].w)) { v.erase(v.begin() + long(i)); continue; }
        v[i++].is = 'i', ++back_;
    }
    if (any) lockerWrite();
    if (back_) util::notify("%d gun%s you had taken out %s back in the locker: the game did not keep %s with you", back_, back_ == 1 ? "" : "s", back_ == 1 ? "is" : "are", back_ == 1 ? "it" : "them");
}
int storedCount() { int n = 0; for (const Stored& g : g_locker.guns) n += g.is == 'i'; return n; }

// ---- a gun and what is on it ----
const stock::CatVariant* variantOf(uint32_t mod) { for (const stock::CatVariant& v : stock::kVariants) if (v.mod == mod) return &v; return nullptr; }
bool hasVariant(const Ped& p, uint32_t w, uint32_t mod) {
    wmods::Gun g;
    if (!wmods::readGun(p, w, &g)) return false;
    for (const wmods::Part& x : g.parts) if (x.item == mod && x.fitted) return true;
    return false;
}
std::string plainKit(uint32_t w, uint32_t mod) { wmods::Kit k; k.weapon = w, k.base = mod; return wmods::encodeKit(k); }
uint32_t inHand(const Ped& p) { alignas(16) uint64_t h[2] = {}; vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, h, 0, FALSE); return uint32_t(h[0]); }  // GET_CURRENT_PED_WEAPON
// Every gun can be there twice: the one you carry and one of the same kind in the locker at home, and nothing in the records tells them apart (in game:
// slots 7A78C04D and 1D2757A5, neither marked). The ped itself says which one hangs on it.
bool carriedId(const Ped& p, uint32_t w, uint64_t id[2]) {
    constexpr uint64_t kAt = 0xA71ADD9A96D61DDEull;  // GET_PED_WEAPON_GUID_AT_ATTACH_POINT(ped, GUID*, point, bool): 0 the hand
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    if (inv == 0 || inv == -1 || !game::nativeOk(kAt)) return false;
    for (int point = 0; point < 16; ++point) {
        alignas(16) uint64_t g[4] = {};
        inv::PartRec r;
        if (!yes(vh::invoke<BOOL>(kAt, p, g, point, FALSE)) || !(g[0] | g[1]) || !inv::recOf(inv, g, &r) || r.item() != w) continue;
        id[0] = g[0], id[1] = g[1];
        return true;
    }
    return false;
}
void readMine(const Ped& p, uint32_t w) {  // worker fiber: into your hands once, so that the copy you carry is the one that is read
    wmods::Gun g;
    uint64_t id[2] = {};
    if (!wmods::readGun(p, w, &g) || g.copies < 2) return;
    if (carriedId(p, w, id) && id[0] == g.guid[0] && id[1] == g.guid[1]) return;
    weapons::equip(p, w);
    waitFor(1.0, [&] { return carriedId(p, w, id); });
}
bool kitNow(const Ped& p, uint32_t w, std::string* kit) {  // worker fiber. false: it can't be read, so it must not be put away
    kit->clear();
    readMine(p, w);
    if (wmods::customizable(w)) return !(*kit = weapons::nocatFitOf(p, w)).empty();
    wmods::Gun g;
    if (!wmods::readGun(p, w, &g)) return false;
    for (const wmods::Part& x : g.parts) if (x.fitted && weapons::isVariant(w, x.item)) *kit = plainKit(w, x.item);
    return true;
}
int dressGun(const Ped& p, uint32_t w, const std::string& kit) {  // worker fiber: how many parts the game did not take
    wmods::Kit k;
    if (kit.empty() || !wmods::decodeKit(kit, &k)) return 0;
    int no = wmods::customizable(w) ? weapons::nocatRefit(p, kit) : 0;
    const stock::CatVariant* v = k.base ? variantOf(k.base) : nullptr;
    if (v && v->base == w && !hasVariant(p, w, v->mod)) {
        if (wmods::fit(p, w, v->mod, v->slot).empty()) wmods::redraw(p, w);
        no += !waitFor(1.0, [&] { return hasVariant(p, w, v->mod); });
    }
    return no;
}
void fullFor(const Ped& p, uint32_t w) {
    ::ammo::topUp(p, w);
    const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w);
    int most = 0;
    if (!type) return;
    vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, p, &most, w);  // GET_MAX_AMMO
    if (most > 0) WEAPON::SET_PED_AMMO_BY_TYPE(p, type, most, 0);
}
int g_byId = 0;  // taking one gun off by its id: 1 it works here, below 0 how often it did nothing
bool offById(const Ped& p, uint32_t w) {  // worker fiber: the copy you carry, never one that lies at home
    if (g_byId <= -2) return false;
    for (int go = 0; go < 3 && onYou(p, w); ++go) {
        alignas(16) uint64_t id[4] = {};
        if (!carriedId(p, w, id)) { weapons::equip(p, w); if (!waitFor(1.0, [&] { return carriedId(p, w, id); })) { util::log("skybase: %08X: the ped does not say which copy it carries", w); break; } }
        if (go) WEAPON::SET_CURRENT_PED_WEAPON(p, 0x5595784Fu, TRUE, 0, FALSE, FALSE, 0), waitFor(1.0, [&] { return inHand(p) != w; });  // not while it is in your hands, then
        const int said = vh::invoke<int>(0x6E7EEB7AAE3C48EAull, p, id, 0x8F86DE4Fu);  // _REMOVE_WEAPON_FROM_PED_BY_GUID, with the game's own reason
        const bool gone_ = waitFor(1.2, [&] { return !onYou(p, w); });
        util::log("skybase: %08X: %016llX%016llX off by its id: answer %d, %s", w, (unsigned long long)id[0], (unsigned long long)id[1], said, gone_ ? "gone" : "still on you");
    }
    const bool ok = !onYou(p, w);
    if (ok) g_byId = 1; else if (g_byId < 1) --g_byId;
    return ok;
}
int comeBack(const Ped& p, const std::vector<Stored>& all, const std::vector<std::pair<uint32_t, int>>& rounds) {  // worker fiber: how many did not; those are in the locker
    int no = 0;
    for (const Stored& g : all) {
        if (!onYou(p, g.w)) weapons::nocatCarry(p, g.w);
        const bool on = onYou(p, g.w);
        if (on) dressGun(p, g.w, g.kit); else ++no;
        for (size_t i = 0; i < g_locker.guns.size(); ++i) {
            Stored& x = g_locker.guns[i];
            if (x.is != 'b' || x.w != g.w || x.who != g.who) continue;
            if (on) g_locker.guns.erase(g_locker.guns.begin() + long(i)); else x.is = 'i';
            break;
        }
    }
    for (const auto& [type, n] : rounds) if (WEAPON::GET_PED_AMMO_BY_TYPE(p, type) < n) WEAPON::SET_PED_AMMO_BY_TYPE(p, type, n, 0);
    lockerWrite();
    return no;
}
bool offByAll(const Ped& p, uint32_t w) {  // worker fiber, as Survival puts your guns away: all of its kind off, the others on again. Those are in the file first
    const int who = game::lead(), kind = weapons::nocatKindOf(w);
    const uint32_t held = inHand(p);
    std::vector<Stored> all;
    std::vector<std::pair<uint32_t, int>> rounds;
    for (const uint32_t x : weapons::carriedList(p)) {
        if (const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, x)) rounds.emplace_back(type, WEAPON::GET_PED_AMMO_BY_TYPE(p, type));
        if (x == w || weapons::nocatKindOf(x) > 2) continue;  // the other kinds too: the game can take one of them along
        Stored g;
        g.w = x, g.who = who, g.is = 'b';
        if (!kitNow(p, x, &g.kit)) return false;
        all.push_back(g);
    }
    g_putting = true;
    g_locker.guns.insert(g_locker.guns.end(), all.begin(), all.end());
    const bool written = lockerWrite();
    if (written) weapons::nocatClear(p, kind);
    const int no = comeBack(p, all, rounds);
    g_putting = false;
    if (held && held != w && onYou(p, held)) weapons::equip(p, held);
    if (no) util::notify("%d of your guns did not come back on: %s in the locker", no, no == 1 ? "it is" : "they are");
    util::log("skybase: %08X off with all of its kind: %s, %zu others, %d of them not back", w, onYou(p, w) ? "still on you" : "gone", all.size(), no);
    return !onYou(p, w);
}
bool offYou(const Ped& p, uint32_t w) { return !onYou(p, w) || offById(p, w) || offByAll(p, w); }  // worker fiber
bool storeGun(const Ped& p, uint32_t w, std::string* why) {  // worker fiber
    lockerRead();
    if (weapons::nocatKindOf(w) > 2) { *why = "only guns and melee weapons go in"; return false; }
    if (g_locker.guns.size() >= kLockerMost) { *why = "the locker is full"; return false; }
    Stored g;
    g.w = w, g.who = game::lead();
    if (g.who < 0) { *why = "only Jason and Lucia can use it"; return false; }
    if (!onYou(p, w)) { *why = "you don't carry it"; return false; }
    const uint32_t held = inHand(p);
    if (!kitNow(p, w, &g.kit)) { *why = "its parts can't be read, so it stays with you"; return false; }
    std::vector<Stored>& v = g_locker.guns;
    const auto undo_ = [&] { for (size_t i = v.size(); i-- > 0;) if (v[i].is == 'i' && v[i].w == g.w && v[i].kit == g.kit) { v.erase(v.begin() + long(i)); break; } lockerWrite(); };
    if (const auto it = std::find_if(v.begin(), v.end(), [&](const Stored& x) { return x.is == 'o' && x.w == w && x.who == g.who; }); it != v.end()) v.erase(it);  // the same one, back again
    v.push_back(g);
    if (!lockerWrite()) { undo_(); *why = "the locker's file can't be written, so it stays with you"; return false; }
    const bool off = offYou(p, w);
    if (held && held != w && held != inHand(p) && onYou(p, held)) weapons::equip(p, held);  // reading it can have put it in your hands
    if (off) return true;
    undo_();
    *why = "it would not come off you, so it stays";
    return false;
}
constexpr int kRoom[] = {2, 2, 1};  // long guns, handguns, melee: what the game lets you carry
std::vector<uint32_t> ofKind(const Ped& p, int kind) { std::vector<uint32_t> v; for (const uint32_t w : weapons::carriedList(p)) if (weapons::nocatKindOf(w) == kind) v.push_back(w); return v; }
bool roomFor(const Ped& p, uint32_t w) { const int k = weapons::nocatKindOf(w); return k > 2 || onYou(p, w) || int(ofKind(p, k).size()) < kRoom[k]; }
bool makeRoom(const Ped& p, uint32_t w, std::string* put, std::string* why) {  // worker fiber: the one in the way goes into the locker, never away
    if (roomFor(p, w)) return true;
    const std::vector<uint32_t> v = ofKind(p, weapons::nocatKindOf(w));
    const uint32_t held = inHand(p);
    uint32_t out = v.front();
    for (const uint32_t x : v) if (x != held) { out = x; break; }
    if (!storeGun(p, out, why)) { *why = "no room, your " + gunName(out) + " would not come off"; return false; }
    if (!roomFor(p, w)) { *why = "no room for it"; return false; }
    *put = gunName(out);
    return true;
}
bool addGun(uint32_t w, const std::string& kit) { if (g_locker.guns.size() >= kLockerMost) return false; Stored g; g.w = w, g.kit = kit; g_locker.guns.push_back(g); return true; }  // from the shop straight into the locker; the caller writes
bool handOver(const Ped& p, uint32_t w, const std::string& kit, std::string* put, std::string* why) {  // worker fiber: in your hands, dressed, full
    if (!alive(p) || !(p == game::me())) { *why = "not now"; return false; }
    if (!weapons::valid(w)) { *why = "this game version does not have it"; return false; }
    if (!makeRoom(p, w, put, why)) return false;
    const bool gun = weapons::nocatKindOf(w) <= 2;
    if (!onYou(p, w)) {
        std::vector<Stored> had;
        for (const uint32_t x : weapons::carriedList(p)) if (weapons::nocatKindOf(x) <= 2) { Stored g; g.w = x, g.kit = weapons::nocatFitOf(p, x); had.push_back(g); }
        weapons::giveHand(p, w);
        bool lost = false;
        for (const Stored& g : had) if (!onYou(p, g.w) && !waitFor(0.5, [&] { return onYou(p, g.w); })) lost = addGun(g.w, g.kit) || lost, util::log("skybase: the game took %08X away for %08X: it is in the locker", g.w, w);
        if (lost) lockerWrite();
    }
    if (!waitFor(3.0, [&] { return onYou(p, w) || (!gun && weapons::nocatHas(w)); })) { *why = "the game did not give it"; return false; }
    const int no = dressGun(p, w, kit);
    fullFor(p, w);
    if (no) *why = no == 1 ? "one part of it didn't go on" : util::fmt("%d parts of it didn't go on", no);
    return true;
}
bool takeGun(const Ped& p, size_t i, std::string* put, std::string* why) {  // worker fiber
    if (i >= g_locker.guns.size() || g_locker.guns[i].is != 'i') { *why = "it is not in here"; return false; }
    const Stored g = g_locker.guns[i];
    const int who = game::lead();
    if (who < 0) { *why = "only Jason and Lucia can use it"; return false; }
    if (onYou(p, g.w)) { *why = "you carry one already: put that in first"; return false; }  // or its kit would go over yours
    if (!handOver(p, g.w, g.kit, put, why)) return false;
    for (Stored& x : g_locker.guns) if (x.is == 'i' && x.w == g.w && x.kit == g.kit) { x.is = 'o', x.who = who; break; }  // makeRoom may have moved it
    if (!lockerWrite()) util::log("skybase: %08X is with you and still in the locker's file", g.w);
    return true;
}

// ---- its page ----
int g_lockPage = -1, g_lockTab = 0;
bool g_lockBusy = false;
void lockerJob(const char* label, std::function<std::string()> fn) {
    if (std::exchange(g_lockBusy, true)) return util::notify("One moment");
    if (!jobs::post(label, [fn] { const std::string said = fn(); g_lockBusy = false; if (!said.empty()) util::notify("%s", said.c_str()); ui::refresh(); })) g_lockBusy = false;
}
std::string storeAll() {
    const Ped p = game::me();
    int in = 0;
    std::string no, why;
    for (const uint32_t w : weapons::carriedList(p)) if (weapons::nocatKindOf(w) <= 2) { if (storeGun(p, w, &why)) ++in; else no += (no.empty() ? ". " : ", ") + gunName(w) + ": " + why; }
    return util::fmt("%d gun%s in the locker", in, in == 1 ? "" : "s") + no;
}
std::string takeAll() {
    const Ped p = game::me();
    int out = 0;
    std::string why, put;
    for (size_t i = 0; i < g_locker.guns.size(); ++i) {
        const Stored g = g_locker.guns[i];
        if (g.is == 'i' && !onYou(p, g.w) && roomFor(p, g.w)) out += takeGun(p, i, &put, &why);
    }
    const int left = storedCount();
    return left ? util::fmt("%d taken. %d stay here: you can't carry more", out, left) : util::fmt("%d taken, the locker is empty", out);
}
void storeLook() {
    lockerRead();
    if (game::lead() < 0 || !wardrobe::isStoryCharacter(game::me())) return util::notify("Only Jason and Lucia can use it");
    ui::textInput("Name of this outfit:", util::fmt("Outfit %d", int(g_locker.wears.size()) + 1), [](const std::string& s) {
        Wear w;
        for (const char c : s) if (c != '|' && c != '\n' && c != '\r') w.name += c;
        w.name = util::trim(w.name), w.who = game::lead(), w.list = wardrobe::testStoryOutfit();  // as Save Current As writes it
        if (w.name.empty()) return;
        if (w.list.empty() || w.list.find_first_of("|\n") != std::string::npos) return util::notify("What you wear can't be read right now");
        g_locker.wears.push_back(w);
        if (!lockerWrite()) { g_locker.wears.pop_back(); return util::notify("The locker's file can't be written"); }
        util::notify("%s is in the locker. You keep wearing it", w.name.c_str());
        ui::refresh();
    });
}
void lockerRows(ui::Menu& m) {
    lockerSettle();
    const Ped p = game::me();
    static const std::vector<std::string> kTabs = {"In the Locker", "On You", "Outfits"};
    m.list("Section", &g_lockTab, kTabs, tabHint(), [] { ui::refresh(); }).noSave();
    if (game::lead() < 0) return void(m.info("Not for You", "Only Jason and Lucia can use the locker."));
    if (g_lockTab == 0) {
        m.action("Take Everything", "As much as you can carry. The rest stays here.", [] { lockerJob("Locker", takeAll); });
        for (size_t i = 0; i < g_locker.guns.size(); ++i) {
            const Stored& g = g_locker.guns[i];
            if (g.is != 'i') continue;
            m.action(gunName(g.w), kitLine(g.w, g.kit) + ". What is in its way goes in here instead.", [i, w = g.w] {
                 lockerJob("Locker", [i, w] {
                     if (i >= g_locker.guns.size() || g_locker.guns[i].w != w) return std::string("One moment");
                     std::string put, why;
                     const bool ok = takeGun(game::me(), i, &put, &why);
                     return gunName(w) + (ok ? " is with you" : ": " + why) + (ok && !why.empty() ? ", but " + why : "");
                 });
             }).thing("weapon", util::fmt("%08X", g.w));
        }
        if (!storedCount()) m.info("Empty", "Nothing is in here yet.");
    } else if (g_lockTab == 1) {
        m.action("Store Everything", "Every gun and melee weapon you carry, with all that is on it.", [] { lockerJob("Locker", storeAll); });
        for (const uint32_t w : weapons::carriedList(p)) {
            if (weapons::nocatKindOf(w) > 2) continue;
            m.action(gunName(w), "Into the locker, with all that is on it.", [w] { lockerJob("Locker", [w] { std::string why; return gunName(w) + (storeGun(game::me(), w, &why) ? " is in the locker" : ": " + why); }); }).thing("weapon", util::fmt("%08X", w));
        }
    } else {
        m.action("Store What You Wear", "The whole look, under a name of yours. You keep wearing it.", [] { storeLook(); });
        for (size_t i = 0; i < g_locker.wears.size(); ++i) {
            const Wear& w = g_locker.wears[i];
            if (w.who != game::lead()) continue;
            m.action(w.name, "Put it on. Right: throw it out.", [list = w.list] { wardrobe::testApplyStoryList(list); }).right([i, name = w.name] {
                if (i >= g_locker.wears.size() || g_locker.wears[i].name != name) return;
                const Wear was = g_locker.wears[i];
                g_locker.wears.erase(g_locker.wears.begin() + long(i));
                if (!lockerWrite()) g_locker.wears.insert(g_locker.wears.begin() + long(i), was), util::notify("The locker's file can't be written");
                ui::refresh();
            }, "Throw Out");
        }
    }
}

// ---- the ammo crate ----
bool g_filling = false;
struct Filled { int guns = 0, full = 0, kinds = 0; } g_filled;
void clack() {  // a magazine going in: made here, 0.3 s, quiet
    static const std::vector<uint8_t> wav = [] {
        constexpr uint32_t rate = 22050, n = rate * 3 / 10;
        std::vector<uint8_t> v(44 + n * 2);
        const auto put32 = [&](size_t at, uint32_t x) { memcpy(&v[at], &x, 4); };
        memcpy(&v[0], "RIFF", 4), put32(4, 36 + n * 2), memcpy(&v[8], "WAVEfmt ", 8), put32(16, 16), put32(20, 0x00010001u), put32(24, rate), put32(28, rate * 2), put32(32, 0x00100002u), memcpy(&v[36], "data", 4), put32(40, n * 2);
        uint32_t seed = 0x2F6E2B1u;
        float low = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const float t = float(i) / rate;
            float s = 0;
            for (const float at : {0.004f, 0.13f}) if (t >= at) {
                seed = seed * 1664525u + 1013904223u;
                low += 0.45f * (float(int32_t(seed)) / 2147483648.f - low);
                const float d = t - at;
                s += low * std::exp(-d * 85.f) + 0.45f * std::sin(6.2831853f * (at < 0.1f ? 1450.f : 980.f) * d) * std::exp(-d * 60.f);
            }
            const int16_t x = int16_t(std::clamp(s * 6500.f, -32000.f, 32000.f));
            memcpy(&v[44 + i * 2], &x, 2);
        }
        return v;
    }();
    PlaySoundA(reinterpret_cast<const char*>(wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}
void fillJob() {  // worker fiber: every gun with you first, then every kind of ammo there is
    const Ped p = game::me();
    Filled f;
    std::vector<uint32_t> done;
    const std::vector<uint32_t> mine = weapons::carriedList(p);
    const auto one = [&](uint32_t w, bool carried_) {
        const uint32_t type = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w);
        if (!type || std::find(done.begin(), done.end(), type) != done.end()) return;
        done.push_back(type);
        int most = 0;
        vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, p, &most, w);
        if (most <= 0) return;
        if (carried_) ::ammo::topUp(p, w);
        WEAPON::SET_PED_AMMO_BY_TYPE(p, type, most, 0);
        const bool full = WEAPON::GET_PED_AMMO_BY_TYPE(p, type) >= most;
        f.kinds += full;
        if (carried_) ++f.guns, f.full += full;
    };
    for (const uint32_t w : mine) one(w, true);
    int n = 0;
    for (const stock::CatWeapon& c : stock::kCatalog) {
        if (c.cat >= 10 || !weapons::valid(c.hash)) continue;  // what is thrown is the thing itself: only what you carry
        one(c.hash, false);
        if (++n % 10 == 0) WAIT(0);
    }
    g_filled = f, g_filling = false;
    util::log("skybase: the crate: %d of %d kinds with you full, %d kinds of ammo full in all", f.full, f.guns, f.kinds);
    util::notify(f.full == f.guns ? "All your ammo is full" : "Some ammo could not be filled");
}
void fillUp() {
    if (std::exchange(g_filling, true)) return;
    if (!jobs::post("Ammo crate", [] { fillJob(); })) { g_filling = false; return; }
    clack();
}
