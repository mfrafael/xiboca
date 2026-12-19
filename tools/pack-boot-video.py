#!/usr/bin/env python3
# ORION Media Center - Turns a boot video into what the opening plays (looks/boot_screen.hpp).
# Copyright (C) 2026 BlackBearReloaded
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The kit has no video decoder, so the video becomes a pack of JPEG frames
# the app decodes a few at a time, and its sound a 48 kHz WAV:
#
#   tools/pack-boot-video.py boot.webm assets/boot [--fps 60] [--size 2560x1440]
#                            [--audio other.webm] [--quality 3]
#
# --audio takes the sound from another file (a capture whose own sound
# ffmpeg cannot read); without it the sound is the video's own.
#
# boot.frames: "HUIV", then fps, frame count, width, height (little-endian
# u32), then count + 1 offsets from the start of the file (frame i is the
# bytes from offset i to offset i + 1), then the JPEGs. Needs ffmpeg.

import argparse
import os
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("video")
    parser.add_argument("out")
    parser.add_argument("--fps", type=int, default=60)
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument("--audio")
    parser.add_argument("--quality", default="2", help="ffmpeg -q:v, 2 (best) to 31")
    args = parser.parse_args()
    width, height = (int(n) for n in args.size.split("x"))
    os.makedirs(args.out, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", args.video, "-an", "-vf",
                        f"fps={args.fps},scale={width}:{height}:flags=lanczos", "-q:v", args.quality,
                        os.path.join(work, "%05d.jpg")], check=True)
        names = sorted(n for n in os.listdir(work) if n.endswith(".jpg"))
        frames = []
        for name in names:
            with open(os.path.join(work, name), "rb") as f:
                frames.append(f.read())
    header = 4 + 4 * 4 + 4 * (len(frames) + 1)
    offsets = [header]
    for frame in frames:
        offsets.append(offsets[-1] + len(frame))
    with open(os.path.join(args.out, "boot.frames"), "wb") as f:
        f.write(b"HUIV")
        f.write(struct.pack("<4I", args.fps, len(frames), width, height))
        f.write(struct.pack(f"<{len(offsets)}I", *offsets))
        for frame in frames:
            f.write(frame)
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", args.audio or args.video,
                    "-vn", "-ac", "2", "-ar", "48000", "-c:a", "pcm_s16le",
                    os.path.join(args.out, "boot.wav")], check=True)
    print(f"{len(frames)} frames at {args.fps} fps, {width}x{height}, {offsets[-1]} bytes")


if __name__ == "__main__":
    main()
