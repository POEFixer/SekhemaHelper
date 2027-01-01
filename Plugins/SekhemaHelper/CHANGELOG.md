# Changelog

## 1.1.1

- The dashboard names the affliction of each next room and shows what it weighs: the number that counts, with the computed part and your own number together, and a dot in the colour of the mark on the trial map. "?" means that the plugin could not read a defence the weight depends on. A room without an affliction has no such line, and a room that is not revealed says so.
- Rest the mouse on a next room in the dashboard to see how its value is made: its type, its reward, its affliction, the rooms behind it on the best way, and the sum that the doors are compared by. The advice itself did not change.
- The rooms in the dashboard are easier to tell apart, and a long name no longer runs into the number beside it.
- Profiles: when a defence could not be read, the tooltip of the affliction shows "?" at the sum with your number too, not only at the computed part.

## 1.1.0

- Your armour, evasion, energy shield, life and the body armour Queen of the Forest are read for every character now. For some characters, or with one of the two weapon sets, the plugin missed some of them and counted them as 0. Sharpened Arrowhead, Iron Manacles, Shattered Shield and Corrosive Concoction then looked harmless or got a wrong weight, and the route could lead through an affliction that takes your main defence.
- The number on Profiles now works for Sharpened Arrowhead, Iron Manacles, Shattered Shield and Corrosive Concoction: it is added to the weight the plugin computes from your defences. Before, it had no effect. If you never changed these numbers, they are 0 and the weight stays as computed.
- Profiles shows the computed weight of these four beside the name, and the tooltip shows the defences it comes from. After a change of character they are shown again once that character has been in a Trial. Worn Sandals says that it weighs 0 while you wear Queen of the Forest.
- If the plugin cannot read one of these values, for example after a game update, it no longer counts it as 0 in silence: Profiles shows "?", the mark on the trial map is grey where it would be green, and the log says it once.
- Names on Profiles are no longer cut off in a narrow window: the lists move below each other.

## 1.0.9

- Built with the plugin SDK headers of POEFixer 438. Nothing changes in what the plugin does.

## 1.0.8

- A floor ends at the boss kill, not when you walk away from the boss.
- Honour, Sacred Water and keys stay readable for the whole session, and a run lost on Honour is stored as failed.
- Run History: real dates, no time counted in the pause menu, and no run lost when the plugin or the program is closed during it.
- A Trial floor is no longer given up after a short read failure.
- The crystal route can no longer freeze the program and takes much less processor time.
- Map marks no longer cover the POEFixer menu and the plugin's windows.
- Route advice: "Honour Galai" is recognised (it was shown as "Random"), so the recommended routes can change.
- Your weights survive a crash or a damaged settings file.
- New installs use F7 to show or hide the dashboard, because Auto My Aim uses F6. If you use both plugins and kept F6, change one of them. The key can be cleared.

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
