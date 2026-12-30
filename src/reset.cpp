// Kerosene - Reset Kerosene (0.12.0): Kerosene back to how it came, and Jason and Lucia back to how they were before it.
//
// Issue #101 by tomycrosound: "a button that restores all Kerosene settings to factory defaults and resets all characters
// to their original default state, exactly as they were before installing the mod". Settings > Reset Kerosene:
//   Reset Settings to Defaults  every option back to its default: the switches, numbers and lists, Remembered Options,
//                               hotkeys and pad combos, Key Bindings, the menu's position, size, colours and theme, the
//                               language, NEW tags, Experimental Options, the Training Levels locks and Body Shape.
//                               Effects are switched off first (as Turn Everything Off, Body Shape's own body back),
//                               ViceHook's Reload Plugins key goes back to Insert, then the files that hold them
//                               (settings, training, body shape, body layers and drivetrain files) are moved into Kerosene\backup\reset-<time>\
//                               and Kerosene reloads (ViceHook's plugin reload), so every module starts from the defaults
//                               it has built in: nothing is left over from a value missed by a list of resets here.
//                               Until the reload, writes to those files are dropped (util::holdFiles), so a module saving
//                               its options on the way out can't put the old file back.
//   Reset Characters to Original  Jason and Lucia back as they were before Kerosene: Stay Undressed off, Body Shape and the
//                               Training Levels locks off, out of any model or character's look, then each from their first
//                               good restore point (Restore Character (Failsafe): the first whole look Kerosene ever saw of
//                               them, else the latest), the other lead first so you end on the one you play (0.12.0:
//                               or on the one Match Body swapped you away from, as before Kerosene).
//   Reset Everything            the characters first, then the settings.
// Kept: Skin's presets and skin.ini (it holds the characters' own skin, for Restore Original);
// saved outfits, Saved NPCs, saved vehicles, places, loadouts, Saved Character Looks, Spawn by Hash's Recent and the
// restore points: they're yours, not settings. The game's own progress (cash, training levels, story) is never set back.
// Each action asks for a second press within 5 s. With a ViceHook that can't reload plugins, the reset finishes at the next
// game start (the old files stay moved aside, writes to them stay dropped meanwhile, and you're told).
#include "kerosene.h"
namespace nocat::ported_play { void off(); }
namespace nocat::ported_drive { void off(); }
namespace nocat::ported_modes { void off(); }
namespace nocat::ported_world { void off(); }
namespace nocat::ported_pins { void off(); }
namespace nocat::ported_trains { void off(); }
namespace nocat::ported_engines { void off(); }
namespace nocat::ported_fight { void off(); }
namespace nocat::ported_extra { void off(); }
namespace nocat::ported_photo { void off(); }
namespace nocat::ported_power { void off(); }
namespace nocat::ported_stance { void off(); }
namespace nocat::ported_radio { void off(); }
namespace nocat::ported_scene { void off(); }
namespace nocat::ported_snow { void off(); }
namespace nocat::ported_chaos { void off(); }
namespace nocat::ported_looks { void off(); }
namespace nocat::ported_wear { void off(); }
namespace nocat::ported_tune { void off(); }
namespace nocat::ported_stunts { void off(); }
namespace nocat::ported_rescue { void off(); }
namespace nocat::ported_people { void off(); }
namespace nocat::ported_route { void off(); }
namespace nocat::ported_screen { void off(); }
namespace nocat::ported_feel { void off(); }
namespace nocat::ported_storm { void off(); }
namespace nocat::ported_ball { void off(); }
namespace nocat::ported_flight { void off(); }
namespace nocat::ported_stunts2 { void off(); }
namespace nocat::ported_funbits { void off(); }
namespace nocat::ported_padhud { void off(); }
namespace nocat::ported_views { void off(); }
namespace nocat::ported_corefix { void off(); }
namespace nocat::ported_better { void off(); }
namespace nocat::ported_zworld { void off(); }
namespace nocat::ported_darkcity { void off(); }
namespace nocat::ported_zattack { void off(); }
namespace nocat::ported_zplace { void off(); }
namespace nocat::ported_heatfix { void off(); }
namespace nocat::ported_allpads { void off(); }
namespace nocat::ported_picture { void off(); }
namespace nocat::ported_skybase { void off(); }
namespace nocat::ported_survive { void off(); }
namespace nocat::ported_tidy { void off(); }
namespace nocat::ported_mults { void off(); }
namespace nocat::ported_qol { void off(); }
namespace nocat::ported { void off(); }
namespace nocat::extrasn2 { void off(); }
namespace nocat::extrasv { void off(); }
namespace nocat::extrasp { void off(); }
namespace nocat::extrasm { void off(); }
namespace nocat::extrasu { void off(); }
namespace nocat::extrasn { void off(); }
#include "drivetrain.h"
#include "surface_grip.h"

#include <ctime>

namespace resetkero {
namespace {
constexpr double kConfirm = 5.0;  // seconds to press a reset again
const wchar_t* const kSettingsFiles[] = {L"settings.ini", L"training.ini", L"bodyshape.ini", L"body_layers.ini",
                                        L"drivetrain.ini", L"drivetrain_vehicles.ini"};

int g_armed = -1;           // which action was pressed once (0 everything, 1 settings, 2 characters)
double g_armedAt = 0;
bool g_busy = false;        // a reset is running
std::string g_lastBackup;   // this session's backup folder, for the page

// A second press within kConfirm of the first runs it; the first says what will happen.
bool confirmed(int which, const char* what) {
    const double now = util::now();
    if (g_armed == which && now - g_armedAt <= kConfirm) {
        g_armed = -1;
        return true;
    }
    g_armed = which;
    g_armedAt = now;
    util::notify("%s", i18n::tr(what).c_str());
    return false;
}

std::wstring stamp() {
    const std::time_t t = std::time(nullptr);
    char b[32] = "reset";
    if (const std::tm* lt = std::localtime(&t)) std::strftime(b, sizeof b, "reset-%Y%m%d-%H%M%S", lt);
    return util::toWide(b);
}

// UI fiber: switch every effect off, the way Turn Everything Off does, plus what only a reset undoes.
void effectsOff() {
    remember::beforeOff();
    freecam::ghost(false);
    freecam::setActive(false);
    noclip::off();
    spooner::off();
    firstperson::off();
    player::reset();
    world::reset();
    sandbox::reset(); nocat::ported_play::off(); nocat::ported_drive::off(); nocat::ported_modes::off(); nocat::ported_world::off(); nocat::ported_pins::off(); nocat::ported_trains::off(); nocat::ported_engines::off(); nocat::ported_fight::off(); nocat::ported_extra::off(); nocat::ported_photo::off(); nocat::ported_power::off(); nocat::ported_stance::off(); nocat::ported_radio::off(); nocat::ported_scene::off(); nocat::ported_snow::off(); nocat::ported_chaos::off(); nocat::ported_looks::off(); nocat::ported_wear::off(); nocat::ported_tune::off(); nocat::ported_stunts::off(); nocat::ported_rescue::off(); nocat::ported_people::off(); nocat::ported_route::off(); nocat::ported_screen::off(); nocat::ported_feel::off(); nocat::ported_storm::off(); nocat::ported_ball::off(); nocat::ported_flight::off(); nocat::ported_stunts2::off(); nocat::ported_funbits::off(); nocat::ported_padhud::off(); nocat::ported_views::off(); nocat::ported_corefix::off(); nocat::ported_better::off(); nocat::ported_zworld::off(); nocat::ported_darkcity::off(); nocat::ported_zattack::off(); nocat::ported_zplace::off(); nocat::ported_heatfix::off(); nocat::ported_allpads::off(); nocat::ported_picture::off(); nocat::ported_skybase::off(); nocat::ported_survive::off(); nocat::ported_tidy::off(); nocat::ported_mults::off(); nocat::ported_qol::off(); nocat::extrasv::off(); nocat::extrasp::off(); nocat::extrasm::off(); nocat::extrasu::off(); nocat::extrasn2::off(); nocat::extrasn::off(); nocat::ported::off();
    visuals::reset();
    npc::reset();
    drive::off();
    vautodrive::reset();
    vehicles::reset();  // 0.14.1: Indestructible, Auto Repair (#266, #275), Engine Power and Top Speed Boost (#320)
    aimassist::off();
    skin::effectsOff();
    music::reset();
    surfaceGrip::off();
    addons::event(KEROSENE_EVENT_EFFECTS_OFF);
}

// UI fiber: the settings files moved aside and Kerosene reloaded. False when nothing could be moved.
bool settingsNow() {
    effectsOff();
    bodyshape::off();       // the character's own body back while the module still knows what it wrote
    trainingMenu::reset();  // the locks off (it saves training.ini, held below)
    if (ui::vhKeysChangeable() && ui::vhKey(1) != VK_INSERT) ui::vhSetKey(1, VK_INSERT);  // ViceHook's reload key, as shipped
    const std::wstring dir = util::dataDir();
    std::vector<std::wstring> files;
    for (const wchar_t* f : kSettingsFiles) files.push_back(dir + f);
    const bool reloads = ui::vhReloadable();
    // Until the reload (or, without one, until the game restarts) nothing may write them again.
    util::holdFiles(files, reloads ? 120.0 : 1e12);
    const std::wstring backup = dir + L"backup\\" + stamp() + L"\\";
    CreateDirectoryW((dir + L"backup").c_str(), nullptr);
    CreateDirectoryW(backup.substr(0, backup.size() - 1).c_str(), nullptr);
    int moved = 0, missing = 0;
    for (size_t i = 0; i < files.size(); ++i) {
        if (!util::fileExists(files[i])) { ++missing; continue; }
        if (MoveFileExW(files[i].c_str(), (backup + kSettingsFiles[i]).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) ++moved;
        else util::log("reset: could not move %s aside", util::toUtf8(files[i]).c_str());
    }
    g_lastBackup = "Kerosene\\backup\\" + util::toUtf8(backup.substr(dir.size() + 7, backup.size() - dir.size() - 8));
    util::log("reset: settings back to defaults: %d file%s moved to %s (%d not there)%s", moved, moved == 1 ? "" : "s", g_lastBackup.c_str(), missing,
              reloads ? ", reloading Kerosene" : ", this ViceHook can't reload plugins: at the next game start");
    if (moved + missing < int(files.size())) {
        util::notify(i18n::tr("Reset Kerosene: a settings file couldn't be moved aside (see ViceHook.log)").c_str());
        return false;
    }
    if (reloads) {
        util::notify(i18n::tr("Kerosene's settings are back to their defaults (the old ones are in %s). Reloading Kerosene...").c_str(),
                     g_lastBackup.c_str());
        ui::vhReload();
    } else {
        util::notify(i18n::tr("Kerosene's settings are back to their defaults (the old ones are in %s). Restart the game to finish: until then nothing is saved").c_str(),
                     g_lastBackup.c_str());
    }
    return true;
}

// Worker fiber: Jason and Lucia back as they were before Kerosene. How many were restored.
int charactersNow() {
    wardrobe::stayUndressedOff("you reset your characters");
    const int n = failsafe::restoreBothNow(true);  // their first good points, the other lead first
    util::log("reset: characters back to their first good points: %d", n);
    return n;
}

// UI fiber, then a job: the characters, then (everything) the settings back on the UI fiber.
void characters(bool thenSettings) {
    if (g_busy) return util::toast("%s", i18n::tr("Reset Kerosene is already running").c_str());
    g_busy = true;
    bodyshape::resetAll();  // their own body back, and nothing held any more
    trainingMenu::reset();
    const bool posted = jobs::post(i18n::tr("Resetting your characters").c_str(), [thenSettings] {
        skin::resetAll();  // here, after any job of Skin's: no layer held any more, the restore points put the skin back
        const int n = charactersNow();
        if (n) util::notify(i18n::tr("Reset Kerosene: %s back as they were. Save the game so it sticks").c_str(),
                            i18n::tr(n > 1 ? "Jason and Lucia are" : "your character is").c_str());
        else if (failsafe::havePoint(0) || failsafe::havePoint(1))
            util::notify("%s", i18n::tr("Reset Kerosene: the characters couldn't be put back now (see the message before). Try again as Jason or Lucia").c_str());
        else util::notify("%s", i18n::tr("Reset Kerosene: no restore point kept yet, so the characters weren't changed. Play Jason and Lucia for a few seconds first").c_str());
        if (thenSettings) settingsNow();  // the worker is a script fiber on the same thread: the same calls as the menu's
        g_busy = false;
    });
    if (!posted) {
        g_busy = false;
        util::notify("%s", i18n::tr("Reset Kerosene: busy, try again in a moment").c_str());
    }
}
}  // namespace

int buildMenu() {
    static int id = -1;
    if (id >= 0) return id;
    id = ui::create("Reset Kerosene", "reset_kerosene");
    ui::get(id).remember = false;
    ui::get(id).rebuild = [](ui::Menu& m) {
        m.action("Reset Everything", "Every setting back to default, and Jason and Lucia back as they were before "
                 "Kerosene. Settings are backed up first; your saves stay. Press twice.", [] {
            if (confirmed(0, "Press Reset Everything again within 5 s: every setting back to its default and your characters back as they were"))
                characters(true);
        });
        m.action("Reset Settings to Defaults", "Every option, hotkey, key binding, the menu's look and Body Shape "
                 "back to how Kerosene comes. Old settings are backed up and Kerosene reloads. Press twice.", [] {
            if (!confirmed(1, "Press Reset Settings to Defaults again within 5 s: your current settings are backed up first")) return;
            if (g_busy) return util::toast("%s", i18n::tr("Reset Kerosene is already running").c_str());
            settingsNow();
        });
        m.action("Reset Characters to Original", "Jason and Lucia back as they were before Kerosene: no model or "
                 "look, Body Shape off, restored from their first good point. Settings stay. Press twice.", [] {
            if (confirmed(2, "Press Reset Characters to Original again within 5 s: Jason and Lucia go back to their first good look"))
                characters(false);
        });
        m.info("What Stays", "Your saved outfits, NPCs, vehicles, places, loadouts and looks always stay. Game "
               "progress (cash, training, story) is never set back.",
               [] { return g_lastBackup.empty() ? std::string() : g_lastBackup; });
    };
    return id;
}

#if !(defined(_WIN32) && defined(NOCAT_SEH))
void testArmReset() { g_armed = -1; g_armedAt = 0; g_busy = false; g_lastBackup.clear(); }
#endif
}  // namespace resetkero
