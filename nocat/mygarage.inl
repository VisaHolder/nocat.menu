// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// nocat.menu's garage (included at the end of vehsaved.cpp): the cars you saved, in the same file as Saved Vehicles. Nothing is ever replaced by itself.
namespace failsafe { bool nocatDontSaving(); }  // the Do Not Save switch (in src/)
namespace items { std::string label(uint32_t h); }
namespace wardrobe { std::string itemLabel(uint32_t id); }
namespace wallet { int takeCar(const Ped& who, const uint64_t guid[2], uint32_t slot, uint32_t is); }
namespace nocat::extrasn2 { bool flyingUfo(); }
namespace nocat::skybase { bool showCar(const Vehicle& v); }
namespace nocat::extrasv { void nocatBring(const Vehicle& v); bool nocatModelNear(const Vector3& at, uint64_t key, float within); }
namespace vehicles { bool drivetrainSupported(uint64_t model); }
namespace vshop { void nocatExactly(const Vehicle& v, const std::vector<uint32_t>& parts); std::vector<uint32_t> nocatAll(uint32_t slot); std::string nocatColourName(uint32_t part); std::string partName(uint32_t item); }
namespace vsaved {
namespace {
int g_garage = -1, g_carPage = -1, g_swapPage = -1, g_sure = -1, g_realPage = -1, g_pickPage = -1, g_minePage = -1;
void saveRow(ui::Menu& m, bool another);
void parkRow(ui::Menu& m, int slot);
std::string alreadyIn(const Saved& s, bool fresh = false);
bool homesteadHas(const Saved& s, const Vector3* at);
void lastGone(int slot);
int g_open = 0;                 // the car whose page is open
std::function<void()> g_yes;    // what "Yes" does
std::string g_ask, g_warn;
std::map<int, std::vector<std::pair<int, int>>> g_rows;  // a page: which row is which saved car
struct From { Vehicle v; int slot = 0; bool made = false; };  // made: this menu put it in the world, so nothing else keeps it
std::vector<From> g_from;       // which car outside is which one in here
int slotOfCar(const Vehicle& v) { for (const From& f : g_from) if (f.v == v) return f.slot; return 0; }
Vehicle liveOf(int slot) { for (const From& f : g_from) if (f.slot == slot && game::exists(f.v)) return f.v; return Vehicle{}; }
bool madeHere(const Vehicle& v) { for (const From& f : g_from) if (f.v == v) return f.made; return false; }
void came(const Vehicle& v, int slot, bool made = false) {
    made = made || madeHere(v);
    for (From& f : g_from) if (f.slot == slot && !(f.v == v)) f.slot = 0;  // a saved car is one car: the newest
    for (size_t i = 0; i < g_from.size();) if (g_from[i].v == v || !game::exists(g_from[i].v)) g_from.erase(g_from.begin() + long(i)); else ++i;
    g_from.push_back({v, slot, made});
}
void sureOf(const std::string& title, const std::string& warn, std::function<void()> yes) { g_ask = title; g_warn = warn; g_yes = std::move(yes); ui::push(g_sure); }
std::string freeName(const std::string& base) {  // "Buffalo", "Buffalo 2"
    std::vector<std::string> names;
    for (int i = 1, most = slots(); i <= most; ++i) if (const Saved s = read(i); !s.empty()) names.push_back(s.name);
    for (int n = 1;; ++n) { const std::string t = n == 1 ? base : util::fmt("%s %d", base.c_str(), n); if (std::find(names.begin(), names.end(), t) == names.end()) return t; }
}
bool isUfo(const Vehicle& v) { return nocat::extrasn2::flyingUfo() && v == game::vehicle(); }  // the hidden helicopter that carries it: never one of your cars
void store(int slot, const std::string& name, bool made) {
    const Vehicle v = game::vehicle();
    if (isUfo(v)) return util::notify("The UFO can't be saved");
    if (nocat::skybase::showCar(v)) return util::notify("The Skybase's cars can't be saved: there is a new one up there each time");
    if (!game::exists(v)) return util::notify("Get in the car first");
    Saved s;
    std::string why;
    capture(v, &s, &why);
    s.name = name.empty() ? freeName(s.name) : name;
    if (!write(slot, s)) return util::notify("The file with your cars couldn't be written: nothing was changed");
    came(v, slot, alreadyIn(s, true).empty());
    util::notify(made ? "%s is in your garage" : "%s is up to date in your garage", s.name.c_str());
}
void saveNew() {
    if (!game::exists(game::vehicle())) return util::notify("Get in the car first");
    for (int i = 1, most = slots(); i <= most; ++i) if (read(i).empty()) { store(i, "", true); return ui::refresh(); }
    if (slots() >= kMaxSlots) return util::notify("Your garage is full (%d cars). Pick one to replace", kMaxSlots);
    const int first = slots() + 1;  // it grows by itself
    util::Ini ini;
    ini.load(path());
    g_count = std::min(kMaxSlots, slots() + 10);
    ini.seti("count", g_count);
    ini.save(path(), kHeader);
    store(first, "", true);
    ui::refresh();
}
void bringNew(int slot) {
    const Saved s = read(slot);
    if (s.empty()) return;
    vehicles::spawnWith(s.key, s.name, vpresets::encode([&] { vpresets::Setup x; x.name = s.name; x.preset = s.preset; return x; }()), [s, slot](const Vehicle& v) {
        Saved c = s;
        c.preset = 0;
        restore(v, c);
        for (int f = 0; f < 8; ++f) WAIT(0);
        for (int t = 0; t < 2; ++t) { vshop::nocatExactly(v, s.parts); for (int f = 0; f < 4; ++f) WAIT(0); }  // twice: a part put on late can push another one off
        // and so part for part: also what the game's own fit refuses
        came(v, slot, true);
    });
}
// The car itself when it's out already, else a new one. Never two of it.
void bring(int slot) {
    const Saved s = read(slot);
    if (s.empty()) return;
    if (Vehicle v = liveOf(slot); v.valid() && game::modelOf(v) == s.key) {
        if (game::vehicle() == v) return util::notify("You're in it");
        if ((ENTITY::IS_ENTITY_DEAD(v) & 0xFF) == 0) { nocat::extrasv::nocatBring(v); return util::notify("%s is here", s.name.c_str()); }
        if (madeHere(v)) { Entity e(v); game::deleteEntity(e); }  // wrecked: the wreck goes, a new one comes
    }
    lastGone(slot);
    bringNew(slot);
}
void getCar(int slot) {  // as Get This Car: asks first when one of that model is parked in a real garage of yours
    const Saved s = read(slot);
    const std::string in = s.empty() || liveOf(slot).valid() ? std::string() : alreadyIn(s);
    if (in.empty()) return bring(slot);
    sureOf(util::fmt(i18n::tr("Get %s?").c_str(), s.name.c_str()), util::fmt(i18n::tr("You already have a %s in %s. This one would be a second one.").c_str(), models::vehicleName(s.key).c_str(), in.c_str()), [slot] { bring(slot); });
}
// Keep My Last Car: a car from My Garage stands where you left it, also after the game was restarted. After "Keep my last car" of
// the Garage script (Ethan Aldrich, MIT): back once you're near and the ground is there, then watched so it can't fall through.
struct Last { Saved car; Vector3 at{}; float deg = 0; int slot = 0; bool on = true, loaded = false, wait = false, busy = false; Vehicle v; double goneAt = 0; bool away = false; } g_last;
std::wstring lastPath() { return util::dataDir() + L"last_car.ini"; }
void keepSave() {
    util::Ini ini;
    ini.load(lastPath());
    ini.seti("on", g_last.on ? 1 : 0);
    ini.set("car", g_last.car.empty() ? std::string() : encode(g_last.car));
    ini.seti("slot", g_last.slot);
    ini.set("at", util::fmt("%.3f,%.3f,%.3f,%.4f", g_last.at.x, g_last.at.y, g_last.at.z, g_last.deg));
    ini.save(lastPath(), "# nocat.menu: the saved car you left last, and where it stands (My Garage > Keep My Last Car)\n");
}
void keepLoad() {
    if (g_last.loaded) return;
    g_last.loaded = true;
    util::Ini ini;
    ini.load(lastPath());
    g_last.on = ini.geti("on", 1) != 0;
    const std::string c = ini.get("car");
    const auto p = util::split(ini.get("at"), ',');
    if (c.empty() || p.size() < 4) return;
    g_last.car = decode(c);
    g_last.at = game::vec(float(atof(p[0].c_str())), float(atof(p[1].c_str())), float(atof(p[2].c_str())));
    g_last.deg = float(atof(p[3].c_str())), g_last.slot = ini.geti("slot", 0), g_last.wait = !g_last.car.empty();
}
bool& keepOn() { keepLoad(); return g_last.on; }
void lastGone(int slot) {
    keepLoad();
    if (g_last.car.empty() || (slot && g_last.slot != slot)) return;
    g_last.car = Saved{}, g_last.slot = 0, g_last.wait = false, g_last.v = Vehicle{};
    keepSave();
}
bool homesteadHas(const Saved& s, const Vector3* at) {  // Homestead brings the cars parked at its houses back itself (at: only one standing there)
    FILE* f = _wfopen((util::dataDir() + L"..\\..\\..\\data\\homestead-parked.tsv").c_str(), L"rb");
    if (!f) return false;
    char line[8192];
    bool has = false;
    while (!has && fgets(line, sizeof line, f)) {  // time, place, model key, x, y, z
        const auto c = util::split(line, '\t');
        if (c.size() >= 6 && strtoull(c[2].c_str(), nullptr, 16) == s.key) has = !at || std::hypot(float(atof(c[3].c_str())) - at->x, float(atof(c[4].c_str())) - at->y) < 25.f;
    }
    fclose(f);
    return has;
}
void lastBack() {  // worker fiber
    const Saved s = g_last.car;
    const Vector3 at = game::vec(g_last.at.x, g_last.at.y, g_last.at.z + 0.5f);
    const float deg = g_last.deg;
    Vehicle v;
    if (!game::loadModel(s.key, 6000) || !game::createVehicle(s.key, at, deg, &v)) { util::log("last car: %s couldn't be made", s.name.c_str()); return; }
    Saved c = s;
    c.preset = 0;
    restore(v, c);
    for (int f = 0; f < 8; ++f) WAIT(0);
    for (int t = 0; t < 2; ++t) { vshop::nocatExactly(v, s.parts); for (int f = 0; f < 4; ++f) WAIT(0); }
    const Saved now = g_last.slot ? read(g_last.slot) : Saved{};
    came(v, now.key == s.key ? g_last.slot : 0, true);
    g_last.v = v;
    util::log("last car: %s is back at %.1f %.1f %.1f", s.name.c_str(), at.x, at.y, at.z);
    double till = util::now() + 10.0;
    for (int tries = 5; util::now() < till && game::exists(v) && !(game::vehicle() == v);) {
        WAIT(250);
        if (!game::exists(v) || at.z - game::coords(v).z <= 2.f || tries-- <= 0) continue;
        game::teleport(v, at);
        ENTITY::SET_ENTITY_HEADING(v, deg);
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
        WAIT(2000);
        if (game::exists(v)) ENTITY::FREEZE_ENTITY_POSITION(v, FALSE);
        till = util::now() + 10.0;
        util::log("last car: it fell and was put back");
    }
}
void keepTick(double now) {
    static double s_next = 0;
    static Vehicle s_in;
    if (now < s_next) return;
    s_next = now + 0.5;
    const Ped me = game::me();
    keepLoad();
    if (!game::exists(me)) { g_last.away = true; s_in = Vehicle{}; return; }
    if (g_last.busy) return;
    if (!g_last.on) { s_in = Vehicle{}; return; }
    if (g_last.away) {  // the game loaded a save: the car went with the old world
        g_last.away = false;
        if (!g_last.car.empty() && !game::exists(g_last.v)) g_last.wait = true;
    }
    const Vector3 here = game::coords(me);
    if (g_last.wait && !g_last.car.empty() && game::dist(here, g_last.at) < 80.f && (ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me) & 0xFF)) {
        g_last.wait = false;
        if (nocat::extrasv::nocatModelNear(g_last.at, g_last.car.key, 25.f) || homesteadHas(g_last.car, &g_last.at)) util::log("last car: %s stands there already", g_last.car.name.c_str());
        else { g_last.busy = true; if (!jobs::post("Your last car", [] { lastBack(); g_last.busy = false; })) g_last.busy = false, g_last.wait = true; }
        return;
    }
    // deleted while you stood near it: it stays gone
    if (!g_last.wait && g_last.v.valid() && !game::exists(g_last.v) && game::dist(here, g_last.at) < 60.f) { if (!g_last.goneAt) g_last.goneAt = now; else if (now - g_last.goneAt > 5.0) { g_last.goneAt = 0; return lastGone(0); } }
    else g_last.goneAt = 0;
    const Vehicle v = (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) & 0xFF) ? game::vehicle() : Vehicle{};
    if (game::exists(v)) { s_in = madeHere(v) && slotOfCar(v) ? v : Vehicle{}; return; }
    if (!s_in.valid()) {  // it rolled on, or was moved: that's where it is now
        if (g_last.wait || g_last.car.empty() || !game::exists(g_last.v) || game::dist(game::coords(g_last.v), g_last.at) < 0.5f) return;
        g_last.at = game::coords(g_last.v), g_last.deg = game::heading(g_last.v);
        return keepSave();
    }
    const Vehicle left = s_in;
    s_in = Vehicle{};
    if (!game::exists(left)) return;
    if (ENTITY::IS_ENTITY_DEAD(left) & 0xFF) return lastGone(0);
    const int slot = slotOfCar(left);
    const Saved kept = read(slot);
    if (kept.empty()) return;
    std::string why;
    Saved s;
    capture(left, &s, &why);  // as it stands there, with changes you didn't save
    s.name = kept.name;
    g_last.car = s, g_last.slot = slot, g_last.at = game::coords(left), g_last.deg = game::heading(left), g_last.v = left, g_last.wait = false;
    keepSave();
}
void carRows(ui::Menu& m, const char* desc, std::function<void(int, const Saved&)> press, bool manage) {
    for (int id : {g_garage, g_swapPage}) if (&ui::get(id) == &m) g_rows[id].clear();
    for (int i = 1, most = slots(); i <= most; ++i) {
        const Saved s = read(i);
        if (s.empty()) continue;
        for (int id : {g_garage, g_swapPage}) if (&ui::get(id) == &m) g_rows[id].push_back({int(m.items.size()), i});
        m.action(s.name, desc, [press, i, s] { press(i, s); }).thing("garagecar", util::fmt("%016llX|", (unsigned long long)s.key));
        if (manage) m.right([i] { g_open = i; ui::push(g_carPage); }, "Options");
    }
}
void buildGarage(ui::Menu& m) {
    if (game::exists(game::vehicle())) {
        saveRow(m, true);
        if (used()) m.link("Replace a Car", g_swapPage, "Puts the car you're in over one you saved. You pick which, and it asks first.");
    }
    m.link("Your Real Garage", g_realPage, "The garages you own in the game: the cars in them and the empty spots.");
    carRows(m, "Select to get it. Right: park it, rename it, update it or delete it.", [](int i, const Saved&) { getCar(i); }, true);
    m.toggle("Keep My Last Car", &keepOn(), "Your saved car stays where you left it, also after you restart the game.", [] { keepSave(); }).noSave();
    if (!used()) m.info("No cars yet", "Get in a car and choose Save This Car.");
}
void buildSwap(ui::Menu& m) {
    carRows(m, "Select to replace this one.", [](int i, const Saved& s) {
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return util::notify("Get in the car first");
        const std::string now = models::vehicleName(game::modelOf(v));
        sureOf(util::fmt(i18n::tr("Replace %s?").c_str(), s.name.c_str()), util::fmt(i18n::tr("%s is gone for good and the %s you're in takes its place.").c_str(), s.name.c_str(), now.c_str()), [i] {
            ui::pop();
            store(i, freeName(models::vehicleName(game::modelOf(game::vehicle()))), true);
        });
    }, false);
}
void buildCar(ui::Menu& m) {
    const int i = g_open;
    const Saved s = read(i);
    if (s.empty()) { m.info("No car", ""); return; }
    m.title = s.name;
    m.action("Get This Car", "Brings it to you. If it's out already, that same car comes.", [i] { getCar(i); });
    parkRow(m, i);
    const Vehicle v = game::vehicle();
    if (game::exists(v) && game::modelOf(v) == s.key)
        m.action("Save My Changes", "The car you're in is the same model: what's on it now becomes this saved car.", [i, s] {
            sureOf(util::fmt(i18n::tr("Update %s?").c_str(), s.name.c_str()), i18n::tr("The way it looked before is replaced by the car you're in."), [i, s] { store(i, s.name, false); });
        });
    m.action("Rename", "Needs a keyboard.", [i, s] {
         ui::textInput(i18n::tr("New name:"), s.name, [i](const std::string& typed) {
             Saved c = read(i);
             if (c.empty() || util::trim(typed).empty()) return;
             c.name = util::trim(typed);
             write(i, c);
             ui::refresh();
         });
     })
        .action("Delete", "Asks first.", [i, s] {
            sureOf(util::fmt(i18n::tr("Delete %s?").c_str(), s.name.c_str()), i18n::tr("It's gone from your garage for good."), [i] { lastGone(i); write(i, Saved{}); for (From& f : g_from) if (f.slot == i) f.slot = 0; ui::pop(); });
        });
}
void buildSure(ui::Menu& m) {
    m.title = g_ask;
    m.action("No, Go Back", g_warn, [] { ui::pop(); }).action("Yes", g_warn, [] { const auto f = g_yes; ui::pop(); if (f) f(); ui::refresh(); });
}
// ---- Your Real Garage (0.7): a saved car put into a car parked in one of your own garages, the way the game stores it ----
// A parked car is an item of your inventory (property > its garage > garage_0N @slotid_garage > vehiclespec_<model>_base_
// spec_item @slotid_vehicle_N) with its parts as items under it. A mod part becomes the item a garage keeps through its
// catalog definition (def+0x10 -> +0x10). An empty slot gets the game's own add, a filled one keeps its item and is pointed
// at the new part (wallet::swapPart, everything checked first). The car's trunk (its first item) is never touched.
// How the car looks is a record the game makes of a car (lookOf): the item names it. Then the game's own save.
// Another model: the car's own item is pointed at the new model's (same spot, plate and trunk), its mod parts are taken off by the
// game (another model keeps them in other slots) and the saved car's go on. (Which item a car is, and that the game removes parts
// this way: worked out by worldsmithh's Worldsmith; the code here is our own.)
struct Rec { alignas(16) uint8_t b[0x100] = {}; uint32_t u(int o) const { uint32_t v; memcpy(&v, b + o, 4); return v; } uint64_t q(int o) const { uint64_t v; memcpy(&v, b + o, 8); return v; } };
bool recOf(int inv, const uint64_t g[2], Rec* r) { alignas(16) uint64_t k[4] = {g[0], g[1], 0, 0}; return (vh::invoke<BOOL>(0x3B546F7668FF1710ull, inv, k, r->b, FALSE) & 0xFF) != 0; }
bool kidOf(int inv, const uint64_t g[2], int i, Rec* r) { alignas(16) uint64_t k[4] = {g[0], g[1], 0, 0}; return (vh::invoke<BOOL>(0xD4C7C4BB3265B7A0ull, inv, k, i, r->b) & 0xFF) != 0; }
struct Real { uint64_t guid[2] = {}; uint64_t key = 0; std::string model, place; int spot = 0, parts = 0; uint32_t slot = 0, prop = 0, item = 0; };
std::vector<Real> g_real;
struct Lot { uint64_t guid[2] = {}; uint32_t prop = 0, gar = 0, item = 0; int cars = 0; std::string place; };  // one of your garages, with or without cars
struct Room { uint64_t guid[2] = {}; uint32_t slot = 0, prop = 0; std::string place; };             // a free spot in one
std::vector<Lot> g_lots;
std::set<std::string> g_owned;  // every model you own in the game, parked or being driven
std::vector<Room> g_rooms;
int g_roomPick = -1;
int g_realPick = -1;
double g_realAt = -100;
bool g_putting = false;
std::string realName(const Real& c) { const std::string n = models::vehicleName(c.key); return n.empty() ? models::prettyName(c.model) : n; }
std::string placeName(uint32_t property, uint32_t garage, std::map<uint32_t, int>& unknown) {
    static const std::pair<uint32_t, const char*> kNames[] = {
        {0x3BBF01DDu, "Bayside Apartment"}, {0x85E736E9u, "Jason's Safehouse"}, {0x01C675FBu, "Penthouse"}, {0x2BFC1C7Du, "Port Gellhorn Motel"},
        {0x3CE76600u, "Mitchel Auto Center"}, {0xBB1C2BF6u, "NE 15th Street Garage"}, {0x1D2920C4u, "Bonita Court Garage"}, {0x3A65E599u, "Paradise Garage"},
        {0xD11302F8u, "7th Avenue Garage"}, {0x72254FB4u, "Thompson Court Garage"}, {0x82398B06u, "Shore Court Garage"}, {0x25797657u, "Atlantic Court Garage"},
        {0x4035403Bu, "Vela Rota Drive Garage"}, {0x846AE545u, "Persistence Road Garage"}, {0x7223969Au, "Wyatt Motors"}, {0xBA1CA319u, "Domestic Timbers"}, {0x03A8C82Au, "Del Rio Boulevard Garage"},
        {0x6A1E2FA5u, "Southside Storage"}, {0x6B73F22Bu, "Port Gellhorn Station Garage"}, {0xA5E222D4u, "Caledonia Boulevard Garage"},
        {0x39A4CA32u, "Penthouse Garage"}, {0x29A5F3A0u, "Safehouse Garage"}};
    for (uint32_t h : {property, garage}) for (const auto& [k, n] : kNames) if (k == h) return i18n::tr(n);
    if (!unknown.count(property)) { const int n = int(unknown.size()) + 1; unknown[property] = n; }
    return util::fmt(i18n::tr("Garage %d").c_str(), unknown[property]);
}
void walkReal(int inv, const uint64_t g[2], int depth, bool inGarage, uint32_t prop, uint32_t gar, std::vector<Real>& out, std::map<uint32_t, int>& unknown, int* n) {
    static std::map<uint32_t, std::string> specs;
    static std::map<uint32_t, int> spots;
    static const uint32_t kProp = util::joaat("slotid_property"), kGarage = util::joaat("slotid_garage");
    if (specs.empty()) { for (const models::Model& m : models::list(models::VEHICLES)) specs[util::joaat(("vehiclespec_" + m.name + "_base_spec_item").c_str())] = m.name; for (int k = 0; k < 64; ++k) spots[util::joaat(util::fmt("slotid_vehicle_%d", k).c_str())] = k + 1; }
    if (depth > 6 || *n > 30000) return;
    Rec r;
    if (!recOf(inv, g, &r)) return;
    ++*n;
    const uint32_t item = r.u(0x10), slot = r.u(0x24), kids = r.u(0x38);
    if (slot == kProp) prop = item, gar = 0;
    else if (prop && !gar && slot != kGarage && depth > 0) gar = item;
    if (slot == kGarage) { Lot l; l.guid[0] = r.q(0), l.guid[1] = r.q(8), l.prop = prop, l.gar = gar, l.item = item, l.cars = int(kids), l.place = placeName(prop, gar, unknown); g_lots.push_back(l); }  // named here, car or not: a garage keeps its number
    if (item == 0xAB5BBF65u) return;  // the bonus cars the game gives you (an Elegy): not one of yours standing somewhere
    if (const auto s = specs.find(item); s != specs.end()) g_owned.insert(s->second);
    if (inGarage) {
        const auto s = specs.find(item);
        if (s == specs.end()) return;
        Real c;
        c.guid[0] = r.q(0), c.guid[1] = r.q(8), c.model = s->second, c.key = util::modelKey(s->second), c.parts = int(kids);
        c.spot = spots.count(slot) ? spots[slot] : 0, c.place = placeName(prop, gar, unknown), c.slot = slot, c.prop = prop, c.item = item;
        out.push_back(c);
        return;  // its parts aren't walked
    }
    for (uint32_t i = 0; i < kids && i < 3000; ++i) {
        Rec k;
        if (!kidOf(inv, g, int(i), &k)) continue;
        const uint64_t kg[2] = {k.q(0), k.q(8)};
        walkReal(inv, kg, depth + 1, slot == kGarage, prop, gar, out, unknown, n);
    }
}
std::vector<Real> scanReal() {
    std::vector<Real> out;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(game::me());
    if (inv == 0 || inv == -1) return out;
    std::map<uint32_t, int> unknown;
    int n = 0;
    g_lots.clear();
    g_owned.clear();
    for (int r = 0; r <= 12; ++r) {
        alignas(16) uint64_t g[4] = {};
        if (!(vh::invoke<BOOL>(0x1CBF7518D855D957ull, inv, r, g) & 0xFF) || !(g[0] | g[1])) continue;
        walkReal(inv, g, 0, false, 0, 0, out, unknown, &n);
    }
    return out;
}
uint32_t specOf(const std::string& model) { return util::joaat(("vehiclespec_" + util::lower(model) + "_base_spec_item").c_str()); }
// Your garages (g_lots) with no car in them that the game itself lists as a place for this car, from the search a purchase uses.
// One car to a garage: a garage with a car is full, and only the first spot of an empty one is offered. (The search says how
// many it would put where, and stops at the first that has room, so "fits 0" only means it wasn't needed.)
bool garageKind(uint64_t key) {  // the game's search would also put a boat or a helicopter in a car garage
    if (!vehicles::drivetrainSupported(key)) return false;
    const models::Model* m = models::find(models::VEHICLES, key);
    return !m || m->category != "Motorcycles & Bicycles";
}
// In a garage with more than one spot the game itself parks from the second one on (your Raiden at Bayside), so that one is taken
// first; the first spot is only for one-car garages. Paradise, NE 15th Street and "Garage 2" take a car but never put it out: not offered.
std::vector<Room> scanRooms(uint32_t item) {
    std::vector<Room> out;
    wallet::SlotOwner o[128];
    const int n = wallet::slotOwners(game::me(), item, 0, o, 128);
    for (const Lot& l : g_lots) {
        if (l.prop == 0x1D285CDBu || l.prop == 0x54B80379u || l.prop == 0x5F5294A6u || l.prop == 0x3BB3EC12u || l.prop == 0x3A65E599u || l.prop == 0xBB1C2BF6u) continue;  // in the save's lists, but not a place in the game
        // a place the save lists two garages for is one garage to you: full with a car in either, and shown once
        if (std::any_of(g_lots.begin(), g_lots.end(), [&](const Lot& o2) { return o2.prop == l.prop && o2.cars; })) continue;
        if (std::any_of(out.begin(), out.end(), [&](const Room& x) { return x.prop == l.prop; })) continue;
        int best = -1;
        const bool one = l.item == 0xB614395Bu;  // garage_01
        for (int q = 0; q < n && q < 128; ++q) if (l.guid[0] == o[q].guid[0] && l.guid[1] == o[q].guid[1] && (one || o[q].slot != 0x2255FA35u)) { best = q; break; }
        if (best < 0) continue;
        Room x; x.guid[0] = l.guid[0], x.guid[1] = l.guid[1], x.slot = o[best].slot, x.prop = l.prop, x.place = l.place; out.push_back(x);
    }
    return out;
}
// The game's mod catalog: a part's definition and slot, and the item a garage keeps for it (0: it can't be kept)
struct Cat { std::unordered_map<uint32_t, std::pair<uint64_t, uint32_t>> def; std::vector<vmods::CatalogItem> all; std::unordered_map<uint32_t, uint32_t> item; bool ok = false; };
Cat& cat() {
    static Cat c;
    if (!c.ok && vmods::catalog(&c.all)) { c.ok = true; for (const auto& i : c.all) c.def[i.hash] = {i.def, i.slot}; }
    return c;
}
bool peek(uint64_t at, void* out, size_t n) { SIZE_T got = 0; return at > 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n; }
uint32_t keptAs(uint32_t part) {
    Cat& c = cat();
    if (const auto m = c.item.find(part); m != c.item.end()) return m->second;
    const auto it = c.def.find(part);
    uint64_t p = 0;
    uint32_t v = 0;
    if (it == c.def.end() || !peek(it->second.first + 0x10, &p, 8) || !peek(p + 0x10, &v, 4)) v = 0;
    return c.item[part] = v;
}
uint32_t slotOfPart(uint32_t part) { const auto it = cat().def.find(part); return it == cat().def.end() ? 0 : it->second.second; }
struct Kid { uint64_t guid[2] = {}; uint32_t item = 0, slot = 0; };
std::vector<Kid> kidsOf(int inv, const uint64_t car[2]) {
    std::vector<Kid> out;
    for (int i = 0; i < 300; ++i) {
        Rec r;
        if (!kidOf(inv, car, i, &r)) break;
        Kid k;
        k.guid[0] = r.q(0), k.guid[1] = r.q(8), k.item = r.u(0x10), k.slot = r.u(0x24);
        if (!k.item) break;
        out.push_back(k);
    }
    return out;
}
void pause(double s) { const double end = util::now() + s; do WAIT(0); while (util::now() < end); }
// One item onto the parked car: 0 on, 1 it was already, 2 no place for it on this car, 3 it didn't take
int putItem(const Ped& me, int inv, const uint64_t car[2], uint32_t item) {
    wallet::SlotOwner o[64];
    const int n = wallet::slotOwners(me, item, 0, o, 64);
    uint32_t slot = 0;
    for (int q = 0; q < n && q < 64; ++q) if (o[q].guid[0] == car[0] && o[q].guid[1] == car[1]) slot = o[q].slot;
    if (!slot) return 2;
    Kid old;
    for (const Kid& k : kidsOf(inv, car)) if (k.slot == slot) { old = k; break; }
    if (old.item == item) return 1;
    const int r = old.item ? wallet::swapPart(me, old.guid, slot, old.item, item) : wallet::addItemAt(me, item, car, slot, 1);
    for (int t = 0; t < 10; ++t) {
        if (!old.item || t) pause(0.2);
        for (const Kid& k : kidsOf(inv, car)) if (k.slot == slot && k.item == item) return 0;
    }
    util::log("garage: %08X in %08X didn't take (%s %d)", item, slot, old.item ? "swap" : "add", r);
    return 3;
}
bool fitsCar(const Ped& me, const uint64_t car[2], uint32_t item) {
    wallet::SlotOwner o[64];
    const int n = wallet::slotOwners(me, item, 0, o, 64);
    for (int q = 0; q < n && q < 64; ++q) if (o[q].guid[0] == car[0] && o[q].guid[1] == car[1]) return true;
    return false;
}
// What the saved car has in a slot: from its slot list, else its parts
uint32_t savedIn(const Saved& s, uint32_t slot) {
    for (const auto& [k, p] : s.slots) if (k == slot && p) return p;
    for (uint32_t p : s.parts) if (slotOfPart(p) == slot) return p;
    return 0;
}
int numberIn(const std::string& name) {  // "Height 14" -> 14; -1 for none or an unnamed part ("Part 7675F767")
    if (name.rfind("Part ", 0) == 0) return -1;
    size_t e = name.size(), b = e;
    while (b && isdigit(uint8_t(name[b - 1]))) --b;
    return b == e ? -1 : atoi(name.c_str() + b);
}
constexpr uint32_t kPrimary = 0xFDB508CBu, kFactoryPaint = 0x45080836u, kFinish = 0x1B060A0Cu, kRacePrep = 0x8A4A3454u;
const uint32_t kFinishSlots[] = {0xC22B0BD3u, 0x1FD596CBu, 0xDD9E4400u};
const uint32_t kStanceSlots[] = {0x5DABD1FEu, 0xD2BA6A19u, 0x22102152u, 0xF75A745Au, 0x96C92330u, 0x2709D15Cu, 0x45331854u, 0x7C20A488u, 0xAFF34718u, 0x6132676Bu, 0x53C722E4u, 0x3DB98196u};
// A car of the model, out of sight and held still, to see what a factory bundle puts on it
struct Probe {
    Vehicle v;
    uint64_t key = 0;
    bool make(uint64_t k) {
        gone();
        key = k;
        const Vector3 at = game::coords(game::me());
        if (!game::loadModel(k, 6000) || !game::createVehicle(k, Vector3{at.x, at.y, at.z + 60.f, 0}, 0.f, &v)) return false;
        ENTITY::FREEZE_ENTITY_POSITION(v, TRUE); ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE); ENTITY::SET_ENTITY_VISIBLE(v, FALSE); ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
        for (int f = 0; f < 3; ++f) WAIT(0);
        return true;
    }
    uint32_t after(uint32_t part, uint32_t slot) { ::addVehiclePart(v, part); for (int f = 0; f < 3; ++f) WAIT(0); const int64_t x = vshop::readSlot(v, slot); return x > 0 ? uint32_t(x) : 0; }
    void gone() { if (game::exists(v)) game::deleteEntity(v); v = Vehicle{}; }
    ~Probe() { gone(); }
};
struct Plan { std::vector<std::pair<uint32_t, uint32_t>> items; int notKept = 0; };  // item, the part it is
// The parked car becomes another model, bare. false: why, and the car is as it was
bool remodel(const Ped& me, int inv, const Real& c, const Saved& s, std::string* why) {
    Rec r;
    if (!recOf(inv, c.guid, &r)) return *why = i18n::tr("That car isn't in your garage any more"), false;
    const uint32_t was = r.u(0x10), slot = r.u(0x24), now = util::joaat(("vehiclespec_" + util::lower(s.model) + "_base_spec_item").c_str());
    std::set<uint32_t> mods;
    for (const auto& i : cat().all) if (const uint32_t it = keptAs(i.hash)) mods.insert(it);
    const int x = wallet::swapPart(me, c.guid, slot, was, now, true);
    util::log("garage: %s %08X -> %s %08X in %08X: %d", c.model.c_str(), was, s.model.c_str(), now, slot, x);
    if (x) return *why = util::fmt(i18n::tr("The game doesn't keep a %s in a garage").c_str(), models::vehicleName(s.key).c_str()), false;
    int asked = 0;
    for (int pass = 0; pass < 3; ++pass) {
        int left = 0;
        for (const Kid& k : kidsOf(inv, c.guid)) {
            if (!mods.count(k.item)) continue;
            ++left;
            const int t = wallet::takePart(me, k.guid, k.slot, k.item);
            if (t == 0) ++asked;
            else util::log("garage: %08X in %08X wouldn't come off: %d", k.item, k.slot, t);
            if (!asked && t) {  // the first one already refused: nothing is gone, so it goes back to what it was
                const int back = wallet::swapPart(me, c.guid, slot, now, was, true);
                util::log("garage: back to the %s: %d", c.model.c_str(), back);
                return *why = i18n::tr("The game wouldn't take the old parts off. Nothing was changed"), false;
            }
        }
        if (!left) break;
        for (int t = 0; t < 15; ++t) { pause(0.1); left = 0; for (const Kid& k : kidsOf(inv, c.guid)) left += int(mods.count(k.item)); if (!left) break; }
        util::log("garage: old parts asked off: %d, still on: %d", asked, left);
        if (!left) break;
    }
    return true;
}
// A garage keeps one part a slot, the one in the car's slot table. A stanced car can carry more in the same slot (Camber 4 in the
// table, Camber 13 on top), and the last one is what you see: so for a garage only that one stays, in the table's place.
Saved asGarage(const Saved& s, bool quiet = false) {
    auto slotNow = [](uint32_t p) { const uint32_t k = vshop::slotOf(p); return k ? k : slotOfPart(p); };  // the slot the game puts it in
    Saved g = s;
    std::map<uint32_t, uint32_t> seen;  // slot -> the part that shows, where the table has another one
    for (uint32_t p : s.parts) {
        const uint32_t sl = slotNow(p);
        if (!sl) continue;
        for (const auto& [k, t] : s.slots) if (k == sl && t && t != p) seen[sl] = p;
    }
    if (seen.empty()) return g;
    g.parts.erase(std::remove_if(g.parts.begin(), g.parts.end(), [&](uint32_t p) { const auto it = seen.find(slotNow(p)); return it != seen.end() && it->second != p; }), g.parts.end());
    for (auto& [k, t] : g.slots) if (const auto it = seen.find(k); it != seen.end()) { if (!quiet) util::log("garage: %s: %s shows, not %s", s.name.c_str(), vshop::partName(it->second).c_str(), vshop::partName(t).c_str()); t = it->second; }
    return g;
}
// What stands in the garage is drawn from the game's own record of a car, which the car's item names. The saved car is built out
// of sight, the game makes a record of it as it looks (exact colours and stance too), and the parked car gets that one.
uint32_t lookOf(const Saved& s) {  // 0: no record
    Probe p;
    if (!p.make(s.key)) return 0;
    Saved b = s;
    b.preset = 0;
    for (int k = 0; k < 2; ++k) { restore(p.v, b); pause(0.4); }  // twice, as Get It does: a part can need another one first
    auto worn = [&] { uint32_t b[700]; const int n = ::getVehicleParts(p.v, b, 700); return std::set<uint32_t>(b, b + std::clamp(n, 0, 700)); };
    const std::set<uint32_t> want(s.parts.begin(), s.parts.end());
    std::string miss;
    for (int k = 0; k < 4; ++k) {  // exactly the saved car: what isn't on it goes off, what is missing goes on, until it's the same
        auto now = worn();
        for (uint32_t x : now) if (!want.count(x)) ::removeVehiclePart(p.v, x);
        WAIT(0);
        now = worn();
        for (uint32_t x : s.parts) if (!now.count(x)) ::addVehiclePart(p.v, x);
        pause(0.3);
        now = worn(), miss.clear();
        for (uint32_t x : s.parts) if (!now.count(x)) miss += util::fmt(" %08X %s;", x, vshop::partName(x).c_str());
        if (miss.empty()) break;
    }
    const uint32_t look = vh::invoke<uint32_t>(0xB06B500DCD937238ull, p.v, TRUE);
    util::log("garage: record %08X of %s; not on it:%s", look, s.name.c_str(), miss.empty() ? " nothing" : miss.c_str());
    pause(0.3);
    return look;
}
int g_labItems = 0;  // tests: 1 without wheels and tires, 2 none
Plan planFor(const Saved& s) {  // the parts a garage keeps as items; the rest of the look is in the game's record of the car
    Plan pl;
    std::set<uint32_t> seen;
    std::vector<uint32_t> parts = s.parts;
    for (const auto& [k, p] : s.slots) if (p) parts.push_back(p);
    for (uint32_t p : parts) {
        const uint32_t it = keptAs(p), sl = slotOfPart(p);
        if (g_labItems == 2 || (g_labItems == 1 && (sl == 0x90C4FF07u || sl == 0x5FBD8E4Du || sl == 0x39D5E253u))) continue;
        if (it) { if (seen.insert(it).second) pl.items.push_back({it, p}); }
        else if (seen.insert(p).second) ++pl.notKept;
    }
    return pl;
}
// The work itself, on the worker fiber. The result for the notice: how many items changed, were already so, had no place, failed
struct Done { int changed = 0, same = 0, noPlace = 0, failed = 0; bool saved = false; Plan plan; std::string why; };
// The parked car C (its model already right) gets the saved car's look and parts, then the game saves
void dress(const Ped& me, int inv, const Real& c, const Saved& s, uint32_t look, uint32_t slot, Done* d) {
    uint32_t old[3] = {};
    const int st = wallet::stampCar(me, c.guid, slot, util::joaat(("vehiclespec_" + util::lower(s.model) + "_base_spec_item").c_str()), uint32_t(GetTickCount64() * 2654435761ull) | 1u, look, s.preset ? s.preset : 0xA9A65866u, old);
    util::log("garage: %s names record %08X now; was %08X, %08X, %08X: %d", s.name.c_str(), look, old[0], old[1], old[2], st);
    d->plan = planFor(s);
    for (const auto& [item, part] : d->plan.items) {
        const int x = putItem(me, inv, c.guid, item);
        (x == 0 ? d->changed : x == 1 ? d->same : x == 2 ? d->noPlace : d->failed)++;
        util::log("garage: %s (%08X -> item %08X): %s", vshop::partName(part).c_str(), part, item, x == 0 ? "on" : x == 1 ? "already" : x == 2 ? "no place" : "FAILED");
    }
    util::log("garage: %s into %s spot %d: %d changed, %d already, %d no place, %d failed, %d parts the garage can't keep", s.name.c_str(), c.place.c_str(), c.spot, d->changed, d->same, d->noPlace, d->failed, d->plan.notKept);
    for (int t = 0; t < 40 && !d->saved && !failsafe::nocatDontSaving(); ++t) { if (t) pause(0.25); d->saved = (vh::invoke<BOOL>(0xC558FB942845F764ull) & 0xFF) != 0; }  // no while it's still saving the last one
    { util::log("garage: the game's save: %d", d->saved); }
}
Done putReal(const Real& c, const Saved& saved) {
    const Saved s = asGarage(saved);
    Done d;
    const Ped me = game::me();
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me);
    Rec r;
    if (inv == 0 || inv == -1 || !recOf(inv, c.guid, &r)) { d.why = i18n::tr("That car isn't in your garage any more"); return d; }
    if (!cat().ok) { d.why = i18n::tr("The game's part list couldn't be read"); return d; }
    const uint32_t look = lookOf(s);  // first: without it nothing is touched
    if (!look) { d.why = i18n::tr("The game couldn't make a copy of that car. Nothing was changed"); return d; }
    if (!remodel(me, inv, c, s, &d.why)) return d;
    dress(me, inv, c, s, look, r.u(0x24), &d);
    return d;
}
void sayDone(const Real& c, const Saved& s, const Done& d) {
    if (!d.why.empty()) return util::notify("%s", d.why.c_str());
    util::notify(i18n::tr("%s is in %s now%s%s. If the old car still stands there, drive off and come back.").c_str(), s.name.c_str(), c.place.c_str(), d.saved ? i18n::tr(" and the game saved").c_str() : i18n::tr(": save the game to keep it").c_str(),
                 d.failed ? util::fmt(i18n::tr(" (%d parts didn't take)").c_str(), d.failed).c_str() : "");
}
// A car into a free spot: the game's own purchase puts the car's item there, then it's dressed as above. d.why: nothing was added
// The new car's record says where it's parked, as the game writes it. Only if the cars the game parked itself read that way too.
int parkIt(const Ped& me, const uint64_t guid[2], uint32_t slot, uint32_t item, uint32_t prop) {
    int same = 0, other = 0, seen = 0;
    uint32_t w[40] = {};
    for (const Real& c : g_real) if (!(c.guid[0] == guid[0] && c.guid[1] == guid[1]) && wallet::placeCar(me, c.guid, c.slot, c.item, 0, w) == 0) { ++seen; if (w[0x70 / 4]) (w[0x70 / 4] == c.prop && (w[0x6C / 4] & 32) && (w[0x54 / 4] == c.slot || !w[0x54 / 4]) ? same : other)++; }
    if (other || (seen && !same)) { util::log("garage: parked cars read otherwise here (%d as expected, %d not, of %d): its place isn't written", same, other, seen); return -2; }
    const int r = wallet::placeCar(me, guid, slot, item, prop, w);
    util::log("garage: its place is written: %d (%d cars read as expected); was spot %08X, state %X, property %08X", r, same, w[0x54 / 4], w[0x6C / 4], w[0x70 / 4]);
    return r;
}
Done putNew(const Room& room, const Saved& saved, Real* made) {
    const Saved s = asGarage(saved);
    Done d;
    if (!garageKind(s.key)) { d.why = i18n::tr("Only cars go in your garages"); return d; }
    const Ped me = game::me();
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me);
    if (inv == 0 || inv == -1 || !cat().ok) { d.why = i18n::tr("The game's part list couldn't be read"); return d; }
    const uint32_t item = specOf(s.model);
    bool free = false;
    g_real = scanReal();  // the garages as they are now
    if (const std::string in = alreadyIn(s); !in.empty()) { d.why = util::fmt(i18n::tr("You already have a %s in %s, so there would be two").c_str(), models::vehicleName(s.key).c_str(), in.c_str()); return d; }
    for (const Room& x : scanRooms(item)) free = free || (x.guid[0] == room.guid[0] && x.guid[1] == room.guid[1] && x.slot == room.slot);
    if (!free) { d.why = util::fmt(i18n::tr("The game has no place for a %s there. Nothing was changed").c_str(), models::vehicleName(s.key).c_str()); return d; }
    const uint32_t look = lookOf(s);
    if (!look) { d.why = i18n::tr("The game couldn't make a copy of that car. Nothing was changed"); return d; }
    auto parked = [&]() -> Kid { for (const Kid& k : kidsOf(inv, room.guid)) if (k.slot == room.slot && k.item == item) return k; return {}; };
    int r = wallet::addItemTo(me, item, room.guid, room.slot);
    Kid car;
    for (int t = 0; t < 15 && !car.item; ++t) { pause(0.2); car = parked(); }
    util::log("garage: %s %08X into %s, spot %08X: bought %d, there %d", s.model.c_str(), item, room.place.c_str(), room.slot, r, int(car.item != 0));
    if (!car.item && r != 0) {  // refused, not only late: the game's add request instead
        r = wallet::addItemAt(me, item, room.guid, room.slot, 1);
        for (int t = 0; t < 15 && !car.item; ++t) { pause(0.2); car = parked(); }
        util::log("garage: added %d, there %d", r, int(car.item != 0));
    }
    if (!car.item) { d.why = i18n::tr("The game wouldn't put it in that garage"); return d; }
    Real c;
    c.guid[0] = car.guid[0], c.guid[1] = car.guid[1], c.model = util::lower(s.model), c.key = s.key, c.place = room.place;
    for (const Kid& k : kidsOf(inv, c.guid)) util::log("garage: it came with %08X in %08X", k.item, k.slot);
    const std::vector<Kid> kids = kidsOf(inv, c.guid);
    if (std::none_of(kids.begin(), kids.end(), [](const Kid& k) { return k.slot == 0x23C538BEu; }))  // every parked car has its trunk
        for (uint32_t trunk : {0x53511513u, 0x37055C7Cu, 0xD9F82267u}) if (fitsCar(me, c.guid, trunk)) { const int x = putItem(me, inv, c.guid, trunk); util::log("garage: trunk %08X: %d", trunk, x); if (x < 2) break; }
    c.slot = room.slot, c.prop = room.prop, c.item = item;
    parkIt(me, c.guid, room.slot, item, room.prop);
    dress(me, inv, c, s, look, room.slot, &d);
    if (made) *made = c;
    return d;
}
void sayNew(const std::string& name, const std::string& place, const Done& d) {
    if (!d.why.empty()) return util::notify("%s", d.why.c_str());
    util::notify(i18n::tr("%s is yours now, in %s%s%s").c_str(), name.c_str(), place.c_str(), d.saved ? i18n::tr(". The game saved").c_str() : i18n::tr(". Save the game to keep it").c_str(),
                 d.failed ? util::fmt(i18n::tr(" (%d parts didn't take)").c_str(), d.failed).c_str() : "");
}
int g_parkSlot = 0;       // the saved car being parked
bool carNow(Saved* s);
std::string alreadyIn(const Saved& s, bool fresh) {
    if (fresh || util::now() - g_realAt > 2.0) g_real = scanReal(), g_rooms = scanRooms(specOf("sultan")), g_realAt = util::now();
    for (const Real& c : g_real) if (c.key == s.key) return c.place;
    if (g_owned.count(util::lower(s.model))) return i18n::tr("your registered cars");
    return homesteadHas(s, nullptr) ? i18n::tr("your Homestead house") : std::string();
}
// It's in the garage now, so the one outside goes. Worker fiber.
void outsideGone(Vehicle v) {
    if (!game::exists(v)) return;
    const Ped me = game::me();
    bool wasIn = false;
    for (int seat = -1; seat < 8; ++seat) { const Ped p = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat); if (!game::exists(p)) continue; wasIn = wasIn || p == me; TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE); }
    if (wasIn) { WAIT(0); if (game::vehicle() == v) game::teleport(me, game::offset(v, -2.5f, 0.f, 0.f)); WAIT(150); }
    Entity e(v);
    bool gone = false;
    for (int t = 0; t < 10 && !gone; ++t) { gone = game::deleteEntity(e); if (!gone) WAIT(100); }
    util::log("garage: the car outside is %s", gone ? "gone" : "STILL THERE");
}
void intoRoom(const Room& room, const Saved& s, const Vehicle& from) {
    if (g_putting) return util::notify("Still putting the last one in");
    g_putting = true;
    util::notify("Putting it in your garage...");
    if (!jobs::post("Real garage", [room, s, from] {
            const Done d = putNew(room, s, nullptr);
            if (d.why.empty()) { if (const int sl = slotOfCar(from)) lastGone(sl); outsideGone(from); }
            sayNew(s.name, room.place, d); g_putting = false; g_realAt = -100; })) g_putting = false;
}
bool carNow(Saved* s) {  // the car you're in, as saved
    const Vehicle v = game::vehicle();
    if (isUfo(v)) return util::notify("The UFO can't be saved"), false;
    if (!game::exists(v)) return util::notify("Get in the car first"), false;
    std::string why;
    capture(v, s, &why);
    if (s->name.empty()) s->name = models::vehicleName(game::modelOf(v));
    return true;
}
// Parking a saved car in a garage you own in the game (the car's own page): you pick which free one, and the car outside goes
void parkSaved(int slot) {
    const Saved s = read(slot);
    if (s.empty()) return;
    if (g_putting) return util::notify("Still putting the last one in");
    if (!garageKind(s.key)) return util::notify("Only cars go in the game's garages. It's safe in My Garage");
    g_realAt = -100;
    if (const std::string in = alreadyIn(s); !in.empty()) return util::notify(i18n::tr("You already have a %s in %s").c_str(), models::vehicleName(s.key).c_str(), in.c_str());
    g_rooms = scanRooms(specOf(s.model));
    if (g_rooms.empty()) return util::notify("Every garage of yours is full. It's safe in My Garage");
    g_parkSlot = slot;
    ui::push(g_minePage);
}
void parkRow(ui::Menu& m, int slot) { m.action("Park in a Real Garage", "Puts it in a garage you own in the game, and the game keeps it there.", [slot] { parkSaved(slot); }); }
// The one button: a car you haven't saved is saved, a saved one is brought up to date
void saveRow(ui::Menu& m, bool another) {
    const Vehicle v = game::vehicle();
    const int slot = slotOfCar(v);
    const Saved s = slot ? read(slot) : Saved{};
    if (s.empty() || s.key != game::modelOf(v)) { m.action("Save This Car", "Makes it yours: it's in My Garage with everything on it, for good.", [] { saveNew(); }); return; }
    m.action("Save Changes", util::fmt(i18n::tr("Updates %s in your garage.").c_str(), s.name.c_str()), [slot, s] { store(slot, s.name, false); });
    if (another) m.action("Save as Another Car", "Adds it as a new one. The saved one stays as it is.", [] { saveNew(); });
}
void buildMine(ui::Menu& m) {
    for (const Room& x : g_rooms)
        m.action(x.place, "A free spot. Select to park it there.", [x] { const int i = g_parkSlot; const Saved s = read(i); if (s.empty()) return; ui::pop(); intoRoom(x, s, liveOf(i)); });
    if (g_rooms.empty()) m.info("No free spot", "Every garage of yours is full.");
}
void buildReal(ui::Menu& m) {
    if (util::now() - g_realAt > 2.0) g_real = scanReal(), g_rooms = scanRooms(specOf("sultan")), g_realAt = util::now();
    for (size_t i = 0; i < g_real.size(); ++i) {
        const Real& c = g_real[i];
        m.action(realName(c), util::fmt(i18n::tr("In %s. Select to put one of your saved cars in its place.").c_str(), c.place.c_str()), [i] { g_realPick = int(i); g_roomPick = -1; ui::push(g_pickPage); })
            .val([c] { return c.place; });
    }
    for (size_t i = 0; i < g_rooms.size(); ++i) {
        const Room& x = g_rooms[i];
        m.action("Empty", util::fmt(i18n::tr("A free spot in %s. Select to put a car there.").c_str(), x.place.c_str()), [i] { g_roomPick = int(i); g_realPick = -1; ui::push(g_pickPage); }).val([x] { return x.place; });
    }
    if (g_real.empty() && g_rooms.empty()) m.info("No garages yet", "You get garages from the story, or buy them with the phone.");
}
void buildPick(ui::Menu& m) {
    if (g_roomPick >= 0 && g_roomPick < int(g_rooms.size())) {  // a free spot: nothing is replaced, so nothing is asked
        const Room x = g_rooms[size_t(g_roomPick)];
        m.title = x.place;
        g_rows[g_pickPage].clear();
        if (game::exists(game::vehicle())) m.action("The Car You're In", "With everything on it.", [x] { Saved s; if (!carNow(&s)) return; const Vehicle v = game::vehicle(); ui::pop(); intoRoom(x, s, v); });
        for (int i = 1, most = slots(); i <= most; ++i) {
            const Saved s = read(i);
            if (s.empty() || !garageKind(s.key)) continue;
            g_rows[g_pickPage].push_back({int(m.items.size()), i});
            m.action(s.name, util::fmt(i18n::tr("Puts it in %s.").c_str(), x.place.c_str()), [x, i] { const Saved now = read(i); if (now.empty()) return; ui::pop(); intoRoom(x, now, liveOf(i)); });
        }
        if (m.items.empty()) m.info("No cars yet", "Get in a car, then come back.");
        return;
    }
    if (g_realPick < 0 || g_realPick >= int(g_real.size())) { m.info("No car", ""); return; }
    const Real c = g_real[size_t(g_realPick)];
    const std::string was = realName(c);
    m.title = was;
    g_rows[g_pickPage].clear();
    for (int i = 1, most = slots(); i <= most; ++i) {
        const Saved s = read(i);
        if (s.empty() || !garageKind(s.key)) continue;
        g_rows[g_pickPage].push_back({int(m.items.size()), i});
        m.action(s.name, util::fmt(i18n::tr("Puts it in %s, in place of this %s.").c_str(), c.place.c_str(), was.c_str()), [c, i, s, was] {
            sureOf(util::fmt(i18n::tr("Replace the %s?").c_str(), was.c_str()),
                   util::fmt(i18n::tr("The %s in %s becomes %s, exactly as you saved it, and the game saves. This can't be undone.").c_str(), was.c_str(), c.place.c_str(), s.name.c_str()), [c, i] {
                       if (g_putting) return util::notify("Still putting the last one in");
                       g_putting = true;
                       util::notify("Putting it in your garage...");
                       if (!jobs::post("Real garage", [c, i] { const Saved now = read(i); if (!now.empty()) sayDone(c, now, putReal(c, now)); g_putting = false; g_realAt = -100; })) g_putting = false;
                   });
        });
    }
    if (g_rows[g_pickPage].empty()) m.info("No saved cars yet", "Get in a car, choose Save This Car in My Garage, then come back.");
}
// The saved car you're on, built beside you and turning slowly, so you see your build and not the model's picture (0.6)
Vehicle g_pv;
int g_pvWant = 0, g_pvShown = 0;
double g_pvSince = 0, g_pvLast = 0;
bool g_pvMaking = false;
void previewGone() { if (game::exists(g_pv)) game::deleteEntity(g_pv); g_pv = Vehicle{}; g_pvShown = 0; }
}  // namespace
int nocatPreviewShown() { return game::exists(g_pv) ? g_pvShown : 0; }
void nocatPreviewTick(double now) {
    int want = 0;
    const int page = ui::isOpen() ? ui::currentMenu() : -1;
    if (page >= 0 && (page == g_garage || page == g_swapPage || page == g_pickPage)) for (const auto& [row, slot] : g_rows[page]) if (row == ui::selected()) want = slot;
    if (want != g_pvWant) g_pvWant = want, g_pvSince = now;
    const float dt = float(std::min(0.1, std::max(0.0, now - g_pvLast))); g_pvLast = now;
    if (game::exists(g_pv)) {  // floating beside the menu: held where the camera sees it right of the menu, turning
        const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), r = CAM::GET_GAMEPLAY_CAM_ROT(2);
        const float yaw = r.z * 0.0174533f, pitch = r.x * 0.0174533f, vf = CAM::GET_GAMEPLAY_CAM_FOV() * 0.0174533f * 0.5f, hf = std::atan(std::tan(vf) * 16.f / 9.f);
        const float fx = -std::sin(yaw) * std::cos(pitch), fy = std::cos(yaw) * std::cos(pitch), fz = std::sin(pitch), rx = std::cos(yaw), ry = std::sin(yaw);
        const float ux = ry * fz, uy = -rx * fz, uz = rx * fy - ry * fx;  // right x forward
        const float sx = -0.30f, sy = 0.30f, d = 15.f;  // a little left of the middle, up: beside the menu, above the player
        const float dx = fx + rx * std::tan(hf) * sx + ux * std::tan(vf) * sy, dy = fy + ry * std::tan(hf) * sx + uy * std::tan(vf) * sy, dz = fz + uz * std::tan(vf) * sy;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_pv, Vector3{c.x + dx / len * d, c.y + dy / len * d, c.z + dz / len * d - 0.7f, 0}, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(g_pv, ENTITY::GET_ENTITY_HEADING(g_pv) + dt * 0.42f);  // radians in this game: a turn every 15 s
    }  // a turn every 15 s
    if (g_pvMaking || g_pvShown == g_pvWant || now - g_pvSince < 0.35) return;
    previewGone();
    if (!g_pvWant) return;
    const Saved s = read(g_pvWant);
    if (s.empty()) return;
    g_pvMaking = true;
    const int slot = g_pvWant;
    if (!jobs::post("Garage preview", [s, slot] {
            const Ped me = game::me();
            const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), r = CAM::GET_GAMEPLAY_CAM_ROT(2), at = game::coords(me);
            const float yaw = r.z * 0.0174533f;  // the camera's heading: the car goes ahead of it and a little right, where the menu isn't
            Vector3 pos{at.x - std::sin(yaw) * 7.5f + std::cos(yaw) * 2.5f, at.y + std::cos(yaw) * 7.5f + std::sin(yaw) * 2.5f, at.z, 0};
            (void)c;
            float z = 0; if (game::groundZ(pos, &z)) pos.z = z + 0.4f;
            Vehicle v;
            if (game::loadModel(s.key, 6000) && game::createVehicle(s.key, pos, yaw + 2.6f, &v)) {
                ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
                Saved c2 = s; c2.preset = 0; restore(v, c2);  // as Get It builds it: the kit, then every part, twice
                for (int f = 0; f < 8; ++f) WAIT(0);
                for (int t = 0; t < 2; ++t) { vshop::nocatExactly(v, s.parts); for (int f = 0; f < 4; ++f) WAIT(0); }
                for (int f = 0; f < 30; ++f) WAIT(0);  // on its wheels with the stance before it's held still
                ENTITY::FREEZE_ENTITY_POSITION(v, TRUE); ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
                if (g_pvWant == slot) { g_pv = v; g_pvShown = slot; } else game::deleteEntity(v);
            }
            g_pvMaking = false;
        })) g_pvMaking = false;
}
void nocatKeepTick(double now) { keepTick(now); }
int nocatMenu() {
    if (g_garage >= 0) return g_garage;
    g_garage = ui::create("My Garage", "vehicle_garage");
    g_carPage = ui::create("Garage Car", "vehicle_garage");
    g_swapPage = ui::create("Replace a Car", "vehicle_garage");
    g_sure = ui::create("Are You Sure?", "vehicle_garage");
    g_realPage = ui::create("Your Real Garage", "vehicle_garage");
    g_pickPage = ui::create("Pick Your Car", "vehicle_garage");
    g_minePage = ui::create("Pick a Garage", "vehicle_garage");
    ui::get(g_minePage).rebuild = buildMine;
    ui::get(g_realPage).rebuild = buildReal;
    ui::get(g_pickPage).rebuild = buildPick;
    for (int id : {g_garage, g_carPage, g_swapPage, g_sure, g_realPage, g_pickPage, g_minePage}) ui::get(id).remember = false, ui::get(id).noSearch = true;
    ui::get(g_garage).rebuild = buildGarage;
    ui::get(g_carPage).rebuild = buildCar;
    ui::get(g_swapPage).rebuild = buildSwap;
    ui::get(g_sure).rebuild = buildSure;
    return g_garage;
}
void nocatMineRow(ui::Menu& m) { nocatMenu(); saveRow(m, false); }
void nocatTop(ui::Menu& m) {  // the Mod Shop's first rows
    const Vehicle v = game::vehicle();
    nocatMenu();
    if (game::exists(v)) saveRow(m, true);
    m.link("My Garage", nocatMenu(), "Your saved cars.").val([] { const int n = used(); return n ? util::fmt("%d", n) : std::string(); });
}
// Load Where You Saved (ported_qol_spot.inl): the car you were in, as text, and back. Never a second one of a car you own.
std::string nocatCarText(const Vehicle& v) {
    Saved s;
    std::string why;
    if (!game::exists(v) || isUfo(v) || !capture(v, &s, &why)) return "";
    return util::fmt("%d#", slotOfCar(v)) + encode(s);
}
bool nocatCarBack(const std::string& text, const Vector3& at, float deg, bool drive, std::string* said) {  // worker fiber
    const size_t cut = text.find('#');
    if (cut == std::string::npos) return false;
    const int slot = atoi(text.c_str());
    const Saved s = decode(text.substr(cut + 1));
    if (s.empty()) return false;
    const Ped me = game::me();
    if (game::exists(game::vehicle())) { *said = "you were in one already"; return true; }
    Vehicle v;
    float best = 25.f;
    for (const Vehicle& c : game::nearbyVehicles(40.f, 48)) if (game::exists(c) && game::modelOf(c) == s.key && !(ENTITY::IS_ENTITY_DEAD(c) & 0xFF) && game::dist(game::coords(c), at) < best && !game::exists(VEHICLE::GET_PED_IN_VEHICLE_SEAT(c, -1))) best = game::dist(game::coords(c), at), v = c;
    if (game::exists(v)) *said = s.name + " stood there";
    else {
        if (const std::string in = slot ? std::string() : alreadyIn(s, true); !in.empty()) { *said = s.name + " is in " + in; return false; }
        if (!game::loadModel(s.key, 6000) || !game::createVehicle(s.key, game::vec(at.x, at.y, at.z + 0.3f), deg, &v)) { *said = s.name + " couldn't be made"; return false; }
        Saved c = s;
        c.preset = 0;
        restore(v, c);
        for (int f = 0; f < 8; ++f) WAIT(0);
        for (int t = 0; t < 2; ++t) { vshop::nocatExactly(v, s.parts); for (int f = 0; f < 4; ++f) WAIT(0); }
        came(v, read(slot).key == s.key ? slot : 0, true);
        *said = s.name + " is back";
    }
    if (drive) PED::SET_PED_INTO_VEHICLE(me, v, -1);
    return true;
}
}  // namespace vsaved
