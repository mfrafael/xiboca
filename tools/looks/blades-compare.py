#!/usr/bin/env python3
# Dashboard looks - Blades next to the original, one row per blade.
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
"""Usage: blades-compare.py SNAPSHOTS REFERENCES OUT.png

SNAPSHOTS is a folder from `tools/host-snapshots.sh <dir> blades`.
REFERENCES holds place1.png .. place5.png: frames of a capture of the
original dashboard (2.0.6717, silver blades) resting on each blade, taken
from the video "Xbox 360 Original Blades Dashboard HD" (1280 x 720) at

    place 1  marketplace   4.5 s
    place 2  xbox live    10.0 s
    place 3  games        53.0 s
    place 4  media        54.5 s
    place 5  system       55.5 s

for example `ffmpeg -ss 4.5 -i <video> -frames:v 1 place1.png`. The frames
are not ours and stay out of the repository.

OUT.png has one row per place: the original on the left, Blades on the
right, and between them the two laid over each other at half strength
(where the shapes line up the middle picture is sharp). Blades swaps the
second and third places' colours; compare their shapes, not their hues.
"""

import sys
from pathlib import Path

from PIL import Image

SLOTS = ["slot1-favorites", "slot2-games", "slot3-emulators", "slot4-apps", "slot5-system"]
WIDTH, HEIGHT = 640, 360


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    snapshots, references, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    sheet = Image.new("RGB", (WIDTH * 3, HEIGHT * len(SLOTS)))
    for row, slot in enumerate(SLOTS):
        ours = next(snapshots.glob(f"*-blades-{slot}.png"), None)
        theirs = references / f"place{row + 1}.png"
        if ours is None or not theirs.exists():
            sys.exit(f"missing {slot} snapshot or {theirs.name}")
        a = Image.open(theirs).convert("RGB").resize((WIDTH, HEIGHT), Image.LANCZOS)
        b = Image.open(ours).convert("RGB").resize((WIDTH, HEIGHT), Image.LANCZOS)
        sheet.paste(a, (0, row * HEIGHT))
        sheet.paste(Image.blend(a, b, 0.5), (WIDTH, row * HEIGHT))
        sheet.paste(b, (WIDTH * 2, row * HEIGHT))
    sheet.save(out)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
