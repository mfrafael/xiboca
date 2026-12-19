#!/usr/bin/env python3
# Dashboard looks - Prepare the looks' pictures and sounds from a Xenia Dashboard checkout.
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# usage: tools/looks/prepare-assets.py <xenia-dashboard checkout>
#
# The pictures and sounds come from the user's own dashboards, as the Xenia
# Dashboard imported them: NXE 2.0.7371 (assets/nxe/manifest.json names each
# one by its source), Kinect 2.0.13604, Metro 2.0.15574 and the Blades (the
# MC360 skin's pieces), all under skins/<look>/assets.
# They are not ours to publish: this repository stays private. What those
# skins draw with CSS or SVG (the NXE floor and ripple ring, the Kinect swoosh,
# the grey shading of some Kinect pictograms) is drawn here, from the same
# measurements.
import json
import shutil
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1920, 1080
root = Path(__file__).resolve().parents[2]
looks = root / "assets" / "looks"
sfx = root / "assets" / "audio" / "sfx"


def by_source(manifest, suffix):
    for asset in manifest["assets"].values():
        if asset["source"].endswith(suffix):
            return asset["file"]
    sys.exit(f"missing in the manifest: {suffix}")


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def hexrgb(value):
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def floor(horizon_file):
    # The top of a huge grey sphere: CSS left -40vw, width 180vw, top 56vh,
    # height 150vh, border-radius 50% / 9%, a vertical gradient, a soft white
    # glow along the rim, and the dashboard's horizon glow over it.
    vw, vh = W / 100, H / 100
    left, width, top, height = -40 * vw, 180 * vw, 56 * vh, 150 * vh
    stops = [(0, "d4dadd"), (.06, "a9b2b6"), (.16, "848f94"), (.30, "626d72"), (.45, "4c565b"), (1, "4c565b")]
    gradient = Image.new("RGBA", (W, H))
    px = gradient.load()
    for y in range(H):
        t = (y - top) / height
        colour = hexrgb(stops[0][1])
        for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
            if t0 <= t <= t1:
                colour = lerp(hexrgb(c0), hexrgb(c1), (t - t0) / (t1 - t0))
                break
        for x in range(W):
            px[x, y] = colour + (255,)
    scale = 4  # draw the rim large, then shrink: an anti-aliased edge
    mask = Image.new("L", (W * scale, H * scale), 0)
    ImageDraw.Draw(mask).ellipse(
        [left * scale, top * scale, (left + width) * scale, (top + 2 * 13.5 * vh) * scale], fill=255)
    ImageDraw.Draw(mask).rectangle(
        [left * scale, (top + 13.5 * vh) * scale, (left + width) * scale, H * scale], fill=255)
    mask = mask.resize((W, H), Image.LANCZOS)
    glow = Image.new("RGBA", (W, H), (255, 255, 255, 0))
    glow.putalpha(mask.point(lambda a: a * 0x55 // 255))
    glow = glow.transform((W, H), Image.AFFINE, (1, 0, 0, 0, 1, 0.4 * vh)).filter(ImageFilter.GaussianBlur(0.8 * vh))
    out = Image.alpha_composite(Image.new("RGBA", (W, H), (0, 0, 0, 0)), glow)
    body = gradient.copy()
    body.putalpha(mask)
    out = Image.alpha_composite(out, body)
    horizon = Image.open(horizon_file).convert("RGBA")
    hw, hh = round(width * .6), round(6.6 * vh)
    horizon = horizon.resize((hw, hh), Image.LANCZOS)
    horizon.putalpha(horizon.getchannel("A").point(lambda a: a * 8 // 10))
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    layer.paste(horizon, (round(left + width * .2), round(top - 3.2 * vh)), horizon)
    return Image.alpha_composite(out, layer)


def ripple():
    # One wave of the orb's ripple: an ellipse ring (rx 92, ry 34, stroke 1.6
    # in a 210 x 100 box), drawn four times larger than it will be shown.
    k = 8
    image = Image.new("RGBA", (210 * k, 100 * k), (0, 0, 0, 0))
    ImageDraw.Draw(image).ellipse([(105 - 92) * k, (54 - 34) * k, (105 + 92) * k, (54 + 34) * k],
                                  outline=(0xc9, 0xd4, 0xcc, 255), width=round(1.6 * k))
    return image.resize((210 * 2, 100 * 2), Image.LANCZOS)


def nxe(xd):
    pictures, sounds = looks / "nxe", sfx / "nxe"
    manifest = json.loads((xd / "assets/nxe/manifest.json").read_text())
    source = lambda suffix: xd / "assets/nxe" / by_source(manifest, suffix)
    pictures.mkdir(parents=True, exist_ok=True)
    sounds.mkdir(parents=True, exist_ok=True)

    named = {
        "wallpaper": "/defaultbackground.jpg", "marker": "/MobyChannelZero.png", "orb": "/Legend_Menu.png",
        "legend-a": "/Legend_A.png", "legend-b": "/Legend_B.png", "legend-x": "/Legend_X.png",
        "legend-y": "/Legend_Y.png",
        "tile-blank": "/BlankGreen.jpg", "tile-games": "/Games.jpg", "tile-settings": "/Settings.jpg",
        "tile-music": "/Music.jpg", "tile-photos": "/Photos.jpg", "tile-videos": "/Videos.jpg",
        "glossy-disc": "/icon_disc.png", "glossy-games": "/icon_gamelib.png",
        "glossy-settings": "/icon_settings.png", "glossy-music": "/icon_musiclib.png",
        "glossy-photos": "/icon_picturelib.png", "glossy-videos": "/icon_videolib.png",
        "icon-profiles": "/ico_64x_profiles.png", "icon-themes": "/ico_64x_Themes.png",
        "icon-console": "/ico_64x_Console.png", "icon-folder": "/ico_96x_folder.png",
    }
    for name, suffix in named.items():
        image = Image.open(source(suffix)).convert("RGBA")
        if name == "wallpaper":
            image = image.resize((W, H), Image.LANCZOS)
        image.save(pictures / f"{name}.png", optimize=True)
    floor(source("/Aura_Horizon.png")).save(pictures / "floor.png", optimize=True)
    ripple().save(pictures / "ripple.png", optimize=True)

    # Cue -> the dashboard's own recording (see src/audio/cues.hpp): moving
    # along the deck is focus (right) and flip (left), a channel change is tab.
    cues = {
        "focus_01": "snd_panelright.xma", "flip_01": "snd_panelleft.xma", "select_01": "snd_buttonselect.xma",
        "back_01": "snd_buttonback.xma", "modal_open_01": "snd_panelunfold.xma",
        "modal_close_01": "snd_panelfold.xma", "tick_01": "btn_Focus.xma",
    }
    for cue, suffix in cues.items():
        shutil.copyfile(source("/" + suffix), sounds / f"{cue}.wav")
    shutil.copyfile(xd / "skins/nxe/assets/channel.wav", sounds / "tab_01.wav")
    report(pictures, sounds)


def report(pictures, sounds=None):
    line = f"{len(list(pictures.iterdir()))} pictures in {pictures.relative_to(root)}"
    if sounds is not None:
        line += f", {len(list(sounds.iterdir()))} sounds in {sounds.relative_to(root)}"
    print(line)


def quad_curve(p0, p1, p2, steps=48):
    return [((1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0],
             (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1])
            for t in (i / steps for i in range(steps + 1))]


def swoosh():
    # kinect-skin.js SWOOSH: six bands over a 418 x 320 tile, each "M x0 0 Q cx
    # cy x1 320 L 418 320 L 418 0 Z", drawn in order (later ones on top).
    bands = [(352, 420, 175, 222, "c6e86a", .55), (368, 428, 185, 250, "86c934", 1),
             (386, 436, 195, 290, "d4ec3a", 1), (398, 444, 200, 322, "9bd336", 1),
             (408, 450, 210, 360, "5fb526", 1), (414, 452, 220, 396, "8ccc2c", 1)]
    k = 4
    out = Image.new("RGBA", (418 * 2, 320 * 2), (0, 0, 0, 0))
    for x0, cx, cy, x1, colour, alpha in bands:
        layer = Image.new("RGBA", (418 * k, 320 * k), (0, 0, 0, 0))
        points = quad_curve((x0, 0), (cx, cy), (x1, 320)) + [(418, 320), (418, 0)]
        ImageDraw.Draw(layer).polygon([(x * k, y * k) for x, y in points],
                                      fill=hexrgb(colour) + (round(255 * alpha),))
        out = Image.alpha_composite(out, layer.resize(out.size, Image.LANCZOS))
    return out


def shaded(image):
    # .kn-shape: a white menu pictogram is only a shape; the Kinect tiles fill it
    # with the grey gradient of their own icons (#a2a7ac to #5c6570).
    image = image.convert("RGBA")
    w, h = image.size
    fill = Image.new("RGBA", (w, h))
    for y in range(h):
        colour = lerp(hexrgb("a2a7ac"), hexrgb("5c6570"), y / max(1, h - 1))
        for x in range(w):
            fill.putpixel((x, y), colour + (255,))
    fill.putalpha(image.getchannel("A"))
    return fill


def copy_png(source, target, size=None):
    image = Image.open(source).convert("RGBA")
    if size:
        image = image.resize(size, Image.LANCZOS)
    image.save(target, optimize=True)


def kinect(xd):
    src, pictures, sounds = xd / "skins/kinect/assets", looks / "kinect", sfx / "kinect"
    pictures.mkdir(parents=True, exist_ok=True)
    sounds.mkdir(parents=True, exist_ok=True)
    copy_png(src / "background.jpg", pictures / "background.png", (W, H))
    copy_png(src / "floor.png", pictures / "floor.png", (8, H))
    copy_png(src / "orb.png", pictures / "orb.png")
    for key in "abxy":
        copy_png(src / f"button-{key}.png", pictures / f"button-{key}.png")
    light = {"icon-folder", "icon-advanced", "icon-themes", "icon-pc", "icon-internet"}
    for icon in sorted(src.glob("icon-*.png")):
        image = Image.open(icon)
        (shaded(image) if icon.stem in light else image.convert("RGBA")).save(pictures / icon.name, optimize=True)
    swoosh().save(pictures / "swoosh.png", optimize=True)
    # Cue -> recording, as for the NXE: right along the row is focus, left is
    # flip, a channel change is tab; the dashboard's own focus sound is tick.
    cues = {"focus_01": "right", "flip_01": "left", "tab_01": "channel", "tick_01": "focus",
            "select_01": "select", "back_01": "back", "modal_open_01": "open", "modal_close_01": "close"}
    for cue, name in cues.items():
        shutil.copyfile(src / f"{name}.wav", sounds / f"{cue}.wav")
    report(pictures, sounds)


def metro(xd):
    # Metro plays the Kinect dashboard's sounds (the same files in 2.0.15574).
    src, pictures = xd / "skins/metro-v1/assets", looks / "metro"
    pictures.mkdir(parents=True, exist_ok=True)
    copy_png(src / "background.jpg", pictures / "background.png", (W, H))
    copy_png(src / "boxart.jpg", pictures / "boxart.png")
    for item in sorted(src.glob("*.png")):
        copy_png(item, pictures / item.name)
    report(pictures)


# The channels every look shows (src/looks/content.cpp), as the blades name
# them: one short word each, as the console's blades did ("games", "media",
# "system"). Longer names ran onto the blade's curved rim.
BLADE_LABELS = ["favorites", "games", "emulators", "apps", "system"]
# The blades themselves are the original's scenes (prepare-blades.py); these
# are drawn with them.
BLADE_PICTURES = ["button-a", "button-a-off", "button-b", "button-b-off", "button-x", "button-x-off",
                  "button-y", "button-y-off", "icon-appearance", "icon-folder", "icon-games",
                  "icon-locked", "icon-system"]


def blades(xd):
    src, pictures = xd / "skins/blades/assets", looks / "blades"
    pictures.mkdir(parents=True, exist_ok=True)
    for name in BLADE_PICTURES:
        copy_png(src / f"{name}.png", pictures / f"{name}.png")
    # The swirl's 61 frames (256 x 256, one every 70 ms) as one 8 x 8 atlas:
    # one texture to bind instead of 61.
    atlas = Image.new("RGBA", (256 * 8, 256 * 8), (0, 0, 0, 0))
    frames = sorted((src / "swirl").glob("*.png"))
    for n, frame in enumerate(frames):
        atlas.paste(Image.open(frame).convert("RGBA"), ((n % 8) * 256, (n // 8) * 256))
    atlas.save(pictures / "swirl.png", optimize=True)
    # The kit draws no rotated text, so the names that run down the blades
    # (writing-mode: vertical-rl in the skin) are pictures: white, in the
    # dashboard's MC360 face, 20 px on the 576-line grid drawn at twice the
    # 1080-line size, centred across a 24 px line box. The design tints them.
    scale = 2 * 1080 / 576
    font = ImageFont.truetype(str(src / "MC360.ttf"), round(20 * scale))
    box = round(24 * scale)
    for label in BLADE_LABELS:
        width = round(font.getlength(label)) + 4
        image = Image.new("RGBA", (width, box), (255, 255, 255, 0))
        ImageDraw.Draw(image).text((2, box / 2), label, font=font, fill=(255, 255, 255, 255), anchor="lm")
        image.rotate(-90, expand=True).save(pictures / f"label-{label.replace(' ', '-')}.png", optimize=True)
    report(pictures)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    xd = Path(sys.argv[1])
    nxe(xd)
    kinect(xd)
    metro(xd)
    blades(xd)


if __name__ == "__main__":
    main()
