// The skybase: what the clothes counter sells. Included by ported_skybase_shop.inl. Every piece for the body you have now, by section. The one your selection rests on
// is tried on: on your look as it shows, nothing of it is kept. Select keeps it, as from the Wardrobe. Whatever else you do, your own look comes back.
struct Bit { uint32_t item = 0, pack = 0; std::string style; bool extra = false; uint16_t kit = 0xFFFF; };
struct Garment { std::string name; std::vector<Bit> bits; bool set = false; int at = 0; };  // set: all of its bits at once, else one of them
struct WearSec { const char* name; std::vector<int> cats; int theme = -1; bool story = false, sets = false, find = false; };
struct Shelf { bool built = false; std::vector<Garment> v; };
struct Info { uint32_t pack = 0; int cat = -1; };
int g_wearTab = 1, g_shelfFor = 0;  // 1 men's, 2 women's
std::vector<Shelf> g_shelf;
std::vector<Garment> g_found;
std::string g_wearFind;
std::vector<Garment*> g_wearRows;  // the page's rows: which piece each is, null for the others

const std::vector<WearSec>& wearSecs() {
    static const std::vector<WearSec> v = {
        {"Matching Sets", {}, -1, false, true}, {"Masks", {19}}, {"Hats", {17}}, {"Helmets", {18}}, {"Glasses", {20}}, {"T-Shirts & Tops", {0}}, {"Shirts", {1}}, {"Sweatshirts", {2}}, {"Hoodies", {3}},
        {"Jackets & Coats", {4}}, {"Vests", {5}}, {"Sports & Swim Tops", {6}}, {"Swimsuits & Bodysuits", {7}}, {"Dresses & Jumpsuits", {8}}, {"Coveralls & Onesies", {9, 29}}, {"Pants", {10}}, {"Shorts", {11}},
        {"Skirts", {12}}, {"Swim Bottoms", {13}}, {"Leggings", {14}}, {"Shoes", {15}}, {"Socks", {16}}, {"Gloves", {26}}, {"Necklaces", {22}}, {"Watches", {23}}, {"Bracelets", {24}}, {"Rings", {25}},
        {"Earrings & Piercings", {39}}, {"Grills", {40}}, {"Headphones", {21}}, {"Bags", {27}}, {"Body Armor", {28}}, {"Badges, Belts & Aprons", {30}}, {"Costumes", {}, 3}, {"Uniforms", {}, 4}, {"Police & Security", {}, 2},
        {"Tactical & Military", {}, 1}, {"From the Story", {}, -1, true}, {"Search", {}, -1, false, false, true}};
    return v;
}
const char* word(uint16_t i) { return i < std::size(stock::kStr) ? stock::kStr[i] : ""; }
bool leftOut(const std::string& name) {  // nothing here leaves you without clothes
    for (const char* s : {"Underwear", "Lingerie", "Pasties", "Towel", "Thong", "G-String", "Tanga", "Briefs", "Outfit Slot", "Saved Outfit"}) if (name.find(s) != std::string::npos) return true;
    return false;
}
uint64_t both(uint32_t item, uint32_t pack) { return uint64_t(item) << 32 | pack; }
struct Colours { int first = 0, count = 0; };
struct Index { std::map<uint32_t, Info> item; std::map<uint64_t, Colours> more; std::map<uint64_t, int> row; std::vector<uint64_t> blank; std::map<uint32_t, int> cat; } g_index;
void indexUp() {  // once, when a shop is opened first
    if (!g_index.item.empty()) return;
    for (int i = 0; i < int(std::size(stock::kItems)); ++i) g_index.cat[stock::kItems[i].id] = i, g_index.item[stock::kItems[i].id] = {0, stock::kItems[i].cat};
    for (int i = 0; i < int(std::size(stock::kExtras)); ++i) { const stock::ExtraItem& e = stock::kExtras[i]; if (e.kind == 3) continue; g_index.item.emplace(e.item, Info{e.pack, e.cat}), g_index.row.emplace(both(e.item, e.pack), i); }
    int at = 0;
    const auto more = [&](int n, int cat) { for (int k = 0; k < n; ++k, ++at) if (at < int(std::size(stock::kColours))) g_index.item.emplace(stock::kColours[at].item, Info{stock::kColours[at].pack, cat}); };
    for (const stock::ColourModel& m : stock::kColourModels) { const auto r = g_index.row.find(both(m.item, m.pack)); g_index.more[both(m.item, m.pack)] = {at, m.count}; more(m.count, r == g_index.row.end() ? -1 : stock::kExtras[r->second].cat); }
    for (const stock::NewPiece& n : stock::kNewPieces) more(n.count, n.cat);
    for (const stock::KitStyle& k : stock::kBlank) g_index.blank.push_back(both(k.item, k.pack));
    std::sort(g_index.blank.begin(), g_index.blank.end());
}
struct Filler {  // rows of one name become one piece with its styles
    std::vector<Garment>& v;
    std::map<std::string, size_t> at;
    Garment& of(const std::string& name) { const auto r = at.emplace(name, v.size()); if (r.second) v.emplace_back(), v.back().name = name; return v[r.first->second]; }
    void item(const stock::CatItem& c) {  // 30 has the bodies themselves
        const std::string n = word(c.name), s = word(c.variant);
        if (n.empty() || leftOut(n) || c.cat == 30 || (c.cat == 29 && ((c.flags & 8) || s.empty()))) return;
        Garment& p = of(n);
        for (const Bit& b : p.bits) if (b.item == c.id) return;
        p.bits.push_back({c.id, 0, s == "no name in the game" ? "" : s, false});
    }
    void extra(const stock::ExtraItem& e) {
        const std::string n = word(e.name), s = word(e.variant);
        if (e.kind == 3 || n.empty() || leftOut(n)) return;
        if (s.find("big body") != std::string::npos || s.find("old body") != std::string::npos) return;  // cut for others than the two
        Garment& p = of(n);
        const uint64_t id = both(e.item, e.pack);
        if (!std::binary_search(g_index.blank.begin(), g_index.blank.end(), id)) p.bits.push_back({e.item, e.pack, "", true});
        if (const auto m = g_index.more.find(id); m != g_index.more.end() && g_index.row[id] == int(&e - stock::kExtras))
            for (int k = 0; k < m->second.count && m->second.first + k < int(std::size(stock::kColours)); ++k) { const stock::ExtraColour& c = stock::kColours[m->second.first + k]; p.bits.push_back({c.item, c.pack, "", true, c.kit}); }
    }
};
int shape(int cat) { return cat <= 3 ? 1 : cat == 4 || cat == 5 ? 2 : cat == 6 ? 3 : cat >= 10 && cat <= 14 ? 4 : cat == 15 ? 5 : cat == 16 ? 6 : cat == 17 || cat == 18 ? 7 : cat == 19 ? 8 : cat == 26 ? 9 : 0; }
void setsFor(int sex, std::vector<Garment>* out) {  // pieces of one make in one colour, at least a top and something for the legs
    static const std::vector<std::string> kPlain = {"t-shirt", "shirt", "tee", "top", "tank", "jacket", "blazer", "coat", "pants", "shorts", "skirt", "trousers", "jeans", "joggers", "sweatpants", "track", "tracksuit", "hoodie", "sweatshirt", "sweater", "vest", "gilet", "suit", "leggings", "boots", "sneakers", "shoes", "loafers", "heels", "cap", "hat", "beanie", "visor", "helmet", "bandana", "mask", "socks", "gloves", "blouse", "crop", "cardigan", "bra", "bikini", "bottoms", "mini", "maxi", "midi", "swim", "wide", "straight", "cargo", "slim", "fit", "long", "sleeve", "short", "zip", "zipped", "up", "pullover", "half", "quarter", "button", "polo", "denim", "leather", "bomber", "trucker", "puffer", "windbreaker", "cropped", "fitted", "oversized", "baggy", "flared", "skinny", "high", "low", "tops", "slides", "sandals", "sports", "board", "jersey", "uniform", "sleeveless", "snapback"};
    std::map<std::pair<std::string, std::string>, std::map<int, const stock::CatItem*>> all;
    for (const stock::CatItem& c : stock::kItems) {
        const int k = shape(c.cat);
        const std::string n = word(c.name), s = word(c.variant);
        if (!k || c.cat > 30 || (c.gender && c.gender != sex) || s.empty() || s == "no name in the game" || leftOut(n)) continue;
        std::string make;
        for (const std::string& w : util::split(n, ' ')) if (!w.empty() && std::find(kPlain.begin(), kPlain.end(), util::lower(w)) == kPlain.end()) make += (make.empty() ? "" : " ") + w;
        if (!make.empty()) all[{make, s}].emplace(k, &c);
    }
    for (const auto& [key, pieces] : all) {
        if (!pieces.count(4) || !(pieces.count(1) || pieces.count(2) || pieces.count(3))) continue;
        Garment p;
        p.name = key.first + " Set, " + key.second, p.set = true;
        for (const auto& [k, c] : pieces) p.bits.push_back({c->id, 0, word(c->name), false});
        out->push_back(std::move(p));
    }
}
int sexNow() {
    const int lead = game::lead();
    return lead == 1 ? 1 : lead == 0 ? 2 : yes(PED::IS_PED_MALE(game::me())) ? 1 : 2;
}
std::vector<Garment>& shelf(int i) {  // built when it is looked at first, for the body you have now
    const int sex = sexNow();
    if (g_shelfFor != sex || g_shelf.size() != wearSecs().size()) g_shelfFor = sex, g_found.clear(), g_wearRows.clear(), g_shelf.assign(wearSecs().size(), {});
    Shelf& s = g_shelf[size_t(i)];
    if (std::exchange(s.built, true)) return s.v;
    indexUp();
    const WearSec& w = wearSecs()[size_t(i)];
    Filler f{s.v, {}};
    const auto fits = [&](int g) { return !g || g == sex; };
    for (const int cat : w.cats) {
        for (const stock::CatItem& c : stock::kItems) if (c.cat == cat && fits(c.gender)) f.item(c);
        for (const stock::ExtraItem& e : stock::kExtras) if (e.cat == cat && fits(e.gender)) f.extra(e);
        int at = 0;
        for (const stock::ColourModel& m : stock::kColourModels) at += m.count;
        for (const stock::NewPiece& n : stock::kNewPieces) {
            if (n.cat == cat && fits(n.gender) && !leftOut(n.name)) for (int k = 0; k < n.count && at + k < int(std::size(stock::kColours)); ++k) f.of(n.name).bits.push_back({stock::kColours[at + k].item, stock::kColours[at + k].pack, "", true, stock::kColours[at + k].kit});
            at += n.count;
        }
    }
    if (w.theme >= 0) for (const stock::ThemeItem& t : stock::kThemeItems) if (t.theme == w.theme) {
        if (!t.extra) { if (const auto c = g_index.cat.find(t.item); c != g_index.cat.end() && fits(stock::kItems[c->second].gender)) f.item(stock::kItems[c->second]); }
        else if (const auto r = g_index.row.find(both(t.item, t.pack)); r != g_index.row.end() && fits(stock::kExtras[r->second].gender)) f.extra(stock::kExtras[r->second]);
    }
    if (w.story) for (const stock::ExtraItem& e : stock::kExtras) if (e.kind == 1 && e.cat < 0 && fits(e.gender)) f.extra(e);
    if (w.sets) setsFor(sex, &s.v);
    s.v.erase(std::remove_if(s.v.begin(), s.v.end(), [](const Garment& p) { return p.bits.empty(); }), s.v.end());
    return s.v;
}
void search() {
    g_wearRows.clear(), g_found.clear();
    if (g_wearFind.empty()) return;
    for (int i = 0; i < int(wearSecs().size()); ++i) {
        if (wearSecs()[size_t(i)].theme >= 0 || wearSecs()[size_t(i)].find) continue;  // those are all in the other sections as well
        for (const Garment& p : shelf(i)) {
            if (g_found.size() >= 400) return;
            Garment q;
            q.name = p.name, q.set = p.set;
            if (p.set || found(p.name, g_wearFind)) q.bits = p.bits;
            else for (const Bit& b : p.bits) if (!b.style.empty() && found(p.name + " " + b.style, g_wearFind)) q.bits.push_back(b);  // only the colours asked for
            if (!q.bits.empty() && (!p.set || found(p.name, g_wearFind))) g_found.push_back(std::move(q));
        }
    }
}
// ---- trying on ----
struct Try { bool busy = false, on = false; Ped p; std::vector<metaped::Worn> old; std::string is, seen; double since = 0, from = 0; int left = 0; } g_try;  // is: what is tried on now
std::string idOf(const Garment& p) { const Bit& b = p.bits[size_t(std::clamp(p.at, 0, int(p.bits.size()) - 1))]; return p.set ? p.name : util::fmt("%08X.%08X", b.item, b.pack); }
std::vector<Bit> chosen(const Garment& p) { if (p.set) return p.bits; return {p.bits[size_t(std::clamp(p.at, 0, int(p.bits.size()) - 1))]}; }
bool wears(const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [&](const metaped::Worn& x) { return x.item == item; }); }
void styleJob(const Ped& p, const Bit& b) {  // worker fiber: a style in another of the game's packs, by its key; what it takes the place of goes
    for (const stock::KitPin& k : stock::kKitPins) if (k.item == b.item) { looks::pinKit(k.model); break; }
    if (b.kit != 0xFFFF && b.kit < std::size(stock::kColourKits)) looks::pinKit(stock::kColourKits[b.kit]);
    std::vector<metaped::Worn> on;
    int g = metaped::bodyGender(p);
    if (!metaped::worn(p, &on) || on.empty()) return;
    if (g < 0) g = g_shelfFor == 1;
    metaped::Worn x;
    x.item = b.item, x.pack = b.pack ? b.pack : 0x44E21C90u, x.keyAt = 0;
    x.key.lo = uint64_t(b.item) | uint64_t(x.pack) << 32, x.key.hi = uint32_t(g << 4 | 1) | 0x04u << 8 | 0x0Fu << 16 | 0xFFu << 24, x.key.gender = g;
    const auto cat = [](uint32_t item) { const auto r = g_index.item.find(item); return r == g_index.item.end() ? -1 : r->second.cat; };
    const int mine = cat(b.item);
    metaped::requestPiece(x.key);
    if (!waitFor(3.0, [&] { return metaped::pieceLoaded(x.key) == 1; })) return util::log("skybase: %08X in %08X did not load", b.item, b.pack);
    std::vector<metaped::Worn> want;
    for (const metaped::Worn& w : on) if (w.item != b.item && (mine < 0 || cat(w.item) != mine)) want.push_back(w);
    want.push_back(x);
    std::vector<metaped::Worn> left;
    wardrobe::wearExactly(p, want, "you", &left);
}
bool putOn(const Ped& p, const Bit& b) {  // onto the look that shows; posts a job
    if (!b.extra) { const size_t n = jobs::queued(); wardrobe::wearOn(p, b.item); return jobs::queued() > n; }
    const auto r = g_index.item.find(b.item);
    if (r != g_index.item.end() && r->second.pack == b.pack) { const size_t n = jobs::queued(); wardrobe::wearItem(p, b.item); return jobs::queued() > n; }
    return jobs::post("Trying on", [p, b] { styleJob(p, b); });
}
bool oldBack() { return jobs::post("Your own look", [] { std::vector<metaped::Worn> left; if (alive(g_try.p) && !g_try.old.empty()) wardrobe::wearExactly(g_try.p, g_try.old, "you", &left); g_try.left = int(left.size()), g_try.on = false, g_try.is.clear(); }); }
void tryEnd() { g_try.busy = false, util::g_nocatHush = false; }
bool tryBegin() {  // remembers what you wear, once
    if (g_try.busy || jobs::queued() || !alive(game::me())) return false;
    if (!(g_try.p == game::me())) g_try.old.clear(), g_try.on = false, g_try.p = game::me();
    if (!g_try.on) { g_try.old.clear(); if (!metaped::worn(g_try.p, &g_try.old) || g_try.old.empty()) return false; }
    g_try.busy = util::g_nocatHush = true, g_try.from = util::now();
    return true;
}
bool tryOn(const Garment& p) {
    const std::string id = idOf(p), name = p.name;
    if (!tryBegin()) return false;
    bool ok = !g_try.on || oldBack();
    for (const Bit& b : chosen(p)) ok = ok && putOn(g_try.p, b);
    if (!jobs::post("Trying on", [id, name] {
            std::vector<metaped::Worn> now;
            metaped::worn(g_try.p, &now);
            const bool shows = std::any_of(now.begin(), now.end(), [](const metaped::Worn& x) { return !wears(g_try.old, x.item); });
            g_try.on = true, g_try.is = id;
            tryEnd();
            if (!shows) util::toast("%s: it doesn't fit you, or you wear it already", name.c_str());
        })) tryEnd();
    return true;
}
void tryOff() { if (!g_try.on || !tryBegin()) return; if (!oldBack() || !jobs::post("Your own look", [] { tryEnd(); })) tryEnd(); }
void keepIt(const Garment& p) {  // select: yours, in the wardrobe
    const std::vector<Bit> bits = chosen(p);
    const std::string id = idOf(p), name = p.name;
    const bool same = g_try.on && g_try.is == id;
    if (!tryBegin()) return util::notify("One moment");
    bool ok = same || !g_try.on || oldBack();
    for (const Bit& b : bits) if (!b.extra) wardrobe::wearItem(g_try.p, b.item); else if (!same) ok = ok && putOn(g_try.p, b);
    if (!jobs::post("Yours", [bits, name] {
            std::vector<metaped::Worn> now;
            int there = 0;
            const auto count = [&] { there = 0; now.clear(); metaped::worn(g_try.p, &now); for (const Bit& b : bits) there += wears(now, b.item); return there == int(bits.size()); };
            waitFor(4.0, count);
            for (const double end = util::now() + 0.8; util::now() < end;) WAIT(0);
            count();
            const bool differs = std::any_of(now.begin(), now.end(), [](const metaped::Worn& x) { return !wears(g_try.old, x.item); });  // some go on by another item than their own
            g_try.on = false, g_try.is.clear();
            tryEnd();
            if (there == int(bits.size()) || (differs && bits[0].extra)) util::notify("%s: yours", name.c_str());
            else util::notify("%s: %d of %zu went on", name.c_str(), there, bits.size());
        })) tryEnd();
}
void tryTick(double now) {
    if (g_try.busy) { if (now - g_try.from > 60.0) tryEnd(); return; }
    if (!ui::isOpen() || ui::currentMenu() != g_wearList) { g_try.seen.clear(); if (g_try.on) tryOff(); return; }
    if (ui::textInputActive()) return;
    const int at = ui::selected();
    const Garment* p = at >= 0 && at < int(g_wearRows.size()) ? g_wearRows[size_t(at)] : nullptr;
    if (!p) return g_try.seen.clear();
    const std::string id = idOf(*p);
    if (id != g_try.seen) { g_try.seen = id, g_try.since = now; return; }
    if (g_try.since <= 0 || now - g_try.since < 0.45 || g_try.is == id) return;
    g_try.since = tryOn(*p) ? 0 : now;  // once: one that does not go on is not tried again and again
}
// ---- the pages ----
void pieceRows(ui::Menu& m, std::vector<Garment>& v) {
    for (Garment& p : v) {
        g_wearRows.resize(m.items.size(), nullptr), g_wearRows.push_back(&p);
        if (p.set || p.bits.size() < 2) {
            std::string d = p.set ? "" : p.bits[0].style;
            if (p.set) for (const Bit& b : p.bits) d += (d.empty() ? "" : ", ") + b.style;
            m.action(p.name, d + (d.empty() ? "" : ". ") + "Free. Select keeps it.", [&p] { keepIt(p); }).val(free_);
            continue;
        }
        std::vector<std::string> names;
        for (size_t i = 0; i < p.bits.size(); ++i) names.push_back(!p.bits[i].style.empty() ? p.bits[i].style : util::fmt("Style %zu", i + 1));
        m.list(p.name, &p.at, std::move(names), util::fmt("%zu to choose from, free. Select keeps it.", p.bits.size())).onEnter([&p] { keepIt(p); }).noSave();
    }
}
void wearRows(ui::Menu& m) {
    const std::vector<WearSec>& secs = wearSecs();
    g_wearTab = std::clamp(g_wearTab, 0, int(secs.size()) - 1);
    g_wearRows.clear();
    std::vector<std::string> names;
    for (const WearSec& s : secs) names.push_back(s.name);
    m.list("Section", &g_wearTab, std::move(names), tabHint(), [] { ui::refresh(); }).noSave();
    if (secs[size_t(g_wearTab)].find) {
        shelf(g_wearTab);  // another body: what was found is for the one before
        m.action("Search", "A name or a colour, or part of one.", [] { ui::textInput("Find a piece:", g_wearFind, [](const std::string& t) { g_wearFind = util::trim(t); search(); ui::refresh(); }); }).val([] { return g_wearFind; });
        return pieceRows(m, g_found);
    }
    std::vector<Garment>& v = shelf(g_wearTab);
    if (v.empty()) m.info("Nothing for You", "Only what fits the person you are now is shown.");
    pieceRows(m, v);
}
int pageBy(const char* title, const char* image) { for (int i = 0; i < ui::menuCount(); ++i) if (ui::get(i).title == title && ui::get(i).image == image) return i; return -1; }
void wearPages() {
    g_wearPage = ui::create("Clothes Shop", "nocat_skywear"), g_wearList = ui::create("Clothes Shop", "nocat_skywear_list");
    for (const int i : {g_wearPage, g_wearList}) ui::get(i).remember = false, ui::get(i).noSearch = true;
    ui::get(g_wearList).rebuild = wearRows;
    ui::get(g_wearPage).rebuild = [](ui::Menu& m) {
        m.info("Price", "Nothing here costs anything, and your money is never touched. Only what fits the person you are now is shown.", free_);
        for (int i = 0; i < int(wearSecs().size()); ++i) m.link(wearSecs()[size_t(i)].name, g_wearList, wearSecs()[size_t(i)].find ? "Find a piece by its name or colour." : "Rest on a piece to try it on. Select keeps it.", [i] { g_wearTab = i; });
        const int all = pageBy("Wardrobe", "wardrobe");
        if (all >= 0) ui::rebuildMenu(all);  // it notes whose clothes the page below is for
        if (!wardrobe::isStoryCharacter(game::me())) return;
        if (const int to = pageBy("Outfits", "wardrobe_outfits"); to >= 0) m.link("Your Outfits", to, "Save what you're wearing, or change into something you saved.");
        m.action("My Old Look Back", "Everything as it was when you came to this counter.", [] { lookBack(); });
    };
}
