// Kerosene - developer lab: a command file for testing features in a running game without a menu.
//
// Write commands to mods\Kerosene\lab.run (one per line); they run in order on the worker fiber each time
// the file changes. Results go to ViceHook.log, prefixed "lab:". Nothing here runs unless that file exists.
//
// Developer builds only (0.12.0): `build.bat lab` (or build_lab.cmd) defines KEROSENE_LAB and builds it in; a plain
// build.bat and release.bat leave it out. A plugin that takes commands from a file, captures the screen (GetDC,
// StretchBlt, PrintWindow) and presses keys (SendInput) is what antivirus engines flag as remote-control malware, and
// every player's game checked for lab.run every 3 s. release.bat refuses a Kerosene.asi that still imports SendInput,
// PrintWindow or StretchBlt. Without KEROSENE_LAB, lab::tick only says once that a lab.run it finds is ignored.
//
//   shot NAME            save the game window as Kerosene\lab\NAME.bmp (960 px wide)
//   key VK MS            hold a key (hex or decimal virtual-key code) for MS milliseconds
//   wait MS              wait
//   state                log the player ped, its model, position, camera position, visibility
//   vpresets [T] / vpreset HASH [T] / vitems [T]   vehicle presets (vehpresets.cpp): the presets of the car's kit, apply
//                        one (a police preset makes a police car), its kit and parts. T: myveh (driving) or $veh (vcreate)
//   vcreate myveh        a vehicle of the model you're in
//   tpg X Y [Z]          the menu's teleport landing (teleport.cpp): the ground under X Y, or with Z that exact spot
//   loc ID|NAME          a Locations teleport, as from the menu (L1848, or the place's exact name)
//   tpcheck [CAT|ID] [FIRST] [COUNT]  teleport to every place of a category (part of its name: nature, shops; all), stand
//                        1.5 s at each and log "tpcheck:" lines (landed / water / no ground / sank, ms) and a summary.
//                        tpcheck nature checks the 140 Nature & Landmarks places (~5 min)
//   create MODEL         create a ped 3 m in front (name or 0x key); logs its reference as $ped
//   vcreate MODEL        create a vehicle 6 m in front (name or 0x key, default cheetah2), kept as $veh. Targets also take myveh
//   vplace [MODEL]       Vehicle Spawner placement, nothing made: the model's size (GET_MODEL_DIMENSIONS), the nearest road node
//                        (GET_CLOSEST_VEHICLE_NODE_WITH_HEADING), and the clear spot a spawn would take now
//   become MODEL         the menu's model changer (game::setPlayerModel)
//   restore              the menu's restore (game::restoreOriginal)
//   setmodel MODEL [b]   SET_PLAYER_MODEL with the full 64-bit key, then watch the player's model
//   switch A:B [b3 b4 b5]  the change-player-ped native on an entity reference (or $ped)
//   wallet [bank|stash] [add|set N]   log the story wallet (item 7C407083) as the inventory natives and the game's cash getter report it
//                        (the Player > Cash row); with add / set, change it through wallet.cpp first and log it again
//   wallet bank pay N | wallet bank topup N   BuckMe paid in through the game's own transaction (0.12.0, #53), as Add / Set BuckMe
//   (The memory-scan commands walletfind/walletfind2/walletset/walletset2 and statscan froze or crashed the game and are
//   gone; their code is kept in research\cash\lab_memscan_archive.cpp.txt.)
//   money [N]            cash research: log GET_PED_MONEY for you and your base ped; with N, SET_PED_MONEY then read back
//   tree ITEM [SLOT] [OUT]  write the whole inventory tree to lab\OUT (default tree.txt), so two snapshots can be diffed
//   carry [on|off]       weapon carry limits (carry.cpp): log long guns / handguns / the third kind; on raises them to 50, off writes 2 / 2 / 1 back (research only: raising them adds no places to carry)
//   wfit HASH MODE       give a weapon with an explicit landing mode: 0 keep (no swap), 1 swap (the game's pickup way, drops
//                        the replaced one), 2 store, 3 swap removing the replaced one (what the menu uses)
//   loadout              log every weapon on your body with its loadout kind and the game's carry class
//   beards               every Facial Hair item (0.14.5): the pieces the game makes of it for the lead's body (a hidden
//                        ped), and whether each has a key for them; "lab: beards:" lines, nothing put on
//   wcat                 every weapon of the catalog (0.13.0): accepted by IS_WEAPON_VALID, group, carry class, and the unique variants
//   wvar MOD             one unique variant (0.13.0), as Give Weapons > Unique Variants gives it: the gun, then its part, each step logged
//   items                the Item Spawner's list against the game (0.13.0): what the collection tracks and has found, what you have
//   wtree                the parts of the gun in your hands (item, slot, fitted), from its inventory record (0.13.0)
//   wpart PART [SLOT]    one part fitted on the gun in your hands, the game's way (transaction into its slot, then fitted)
//   igive HASH [mark]    one item into your inventory, as the Item Spawner gives it (mark: also counted found in the collection)
//   mped [strip|items|raw|keys]  the ped you control: its MetaPed component categories by name (metaped.cpp); items: each piece
//                        with its item, definition and the key read from its record; raw (0.12.1): the entry, record and definition
//                        bytes of every piece; keys (0.12.1): the key the game builds for each piece next to the record's; strip does what
//                        Wardrobe > Take Off Everything does and logs what came off, what came back and the body layers
//   looks [$ped]         Character Looks (looks.cpp): how many looks your model (or $ped's) has, and each look's id
//   wearlook N [$ped]    look N of your model (or $ped's) on you (or $ped) through looks::wear, then the look read back
//   vmod [add|remove ITEM]  vehicle parts research (research\paint\NOTES.md): does your car have a mod component, what is in each slot
//                        (read through the game's own functions and through the native); add / remove calls the fit / remove natives
//   fow HASH [R] [STEP]  Reveal Map research (N/A, research\map\NOTES.md): SET_MINIMAP_FOW_REVEAL_COORDINATE over a square
//                        of half-size R m (default 300) around you, STEP m apart (default 25), on fog map HASH (0x..., decimal
//                        or a name). 0, world, leonida and MAP_WORLD cleared nothing.
//   fowreset HASH        RESET_MINIMAP_FOW on HASH (fogs that map again, including what you explored)
//   Minimap blips research (research\map\BLIPS.md): can a plugin put the radar's peds and vehicles on the game's own minimap?
//   blip TARGET [STYLE] [P2] [P3]  BLIP_ADD_FOR_ENTITY on TARGET: ped / veh (the nearest), me, $ped or A:B; or BLIP_ADD_FOR_COORDS
//                        for here / ahead (25 m in front). STYLE is the blip hash (0x..., decimal or a name, joaat); P2 / P3 are the
//                        entity native's next two cells (unknown, 0 by default). Logs the id and where the game says the blip is.
//   blipset sprite HASH [1] | scale F | scale2d F | mod HASH | unmod HASH | style HASH   change the last blip, then log it again
//   blipset attach TARGET [STYLE] [P3] [P4]   _BLIP_SET_ATTACHED_ENTITY (0x62918CED7CBC0752): pin the last blip to ped / veh / me /
//                        $ped / A:B. The game's scripts pass (blip, entity, 0x48C76438, 0, 1), the defaults here (openrage's NativeDB)
//   blipmove here|ahead|X Y Z   SET_BLIP_COORDS on the last blip, then log it again
//   blipfollow ped|veh|$ped|A:B SECONDS [STYLE]   a coords blip moved onto the entity every frame for SECONDS (default 10): the fallback
//                        if BLIP_ADD_FOR_ENTITY won't make blips for a plugin. Logs the drift at the end; the blip stays (blipclear)
//   blipgrid styles [ICON]   every blip style in two rows ahead of you (left to right, logged), each with ICON (default
//                        blip_car): one screenshot shows what each style looks like
//   blipgrid custom ICON STYLE[:PRIO] ...   a blip per style (0x... works), with SET_BLIP_PRIORITY PRIO when given
//   blipgrid colours STYLE ICON C1 C2 ...   one blip per C with _BLIP_OVERRIDE_COLOUR(blip, 1, C) (0xB8122E322D15FD34);
//                        C is a colour name from the game's main_colortable (color_blue ...), 0x... or a number
//   blipset colour N | nocolour | flash 0/1   the colour override / _BLIP_OVERRIDE_FLASHING on the last blip
//   mmdump               Game Minimap Blips: every known police ped (found, killed, in a vehicle, fighting, its blip) and the counts
//   blipcheck            log every lab blip: does it exist, and how far is it from its entity (does it follow?)
//   blipclear [clear]    REMOVE_BLIP every lab blip, by pointer as in GTA V and RDR2 (or _CLEAR_BLIP by id with "clear")
//   bg spawn N | bg state | bg dismiss | bg enemy [N] [armed] | bg jump M   bodyguards (see the bg branch below)
//   bg trace [on|off]        log each guard's fight every 2 s (bg fight: our target, the game's target, firing, in that fight)
#include "kerosene.h"
#include "training_data.h"
#include <string>
namespace nocat::ported_play { bool lab(const std::string& cmd); }
namespace nocat::ported_drive { bool lab(const std::string& cmd); }
namespace nocat::ported_modes { bool lab(const std::string& cmd); }
namespace nocat::ported_world { bool lab(const std::string& cmd); }
namespace nocat::ported_pins { bool lab(const std::string& cmd); }
namespace nocat::ported_trains { bool lab(const std::string& cmd); }
namespace nocat::ported_engines { bool lab(const std::string& cmd); }
namespace nocat::ported_fight { bool lab(const std::string& cmd); }
namespace nocat::ported_extra { bool lab(const std::string& cmd); }
namespace nocat::ported_photo { bool lab(const std::string& cmd); }
namespace nocat::ported_power { bool lab(const std::string& cmd); }
namespace nocat::ported_stance { bool lab(const std::string& cmd); }
namespace nocat::ported_radio { bool lab(const std::string& cmd); }
namespace nocat::ported_scene { bool lab(const std::string& cmd); }
namespace nocat::ported_snow { bool lab(const std::string& cmd); }
namespace nocat::ported_chaos { bool lab(const std::string& cmd); }
namespace nocat::ported_looks { bool lab(const std::string& cmd); }
namespace nocat::ported_wear { bool lab(const std::string& cmd); }
namespace nocat::ported_tune { bool lab(const std::string& cmd); }
namespace nocat::ported_stunts { bool lab(const std::string& cmd); }
namespace nocat::ported_rescue { bool lab(const std::string& cmd); }
namespace world { bool nocatGravityLab(const std::string& cmd); }   // worldfix_gravity
namespace models { bool nocatPeopleLab(const std::string& cmd); }   // worldfix_people
namespace nocat::ported_people { bool lab(const std::string& cmd); }
namespace nocat::ported_route { bool lab(const std::string& cmd); }
namespace nocat::ported_screen { bool lab(const std::string& cmd); }
namespace nocat::ported_feel { bool lab(const std::string& cmd); }
namespace nocat::ported_storm { bool lab(const std::string& cmd); }
namespace nocat::ported_ball { bool lab(const std::string& cmd); }
namespace nocat::ported_flight { bool lab(const std::string& cmd); }
namespace nocat::ported_stunts2 { bool lab(const std::string& cmd); }
namespace nocat::ported_funbits { bool lab(const std::string& cmd); }
namespace nocat::ported_padhud { bool lab(const std::string& cmd); }
namespace nocat::ported_views { bool lab(const std::string& cmd); }
namespace nocat::ported_corefix { bool lab(const std::string& cmd); }
namespace nocat::ported_better { bool lab(const std::string& cmd); }
namespace nocat::ported_zworld { bool lab(const std::string& cmd); }
namespace nocat::ported_darkcity { bool lab(const std::string& cmd); }
namespace nocat::ported_zattack { bool lab(const std::string& cmd); }
namespace nocat::ported_zplace { bool lab(const std::string& cmd); }
namespace nocat::ported_heatfix { bool lab(const std::string& cmd); }
namespace nocat::ported_allpads { bool lab(const std::string& cmd); }
namespace nocat::ported_picture { bool lab(const std::string& cmd); }
namespace nocat::ported_skybase { bool lab(const std::string& cmd); }
namespace nocat::ported_survive { bool lab(const std::string& cmd); }
namespace nocat::ported_tidy { bool lab(const std::string& cmd); }
namespace nocat::ported_mults { bool lab(const std::string& cmd); }
namespace nocat::ported_qol { bool lab(const std::string& cmd); }
#include <fstream>
#include "drivetrain.h"
namespace weapons { bool giveHand(const Ped& p, uint32_t w); }  // the tests
namespace wardrobe { void setForTest(uint32_t id); }

// Release builds, plain build.bat builds and the simulator: no lab. One look for a lab.run left from a developer build,
// on the first tick only, so whoever wrote it knows why nothing runs (the simulator has no files to look at).
namespace lab {
void tick(double) {
#ifdef _WIN32
    static bool looked = false;
    if (looked) return;
    looked = true;
    if (util::fileExists(util::dataDir() + L"lab.run"))
        util::log("lab: the command file is ignored: this build has no lab (build it with build.bat lab)");
#endif
}
}  // namespace lab
