#!/usr/bin/env python3
# Dashboard looks - Copy the Blades scenes and sounds from the extracted 2.0.6717 dashboard.
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# usage: tools/looks/prepare-blades.py <extracted 6717 folder>
#
# The folder is the owner's extraction of the original Blades dashboard
# (2.0.6717, the last before the NXE): one sub-folder per XUIZ package under
# x/. Blades draws the dashboard's own scenes (XUR v5): the main scene
# and the general skin (the default theme: silver blades over the swirl;
# dashskn1/2 hold the other themes' blade skins), plus the pictures they
# name, and the sounds the main scene and the buttons play (XMA, decoded by
# ffmpeg to the 48 kHz stereo WAVs the mixer reads, named for the cues of the
# Blades sound set; src/looks/blades.cpp maps the scene's file names).
# They are not ours to publish: this repository stays private. The extractor
# itself never comes here.
import re
import shutil
import subprocess
import sys
import wave
from pathlib import Path

root = Path(__file__).resolve().parents[2]
out = root / "assets" / "looks" / "blades"
sounds = root / "assets" / "audio" / "sfx" / "blades"

SCENES = [
    ("dashmain", "dashmain.xur"),
    ("dashuisk", "skin.xur"),
]

# The package, its sound file -> the cue recording it becomes, and its gain in
# dB: what brings it to the same loudness as the others (-20 LUFS over its
# loudest tenth of a second), the owner's choice; in the original's own mix the
# buttons are far louder than the blades. shrdres is the console's shared file
# (shrdres.xzp, next to dash.xex): the buttons' sounds, which the skin names
# (sharedres://btn_Focus.xma).
SOUNDS = [
    ("dashmain", "dash_BladeSwitch_1", "tab_01", -11.5),
    ("dashmain", "dash_BladeSwitch_2", "tab_02", -11.4),
    ("dashmain", "dash_BladeSwitch_3", "tab_03", -11.3),
    ("dashmain", "dash_BladeSwitch_4", "tab_04", -12.0),
    ("dashcomm", "tab_Switch", "tab_05", -5.9),
    ("dashmain", "dash_2ndLevelOpen", "open_01", -10.3),
    ("dashmain", "dash_2ndLevelOpen", "modal_open_01", -10.3),
    ("dashmain", "dash_2ndLevelClose", "modal_close_01", -11.5),
    ("dashmain", "dash_Blink", "reveal_01", -4.9),
    ("dashmain", "dash_BladeLand", "place_01", -4.3),
    ("shrdres", "btn_Focus", "focus_01", -4.9),
    ("shrdres", "btn_Select", "select_01", -5.3),
    ("shrdres", "btn_Back", "back_01", -6.2),
]
# A refusal (the end of a list) is silent, the owner's choice. The cue needs a
# file all the same: without one another look's sound plays.
SILENT = ["error_01"]


def picture_names(data):
    # XUR strings are UTF-16BE; picture paths end in .png, sometimes with a
    # "common://" or similar prefix.
    text = data.decode("utf-16-be", errors="replace")
    names = set()
    for match in re.finditer(r"[\w./:-]+\.png", text, re.IGNORECASE):
        names.add(match.group(0).split("://")[-1].split("/")[-1])
    return names


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__ or "usage: prepare-blades.py <extracted 6717 folder>")
    source = Path(sys.argv[1]) / "x"
    if not source.is_dir():
        sys.exit(f"no x/ folder in {sys.argv[1]}")
    out.mkdir(parents=True, exist_ok=True)
    lines = ["Blades: files copied from the extracted 2.0.6717 dashboard (dash.xex)", ""]
    wanted = set()
    for package, name in SCENES:
        path = source / package / name
        data = path.read_bytes()
        shutil.copyfile(path, out / name)
        lines.append(f"{name}  <- package {package}")
        # Both byte alignments: a string may start at an odd offset.
        wanted |= picture_names(data) | picture_names(data[1:])
    for name in sorted(wanted):
        found = sorted(source.glob(f"*/{name}"))
        if not found:
            lines.append(f"{name}  (named by a scene, not in any package)")
            continue
        shutil.copyfile(found[0], out / name)
        lines.append(f"{name}  <- package {found[0].parent.name}")
    sounds.mkdir(parents=True, exist_ok=True)
    lines.append("")
    for package, name, cue, gain in SOUNDS:
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-i", str(source / package / f"{name}.xma"),
             "-af", f"volume={gain}dB", "-ar", "48000", "-ac", "2", "-c:a", "pcm_s16le",
             str(sounds / f"{cue}.wav")],
            check=True)
        lines.append(f"audio/sfx/blades/{cue}.wav  <- package {package}, {name}.xma, {gain:+} dB")
    for cue in SILENT:
        with wave.open(str(sounds / f"{cue}.wav"), "wb") as clip:
            clip.setnchannels(2)
            clip.setsampwidth(2)
            clip.setframerate(48000)
            clip.writeframes(bytes(4 * 480))
        lines.append(f"audio/sfx/blades/{cue}.wav  (10 ms of silence)")
    (out / "SOURCES.txt").write_text("\n".join(lines) + "\n")
    print(f"{len(SCENES)} scenes, {len(wanted)} pictures named, {len(SOUNDS)} sounds")


if __name__ == "__main__":
    main()
