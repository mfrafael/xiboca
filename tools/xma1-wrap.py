#!/usr/bin/env python3
# ORION Media Center - Wraps a raw XMA1 stream (the Xbox 360's own audio) in a WAV header ffmpeg decodes.
# Copyright (C) 2026 BlackBearReloaded
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A capture can carry XMA1 with its format header lost (ffmpeg: "Incorrect
# XMA1 extradata size"). Copy the stream out, wrap it, then decode:
#
#   ffmpeg -i capture.mkv -map 0:a -c copy -f data xma.raw
#   tools/xma1-wrap.py xma.raw xma.wav [rate] [channels]
#   ffmpeg -i xma.wav -c:a pcm_s16le sound.wav

import struct
import sys


def main():
    if len(sys.argv) not in (3, 4, 5):
        sys.exit("usage: xma1-wrap.py <raw xma1> <out.wav> [rate] [channels]")
    data = open(sys.argv[1], "rb").read()
    rate = int(sys.argv[3]) if len(sys.argv) > 3 else 48000
    channels = int(sys.argv[4]) if len(sys.argv) > 4 else 2
    # XMAWAVEFORMAT with one XMASTREAMFORMAT.
    stream = struct.pack("<IIIIBBH", 0, rate, 0, 0, 0, channels, (1 << channels) - 1)
    fmt = struct.pack("<HHHHHBB", 0x0165, 16, 0, 0, 1, 0, 2) + stream
    riff = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt
    riff += b"data" + struct.pack("<I", len(data)) + data
    with open(sys.argv[2], "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", len(riff)) + riff)


if __name__ == "__main__":
    main()
