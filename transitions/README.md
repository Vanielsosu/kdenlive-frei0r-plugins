# Kdenlive frei0r Transition Pack

Kdenlive frei0r transition pack: ten GPU-free CPU transitions implemented as
frei0r MIXER2 plugins with Kdenlive XML wrappers.

Each transition is a self-contained C99 shared library that speaks the frei0r
MIXER2 ABI (RGBA8888), plus a Kdenlive transition XML wrapper so it appears in
the Kdenlive Transitions panel with named, animated parameters. Everything is
plain CPU code — no GPU, no CUDA, no OpenCL, no external dependencies beyond
`libm` and the frei0r header.

## Features

Ten transitions, each exact at the endpoints (progress 0 shows clip A,
progress 1 shows clip B):

| Tag | Transition | Description |
|-----|-----------|-------------|
| `blurwipe` | Directional Blur Wipe | A smoothstep wipe edge sweeps along a projection direction while directional blur samples smear the pixels across the edge. |
| `crtpower` | Retro CRT Power-Off | Clip A collapses vertically to a bright line, then to a dot, which fades out with a white flash while clip B appears, with a scanline overlay. |
| `filmburn` | Film Burn | A diagonal burn front with an orange edge glow reveals clip B over clip A, with additive warm light-leak flicker and film grain. |
| `glitchsplit` | Glitch / RGB Split | Horizontal glitch bands displace the image while the RGB channels separate, with animated scanline darkening, crossfading from clip A to clip B. |
| `halftone` | Halftone Dither | A rotated dot grid with per-channel screen angles breaks the image into colored dots that grow with progress, dissolving clip A into clip B. |
| `inkbleed` | Ink Bleed / Watercolor | A noise-driven front spreads radially from the image center, revealing clip B over clip A like ink bleeding into watercolor paper, with a dark ink edge and paper grain. |
| `liquidwarp` | Liquid / Wave Warp | Wave displacement plus a central swirl vortex warps both clips while they crossfade, morphing clip A into clip B. |
| `mosaic` | Pixelate Mosaic | Tiles are large in the middle of the transition and collapse to 1px at both ends, with per-tile reveal randomness and edge softness. |
| `pagepeel` | Page Peel / Curl | A diagonal page curl peels clip A away to reveal clip B, with page lighting, fold highlight and a shadow on the revealed clip. |
| `shatter` | Shatter / Glass Break | The outgoing clip breaks into a randomized brick grid of shards that explode outward, jitter per-piece and fall under gravity while the envelope peaks mid-transition. |

## Requirements

- Kdenlive >= 23.x (with MLT 7)
- gcc (C99)
- make
- Linux
- For the test suite: `melt` (MLT) and `python3`

## Build

```sh
make
```

This compiles all ten plugins into `build/<tag>.so` with
`gcc -O2 -Wall -Wextra -std=c99 -fPIC`.

## Install

```sh
bash scripts/install.sh
```

User-local install, no root required. It installs:

- the ten plugins to `~/.frei0r-1/lib/`
- the ten Kdenlive transition XML wrappers to `~/.local/share/kdenlive/transitions/`

The script builds first if `build/` is missing or incomplete.

## Uninstall

```sh
bash scripts/uninstall.sh
```

Removes exactly the files `install.sh` installed; directories are left in
place.

## Transition Parameters

Every transition has a `Progress` parameter (the animated position, default
`0=0;%out=1`, i.e. 0 at the start and 1 at the end of the transition) plus
style parameters, all in the range 0–1:

### blurwipe — Directional Blur Wipe

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Blur amount | 0–1 | 0.5 | Motion blur length |
| Angle | 0–1 | 0.25 | Wipe direction (0..1 = 0..360 deg) |
| Smear | 0–1 | 0.5 | Trailing smear on the outgoing clip |

### crtpower — Retro CRT Power-Off

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Collapse | 0–1 | 0.5 | Collapse speed profile |
| Glow | 0–1 | 0.5 | Line/dot glow strength |
| Scanlines | 0–1 | 0.4 | Scanline intensity |

### filmburn — Film Burn

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Warmth | 0–1 | 0.55 | Strength of the orange burn edge |
| Grain | 0–1 | 0.35 | Film grain amount |
| Light leak | 0–1 | 0.5 | Additive warm light leak flicker |

### glitchsplit — Glitch / RGB Split

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Intensity | 0–1 | 0.6 | Overall glitch strength |
| Block size | 0–1 | 0.5 | Horizontal band displacement size/amount |
| Scanlines | 0–1 | 0.4 | Scanline darkening |
| RGB split | 0–1 | 0.5 | Channel separation |

### halftone — Halftone Dither

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress |
| Cell size | 0–1 | 0.5 | Dot cell size |
| Screen angle | 0–1 | 0.25 | Screen rotation (0..1 = 0..360 deg) |
| Dot softness | 0–1 | 0.5 | Dot edge softness |

### inkbleed — Ink Bleed / Watercolor

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress |
| Bleed | 0–1 | 0.5 | Noise-driven bleed amount |
| Paper texture | 0–1 | 0.5 | Paper/watercolor grain |
| Ink edge | 0–1 | 0.6 | Dark ink edge strength |

### liquidwarp — Liquid / Wave Warp

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Amplitude | 0–1 | 0.35 | Warp displacement strength |
| Wave scale | 0–1 | 0.5 | Wave frequency |
| Swirl | 0–1 | 0.4 | Rotational vortex amount |

### mosaic — Pixelate Mosaic

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Tile size | 0–1 | 0.5 | Maximum mosaic tile size |
| Randomness | 0–1 | 0.5 | Per-tile reveal randomness |
| Softness | 0–1 | 0.3 | Tile edge softness |

### pagepeel — Page Peel / Curl

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Curl size | 0–1 | 0.45 | Width of the curled paper zone |
| Shadow depth | 0–1 | 0.6 | Shadow cast on the revealed clip |
| Edge light | 0–1 | 0.5 | Highlight on the curled page |

### shatter — Shatter / Glass Break

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1000 (factor 1000) | `0=0;%out=1` | Transition progress (animate 0→1) |
| Piece count | 0–1 | 0.45 | Number of shards (grid density) |
| Gravity | 0–1 | 0.5 | Downward fall acceleration |
| Explosion | 0–1 | 0.5 | Outward shard displacement |

## Usage in Kdenlive

1. Restart Kdenlive after installing (it scans frei0r plugins at startup).
2. Open the **Transitions** panel (Video Transitions).
3. Search for a transition by name (e.g. `filmburn`, `glitchsplit`,
   `liquidwarp`, `pagepeel`, `mosaic`, `blurwipe`, `halftone`, `shatter`,
   `inkbleed`, `crtpower`).
4. Drag the transition between two clips on the timeline. The transition
   needs both an A-track clip and a B-track clip overlapping at the cut.
5. Animate the **Progress** parameter via keyframes in the Effect/Transition
   controls to control the transition speed and timing; the style parameters
   can be adjusted at any point.

## How It Works

- Each plugin is a **frei0r MIXER2** plugin: the frei0r mixer interface that
  receives two input frames (A and B) plus a `position` parameter and returns
  one blended frame. The color model is `F0R_COLOR_MODEL_RGBA8888`.
- MLT loads frei0r plugins through its built-in **frei0r helper** filter, so
  any `.so` in `FREI0R_PATH` (or the system frei0r directory) is available to
  Kdenlive as a `frei0r.<name>` transition service.
- The **Kdenlive XML wrapper** (`xml/frei0r_<tag>.xml`) registers the
  transition in the Kdenlive UI: it maps the MLT `frei0r.<tag>` service to a
  named entry in the Transitions panel, exposes the plugin parameters as
  Kdenlive parameters, and defines the animated `position` parameter with
  default `0=0;%out=1` (0 at transition start, 1 at transition end).
- All ten transitions are exact at the endpoints: at progress 0 the output is
  exactly clip A, at progress 1 exactly clip B.

## Testing

```sh
bash tests/run_all.sh      # full render-test suite (needs melt + python3)
bash scripts/verify.sh     # build + melt registration + renders + XML checks
```

For local runs without installing, point `FREI0R_PATH` at the build
directory:

```sh
FREI0R_PATH="$PWD/build" melt -query transitions | grep frei0r.
```

This should list all ten services (`frei0r.blurwipe`, `frei0r.crtpower`,
`frei0r.filmburn`, `frei0r.glitchsplit`, `frei0r.halftone`,
`frei0r.inkbleed`, `frei0r.liquidwarp`, `frei0r.mosaic`, `frei0r.pagepeel`,
`frei0r.shatter`).

## Troubleshooting

- **Plugin not visible in Kdenlive** — restart Kdenlive; it scans frei0r
  plugins only at startup.
- **XML tag mismatch** — the `tag` attribute in the wrapper XML must match a
  registered MLT service (`frei0r.<tag>`); check with
  `melt -query transitions | grep frei0r.`.
- **Local testing** — set `FREI0R_PATH` to the directory containing the
  `.so` files (e.g. `export FREI0R_PATH="$PWD/build"`) so MLT finds the
  plugins without a system install.
- **Plugin cache** — Kdenlive/MLT may cache the plugin list; a full restart
  (not just a new project) is needed after installing or rebuilding.
- **Re-run install after rebuild** — `scripts/install.sh` copies the `.so`
  files; if you rebuild, run it again to refresh the installed copies.
- **Duplicate-registration warnings** — `melt -query transitions` may print
  harmless duplicate-registration warnings when the same plugin is found in
  more than one search path; they do not affect rendering.

## License

GPL-2.0-or-later — see [LICENSE](LICENSE).
