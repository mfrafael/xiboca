#!/usr/bin/env python3
# Dashboard looks - Settings' icons a look has no large picture for.
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Dashboard, for the NXE and Kinect: neither has a large picture for themes, so Metro's (a television and a
# paintbrush) is dressed as theirs are: for the NXE white to lime with a
# curved gloss, a shadow and a reflection; for Kinect its grey gradient. Run
# after enlarge-icons.py.

import pathlib

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

looks = pathlib.Path(__file__).resolve().parents[2] / "assets/looks"


def ramp(stops, t):
    xs = [s[0] for s in stops]
    return np.stack([np.interp(t, xs, [s[1][c] for s in stops]) for c in range(3)], axis=-1)


def shape(width):
    icon = Image.open(looks / "metro/icon-themes.png").convert("RGBA").getchannel("A")
    icon = icon.crop(icon.getbbox())
    return icon.resize((width, round(icon.height * width / icon.width)), Image.LANCZOS)


def folder(width):
    # Game Locations: a folder, its front a little lower than its back, with
    # the looks' controller (Metro's, the sharpest) cut out of it.
    k = 4
    w, h = width * k, round(width * 0.8) * k
    icon = Image.new("L", (w, h))
    draw = ImageDraw.Draw(icon)
    r = round(w * 0.05)
    draw.rounded_rectangle([0, 0, w * 0.42, h * 0.4], r, fill=255)
    draw.polygon([(w * 0.38, 0), (w * 0.42, 0), (w * 0.5, h * 0.12), (w * 0.38, h * 0.12)], fill=255)
    draw.rounded_rectangle([0, h * 0.1, w - 1, h * 0.6], r, fill=255)
    draw.rectangle([0, h * 0.235, w, h * 0.28], fill=0)
    draw.rounded_rectangle([0, h * 0.28, w - 1, h - 1], r, fill=255)
    pad = Image.open(looks / "metro/icon-games.png").convert("RGBA").getchannel("A")
    pad = pad.crop(pad.getbbox())
    high = round(h * 0.46)
    pad = pad.resize((round(pad.width * high / pad.height), high), Image.LANCZOS)
    icon.paste(0, ((w - pad.width) // 2, round(h * 0.64 - high / 2)), pad)
    return icon.resize((width, h // k), Image.LANCZOS)


def glossy(mask=None):
    # The size and the place of the NXE's camera, glossy-photos.png.
    size = (454, 536)
    mask = mask or shape(360)
    w, h = mask.size
    left, top = (size[0] - w) // 2, 350 - h
    y, x = np.mgrid[0:h, 0:w].astype(float)
    upper = ramp([(0, (252, 252, 252)), (1, (226, 227, 222))], y / h)
    lower = ramp([(0, (208, 212, 190)), (0.45, (194, 211, 110)), (1, (204, 236, 22))], y / h)
    curve = 0.56 * h - 0.16 * h * np.sin(np.pi * np.clip(x / w, 0, 1) * 0.9)
    under = np.clip(y - curve, 0, 1)[..., None]
    colour = (upper * (1 - under) + lower * under).astype(np.uint8)
    icon = Image.fromarray(colour, "RGB").convert("RGBA")
    icon.putalpha(mask)
    out = Image.new("RGBA", size)
    shadow = Image.new("L", size)
    shadow.paste(mask, (left + 2, top + 5))
    shadow = shadow.filter(ImageFilter.GaussianBlur(5)).point(lambda v: round(v * 0.42))
    dark = Image.new("RGBA", size, (30, 60, 0, 0))
    dark.putalpha(shadow)
    out = Image.alpha_composite(out, dark)
    layer = Image.new("RGBA", size)
    layer.paste(icon, (left, top))
    out = Image.alpha_composite(out, layer)
    mirror = np.asarray(icon.transpose(Image.FLIP_TOP_BOTTOM)).copy()
    mirror[..., :3] = 248
    fade = np.clip(1 - y / (0.5 * h), 0, 1) * 0.36
    mirror[..., 3] = (mirror[..., 3] * fade).astype(np.uint8)
    layer = Image.new("RGBA", size)
    layer.paste(Image.fromarray(mirror, "RGBA"), (left, 350 + 8))
    return Image.alpha_composite(out, layer)


def grey(mask=None):
    mask = mask or shape(330)
    h, w = mask.height, mask.width
    y = np.mgrid[0:h, 0:w][0] / h
    fill = ramp([(0, (0xa2, 0xa7, 0xac)), (1, (0x5c, 0x65, 0x70))], y).astype(np.uint8)
    icon = Image.fromarray(fill, "RGB").convert("RGBA")
    icon.putalpha(mask)
    out = Image.new("RGBA", (384, 384))
    out.paste(icon, ((384 - w) // 2, (384 - h) // 2))
    return out


def blades_note():
    # Sound, for Blades: its music is a disc with a note, next to Metadata's
    # disc. Metro's note (ico_96x_SongFile), in the two tones of the Blades
    # icons, a curve between them, over their dark edge down to the left.
    side = 192
    icon = Image.open(looks / "metro/icon-sound.png").convert("RGBA").getchannel("A")
    icon = icon.crop(icon.getbbox())
    height = 168
    icon = icon.resize((round(icon.width * height / icon.height), height), Image.LANCZOS)
    mask = Image.new("L", (side, side))
    mask.paste(icon, ((side - icon.width) // 2 + 3, 9))
    return blades_icon(mask)


def blades_folder():
    mask = Image.new("L", (192, 192))
    icon = folder(168)
    mask.paste(icon, (15, (180 - icon.height) // 2))
    return blades_icon(mask)


def blades_icon(mask):
    side = mask.width
    front = np.asarray(mask) / 255.0
    edge = np.zeros_like(front)
    for step in range(9):  # the edge is solid: the shape drawn out, not a shadow
        dx, dy = round(step * 0.75), step
        moved = np.zeros_like(front)
        moved[dy:, : side - dx] = front[: side - dy, dx:]
        edge = np.maximum(edge, moved)
    y, x = np.mgrid[0:side, 0:side].astype(float)
    curve = 112 - 46 / (1 + np.exp(-(x - 96) / 16))
    light = np.clip(curve - y + 0.5, 0, 1)
    glass = front * (0.55 + 0.14 * light)
    dark = edge * (1 - front) * 0.55
    alpha = glass + dark
    grey = np.where(alpha > 0, 255 * glass / np.maximum(alpha, 1e-6), 0)
    return Image.fromarray(np.dstack([grey] * 3 + [alpha * 255]).round().astype(np.uint8), "RGBA")


blades_note().save(looks / "blades/icon-sound.png", optimize=True)
glossy().save(looks / "nxe/glossy-dashboard.png", optimize=True)
grey().save(looks / "kinect/icon-dashboard.png", optimize=True)
blades_folder().save(looks / "blades/icon-locations.png", optimize=True)
glossy(folder(350)).save(looks / "nxe/glossy-locations.png", optimize=True)
grey(folder(300)).save(looks / "kinect/icon-locations.png", optimize=True)
white = Image.new("RGBA", (288, 288), (235, 235, 235, 0))
ball = folder(236)
white.paste(Image.merge("RGBA", [ball.point(lambda v: 235)] * 3 + [ball]), (26, (288 - ball.height) // 2))
white.save(looks / "metro/icon-locations.png", optimize=True)
