#!/usr/bin/env python3
# Dashboard looks - Redraws the looks' small icons large enough for a 4K screen.
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The consoles drew for 720p and have no larger picture of these. Each is
# enlarged smoothly, then every edge is drawn again as thin as the new size
# allows: a pixel moves towards the lighter or the darker side of the edge it
# is on. Flat areas and slow gradients stay as they were. Run after
# prepare-assets.py and prepare-blades.py; a picture already enlarged is left.

import pathlib
import sys

import numpy as np
from PIL import Image

looks = pathlib.Path(__file__).resolve().parents[2] / "assets/looks"

# Pictures -> the width they come in, how many times larger they get: about
# what they cover on a 4K screen, as there are no mipmaps to shrink them by.
ICONS = {
    "nxe/glossy-[!d]*": (None, 2), "nxe/glossy-disc": (200, 2), "nxe/legend-*": (32, 3), "nxe/marker": (17, 2), "nxe/orb": (108, 2),
    "kinect/icon-musiclib": (192, 2), "kinect/icon-settings": (192, 2), "kinect/icon-disc": (192, 2),
    "kinect/icon-picturelib": (192, 2), "kinect/button-*": (32, 4), "kinect/orb": (96, 3),
    "metro/button-*": (32, 4), "metro/icon-disc": (96, 3), "metro/icon-themes": (96, 3), "metro/icon-sound": (96, 3),
    "metro/icon-games": (96, 3), "metro/icon-console": (64, 4),
    "blades/button-*": (64, 2), "blades/icon-disc": (96, 2), "blades/icon-appearance": (64, 3),
    "blades/icon-system": (64, 3), "blades/icon-games": (64, 3), "blades/icon-folder": (128, 2),
    "blades/icon-locked": (128, 2),
}
# The NXE's glossy pictures have each their own width.
GLOSSY = {"glossy-disc": 200, "glossy-games": 227, "glossy-music": 207, "glossy-photos": 227,
          "glossy-settings": 170, "glossy-videos": 232}


def along(v, window, pick):
    # The same filter down the columns, then along the rows.
    reach = window // 2
    for _ in range(2):
        padded = np.pad(v, ((reach, reach), (0, 0)), mode="edge")
        v = pick(np.lib.stride_tricks.sliding_window_view(padded, window, axis=0)).T
    return v


def blur(v, sigma):
    reach = max(1, round(3 * sigma))
    x = np.arange(-reach, reach + 1)
    weights = np.exp(-0.5 * (x / sigma) ** 2)
    weights /= weights.sum()
    return along(v, 2 * reach + 1, lambda w: w @ weights)


def enlarge(image, times):
    a = np.asarray(image.convert("RGBA")).astype(np.float32) / 255.0
    a[..., :3] *= a[..., 3:]  # or the colour of clear pixels bleeds into the edges
    pad = 4
    a = np.pad(a, ((pad, pad), (pad, pad), (0, 0)), mode="edge")
    size = (a.shape[1] * times, a.shape[0] * times)
    reach = 2 * round(0.9 * times) + 1
    out = np.empty((size[1], size[0], 4))
    for c in range(4):
        v = blur(np.asarray(Image.fromarray(a[..., c]).resize(size, Image.BICUBIC)), 0.35 * times)
        low = blur(along(v, reach, lambda w: w.min(axis=-1)), 0.5 * times)
        high = blur(along(v, reach, lambda w: w.max(axis=-1)), 0.5 * times)
        span = np.maximum(high - low, 1e-6)
        t = np.clip((v - low) / span, 0.0, 1.0)
        drawn = low + span * np.clip((t - 0.5) * times * 1.1 + 0.5, 0.0, 1.0)
        # Only where there is an edge: slow gradients keep their shades.
        edge = np.clip((span - 0.16) / 0.14, 0.0, 1.0)
        out[..., c] = v + (drawn - v) * edge
    cut = pad * times
    out = np.clip(out[cut:-cut, cut:-cut], 0.0, 1.0)
    alpha = out[..., 3:]
    colour = np.minimum(1.0, out[..., :3] / np.maximum(alpha, 1e-3))
    out[..., :3] = np.where(alpha > 1e-3, colour, 0.0)
    return Image.fromarray((out * 255.0 + 0.5).astype(np.uint8), "RGBA")


def main():
    for pattern, (width, times) in ICONS.items():
        for path in sorted(looks.glob(pattern + ".png")):
            image = Image.open(path)
            if image.width != (width or GLOSSY[path.stem]):
                print(f"{path.relative_to(looks)}: left, {image.width} wide")
                continue
            large = enlarge(image, times)
            large.save(path, optimize=True)
            print(f"{path.relative_to(looks)}: {image.width} -> {large.width}")


if __name__ == "__main__":
    sys.exit(main())
