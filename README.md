# Kdenlive frei0r Plugin Pack

Custom [frei0r](https://frei0r.dyne.org/) plugins for **Kdenlive** (and any MLT-based
editor), built as one repository: **11 transitions**, **2 video effects**,
**2 generators** and a **keyboard-sample recorder app**. Everything installs into
your home directory — no root required.

Every plugin is a self-contained C frei0r plugin (`src/*.c`) plus a Kdenlive XML
wrapper (`xml/*.xml`) that gives it a friendly name, description and controls in
the Kdenlive UI. Each pack ships its own render-based test harness, install
scripts and detailed documentation.

Current release: **v1.0.0** — see [CHANGELOG.md](CHANGELOG.md).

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
| Typing Text | `frei0r.typetext` | typing progress (animated), 5 styles, 5 cursors, 3 blink modes, font size, text/background colors, background opacity, X/Y position, horizontal/vertical alignment, font family, text |

### Generator (Kdenlive **Project → Add Media → Generators**)

| Name | MLT service | Controls |
|------|-------------|----------|
| Empty Source | `frei0r.emptysrc` | mode (transparent / solid color / checkerboard preview), color, opacity |
| Typing Sound | `typenoise` (native MLT producer) | text (multiline), 5 synth styles, volume, recorded sample pack, variation seed, cursor clicks |

An Empty Source clip is fully transparent by default; use it as a track filler or
as a key/overlay source. Mode **1 (Custom color)** gives a filled background; mode
**2 (Checkerboard preview)** draws an opaque checkerboard so effects stay visible
while you edit, before switching back to transparent mode for the final composite.

**Typing Sound** is not a frei0r plugin: it is a native MLT producer (`typenoise`)
that generates synchronized typing clicks from the text you enter in its
parameters, with an optional real mechanical-keyboard sample pack. It requires
launching Kdenlive through the provided `kdenlive-typenoise` launcher (created by
the install script), because a custom MLT producer repository cannot be injected
into an already running Kdenlive. See [`typenoise/README.md`](typenoise/README.md)
for the full guide.

**Keyboard Sample Recorder** (`recorder/`) is a small GTK3 app that makes
recording your own mechanical-keyboard sample pack easy: pick the keys, press
**Start**, hit each highlighted key (after a configurable **Start delay** so you
can get ready) and every click is captured from your microphone through
PipeWire/PulseAudio, cleaned up (4th-order high-pass + spectral-subtraction
**Denoise** `12 dB` by default + noise gate), trimmed with a proper tail,
normalized with a boost cap and saved as a pack-ready 48 kHz mono 16-bit WAV set.
Each take is **previewed and approved** before it counts; an **Amp (dB)** setting
adds manual gain and **Denoise (dB)** / **Gate (dB)** / **Boost max (dB)**
control the noise handling. Takes are saved to `~/Documents/sample-recorder/` by
default (no longer inside the repo). Launch it
with `kdenlive-record-samples` (or `python3 recorder/app.py`), then build the
pack with
`python3 tools/build_pack.py --input ~/Documents/sample-recorder --output samples/my-keyboard --name
my-keyboard` and set generator parameter **3 (Sample pack)** to `my-keyboard`. See
[`typenoise/recorder/README.md`](typenoise/recorder/README.md).

## Requirements

- Linux (x86_64 or aarch64)
- **Kdenlive >= 23.x** (tested with Kdenlive 26.08.3)
- **MLT 7** (tested with MLT 7.42.0); `melt` for verification
- `gcc`, `make`, `pkg-config`
- For the **Typing Text** effect only: cairo and pango **development** packages
  (`libcairo2-dev`, `libpango1.0-dev` on Debian/Ubuntu)
- For the **Typing Sound** generator: MLT development headers
  (`mlt-framework-7`), `libsndfile` and its headers (`libsndfile1-dev`)
- For the **Keyboard Sample Recorder**: Python 3 + PyGObject/GTK3
  (`python3-gi`, `gir1.2-gtk-3.0` on Debian/Ubuntu) and `parec`
  (PipeWire/PulseAudio); `Xvfb` + `xdotool` only for the headless GUI test
- For running the tests: `ffmpeg`, Python 3 + Pillow

## Build

```bash
for pack in transitions extras texttools typenoise; do
  make -C "$pack"
done
```

Each pack is a standalone Makefile project; `make -C transitions` etc. builds all
its plugins into `build/`. `typenoise/` builds a native MLT producer module
(`build/libmlttypenoise.so`) and needs the MLT 7 and libsndfile development
headers.

## Install (user-local, no root)

```bash
./install-all.sh
```

This builds each pack (if needed) and installs:

- `build/*.so` → `~/.frei0r-1/lib/` (picked up by MLT automatically)
- transition wrappers → `~/.local/share/kdenlive/transitions/`
- effect wrappers → `~/.local/share/kdenlive/effects/`
- generator wrappers → `~/.local/share/kdenlive/generators/`
- Typing Sound MLT producer → `~/.local/lib/mlt-7/libmlttypenoise.so`
  (user-local MLT module repo: a symlink farm of the stock modules + our producer)
- Typing Sound launcher → `~/.local/bin/kdenlive-typenoise` and the
  "Kdenlive (Typing Sound)" application entry
- Keyboard sample recorder → `~/.local/bin/kdenlive-record-samples` and the
  "Kdenlive Keyboard Sample Recorder" application entry

Then **restart Kdenlive**. To remove everything:

```bash
./uninstall-all.sh
```

**Typing Sound note:** start Kdenlive via `kdenlive-typenoise` (or the
"Kdenlive (Typing Sound)" menu entry). A plain `kdenlive` start will *not* see the
generator, because only the launcher sets `MLT_REPOSITORY=$HOME/.local/lib/mlt-7`.

## Use in Kdenlive

- **Transitions** — open the **Compositions** panel, search by name (e.g.
  "film", "glitch", "shatter"), drag the transition between two clips on the
  timeline. Enable keyframes on *Progress* (or equivalent first parameter) and
  animate it from 0 % to 100 % over the transition duration.
- **Effects** — open the **Effects** panel, search by name ("lag", "typing"),
  drag onto a clip. Typing Text is animated by keyframing *Typing progress*.
- **Generator** — `Project → Add Media → Generators → Empty Source` (placeholder/
  matte) or `Typing Sound` (typing clicks synced to your text; launch via
  `kdenlive-typenoise` and trim the generated audio clip to match your *Typing
  Text* animation).
- **Recorder** — run `kdenlive-record-samples` (or
  `python3 typenoise/recorder/app.py`), press **Start**, hit each highlighted key
  once per take; each take is previewed and must be approved with **A**/**Enter**
  (redo **R**, replay **P**, skip **S**), then press **Build pack** (or run
  `tools/build_pack.py`). Takes go to `~/Documents/sample-recorder/` by default
  (`--output DIR` overrides). The app resumes an interrupted session from
  `<output>/.recorder_state.json` and uses
  `parec` by default — pass `--device <source>` if the default microphone is not
  the one you want.

## Verify / test

Each pack contains a full test harness plus `scripts/verify.sh`:

```bash
for pack in transitions extras texttools typenoise; do
  ( cd "$pack" && bash scripts/verify.sh ) || exit 1
done
```

`verify.sh` builds the plugins, checks `melt` registration, runs render probes
and pixel assertions, and simulates install/uninstall into a temporary home
directory. For `typenoise/` it also installs the Typing Sound producer, runs the
generator render harness and (when `Xvfb`/`xdotool` exist) the recorder GUI E2E
test. Individual test commands are described in each pack's README.

## Repository layout

```
.
├── transitions/    # 10 frei0r MIXER2 transitions + XML wrappers + tests
├── extras/         # Meme Fire Circle transition + Lag Simulation effect
├── texttools/      # Empty Source generator + Typing Text effect
├── typenoise/      # Typing Sound: native MLT audio producer + generator XML + sample packs
│                   #   recorder/ GTK3 keyboard-sample recorder (app.py, audio.py)
├── docs/           # Kdenlive UI screenshots
├── install-all.sh
├── uninstall-all.sh
├── CHANGELOG.md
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

- The **Typing Sound** pack is an MLT producer module (`typenoise/src/typenoise.c`
  + `wavpack.c`) wrapped by a Kdenlive generator XML; Kdenlive needs
  `MLT_REPOSITORY` set to the user module directory, which the
  `kdenlive-typenoise` launcher does. Its test harness uses an MLT repository
  symlink farm instead of `FREI0R_PATH`.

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
| `kdenlive-generators-typing-sound.png` | Typing Sound in Project → Add Media → Generators |
| `kdenlive-typing-sound-dialog.png` | Typing Sound generator parameter dialog |
| `kdenlive-recorder-app.png` | Keyboard Sample Recorder GUI after recording 4 keys (headless Xvfb E2E) |

## License

**GPL-2.0-or-later** — see [LICENSE](LICENSE).

The frei0r plugin API and the upstream frei0r plugins are GPL-2.0-or-later
(`frei0r-plugins` ships under GPL-2.0+); these plugins are distributed under the
same license so they can be used, modified and redistributed as frei0r plugins.
They are compatible with Kdenlive (GPL-2.0+) and MLT (LGPL-2.1).

Copyright (C) 2026 Kdenlive frei0r plugin pack contributors.
