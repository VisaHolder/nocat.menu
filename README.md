<p align="center">
  <img src="docs/pics/banner.png" alt="nocat." width="70%">
</p>

<p align="center"><b>A free, open-source story mode menu for GTA VI.</b></p>

<p align="center">
  <a href="https://github.com/VisaHolder/nocat.menu/releases/latest"><b>Download</b></a> ·
  <a href="#install">Install</a> ·
  <a href="#features">Features</a> ·
  <a href="#keys">Keys</a>
</p>

<p align="center">
  <img src="docs/pics/menu.png" alt="The menu in the game" width="100%">
</p>

Works with game build **1.0.2.1** (Xbox Series) and [ViceHook](https://github.com/0x000NULL/vicehook). Tested on VODKA 0.8.1.
Story mode only.

## Install

1. Install [ViceHook](https://github.com/0x000NULL/vicehook/releases).
2. Download the zip from [Releases](https://github.com/VisaHolder/nocat.menu/releases/latest).
3. Copy its `mods` folder over the one that has `ViceHook.dll` in it.
4. If `Kerosene.asi` is in there, take it out. Don't run both.
5. Back up your saves and start the game. Press **F4**.

To remove it, delete `nocat.asi` and the `nocat` folder.

## Keys

| | Keyboard | Controller |
|---|---|---|
| Open, close | F4 or P | RB + D-pad up |
| Move, change a value | Arrows | D-pad |
| Select | Enter | A |
| Back | Backspace | B |
| Search everything | / | Search All |

## Features

### Only in nocat

- **Portal Gun:** the game's own secret portal, one blue and one purple. Floors, walls and ceilings, and you keep your speed
- **Unlock Everything:** all 513 trading cards, treasures, guns, clothes, skills, the map and the collection, at once or one by one
- **Car Prompts:** walk up to a car and unlock it, flip it over or take its tracker off with one key
- **Fly a UFO:** the alien ship from the game's own mission, with flashing lights and a beam that lifts cars and people
- **Easter Eggs:** teleports to over 150 secrets, with a hint and the chapter you need
- **Malibu Club:** walk into the hidden 2002 club without doing the puzzle
- **Replay & Ghost:** rewind, replay your last seconds, race your own best lap
- **Aimbot:** silent aim, magic bullet, lock-on, rage, triggerbot, FOV circle, hitboxes, visible only
- **Radio on foot:** the game's stations through earbuds, with the car's controls
- **Neons:** real underglow and wheel lights in any colour, RGB, disco and police modes

<p align="center"><img src="docs/pics/unlock.png" alt="Unlock Everything" width="100%"></p>
<p align="center"><img src="docs/pics/ufo.png" alt="The UFO by night, from below" width="80%"></p>
<p align="center"><img src="docs/pics/portal-gun.png" alt="Two portals from the Portal Gun" width="80%"></p>

### Player
God mode, never wanted, heat, health and armour, run speed, super jump, noclip, first person, cash and BuckMe, training
levels, invisibility, jetpack, grapple, ragdoll, sprint indoors, 1,424 animations

### Wardrobe and models
6,311 pieces for Jason and Lucia, 10,001 NPC pieces, makeup, hair, tattoos, piercings, outfits, 2,540 people and animals
to play as, wear anyone's look

### Weapons
130 weapons and 130 unique variants, every part, finish and camo, loadouts, unlimited ammo with or without reloading,
no recoil, no spread, explosive, teleport, delete, heal and nuke guns

### Vehicle
Mod shop with every part, paint, wheels, 200 saved cars, repair, performance, auto drive, flying car, drift, nitrous,
jump, sirens, turn signals that follow the GPS, radio volume, manual gearbox with its buttons on screen (keyboard and controller), launch control, traction and stability control, exhaust pops and flames, tachometer

### Spawner
327 vehicles, 2,540 people, squads of bodyguards with orders, a SWAT helicopter, a chauffeur, 1,627 items, anything by name or hash

### Teleport
Waypoint, undo, 1,414 named places, 1,800 collectables with the nearest one you still need, saved places, coordinates, easter eggs

### World
Time, every weather type, snow, traffic and crowds, gravity, riots, city lights, waves, reveal map, no restricted areas

### Chaos and fun
Hulk, chaos mode, pets, tsunami, flamethrower, lightning gun, abduction beam, tornado, black hole, meteor shower, earthquake, zombies, survival waves, street war, air strike, car rain, gravity gun,
police chases, convoys, ramps and stunts

<p align="center"><img src="docs/pics/fun.png" alt="Flamethrower, lightning gun, abduction beam and SWAT helicopter" width="100%"></p>

### Visuals and camera
Night vision, over 90 screen effects, ESP for people, skeletons, cars and loot, crosshair, info panel, field of view, free camera, clean recording, slow motion, no AFK camera

### Builder
Place, turn and attach objects, cars and people from a free camera. 4,800 objects

### Menu
Two styles (list or phone), four colours, search, favourites, key bindings, presets, nine languages, keyboard and controller

## Build

Windows and g++ from [MSYS2](https://www.msys2.org):

```
pacman -S mingw-w64-x86_64-gcc
```

Then run `build.bat`. The result is in `build/release`.

## Good to know

- Rows marked **EXP** are experiments and may do nothing.
- A few clothes only fit another body, and the menu says so.
- About half of the easter eggs have no known chapter yet.
- Found a bug? [Open an issue](https://github.com/VisaHolder/nocat.menu/issues).

## Credits

[Kerosene](https://github.com/ACDevkit/Kerosene) by ACDevkit and [contributors](licenses/Kerosene-CREDITS.md) (MIT), which
most of this stands on · [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich (MIT) ·
[VISE](https://github.com/letilav0/VISE) by letilav0, [Riptide](https://github.com/Dev-gu/Riptide) by Dev-gu,
[gta6-fov-wheel](https://github.com/ChuangHoward902/gta6-fov-wheel) by ChuangHoward902, [Octane](https://github.com/Nihtmaere/Octane) by Nihtmaere,
[gta6-vise-mods](https://github.com/LoronsoDev/gta6-vise-mods) by LoronsoDev, [CompletionistVI](https://github.com/bigFloofster/completionistVI) by bigFloofster and [Buzzacaro Menu](https://github.com/Buzzacar0/loucuras) by Buzzacar0 (MIT) · GTA VI NativeDB from
[ScriptHook VI](https://github.com/modpapi/scripthook-vi) (CC BY 4.0) · places by [gtadb.org](https://map.gtadb.org) (CC BY 4.0) ·
easter egg places looked up on [Leonidapedia](https://leonidapedia.wiki), gta.wiki and Dexerto · Body Shape research by KLVS, Z-ROX and
[Modmee](https://github.com/Modmee/modmee-character-editor) · [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) and
[silicon-rans](https://github.com/microsoft/silicon-rans) (MIT) · logo set in Yellowtail by Astigmatic (Apache 2.0) ·
ideas from worldsmith by worldsmithh. Details: [licenses](licenses).

## License

Our own files: use, change and share them **with visible credit and a link here**. Everything from Kerosene and ViceHook is MIT.
See [LICENSE](LICENSE). Not affiliated with Rockstar Games or Take-Two. No game files are included.
