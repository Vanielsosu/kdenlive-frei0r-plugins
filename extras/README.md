# Kdenlive frei0r Extras: Meme Fire Circle + Lag Simulation

Two GPU-free CPU plugins for Kdenlive, implemented as frei0r shared libraries
with Kdenlive XML wrappers:

- **Meme Fire Circle** (`frei0r.firecircle`) — a **transition**: a circular ring
  of fire burns away the first clip and reveals the second.
- **Lag Simulation** (`frei0r.lagsim`) — an **effect/filter**: dropped frames,
  unstable framerate and motion blur, for that "laggy stream" look.

Each plugin is a self-contained C99 shared library speaking the frei0r ABI
(RGBA8888), plus a Kdenlive XML wrapper so it appears in the right panel with
named parameters. Everything is plain CPU code — no GPU, no CUDA, no OpenCL, no
external dependencies beyond `libm` and the frei0r header.

## Features

| Plugin | Kind | Parameters |
|--------|------|------------|
| Meme Fire Circle (`frei0r.firecircle`) | transition (MIXER2) | Progress, Ring Width, Flames, Glow, Embers, Spin |
| Lag Simulation (`frei0r.lagsim`) | effect/filter (FILTER) | Drop FPS, Instability, Blur |

## Requirements

- Linux
- Kdenlive >= 23.x (with MLT 7)
- gcc (C99)
- make
- For the test suite: `melt` (MLT), `python3`, and `ffmpeg`

## Build

```sh
make
```

Compiles both plugins into `build/firecircle.so` and `build/lagsim.so` with
`gcc -O2 -Wall -Wextra -std=c99 -fPIC`.

## Install

```sh
bash scripts/install.sh
```

User-local install, no root required. It installs:

- `build/firecircle.so` and `build/lagsim.so` to `~/.frei0r-1/lib/`
- `xml/frei0r_firecircle.xml` to `~/.local/share/kdenlive/transitions/`
- `xml/frei0r_lagsim.xml` to `~/.local/share/kdenlive/effects/`

The script builds first if `build/` is missing or incomplete, and is
idempotent (re-running just refreshes the copies).

## Uninstall

```sh
bash scripts/uninstall.sh
```

Removes exactly the four files `install.sh` installed; directories are left in
place.

## Verify

```sh
bash scripts/verify.sh
```

Builds, checks MLT registration for both services (`melt -query transitions`
and `melt -query filters`), runs the full test suite, and simulates an
install/uninstall into a temporary HOME inside the workspace (your real
`~/.frei0r-1` and `~/.local/share` are not touched). Prints `VERIFY OK` on
success.

## Usage in Kdenlive

1. Restart Kdenlive after installing (it scans frei0r plugins at startup).
2. **Transition**: open the **Compositions** panel, find *Meme Fire Circle*
   (Fire Circle), and drag it between two clips on the timeline. It needs an
   A-track clip and a B-track clip overlapping at the cut.
3. **Effect**: open the **Effects** panel, find *Lag Simulation*, and drag it
   onto a single clip.
4. Adjust parameters in the Effect/Transition controls; keyframe any of them
   for animated behavior.

## Parameters

All parameters are normalized doubles in the range 0–1.

### Meme Fire Circle (transition)

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Progress | 0–1 | `0=0;%out=1` | Transition progress; animated 0→1 across the transition (param 0, position) |
| Ring Width | 0–1 | 0.30 | Thickness of the burning fire ring |
| Flames | 0–1 | 0.55 | Flame tongue intensity around the ring |
| Glow | 0–1 | 0.50 | Additive glow around the ring edge |
| Embers | 0–1 | 0.40 | Flying ember particles |
| Spin | 0–1 | 0.30 | Rotation speed of the ring pattern |

### Lag Simulation (effect)

| Parameter | Range | Default | Description |
|-----------|-------|---------|-------------|
| Drop FPS | 0–1 | 0.40 | How aggressively frames are dropped (hold repeated frames) |
| Instability | 0–1 | 0.50 | Random jitter in the drop pattern (unstable framerate feel) |
| Blur | 0–1 | 0.25 | Motion blur applied to held/stale frames |

## How It Works

- **Meme Fire Circle** is a **frei0r MIXER2** plugin: it receives two input
  frames (A and B) plus a `position` parameter and returns one blended frame.
  The color model is `F0R_COLOR_MODEL_RGBA8888`. **Position is parameter 0**
  with the `FREI0R_PARAM_POSITION` flag, so MLT animates it 0→1 across the
  transition; the Kdenlive XML wrapper exposes it as an animated `position`
  parameter with default `0=0;%out=1`.
- **Lag Simulation** is a **frei0r FILTER** (single-input) plugin. It keeps a
  **per-instance frame-hold cache**: when a frame is "dropped", the plugin
  re-emits the previously held frame instead of the current one, producing the
  laggy look.
- MLT loads frei0r plugins through its built-in frei0r helper, so any `.so` in
  `FREI0R_PATH` (or the user frei0r dir `~/.frei0r-1/lib`) is available to
  Kdenlive as a `frei0r.<name>` service.
- **Limitation**: the default Kdenlive MLT render uses **1 thread**, so the
  frame-hold cache works correctly out of the box. If you render with
  **threads > 1**, frames may be processed out of order per worker, which can
  corrupt the hold cache — in that case use only the **Blur** and **Drop FPS**
  settings (or keep single-threaded rendering for full effect fidelity).

## Testing

```sh
bash tests/run_all.sh      # full render-test suite (needs melt + python3 + ffmpeg)
bash scripts/verify.sh     # build + registration + tests + install simulation
```

For local runs without installing, point `FREI0R_PATH` at the build directory:

```sh
FREI0R_PATH="$PWD/build" melt -query transitions | grep frei0r.firecircle
FREI0R_PATH="$PWD/build" melt -query filters | grep frei0r.lagsim
```

Both should list exactly one matching service.

## Troubleshooting

- **Transition not listed in Kdenlive** — restart Kdenlive (it scans plugins
  only at startup); check that `~/.frei0r-1/lib/firecircle.so` exists and that
  `melt -query transitions | grep frei0r.firecircle` lists the service; check
  the XML is in `~/.local/share/kdenlive/transitions/`.
- **Effect not listed in Kdenlive** — same restart rule; check
  `~/.frei0r-1/lib/lagsim.so`, `melt -query filters | grep frei0r.lagsim`, and
  that the XML is in `~/.local/share/kdenlive/effects/`.
- **Tag mismatch** — the `tag` attribute in the wrapper XML must match the
  registered MLT service name exactly (`frei0r.firecircle` / `frei0r.lagsim`).
- **Local testing/rendering without install** — set `FREI0R_PATH` to the
  directory containing the `.so` files, e.g. `export FREI0R_PATH="$PWD/build"`,
  then run `melt` or render with it.
- **Plugin cache** — Kdenlive/MLT may cache the plugin list; a full restart
  (not just a new project) is needed after installing or rebuilding.
- **Re-run install after rebuild** — `scripts/install.sh` copies the `.so`
  files; if you rebuild, run it again to refresh the installed copies.
- **Duplicate-registration warnings** — harmless when the same plugin is found
  in more than one search path; they do not affect rendering.

## Project Layout

```
src/            firecircle.c, lagsim.c (C99 frei0r plugins)
xml/            frei0r_firecircle.xml (transition), frei0r_lagsim.xml (effect)
Makefile        builds build/firecircle.so and build/lagsim.so
tests/          render-test suite (run_all.sh, check_frames.py, params.json, ...)
scripts/        install.sh, uninstall.sh, verify.sh
docs/reference/ reference material from the previous pack
build/          compiled plugins (generated)
```

## License

GPL-2.0-or-later — see [LICENSE](LICENSE).
