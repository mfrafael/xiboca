# Third-party notices

## Credits and acknowledgements

Xiboca is a modified version of
[ORION Media Center](https://github.com/XeN-Made/Orion-Media-Center),
Copyright (C) 2026 BlackBearReloaded, GPL-3.0-or-later. Changed by mfrafael
since December 12, 2026, under the same licence; the changes are in this
repository's history, and ORION's copyright lines stay in its files.

Both exist thanks to the maintainers and contributors of:

- [ps5-opengl](https://github.com/blackbearreloaded/ps5-opengl), with
  [Mesa](https://mesa3d.org/) and OpenGNM PSBC, for OpenGL 4.6 on PS5;
- [PS5 Native App Boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate)
  and the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) for the
  reproducible native foundation;
- [Inter](https://github.com/rsms/inter) and
  [Selawik](https://github.com/microsoft/Selawik) for the interface typefaces,
  and [stb](https://github.com/nothings/stb) for music decoding, font baking
  and PNG writing;
- LLVM/Clang, Python, zlib and GoogleTest for build, packaging and validation
  tooling;
- Inigo Quilez, whose published signed-distance functions the shape shader
  follows (rounded box, triangle, star and arc).

The rendering kit, the sound mixer and the shared sound effects come from
[ProsperoPuzzles](https://github.com/blackbearreloaded/ProsperoPuzzles) and
ProsperoEden, both by BlackBearReloaded. ORION is built on ps5-homebrew-ui and
`ps5-native-app-boilerplate`, also Copyright (C) 2026 BlackBearReloaded and
GPL-3.0-or-later.

## Xbox 360 dashboards

`assets/looks/`, `assets/boot/`, `assets/boot-kinect/` and the sets `blades`,
`nxe` and `kinect` in `assets/audio/sfx/` hold pictures, scenes, sounds and
opening videos of the Xbox 360's dashboards (2.0.6717, 2.0.7371, 2.0.13604
and 2.0.15574), some redrawn larger. They are Copyright (C) Microsoft
Corporation, are **not** under this project's licence, and nobody has given
permission to publish them. Xbox and Xbox 360 are trademarks of Microsoft;
PlayStation, PS4 and PS5 of Sony Interactive Entertainment. Xiboca is not
affiliated with or endorsed by either.

Most were extracted from the dashboards' files by ThatsAll-Folks, in
[360dasharchive](https://github.com/ThatsAll-Folks/360dasharchive), which
states no licence of its own.

Parts of the looks were prepared with the help of the Xenia Dashboard, whose
skins collect the same pictures.

## Fonts and font baking

| Typeface | Files | Copyright | Licence |
| --- | --- | --- | --- |
| Inter Regular, SemiBold | `third_party/fonts/Inter-*.ttf` | (c) 2016 The Inter Project Authors | SIL Open Font License 1.1 (`Inter-LICENSE.txt`) |
| Selawik Regular, SemiBold | `third_party/fonts/Selawik-*.ttf` | (c) 2015 Microsoft Corporation | SIL Open Font License 1.1 (`Selawik-LICENSE.txt`) |
| MC360 | `third_party/fonts/MC360.ttf` | Unknown | **Unknown**: not to be published (`MC360-LICENSE.txt`) |

`assets/fonts/*.huifont` are distance-field renderings of these typefaces
produced by `tools/bake-fonts.sh`; the licence texts ship beside them.

The baker uses [stb_truetype](https://github.com/nothings/stb)
(`third_party/stb/stb_truetype.h`, public domain or MIT) and the host snapshot
tool uses stb_image_write (`third_party/stb/stb_image_write.h`, same terms).
Both are host-only and are not linked into the PS5 application.

## Sound effects

`assets/audio/sfx/shared/*.wav`, for what a dashboard had no sound for, are
sound effects of ProsperoEden. They were generated for that project with
ElevenLabs Sound Effects v2, and are Copyright (C) 2026 BlackBearReloaded
under the project licence. The other sets are the dashboards' own (above).

## Music decoding

Music is decoded by [stb_vorbis](https://github.com/nothings/stb) (public
domain or MIT; see `src/third_party/stb/LICENSE`), vendored at the commit in
`src/third_party/stb/UPSTREAM` by `tools/update-stb.sh`. It is linked into the
PS5 application.

A title's own music (its `snd0.at9`, ATRAC9) is decoded by
[LibAtrac9](https://github.com/Thealexbarney/LibAtrac9), Copyright (c) 2018
Alex Barney, MIT licence (`src/third_party/libatrac9/LICENSE`), vendored from
its `C/src` folder. ORION changed two lines of `utility.c`, marked "ORION:",
so a shift by 32 bits and a negative signed left shift (both undefined in C)
no longer happen. It is linked into the PS5 application.

## Icon decoding

Title icons (PNG) are decoded by [stb_image](https://github.com/nothings/stb)
v2.30 (public domain or MIT; see `src/third_party/stb/LICENSE`), vendored as
`src/third_party/stb/stb_image.inc` at the same commit and by the same script
as stb_vorbis. It is linked into the PS5 application.

## Shader distance functions

The fragment shader in `src/gfx/gl_batch.cpp` adapts the two-dimensional
signed-distance functions published by Inigo Quilez
(https://iquilezles.org/articles/distfunctions2d/), which he releases under
the MIT licence.

## OpenGL runtime

The PS5 build statically links the
[ps5-opengl](https://github.com/blackbearreloaded/ps5-opengl) SDK
(GPL-3.0-or-later), which contains Mesa (MIT) and OpenGNM PSBC components under
their own licenses. The SDK is fetched or selected at build time and is not
stored in this repository's source; a copy of release 1.0.2 is kept as this
repository's `deps-ps5-opengl-1.0.2` release for the build to fetch, and its
license texts ship inside that archive.

## Native build dependencies

The application build uses LLVM/Clang/lld, zlib 1.3.2, and the public
[PS5 payload SDK](https://github.com/ps5-payload-dev/sdk). The bootstrapper
downloads SDK v0.42 after verifying SHA-256
`8cfbc7cd5811e719eb4f0c47eea668d3dc7b40bc8ab11c4a5031d40c23ec02da`.
It downloads zlib 1.3.2 from the upstream source archive after verifying
SHA-256 `bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16`
and compiles its static archive locally. Both dependencies remain under ignored
`.deps/native/`, retain their upstream licenses, and are not distributed by
this repository. No Sony SDK file is included.

Target C++ compilation uses the LLVM libc++ headers distributed by the public
SDK. Those headers retain the Apache-2.0 WITH LLVM-exception license recorded
upstream. The application does not redistribute or dynamically load the
complete libc++ or libc++abi archives.

The PS5 ELF converter and FSELF writer in `tooling/native/` are derived from
[SharpProspero](https://github.com/SvenGDK/SharpProspero), Copyright (C) 2026
SvenGDK, GPL-3.0, and were translated to C++ and modified by BlackBearReloaded.

## Host test dependency

The host unit-test target downloads
[GoogleTest](https://github.com/google/googletest) 1.17.0 after verifying
SHA-256 `65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c`.
It remains under ignored `.deps/test/`, retains its BSD-3-Clause license, and
is not linked into any PS5 application, runtime, or package artifact.

## Optional PacBrew dependencies

When selected through `PACBREW_*` build variables, the build downloads the prebuilt ports image
from [ps5-payload-dev/pacbrew-repo](https://github.com/ps5-payload-dev/pacbrew-repo)
release `v0.40.2`, verifies its published SHA-256, and extracts only the
`target/user/homebrew` prefix under ignored `.deps/pacbrew/`. It does not
replace the pinned SDK or install files globally. PacBrew recipes and every
linked third-party library retain their upstream licenses; applications must
review those terms before redistribution.

Xiboca links these ports statically (`PACBREW_PACKAGES=libcurl libwebp
libsmb2 libarchive` in the Makefile) to download box art over HTTPS, to read
WebP pictures, to read games off SMB shares
and to unpack PS5 games from archives:

| Library | Version | License |
| --- | --- | --- |
| [curl](https://curl.se/) (libcurl) | 8.18.0 | curl license (MIT/X derivative) |
| [OpenSSL](https://www.openssl.org/) (libssl, libcrypto) | 3.5.2 | Apache-2.0 |
| [libpsl](https://github.com/rockdaboot/libpsl) | 0.21.5 | MIT |
| [zstd](https://github.com/facebook/zstd) | 1.5.x | BSD-3-Clause (dual-licensed with GPL-2.0) |
| [zlib](https://zlib.net/) | 1.3.2 | zlib license |
| [libwebp](https://chromium.googlesource.com/webm/libwebp) | 1.x | BSD-3-Clause |
| [SQLite](https://sqlite.org/) | 3.x | Public domain |
| [libsmb2](https://github.com/sahlberg/libsmb2) | 6.1.0 | LGPL-2.1-or-later |
| [libarchive](https://www.libarchive.org/) | 3.7.4 | BSD-2-Clause |
| [XZ Utils](https://tukaani.org/xz/) (liblzma) | 5.x | 0BSD (public domain before 5.6) |
| [bzip2](https://sourceware.org/bzip2/) (libbz2) | 1.0.x | bzip2 license (BSD-style) |

SQLite is linked only into the play time payload
(`assets/payloads/orion-playtime.elf`, `payload/playtime/`), which reads the
console's own play time. Where that time is kept and how its tables are laid
out was learned from [PlayTime](https://github.com/ghost1372/PlayTime) by
ghost1372 (MIT); no code of it is included.

`assets/certs/cacert.pem` is Mozilla's CA certificate list as Ubuntu's
`ca-certificates` package bundles it, used to verify the box art server. It is
distributed under the [Mozilla Public License 2.0](https://www.mozilla.org/MPL/2.0/).

## Independently authored runtime shim

`tooling/native/libc_builder.cpp` and the manifests under
`tooling/native/runtime/` are independently authored for this project and
licensed under GPL-3.0-or-later. The generated `runtime/libc.prx` contains
project-authored compatibility stubs, startup code, and semantic loader
metadata. It contains no Sony runtime implementation.

Original ps5-native-app-boilerplate code is Copyright (C) 2026
BlackBearReloaded and licensed under GPL-3.0-or-later. Source and script files
carry matching SPDX identifiers.

## Presentation assets

`sce_sys/icon0.png`, `sce_sys/pic0.dds` and `sce_sys/pic1.dds` are Xiboca's
own icon and backgrounds, supplied by its owner.

The covers in the test libraries (`tests/fixtures/`) are invented titles: no
real product's name or artwork.

## XUIHelper (XUI v5 class tables)

`src/xui/schema_v5.inc` is generated by `tools/xui/gen-schema.py` from the
v5 class tables of [XUIHelper](https://github.com/SGCSam/XUIHelper)
(`XUIHelper.Core/Assets/Extensions/V5`), GPL-3.0. The XUR reader in
`src/xui/` follows the file format as XUIHelper reads it.

No proprietary runtime module, encryption key or game file is included.
