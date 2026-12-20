# Tuvia

<p align="center">
  <img src="./imgs/logo.png" width="200">
</p>
<p align="center">
  <img src="./imgs/screenshot.png" width="62%">
  <img src="./imgs/shorts.png" width="20%">
</p>

Tuvia is built on the Vita's own PAF interface framework (ScePaf) and plays videos through the Vita's hardware decoder. The goal is a real, easy to use Vita experience.

## Some features...

- PAF interface: touch, buttons, scrolling and sounds all work just like the vita's own system apps.
- Dark mode & UI polish: toggle between Light and OLED-friendly Dark themes live in Settings (`...` → Settings → Theme), including matching header gradients, rail, cards, and watch page.
- YouTube Music support: browse YouTube Music directly from the Home **Music** tab and search YouTube Music songs via Search → Filter → **YouTube Music**.
- On-device MP3 downloads: download tracks as 128 kbps `.mp3` files with ID3v2.3 metadata (title, artist, embedded album art) using the bundled `shine` fixed-point encoder, saved to `ux0:music/Tuvia/`.
- Shorts: switch to portrait full screen and swipe up or down between videos, just like the official app. Tap to pause, double tap to like.
- Hardware decoding: up to 720p. Live streams and premieres work too, and you can rewind them (DVR).
- Sign in: enter a code or scan a QR code on another device and you're in. You get your personalized home feed, subscriptions, likes, subscribing to channels and watch history.
- Offline downloads: save videos to the Vita and watch them in Tuvia even when you're offline. **(Heads up: Clear data in Settings deletes your downloaded videos too!!)**
- Playback controls: quality from 144p to 720p, speed from 0.5× to 2×.
- LiveArea shortcuts: tap Shorts, Search, Subscriptions or Account in the LiveArea and it opens right on that page.

## What you need

- a hacked PS Vita
- Internet

## Installing

1. Download `Tuvia.vpk` from [Releases](https://github.com/andyajhs/Tuvia/releases).
2. Install it with VitaShell or another installer.
3. Open Tuvia from the home screen.

Once installed, your settings, sign in data, local watch history and downloaded videos all live in `ux0:data/Tuvia/`.

## Known limitations

No DRM protected content, no posting comments, no uploading videos, and so on. Emoji and some languages can't be displayed because of PS Vita firmware limits.

## Thanks

**Tuvia is a fork of ViTube.** ViTube is made by shorelight82:
https://github.com/shorelight82/vitube-vpk

Tuvia also uses or learned from code and work in VitaWave, wiliwili, FFmpeg, libcurl and more. See [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) for the details.

### Artwork

Most of the icons, artwork, LiveArea and app icon were drawn by me in MediBang Paint, with zero AI art. The rest of the icons come from the PS Vita firmware.

## Building

You'll need [VitaSDK](https://vitasdk.org), CMake 3.16 or newer, and Python 3.

```sh
export VITASDK=/path/to/vitasdk

# 1. Build the bundled dependencies (only needed once)
cd external/vita-hw-decoder && ./tools/build-ffmpeg.sh && cd -
cd external/vita-https      && ./tools/build-curl-mbedtls.sh && cd -

# 2. Set up PAF and build
python tools/bootstrap_paf.py --probe --sdk "$VITASDK"
cmake -S . -B build/paf-probe -G Ninja
cmake --build build/paf-probe
```

The installer ends up at `build/paf-probe/Tuvia.vpk`. On Windows you can just run `tools/build_paf_probe.ps1`.

## License

Tuvia is released under **GPL-3.0-only**; see [`LICENSE`](LICENSE). Third-party components and their licenses are listed in [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

## A note on AI

This project was vibe coded. Thanks to Claude Opus 5.5, GPT 6.1 Sol, GPT 6.2 Sol and GPT 6 Astra for the help.
