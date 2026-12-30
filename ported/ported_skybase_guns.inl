// The skybase: what the weapon counter sells. Included by ported_skybase_shop.inl. Every weapon, unique variant, ready-made kit of the game, part and finish,
// and bundles of them. A gun that would be in the way goes into the locker first, and so does what of a bundle you can't carry.
int g_gunPage = -1, g_gunList = -1, g_gunOne = -1, g_wearPage = -1, g_wearList = -1, g_spot = 0;  // spot: 1 the rack, 2 weapons, 3 clothes, 4 the locker, 5 the ammo
struct Offer { uint32_t w = 0; std::string kit, name; };
struct Bundle { std::string name, line; std::vector<Offer> all; };
struct GunSec { std::string name; int kind = 0; int cat = 0; };  // kind: 0 a category, 1 unique variants, 2 bundles, 3 what was searched for
int g_gunTab = 0;
uint32_t g_gun = 0;
std::string g_gunFind;
bool g_buying = false;

const stock::CatWeapon* gunRow(uint32_t w) { for (const stock::CatWeapon& c : stock::kCatalog) if (c.hash == w) return &c; return nullptr; }
const stock::WmWeapon* modRow(uint32_t w) { for (const stock::WmWeapon& g : stock::kWmWeapons) if (g.weapon == w) return &g; return nullptr; }
std::string gunName(uint32_t w) { const std::string s = weapons::label(w); const stock::CatWeapon* c = gunRow(w); return !s.empty() ? s : c ? c->name : util::fmt("%08X", w); }
bool sold(const stock::CatWeapon& c) { return std::strncmp(c.name, "Unarmed", 7) != 0 && weapons::valid(c.hash); }  // the twelve empty hands are no weapons
std::string kitLine(uint32_t w, const std::string& kit) {
    wmods::Kit k;
    if (kit.empty() || !wmods::decodeKit(kit, &k)) return "As it comes";
    const stock::CatVariant* v = k.base ? variantOf(k.base) : nullptr;
    const std::string s = wmods::customizable(w) ? wmods::kitText(k) : std::string();
    return v ? std::string(v->name) + (k.slots.empty() ? "" : ", " + s) : s.empty() ? "As it comes" : util::upper(s.substr(0, 1)) + s.substr(1);
}
std::string free_() { return i18n::tr("Free"); }
// the lists of a slot: its own parts, or a palette
struct Choice { uint32_t part; std::string name; };
std::vector<Choice> choicesIn(const stock::WmSlot& s) {
    std::vector<Choice> v;
    if (s.finish || s.palette >= 0) v.push_back({0, "As It Comes"});
    if (s.palette >= 0) { const stock::WmPalette& p = stock::kWmPalettes[s.palette]; for (int i = 0; i < p.count; ++i) { const stock::WmFinish& f = stock::kWmFinishes[p.first + i]; v.push_back({f.hash, *f.name ? f.name : util::fmt("Color %d", i + 1)}); } }
    else for (int i = 0; i < s.count; ++i) { const stock::WmPart& x = stock::kWmParts[s.first + i]; v.push_back({x.hash, *x.name ? x.name : util::fmt("Option %d", i + 1)}); }
    return v;
}
std::string slotName(const stock::WmSlot& s) {
    const std::string k = stock::kWmKinds[s.kind];
    const size_t bar = k.find('|');
    const std::string a = k.substr(0, bar), b = k.substr(bar + 1);
    return a == "Parts" || a == "Weapon Finishes" ? b : a + " " + b;
}
std::string buildKit(const stock::WmWeapon& g, const stock::WmBuild& b, std::string* name) {  // the whole gun: what the build has, the rest as it comes
    wmods::Kit k;
    k.weapon = g.weapon, k.base = g.basePart;
    int finishes = 0, parts = 0;
    for (int i = 0; i < g.count; ++i) {
        const stock::WmSlot& s = stock::kWmSlots[g.first + i];
        uint32_t is = 0;
        if (!s.finish && s.palette < 0) for (int j = 0; j < s.count; ++j) if (stock::kWmParts[s.first + j].flags & 1) is = stock::kWmParts[s.first + j].hash;
        for (int j = 0; j < b.count; ++j) if (const stock::WmBuildSlot& x = stock::kWmBuildSlots[b.first + j]; x.slot == s.slot) {
            is = x.part;
            if (s.finish || s.palette >= 0) { ++finishes; continue; }
            for (const Choice& c : choicesIn(s)) if (c.part == is && ++parts <= 3) *name += (name->empty() ? "" : ", ") + c.name;
        }
        k.slots.push_back({s.slot, is});
    }
    if (parts > 3) *name += util::fmt(" + %d more", parts - 3);
    if (finishes) *name += util::fmt("%s%d finish%s", name->empty() ? "" : ", ", finishes, finishes == 1 ? "" : "es");
    return wmods::encodeKit(k);
}
const std::vector<Bundle>& bundles() {  // the game has no bundles by name: guns of one series, of one shop, the menu's own sets, and whole shelves
    static std::vector<Bundle> v;
    static bool s_ready = false;
    if (s_ready) return v;
    v.clear(), s_ready = game::exists(game::me());  // before that no weapon counts as one
    const auto variant = [](const stock::CatVariant& x) { return Offer{x.base, plainKit(x.base, x.mod), x.name}; };
    const auto close_ = [](Bundle b) {
        if (b.all.size() < 2) return;
        if (b.line.empty()) for (const Offer& w : b.all) b.line += (b.line.empty() ? "" : ", ") + w.name;
        v.push_back(std::move(b));
    };
    const std::vector<std::pair<const char*, std::vector<uint32_t>>> kSets = {
        {"Assault Set", {0x5DD5E66Du, 0x298D4E30u, 0x5875B5DCu, 0xA96D4140u, 0x4969611Cu, 0xC24E18BFu}}, {"Close Quarters Set", {0x2E40179Cu, 0x9B877501u, 0x5875B5DCu, 0xED6E6008u, 0x517AB3F0u}},
        {"Marksman Set", {0xF6F083A9u, 0xACBF3E81u, 0x5875B5DCu, 0xA96D4140u, 0x6B992EEEu, 0x82ACE2D4u}}, {"Heavy Set", {0xD1882243u, 0x1FEF3CBDu, 0x5875B5DCu, 0x40C2BFB8u, 0x027DF103u, 0x25EAE03Cu}}};
    for (const auto& [name, guns] : kSets) { Bundle b; b.name = name; for (const uint32_t w : guns) b.all.push_back({w, "", gunName(w)}); close_(b); }
    std::map<std::string, Bundle> series, shops;
    for (const stock::CatVariant& x : stock::kVariants) {
        const stock::CatWeapon* c = gunRow(x.base);
        std::vector<std::string> n = util::split(x.name, ' '), gun = util::split(c ? c->name : "", ' ');
        std::string own = n[0];
        if (own.size() < 3 || own.compare(own.size() - 2, 2, "'s") != 0) {  // the name less the gun's own words
            while (n.size() > 1 && std::find(gun.begin(), gun.end(), n.back()) != gun.end()) n.pop_back();
            own.clear();
            for (const std::string& s : n) if (s != "H&L") own += (own.empty() ? "" : " ") + s;
        }
        series[own].all.push_back(variant(x));
        if (*x.shop) shops[x.shop].all.push_back(variant(x));
    }
    for (auto& [name, b] : series) b.name = name + " Bundle", close_(b);
    for (auto& [name, b] : shops) if (!series.count(name) || series[name].all.size() < 2) b.name = name + " Shop Bundle", close_(b);
    for (int k = 0; k < 14; ++k) { Bundle b; b.name = std::string("All ") + stock::kCatNames[k], b.line = "One of each."; for (const stock::CatWeapon& c : stock::kCatalog) if (c.cat == k && k != 10 && sold(c)) b.all.push_back({c.hash, "", c.name}); close_(b); }
    Bundle all;
    all.name = "Every Unique Variant", all.line = "All of them, each with its own look.";
    for (const stock::CatVariant& x : stock::kVariants) if (weapons::valid(x.base)) all.all.push_back(variant(x));
    close_(all);
    return v;
}
const std::vector<GunSec>& gunSecs() {
    static std::vector<GunSec> v;
    static bool s_ready = false;
    if (s_ready) return v;
    s_ready = game::exists(game::me());
    v = {{"Bundles", 2, 0}, {"Unique Variants", 1, 0}};
    for (int k = 0; k < int(std::size(stock::kCatNames)); ++k) for (const stock::CatWeapon& c : stock::kCatalog) if (c.cat == k && sold(c)) { v.push_back({std::strstr(stock::kCatNames[k], "Hidden") ? "Never Used in the Game" : stock::kCatNames[k], 0, k}); break; }
    v.push_back({"Search", 3, 0});
    return v;
}
void buyJob(const std::string& name, std::function<std::string()> fn) {
    if (std::exchange(g_buying, true)) return util::notify("One moment");
    if (!jobs::post(name.c_str(), [fn] { const std::string s = fn(); g_buying = false; util::notify("%s", s.c_str()); if (ui::isOpen() && ui::currentMenu() == g_gunOne) ui::refresh(); })) g_buying = false;
}
std::string buyOne(const Offer& x) {  // worker fiber
    std::string put, why;
    const bool ok = handOver(game::me(), x.w, x.kit, &put, &why);
    return x.name + (ok ? " is yours" : ": " + why) + (ok && !why.empty() ? ", but " + why : "");
}
struct Got { int hands = 0, locker = 0, no = 0; };
Got buyAll(const std::vector<Offer>& all) {  // worker fiber: what there is room for into your hands, the rest into the locker
    Got g;
    const Ped p = game::me();
    std::string put, why;
    lockerRead();
    std::vector<Offer> rest;
    for (const Offer& x : all) {
        const int kind = weapons::nocatKindOf(x.w);
        if (!weapons::valid(x.w)) ++g.no;
        else if (kind > 2 || (!onYou(p, x.w) && roomFor(p, x.w))) { if (handOver(p, x.w, x.kit, &put, &why)) ++g.hands; else ++g.no; }
        else rest.push_back(x);
    }
    const size_t before = g_locker.guns.size();
    for (const Offer& x : rest) { if (addGun(x.w, x.kit)) ++g.locker; else ++g.no; }
    if (!rest.empty() && !lockerWrite()) g_locker.guns.resize(std::min(before, g_locker.guns.size())), g.no += g.locker, g.locker = 0;
    return g;
}
void variantRow(ui::Menu& m, const stock::CatVariant& v) {
    if (!weapons::valid(v.base)) return;
    const std::string d = gunName(v.base) + ". " + (*v.desc ? v.desc : v.kind == 1 ? "From the story." : "Named for who carries it.");
    m.action(v.name, d, [x = Offer{v.base, plainKit(v.base, v.mod), v.name}] { buyJob(x.name, [x] { return buyOne(x); }); }).val(free_).thing("weapon_variant", util::fmt("%08X", v.mod));
}
void gunLink(ui::Menu& m, const stock::CatWeapon& c) {
    int variants = 0, kits = 0;
    for (const stock::CatVariant& v : stock::kVariants) variants += v.base == c.hash;
    const stock::WmWeapon* g = modRow(c.hash);
    if (g) for (const stock::WmBuild& b : stock::kWmBuilds) kits += &stock::kWmWeapons[b.weapon] == g;
    std::string d = *c.cls ? std::string(c.cls) + (*c.maker ? std::string(" by ") + c.maker : "") + ". " : "";
    if (variants) d += util::fmt("%d unique variant%s. ", variants, variants == 1 ? "" : "s");
    if (kits) d += util::fmt("%d ready-made kit%s. ", kits, kits == 1 ? "" : "s");
    if (g) d += "Parts and finishes.";
    m.link(gunName(c.hash), g_gunOne, d, [w = c.hash] { g_gun = w; }).val(free_).thing("weapon", util::fmt("%08X", c.hash));
}
bool found(const std::string& name, const std::string& words) {  // every word of it
    const std::string l = util::lower(name);
    for (const std::string& w : util::split(util::lower(words), ' ')) if (!w.empty() && l.find(w) == std::string::npos) return false;
    return true;
}
void gunRows(ui::Menu& m) {
    const std::vector<GunSec>& secs = gunSecs();
    g_gunTab = std::clamp(g_gunTab, 0, int(secs.size()) - 1);
    const GunSec& s = secs[size_t(g_gunTab)];
    std::vector<std::string> names;
    for (const GunSec& x : secs) names.push_back(x.name);
    m.list("Section", &g_gunTab, std::move(names), tabHint(), [] { ui::refresh(); }).noSave();
    if (s.kind == 2) for (const Bundle& b : bundles()) m.action(b.name, b.line + " What you can't carry goes into the locker.", [&b] {
        buyJob(b.name, [&b] { const Got g = buyAll(b.all); return util::fmt("%s: %d with you, %d in the locker", b.name.c_str(), g.hands, g.locker) + (g.no ? util::fmt(", %d not given", g.no) : ""); });
    }).val([n = b.all.size()] { return util::fmt("%zu, ", n) + free_(); });
    else if (s.kind == 1) for (const stock::CatVariant& v : stock::kVariants) variantRow(m, v);
    else if (s.kind == 0) { for (const stock::CatWeapon& c : stock::kCatalog) if (c.cat == s.cat && sold(c)) gunLink(m, c); }
    else {
        m.action("Search", "A name, or part of one.", [] { ui::textInput("Find a weapon:", g_gunFind, [](const std::string& t) { g_gunFind = util::trim(t); ui::refresh(); }); }).val([] { return g_gunFind; });
        if (g_gunFind.empty()) return;
        for (const stock::CatWeapon& c : stock::kCatalog) if (sold(c) && found(gunName(c.hash) + " " + c.maker + " " + c.cls, g_gunFind)) gunLink(m, c);
        for (const stock::CatVariant& v : stock::kVariants) if (found(v.name, g_gunFind)) variantRow(m, v);
    }
}
void oneGun(ui::Menu& m) {  // all there is for one gun
    if (!g_gun) for (const stock::CatWeapon& c : stock::kCatalog) if (sold(c)) { g_gun = c.hash; break; }
    const uint32_t w = g_gun;
    const std::string name = gunName(w);
    m.title = name;
    const stock::CatWeapon* c = gunRow(w);
    const stock::WmWeapon* g = modRow(w);
    m.action("Take It", c && *c->desc ? c->desc : "With full ammo.", [x = Offer{w, g ? plainKit(w, g->basePart) : "", name}] { buyJob(x.name, [x] { return buyOne(x); }); }).val(free_).thing("weapon", util::fmt("%08X", w));
    for (const stock::CatVariant& v : stock::kVariants) if (v.base == w) variantRow(m, v);
    if (!g) return;
    int n = 0;
    for (const stock::WmBuild& b : stock::kWmBuilds) {
        if (&stock::kWmWeapons[b.weapon] != g) continue;
        std::string is;
        const std::string kit = buildKit(*g, b, &is);
        const std::string label = util::fmt("Kit %d", ++n);
        m.action(label, is + ".", [x = Offer{w, kit, name + ", " + label}] { buyJob(x.name, [x] { return buyOne(x); }); }).val(free_);
    }
    static int s_at[64];
    wmods::Kit now;
    const bool mine = onYou(game::me(), w) && wmods::readKit(game::me(), w, &now);
    for (int i = 0; i < g->count && i < 64; ++i) {
        const stock::WmSlot& s = stock::kWmSlots[g->first + i];
        auto all = std::make_shared<std::vector<Choice>>(choicesIn(s));
        if (all->empty()) continue;
        s_at[i] = 0;
        std::vector<std::string> names;
        for (const Choice& x : *all) names.push_back(x.name);
        if (mine) for (const auto& [slot, part] : now.slots) if (slot == s.slot) for (size_t j = 0; j < all->size(); ++j) if ((*all)[j].part == part) s_at[i] = int(j);
        const std::string what = slotName(s);
        m.list(what, &s_at[i], std::move(names), util::fmt("%zu to choose from, free. Select fits it.", all->size())).onEnter([w, name, what, all, i, base = g->basePart, slot = s.slot] {
            const Choice x = (*all)[size_t(std::clamp(s_at[i], 0, int(all->size()) - 1))];
            wmods::Kit k;
            k.weapon = w, k.base = base, k.slots.push_back({slot, x.part});  // a unique variant has no slots: the plain gun comes back for it
            buyJob(name, [w, name, what, x, kit = wmods::encodeKit(k)] { return buyOne({w, kit, name + ", " + what + " " + x.name}); });
        }).noSave();
    }
}
void gunPages() {
    g_gunPage = ui::create("Weapon Shop", "nocat_skyguns"), g_gunList = ui::create("Weapon Shop", "nocat_skyguns_list"), g_gunOne = ui::create("Weapon", "nocat_skyguns_one");
    for (const int i : {g_gunPage, g_gunList, g_gunOne}) ui::get(i).remember = false, ui::get(i).noSearch = true;
    ui::get(g_gunList).rebuild = gunRows, ui::get(g_gunOne).rebuild = oneGun;
    ui::get(g_gunPage).rebuild = [](ui::Menu& m) {
        m.info("Price", "Nothing here costs anything, and your money is never touched.", free_);
        const std::vector<GunSec>& secs = gunSecs();
        for (int i = 0; i < int(secs.size()); ++i) {
            const GunSec& s = secs[size_t(i)];
            size_t n = s.kind == 2 ? bundles().size() : s.kind == 1 ? std::size(stock::kVariants) : 0;
            if (!s.kind) for (const stock::CatWeapon& c : stock::kCatalog) n += c.cat == s.cat && sold(c);
            m.link(s.name, g_gunList, s.kind == 2 ? "Several guns at once." : s.kind == 1 ? "Every named, shop and story gun, with its own look." : s.kind == 3 ? "Find a weapon by its name." : "Each with its variants, kits, parts and finishes.", [i] { g_gunTab = i; });
            if (n) m.val([n] { return util::fmt("%zu", n); });
        }
    };
}
