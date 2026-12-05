# SPEC — Kdenlive frei0r extras: "Meme Fire Circle" transition + "Lag Simulation" effect

This repository builds **two** plug-ins for Kdenlive / MLT:

| tag (MLT service) | kind | Kdenlive panel | files |
|---|---|---|---|
| `frei0r.firecircle` | frei0r **MIXER2** (transition) | Compositions (transitions) | `src/firecircle.c`, `xml/frei0r_firecircle.xml` |
| `frei0r.lagsim` | frei0r **FILTER** (effect) | Effects | `src/lagsim.c`, `xml/frei0r_lagsim.xml` |

The Lead (orchestrator) has already placed these files in the repository and they must NOT be
modified/replaced:
- `Makefile` — generic build (`make` compiles every `src/*.c` into `build/<name>.so`); targets
  `all test clean install uninstall verify`.
- `src/frei0r_common.h` — header-only helper library (C99, static inline, no mutable state).
- `.gitignore`, `LICENSE`.
- `docs/reference/` — the previous, working 10-transition pack (filmburn.c, its XML, the full
  test harness, install scripts, README). **Copy/adapt from these files; they are known-good.**
- `SPEC.md` (this file).

Verified environment facts (do not re-litigate them):
- Kdenlive 26.08.3, MLT 7.42.0, melt at `/usr/bin/melt`, gcc 16.2.1, python3 + Pillow, ffmpeg 9.1.
- MLT registers a frei0r plugin by `.so` **file name base**: `build/firecircle.so` → service
  `frei0r.firecircle`; `build/lagsim.so` → `frei0r.lagsim`. The file name is the tag base; the
  `f0r_plugin_info_t.name` field is only shown in metadata and should equal the file name base.
- MLT only wraps **MIXER2** plugins as transitions; FILTER plugins appear as effects.
- Slices: MLT sets the `threads` property only if the service itself sets it (we do not), so by
  default the plugin is called once per frame with FULL frame width/height and one instance per
  pthread. `f0r_construct(width, height)` receives full frame dimensions in our setup, and the
  helper may call `f0r_construct` more than once (e.g. different threads / clips).
- Params: MLT looks up the MLT property named `"0"`, `"1"`, … (numeric index) first, then
  `f0r_param_info.name`; doubles are read with `mlt_properties_anim_get_double(prop,name,position,length)`,
  so animated Kdenlive keyframes work. If a property is missing, the value set by `f0r_construct`
  stays. Kdenlive provides properties for every parameter listed in the XML wrapper.
- Plugin must be RGBA8888 (`F0R_COLOR_MODEL_RGBA8888`; pixels are `uint32_t` little-endian
  `A<<24|B<<16|G<<8|R`, helpers `fr_unpack`/`fr_pack`). Frames are 16-byte aligned, width/height
  multiples of 8 in practice, max 2048 per side.
- Required exported symbols: `f0r_init`, `f0r_deinit`, `f0r_get_plugin_info`,
  `f0r_get_param_info`, `f0r_construct`, `f0r_destruct`, `f0r_set_param_value`,
  `f0r_get_param_value`; transition additionally `f0r_update2`; filter additionally `f0r_update`.
- User-local install (no root): `.so` → `$HOME/.frei0r-1/lib` (the default MLT frei0r path includes
  it); Kdenlive transition XML → `$HOME/.local/share/kdenlive/transitions`; effect XML →
  `$HOME/.local/share/kdenlive/effects`.
- Test override without installing: `FREI0R_PATH="$PWD/build"` (MLT then searches only that dir);
  registration is checked with `FREI0R_PATH="$PWD/build" melt -query transitions` /
  `melt -query filters`.
- Never use the `av:test` consumer (hangs at mux). Always render exact form:
  `melt file.mlt -consumer avformat:out.mp4 vcodec=mpeg4 qscale=2 real_time=-1`.
- ffmpeg 9.1 removed `-vsync`; use `-fps_mode passthrough`.

---

## 1. Plug-in A — "Meme Fire Circle" transition (`frei0r.firecircle`)

A circular ring of fire starts at the frame center and expands outward, burning away clip A and
revealing clip B inside the ring; glowing, noisy flames form the leading edge, embers fly outward,
and the whole pattern slowly rotates. Both clip boundaries must be **exact**: at progress 0 the
output is clip A, at progress 1 the output is clip B.

`src/firecircle.c` — `F0R_PLUGIN_TYPE_MIXER2`, `F0R_COLOR_MODEL_RGBA8888`,
`frei0r_version = F0R_VERSION_MAJOR`, `major_version = 0`, `minor_version = 1`,
`name = "firecircle"`, `explanation = "Meme fire circle burn transition"`,
`num_params = 6`.

Parameters (index, MLT name, label, min, max, default):

| i | name | label | default |
|---|---|---|---|
| 0 | position | Progress | 0.0 (animated by Kdenlive) |
| 1 | 1 | Ring Width | 0.30 |
| 2 | 2 | Flames | 0.55 |
| 3 | 3 | Glow | 0.50 |
| 4 | 4 | Embers | 0.40 |
| 5 | 5 | Spin | 0.30 |

`f0r_update2(inst, time, inframe1, inframe2, inframe3, outframe)` per pixel (through `uint32_t`
buffers `a`, `b`, `out`, `width w`, `height h`). Use helpers from `src/frei0r_common.h`
(`fr_clampf`, `fr_mix`, `fr_smoothstep`, `fr_fbm2`, `fr_hash01`, `fr_unpack`, `fr_pack`).

Clamp/read parameters each call: `p`, `ringwidth` (min 0.01), `flames`, `glow`, `embers`, `spin`
(all 0..1). Define:
- `cx=(w-1)*0.5f, cy=(h-1)*0.5f`; `maxR = 0.5f*sqrtf((w-1)^2+(h-1)^2)` (guaranteed > 0);
- `env = fr_smoothstep(0.0f, 0.05f, p) * fr_smoothstep(1.0f, 0.95f, p)` — 0 at both ends;
- `R = -0.12f + 1.30f*p` (normalized radius of the fire front);
- rotation angle `ang = (float)time * spin * 1.5f`, `ca=cosf(ang)`, `sa=sinf(ang)`.

To keep it fast, evaluate noise on a **2×2 lattice**: for each pixel compute
`lx = x & ~1`, `ly = y & ~1`, then
`dxl = lx - cx`, `dyl = ly - cy`;
`nu = (dxl/maxR)*ca - (dyl/maxR)*sa + 0.5f`;
`nv = (dxl/maxR)*sa + (dyl/maxR)*ca + 0.5f`;
`noise = fr_fbm2(nu*5.0f + 0.37f, nv*5.0f - 0.23f, 3, 11)`;
`f2 = fr_fbm2(nu*13.0f - 0.6f*(float)time, nv*13.0f + 0.5f*(float)time, 2, 23)`.
Use the same `noise`/`f2` for all four pixels of the 2×2 block.

Per pixel: `d = sqrtf(dx*dx+dy*dy)/maxR` with `dx=x-cx`, `dy=y-cy`;
`Reff = R + (noise - 0.5f) * ringwidth * flames * 1.4f`;
`m = fr_smoothstep(-0.015f, 0.015f, Reff - d)` (0 outside front, 1 inside);
`u1 = fr_unpack(a[..])`, `u2 = fr_unpack(b[..])`; `base = fr_mix(u1, u2, m)` for R,G,B **and** A.
Then
- `band = expf(-powf((d - Reff)/(ringwidth*0.55f + 1e-4f), 2.0f))`;
- `inten = fr_clampf(band * (0.45f + f2) * flames * 1.8f, 0.0f, 1.0f) * env`;
- fire colour ramp: `tt = fr_smoothstep(0.30f, 1.0f, inten)`;
  `fr = fr_mix(0.55f, 1.00f, tt)`, `fg = fr_mix(0.05f, 0.36f, tt)`, `fb = fr_mix(0.00f, 0.02f, tt)`;
  white-hot: `wh = fr_smoothstep(0.70f, 1.0f, inten)`; `fr = fr_mix(fr,1.0f,wh*0.7f)`,
  `fg = fr_mix(fg,0.92f,wh*0.7f)`, `fb = fr_mix(fb,0.55f,wh*0.7f)`;
- `o = fr_mix(base, fire, inten*0.92f)` (component-wise; base A stays);
- outer glow: `g = expf(-powf((d - Reff)/(ringwidth*2.5f + 1e-4f), 2.0f)) * glow * env * 0.45f`;
  `or += 1.0f*g`, `og += 0.33f*g`, `ob += 0.07f*g`;
- embers (only when `d > Reff` and `embers > 0.01f`):
  `cx2 = (int)(dx/3.0f)`, `cy2 = (int)(dy/3.0f - (float)time*10.0f)`,
  `hh = fr_hash01(cx2, cy2, 7)`; if `hh > 1.0f - 0.006f*embers`, add
  `(1.0f, 0.50f, 0.12f)` scaled by `(0.8f + 0.4f*hh) * embers * env * 0.8f`;
- clamp R,G,B to [0,1], set `A = base_a`, `out[..] = fr_pack(...)`.

Because `env` is 0 at the ends and `m` is exactly 0 at `p<=0` / 1 at `p>=1`, the endpoints are
exact: `p=0` → clip A unchanged; `p=1` → clip B unchanged. `inframe3` and `time` may be unused
except time; cast unused args to `(void)`.

`xml/frei0r_firecircle.xml`: copy structure from `docs/reference/frei0r_filmburn.xml`:
`<transition tag="frei0r.firecircle" id="frei0r.firecircle" type="videotransition">`,
`<name>Meme Fire Circle</name>`, description, author `Kdenlive frei0r extras`,
first parameter `<parameter type="animated" name="position" max="1000" min="0" default="0=0;%out=1" factor="1000"><name>Progress</name></parameter>`,
then for i=1..5 `<parameter type="double" name="<i>" max="1" min="0" default="<table value>" factor="1" decimals="2"><name><label></name></parameter>`,
then `<preview><parameter name="position">0=0;-1=1</parameter></preview>`, close `</transition>`.

Behavioral requirement: the transition must be usable with the default animated `position`
(0 → 1 across the transition) and must render a visible expanding fire ring at intermediate
progress values.

## 2. Plug-in B — "Lag Simulation" effect (`frei0r.lagsim`)

A video **filter** that simulates a laggy/unstable capture: frames are dropped (sample-and-hold),
the framerate is unstable (jittered hold periods plus occasional extra long freezes), and the
result can be blurred (motion-blur-ish look). Must be a stateful per-instance filter — it needs a
previous-frame cache.

`src/lagsim.c` — `F0R_PLUGIN_TYPE_FILTER`, `F0R_COLOR_MODEL_RGBA8888`,
`frei0r_version = F0R_VERSION_MAJOR`, `major_version = 0`, `minor_version = 1`,
`name = "lagsim"`, `explanation = "Lag simulation: dropped frames, unstable framerate and blur"`,
`num_params = 3`.

| i | name | label | default |
|---|---|---|---|
| 0 | 0 | Drop FPS | 0.40 |
| 1 | 1 | Instability | 0.50 |
| 2 | 2 | Blur | 0.25 |

Instance state (struct; allocate in `f0r_construct`, free in `f0r_destruct`):
`int w, h; uint8_t *display; uint32_t *scratch; int have_last; double last_t; double next_release; uint32_t segment; float drop, instability, blur;`
`display` holds `w*h*4` bytes (last released frame, RGBA), `scratch` holds `w*h*4` bytes (blur
intermediate). `f0r_set_param_value` stores the three doubles (clamped 0..1) in the instance.
If allocation fails, the update must fall back to a plain copy input→output (never crash).

`f0r_update(inst, time, inframe, outframe)` with `uint32_t *in`, `uint32_t *out`, `t = (double)time`:

1. If `have_last && t + 1e-9 < last_t` (seek backwards), reset: `have_last = 0`.
2. `drop`: if `drop <= 0.004f` → **passthrough**: copy all `w*h` pixels `in→display`, apply blur
   (below) to `display` into `out`, set `last_t = t`, `have_last = 1`, `segment = 0`, return.
3. Target fps `target = 30.0 - 27.0*drop` (range 3..30); `period = 1.0/target`.
   Jittered effective period for segment `k`:
   `j1 = fr_hash01((int)(k*2654435761u), 7, 42)`, `j2 = fr_hash01((int)(k*2654435761u), 21, 43)`,
   `j3 = fr_hash01((int)(k*2654435761u), 22, 44)`;
   `p = period * (1.0 + (j1 - 0.5f) * 1.2f * instability)`;
   if `j2 < instability * 0.30f` then `p *= (1.0 + j3 * 2.5f)`;
   `p = fr_clampd(p, 1e-3, 3.0)`.
4. Scheduling: if `!have_last` → release: copy `in→display`, `next_release = t + p(segment=0)`,
   `segment = 1`; else if `t + 1e-9 >= next_release` → release: copy `in→display`,
   `next_release = t + p(segment)`, `segment++`; else → hold (do not touch `display`).
   Keep `segment` bounded (reset to 0 if > 100000000).
5. Blur: `r = (int)(blur * (float)(w < h ? w : h) * 0.05f + 0.5f)`, clamp to 0..32. If `r >= 1`,
   blur `display` into `out` with a **separable box blur**, all four RGBA channels, clamped edges
   (horizontal sliding-window pass display→scratch, vertical sliding-window pass scratch→out,
   O(w*h) per pass; `scratch` is the intermediate). If `r == 0`, copy `display→out`.
   Use `int` sums and divide by `(2*r+1)`.
6. Set `last_t = t`, `have_last = 1`.
The output must end up in `outframe` (MLT-owned buffer). Alpha: blur it like other channels
(input clips are opaque, so it stays 255).

`xml/frei0r_lagsim.xml`: an **effect** wrapper, same shape as shipped frei0r effects:
`<?xml version="1.0"?>` + `<!DOCTYPE kpartgui>` +
`<effect xmlns="https://www.kdenlive.org" tag="frei0r.lagsim" id="frei0r.lagsim" type="video">`,
`<name>Lag Simulation</name>`, `<description>Dropped frames, unstable framerate and motion blur.</description>`,
`<author>Kdenlive frei0r extras</author>`, then three
`<parameter type="animated" name="<i>" max="1" min="0" default="<table value>" factor="1" decimals="2"><name><label></name></parameter>`
for i=0..2, close `</effect>`.

Behavioral requirements: with `drop=0` output is each input frame (modulo blur); with high `drop`
many consecutive output frames are identical (held); `instability` changes hold lengths
non-uniformly; high `blur` visibly lowers high-frequency energy.

## 3. Build contract

`make` (already present) must produce exactly `build/firecircle.so` and `build/lagsim.so` with
`gcc -O2 -Wall -Wextra -std=c99 -fPIC -shared` and **zero warnings**. Both `.so` files must export
the required frei0r symbols and register with MLT under `FREI0R_PATH="$PWD/build"`.

## 4. Test harness contract (`tests/`)

Deliver these files (adapt from `docs/reference/`; do not copy the old names/10-tag logic):

- `tests/params.json` — object keyed by tag:
  `{"firecircle": {"kind":"transition", "service":"frei0r.firecircle", "params":[{"index":0,"name":"position","label":"Progress","default":0.0}, {"index":1,"name":"1","label":"Ring Width","default":0.30}, ... {"index":5,"name":"5","label":"Spin","default":0.30}]},
    "lagsim": {"kind":"filter", "service":"frei0r.lagsim", "params":[{"index":0,"name":"0","label":"Drop FPS","default":0.40}, {"index":1,"name":"1","label":"Instability","default":0.50}, {"index":2,"name":"2","label":"Blur","default":0.25}]}}`.
   Defaults must equal the C defaults and the XML `default` attributes (tolerance 1e-6).
- `tests/make_assets.sh` — produce `tests/assets/a.mp4` and `tests/assets/b.mp4` when missing:
  `ffmpeg -y -loglevel error -f lavfi -i "testsrc2=size=320x240:rate=24:duration=1.5" -pix_fmt yuv420p tests/assets/a.mp4` and the same with `smptebars` for `b.mp4`. Skip if already present.
- `tests/render_test.sh` — transition harness for `frei0r.firecircle`:
  build 5 MLT files in `tests/out/firecircle/` (profile 320x240 24 fps 36 frames, producers
  `tests/assets/a.mp4`/`b.mp4`, tractor with `a_track="0"`/`b_track="1"`, transition
  `mlt_service="frei0r.firecircle"` `in="0"` `out="35"` `threads="4"`, property `0` = `position` curve,
  properties `1..5` = statics from params.json):
  - `ramp`: position `0=0;35=1`, statics = defaults;
  - `consta`: position `0=0;35=0`;
  - `constb`: position `0=1;35=1`;
  - `low`: statics `1..5` = 0.05 (position ramp);
  - `high`: statics `1..5` = 0.95 (position ramp).
  Render each with `melt file.mlt -consumer avformat:out.mp4 vcodec=mpeg4 qscale=2 real_time=-1`,
  then extract frames 0/18/35 with
  `ffmpeg -y -loglevel error -i out.mp4 -vf "select='eq(n,0)+eq(n,18)+eq(n,35)'" -fps_mode passthrough -start_number 1 tests/out/firecircle/<name>_%d.png`.
  Print `PASS firecircle render` or `FAIL …` and exit non-zero on failure.
- `tests/check_frames.py` — Pillow assertions for the transition renders (mirror
  `docs/reference/check_frames.py`): all frames 320×240 and per-channel stdev > 1;
  `d(ramp_1,consta_1) <= 4`, `d(ramp_3,constb_3) <= 4`, `d(ramp_2,consta_2) >= 8`,
  `d(ramp_2,constb_2) >= 8`, `d(low_2,high_2) >= 1.0`, where `d` = mean absolute RGB difference.
  Print each check in old style; final `OK: firecircle frames validated`.
NOTE for both render harnesses: MLT resolves a relative `resource` against the **current
working directory**, so always embed **absolute** file paths for `tests/assets/a.mp4` /
`tests/assets/b.mp4` in the generated MLT XML (use `ROOT="$(cd "$(dirname "$0")/.." && pwd)"` and
`sed`/heredoc interpolation). A known-good single-filter MLT template is at
`docs/reference/filter_probe.mlt` (replace the `__ASSET__` placeholder with an absolute path).
- `tests/render_test_lag.sh` — filter harness for `frei0r.lagsim`: build 4 MLT files in
  `tests/out/lagsim/` (profile 320x240 24 fps, 36 frames; `<producer>` = avformat `tests/assets/a.mp4`
  in a `playlist`; `<tractor>` with `<track producer="..."/>` and a
  `<filter mlt_service="frei0r.lagsim" in="0" out="35" track="0">` carrying properties `0`,`1`,`2`);
  variants: `none` {0:0.0,1:0.0,2:0.0}, `drop` {0:0.95,1:0.0,2:0.0}, `jitter` {0:0.60,1:1.0,2:0.0},
  `blur` {0:0.0,1:0.0,2:0.95}. Render each as above and extract **all** frames with
  `ffmpeg -y -loglevel error -i out.mp4 tests/out/lagsim/<name>_%03d.png`
  (files named `<name>_001.png` …).
- `tests/check_lag_frames.py` — Pillow assertions:
  1. `none` render: consecutive frames with mean abs diff < 1.0 ("held pairs") must be <= 2;
  2. `drop` render: held pairs >= 22;
  3. `jitter` render: held pairs >= 1 and <= 34 (i.e. it renders and does hold frames);
  4. `blur` vs `none` at frame 10: high-frequency residual `res()` of blur < 0.50 × res(none),
     where `res(img)` = mean abs RGB diff between the image and the same image downscaled to
     1/4 size (bilinear) and upscaled back to full size — blur must remove high frequencies;
     and mean abs RGB diff(blur_010, none_010) >= 5.0 (blur visibly changed the frame);
  5. every analysed frame is 320×240.
  Print per-check lines and final `OK: lagsim frames validated`; exit non-zero on failure.
- `tests/test_xml.py` — validate exactly 2 wrappers in `xml/`: `frei0r_firecircle.xml` (root
  `transition`, `tag == id == "frei0r.firecircle"`, `type="videotransition"`, first parameter
  `type="animated" name="position" default="0=0;%out=1" min=0 max=1000 factor=1000`, parameters
  `1..5` `type="double"` names consecutive, `min=0 max=1 factor=1`, defaults and labels match
  params.json ±1e-6); `frei0r_lagsim.xml` (root `effect` with `xmlns="https://www.kdenlive.org"`,
  `tag == id == "frei0r.lagsim"`, `type="video"`, name/description/author present, 3 parameters
  `type="animated"` names `0,1,2`, `min=0 max=1 factor=1`, defaults/labels match params.json).
  Print `OK: 2 XML wrappers validated`.
- `tests/run_all.sh` — run `make_assets.sh`, `make`, `render_test.sh`, `check_frames.py`,
  `render_test_lag.sh`, `check_lag_frames.py`, `python3 tests/test_xml.py`; print final
  `ALL TESTS PASSED (2/2 artifacts)` only when every step succeeded; exit non-zero otherwise.

The full suite must pass from a clean tree (no `build/`, `tests/out/`, `tests/assets/`) in < 60 s.

## 5. Scripts contract (`scripts/`)

- `scripts/install.sh` — `make` if `build/*.so` missing; create
  `$HOME/.frei0r-1/lib`, `$HOME/.local/share/kdenlive/transitions`, `$HOME/.local/share/kdenlive/effects`;
  copy `build/firecircle.so` and `build/lagsim.so` → `$HOME/.frei0r-1/lib/`; copy
  `xml/frei0r_firecircle.xml` → `$HOME/.local/share/kdenlive/transitions/`; copy
  `xml/frei0r_lagsim.xml` → `$HOME/.local/share/kdenlive/effects/`; idempotent; print counts and a
  "restart Kdenlive to see …" note; exit non-zero if a source file is missing.
- `scripts/uninstall.sh` — remove exactly those 4 installed files from the 3 dirs (keep dirs);
  print how many removed.
- `scripts/verify.sh` — `make`; then with `FREI0R_PATH="$PWD/build" melt -query transitions | grep -q 'frei0r.firecircle'`,
  `melt -query filters | grep -q 'frei0r.lagsim'`; check installed file counts in the 3 user dirs
  (expected 2 so, 1 transition xml, 1 effect XML); run `bash tests/run_all.sh`; print
  `VERIFY OK` at the end, exit non-zero on any failure. Must work both before install (skip the
  count checks with a "not installed yet" note) and after install.

## 6. Docs

- `README.md` — purpose, artifacts table (tag, kind, Kdenlive panel), requirements (Kdenlive >= 23.x /
  MLT 7, gcc, make, Linux), build, install/uninstall, per-parameter tables for both artifacts,
  usage (Compositions panel search "fire"; Effects panel search "lag"), how it works (short),
  testing, troubleshooting (lag filter is designed for single-threaded processing; the transition
  in Kdenlive's Compositions list), license section (MIT, see LICENSE).
- `LICENSE` already provided — do not modify.

## 7. Worker protocol (for delegated workers)

- You work only inside the isolated run workspace (the repo root). Do not use network.
- TOOL RULE: in every tool call, omit all optional parameters. Call bash with only `command` and
  `description`; write with only `file_path` and `content`; edit with only `file_path`,
  `old_string`, `new_string`. Do not add sandbox_permissions, justification, timeout or any other key.
- Use `bash` heredocs (`cat > file <<'EOF' … EOF`) for large files when the write tool truncates.
- Verify your own work with the exact commands from this SPEC, run `make` and report the exact
  command output summary. Do not report success without having run the verification commands.
- Keep edits inside your assigned files; other files are owned by other workers or the Lead.

## 8. Acceptance checklist (Lead)

1. `make` clean, zero warnings, both `.so` exist.
2. Both tags registered by MLT with `FREI0R_PATH="$PWD/build"`.
3. `bash tests/run_all.sh` → all checks pass, `ALL TESTS PASSED (2/2 artifacts)`.
4. `bash scripts/install.sh` then `bash scripts/verify.sh` → `VERIFY OK`; uninstall/install cycle
   leaves exactly 4 files.
5. Visual/GUI spot check: Kdenlive's Compositions panel finds "Meme Fire Circle" and Effects panel
   finds "Lag Simulation" (headless Xvfb recipe is known to the Lead).
6. README documents both artifacts and parameters; no TODOs/FIXMEs in deliverables.
