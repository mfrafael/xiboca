<div align="center">

<img src="docs/images/icon.png" width="128" alt="">

# Xiboca

**The four dashboards of the Xbox 360, for a jailbroken PS5.**

Your PS5 and PS4 games, homebrew and emulated games in one library.<br>
A swipe across the touchpad changes the dashboard, on any screen.

<a href="https://mfrafael.github.io/xiboca/"><img src="docs/images/button-demo.svg" height="52" alt="Play the demo"></a>
<a href="https://github.com/mfrafael/xiboca/releases/latest"><img src="docs/images/button-download.svg" height="52" alt="Download"></a>

[What it does](#what-it-does) · [Install](#install) · [Buttons](#buttons) · [Languages](docs/LANGUAGES.md) · [Building it](#building-it) · [Credits](#credits-and-licence)

</div>

| Blades, 2005 | NXE, 2008 |
| :---: | :---: |
| ![Blades: a list of games between its tabs](docs/images/blades.jpg) | ![NXE: a deck of tiles over a green horizon](docs/images/nxe.jpg) |
| **Kinect, 2010** | **Metro, 2011** |
| ![Kinect: white tiles with a green swoosh](docs/images/kinect.jpg) | ![Metro: a grid of covers](docs/images/metro.jpg) |

Every dashboard has the same functions, each drawn its own way:

| | |
| :---: | :---: |
| ![More as a blade](docs/images/blades-more.jpg)<br>More, in Blades | ![More as the guide](docs/images/nxe-more.jpg)<br>More, in NXE |
| ![More as a light guide](docs/images/kinect-more.jpg)<br>More, in Kinect | ![More as tiles](docs/images/metro-more.jpg)<br>More, in Metro |
| ![Settings in two panes](docs/images/kinect-settings.jpg)<br>Settings, in Kinect | ![Search, with covers as you type](docs/images/search.jpg)<br>Search, in every console at once |

<sub>The games in these pictures are invented.</sub>

Xiboca is a modified version of
[ORION Media Center](https://github.com/XeN-Made/Orion-Media-Center) by
BlackBearReloaded; see [Credits and licence](#credits-and-licence).

## What it does

- **Games**: the PS5 and PS4 games installed on the console, in folders, and
  mounted by ShadowMountPlus.
- **Emulators**: the games of RetroArch, PS5SX2, PSwanStation, Porpoise,
  ProsperoEden, PS5-ECAM and PS5X360, one system at a time. A game opens
  straight in its emulator.
  Tested so far with installed PS5 and PS4 games and with RetroArch only: the
  other emulators, PS3, Xbox 360 and Switch among them, are still to be tried.
- **Apps**: homebrew and ELF programs (`/data/xiboca/payloads`).
- **Games elsewhere**: on a shared folder of a computer or NAS, or on a USB
  drive. RetroArch can play over the network without copying; games for the
  other emulators are copied when first opened.
- **Covers** from LaunchBox and, with a key of your own, SteamGridDB; any
  title's picture can be chosen by hand, and changed back to automatic.
- **Favorites, search, sorting, renaming, hiding, play time**.
- **Translations**: each language is one file, and anyone can add theirs
  ([how](docs/LANGUAGES.md)).
- **Sound**: each dashboard's own sounds, your own songs in the background
  and, for PS5 and PS4 games, the game's own song while it is chosen. Each
  has its level in Settings, Sound; Off turns it off.

## What you need

- A jailbroken PS5 you own.
- **ShadowMountPlus**, which puts Xiboca on the home screen and opens it.
- An **ELF loader** (port 9021), which many jailbreaks already start: Xiboca
  closes as a game opens, and a small helper sent there opens it.
- To copy Xiboca over: an **FTP server** on the console (port 2121).
- For emulated games, the emulators themselves.

## Install

1. Download the zip from [Releases](https://github.com/mfrafael/xiboca/releases/latest)
   and extract it. Inside is a folder named `PPSA99720`: that is the app.
2. Copy that folder whole to `/data/homebrew/` on the console, with an FTP
   client in binary mode.
3. Wait about ten seconds: Xiboca appears on the home screen.
4. Open it. The first time, it asks where your games are.

Its title ID is `PPSA99720`, and it keeps its own files in `/data/xiboca`.

To update, close Xiboca and copy the new folder over the old one, without
deleting the old one first. Settings,
covers and favorites are not in that folder, so they stay.

## Buttons

| Button | What it does |
| --- | --- |
| Cross / Circle | Open / go back |
| Square | Add to Favorites, or remove |
| Triangle | Search |
| Options | More: details, rename, choose picture, hide |
| R3 | Change the order |
| L2 / R2 | Change section |
| L1 / R1 | Change system, in Emulators |
| Touchpad swipe | Change the look |
| Touchpad click | Help, on any screen |

Settings, System shows them as Xbox or as PlayStation buttons.

Endless scrolling, in Settings, System, joins the ends of the lists: after the
last game comes the first again. It starts off. In Metro, where moving past an
end goes to the next section, L2 and R2 do that while it is on.

## Where your games are

Settings, **Game Locations** adds and removes places: a folder on this
console, a USB drive, or a shared folder on the network. For a shared folder
it looks for the computers by itself, and **How to share a folder** explains
the computer's side, step by step.

New games show up by themselves.

## From a browser

While Xiboca is open, a phone or computer on the same network can open
`http://<the console's address>:9062` to type a SteamGridDB key, add a
network folder, or download the logs. The address is shown in Settings. The
keys stay on the console, in `/data/xiboca/keys.txt`.

## If something goes wrong

- **A game does not open**: check that the ELF loader is running (it has to
  be loaded again after each jailbreak).
- **A game does not show**: look in Settings, Emulators (is its system
  shown?) and Game Locations, then use **Look for games again**.
- **Anything else**: download the logs from the page above. They hold no
  keys, but they do show addresses of your network.

## Building it

Linux or WSL; [docs/platform/GETTING_STARTED.md](docs/platform/GETTING_STARTED.md)
sets up the tools and [AGENTS.md](AGENTS.md) explains the repository.

```bash
make test-unit                             # the tests
tools/host-snapshots.sh build/snapshots all  # pictures of every look, on the PC
make                                       # the PS5 app folder, in dist/PPSA99720
```

## Credits and licence

Xiboca is Copyright (C) 2026 mfrafael, and is based on **ORION Media
Center**, Copyright (C) 2026 BlackBearReloaded, published by
[XeN-Made](https://github.com/XeN-Made/Orion-Media-Center). ORION gave it
its engine: drawing, sound, the library, the emulators, network drives and
starting games. Xiboca starts from ORION 01.201.000 (commit `ad60f92`) and has
changed it since December 12, 2026: the four looks and their screens are new,
and ORION's own interface is gone. ORION's history is in its own repository.

ORION is itself built on
[ps5-homebrew-ui](https://github.com/blackbearreloaded/ps5-homebrew-ui) and
[ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate),
also by BlackBearReloaded.

Most of the pictures, scenes and sounds of the Xbox 360 dashboards were taken
out of the console's files by
[ThatsAll-Folks, in 360dasharchive](https://github.com/ThatsAll-Folks/360dasharchive).
Without that work the looks could not be this close to the originals.

Both ORION and Xiboca are free software under the **GNU General Public
License, version 3 or later** ([LICENSE](LICENSE)), with no warranty. Whoever
gets a copy of the app may have its source, and may change and share it under
the same licence.

The licence covers the code. The pictures, sounds, videos and scenes of the
Xbox 360 dashboards belong to Microsoft, and are **not** covered by it.
Xiboca is a personal project, not affiliated with or endorsed by Microsoft
or Sony. Third-party code, fonts and assets are listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
