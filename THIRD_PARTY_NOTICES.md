# Tuvia third-party notices

Tuvia is licensed under GPL-3.0-only (see [`LICENSE`](LICENSE)). It is a fork of
[ViTube](https://github.com/shorelight82/vitube-vpk) by shorelight82.

Tuvia is an unofficial project. It is not affiliated with, authorized or
endorsed by YouTube, Google or Sony Interactive Entertainment. YouTube and the
YouTube logo are trademarks of Google LLC. PlayStation and PS Vita are
trademarks of Sony Interactive Entertainment Inc.

| Project | License |
|---|---|
| [VitaWave](https://github.com/spyro-98/VitaWave) (spyro-98) | GPL-3.0 |
| [wiliwili](https://github.com/xfangfang/wiliwili) (xfangfang) | GPL-3.0 |
| [FFmpeg](https://ffmpeg.org) | LGPL-2.1+ (GPL with the patches applied) |
| [libcurl](https://curl.se), [Mbed TLS](https://github.com/Mbed-TLS/mbedtls), zlib, Zstandard | curl license, Apache-2.0, zlib, BSD-3-Clause |
| [certifi](https://github.com/certifi/python-certifi) | MPL-2.0 |
| [Sonic](https://github.com/waywardgeek/sonic) (Bill Cox) | Apache-2.0 |
| [jansson](https://github.com/akheron/jansson) | MIT |
| [QR Code generator](https://github.com/nayuki/QR-Code-generator) (Project Nayuki) | MIT |
| [vitasdk-paf-component](https://github.com/Princess-of-Sleeping/vitasdk-paf-component) (Princess-of-Sleeping) | MIT |
| [ScePaf-RE](https://github.com/GrapheneCt/ScePaf-RE) (GrapheneCt) | — |
| [psp2cxml-tool](https://github.com/Princess-of-Sleeping/psp2cxml-tool) (Princess-of-Sleeping) | GPL-3.0 |
| [VitaSDK](https://vitasdk.org) | MIT and others |

The license texts ship inside the VPK under `licenses/`.

## Source code

Tuvia's source is this repository. FFmpeg is patched with wiliwili's
`h264_vita` backend and Tuvia's own patches in `external/vita-hw-decoder/tools/`,
so the patched FFmpeg is GPL-3.0 as a whole. `build-ffmpeg.sh` in the same
folder rebuilds it from the exact upstream versions it pins.

## Firmware art

`play.gim`, `pause.gim`, `volume.gim`, `quality.png`, `restore.png`,
`search.gim`, `fullscreen.png` and `player_progress_thumb.png` (recoloured)
come from the PS Vita system software and belong to Sony Interactive
Entertainment. All other artwork is Tuvia's own.

## Special thanks

- **[shine](https://github.com/toots/shine)** — LGPL-2.0-only. Fixed-point MP3 encoder used for on-device AAC-to-MP3 audio downloads (`external/shine/COPYING`).

Special thanks to [NetStream](https://github.com/GrapheneCt/NetStream) (GrapheneCt), [BetterHomebrewBrowser](https://github.com/Ibrahim778/BetterHomebrewBrowser) (Ibrahim778), [Return YouTube Dislike](https://returnyoutubedislike.com) and [YouTube UWP](https://github.com/zemonkamin/youtube_uwp) (zemonkamin). Tuvia learned a lot from how they handle the PAF interface and their API work, but doesn't use any of their code.
