# SekhemaHelper — POE2Fixer Plugin

Current version: 1.1.1

Requires POE2Fixer 366 or newer.

A Trial of the Sekhemas helper for Path of Exile 2, built on the POE2Fixer
v6 Plugin SDK. It scores every revealed room, recommends the optimal route
to the boss, shows your live resources, and overlays the best path + hazard
objects directly on the in-game map.

## What It Does

A modern, card-based dashboard plus on-map overlays:

- **Best-route scoring** — scores each room from its type, the affliction it
  imposes, and its reward, then runs a longest-weighted-path search to the
  boss. The recommended door is highlighted; alternatives are ranked by their
  path value.
- **Why this way?** — in the dashboard each next room has a number from 0 to 10:
  the value of the whole way to the boss through that door compared with the other
  doors, not the value of the room itself. The highlighted door has 10. Since
  version 1.1.1 the room also names its affliction with a coloured dot (the colour of
  the mark on the trial map) and its weight, the number that counts: -2703 is severe,
  -200 is mild. "?" means that the plugin could not read a defence the weight depends
  on. **Rest the mouse on a room** to see how its value is made: its type, its reward, its
  affliction, each revealed room behind it on the best way, and the sum. The doors
  are compared by this sum, so a door can lose because of an affliction in a room
  behind it. The weights stand on **Profiles**; afflictions weigh most. Rooms not
  revealed yet say "Not revealed yet" and count as 0: the game server sends what is
  in a room only when it is revealed. A revealed room without an affliction line has
  none that the game names; while Purple Smoke hides the afflictions that is no proof.
- **Build-aware afflictions** — stat-removal curses are weighted by your live
  Armour / Evasion / Energy Shield / Life, so "no Armour" reads severe for an
  armour build and mild for an evasion build. Risk is colour-coded; a grey mark
  means that the plugin could not read a defence the weight depends on.
  Four afflictions are weighted this way: Sharpened Arrowhead (armour), Iron
  Manacles (evasion), Shattered Shield (energy shield, at most -2500) and
  Corrosive Concoction (all three). The number you set for them on **Profiles**
  is added to the computed weight (since version 1.1.0; before, it had no effect):
  with "auto -1700" beside the name and -1000 in the field the affliction weighs
  -2700. At first the number is 0. The computed part shows once you have entered a
  Trial; hover the row for the defences it comes from. The values belong to the
  character in the game: another one shows its own after its first Trial. "?"
  means that the plugin could not read one of them, which mostly happens after a
  game update: it counts as 0, so the computed weight can be wrong. Update the
  plugin, and until then correct the weight with your number. Worn Sandals keeps
  the number you set, but weighs 0 while you wear Queen of the Forest.
- **Two editable weight profiles** (Default / No-Hit) with grouped, searchable
  sliders and soft resource suppression (avoid Merchant when low on Sacred
  Water, avoid Honour shrines when already high).
- **Live resources** — Honour, Sacred Water and Bronze/Silver/Gold keys.
- **Run timers** — a small window with the time of the run, the floor and the
  room. The timers stand still while the game is paused and on loading screens.
- **Run history** — every run with its date, result, time and character, down to
  each floor and room.
- **Map overlay** — best-path frames + risk dots on the trial floor map; and on
  the large map / minimap: a walkable route through the crystals of an Escape
  room (numbered) to its exit door,
  every reward-cache type (per-type colours, tier-coloured labels with
  Superior "+" / Prime "++" marks, white highlight ring drawn on top), and
  ritual portals / sanctum levers. Markers project with correct terrain
  height, so raised platforms line up with the map.
- Configurable show/hide hotkey, themed to the host's active UI theme.

## Settings

In the host Plugins settings tab:

- **Display** — best-path drawing, frame thickness/colour, dashboard toggle and
  "Auto-show in Trial", the rebindable show/hide hotkey (default F7), and the
  timer window with its floor and room lines.
  "Debug: log tracker events" opens no window: it writes lines that begin with
  [Sekhema to the host's System Logs while you are in a Trial, for bug reports.
- **Profiles** — pick/edit the weight profile (afflictions / room types /
  rewards) + suppression thresholds.
- **Overlays** — portal/lever/crystal toggles + colours, marker sizes, and a
  compact per-cache-type table covering every Sekhema chest (Spectrum,
  Time-Lost, Relics, Jewels, Currency, Maps, armour and weapon caches,
  pots/urns, ...): show, circle colour, and Ring — every chest of a Ring-checked
  type gets a white ring drawn on top. Markers and the route are limited to the
  room you are in; the plugin finds it by itself from the walls and closed doors,
  there is nothing to set.
- **History** — the recorded runs. Click a run for its floors and a floor for its
  rooms; delete one run, or all of them with "Clear history". The run in progress
  cannot be deleted.

## Install

Install it from POE2Fixer → Plugins → Plugin Manager (one click, updates included), or download `SekhemaHelper.zip` from [Releases](https://github.com/POEFixer/SekhemaHelper/releases/latest) and extract it into the POE2Fixer folder (it creates `Plugins\SekhemaHelper\`). Then enable the plugin in the Plugins tab.

## Build from source

This repository is the plugin folder from the POE2Fixer source tree (`Plugins/SekhemaHelper/`) together with the host files it compiles against, kept at the same relative paths:

- `POEFixer/plugin_sdk/` - the POE2Fixer Plugin SDK v6 headers (`PluginAbi.h`, `PluginSDK.h`)
- `POEFixer/imgui/` - the Dear ImGui sources the DLL compiles against
- `POEFixer/core/` - small self-contained helper headers used by the plugin
- `tools/plugin_i18n/gen.py` - the translation tool: after editing `Plugins/SekhemaHelper/lang/en.json` run `python tools/plugin_i18n/gen.py Plugins/SekhemaHelper` (it rewrites the embedded English header); `--gate` checks every language file and the keys the sources use

1. Install Visual Studio 2022 with the "Desktop development with C++" workload (MSVC v143, Windows 10/11 SDK).
2. Open `SekhemaHelper.sln`, select **Release | x64** and build the solution.
3. The plugin is written to `x64\Release\Plugins\SekhemaHelper\SekhemaHelper.dll` (Release builds carry no debug information, see `Directory.Build.targets`).
4. Copy `SekhemaHelper.dll` into `Plugins\SekhemaHelper\` next to the POE2Fixer executable, together with `Plugins\SekhemaHelper\resources`, `Plugins\SekhemaHelper\lang` from this repository (same folder names).
