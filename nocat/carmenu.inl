// nocat.menu, (c) 2026 nocat.menu. Use, change and share it with visible credit: see LICENSE.
// The car menu. Everything for your car on its own short pages, from the rows the rest of the
// menu already has (the same row, the same setting, wherever you change it).
// Included at the end of main.cpp; built once every other page exists.
namespace vshop { int nocatShop(); }  // our Mod Shop (modshop.inl), not Kerosene's own page of the same name
namespace vsaved { void nocatMineRow(ui::Menu& m); }
namespace nocat::carmenu {
namespace {
int g_root = -1;
int pageOf(const char* title) { for (int m = 0; m < ui::menuCount(); ++m) if (ui::get(m).title == title) return m; return -1; }
const ui::Item* rowOf(const char* page, const char* label) {
    const int m = pageOf(page);
    if (m < 0) return nullptr;
    for (const ui::Item& it : ui::get(m).items) if (it.label == label || it.key == label) return &it;
    return nullptr;
}
int missing = 0;
void copy(ui::Menu& to, const char* page, const char* label) {  // the row itself: its switch, slider or action, as it is there
    if (const ui::Item* it = rowOf(page, label)) to.items.push_back(*it);
    else { ++missing; util::log("car menu: no row %s on %s", label, page); }
}
void go(ui::Menu& to, const char* label, const char* page, const char* desc) {
    const int m = pageOf(page);
    if (m >= 0) to.link(label, m, desc);
    else { ++missing; util::log("car menu: no page %s", page); }
}
}  // namespace
int root() { return g_root; }
int build() {
    if (g_root >= 0) return g_root;
    g_root = ui::create("Car Menu", "vehicle");
    const int repair = ui::create("Repair & Protection", "vehicle"), tricks = ui::create("Boost & Tricks", "vehicle"), hud = ui::create("Car HUD", "vehicle");
    ui::get(g_root).rebuild = [repair, tricks, hud](ui::Menu& r) {  // looked up when it opens: some pages are made after this one
        go(r, "Spawn a Car", "Vehicle Spawner", "Every vehicle in the game, by class, with its picture.");
        r.link("Mod Shop", vshop::nocatShop(), "Paint, wheels, stance, body, lights, interior and performance. Each part shows on your car as you scroll.");
        if (game::exists(game::vehicle())) vsaved::nocatMineRow(r);
        go(r, "My Garage", "My Garage", "Your saved cars, and your real garage in the game.");
        r.link("Repair & Protection", repair, "Repair, flip, indestructible, auto repair, tyres, seatbelt.");
        r.link("Boost & Tricks", tricks, "Nitrous, horn boost, jumps, flips, drift and flying cars.");
        go(r, "Performance", "Performance", "Engine power, top speed, grip, surface and brakes.");
        go(r, "Car Controls", "Car Controls", "Engine, lights, doors, hazards, locks and more.");
        r.link("Car HUD", hud, "The speedometer and the gear: each one on or off.");
        go(r, "My Music", "My Music", "Your own songs as the car radio, or everywhere you go.");
        go(r, "Key Bindings", "Key Bindings", "Put any of these on a key or a controller combo.");
    };
    ui::Menu& p = ui::get(repair);
    copy(p, "Vehicle", "Instant Repair"); copy(p, "Vehicle", "Flip Upright"); copy(p, "Protection & Repair", "Indestructible");
    copy(p, "Protection & Repair", "Tank Mode"); copy(p, "Protection & Repair", "Auto Repair"); copy(p, "Protection & Repair", "Fix Tyres"); copy(p, "Vehicle", "Always Wear Seatbelt");
    ui::Menu& t = ui::get(tricks);
    copy(t, "Vehicle Modifications", "Unlimited Nitrous"); copy(t, "Driving Extras", "Horn Boost"); copy(t, "Driving Extras", "Boost Strength");
    go(t, "Vehicle Jump", "Vehicle Jump", "Hop your car into the air on a key.");
    copy(t, "Driving Extras", "Barrel Roll"); copy(t, "Driving Extras", "Backflip"); copy(t, "Driving Extras", "Front Flip"); copy(t, "Driving Extras", "Auto Flip");
    copy(t, "Driving Extras", "Drift Mode"); copy(t, "Driving Extras", "Cruise Control");
    copy(t, "Car Controls", "Flying Car"); copy(t, "Car Controls", "Flying Speed");
    ui::get(hud).rebuild = [](ui::Menu& h) {
        go(h, "Speedometer", "Speedometer", "The round gauge beside the map: on or off, and how it looks.");
        go(h, "HUD Widgets", "HUD Widgets", "Every other piece on the screen, each on its own switch.");
    };
    if (const int sp = pageOf("Vehicle Spawner"); sp >= 0) {  // the cars first, as every menu has them; its settings on a page of their own, last
        const int opts = ui::create("Spawn Options", "vehicle_spawner");
        auto before = ui::get(sp).rebuild;
        ui::get(sp).rebuild = [before, opts](ui::Menu& m) {
            if (before) before(m);
            std::vector<ui::Item> cars, settings;
            for (const ui::Item& it : m.items) (it.type == ui::Type::Link || it.label.rfind("Search", 0) == 0 || it.label.rfind("Spawn by", 0) == 0 ? cars : settings).push_back(it);
            m.items = cars;
            ui::get(opts).items = settings;
            m.link("Spawn Options", opts, "Spawn inside, where it appears, no trackers, no key, the spawn limit, and deleting what you spawned.");
        };
    }
    util::log("car menu: built, %d rows or pages not found", missing);
    return g_root;
}
}  // namespace nocat::carmenu
