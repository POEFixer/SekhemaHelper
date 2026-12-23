# Changelog

## 1.0.7

- Path of Exile 2 patch 1.0.1: the Queen of the Forest body armour (movement speed from evasion) is recognised again, so the build-aware room advice stays right for such a character.

## 1.0.6

- Path of Exile 2 1.0: your armour, evasion, energy shield and life are read from the new game version again, so the build-aware room advice stays right.
- The trial map is found through POEFixer's own game data instead of a fixed place, so a game update no longer hides it; outside a Trial nothing is taken for a trial map unless its rooms are known.
- Honour, Sacred Water and keys are shown only when the game's resource bar is really found; after a game update that moved it they stay hidden instead of showing wrong numbers. The same holds for the marks on the trial map.

## 1.0.5

- Built with the current plugin SDK headers (desktop 396: the Well of Souls offers; desktop 395: merchant tab listings and item granted skills). Nothing changes in what the plugin does.

## 1.0.4

- Built with the current plugin SDK: a controller that is not XInput reports no port (-1) even when ready.

## 1.0.3

- Follows the program language (ten languages). Affliction names are the game's own names in each language.
- Hotkey names show correctly with a non-English keyboard layout.
- Long floor, timer and map label texts are no longer cut off.
- The affliction search finds an affliction by its shown name or by its English name.
- Weight lists sort by the shown name, and the history table columns fit their headers.
- In the Overlays and Profiles settings a control that does not fit on its line moves to the next line instead of being cut off at the window edge.
- The shipped profiles "Default" and "No-Hit" show their translated names until you change them.
- The bronze, silver and gold caches in Traditional Chinese and the Grand Spectrum in Russian, Portuguese, Spanish and Korean use the game's own names.

## 1.0.2

- Works with the separate menu window (POEFixer 366): the host hands the plugin the right drawing context for its settings tab and for its overlay.
- The settings tab also sets its drawing context itself, so it draws in the right window with the menu in a separate window.
- Its windows (the dashboard and the timers) now have the POEFixer gear menu (POEFixer 366): lock them, take them out of the game onto any screen, reset their position or close them; their places are remembered separately in and out of the game.
- Closing the dashboard or the timers (title-bar X or gear menu) turns "Show dashboard" / "Timer overlay" off and saves it at once.

## 1.0.1

- Rebuilt with the updated plugin SDK headers (POEFixer 365 adds optional calls for UI control names, stash objects and tabs, wider entity scans and the host automation flag). No change in what the plugin does.

## 1.0.0

- First versioned release.
