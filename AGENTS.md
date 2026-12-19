# Instructions for AI agents

What this repository is, how to work in it, and what "done" means here.

## What this is

Xiboca: an Xbox 360-style dashboard for a jailbroken PS5 (title `PPSA99720`,
user guide in [README.md](README.md)). It is a modified version of ORION
Media Center (GPL-3.0-or-later), whose engine it keeps and whose interface it
replaced with four looks: Blades, NXE, Kinect and Metro.

Everything on screen is drawn through OpenGL by `src/gfx`. Do not add another
rendering path.

## Repository map

```
src/concepts/      the four looks, one file each, and their registry
src/looks/         what the looks share: More, Details, Settings, Help, search, covers, network
src/xui/           reader and painter of the Xbox 360's own scenes (XUR v5)
src/app/           the shell that runs the looks, and the tour (scripted input)
src/library/       titles, emulators, pictures, favourites
src/orion/         ORION's services: prefs, play time, shares, drives, RomM, the browser page, the launch scene
src/ui/            fonts, button glyphs, motion helpers
src/gfx/           draw list, GL batch, fonts, renderer
src/audio/         mixer, cues, music, a title's own song
src/core/          input, springs, settings, save files, zip
src/platform/ps5/  display, controller, audio output, system services
payload/           the two helpers sent to the ELF loader: launcher, playtime
host/              the PC renderer
tests/unit/        GoogleTest suite, no OpenGL needed
tools/             build, pictures, fonts, checks; tools/looks prepares the looks' assets
assets/            baked fonts, sounds by set, boot videos, the looks' pictures and scenes
sce_sys/           what the home screen shows: icon, backgrounds, param.json
docs/              the guides
```

Guides: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md),
[docs/PERFORMANCE.md](docs/PERFORMANCE.md),
[docs/CONSOLE_VALIDATION.md](docs/CONSOLE_VALIDATION.md),
[docs/platform/](docs/platform/) (building, packaging, deploying),
[BACKLOG.md](BACKLOG.md).

## The loop

```bash
tools/host-snapshots.sh build/snapshots <look|all>   # PNG pictures, drawn on the PC
make test-unit                                       # tests, sanitizers on
make                                                 # the PS5 app folder in dist/
make lint                                            # format, static analysis, metadata
```

1. Change code.
2. Draw the look and **look at the pictures**. A build that compiles proves
   nothing about a screen. Crop and enlarge anything you are unsure about.
3. Run the tests.
4. Build for the PS5.

The preview is the same UI code and shaders as on the console, drawn
off-screen by Mesa. It needs Linux or WSL with `clang`, `ninja`, `libegl-dev`,
`libgl-dev` and Python 3; no console and no GPU. Looks are `blades`, `nxe`,
`kinect` and `metro`; a picture is taken at each named step of the look's
`tour()`. Each line printed must say `GL error 0x0`.

| Setting | What it does |
| --- | --- |
| `HUI_LIBRARY=tests/fixtures/showcase` | A fuller library of invented games. The default is `tests/fixtures/library` |
| `HUI_PREFS='{...}'` | Starts with that `library.json` |
| `HUI_LANGUAGE=pt-BR` | Draws in that language: longer words must fit too |
| `HUI_START_SCREEN=<dir>` | Frames of the boot video |
| `HUI_LAUNCH_SCENE=<dir>` | Frames of the scene played as a game opens |

An empty library (a folder with an empty `homebrew` in it) is a state of its
own: check it too.

What the preview cannot tell: frame rate, how the sounds and the rumble feel,
and navigation with a controller. Say they are not verified.

## Rules

**Looks**

- A function goes into all four looks at once, with its button in each look's
  legend. No hidden functions.
- More, Details, Settings and Help are drawn in each look's own native
  format. What a look does and plays comes from the original dashboard: no
  animation or sound it did not have.
- No low-definition picture anywhere: the TV may be 4K.
- Think of someone opening the app for the first time: nothing may need a
  terminal or a file edited by hand.
- Text is written in English and shown through `i18n::tr`, `trf` (never glued
  together from pieces: word order changes) or `marked` in a table. After
  changing one, `tools/languages.py template` and `update` on each file of
  `assets/languages`, then translate what is empty. [docs/LANGUAGES.md](docs/LANGUAGES.md)
- Lay out in the 1920 x 1080 virtual canvas. Text is placed by its baseline.
- `update()` owns all state and animation, driven by `dt`. `draw()` is `const`
  and may run more than once per frame.
- Use `Action::confirm` and `Action::back`, never the physical buttons.

**Code**

- C++20. The PS5 build has no exceptions and no RTTI: no `try`, `throw`,
  `dynamic_cast` or `typeid`.
- No warnings. Tests compile with `-Wall -Wextra -Wpedantic -Werror` and run
  under AddressSanitizer and UndefinedBehaviorSanitizer.
- Format with `make format`.
- `concept` is a C++20 keyword. Name variables `design`.
- Comments explain *why*: the technique, the constraint, the trap.

**Headers and licence**

- Every source file starts with its name and purpose, its copyright and
  `SPDX-License-Identifier: GPL-3.0-or-later`. `make lint` checks it.
- A file from ORION keeps `ORION Media Center - ...` and
  `Copyright (C) 2026 BlackBearReloaded`, with `Copyright (C) 2026 mfrafael`
  under it once changed. Never remove ORION's lines: the licence asks for them.
- A new file says `Dashboard looks - ...` and `Copyright (C) 2026 mfrafael`.
- Anything third-party goes into
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) with its licence.

**Tests**

- `tests/unit/concepts_test.cpp` runs every look through its tour and random
  inputs. New behaviour brings tests of its own, seen failing first.
- New test files, and source files tests use, go in `tests/unit/sources.txt`.
  Tests need no OpenGL.
- Games, people and addresses in tests are invented.

**Git**

- Small commits with one-line imperative subjects. No body, no trailers.
- Never commit build output, console evidence, addresses of machines,
  personal paths, keys or anything extracted from a console that is not
  already part of the looks.

## Console work

Read [docs/CONSOLE_VALIDATION.md](docs/CONSOLE_VALIDATION.md) first.

- Ask the owner before running anything on a console, unless they already
  said it is fine.
- A line `quit - <token>` in `/data/homebrew/<TITLE_ID>/dev/request.txt` makes
  the running app close itself. Do not kill a title that is rendering.
- If the console stops answering, stop. Report what you saw. Do not retry.
- Never touch the console's settings, or the player's games, saves and BIOS.

Facts the tooling depends on:

- The app writes its log to `/download0/hui/dev`, mounted only while it runs.
  From a PC that is `/mnt/sandbox/<TITLE_ID>_000/download0/hui/dev`, readable
  over FTP.
- The install folder is `/app0` inside the app.
- The console registers a new title about ten seconds after its folder stops
  changing, and copies the home-screen pictures once at that moment
  (`/user/app/<TITLE_ID>/sce_sys`, `/user/appmeta/<TITLE_ID>`).

## What "done" means

- The pictures look right and you have looked at each one that changed.
- `make test-unit` passes; `make` builds without warnings.
- Docs that mention what you changed are updated.
- You say plainly what you did not verify.

## Pitfalls that have already cost time here

- Springs need a `snap()` at start-up, or the first frame animates in from
  zero.
- A `static` local inside `draw()` is shared by every instance. Keep state in
  members.
- `push_opacity` fades every shape separately: a surface with a shadow under
  it turns grey as it fades. Fade a veil of the page colour over it instead.
- `std::memcpy` with a null pointer is undefined even for zero bytes.
- A long string literal split across two lines inside an array looks like a
  missing comma to the compiler (`-Wstring-concatenation`).
- Float loop counters fail static analysis. Count steps with an `int`.
- The console's FTP server lists only the current directory, has no `MDTM`
  and no `NLST`: change into a folder, then `MLSD`.
- Killing a native title that is still rendering has been followed by lost
  consoles. The app ends itself with `sceSystemServiceLoadExec("exit", NULL)`;
  `exit()` and `_Exit()` end in the system's crash reporter.
