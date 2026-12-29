// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
#include <random>
// nocat.menu's Mod Shop (included at the end of vehshop.cpp): the slots a mod shop would sell, nothing else. In a slot's page the part you stand on is
// on the car at once; select keeps it, going back without it puts the old one on again.
namespace vsaved { void nocatTop(ui::Menu& m); int nocatMenu(); void nocatLoadTick(double now); void nocatReadyTick(double now); void nocatKeepTick(double now); }
namespace nativeWardrobe { void modShopHere(); }  // native_wardrobe.cpp
namespace vshop {
namespace {
constexpr uint32_t kRims = 0x5FBD8E4Du, kTint = 0x8FA5BFC6u;  // the rims themselves (0x975AC445 is whole wheels: taking one off leaves none)
using Parts = std::vector<uint32_t>;
// Plate designs: DMVI, UnimpressivelyRural, 7dced12, MIT (licenses/ported/stance.txt): the slot and the 38 the game's own shop sells. Put on only when picked, never while
// scrolling, and one at a time: quick changes crashed the game there. It also found that a plate put on outside the game's shop came out too small, so
// the row stays off until stance_plates and a look at its picture say otherwise.
constexpr uint32_t kPlate = 0xA239AC32u;
constexpr double kPlateWait = 2.0;
bool g_plates = true;
constexpr uint32_t kPlateDesigns[] = {0xF6F10845u, 0x65BFE5E1u, 0x6FC679EEu, 0x2D08D0F8u, 0x403F7765u, 0x7A19EB1Du, 0x362A596Fu, 0x484CFDB4u, 0x51E510E0u, 0xB5873D43u,
                                      0x618C954Fu, 0x9349F8C9u, 0x189AEAF6u, 0x19692DE9u, 0x64C963BDu, 0x422647BDu, 0x5A687841u, 0x646B0C56u, 0x2E799837u, 0xD6EFCA98u,
                                      0xE8AE6E15u, 0xB3D70467u, 0x8BDD183Cu, 0x7420B620u, 0x17BE2B92u, 0x5F97D291u, 0x04D63CF1u, 0xBFDAE213u, 0x128EECD0u, 0x1AD504F5u,
                                      0x99064486u, 0x4CC9B4C5u, 0x1C4F25A0u, 0xC8035EE2u, 0x5FFA152Cu, 0x515EC512u, 0x10AC7437u, 0x42E5A5DDu};
int g_shop = -1, g_shelfPage = -1, g_pickPage = -1, g_moreShop = -1, g_shelfNo = 0;
// Everything on a car, and a car made to have exactly that again: ViceHook's part functions, which also take what the game's own fit refuses.
Parts partsOf(const Vehicle& v) { uint32_t b[700]; const int n = game::exists(v) ? ::getVehicleParts(v, b, 700) : 0; return n > 0 ? Parts(b, b + std::min(n, 700)) : Parts(); }
struct Fix { Vehicle v; Parts want; double at = 0; int tries = 0; };
Fix g_fix;
void exactly(const Vehicle& v, const Parts& want0) {
    if (want0.empty() || !game::exists(v)) return;
    // A tracker is the No Trackers switch's own business: taken off a second time while the game was still letting go of it, it took the game down.
    Parts want;
    for (uint32_t p : want0) if (!vtrackers::enabled() || !vtrackers::nocatIsTracker(p)) want.push_back(p);
    const Parts now = partsOf(v);
    if (want.size() * 2 < now.size()) { util::log("mod shop: %zu parts asked for on a car of %zu: not a whole car's list, nothing taken off", want.size(), now.size()); return; }
    for (uint32_t p : now) if (std::find(want.begin(), want.end(), p) == want.end() && !(vtrackers::enabled() && vtrackers::nocatIsTracker(p))) ::removeVehiclePart(v, p);
    const Parts left = partsOf(v);
    for (uint32_t p : want) if (std::find(left.begin(), left.end(), p) == left.end()) ::addVehiclePart(v, p);
    g_cur.at = 0;
    g_fix = {v, want, util::now() + 0.3, 0};
}
// Some parts that come off with another (a factory steering wheel set, an engine bay colour) don't go back on in one go: checked
// a moment later, and what is still missing goes on again by the game's own ways (nocatTick).
void fixTick(double now) {
    if (!g_fix.tries && g_fix.want.empty()) return;
    if (now < g_fix.at) return;
    if (!game::exists(g_fix.v) || g_fix.tries >= 3) { if (g_fix.tries >= 3) util::log("mod shop: %zu part(s) wouldn't go back on", g_fix.want.size()); g_fix = Fix{}; return; }
    const Parts now_ = partsOf(g_fix.v);
    Parts miss;
    for (uint32_t p : g_fix.want) if (std::find(now_.begin(), now_.end(), p) == now_.end()) miss.push_back(p);
    if (miss.empty()) { g_fix = Fix{}; return; }
    // ViceHook's add first: a factory part that only comes with its set (a steering wheel's own look) is one the game's own ways refuse
    for (uint32_t p : miss) if (!::addVehiclePart(g_fix.v, p) && !gameAdd(g_fix.v, p)) nativeFit(g_fix.v, p);
    g_fix.want = miss;
    ++g_fix.tries;
    g_fix.at = now + 0.3;
}
// How each car was before the shop touched it, and what was picked in the slots that are bundles of smaller parts (tires, tint: nothing to read back).
struct Before { Vehicle v; Parts parts; std::map<uint32_t, uint32_t> picked; };
std::vector<Before> g_before;
Before& beforeOf(const Vehicle& v) {
    for (Before& b : g_before) if (b.v == v) return b;
    if (g_before.size() >= 8) g_before.erase(g_before.begin());
    g_before.push_back({v, partsOf(v), {}});
    return g_before.back();
}
int64_t wornIn(const Vehicle& v, uint32_t slot) {
    const auto& p = beforeOf(v).picked;
    if (const auto it = p.find(slot); it != p.end()) return it->second;
    return readSlot(v, slot);
}
bool junk(const std::string& n) { return n.rfind("Paint ", 0) == 0 || n.find("Placement Instances") != std::string::npos || n.rfind("Factory Paint", 0) == 0 || n.rfind("Rim Colorway ", 0) == 0 || n.rfind("Interior Colorway ", 0) == 0; }
struct Shelf { const char* name; const char* desc; std::vector<uint32_t> slots; };
const std::vector<Shelf>& shelves() {
    static const std::vector<Shelf> k = {
        {"Paint", "Main and second colour, finish, pearl and wraps.", {0xFDB508CBu, 0x96853611u, 0x5A3D8325u, 0x1B060A0Cu, 0x805D8F10u, 0x46268FEEu, 0xD2D6ADDCu}},
        {"Wheels", "Over 500 rims, tires and their colours.", {kRims, 0xE3BFB1ACu, 0x90C4FF07u, 0x39D5E253u, 0xE2F7859Bu}},
        {"Body", "Bumpers, skirts, hood, spoiler, exhaust and more.", {0xE7A4B1F5u, 0x8D48FD33u, 0xA0E3AB7Fu, 0x659DA09Bu, 0xBC96A7E5u, 0xB55E9119u, 0x8CB81681u, 0xEF9F3DC2u, 0x87C4912Bu, 0x80116E55u, 0xF6A0EA1Cu, 0x7057084Cu, 0x661831ADu,
                                                                  0x1C9DD6FEu, 0x3F7F3587u, 0x63E56DDFu, 0x170C3D78u, kPlate}},
        {"Lights & Windows", "Headlights, tints and roof lights.", {0x1E614435u, 0x1EAD7C99u, 0x95786AEBu, 0x253270ABu, 0x439FDDACu, kTint}},
        {"Interior", "Seats, steering wheel, speakers and colours.", {0x7E462AECu, 0xF977AF0Du, 0x74D5E091u, 0x172FEB5Au, 0x216993EAu}},
        {"Performance", "Engine, brakes, gearbox and nitrous.", {0x1324C9DAu, 0xDA2AA669u, 0x3A25339Au, 0x03BC4FB4u, 0x473253EAu, 0x9C0E774Cu, 0xCF237743u}},
    };
    return k;
}
const char* shopName(uint32_t slot) {  // where the game's own word for it says nothing
    switch (slot) {
    case 0xFDB508CBu: return "Main Color";
    case 0x96853611u: return "Second Color";
    case kRims: return "Rims";
    case kTint: return "Window Tint";
    case 0x5A3D8325u: return "Pearl";
    case 0x1B060A0Cu: return "Finish";
    case 0x805D8F10u: return "Wraps";
    case 0x46268FEEu: return "Second Wrap";
    case 0xE3BFB1ACu: return "Rim Color";
    case 0x607F6345u: return "Rim Design";
    case 0x2709D15Cu: return "Stance";
    case 0xE2F7859Bu: return "Brake Calipers";
    case 0xDA2AA669u: return "Turbo & Intake";
    case 0xCF237743u: return "Nitrous";
    case 0x7E462AECu: return "Interior Color";
    case 0x170C3D78u: return "Mirrors";
    case kPlate: return "License Plate";
    default: return nullptr;
    }
}
std::string shopSlot(uint32_t slot) { const char* n = shopName(slot); return n ? i18n::tr(n) : slotName(slot); }
// data\shop_parts.txt (made from the game files): model|slot|item|label, what each part does on that car in a name, "-" for a part that
// changes nothing you can see or looks the same as another kept one; model "*": the same on every car. A car or part not in it: as before.
std::map<std::string, std::unordered_map<uint64_t, std::string>> g_shopLabels;
const std::string* shopLabel(uint32_t slot, uint32_t item) {
    static bool s_read = false;
    if (!s_read) {
        s_read = true;
        for (const std::string& l : util::readLines(util::dataDir() + L"shop_parts.txt")) {
            if (l.empty() || l[0] == '#') continue;
            const std::vector<std::string> p = util::split(l, '|');
            if (p.size() < 4) continue;
            g_shopLabels[p[0]][(uint64_t(strtoul(p[1].c_str(), nullptr, 16)) << 32) | strtoul(p[2].c_str(), nullptr, 16)] = p[3];
        }
        util::log("mod shop: shop_parts.txt: %zu models", g_shopLabels.size());
    }
    const uint64_t k = (uint64_t(slot) << 32) | item;
    const models::Model* m = models::find(models::VEHICLES, g_car.model);
    if (m) if (const auto c = g_shopLabels.find(util::lower(m->name)); c != g_shopLabels.end()) if (const auto it = c->second.find(k); it != c->second.end()) return &it->second;
    if (const auto c = g_shopLabels.find("*"); c != g_shopLabels.end()) if (const auto it = c->second.find(k); it != c->second.end()) return &it->second;
    return nullptr;
}
bool dropped(uint32_t slot, uint32_t item) { const std::string* l = shopLabel(slot, item); return l && *l == "-"; }
Parts kept(uint32_t slot) { Parts p = listed(slot); p.erase(std::remove_if(p.begin(), p.end(), [slot](uint32_t i) { return dropped(slot, i); }), p.end()); return p; }
std::string shopPart(uint32_t slot, uint32_t item, int* n) {  // as label(), in words: colours by their colour, no numbers of the game's own
    if (const std::string* l = shopLabel(slot, item); l && *l != "-") return *l;
    if (item == 0xEAB1EA41u) return i18n::tr("No Mirrors");  // the game's own "Mirror 3", 1 and 2 (Real Garages VI, licenses/ported/tune.txt)
    if (item == 0xBCBD9F97u) return i18n::tr("No Left Mirror");
    if (item == 0x92514AA7u) return i18n::tr("No Right Mirror");
    std::string s = label(slot, item, n);
    const int32_t c = colourOf(item);
    if (const size_t at = s.rfind(" #"); at != std::string::npos && s.size() - at == 8) s.resize(at);
    if (c >= 0 && junk(s)) s = colourWords((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
    if (const size_t at = s.rfind(" (factory)"); at != std::string::npos) s.resize(at);
    for (const char* t : {"~case_lower~", "~case_end~"}) for (size_t at; (at = s.find(t)) != std::string::npos;) s.erase(at, strlen(t));
    if (s.rfind("Sizing: ", 0) == 0) s = s.substr(8);
    if (s.rfind("Engine Tune", 0) == 0) s = n ? util::fmt("%s %d", shopSlot(slot).c_str(), ++*n) : i18n::tr("Upgraded");  // the game's own file names
    if (s.rfind(slotName(slot) + " ", 0) == 0) s = shopSlot(slot) + s.substr(slotName(slot).size());
    return s;
}
Parts offered(uint32_t slot) {  // only what has a name where the rest is the game's own plumbing
    if (slot == kPlate) return g_plates ? Parts(std::begin(kPlateDesigns), std::end(kPlateDesigns)) : Parts();
    Parts p = kept(slot);
    if (slot == kTint || slot == 0x1B060A0Cu || slot == 0xD2D6ADDCu || slot == 0x90C4FF07u || slot == kRims || slot == 0x39D5E253u)
        p.erase(std::remove_if(p.begin(), p.end(), [](uint32_t i) { const std::string n = partName(i); return !named(i) || n.rfind("Factory Window", 0) == 0 || n.rfind("Paint Type", 0) == 0 || n.rfind("Race Prep", 0) == 0; }), p.end());
    if (slot == kRims) std::stable_sort(p.begin(), p.end(), [](uint32_t a, uint32_t b) { return partName(a) < partName(b); });
    return p;
}
// Parts that change nothing on a car: the ones it already came with (its "Stock" row is that look), and any that, tried on,
// changed nothing on this model (found as you scroll: from then on left off its pages). So no row does nothing.
std::map<uint64_t, std::set<uint32_t>> g_dead;
bool g_checking = false;
bool dead(uint32_t item) {
    if (const auto it = g_dead.find(g_car.model); it != g_dead.end() && it->second.count(item)) return true;
    if (!game::exists(g_car.v)) return false;
    const Parts& first = beforeOf(g_car.v).parts;
    return std::find(first.begin(), first.end(), item) != first.end();
}
Parts live(uint32_t slot) { Parts p = offered(slot); p.erase(std::remove_if(p.begin(), p.end(), dead), p.end()); return p; }
size_t choices(uint32_t slot) { return live(slot).size(); }
// A page's rows in order, with the names shown both there and on the shelf: the game's numbered file names ("Livery 250",
// "Seat 1", "Modshop Styling Dependant 82") become the page's own word, numbered 1, 2, 3 in the order they're shown.
std::string baseOf(const std::string& s, int* num) {
    size_t b = s.size();
    while (b && isdigit(uint8_t(s[b - 1]))) --b;
    if (b == s.size() || b < 2 || s[b - 1] != ' ') { *num = -1; return s; }
    *num = atoi(s.c_str() + b);
    return s.substr(0, b - 1);
}
bool generic(uint32_t slot, const std::string& base) {
    auto key = [](std::string x) { x = util::lower(x); if (x.size() > 1 && x.back() == 's') x.pop_back(); return x; };
    const std::string b = key(base);
    if (b == key(shopSlot(slot)) || b == key(slotName(slot))) return true;
    for (const char* j : {"livery", "wrap", "modshop styling dependant", "rim colorway", "rim color", "seat", "speaker", "badge", "bodywork", "tail light tint", "exterior colormatch neon",
                          "lights rim", "second wrap", "livery layer 2", "rim motorbike bicycle", "rim motorbike tricycle", "weight", "engine", "brake", "front bumper", "rear bumper", "hood", "trunk", "headlight tint", "roof light"})
        if (b == j) return true;
    return false;
}
std::vector<std::pair<uint32_t, std::string>> pageRows(uint32_t slot) {
    std::vector<uint32_t> items = live(slot);
    bool colours = !items.empty();
    for (uint32_t it : items) colours = colours && colourOf(it) >= 0;
    std::vector<std::pair<uint32_t, std::string>> out;
    int n = 0;
    if (colours) {  // by colour: greys first, then around the wheel, dark to light
        auto key = [](uint32_t it) {
            const int32_t c = colourOf(it);
            const float r = float((c >> 16) & 255) / 255.f, g = float((c >> 8) & 255) / 255.f, b = float(c & 255) / 255.f, hi = std::max(r, std::max(g, b)), lo = std::min(r, std::min(g, b)), d = hi - lo;
            float h = d < 0.07f ? -1.f : hi == r ? std::fmod((g - b) / d + 6.f, 6.f) : hi == g ? (b - r) / d + 2.f : (r - g) / d + 4.f;
            return std::make_pair(h < 0.f ? -1 : int(h * 2.f), hi + lo);
        };
        std::stable_sort(items.begin(), items.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
        for (uint32_t it : items) out.push_back({it, shopPart(slot, it, &n)});
    } else {
        std::vector<std::pair<uint32_t, std::string>> named, numbered;
        std::vector<std::pair<std::pair<int, int>, uint32_t>> order;  // numbered ones: by the game's number
        for (uint32_t it : items) {
            const std::string s = shopPart(slot, it, &n);
            int num = -1;
            const std::string base = baseOf(s, &num);
            if (num >= 0 && generic(slot, base)) order.push_back({{num, int(order.size())}, it});
            else named.push_back({it, s});
        }
        std::stable_sort(order.begin(), order.end());
        int k = 0;
        for (const auto& o : order) numbered.push_back({o.second, util::fmt("%s %d", shopSlot(slot).c_str(), ++k)});
        const bool namedFirst = named.size() >= numbered.size() || items.size() > 40;
        out = namedFirst ? named : numbered;
        const auto& rest = namedFirst ? numbered : named;
        out.insert(out.end(), rest.begin(), rest.end());
    }
    // a page of plain numbers (rim sizes): in order, in inches
    const auto number = [](const std::string& n) { return !n.empty() && n.size() <= 3 && n.find_first_not_of("0123456789") == std::string::npos; };
    size_t numbers = 0;
    for (const auto& r : out) numbers += number(r.second) ? 1 : 0;
    if (numbers >= 4 && numbers * 5 >= out.size() * 4) {
        std::stable_sort(out.begin(), out.end(), [&](const auto& a, const auto& b) { const bool x = number(a.second), y = number(b.second); return x != y ? x : x && atoi(a.second.c_str()) < atoi(b.second.c_str()); });
        for (auto& [it, name] : out) if (number(name)) name = util::fmt(i18n::tr("%s inch").c_str(), name.c_str());
    }
    std::map<std::string, int> same;
    for (auto& [it, name] : out) if (const int k = ++same[name]; k > 1) name += util::fmt(" %d", k);
    return out;
}
std::string rowName(uint32_t slot, uint32_t item) {  // the name the slot's page gives it
    for (const auto& [it, name] : pageRows(slot)) if (it == item) return name;
    return shopPart(slot, item, nullptr);
}
// Tires come as a bundle: tread, wall and size in slots of their own, and some (paddle and drag sets) a second tire for the back only.
// The next set doesn't take that one off, so before a set goes on, the car gets back the tires it came with.
constexpr uint32_t kTires = 0x90C4FF07u, kLowTire = 0xE00AA295u;  // kLowTire: Stance's own thin tire
bool tyreSlot(uint32_t s) { for (uint32_t k : {kTires, 0x113E14BBu, 0x17937B6Au, 0x892F1B11u, 0x40665BB5u, 0xBCBDA116u, 0x85BE39BEu, 0xCDAD26D9u}) if (k == s) return true; return false; }
void tiresBack(const Vehicle& v) {
    const Parts& first = beforeOf(v).parts;
    const Parts now = partsOf(v);
    for (uint32_t p : now) if (p != kLowTire && tyreSlot(slotOf(p)) && std::find(first.begin(), first.end(), p) == first.end()) ::removeVehiclePart(v, p);
    const Parts left = partsOf(v);
    for (uint32_t p : first) if (tyreSlot(slotOf(p)) && std::find(left.begin(), left.end(), p) == left.end()) ::addVehiclePart(v, p);
    if (g_fix.v == v) g_fix = Fix{};  // or it puts the last set's parts on again
}
// A new set goes on beside the car's own tread, wall and size instead of in their place: where a tire slot holds both, the car's own comes off.
struct { Vehicle v; double at = 0; } g_oneSet;
void oneSetTick(double now) {
    if (g_oneSet.at <= 0 || now < g_oneSet.at) return;
    g_oneSet.at = 0;
    const Vehicle v = g_oneSet.v;
    if (!game::exists(v)) return;
    const Parts now_ = partsOf(v);
    const Parts& first = beforeOf(v).parts;
    auto own = [&](uint32_t p) { return std::find(first.begin(), first.end(), p) != first.end(); };
    for (uint32_t p : now_) {
        const uint32_t s = slotOf(p);
        if (!tyreSlot(s) || !own(p)) continue;
        if (std::any_of(now_.begin(), now_.end(), [&](uint32_t q) { return q != p && !own(q) && slotOf(q) == s; })) ::removeVehiclePart(v, p);
    }
}
// The slot being tried on: what it had, what is kept, and the row the try is for.
struct Try { Vehicle v; uint32_t slot = 0; int64_t had = -1; std::vector<uint32_t> rows; int row = -1; double since = 0; uint32_t on = 0; bool live = false; Parts was; uint32_t probe = 0; Parts probeWas; double probeAt = 0; };
Try g_try;
void endTry() {  // back to what was there
    if (!g_try.live) return;
    g_try.live = false;
    if (int64_t(g_try.on) != std::max<int64_t>(0, g_try.had)) exactly(g_try.v, g_try.was);
}
void wear(uint32_t item) {  // on the car now; "Stock": as it was when the shop first saw it
    if (g_try.on == item) return;
    g_try.on = item;
    if (item && g_try.slot == kTires) tiresBack(g_try.v), g_oneSet = {g_try.v, util::now() + 0.15};
    if (item) { g_try.probe = item; g_try.probeWas = partsOf(g_try.v); g_try.probeAt = util::now(); ::addVehiclePart(g_try.v, item); return; }
    Parts want = partsOf(g_try.v);
    const Parts& first = beforeOf(g_try.v).parts;
    want.erase(std::remove_if(want.begin(), want.end(), [](uint32_t p) { return slotOf(p) == g_try.slot; }), want.end());
    for (uint32_t p : first) if (slotOf(p) == g_try.slot) want.push_back(p);
    exactly(g_try.v, want);
}
double g_plateAt = 0;
bool plateOn(const Vehicle& v, uint32_t item) {  // one change, and then a wait. 0: the car's own again
    if (util::now() < g_plateAt) { util::notify("One moment, the last plate is still going on"); return false; }
    g_plateAt = util::now() + kPlateWait;
    const int64_t now_ = readSlot(v, kPlate);
    if (!item) for (uint32_t p : beforeOf(v).parts) if (slotOf(p) == kPlate) item = p;
    if (item ? now_ == int64_t(item) : now_ <= 0) return true;
    if (item) ::addVehiclePart(v, item); else ::removeVehiclePart(v, uint32_t(now_));
    return true;
}
void buildPick(ui::Menu& m) {
    const Car& c = car(false);
    m.title = shopSlot(g_try.slot);
    g_try.rows.clear();
    if (!game::exists(c.v)) { m.info("Get in a vehicle", ""); return; }
    const auto rows = pageRows(g_try.slot);
    auto row = [&](uint32_t item, const std::string& name) {
        g_try.rows.push_back(item);
        m.action(name, g_try.slot == kPlate ? "Select puts it on your car." : "Scroll to see it on your car. Select keeps it. Back puts the old one on again.", [item] {
             if (!game::exists(g_try.v)) return;
             if (g_try.slot == kPlate) { if (!plateOn(g_try.v, item)) return; g_try.on = item; }
             else wear(item);
             g_try.had = item;
             g_try.was = partsOf(g_try.v);
             beforeOf(g_try.v).picked[g_try.slot] = item;
         })
            .val([item] { return g_try.had == int64_t(item) || (!item && g_try.had > 0 && dead(uint32_t(g_try.had))) ? i18n::tr("On your car") : item && dead(item) ? i18n::tr("No change on this car") : std::string(); });
        if (const int32_t c = item ? colourOf(item) : -1; c >= 0) { const uint32_t rgba = (uint32_t(c) << 8) | 0xFFu; m.swatch([rgba] { return rgba; }); }
    };
    const uint32_t had = g_try.had > 0 ? uint32_t(g_try.had) : 0;
    if (had && named(had) && std::none_of(rows.begin(), rows.end(), [had](const auto& r) { return r.first == had; })) row(had, shopPart(g_try.slot, had, nullptr));
    row(0, i18n::tr("Stock"));
    for (const auto& [it, name] : rows) row(it, name);
}
void openTry(uint32_t slot) {
    endTry();
    g_try = Try{};
    g_try.v = car(false).v;
    g_try.slot = slot;
    g_try.had = game::exists(g_try.v) ? wornIn(g_try.v, slot) : -1;
    g_try.was = partsOf(g_try.v);
    g_try.on = g_try.had > 0 ? uint32_t(g_try.had) : 0;
    g_try.live = true;
}
void buildShelf(ui::Menu& m) {
    const Car& c = car(true);
    const Shelf& s = shelves()[size_t(std::clamp(g_shelfNo, 0, int(shelves().size()) - 1))];
    m.title = s.name;
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "The Mod Shop works on the vehicle you're in."); return; }
    for (uint32_t slot : s.slots) {
        if (!hasSlot(slot) || choices(slot) < 1) continue;
        const int64_t cur = wornIn(c.v, slot);
        if (choices(slot) == 1 && cur == int64_t(live(slot)[0])) continue;  // nothing to choose
        // A named part (the game's own shop parts) shows by its name even when the car came with it, as a found car does:
        // "Stock" is only the model's own factory parts.
        const std::string now = cur > 0 && (named(uint32_t(cur)) || !dead(uint32_t(cur))) ? rowName(slot, uint32_t(cur)) : cur >= 0 ? i18n::tr("Stock") : std::string();
        m.link(shopSlot(slot), g_pickPage, slot == kPlate ? i18n::tr("The game's plate designs.") : util::fmt(i18n::tr("%zu to choose from. Each one shows on your car as you scroll.").c_str(), choices(slot)), [slot] { openTry(slot); }).val([now] { return now; });
    }
    if (m.items.empty()) m.info("Nothing for this vehicle", "The game has no parts of this kind for it.");
}
// ---- Random Look ----
// Every press starts from the car's own tires, so nothing of the last look stays on, and never picks the same part twice in a row. Only what
// suits the car: no paddle, sand or mud tires on a street car, no chassis or suspension parts (they move the car), nothing without a name
// for the rims and tires.
std::map<uint32_t, uint32_t> g_lastLook;
bool dirtCar() {
    const models::Model* m = models::find(models::VEHICLES, g_car.model);
    return m && (m->category.find("Off-Road") != std::string::npos || m->category.find("Pickup") != std::string::npos);
}
bool suits(uint32_t slot, uint32_t item, bool dirt) {
    const std::string n = util::lower(partName(item));
    auto has = [&](std::initializer_list<const char*> w) { for (const char* x : w) if (n.find(x) != std::string::npos) return true; return false; };
    if (has({"bash bar", "bull bar"})) return false;
    if (slot == kRims) return named(item) && n.rfind("rim ", 0) != 0;
    if (slot != kTires) return true;
    if (!named(item) || has({"paddle", "sand", "industrial", "motorbike", "tyre", "restore", "wheels &", "sponsor", "truck"})) return false;
    return dirt || !has({"off-road", "all terrain", "mud", "rally"});
}
void nocatRandom() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    const Car& c = car(true);
    if (!c.readable) return util::notify("The parts list can't be read on this game build (1.0.2.1 only)");
    beforeOf(v);
    tiresBack(v);
    static std::mt19937 s_dice{std::random_device{}()};
    const bool dirt = dirtCar();
    auto roll = [&](uint32_t slot, const Parts& from, bool any) {
        Parts can;
        for (uint32_t i : from) if (i && fitsModel(v, i) && suits(slot, i, dirt)) can.push_back(i);
        if (can.size() < 2) return;
        if (const auto it = g_lastLook.find(slot); it != g_lastLook.end()) can.erase(std::remove(can.begin(), can.end(), it->second), can.end());
        const uint32_t item = can[std::uniform_int_distribution<size_t>(0, can.size() - 1)(s_dice)];
        g_lastLook[slot] = item;
        fit(v, slot, item, any);
        beforeOf(v).picked[slot] = item;
    };
    static const uint32_t looks[] = {kTires, util::joaat("livery"), util::joaat("livery_layer_2"), util::joaat("tyres_sidewall_sticker")};
    beginBatch(i18n::tr("Random Look"));
    if (!apiParts()) openBatchNoForce();
    for (uint32_t s : c.slots) {
        if (s == kWheelsSlot || s == kRims) continue;
        const int g = groupOf(s);
        bool pick = g == 1 || g == 4;
        for (uint32_t l : looks) pick = pick || l == s;
        const std::string n = slotName(s);
        if (!pick || n == "Chassis" || n == "Factory Suspension") continue;
        roll(s, kept(s), false);
    }
    if (apiParts()) roll(kRims, rimChoices(v), true);
    endBatch();
    g_oneSet = {v, util::now() + 0.15};
}
// ---- Stance ----
// The game's own steps, measured at the wheels: Height 1-30 is that many cm lower and 31-60 higher, Track 1-30 that many cm further out on each side and
// 31-38 further in, Width 11-20 wider and 21-26 narrower, Camber 1-13 tips the top of the wheel in (the front's own 1-12, on top of that for both).
constexpr uint32_t kHeightF = 0x5DABD1FEu, kHeightR = 0xD2BA6A19u, kTrack = 0x2709D15Cu, kWidth = 0xAFF34718u, kCamber = 0x22102152u, kCamberF = 0xF75A745Au, kProfile = 0x85BE39BEu, kLowProfile = 0xE00AA295u;
struct Stance { int front = 0, rear = 0, camber = 0, nose = 0, out = 0, wide = 0; bool thin = false; };  // cm lower, cm lower, steps, steps more in front, cm out, steps wider
int numberOf(uint32_t item) { const std::string n = item ? partName(item) : std::string(); const size_t at = n.find_last_of(' '); return at == std::string::npos ? 0 : atoi(n.c_str() + at); }
uint32_t stepOf(uint32_t slot, int n) {  // the part "Height 12" of a slot; 0: none
    static std::map<uint32_t, std::map<int, uint32_t>> s_k;
    auto& k = s_k[slot];
    if (k.empty()) {
        readCatalog();
        if (g_catalogState != 2) return 0;
        for (uint32_t p : g_bySlot[slot]) if (named(p) && numberOf(p) > 0) k.emplace(numberOf(p), p);
    }
    const auto it = k.find(n);
    return it == k.end() ? 0 : it->second;
}
void setStep(const Vehicle& v, uint32_t slot, int n) {
    const int64_t cur = readSlot(v, slot);
    uint32_t want = 0;
    for (int k = n; k > 0 && !want; --k) want = stepOf(slot, k);  // a step the game hasn't got: the one before
    if (cur == int64_t(want)) return;
    if (want) { ::addVehiclePart(v, want); return; }
    if (cur > 0) ::removeVehiclePart(v, uint32_t(cur));
    for (uint32_t p : beforeOf(v).parts) if (slotOf(p) == slot) ::addVehiclePart(v, p);  // its own
}
Stance stanceOf(const Vehicle& v) {
    const auto at = [&](uint32_t s) { const int64_t i = readSlot(v, s); return i > 0 ? numberOf(uint32_t(i)) : 0; };
    const auto drop = [](int n) { return n > 30 ? 30 - n : n; };
    Stance s;
    s.front = drop(at(kHeightF));
    s.rear = drop(at(kHeightR));
    s.out = drop(at(kTrack));
    if (const int w = at(kWidth); w > 10) s.wide = w <= 20 ? w - 10 : 20 - w;
    s.camber = at(kCamber) <= 13 ? at(kCamber) : 13 - at(kCamber);
    s.nose = at(kCamberF) <= 12 ? at(kCamberF) : 0;
    s.thin = readSlot(v, kProfile) == int64_t(kLowProfile);
    return s;
}
void putStance(const Vehicle& v, const Stance& s) {
    if (!game::exists(v)) return;
    beforeOf(v);
    const auto up = [](int n) { return n < 0 ? 30 - n : n; };
    setStep(v, kHeightF, up(std::clamp(s.front, -30, 24)));
    setStep(v, kHeightR, up(std::clamp(s.rear, -30, 24)));
    setStep(v, kTrack, up(std::clamp(s.out, -8, 30)));
    setStep(v, kWidth, s.wide > 0 ? 10 + std::min(10, s.wide) : s.wide < 0 ? 20 + std::min(6, -s.wide) : 0);
    setStep(v, kCamber, s.camber < 0 ? 13 + std::min(10, -s.camber) : s.camber ? std::clamp(s.camber, 3, 13) : 0);
    setStep(v, kCamberF, std::clamp(s.nose, 0, 12));
    const int64_t tyre = readSlot(v, kProfile);
    if (s.thin && tyre != int64_t(kLowProfile)) ::addVehiclePart(v, kLowProfile);
    else if (!s.thin && tyre == int64_t(kLowProfile)) for (uint32_t p : beforeOf(v).parts) if (slotOf(p) == kProfile) ::addVehiclePart(v, p);
    if (ENTITY::GET_ENTITY_SPEED(v) < 0.5f) ENTITY::SET_ENTITY_VELOCITY(v, game::vec(0.f, 0.f, 0.03f));  // awake, so it settles on its wheels
    g_cur.at = 0;
}
const struct { const char* name; const char* desc; Stance s; } kStances[] = {
    {"Stock", "The way it came.", {}},
    {"Lowered", "A few cm down, wheels a touch in.", {5, 5, 3, 0, 1, 1, false}},
    {"Flush", "Low, with the wheels right at the fenders.", {9, 9, 6, 0, 2, 1, true}},
    {"Slammed", "As low as it still drives well.", {14, 14, 10, 0, -1, 0, true}},
    {"Cambered", "Slammed, with the wheels tipped in hard.", {14, 14, 13, 6, 0, 1, true}},
    {"Drift", "Low, lots of tilt in front, wide at the back.", {10, 8, 5, 8, 1, 1, true}},
    {"Lifted", "Up in the air.", {-14, -14, 0, 0, 3, 2, false}},
};
constexpr int kLooks = int(std::size(kStances));
int g_stancePage = -1, g_lookOn = -1;  // the look shown now without being kept; -1: none
Stance g_st, g_stWas;                  // what the sliders show; what the car had before a look was tried
Vehicle g_stCar;
bool bike(const Vehicle& v) {  // camber, track and width bend a bike's wheels: a bike gets height only
    const models::Model* md = models::find(models::VEHICLES, game::modelOf(v));
    return md && md->category.find("Motorcycle") != std::string::npos;
}
void buildStance(ui::Menu& m) {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { m.info("Get in a car", ""); return; }
    if (bike(v)) {
        if (g_lookOn < 0) g_st = stanceOf(v), g_stWas = g_st, g_stCar = v;
        g_lookOn = -2;  // no looks to try on here
        const auto slidB = [] { const Vehicle b = game::vehicle(); if (!game::exists(b)) return; g_st.camber = g_st.nose = g_st.out = g_st.wide = 0; putStance(b, g_st); g_stWas = g_st; };
        const auto cmB = [](const int* x) { return [x] { return *x == 0 ? i18n::tr("Stock") : util::fmt(i18n::tr(*x > 0 ? "-%d cm" : "+%d cm").c_str(), std::abs(*x)); }; };
        m.integer("Front Height", &g_st.front, -28, 24, 1, "%d", "Right: lower, in cm (-14 cm is 14 cm lower). Left: higher.", slidB).val(cmB(&g_st.front))
            .integer("Rear Height", &g_st.rear, -28, 24, 1, "%d", "Right: lower, in cm (-14 cm is 14 cm lower). Left: higher.", slidB).val(cmB(&g_st.rear))
            .action("Stock", "Back to the height it came with.", [] { const Vehicle b = game::vehicle(); if (!game::exists(b)) return; g_st = g_stWas = Stance{}; putStance(b, g_st); ui::refresh(); });
        m.info("Bikes: height only", "Camber, track and wheel width are for cars: on a bike they only bend the wheels.");
        return;
    }
    if (g_lookOn == -2) g_lookOn = -1;
    if (g_lookOn < 0) g_st = stanceOf(v), g_stWas = g_st, g_stCar = v;
    for (int i = 0; i < kLooks; ++i)
        m.action(kStances[i].name, std::string(kStances[i].desc) + " You see it on your car now. Select keeps it.", [i] {
            const Vehicle car = game::vehicle();
            if (!game::exists(car)) return;
            putStance(car, kStances[i].s);
            g_st = g_stWas = kStances[i].s;
            g_lookOn = -1;
            util::notify("%s: kept", kStances[i].name);
        });
    const auto slid = [] { const Vehicle car = game::vehicle(); if (!game::exists(car)) return; g_lookOn = -1; putStance(car, g_st); g_stWas = g_st; };
    // Short, both ways from stock, so it fits the slider: "-14 cm" is 14 cm lower, "+10 cm" higher; Stock at 0.
    const auto cm = [](const int* v, const char* less, const char* more) { return [v, less, more] { return *v == 0 ? i18n::tr("Stock") : util::fmt(i18n::tr(*v > 0 ? less : more).c_str(), std::abs(*v)); }; };
    m.integer("Front Height", &g_st.front, -28, 24, 1, "%d", "Right: lower, in cm (-14 cm is 14 cm lower). Left: higher.", slid).val(cm(&g_st.front, "-%d cm", "+%d cm"))
        .integer("Rear Height", &g_st.rear, -28, 24, 1, "%d", "Right: lower, in cm (-14 cm is 14 cm lower). Left: higher.", slid).val(cm(&g_st.rear, "-%d cm", "+%d cm"))
        .integer("Camber", &g_st.camber, -10, 13, 1, "%d", "Left: the tops of all four wheels tip out. Right: they tip in, the stance look.", slid).val(cm(&g_st.camber, "%d in", "%d out"))
        .integer("More Camber in Front", &g_st.nose, 0, 12, 1, "%d", "Tips the front wheels in more, on top of Camber.", slid).val(cm(&g_st.nose, "+%d in", "%d"))
        .integer("Wheels Out", &g_st.out, -8, 25, 1, "%d", "Right: the wheels stick out further, to the fenders. Left: pulled in. In cm.", slid).val(cm(&g_st.out, "+%d cm", "-%d cm"))
        .integer("Wheel Width", &g_st.wide, -6, 10, 1, "%d", "Right: wider wheels. Left: thinner.", slid).val(cm(&g_st.wide, "+%d", "-%d"))
        .toggle("Stretched Tires", &g_st.thin, "Thin, low profile tires: the rim fills the wheel arch.", slid);
}
void stanceTick(double now) {  // the look under the highlight, on the car
    static int s_row = -1;
    static double s_since = 0;
    const bool here = g_lookOn != -2 && ui::isOpen() && ui::currentMenu() == g_stancePage && game::exists(g_stCar) && game::vehicle() == g_stCar;
    const int row = here ? ui::selected() : -1;
    if (row != s_row) { s_row = row; s_since = now; }
    if (here && row >= 0 && row < kLooks) {
        if (g_lookOn != row && now - s_since > 0.15 && (g_lookOn >= 0 || now - s_since > 0.35)) { g_lookOn = row; putStance(g_stCar, kStances[row].s); g_st = kStances[row].s; }  // the sliders show the look too
    } else if (g_lookOn >= 0) {  // moved on without keeping it
        g_lookOn = -1;
        if (game::exists(g_stCar)) putStance(g_stCar, g_stWas);
        g_st = g_stWas;
    }
}
// ---- Condition ----
// Real Garages VI, korpsicle, d68de87, MIT (licenses/ported/tune.txt): real_garages_shop_restore.luau. Seven places of a car each hold a part that says how worn it looks.
struct WearPlace { uint32_t level[6]; };
constexpr WearPlace kWearPlaces[] = {
    {{0x0BAF33D1u, 0x6F2FDC35u, 0x6E9491E1u, 0xDEC53F71u, 0xC69B18CDu, 0x15A00281u}},  // paint
    {{0x008B11DBu, 0xF3228B66u, 0xF57EAB20u, 0x0E5AF301u, 0x7AF55E8Bu, 0x2559ECCBu}},  // body
    {{0xF9C270BBu, 0x73070847u, 0x4CC73B1Cu, 0x1A082A9Eu, 0x0E5202D6u, 0x860437F9u}},  // engine
    {{0x1DFB7DD6u, 0x9AA0F688u, 0x477493A9u, 0xC3598EA2u, 0x78AC1836u, 0x3E25131Au}},  // exhaust
    {{0x94B4B4BCu, 0xE04DB9F2u, 0x7984F91Eu, 0x1B4F4A9Eu, 0x8EE67F1Fu, 0xA32522B1u}},  // wheels
    {{0x94DD81F3u, 0x16F1EE64u, 0x312FCC96u, 0x00FCE4ABu, 0xA61BD29Cu, 0x6147EAC3u}},  // tires
    {{0x1296D630u, 0x2B2C47F5u, 0xFA5A1089u, 0x4F3402E4u, 0x49CA24E4u, 0x853BB5C3u}},  // interior
};
const struct { uint32_t part; int place, level; } kWearMore[] = {  // the other looks of the same paint or body wear a car can come with
    {0xBCAE4D03u, 0, 2}, {0xA3D6FC65u, 0, 2}, {0x6E7F91B3u, 0, 2}, {0x6BA50E80u, 0, 3}, {0x95FF6334u, 0, 3}, {0x8832C79Bu, 0, 3}, {0x1ADBA7CFu, 0, 4}, {0xE82AC26Au, 0, 4}, {0xF416DA62u, 0, 4},
    {0xCB1DFF12u, 1, 2}, {0xACE2C29Cu, 1, 2}, {0x2B974003u, 1, 2}, {0x6E35B2F8u, 1, 3}, {0x3B7D4D7Cu, 1, 3}, {0x253B20F8u, 1, 3}, {0x92091CD8u, 1, 4}, {0x66F5C6CAu, 1, 4}, {0xA370BFA7u, 1, 4}, {0xED75F80Au, 1, 4}};
int g_wear = 0;
double g_wearAt = 0, g_wearRead = 0;
int wearLevel(const WearPlace& w, uint32_t part) {  // -1: not a wear part
    for (int i = 0; i < 6; ++i) if (w.level[i] == part) return i;
    for (const auto& k : kWearMore) if (k.part == part && &w == &kWearPlaces[k.place]) return k.level;
    return -1;
}
int wearOf(const Vehicle& v) {  // the paint's, which is what you see; else the most worn place; -1: none on this car
    const Parts p = partsOf(v);
    int most = -1;
    for (const WearPlace& w : kWearPlaces) {
        for (uint32_t x : p) if (const int l = wearLevel(w, x); l >= 0) { if (&w == &kWearPlaces[0]) return l; most = std::max(most, l); }
    }
    return most;
}
bool wearFits(const Vehicle& v, uint32_t part) { return api().fits && api().fits(v, part) == 1; }
void putWear(const Vehicle& v, int level) {
    beforeOf(v);
    const Parts p = partsOf(v);
    for (const WearPlace& w : kWearPlaces) {
        const uint32_t want = w.level[level];
        const bool has = std::any_of(p.begin(), p.end(), [&](uint32_t x) { return wearLevel(w, x) >= 0; });
        if (std::find(p.begin(), p.end(), want) != p.end() || (!has && (!level || !wearFits(v, want)))) continue;
        ::addVehiclePart(v, want);
    }
    g_cur.at = 0;
}
void wearTick(double now) {
    static Vehicle s_v;
    if (g_shop < 0 || (g_wearAt <= 0 && (!ui::isOpen() || ui::currentMenu() != g_shop))) return;
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { g_wearAt = 0; return; }
    if (g_wearAt > 0) {  // the list has stood still for a moment
        if (!(s_v == v)) g_wearAt = 0, g_wearRead = 0;
        else if (now >= g_wearAt) g_wearAt = 0, g_wearRead = now + 1.0, putWear(v, std::clamp(g_wear, 0, 5));
        return;
    }
    s_v = v;
    if (now < g_wearRead) return;
    g_wearRead = now + 0.5;
    g_wear = std::max(0, wearOf(v));
}
void buildShop(ui::Menu& m) {
    load();
    const Car& c = car(true);
    m.title = "Mod Shop";
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "Then come back here to change it."); m.link("My Garage", vsaved::nocatMenu(), "The cars you saved."); return; }
    m.title = carName();
    m.action("Mod Shop Here", "The game's own mod shop menu where you are, free, with every shop's parts. Stop first. Hold the back button to leave.", [] { beforeOf(game::vehicle()); nativeWardrobe::modShopHere(); ui::close(); });
    vsaved::nocatTop(m);
    m.link("Stance", g_stancePage, "How low it sits and how the wheels stand. Looks to try on, and sliders.");
    for (int i = 0; i < int(shelves().size()); ++i) {
        size_t n = 0;
        for (uint32_t s : shelves()[size_t(i)].slots) n += hasSlot(s) && choices(s) ? 1 : 0;
        if (n) m.link(shelves()[size_t(i)].name, g_shelfPage, shelves()[size_t(i)].desc, [i] { g_shelfNo = i; });
    }
    m.action("Max Performance", "The best engine, intake, brakes and gearbox this vehicle takes. Its looks, stance and height stay the same.", [] { beforeOf(game::vehicle()); fullUpgrade(); })
        .link("Vehicle Armour", g_armour, "Bulletproof glass, tyres that can't burst, body armour and a protected fuel tank, on this car.", [] { beforeOf(game::vehicle()); });
    if (wearOf(c.v) >= 0 || wearFits(c.v, kWearPlaces[0].level[5]))
        m.list("Condition", &g_wear, {"Like New", "Good", "Used", "Worn", "Badly Worn", "Worn Out"}, "How worn the car looks, from fresh paint to rust. It drives the same.", [] { g_wearAt = util::now() + 0.3; }).noSave();
    m.action("Random Look", "Random body parts, rims, tires and wraps. Press again for another.", [] { nocatRandom(); })
        .action("Undo Everything", "Puts this car back the way it was before you changed it here.", [] {
            const Vehicle v = game::vehicle();
            if (!game::exists(v)) return util::notify("Get in a vehicle first");
            Before& b = beforeOf(v);
            exactly(v, b.parts);
            b.picked.clear();
            util::notify("Back to how it was");
        });
}
}  // namespace
int nocatShop() {
    if (g_shop >= 0) return g_shop;
    buildMenu();
    g_shop = ui::create("Mod Shop", "vehicle_modshop");
    g_shelfPage = ui::create("Mod Shop Shelf", "vehicle_modshop");
    g_pickPage = ui::create("Mod Shop Part", "vehicle_modshop");
    g_stancePage = ui::create("Stance", "vehicle_modshop");
    ui::get(g_stancePage).rebuild = buildStance;
    for (int id : {g_shop, g_shelfPage, g_pickPage, g_stancePage}) ui::get(id).remember = false, ui::get(id).noSearch = true;
    ui::get(g_shop).rebuild = buildShop;
    ui::get(g_shelfPage).rebuild = buildShelf;
    ui::get(g_pickPage).rebuild = buildPick;
    return g_shop;
}
bool nocatPerfPage() {  // the shop is open where a part changes how the car drives (ported_tune.cpp shows the numbers there)
    if (g_shop < 0 || !ui::isOpen()) return false;
    const int at = ui::currentMenu();
    return at == g_shop || ((at == g_shelfPage || at == g_pickPage) && (g_shelfNo == 1 || g_shelfNo == 5));
}
std::vector<uint32_t> nocatListed(uint32_t slot) { car(true); return listed(slot); }  // what the game lists for the car you're in (tests)
std::string nocatColourName(uint32_t part) { const int32_t c = colourOf(part); return c < 0 ? std::string() : colourWords((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); }
std::vector<uint32_t> nocatAll(uint32_t slot) { readCatalog(); const auto it = g_bySlot.find(slot); return it == g_bySlot.end() ? std::vector<uint32_t>() : it->second; }  // also the garage's (the Painted part of a bare slot)
void nocatTick(double now) {  // the part under the highlight, on the car
    stanceTick(now);
    wearTick(now);
    fixTick(now);
    oneSetTick(now);
    vsaved::nocatReadyTick(now);
    vsaved::nocatKeepTick(now);
    if (!g_try.live) return;
    if (!ui::isOpen() || ui::currentMenu() != g_pickPage || !game::exists(g_try.v) || game::vehicle() != g_try.v) return endTry();
    const int row = ui::selected();
    if (g_try.row < 0) {  // just opened: the highlight starts on what the car has, and nothing is tried until it moves
        const auto at = std::find(g_try.rows.begin(), g_try.rows.end(), uint32_t(std::max<int64_t>(0, g_try.had)));
        g_try.row = at == g_try.rows.end() ? 0 : int(at - g_try.rows.begin());
        if (g_try.row != row) ui::select(g_try.row);
        g_try.since = 1e18;
        return;
    }
    if (g_try.probe && now - g_try.probeAt > 0.4) {  // did it change anything?
        const Parts p = partsOf(g_try.v);
        if (std::set<uint32_t>(p.begin(), p.end()) == std::set<uint32_t>(g_try.probeWas.begin(), g_try.probeWas.end())) {
            g_dead[game::modelOf(g_try.v)].insert(g_try.probe);
            util::log("mod shop: %s changes nothing on this %s: left off its page from now on", partName(g_try.probe).c_str(), carName().c_str());
        }
        g_try.probe = 0;
    }
    if (g_try.slot == kPlate) return;  // never by scrolling
    if (row != g_try.row) g_try.row = row, g_try.since = now;
    if (row < 0 || row >= int(g_try.rows.size()) || now - g_try.since < 0.15) return;
    const uint32_t item = g_try.rows[size_t(row)];
    if (item == g_try.on) return;
    wear(item);
}
void nocatExactly(const Vehicle& v, const std::vector<uint32_t>& parts) {
    for (int f = 0; f < 90 && vtrackers::nocatSettling(v); ++f) WAIT(0);  // a new car's tracker is still coming off: one at a time
    exactly(v, parts);
}  // a saved car, part for part (mygarage.inl)
}  // namespace vshop
