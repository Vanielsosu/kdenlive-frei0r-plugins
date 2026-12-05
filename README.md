# Kdenlive frei0r Plugin Pack

Custom [frei0r](https://frei0r.dyne.org/) plugins for **Kdenlive** (and any MLT-based
editor), built as one repository: **11 transitions**, **2 video effects** and
**1 generator**. Everything installs into your home directory — no root required.

Every plugin is a self-contained C frei0r plugin (`src/*.c`) plus a Kdenlive XML
wrapper (`xml/*.xml`) that gives it a friendly name, description and controls in
the Kdenlive UI. Each pack ships its own render-based test harness, install
scripts and detailed documentation.

## Contents

### Transitions (Kdenlive **Compositions** panel)

| # | Name | MLT service | Controls |
|---|------|-------------|----------|
| 1 | Film Burn | `frei0r.filmburn` | position, warmth, grain, light leak |
| 2 | Glitch / RGB Split | `frei0r.glitchsplit` | position, intensity, block size, scanlines, RGB split |
| 3 | Liquid / Wave Warp | `frei0r.liquidwarp` | position, amplitude, wave scale, swirl |
| 4 | Page Peel / Curl | `frei0r.pagepeel` | position, curl, shadow, lighting |
| 5 | Pixelate Mosaic | `frei0r.mosaic` | position, tile size, randomness, softness |
| 6 | Directional Blur Wipe | `frei0r.blurwipe` | position, amount, angle, smear |
| 7 | Halftone Dither | `frei0r.halftone` | position, cell size, angle, softness |
| 8 | Shatter / Glass Break | `frei0r.shatter` | position, pieces, gravity, explosion |
| 9 | Ink Bleed / Watercolor | `frei0r.inkbleed` | position, bleed, texture, edge |
| 10 | Retro CRT Power-Off | `frei0r.crtpower` | position, collapse, glow, scanlines |
| 11 | Meme Fire Circle | `frei0r.firecircle` | position, ring width, flames, glow, embers, spin |

### Video effects (Kdenlive **Effects** panel)

| Name | MLT service | Controls |
|------|-------------|----------|
| Lag Simulation | `frei0r.lagsim` | drop FPS, instability (unstable frame pacing), blur (motion/box blur) |
| Typing Text | `frei0r.typetext` | typing progress (animated), 5 styles, 5 cursors, 3 blink modes, font size, colors, position, font family, text |

### Generator (Kdenlive **Project → Add Media → Generators**)

| Name | MLT service | Controls |
|------|-------------|----------|
| Empty Source | `frei0r.emptysrc` | mode (transparent / solid), color, opacity |

An Empty Source clip is fully transparent by default; use it as a track filler or
as a custom-color background.

## Requirements

- Linux (x86_64 or aarch64)
- **Kdenlive >= 23.x** (tested with Kdenlive 26.08.3)
- **MLT 7** (tested with MLT 7.42.0); `melt` for verification
- `gcc`, `make`, `pkg-config`
- For the **Typing Text** effect only: cairo and pango **development** packages
  (`libcairo2-dev`, `libpango1.0-dev` on Debian/Ubuntu)
- For running the tests: `ffmpeg`, Python 3 + Pillow

## Build

```bash
for pack in transitions extras texttools; do
  make -C "$pack"
done
```

Each pack is a standalone Makefile project; `make -C transitions` etc. builds all
its plugins into `build/`.

## Install (user-local, no root)

```bash
./install-all.sh
```

This builds each pack (if needed) and installs:

- `build/*.so` → `~/.frei0r-1/lib/` (picked up by MLT automatically)
- transition wrappers → `~/.local/share/kdenlive/transitions/`
- effect wrappers → `~/.local/share/kdenlive/effects/`
- generator wrapper → `~/.local/share/kdenlive/generators/`

Then **restart Kdenlive**. To remove everything:

```bash
./uninstall-all.sh
```

## Use in Kdenlive

- **Transitions** — open the **Compositions** panel, search by name (e.g.
  "film", "glitch", "shatter"), drag the transition between two clips on the
  timeline. Enable keyframes on *Progress* (or equivalent first parameter) and
  animate it from 0 % to 100 % over the transition duration.
- **Effects** — open the **Effects** panel, search by name ("lag", "typing"),
  drag onto a clip. Typing Text is animated by keyframing *Typing progress*.
- **Generator** — `Project → Add Media → Generators → Empty Source`.

## Verify / test

Each pack contains a full test harness plus `scripts/verify.sh`:

```bash
for pack in transitions extras texttools; do
  ( cd "$pack" && bash scripts/verify.sh ) || exit 1
done
```

`verify.sh` builds the plugins, checks `melt` registration, runs render probes
and pixel assertions, and simulates install/uninstall into a temporary home
directory. Individual test commands are described in each pack's README.

## Repository layout

```
.
├── transitions/    # 10 frei0r MIXER2 transitions + XML wrappers + tests
├── extras/         # Meme Fire Circle transition + Lag Simulation effect
├── texttools/      # Empty Source generator + Typing Text effect
├── docs/           # Kdenlive UI screenshots
├── install-all.sh
├── uninstall-all.sh
├── LICENSE         # GPL-2.0-or-later
└── README.md       # this file
```

Each pack subdirectory contains its own `README.md` (usage + parameter tables),
`SPEC.md` (detailed implementation contract), `Makefile`, `src/`, `xml/`,
`tests/` and `scripts/`.

## Technical notes

- Plugins are **frei0r 1.2** ABI: transitions are `F0R_PLUGIN_TYPE_MIXER2`
  (`f0r_update2`, A/B inputs) and effects are `F0R_PLUGIN_TYPE_FILTER`
  (`f0r_update`), all using the RGBA8888 color model with **straight alpha**
  (MLT writes/reads RGBA without premultiplication).
- Kdenlive maps XML `name="0"`, `name="1"`, … parameters onto the numeric MLT
  properties that MLT's frei0r bridge passes to the plugin, so the parameter
  order in each XML wrapper must match the `f0r_plugin_info_t` parameter order in
  C (already the case).
- Animated parameters use MLT property animation; e.g. `default="0=0;%out=1"`
  makes the transition progress animate across the clip.
- MLT dispatches filters/transitions whole-frame (one frei0r instance per
  thread); stateful effects keep their state per plugin instance.
- `FREI0R_PATH` can be used for testing without installing:
  `FREI0R_PATH="$PWD/build" melt …` (add `/usr/lib/frei0r-1` after a colon if
  you also need system plugins).

See each pack's `SPEC.md` and README for per-parameter details, algorithms and
known limitations.

## Screenshots

Kdenlive UI evidence captured headlessly (Xvfb) in [`docs/`](docs):

| File | Shows |
|------|-------|
| `kdenlive-transitions-panel.png` | all 10 film/glitch/liquid/peel/mosaic/blur/halftone/shatter/ink/crt transitions in Compositions |
| `kdenlive-filmburn-search.png` | Film Burn search result |
| `kdenlive-meme-fire-circle.png` | Meme Fire Circle in Compositions |
| `kdenlive-lag-simulation.png` | Lag Simulation in Effects |
| `kdenlive-empty-source-generator.png` | Empty Source in Project → Add Media → Generators |
| `kdenlive-typing-text-effect.png` | Typing Text in Effects |

## License

**GPL-2.0-or-later** — see [LICENSE](LICENSE).

The frei0r plugin API and the upstream frei0r plugins are GPL-2.0-or-later
(`frei0r-plugins` ships under GPL-2.0+); these plugins are distributed under the
same license so they can be used, modified and redistributed as frei0r plugins.
They are compatible with Kdenlive (GPL-2.0+) and MLT (LGPL-2.1).

Copyright (C) 2026 Kdenlive frei0r plugin pack contributors.
