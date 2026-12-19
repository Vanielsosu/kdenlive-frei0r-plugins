# Changelog

All notable changes to the **Kdenlive frei0r Plugin Pack** are documented here.
The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/);
versions follow [Semantic Versioning](https://semver.org/).

## [1.0.0] — 2026-12-19

First public release: 11 transitions, 2 video effects, 2 generators and the
keyboard-sample recorder, with install scripts and render-based test harnesses.

### Added

- **Transitions (frei0r MIXER2, Kdenlive Compositions panel)**
  - Film Burn, Glitch / RGB Split, Liquid / Wave Warp, Page Peel / Curl,
    Pixelate Mosaic, Directional Blur Wipe, Halftone Dither, Shatter / Glass
    Break, Ink Bleed / Watercolor and Retro CRT Power-Off (`transitions/`).
  - Meme Fire Circle — expanding ring of fire that burns clip A away to reveal
    clip B (`extras/`).
- **Video effects (frei0r FILTER, Kdenlive Effects panel)**
  - Lag Simulation — dropped frames, unstable frame pacing and motion blur
    (`extras/`).
  - Typing Text — animated typing with 5 styles, 5 cursor shapes, 3 blink modes,
    alignment, colors, font and position controls (`texttools/`).
- **Generators (Project → Add Media → Generators)**
  - Empty Source — transparent, solid-color or checkerboard-preview clip
    (`texttools/`).
  - Typing Sound — native MLT producer that generates typing clicks synchronized
    with a text string, with 5 built-in synth styles, volume, variation seed,
    optional cursor clicks and recorded mechanical-keyboard sample packs
    (`typenoise/`).
- **Keyboard Sample Recorder** — GTK3 app (`typenoise/recorder/`) to record
  per-key samples with preview/approve, manual **Amp (dB)**, spectral **Denoise
  (dB)**, noise gate, boost cap, tail/minimum length trimming, configurable
  start delay and automatic pack building (`typenoise/tools/build_pack.py`).
- **Kdenlive XML wrappers** for all 11 transitions, 2 effects and 2 generators,
  discovered from the user's Kdenlive data directory.
- **Install / uninstall / verify scripts**: `install-all.sh`, `uninstall-all.sh`
  and per-pack `scripts/{install,uninstall,verify}.sh` (user-local, no root), plus
  `kdenlive-typenoise` launcher and desktop entries.
- **Tests**: render-based pixel/audio harnesses for every pack
  (`tests/run_all.sh`), XML validity checks, sample-pack builder tests, recorder
  engine unit tests and a headless Xvfb GUI E2E test.
- **Documentation**: README, per-pack READMEs and SPECs, Kdenlive UI screenshots
  in `docs/`.

[1.0.0]: https://github.com/Vanielsosu/kdenlive-frei0r-plugins/releases/tag/v1.0.0
