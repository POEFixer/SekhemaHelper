# SekhemaHelper — POE2Fixer Plugin

Current version: 1.0.8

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
- **Build-aware afflictions** — stat-removal curses are weighted by your live
  Armour / Evasion / Energy Shield / Life, so "no Armour" reads severe for an
  armour build and mild for an evasion build. Risk is colour-coded.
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
