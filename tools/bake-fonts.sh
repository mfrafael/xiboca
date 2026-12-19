#!/usr/bin/env bash
# ORION Media Center - Rebuild the baked SDF fonts in assets/fonts.
# Copyright (C) 2026 BlackBearReloaded
# Copyright (C) 2026 mfrafael
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Each line of the table is: source TTF, output name, pixel size, SDF range,
# atlas size, glyph set and the code points to leave to a fallback (Selawik's
# are made of several others, which the baker draws as one). Xiboca shows title names it did not write, so the
# faces it sets them in bake `2048 european` (accented Latin, Greek,
# Cyrillic, typographic quotes and the trademark sign); the others keep the
# `1024 basic` set.
# To add a typeface, drop its TTF and licence into third_party/fonts, add a
# line here, run `make fonts`, and load the new .huifont where the others are
# loaded (src/main.cpp and host/snapshot_main.cpp).

set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cxx=$(command -v "${HOST_CXX:-clang++}")
mkdir -p "$root/build/host" "$root/assets/fonts"
"$cxx" -std=c++20 -O2 -w "$root/tools/font-baker/bake_font.cpp" -o "$root/build/host/bake_font"
while read -r source output size range atlas set without; do
    [[ -n $source ]] || continue
    "$root/build/host/bake_font" "$root/third_party/fonts/$source" \
        "$root/assets/fonts/$output.huifont" "$size" "$range" "$atlas" "$set" ${without:-}
done <<'FONTS'
Inter-Regular.ttf inter-regular 56 8 2048 european
Inter-SemiBold.ttf inter-semibold 56 8 2048 european
MC360.ttf mc360 56 8 2048 european
Selawik-Regular.ttf selawik-regular 56 8 2048 european 2026,201E
Selawik-SemiBold.ttf selawik-semibold 56 8 2048 european 2026,201E
FONTS
cp "$root"/third_party/fonts/*-LICENSE.txt "$root/assets/fonts/"
