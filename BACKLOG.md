# Xiboca: what is left

## Next

- To try on a console: a USB drive, a network computer that asks for a
  password, and a `.7z` game from the network.
- A dot in a folder's name can be read as a file's ending
  (`extension_of` in `src/library/emulators.cpp`).

## Later

- Emulators of PS3, Xbox 360 and Switch: written for, not yet tried.
- RomM as a place games come from. The code from ORION (`src/orion/romm.*`)
  is kept for it; nothing in Settings offers it yet.
- The launch helpers are still called `orion-launcher.elf` and
  `orion-playtime.elf`, and the folder `src/orion/` keeps its name: nobody
  sees them.

## Decided, not to be done

- Background music of the dashboards: no Xbox 360 dashboard had any. The
  player's own songs play instead.
- A Media section: apps do that on this console.
- Genre and number of players.
- Making LaunchBox's index needs about 100 of the app's 128 MB for a moment,
  and a favorite or a new name takes one frame of about 60 ms. Both are fine
  as they are.
