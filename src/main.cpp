// Kerosene - entry point. Two script fibers: the UI fiber (input, menu, per-frame features, HUD) never
// waits; the worker fiber (jobs.cpp) runs anything that has to wait for the game. Only one copy of Kerosene runs a
// game (instance.cpp): any other copy's UI fiber waits in instance::waitForTurn and does nothing.
#include "kerosene.h"
namespace nocat::ported_zworld { void cover(double now); }  // Zombie World
namespace nocat::ported_qol { int page(); }
namespace nocat::ported_play { void install(); void tick(double now); }
namespace nocat::ported_drive { void install(); void tick(double now); }
namespace nocat::ported_modes { void install(); void tick(double now); }
namespace nocat::ported_world { void install(); void tick(double now); }
namespace nocat::ported_pins { void install(); void tick(double now); }
namespace nocat::ported_trains { void install(); void tick(double now); }
namespace nocat::ported_engines { void install(); void tick(double now); }
namespace nocat::ported_fight { void install(); void tick(double now); }
namespace nocat::ported_extra { void install(); void tick(double now); }
namespace nocat::ported_photo { void install(); void tick(double now); }
namespace nocat::ported_power { void install(); void tick(double now); }
namespace nocat::ported_stance { void install(); void tick(double now); }
namespace nocat::ported_radio { void install(); void tick(double now); }
namespace nocat::ported_scene { void install(); void tick(double now); }
namespace nocat::ported_snow { void install(); void tick(double now); }
namespace nocat::ported_chaos { void install(); void tick(double now); }
namespace nocat::ported_looks { void install(); void tick(double now); }
namespace nocat::ported_wear { void install(); void tick(double now); }
namespace nocat::ported_tune { void install(); void tick(double now); }
namespace nocat::ported_stunts { void install(); void tick(double now); }
namespace nocat::ported_rescue { void install(); void tick(double now); }
namespace nocat::ported_people { void install(); void tick(double now); }
namespace nocat::ported_route { void install(); void tick(double now); }
namespace nocat::ported_screen { void install(); void tick(double now); }
namespace nocat::ported_feel { void install(); void tick(double now); }
namespace nocat::ported_storm { void install(); void tick(double now); }
namespace nocat::ported_ball { void install(); void tick(double now); }
namespace nocat::ported_flight { void install(); void tick(double now); }
namespace nocat::ported_stunts2 { void install(); void tick(double now); }
namespace nocat::ported_funbits { void install(); void tick(double now); }
namespace nocat::ported_padhud { void install(); void tick(double now); }
namespace nocat::ported_views { void install(); void tick(double now); }
namespace nocat::ported_corefix { void install(); void tick(double now); }
namespace nocat::ported_better { void install(); void tick(double now); }
namespace nocat::ported_zworld { void install(); void tick(double now); }
namespace nocat::ported_darkcity { void install(); void tick(double now); }
namespace nocat::ported_zattack { void install(); void tick(double now); }
namespace nocat::ported_zplace { void install(); void tick(double now); }
namespace nocat::ported_heatfix { void install(); void tick(double now); }
namespace nocat::ported_allpads { void install(); void tick(double now); }
namespace nocat::ported_picture { void install(); void tick(double now); }
namespace nocat::ported_skybase { void install(); void tick(double now); }
namespace nocat::ported_survive { void install(); void tick(double now); }
namespace nocat::ported_tidy { void install(); void tick(double now); }
namespace nocat::ported_mults { void install(); void tick(double now); }
namespace nocat::ported_qol { void install(); void tick(double now); }
namespace nocat::gearhint { void draw(double now); }
namespace nocat::powershare { void tick(double now); }
namespace nocat::wip { void hide(); }
namespace nocat::extrasv { int buildVehicleMenu(); int buildWorldMenu(); void tick(double now); }
namespace nocat::extrasn2 { int buildFunMenu(); int buildVisionMenu(); void tick(double now); }
namespace nocat::ported { void tick(double now); }
namespace nocat::nearcar { void tick(double now); }
namespace nocat::collect { int buildMenu(); }
namespace nocat::unlockall { int buildMenu(int itemsPage, int wardrobePage, int weaponsPage, int collectPage); }
namespace nocat::unlocks { void tick(double now); }
namespace nocat::extrasn { int buildVisionMenu(); int buildRadioMenu(); void tick(double now); }
namespace nocat::extrasu { int buildReplayMenu(); int buildRoadMenu(); int buildTrickMenu(); int buildPresetMenu(); void tick(double now); }
namespace nocat::extrasm { int buildDrivingMenu(); void beltRow(ui::Menu& m); int buildShowMenu(); int buildMoveMenu(); int buildCrowdMenu(); int buildTimeMenu(); void tick(double now); }
namespace nocat::extrasp { int buildPlayerMenu(); int buildWeaponMenu(); void tick(double now); }
namespace nocat::carmenu { int build(); int root(); }
namespace vsaved { void nocatPreviewTick(double now); int nocatPreviewShown(); }
namespace nocat::camfov { void rows(ui::Menu& m); void tick(double now); void shutdown(); }
namespace nocat { extern bool g_noIdleCam; void idleCamTick(double now); }
#include "surface_grip.h"
#include "drivetrain.h"

#include <chrono>

HMODULE g_module = nullptr;
bool g_unloaded = false;

// The version, where update.bat and install.bat /list read it from Kerosene.asi without loading it (older builds are
// read by their "v<version>" string). Kept in the file by the linker's /include below.
extern "C" {
extern const char kerosene_version_marker[];
const char kerosene_version_marker[] = "KEROSENE-VERSION:" KEROSENE_VERSION_STRING ":";
}
#ifdef _MSC_VER
#pragma comment(linker, "/include:kerosene_version_marker")
#endif

namespace {
// ---- Per-frame timings (0.11.1, settings.ini perf_log=1) -------------------------------------------------------------
// What each of Kerosene's per-frame steps costs on the game's script thread, logged every 10 s (ViceHook.log, "perf:"):
// the whole frame's average and worst, and the five steps that took the most. Off: nothing is timed (one flag read a step).
namespace perf {
bool g_on = false;
struct Step { const char* name; double sum, worst; };
Step g_steps[64];
int g_count = 0;
double g_frameSum = 0, g_frameWorst = 0, g_since = -1;
int g_frames = 0;
std::chrono::steady_clock::time_point g_frameStart;
void addMs(const char* name, double ms) {
    for (int i = 0; i < g_count; ++i)
        if (g_steps[i].name == name) {
            g_steps[i].sum += ms;
            g_steps[i].worst = std::max(g_steps[i].worst, ms);
            return;
        }
    if (g_count < 64) g_steps[g_count++] = {name, ms, ms};
}
void add(const char* name, std::chrono::steady_clock::time_point t0) {
    addMs(name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}
void frameStart() { if (g_on) g_frameStart = std::chrono::steady_clock::now(); }
void frameEnd(double now) {
    if (!g_on) return;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_frameStart).count();
    g_frameSum += ms;
    g_frameWorst = std::max(g_frameWorst, ms);
    ++g_frames;
    if (g_since < 0) g_since = now;
    if (now - g_since < 10.0 || g_frames == 0) return;
    Step top[5] = {};
    for (int i = 0; i < g_count; ++i) {
        Step s = g_steps[i];
        for (int k = 0; k < 5; ++k)
            if (!top[k].name || s.sum > top[k].sum) std::swap(s, top[k]);
    }
    std::string line;
    for (const Step& t : top)
        if (t.name) line += util::fmt("%s%s %.3f ms avg, %.2f worst", line.empty() ? "" : "; ", t.name, t.sum / g_frames, t.worst);
    util::log("perf: %d frames in %.0f s (%.1f a second): Kerosene %.3f ms a frame on average, %.2f ms at worst. Most: %s", g_frames,
              now - g_since, g_frames / (now - g_since), g_frameSum / g_frames, g_frameWorst, line.c_str());
    g_count = 0;
    g_frameSum = g_frameWorst = 0;
    g_frames = 0;
    g_since = now;
}
}  // namespace perf
#define PERF(name, call) \
    do { \
        if (!perf::g_on) { call; break; } \
        const auto perfT0_ = std::chrono::steady_clock::now(); \
        call; \
        perf::add(name, perfT0_); \
    } while (0)

// The menu (0.11.0 reorganized): eleven pages on one screen, in the order they're reached for. Player holds what's about
// you (Wardrobe, Model Changer and Animations too), Vehicle what's about the car you're in, Teleport every way to move
// yourself, Spawner every way to make someone or something appear, World the world (Time & Weather too). Each feature
// is in one place; Addons shows only while there's an addon.
void buildMenus() {
    const int home = ui::create("Main Menu", "main_menu");  // id 0: where the menu opens
    const int wardrobeM = wardrobe::buildMenu();
    WAIT(0);
    const int animsM = anims::buildMenu();
    const int modelChangerM = peds::buildMenu();
    WAIT(0);
    const int playerM = player::buildMenu(wardrobeM, modelChangerM, animsM);
    const int weaponsM = weapons::buildMenu();
    WAIT(0);
    const int vehicleM = vehicles::buildOptions();
    WAIT(0);
    const int radioM = music::buildMenu();
    const int locs = locations::buildMenu();
    const int teleportM = bookmarks::buildMenu();
    WAIT(0);
    const int vspawner = vehicles::buildSpawner();
    WAIT(0);
    const int guardsM = bodyguards::buildMenu();
    const int spawnerM = ui::create("Spawner", "spawner");
    const int timeM = world::buildTime();
    const int worldM = world::buildWorld(timeM);
    const int npcM = npc::buildMenu();
    const int visualsM = visuals::buildMenu();
    WAIT(0);
    const int creator = freecam::buildMenu();
    WAIT(0);
    const int spoonerM = spooner::buildMenu();
    WAIT(0);
    const int sandboxM = sandbox::buildMenu();
    WAIT(0);
    ui::get(vehicleM).link("Car Controls", nocat::extrasv::buildVehicleMenu(), "Engine, lights, doors, hazards, locks, invisible and flying cars, and cars that come to you.");
    ui::get(worldM).link("Chaos & Extras", nocat::extrasv::buildWorldMenu(), "Nuke the waypoint, clear out everyone near, lightning, trains, boats, city lights and the sea.");
    nocat::extrasm::beltRow(ui::get(vehicleM));
    ui::get(vehicleM).link("Driving Extras", nocat::extrasm::buildDrivingMenu(), "Drift, horn boost, cruise control, driving on water and stunts.")
        .link("Car Show & Weapons", nocat::extrasm::buildShowMenu(), "Rainbow paint, underglow, guns and rockets on your car, mines and an EMP.");
    ui::get(sandboxM).link("More Fun", nocat::extrasn2::buildFunMenu(), "Hulk, chaos mode, pets, tsunami, flamethrower, lightning gun, abduction beam, a chauffeur and a SWAT helicopter.");
    ui::get(visualsM).link("More Vision", nocat::extrasn2::buildVisionMenu(), "Night vision, screen effects and loot ESP.");
    const int itemsM = items::buildMenu(), unlockM = nocat::unlockall::buildMenu(itemsM, wardrobeM, weaponsM, nocat::collect::buildMenu());
    nocat::wip::hide();
    {  // nocat.menu: the car menu, right after Vehicle on the main menu
        const int carM = nocat::carmenu::build();
        ui::Menu& top = ui::get(0); top.link("Car Menu", carM, "Everything for your car on one page: spawn, Mod Shop, garage, repair, boost, tricks and the car HUD.");
        for (size_t i = 0; i + 1 < top.items.size(); ++i) if (top.items[i].label == "Vehicle") { std::rotate(top.items.begin() + long(i) + 1, top.items.end() - 1, top.items.end()); break; }
    }
    ui::get(worldM).link("Visions & Screen", nocat::extrasn::buildVisionMenu(), "Skipped cutscenes, the water level and interiors near you.");
    ui::get(vehicleM).link("Radio, Plate & Magnet", nocat::extrasn::buildRadioMenu(), "Tracks and stations, your own plate text, and cars that fly to you.");
    ui::get(creator).link("Replay & Ghost", nocat::extrasu::buildReplayMenu(), "Rewind the last seconds, film a replay, and race the ghost of your best lap.");
    ui::get(vehicleM).link("Convoy & Chase", nocat::extrasu::buildRoadMenu(), "Cars that follow you, a chase with levels, and traffic that gets out of the way.")
        .link("Stunts & Portals", nocat::extrasu::buildTrickMenu(), "Ramps, portals, slow motion on near misses, and your records.");
    ui::get(worldM).link("Crowd & Battles", nocat::extrasm::buildCrowdMenu(), "Gangs that come for you, street wars, air strikes, slippery roads and what everyone around you does.")
        .link("Time & Screen", nocat::extrasm::buildTimeMenu(), "How long a day lasts, your PC's clock, screen tints and cinema bars.");
    ui::get(playerM).link("Getting Around", nocat::extrasm::buildMoveMenu(), "Grapple, skydive, through walls, onto roofs and slow motion while you aim.");
    ui::get(playerM).link("Player Extras", nocat::extrasp::buildPlayerMenu(), "Jetpack and other things the game never lets you do.");
    ui::get(weaponsM).link("Gun Extras", nocat::extrasp::buildWeaponMenu(), "Teleport Gun, Nuke Gun, Delete Gun and Heal Gun.");
    const int mission = world::buildMission();
    WAIT(0);
    const int addonsM = addons::buildMenu();
    const int workshopM = workshop::buildMenu();  // 0.13.5
    hud::buildMenu();                             // 0.13.5: Settings > HUD Widgets (linked by settingsm)
    const int settingsM = settingsm::buildMenu();
    ui::get(settingsM).link("Presets & Tools", nocat::extrasu::buildPresetMenu(), "Save everything that's on as a preset and bring it back with one press, and look up what's in front of you.");
    const int favoritesM = favorites::buildMenu();  // 0.13.0
    const int searchM = search::buildMenu();        // 0.13.0: last, so every page it searches exists
    (void)locs;

    ui::get(spawnerM)
        .link("Vehicle Spawner", vspawner, "Every vehicle by category, with police, coast guard, military and taxi "
              "versions. Spawn inside, no trackers, despawn the previous one.")
        .link("Ped Spawner", peds::spawnerMenu(), "Any ped in front of you: story characters, police, gangs, animals, by "
              "category or by name, and dressed as you like.")
        .link("Bodyguards", guardsM, "Armed guards that follow you, ride with you and fight anyone who comes for you.")
        .link("Spawn by Hash", hashspawn::buildMenu(), "Spawn anything by hash or name: vehicles, peds, objects, "
              "clothing, vehicle parts, weapons and presets. Ctrl+V pastes.",
              [] { hashspawn::preset(hashspawn::kAuto); })
        .markNew("0.12.0")
        .link("Item Spawner", itemsM, "Put any item in your inventory: STAKS cards, treasures, "
              "magazines, story items, food, tools and more. Missing Only shows what you missed.")
        .markNew("0.13.0");
    nocat::camfov::rows(ui::get(creator));
    ui::get(creator)
        .toggle("No AFK Camera", &nocat::g_noIdleCam, "Stops the slow cinematic view the game switches to when you don't touch anything for a while.")
        .toggle("Clean Recording Mode", &ui::settings.cleanMode,
                "For recording: while the menu is closed, Kerosene draws nothing on screen. Hotkey in Settings > "
                "Hotkeys.")
        .noSave();  // always starts off, so a fresh game never hides the menu's notifications
    settingsm::hotkeyRow(ui::get(creator), ui::Hotkey::CleanMode, "Clean Recording Hotkey");
    settingsm::hotkeyRow(ui::get(creator), ui::Hotkey::Ghost, "Ghost Observer Hotkey");
    ui::get(home).rebuild = [=](ui::Menu& m) {
        // 0.13.0: Search All and Favorites at the top.
        m.link("Search All", searchM, "Find anything as you type: every option and page, plus vehicles, peds, "
               "animations and places. Use a result there or press Right to go to it. / opens it anywhere.",
               [] { search::beginTyping(); })
            .markNew("0.13.0")
            .link("Favorites", favoritesM, "Your own shortlist of up to 50 rows and pages, plus favorite vehicles, "
                  "peds, weapons, items, places and animations. = adds or removes a row; Shift+= the page.")
            .val([] { return util::fmt("%d", favorites::count() + favorites::thingTotal()); })
            .markNew("0.13.0");
        m.link("Player", playerM, "God mode, health, wanted level, movement, clothes, becoming anyone, animations, "
               "first person, cash, Jason and Lucia.")
            .link("Weapons", weaponsM, "Every weapon by name, loadouts, infinite ammo, explosive rounds and gun modes.")
            .link("Vehicle", vehicleM, "Repair and flip, Auto Drive, mods (paint, presets, siren, nitrous), "
                  "performance, grip, vehicle jump, fuel and the speedometer.")
            .link("Quality of Life", nocat::ported_qol::page(), "Load where you saved, no guns on your back, health that comes back slowly and other small things.")
            .link("My Music", radioM, "Play the songs in your own music folder, in vehicles or everywhere.")
            .link("Teleport", teleportM, "The waypoint, Undo Last Teleport, 1,400+ named places, your saved locations, coordinates.")
            .link("Unlocks", unlockM, "Weapons, clothing, items, stats, the map and collectibles.")
            .link("Spawner", spawnerM, "Vehicles, peds and bodyguards, and anything by its hash.")
            .link("World", worldM, "Time and weather, clear the area, freeze traffic, riot mode, traffic and peds, gravity, "
                  "reveal the map.")
            .link("NPC Inspector", npcM, "Director mode: scan, select and mark the peds around you, then command them, give them "
                  "weapons or dress them.")
            .link("Visuals", visualsM, "ESP for peds and vehicles, waypoint marker, crosshair, minimap blips, radar, "
                  "info panel, hide from capture.")
            .link("Creator & Freecam", creator, "Ghost Observer, detached freecam, clean recording mode.")
            .link("Builder", spoonerM, "Place objects, vehicles and peds from a free camera: select, drag, turn, "
                  "edit and attach them. By Kyuhl (PR #106).")
            .link("Sandbox", sandboxM, "24 toys for the world: Tornado, Black Hole, Vehicle Gun, Super Punch, "
                  "Telekinesis, Meteor Shower and more. By Gamen0ut (PR #174).")
            .link("Mission", mission, "Force a mission fail.")
            ;
        if (addons::known() > 0)
            m.link("Addons", addonsM, "Pages added by other plugins that use Kerosene's addon API.");
        m.link("Settings", settingsM, "Appearance, language, hotkeys, Remember Options, NEW tags, experimental "
               "options, and turning everything off.");
    };
    nocat::ported_play::install();
    nocat::ported_drive::install();
    nocat::ported_modes::install();
    nocat::ported_world::install();
    nocat::ported_pins::install();
    nocat::ported_trains::install();
    nocat::ported_engines::install();
    nocat::ported_fight::install();
    nocat::ported_extra::install();
    nocat::ported_photo::install();
    nocat::ported_power::install();
    nocat::ported_stance::install();
    nocat::ported_radio::install();
    nocat::ported_scene::install();
    nocat::ported_snow::install();
    nocat::ported_chaos::install();
    nocat::ported_looks::install();
    nocat::ported_wear::install();
    nocat::ported_tune::install();
    nocat::ported_stunts::install();
    nocat::ported_rescue::install();
    nocat::ported_people::install();
    nocat::ported_route::install();
    nocat::ported_screen::install();
    nocat::ported_feel::install();
    nocat::ported_storm::install();
    nocat::ported_ball::install();
    nocat::ported_flight::install();
    nocat::ported_stunts2::install();
    nocat::ported_funbits::install();
    nocat::ported_padhud::install();
    nocat::ported_views::install();
    nocat::ported_corefix::install();
    nocat::ported_better::install();
    nocat::ported_zworld::install();
    nocat::ported_darkcity::install();
    nocat::ported_zattack::install();
    nocat::ported_zplace::install();
    nocat::ported_heatfix::install();
    nocat::ported_allpads::install();
    nocat::ported_picture::install();
    nocat::ported_skybase::install();
    nocat::ported_survive::install();
    nocat::ported_tidy::install();
    nocat::ported_mults::install();
    nocat::ported_qol::install();
}

void uiMain() {
    // One UI per copy: a host that starts this script twice gets one menu, not two that both act on every key.
    static bool started = false;
    if (started) {
        util::log("UI script started a second time in this copy: the second one stops");
        return;
    }
    started = true;
    instance::waitForTurn();  // another copy of Kerosene may already run this game: then nothing below runs
    player::initIndoorSprint(g_module);
    surfaceGrip::init(g_module);
    srand(GetTickCount());
    settingsm::load();
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        perf::g_on = ini.geti("perf_log", 0) != 0;
        if (perf::g_on) {
            util::log("perf: perf_log=1: Kerosene's per-frame steps are timed and logged every 10 s");
            // ViceHook 0.3.4 times its own share too (the overlay's repaints, keys and pads): one switch for both.
            if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
                if (auto on = reinterpret_cast<void (*)(BOOL)>(reinterpret_cast<void*>(GetProcAddress(vh, "setPerfLog"))))
                    on(TRUE);
        }
    }
    keybinds::load();
    remember::load();
    speedometer::load();
    drive::load();
    visuals::load();
    WAIT(0);  // nothing of ours runs yet: each of these gets a frame of its own
    models::load();
    WAIT(0);
    bookmarks::load();
    locations::load();
    WAIT(0);
    buildMenus();
    WAIT(0);
    remember::snapshotDefaults();  // every module has loaded its own settings: what the rows hold now is their default

    // One log line for the start (the notification says the same, so it isn't logged a second time).
    const uint32_t ver = getGameVersion();
    const std::string key = ui::keyName(ui::hotkey(ui::Hotkey::Menu));
    util::log("v%s ready (game %u, ViceHook %06X, %s): %s opens the menu", KEROSENE_VERSION_STRING, ver, getHookVersion(),
              ui::layerName(), key.c_str());
    if (ver != KEROSENE_GAME_BUILD)
        util::toast("Kerosene v%s: untested game build %u (made for " KEROSENE_GAME_BUILD_STR ")", KEROSENE_VERSION_STRING, ver);
    wine::startup();  // Linux (0.12.1): Wine, Proton and Gamescope; nothing on Windows

    WAIT(0);
    instance::heartbeat(util::now());  // its first look at the plugins loaded (the loop does what it says)
    WAIT(0);

    bool recovered = false;
    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        if (!instance::heartbeat(now)) {  // another copy took this game over: stand by until it's ours again
            instance::waitForTurn();
            last = util::now();
            continue;
        }
        if (!g_unloaded) {
            perf::frameStart();
            game::frameMe(true);
            {
                static bool s_said = false;
                static double s_since = 0;
                if (!s_said && !(int(now * 4) & 1)) {
                    const bool playing = game::me().valid() && CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN() && !(vh::invoke<int>(0x6F9A64F38E2B40A7ull) & 0xFF) && !(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() & 0xFF) &&
                                         !ENTITY::IS_ENTITY_DEAD(game::me()) && (PLAYER::IS_PLAYER_PLAYING(0) & 0xFF);
                    if (!playing) s_since = 0;
                    else if (s_since == 0) s_since = now;
                    else if (now - s_since > 4.0) {  // in the world for a moment
                        s_said = true;
                        if (ui::isOpen()) {}  // they know
                        else {
                            util::Pad p{};
                            const bool pad = util::padState(&p) && ui::padHints();
                            std::string combo = ui::padComboName(ui::padCombo(ui::Hotkey::Menu));
                            if (const size_t at = combo.rfind(" + Up"); at != std::string::npos) combo.replace(at, 5, " + D-PAD UP");
                            const std::string key = ui::keyName(ui::hotkey(ui::Hotkey::Menu));
                            util::toast("Press `%s` to open the menu", pad ? combo.c_str() : key.c_str());
                        }
                    }
                }
            }
            if (!recovered && game::me().valid()) {
                freecam::recoverAfterReload();
                noclip::recoverAfterReload();
                spooner::recoverAfterReload();
                sandbox::recoverAfterReload();
                recovered = true;
            }
            PERF("pads::tick", pads::tick());       // the pad reader's log lines; the game's GameInput filter (pads.cpp)
            PERF("hud::draw", hud::draw(now));    // 0.13.5: addons' HUD widgets, first, so the menu is drawn over them
            PERF("visuals::draw", visuals::draw());   // under the menu
            PERF("aimassist::draw", aimassist::draw());
            PERF("ui::tick", ui::tick(now, dt));  // input first: features below read this frame's keys
            if (ui::hotkeyPressed(ui::Hotkey::CleanMode)) {
                ui::settings.cleanMode = !ui::settings.cleanMode;
                if (!ui::settings.cleanMode) util::notify("Clean recording mode off");
            }
            // Reload Plugins' pad combo (0.11.0): its key is ViceHook's own, which reloads by itself.
            if (ui::hotkeyPressed(ui::Hotkey::ReloadPlugins)) {
                util::log("hotkeys: Reload Plugins (pad)");
                if (!ui::vhReload())
                    util::notify("This ViceHook.dll can't reload on a pad combo: install Kerosene 0.11.0's ViceHook.dll (update.bat)");
            }
            PERF("afk camera", nocat::idleCamTick(now));
            PERF("camera fov", nocat::camfov::tick(now));
            PERF("input::tick", input::tick(now));        // 0.13.5: addons' input and hotkeys (addon API 1.3), after the menu
            PERF("keybinds::tick", keybinds::tick(now));  // Key Bindings (0.11.0): after the menu, which had this frame's keys first
            PERF("search::tick", search::tick(now));        // Search All and Favorites' hotkeys (0.13.0)
            PERF("favorites::tick", favorites::tick(now));
            PERF("bookmarks::tickHotkeys", bookmarks::tickHotkeys());
            PERF("models::validateSome", models::validateSome(40));
            PERF("game::learnRotationUnits", game::learnRotationUnits());
            PERF("game::trackAim", game::trackAim(now));
            PERF("player::tick", player::tick(now));
            PERF("trainingMenu::tick", trainingMenu::tick(now));
            PERF("criminal::tick", criminal::tick(now));
            PERF("relation::tick", relation::tick(now));
            PERF("heat::tick", heat::tick(now));
            PERF("remember::tick", remember::tick(now));
            PERF("updates::tick", updates::tick(now));
            PERF("workshop::tick", workshop::tick(now));  // the Workshop (0.13.5): its downloads' results, its start check
            PERF("weapons::tick", weapons::tick(now));
            PERF("aimassist::tick", aimassist::tick(now));  // Aim Assist (0.12.1, selebate's #29): after the menu read this frame's keys
            PERF("vehicles::tick", vehicles::tick(now));
            PERF("music::tick", music::tick(now));
            PERF("wardrobe::tick", wardrobe::tick(now));
            PERF("teleport::tick", teleport::tick(now));
            PERF("drive::tick", drive::tick(now));
            PERF("speedometer::tick", speedometer::tick(now));
            PERF("visuals::tick", visuals::tick(now));
            PERF("peds::tick", peds::tick(now));
            PERF("wearlook::tick", wearlook::tick(now));  // Wear Their Look: the look put back when the game dresses Jason or Lucia again (0.11.0)
            PERF("failsafe::tick", failsafe::tick(now));  // Restore Character (Failsafe): each lead's restore point, once a session (0.12.0)
            PERF("game::transformTick", game::transformTick(now));
            PERF("npc::tick", npc::tick(now));
            PERF("bodyguards::tick", bodyguards::tick(now));
            PERF("world::tick", world::tick(now));
            PERF("restricted::tick", restricted::tick(now));  // No Restricted Areas
            PERF("extrasv", nocat::extrasv::tick(now));
            PERF("extrasp", nocat::extrasp::tick(now));
            PERF("extrasm", nocat::extrasm::tick(now));
            PERF("extrasu", nocat::extrasu::tick(now));
            PERF("extrasn", nocat::extrasn::tick(now));
            PERF("extrasn2", nocat::extrasn2::tick(now));
            PERF("ported", nocat::ported::tick(now));
            PERF("nearcar", nocat::nearcar::tick(now));
            PERF("unlocks", nocat::unlocks::tick(now));
            PERF("ported_play", nocat::ported_play::tick(now));
            PERF("ported_drive", nocat::ported_drive::tick(now));
            PERF("ported_modes", nocat::ported_modes::tick(now));
            PERF("ported_world", nocat::ported_world::tick(now));
            PERF("ported_pins", nocat::ported_pins::tick(now));
            PERF("ported_trains", nocat::ported_trains::tick(now));
            PERF("ported_engines", nocat::ported_engines::tick(now));
            PERF("ported_fight", nocat::ported_fight::tick(now));
            PERF("ported_extra", nocat::ported_extra::tick(now));
            PERF("ported_photo", nocat::ported_photo::tick(now));
            PERF("ported_power", nocat::ported_power::tick(now));
            PERF("ported_stance", nocat::ported_stance::tick(now));
            PERF("ported_radio", nocat::ported_radio::tick(now));
            PERF("ported_scene", nocat::ported_scene::tick(now));
            PERF("ported_snow", nocat::ported_snow::tick(now));
            PERF("ported_chaos", nocat::ported_chaos::tick(now));
            PERF("ported_looks", nocat::ported_looks::tick(now));
            PERF("ported_wear", nocat::ported_wear::tick(now));
            PERF("ported_tune", nocat::ported_tune::tick(now));
            PERF("ported_stunts", nocat::ported_stunts::tick(now));
            PERF("ported_rescue", nocat::ported_rescue::tick(now));
            PERF("ported_people", nocat::ported_people::tick(now));
            PERF("ported_route", nocat::ported_route::tick(now));
            PERF("ported_screen", nocat::ported_screen::tick(now));
            PERF("ported_feel", nocat::ported_feel::tick(now));
            PERF("ported_storm", nocat::ported_storm::tick(now));
            PERF("ported_ball", nocat::ported_ball::tick(now));
            PERF("ported_flight", nocat::ported_flight::tick(now));
            PERF("ported_stunts2", nocat::ported_stunts2::tick(now));
            PERF("ported_funbits", nocat::ported_funbits::tick(now));
            PERF("ported_padhud", nocat::ported_padhud::tick(now));
            PERF("ported_views", nocat::ported_views::tick(now));
            PERF("ported_corefix", nocat::ported_corefix::tick(now));
            PERF("ported_better", nocat::ported_better::tick(now));
            PERF("ported_zworld", nocat::ported_zworld::tick(now));
            PERF("ported_darkcity", nocat::ported_darkcity::tick(now));
            PERF("ported_zattack", nocat::ported_zattack::tick(now));
            PERF("ported_zplace", nocat::ported_zplace::tick(now));
            PERF("ported_heatfix", nocat::ported_heatfix::tick(now));
            PERF("ported_allpads", nocat::ported_allpads::tick(now));
            PERF("ported_picture", nocat::ported_picture::tick(now));
            PERF("ported_skybase", nocat::ported_skybase::tick(now));
            PERF("ported_survive", nocat::ported_survive::tick(now));
            PERF("ported_tidy", nocat::ported_tidy::tick(now));
            PERF("ported_mults", nocat::ported_mults::tick(now));
            PERF("ported_qol", nocat::ported_qol::tick(now));
            PERF("sandbox::tick", sandbox::tick(now));  // Sandbox (0.12.0, Gamen0ut's #174)
            PERF("powershare", nocat::powershare::tick(now));  // after the powers it tells of
            PERF("noclip::tick", noclip::tick(now, dt));
            PERF("animals::tick", animals::tick(now));
            PERF("freecam::tick", freecam::tick(now, dt));
            PERF("spooner::tick", spooner::tick(now, dt));
            PERF("vspawn::tickLate", vspawn::tickLate(now));  // 0.13.1: what a create given up on makes is removed  // Spooner (0.12.0, Kyuhl's #106): after the freecam
            PERF("firstperson::tick", firstperson::tick(now));
            PERF("selftest::tick", selftest::tick(now));
            PERF("lab::tick", lab::tick(now));
            PERF("bodyshape::tick", bodyshape::tick(now));
            PERF("skin::tick", skin::tick(now));
            PERF("addons::tick", addons::tick(now, dt));
            PERF("npc::drawHud", npc::drawHud());
            PERF("freecam::drawHud", freecam::drawHud());
            PERF("noclip::drawHud", noclip::drawHud());
            PERF("spooner::drawHud", spooner::drawHud());
            bool tachometer = false;  // #211: Drivetrain & Sound's tachometer takes the speedometer's place while it shows
            PERF("drive::draw", tachometer = drive::draw());
            nocat::gearhint::draw(now);
            if (!tachometer) PERF("speedometer::draw", speedometer::draw());
            PERF("vpreview::drawPhone", vpreview::drawPhone(now));  // 0.14.2 (#257): the ScooterBros card
            nocat::ported_zworld::cover(now);  // Zombie World's loading screen, over everything of the menu
            wine::frame(now, ui::takeDrew());  // Gamescope: the overlay's last picture cleared (#38)
            game::frameMe(false);
            perf::frameEnd(now);
        } else {
            vehicles::trackTankContactsWhileUnloaded();
        }
        WAIT(0);
    }
}
}  // namespace

namespace perflog {
bool on() { return perf::g_on; }
void add(const char* name, double ms) { if (perf::g_on) perf::addMs(name, ms); }
}  // namespace perflog

namespace nocat { void skipTitle(); }
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        nocat::skipTitle();
        DisableThreadLibraryCalls(module);
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        break;
    case DLL_PROCESS_DETACH:
        if (!reserved) drive::detach();  // #211: the gearbox back to its own values, the exhaust hooks off (no natives)
        pads::shutdown();         // the game gets every pad button back; the HID reader ends (no natives)
        bodyshape::shutdown(reserved != nullptr);  // our pose callbacks off, once no game thread is inside them (no natives)
        skin::shutdown(reserved != nullptr);  // the game's skin layer reader straight to the game again (no natives)
        restricted::shutdown(reserved != nullptr);  // No Restricted Areas: its stubs straight through, the game's bytes back (no natives)
        barberfree::shutdown();   // the shops' prices back (no natives)
        modshopArmour::close();   // the mod shop's own list of tabs back in the game (no natives)
        nativeWardrobe::shutdown(reserved != nullptr);  // the next copy may take over an open menu (no natives)
        nhook::shutdown();        // the shop menus' hooks out of the game's native handlers (no natives)
        spooner::shutdown();      // the game window's messages stop coming to this DLL (no natives)
        ui::shutdownInput();      // the same for the text boxes' key-message guard (0.13.0)
        weatherfix::shutdown();   // Fix Game Weather's three bytes back as the game has them (0.13.0)
        weather::shutdown();      // the game's own snow cover look and snow level back (0.13.0)
        nocat::camfov::shutdown();  // the game's own view back (no natives)
        firstperson::shutdown();  // puts the game's camera call and view request back (no natives)
        wmods::shutdown();        // No Spread / No Recoil (Gamen0ut's #242): the game's values back (no natives)
        vpreview::shutdown();     // the vehicle pictures' thread stops (no natives)
        workshop::shutdown();     // the Workshop's download thread is told to stop (no natives)
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        if (!reserved) vehicles::detachVehicleRuntime();
        instance::release();      // a copy that waits can take the game over (no natives)
        break;
    }
    return TRUE;
}

#include "../nocat/carmenu.inl"
