// Zombie City Survival: a run is played with nothing but what it gives you. Included by ported_survive.cpp. Before the city loads, every switch of the menu
// that helps, moves or changes you, the people, the time or the sky goes off by its own change code, as if you had done it; when you're home again each is
// put back the same way. Meanwhile Remember Options stands still and no settings file is written, so what's saved is what you had: after a crash the next
// start has it all. What's only look, sound, camera, controller or keys stays as it is, and can be changed in a run too.
template <size_t N> bool in(const char* const (&list)[N], const std::string& s) { return std::any_of(list, list + N, [&](const char* k) { return s == k; }); }
// Pages that stay as they are and can be used in a run.
constexpr const char* kOpenPages[] = {"Appearance", "Theme Studio", "Color", "Every Part", "Part", "HUD Widgets", "HUD Widget", "Hotkeys", "Key Bindings", "Key Binding", "About", "Controller Rumble", "First Person",
    "Always Show", "Crosshair", "Info Panel", "Colours & Style", "Recording & Capture", "Hits & Tracers", "Street Names", "Photo Look", "Screen Filters", "Map & Minimap", "Speedometer", "Tachometer & HUD", "Car HUD", "My Music", "Radio Wheel",
    "Search All", "Favorites", "Organize Favorites", "Favorite", "Main Menu", "Blip Look"};
// Pages that stay as they are, but wait until you're out: your looks, your cars, your places, the menu's own business.
constexpr const char* kKeptPages[] = {"Settings", "Survival Settings", "Advanced", "Diagnostics", "Addons", "Addon Settings", "Addon Limits", "Addon Hotkeys", "Workshop", "Workshop Settings", "Workshop Item", "Installed", "Themes", "Updates", "Restore Character (Failsafe)",
    "Wardrobe", "Wardrobe Options", "Clothing", "Outfits", "Hair & Body", "Face & Hair", "Skin", "Skin Tone", "Tan", "Wetness & Sweat", "Active Layers", "Presets", "Body Shape", "Body Values", "Bounce", "Clothes Fit", "Face Shape", "Body Layers", "Wearing Now",
    "Extra Pieces", "Character Looks", "Undress", "Fix Character", "Category", "Model Changer", "Choose a Model", "While You're a Model", "Jason & Lucia", "Cash & Bank", "Training Levels",
    "Mod Shop", "Mod Shop Part", "Mod Shop Shelf", "Stance", "Extreme Stance", "Suspension", "Paint", "Vehicle Modifications", "Drivetrain & Sound", "Automatic", "Controller & Keyboard", "Differential Lock", "Downshift Pops", "Exhaust & Limiter", "Launch Control",
    "Manual & Clutch", "Range & Engine Brake", "Stability Control (ESC)", "Traction Control (TCS)", "Upshift Pops", "Vehicle Equipment", "Engine Swap", "Dyno", "Handling", "Fuel & Keys", "Car Controls", "Doors & Windows", "Radio, Plate & Magnet", "Realistic Crashes",
    "My Garage", "Your Real Garage", "Garage Car", "Spawn Options", "Parts for This Vehicle", "Slot", "Wheels & Tires", "Unlocks", "Unlock Items", "Shop Unlocks", "Collectibles", "Collectible Spots", "Easter Eggs", "All Easter Eggs", "Map Pins", "Saved Scene", "Saved Scenes",
    "Criminal Profile", "Saved NPC"};
// Single rows of other pages that stay; the first group can be used in a run too.
constexpr const char* kOpenRows[] = {"Leave Survival", "Zombie City Survival", "Turn Everything Off", "Language", "Draw in Game Frame", "Clean Recording Mode", "Field of View", "First Person Field of View", "Keep Aim Zoom", "Screen Tint", "Tint Strength", "Cinema Bars", "Bodycam", "Mute When Tabbed Out",
    "No AFK Camera", "Compare Guns", "No Auto-Holster", "Keep Music Playing", "Headphones Back On", "Hide Weapons You Carry", "Hide Carried Guns", "Unload Kerosene"};
constexpr const char* kKeptRows[] = {"Load Where You Saved", "Faster Start", "Stay Clean", "Leave the Engine Running", "Turn Signals Follow the GPS", "Brake Lights When Stopped", "No Car Alarms", "Car Prompts by Themselves", "Let Go of Stuck Weather", "Timed Weather Ends Properly",
    "Phone Guard", "Hotel Fast Travel", "Zombie World", "Zombie City", "Don't Save"};
// On by themselves in the menu, so not found by what differs from its default: these go off too.
constexpr const char* kOffToo[] = {"Defend You", "Back Up Your Shots", "Ride With You", "Keep Up", "Car Prompts", "No Honking Behind You"};
// Numbers and lists that do something by themselves, and what they are when they do nothing.
struct Plain { const char* key; ui::Type type; float is; };
constexpr float kDefault = -12345.f;  // what the row has when nobody touched it
constexpr Plain kPlain[] = {{"Aimbot", ui::Type::List, 0}, {"Impact Effect", ui::Type::List, 0}, {"Run Speed", ui::Type::Float, 1}, {"Swim Speed", ui::Type::Float, 1}, {"Health Recharge", ui::Type::Float, 1}, {"Stamina Drain", ui::Type::Float, 1}, {"Stamina Recharge", ui::Type::Float, 1},
    {"Damage You Take", ui::Type::Float, 1}, {"Your Melee Damage", ui::Type::Float, 1}, {"Your Bullet Damage", ui::Type::Float, 1}, {"People's Walk Speed", ui::Type::Float, 1}, {"Giant", ui::Type::Float, 1}, {"Drunk", ui::Type::Int, 0}, {"Game Speed", ui::Type::Float, 1},
    {"Slow Motion Preset", ui::Type::List, 0}, {"Freeze Time In Menu", ui::Type::List, 0}, {"Gravity", ui::Type::List, 0}, {"Slow Health Regen", ui::Type::List, 0}, {"Everyone Near You", ui::Type::List, 0}, {"Traffic Density", ui::Type::List, kDefault},
    {"Pedestrian Density", ui::Type::List, kDefault}, {"Length of a Day", ui::Type::List, kDefault}, {"Longer Sunsets", ui::Type::List, 0}, {"Sea", ui::Type::List, kDefault}, {"Rain", ui::Type::List, 0}, {"Wind", ui::Type::List, 0}, {"Water Level", ui::Type::Float, 0}, {"Traffic Plow", ui::Type::List, 0},
    {"Magnet Car", ui::Type::List, 0}, {"Car Weapon", ui::Type::List, 0}, {"Jet Blast", ui::Type::List, 0}, {"Ambushes", ui::Type::List, 0}, {"Spread", ui::Type::Int, 100}, {"Bloom While Firing", ui::Type::Int, 100}, {"Bloom per Shot", ui::Type::Int, 100}, {"Bloom Recovery", ui::Type::Int, 100}};


enum Shelf { kOpen, kKept, kPlay };  // yours at any time; stays as it is, but waits; off for the run
Shelf shelfOf(int page, const ui::Item& it) {
    if (in(kOpenRows, it.key)) return kOpen;
    if (in(kKeptRows, it.key)) return kKept;
    const std::string& t = ui::get(page).title;
    return in(kOpenPages, t) ? kOpen : in(kKeptPages, t) ? kKept : kPlay;
}
struct Set { int page, nth; std::string key; ui::Type type; float was, off; };  // nth: the second row of that name on its page is 1
struct Clean {
    enum Step { kNothing, kReady, kQuiet, kTaking, kSettling, kClean, kGiving, kChecking, kEnding } step = kNothing;
    double since = 0, hold = 0, look = 0;
    size_t at = 0;
    std::vector<Set> sets, all, open;  // what is off for the run; every row that's kept between sessions, as it was; the ones you may change
} g_clean;
bool usable(const ui::Item& it) { return it.type == ui::Type::Toggle ? it.b != nullptr : it.type == ui::Type::Float ? it.f != nullptr : it.type == ui::Type::Int || it.type == ui::Type::List ? it.i != nullptr : false; }
float valueOf(const ui::Item& it) { return it.type == ui::Type::Toggle ? float(*it.b) : it.type == ui::Type::Float ? *it.f : float(*it.i); }
ui::Item* rowOf(const Set& s) {  // looked up each time: a page that is built anew has new rows
    if (s.page < 0 || s.page >= ui::menuCount()) return nullptr;
    int n = 0;
    for (ui::Item& it : ui::get(s.page).items) if (it.type == s.type && it.key == s.key && usable(it) && n++ == s.nth) return &it;
    return nullptr;
}
bool same(float a, float b) { return std::fabs(a - b) < 1e-4f; }
bool put(const Set& s, float v, bool run = true) {  // true: it had another value
    ui::Item* it = rowOf(s);
    if (!it || same(valueOf(*it), v)) return false;
    if (s.type == ui::Type::Toggle) *it->b = v != 0.f; else if (s.type == ui::Type::Float) *it->f = v; else *it->i = int(std::lround(v));
    if (run && it->fn) { const auto fn = it->fn; fn(); }  // a copy: it may build its page anew
    return true;
}
const std::vector<std::wstring>& cleanFiles() { static const std::vector<std::wstring> f = [] { std::vector<std::wstring> v; for (const wchar_t* n : {L"settings.ini", L"training.ini", L"state.ini"}) v.push_back(util::dataDir() + n); return v; }(); return f; }
void cleanLook() {  // every row of the menu, once: what it is now, and what it is when it does nothing
    g_clean.sets.clear(), g_clean.all.clear(), g_clean.open.clear();
    std::set<const void*> seen;
    std::map<std::pair<int, std::string>, int> names;
    remember::nocatEach([&](int page, ui::Item& it, bool kept, bool other, float def) {
        if (!usable(it) || it.badge == ui::Badge::NA) return;
        const Shelf shelf = shelfOf(page, it);
        Set s{page, names[{page * 8 + int(it.type), it.key}]++, it.key, it.type, valueOf(it), 0.f};
        if (shelf == kOpen) { g_clean.open.push_back(s); return; }
        if (kept) g_clean.all.push_back(s);
        if (shelf == kKept) return;
        const void* at = it.type == ui::Type::Toggle ? (const void*)it.b : it.type == ui::Type::Float ? (const void*)it.f : (const void*)it.i;
        if (!seen.insert(at).second) return;  // the same thing on a second page
        if (it.type == ui::Type::Toggle) {
            if (!*it.b || (kept && !other && !in(kOffToo, it.key))) return;  // on by itself and does nothing alone
        } else {
            const Plain* p = std::find_if(std::begin(kPlain), std::end(kPlain), [&](const Plain& q) { return it.key == q.key && it.type == q.type; });
            if (p != std::end(kPlain) && p->is != kDefault) s.off = p->is;
            else if (kept) s.off = other ? def : s.was;
            else return;
            if (same(s.was, s.off)) return;
        }
        g_clean.sets.push_back(s);
    });
}
void bodyPlain() {  // whatever a switch may have left on you
    const Ped me = game::me();
    if (!alive(me)) return;
    ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE), ENTITY::SET_ENTITY_CAN_BE_DAMAGED(me, TRUE);
    PED::SET_PED_CAN_RAGDOLL(me, TRUE);
    g_guard = false;
}
void cleanTo(Clean::Step s) { g_clean.step = s, g_clean.since = util::now(), g_clean.at = 0; }
void cleanBegin() { g_clean = Clean{}; cleanTo(Clean::kReady); }
void cleanEnd() { if (g_clean.step == Clean::kNothing) return; cleanTo(g_clean.step <= Clean::kQuiet ? Clean::kEnding : Clean::kGiving); }
bool cleaned() { return g_clean.step == Clean::kClean; }
bool cleanGone() { return g_clean.step == Clean::kNothing; }
void cleanTick(double now) {  // the menu's own fiber: a few rows a tick, and never more than the worker can take
    Clean& c = g_clean;
    if (c.step == Clean::kNothing) return;
    if (c.step > Clean::kQuiet && c.step != Clean::kEnding && (now >= c.hold || c.hold - now > 20.0)) c.hold = now + 5.0, util::holdFiles(cleanFiles(), 60.0);
    const auto some = [&](const auto& one, size_t n) {  // true: all of them done
        const double from = msNow();
        util::g_nocatHush = true;
        for (int i = 0; i < 12 && c.at < n && jobs::queued() < 8 && msNow() - from < 3.0; ++i) one(c.at++);
        util::g_nocatHush = false;
        return c.at >= n;
    };
    const auto settled = [&](double most) { return (!jobs::busy() && now - c.since > 0.25) || now - c.since > most; };
    switch (c.step) {
    case Clean::kReady:
        remember::nocatFreeze(true);  // what you have now is written first, then it stands still
        cleanTo(Clean::kQuiet);
        break;
    case Clean::kQuiet:
        for (const std::wstring& f : cleanFiles()) if (util::nocatPending(f) && now - c.since < 4.0) return;
        c.hold = now + 5.0, util::holdFiles(cleanFiles(), 60.0);
        freecam::ghost(false), freecam::setActive(false), spooner::off();
        cleanLook();
        cleanTo(Clean::kTaking);
        break;
    case Clean::kTaking:
        if (!some([&](size_t i) { put(c.sets[i], c.sets[i].off); }, c.sets.size())) return;
        cleanTo(Clean::kSettling);
        break;
    case Clean::kSettling: {
        if (!settled(2.5)) return;  // whatever comes later is put off again below
        if (jobs::busy()) util::log("survive: \"%s\" still at work, no waiting for it", jobs::current());
        std::string names;
        for (const Set& s : c.sets) { put(s, s.off, false); names += (names.empty() ? "" : ", ") + s.key; }  // one that switched another on again
        noclip::off();
        bodyPlain();
        util::log("survive: %zu of the menu's settings wait until you're out: %s", c.sets.size(), names.empty() ? "none" : names.c_str());
        cleanTo(Clean::kClean);
        break;
    }
    case Clean::kClean:  // something else that switches one on again: off
        if (now < c.look && c.look - now < 2.0) return;
        c.look = now + 0.5;
        util::g_nocatHush = true;
        for (const Set& s : c.sets) if (put(s, s.off)) util::log("survive: %s was on again: off", s.key.c_str());
        util::g_nocatHush = false;
        break;
    case Clean::kGiving:
        if (!some([&](size_t i) { put(c.sets[i], c.sets[i].was); }, c.sets.size())) return;
        cleanTo(Clean::kChecking);
        break;
    case Clean::kChecking: {
        if (!settled(8.0)) return;
        int late = 0;
        util::g_nocatHush = true;
        for (const std::vector<Set>* l : {&c.sets, &c.all}) for (const Set& s : *l) if (jobs::queued() < 24 && put(s, s.was)) ++late, util::log("survive: %s put back a second time", s.key.c_str());
        for (const std::vector<Set>* l : {&c.sets, &c.all}) for (const Set& s : *l) put(s, s.was, false);
        util::g_nocatHush = false;
        util::log("survive: %zu of the menu's settings are back, %d of them at the second try", c.sets.size(), late);
        cleanTo(Clean::kEnding);
        break;
    }
    case Clean::kEnding: {
        remember::nocatFreeze(false);
        util::holdFiles(cleanFiles(), 0.0);
        util::g_nocatHush = true;
        for (const Set& s : c.open) if (ui::Item* it = rowOf(s); it && !same(valueOf(*it), s.was) && it->fn) { const auto fn = it->fn; fn(); }  // changed in the run: now it can be saved
        util::g_nocatHush = false;
        settingsm::save();
        c = Clean{};
        break;
    }
    default: break;
    }
}
void cleanDrop() {  // the menu goes away this moment: the values back, and nothing of the run may be written
    if (g_clean.step > Clean::kQuiet && g_clean.step != Clean::kEnding) for (const Set& s : g_clean.sets) put(s, s.was, false);
    if (g_clean.step >= Clean::kQuiet && g_clean.step != Clean::kEnding) util::holdFiles(cleanFiles(), 60.0);
    g_clean = Clean{};
}
bool refusedRow(const ui::Item& row) {
    if (row.type == ui::Type::Link) return false;  // you can look anywhere
    if (row.ref) {  // a copy on Favorites, Search All or a key: its own page decides
        int at = -1;
        const int page = ui::findRef(*row.ref, &at, nullptr);
        return page < 0 || at < 0 || shelfOf(page, ui::get(page).items[size_t(at)]) != kOpen;
    }
    for (int i = 0; i < ui::menuCount(); ++i) {
        const ui::Menu& m = ui::get(i);
        if (m.items.empty() || std::less<const ui::Item*>()(&row, m.items.data()) || !std::less<const ui::Item*>()(&row, m.items.data() + m.items.size())) continue;
        return m.copies ? bool(row.thing) : shelfOf(i, row) != kOpen;
    }
    return !in(kOpenRows, row.key);
}
