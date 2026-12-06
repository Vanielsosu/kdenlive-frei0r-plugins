# SPEC — Typing Sound native MLT generator for Kdenlive

## 1. Goal

Ship a native **MLT producer module** named `typenoise` plus a Kdenlive **generator XML wrapper**
so a clip called **"Typing Sound"** appears in Kdenlive under `Add Media → Generators`.
The clip produces a live, render-safe typing sound track (one click per revealed character),
optionally using the user's recorded mechanical-keyboard WAV sample pack, and falls back to a
synthesized click when no sample pack is present.

This is a *native MLT plugin*, not a frei0r plugin: frei0r is video-only, so it cannot emit audio.
The module is a user-local install (no root) and must be loaded by launch-time environment only.

Authoritative repo: `/home/vaniels/disks/ssd1/deepseek/kdenlive-mlt-typenoise`
License: GPL-2.0-or-later. Compiler: gcc 16.x.

## 2. Repository layout (target)

```
SPEC.md  README.md  LICENSE  Makefile  .gitignore
src/typenoise.c          producer module (single translation unit is fine)
src/wavpack.c/.h         WAV sample-pack loader (libsndfile)
src/synth.c/.h           built-in synthesized click fallback
xml/typenoise.xml        Kdenlive generator wrapper (tag/id typenoise)
scripts/install.sh       user-local install (module dir, XML, launcher, desktop override, sample dir)
scripts/uninstall.sh     removes exactly what install.sh added
scripts/verify.sh        builds, checks registration, renders audio, runs tests/run_all.sh
scripts/kdenlive-typenoise  launcher wrapper (sets MLT_REPOSITORY, execs kdenlive)
tests/run_all.sh         master test runner
tests/render_audio_test.sh   melt render of silent/clicking audio using MLT_REPOSITORY
tests/check_audio.py     numpy-free peak/click-count validation of rendered WAV
tests/test_xml.py        validates xml/typenoise.xml contract
tests/test_pack.py       builds a synthetic sample pack in a temp dir and validates loading
tests/params.json        canonical parameter list (used by test_xml.py)
tools/build_pack.py      converts a folder of raw recordings into a valid sample pack
samples/README.md        recording instructions + pack.json format
```

## 3. Build contract (Makefile)

- `make` builds `build/libmlttypenoise.so`.
- Command equivalent:
  `gcc -O2 -Wall -Wextra -std=c99 -fPIC -shared -I/usr/include/mlt-7 $(pkg-config --cflags sndfile) src/*.c -o build/libmlttypenoise.so -lmlt-7 $(pkg-config --libs sndfile) -lm`
- Zero warnings required (`-Wall -Wextra`). `make clean`, `make test`, `make install`, `make uninstall`.

## 3a. Installed-MLT API facts (probe-proven, MUST use this exact API)

The installed MLT 7.42 API differs from upstream master examples:

- Compile needs `-D_GNU_SOURCE` (headers use `locale_t` under `-std=c99`).
- Registration uses `MLT_REGISTER(mlt_service_producer_type, "typenoise", producer_typenoise_init);` inside `MLT_REPOSITORY { ... }`
  (the old string-typed `mlt_repository_register(repository, "producer", ...)` is WRONG for this version).
- Init callback signature: `static void *producer_typenoise_init(mlt_profile profile, mlt_service_type type, const char *id, const void *arg)`.
- Use upstream-module pattern for allocation: `mlt_producer producer = calloc(1, sizeof(struct mlt_producer_s)); if (producer && mlt_producer_init(producer, NULL) == 0) { ... }` and close with
  `static void producer_close(mlt_producer p){ p->close = NULL; mlt_producer_close(p); free(p); }`.
- `mlt_image_format_size()` is deprecated; for RGBA compute `size = w * h * 4` and allocate with `mlt_pool_alloc`.
- **CRITICAL (caused SIGSEGV in avformat consumer otherwise)**: in `producer_get_frame`, before pushing handlers set frame properties:
  `mlt_properties_set_int(fp, "format", mlt_image_rgba)`, `mlt_properties_set_int(fp, "meta.media.width", profile->width)`,
  `mlt_properties_set_int(fp, "meta.media.height", profile->height)`, `mlt_properties_set_double(fp, "aspect_ratio", mlt_profile_sar(profile))`,
  `mlt_properties_set_int(fp, "progressive", 1)`, then `mlt_frame_push_service(*frame, producer); mlt_frame_push_get_image(*frame, producer_get_image); mlt_frame_push_audio(*frame, producer_get_audio);`.
- Image handler: set `*format = mlt_image_rgba`, fill `*width`/`*height` from profile when <=0, zero-fill buffer, `mlt_frame_set_image(frame, buf, size, mlt_pool_release)`.
- Audio handler: get producer via `mlt_frame_get_original_producer(frame)`; defaults 48000 Hz / 2 ch; compute samples with
  `mlt_audio_calculate_frame_samples(mlt_producer_get_fps(producer), freq, mlt_frame_get_position(frame))`; support s16 and float; zero-fill silent buffer.
- Probe-verified working commands:
  - farm: `mkdir -p tests/out/farm; ln -sf /usr/lib/mlt-7/*.so tests/out/farm/; ln -sf "$PWD/build/libmlttypenoise.so" tests/out/farm/libmlttypenoise.so`
  - `MLT_REPOSITORY="$PWD/tests/out/farm" melt -query producers` → typenoise present once, stock producers (avformat, tone) still present.
  - render: `MLT_REPOSITORY="$PWD/tests/out/farm" melt <file>.mlt -consumer avformat:out.mp4 vcodec=mpeg4 acodec=aac real_time=-1` → exit 0, ffprobe 24 frames for 24-frame probe, both video+audio streams; WAV variant `acodec=pcm_s16le` → 48000 Hz, stereo, 1.0 s.

## 4. MLT module contract

- Include `<framework/mlt.h>`; export `MLT_REPOSITORY { MLT_REGISTER(mlt_service_producer_type, "typenoise", producer_typenoise_init); }` (see §3a).
- `mlt_producer producer_typenoise_init(mlt_profile profile, mlt_service_type type, const char *id, char *arg)`:
  `mlt_producer_new(profile)`, set callbacks `producer->get_frame = producer_get_frame;`
  `producer->close = producer_close;`, initialize default properties below, set `mlt_properties_set(producer props, "mlt_service", "typenoise")`? (not required).
- `producer_get_frame`: `*frame = mlt_frame_init(service)`, set frame position from `mlt_producer_position`,
  push an image handler and an audio handler via `mlt_frame_push_service`/`mlt_frame_push_audio`
  (pattern: see MLT `src/modules/core/producer_noise.c` and `producer_tone.c`), then `mlt_producer_prepare_next`.
- **Video**: transparent RGBA frames at project profile size (`mlt_image_rgba`, zero-filled buffer,
  `mlt_frame_set_image`), so the generator clip is safe to put on a video track and previews as black.
  Frame values must be non-premultiplied-but-zero (all zero is fine).
- **Audio**: 16-bit format support; honor requested `*frequency`/`*channels`; default 48000 Hz.
  Fill `mlt_pool_alloc` buffer, `mlt_frame_set_audio(... mlt_pool_release)`. Support at least
  `mlt_audio_s16` and `mlt_audio_float`; other formats may convert.

### 4.1 Producer properties (set as MLT properties; Kdenlive generator XML drives them)

| prop | type | default | meaning |
|---|---|---|---|
| `text` | string | `"Hello! I am typing this text live, one character at a time.\nThe red cursor is blinking while I talk."` | characters to "type" |
| `style` | int | 0 | fallback synth timbre: 0 clean, 1 typewriter, 2 terminal, 3 handwriting, 4 comic |
| `volume` | double | 1.0 | 0.0–1.0 linear gain |
| `samplepack` | string | `""` | empty = built-in synth; else directory of WAV samples |
| `seed` | double | 0.5 | 0.0–1.0 randomness for take/velocity selection |
| `cursor` | int | 0 | 0 = no extra click for cursor blinks, 1 = click on each blink (default 0) |
| `fps` | double | 0 | 0 = use producer fps |

Length of the clip is set by Kdenlive's generator dialog (producer in/out). The module must work for any length.

### 4.2 Timing model (must match the Typing Text effect exactly)

For clip-local frame `f` in `[0, nframes-1]` (`nframes = out - in + 1`):
`progress = nframes <= 1 ? 1.0 : (double)f/(nframes-1)`
`n_visible = floor(progress*chars + 0.5)` where `chars` = count of non-newline UTF-8 characters (ASCII sufficient).
Emit one click at the start of the audio buffer of frame `f` when `n_visible(f) > n_visible(f-1)` (and f=0 emits for n_visible(0)>0).
Each click is: pick a sample take (see §4.3) or synthesize; overlay it starting at that frame boundary;
click length may exceed the frame — continue mixing across subsequent frames by tracking active click voices
(enum of e.g. 8 voices is enough; per-voice state: active, type, position in samples, duration, gain).
Clicks are additive; clamp to ±1.0 before conversion.

### 4.3 Sample pack format (user recordings)

Directory layout (`samplepack` prop points at it):
```
pack.json            {"name":"...","description":"...","sample_rate":48000,"keyup":false}
key_a_1.wav key_a_2.wav ...     lowercase letters
key_<digit>_<take>.wav          digits (key_0..key_9)
key_<other>_<take>.wav          any other single char, e.g. key_comma_1.wav
space_<take>.wav                space bar
enter_<take>.wav                return/enter
backspace_<take>.wav            backspace
keyup_<name>_<take>.wav         optional release sounds (used only when keyup true)
```
- Any WAV sample rate / channel count; loader must resample to output frequency (linear interpolation is acceptable)
  and downmix to mono.
- If a char has no dedicated file: fall back to `key_generic_<n>.wav`, then to built-in synth for that click.
- Take selection: deterministic hash of (char, click index, seed) mod available takes; velocity variation ±1.5 dB via hash.
- Loader must be robust: unreadable pack → synth fallback, never crash; cache samples in memory per producer
  (reload if `samplepack` property changes).

### 4.4 Built-in synth fallback (no pack)

Short percussive click, 20–80 ms: band-limited noise burst + damped sine "tock" (style-dependent center freq/envelope),
plus a quieter 40 ms high-frequency tick; `space`/`enter`/`backspace` produce slightly louder/lower variants.
Deterministic per (char, click index, seed). No allocation per audio callback beyond the voice buffer.


## 4.3a Core-engine calibration decisions (post T1 probe, authoritative)
- Empty text (0 visible chars) MUST produce ZERO click triggers (do not clamp nchars up to 1).
- Output must never saturate: apply soft clip `acc = tanh(acc)` (or equivalent soft knee) before format conversion; no sample may be +-32768.
- Click detection for tests: envelope threshold 300 on int16, loud region = |sample|>=300, onset counted when preceded by >=400 quiet samples (<300); with 240 frames at 24 fps and the default text the expected onset count is 70..90 (81 nominal); "Hi there" over 48 frames = 7; empty text = 0.
- MLT `melt -query producers` lists plugins as `  - typenoise` (NOT `mlt_service.typenoise`) — registration checks must grep for `- typenoise`.
- Prefer explicit `<profile .../>` XML element (frame_rate_num=24, width, height) instead of a profile name like 960x540_24 (names may not exist in /usr/share/mlt-7/profiles).

## 5. Kdenlive generator XML (`xml/typenoise.xml`)

```xml
<?xml version="1.0"?>
<!DOCTYPE kpartgui>
<generator tag="typenoise" id="typenoise" type="audio;video" updateonduration="1">
    <name>Typing Sound</name>
    <description>Typing sound generator: one click per typed character (matches the Typing Text effect timing)</description>
    <author>Kdenlive frei0r extras</author>
    <parameter type="keywords" name="text" default="..."><name>Text</name></parameter>
    <parameter type="list" name="style" default="1" paramlist="0;1;2;3;4">
        <paramlistdisplay>Clean;Typewriter;Terminal;Handwriting;Comic</paramlistdisplay><name>Style</name>
    </parameter>
    <parameter type="constant" name="volume" min="0" max="1" default="1" factor="100" decimals="0"><name>Volume</name></parameter>
    <parameter type="keywords" name="samplepack" default=""><name>Sample pack directory</name></parameter>
    <parameter type="constant" name="seed" min="0" max="1" default="0.5" factor="100" decimals="2"><name>Randomness</name></parameter>
    <parameter type="bool" name="cursor" default="0" min="0" max="1"><name>Click on cursor blink</name></parameter>
</generator>
```
Rules: root `<generator>` (not `<group>`), tag/id = `typenoise`, `updateonduration="1"`, param names match producer props.
`default` for text must be XML-escaped. `tests/params.json` must list exactly these params.

## 6. Install contract (`scripts/install.sh`, no root)

Installs to user profile:
1. `~/.local/lib/mlt-7/` = **module dir**: symlinks to every `/usr/lib/mlt-7/*.so` plus our `libmlttypenoise.so`.
   (MLT loads modules from a single directory given by `MLT_REPOSITORY`; a symlink farm keeps all stock modules working.)
   Re-create symlinks every install; remove stale ones.
2. `~/.local/share/kdenlive/generators/typenoise.xml`.
3. `~/.local/share/kdenlive/typing-sound/` (empty dir for sample packs; do not overwrite user packs).
4. `~/.local/bin/kdenlive-typenoise` launcher:
   ```sh
   #!/bin/sh
   export MLT_REPOSITORY="$HOME/.local/lib/mlt-7"
   exec /usr/bin/kdenlive "$@"
   ```
   and, only if no user override exists yet, copy `/usr/share/applications/org.kde.kdenlive.desktop` to
   `~/.local/share/applications/`, replacing `Exec=/usr/bin/kdenlive` with `Exec=/home/<user>/.local/bin/kdenlive-typenoise`
   (keep `%U` args); install must never clobber an existing user override without backup `*.bak`.
5. Print summary and a warning that Kdenlive must be started through the wrapper/desktop entry so MLT_REPOSITORY is set.
`uninstall.sh` removes exactly: module .so from the farm, the XML, the launcher, and the desktop override only if it
still points to our launcher (restore `.bak` if present); keep sample packs. `verify.sh`: make, registration count with
`MLT_REPOSITORY=$HOME/.local/lib/mlt-7 melt -query producers | grep -c typenoise` ≥1, render test, run_all.

## 7. Tests contract

- `tests/params.json`: `{"typenoise":{"type":"generator","params":[{"name":"text","type":"keywords"}, ...]}}` (exact 6 params).
- `tests/render_audio_test.sh`: builds symlink farm in `tests/out/farm`, then uses melt with `MLT_REPOSITORY`:
  generate 5 variants by feeding generator params through a hand-written `.mlt` file (absolute paths only):
  - `silent`: empty text, out=23 → near-silence
  - `short`: text "Hi there" out=47 fps=24 → expected clicks == number of non-space chars = 7
  - `full`: default text out=119 → expected clicks == non-space char count of default text
  - `volume`: same as full but volume=0.25 → clicks present, peak lower than full
  - `pack`: if `tests/out/pack` exists (built by test_pack.py) use it, else skip with message
  Render to 16-bit WAV (`acodec=pcm_s16le`) at 48000 Hz, 24/48/120 frames as above; use profile `atsc_720p_24`-style
  custom profile or `-profile` consistent across variants.
- `tests/check_audio.py` (python3, stdlib only): reads WAV, computes peak and detects clicks as groups of samples with
  `abs(sample) > 0.02` separated by ≥5 ms silence; asserts: silent max abs ≤ 0.01; click counts exactly as specified;
  volume variant peak 0.15–0.40× of full peak; all renders 48000 Hz mono/stereo ≥1 channel.
- `tests/test_xml.py`: parse xml/typenoise.xml, assert tag/id typenoise, root generator, type contains audio, 6 params
  with expected names and types/defaults from params.json; asserts every referenced default text non-empty.
- `tests/test_pack.py`: writes a synthetic pack (3 clicks per key for a,f,space,enter) as 44.1 kHz stereo WAVs, loads it via
  a small melt render with samplepack=<dir>, checks output non-silent and click count matches; asserts failure pack
  (missing dir) still renders (synth fallback).
- `tests/run_all.sh`: make, test_xml.py, test_pack.py, render_audio_test.sh + check_audio.py, prints PASS lines and
  `ALL TESTS PASSED (N/N checks)`. Must exit non-zero on failure.

## 8. `tools/build_pack.py` (stdlib only)

CLI: `build_pack.py --input <recordings_dir> --output <pack_dir> [--rate 48000] [--dry-run]`.
- Accepts raw WAVs named flexibly; user maps files by name prefix: files starting `space`, `enter`, `backspace`,
  `keyup`, or `key_<char>`; otherwise guesses from filename letters.
- For each file: read PCM WAV (wave module), downmix to mono, resample to `--rate` (linear), trim leading/trailing
  silence below -45 dBFS (keep 5 ms pre-roll), normalize peak to -3 dBFS unless `--no-normalize`, limit duration to 0.35 s,
  writes 16-bit mono WAV `key_<char>_<take>.wav` etc. into output dir and `pack.json`
  `{"name":..., "sample_rate":48000, "keys":{...}, "keyup":bool}`.
- Prints a summary of written files; on unknown names, warns and skips; exits 0 if ≥1 sample written.
- Validated by `tests/test_pack.py`-style checks inside tools (self-check via --self-test optional, not required).

## 9. README contract

Sections: what it is/why native (frei0r video-only), features, requirements (Kdenlive 26.08.3 / MLT 7.42, gcc, libsndfile),
build, install (and launcher/desktop note; how to check `MLT_REPOSITORY`), usage in Kdenlive (Add Media → Generators →
Typing Sound; set duration, text, style; align with the Typing Text effect clip; audio renders natively), sample packs
(record guide: mono 48 kHz WAV, clean key takes + space/enter/backspace, build_pack.py example; where to put packs),
parameter table (6 params), timing model, testing commands, troubleshooting (generator not visible → started without
launcher / stale module dir; no sound → volume/cursor/text; pack fallback), project layout, license.

## 10. Acceptance checklist (Lead runs on host)

1. `make` zero warnings; `tests/run_all.sh` → ALL TESTS PASSED; `scripts/verify.sh` → VERIFY OK.
2. `MLT_REPOSITORY=$HOME/.local/lib/mlt-7 melt -query producers | grep -c typenoise` = 1 (and stock producers still present: avformat, color, tone, noise).
3. `scripts/install.sh` then launch Kdenlive via launcher in headless Xvfb with temp HOME: `Add Media → Generators` lists
   **Typing Sound**; opening its dialog shows the 6 params; adding it drops a clip on the timeline; rendering the project
   produces audible clicks (ffprobe/volumedetect) and the generator preview does not crash.
4. `scripts/uninstall.sh` removes module+XML+launcher+desktop override, leaves sample packs, and melt no longer lists typenoise.
5. Repo committed; (later) synced to the unified GitHub repo with install instructions.

## 11. Recorder app (`recorder/`) — keyboard sample recording GUI

Goal: a small native desktop app that makes recording the mechanical-keyboard sample pack easy: it
captures one click per key/take from the microphone, trims and normalizes it, writes a pack-ready
`<key>_<take>.wav` set into `samples/` (or any directory) and can run `tools/build_pack.py` at the end.
The app must be usable with pipewire/pulse only (no extra Python packages beyond PyGObject/GTK3 and Python 3 stdlib).

### 11.1 Files
- `recorder/audio.py` — audio engine, **no GTK imports** (pure stdlib + subprocess):
  - capture backend: spawn command from `--capture-cmd` or env `TYPENOISE_RECORDER_CAPTURE_CMD`, default
    `parec --format=s16le --rate=48000 --channels=1 --raw` (+ `--device=<device>` when `--device` given);
    read raw s16le mono 48 kHz from stdout in a daemon thread into a pre-roll ring buffer (default 300 ms).
  - `RecorderEngine(ring_ms, post_ms, peak_dbfs)` with `start()`, `stop()`, `trigger()`, `level()` (0..1
    current peak from last chunk), `save_sample(path)` → bool; on trigger it records `post_ms` more,
    prepends the pre-roll, trims leading/trailing samples with |v| < 0.003 keeping 8 ms pad, normalizes
    peak to `peak_dbfs` (−3 dBFS default), and writes **16-bit mono 48 kHz** WAV via `wave`.
  - Thread-safe; `close()` must terminate the subprocess and join threads; no blocking GUI calls.
  - A `stats` dict (chunks, dropped, last peak) for the UI.
- `recorder/app.py` — GTK3 GUI (`gi.require_version("Gtk","3.0")` BEFORE importing; must run with
  `GDK_BACKEND=x11` under Xvfb). CLI:
  `--output DIR` (default `samples/` relative to repo root), `--keys` comma list
  (default `a,b,c,…,z,0,1,…,9,space,enter,backspace`) or `--preset letters|alnum|full|hello`,
  `--takes N` (default 2), `--pre-roll-ms`, `--post-roll-ms`, `--peak-dbfs`, `--capture-cmd`, `--device`,
  `--pack-name`, `--no-build-button`, `--autostart` (start capture right after the window appears — used by the
  headless Xvfb E2E test), `--check` (build widgets and exit 0 — used by tests), `--version`.
  UI: header bar; left: scrollable key matrix (Gtk.Grid) with per-key take progress (`done/takes`) and a
  highlight for the current key; right: big status label ("Press H now — take 1/2"), level meter
  (Gtk.ProgressBar), buttons **Start/Pause**, **Redo last**, **Skip key**, **Delete last**, **Open folder**,
  **Build pack…**; bottom settings row: takes spinbutton, output path button/entry, device entry, pack name.
  Key handling: on key-press event while running and key matches the current target, trigger a sample; after
  saving show "Saved H take 1 (peak −2.1 dBFS)", wait 350 ms cooldown, advance to next take/key. Special keys:
  space/Return/BackSpace map to `space`/`enter`/`backspace`; ignore modifiers; Escape pauses; F5=Redo last;
  F6=Skip key. Progress is persisted in `<output>/.recorder_state.json` (resume support).
  Build pack button runs `sys.executable tools/build_pack.py --input <output> --output
  <output>/../<pack-name> --name "<pack-name>"` (paths relative to repo root) and reports success/error in the UI.
- `recorder/README.md` — short usage guide (also referenced from top README).
- `tests/recorder/fake_capture.py` — deterministic capture command for tests: writes raw s16le mono 48 kHz
  to stdout forever, with short 1 kHz decaying bursts every 120 ms (so any trigger window contains a click),
  controlled by env/args (e.g. `--interval-ms 120 --freq 1000`).
- `tests/recorder/test_audio_engine.py` — stdlib `unittest`: (1) engine with fake capture, trigger → one WAV,
  48 kHz/1ch/16-bit, duration 0.65–0.85 s, peak within 0.55–0.78; (2) no trigger → no file; (3) trim test
  with synthetic low-amplitude noise buffer → shorter file.
- `tests/recorder/test_app_check.py` — runs `python3 recorder/app.py --check` under Xvfb and asserts exit 0 and
  that the reported key count/matrix matches the CLI (app prints one line `CHECK OK keys=<n> takes=<n>`).
- `tests/recorder/run_gui_test.sh` — Xvfb-based E2E: fresh display, isolated `HOME`/`XDG_*`, fake capture cmd,
  launch app with `--keys "h,e,l,o" --takes 1 --output tests/out/recorder_samples --capture-cmd "python3
  $PWD/tests/recorder/fake_capture.py"`, wait for window, focus it, `xdotool key h e l o`, wait, then assert
  exactly h_0.wav..o_0.wav exist (48 kHz mono 16-bit, non-silent) and save a screenshot to
  `tests/out/recorder_screenshot.png`; then quit with Escape/close and clean up. Exit 0 only when green.

### 11.2 Install / README integration
- `scripts/install.sh` additionally installs `~/.local/bin/kdenlive-record-samples` (a bash wrapper:
  `exec python3 "<repo>/recorder/app.py" "$@"`) and a desktop entry
  `~/.local/share/applications/org.kde.kdenlive-record-samples.desktop`
  (`Name=Kdenlive Keyboard Sample Recorder`, `Exec=kdenlive-record-samples`), both removed by
  `scripts/uninstall.sh`; `scripts/verify.sh` counts them (install must now show 6 files, uninstall 0).
- Top-level `README.md`: new section "Recorder app (record your keyboard easily)" with the command
  `kdenlive-record-samples`, workflow (record → `tools/build_pack.py` → set Sample pack parameter), and the
  headless test command; add `recorder/` to the repo layout tree.
- `tests/run_all.sh` adds `python3 -m unittest tests/recorder/test_audio_engine.py -v` (GUI test stays a
  separate script `tests/recorder/run_gui_test.sh`, run by `scripts/verify.sh` when `Xvfb`/`xdotool` exist).

### 11.3 Acceptance
- `python3 recorder/app.py --help` and `--check` exit 0.
- Engine unit tests green; GUI E2E green with a non-blank screenshot and 4 correct WAVs.
- Build-pack button produces a valid pack (pack.json + keys) from recorded samples.
- `bash scripts/verify.sh` → `VERIFY OK`; installed wrapper launches the app; no root needed; works with
  pipewire and pulseaudio; no new pip dependencies.

## 11.4 Sample length fix (round 2)

**Problem** (user report): recorded samples are far too short — e.g. `recorded/k_0.wav` = 0.028 s, many files
exactly 16 ms (just the 2×8 ms pads). Cause: `trim_normalize` applied an ABSOLUTE silence threshold
`abs(v) < 0.003` on the RAW mic signal and kept only 8 ms of pad. Quiet key clicks are close to that threshold,
so almost everything (including the natural decay and the key-release transient, cf. the user's manual
`space.wav`: 0.232 s with two transients) was cut away before normalization.

**New trim contract** — replace `trim_normalize(samples, peak_dbfs=-3.0)` with:
`trim_normalize(samples, peak_dbfs=-3.0, pre_ms=15, tail_ms=250, min_ms=200, threshold_ratio=0.02, threshold_floor=0.0005)`:
1. empty input → return `[]`.
2. normalize FIRST: `peak = max(abs(v))`; if `peak > 1e-9`: `scale = 10**(peak_dbfs/20)/peak`, `scaled = [v*scale]` else `scaled = list(samples)`.
3. `thr = max(threshold_floor, threshold_ratio * (10**(peak_dbfs/20) if peak > 1e-9 else 0.0))`; find first/last index
   of `abs(scaled[i]) >= thr`.
4. no sample above thr → keep the full window (`return scaled`).
5. `start = max(0, first - pre_ms*48)`, `end = min(len(scaled), last + 1 + tail_ms*48)`.
6. if `end - start < min_ms*48`: `end = min(len(scaled), start + min_ms*48)`; if the window is shorter than
   min_ms, keep to the window end.
7. return `scaled[start:end]`.
Rationale: normalizing before trimming makes quiet and loud recordings behave identically; the tail keeps the
key-release click and room decay; min_ms guarantees usable samples.

**Engine defaults** (`RecorderEngine.__init__`): `ring_ms=400, post_ms=500, peak_dbfs=-3.0, pre_ms=15,
tail_ms=250, min_ms=200, threshold_ratio=0.02, threshold_floor=0.0005`; expose all as constructor kwargs;
`save_sample` unchanged (16-bit mono 48 kHz WAV).

**CLI/GUI**: add `--pre-ms` (default 15), `--tail-ms` (default 250), `--min-ms` (default 200) to
`recorder/app.py`; settings row adds spinbuttons "Tail (ms)" (20–800, step 10) and "Min (ms)" (50–1000, step 25);
all values pass through to the engine. Existing flags keep working.

**Tests/docs**:
- `tests/recorder/test_audio_engine.py`: engine duration expectation becomes 0.75–0.95 s; ADD a unit test:
  synthetic 0.9 s buffer with a 20 ms burst at t=0.10 s then silence → trimmed duration 0.24–0.30 s and peak
  ≈ 0.708; ADD quiet-burst case (amplitude 1e-3) → duration >= 0.2 s (normalize-before-trim works).
- `tests/recorder/run_gui_test.sh`: duration assertion becomes 0.70–0.95 s; keep the rest.
- `recorder/README.md` + top-level `README.md`: document "Tail (ms)" / "Min (ms)" and note that samples
  recorded before this fix are cut at the source and must be re-recorded.

## 11.5 Noise handling fix (round 3)

**Problem** (user report): the recorder "amplifies and preserves coil whine, fan noise". Cause: every take is peak-normalized to
−3 dBFS. Quiet takes (low input gain / distant mic) therefore get boosted by tens of dB, lifting the room noise (fan rumble,
low-frequency coil whine, hiss) into the audible range; the 250 ms tail keeps that noise after the click. New takes show
noise floors from −54 dBFS down to −17 dBFS after normalization, with spectra dominated by 40–210 Hz rumble.

**New processing contract** — replace the engine's `trim_normalize` path with a module-level
`process_window(samples, peak_dbfs=-3.0, pre_ms=15, tail_ms=250, min_ms=200, threshold_ratio=0.02,
threshold_floor=0.0005, highpass_hz=100.0, gate_db=10.0, max_boost_db=18.0) -> (out_samples, stats)`:
1. empty input → `([], stats)`.
2. **High-pass**: if `highpass_hz > 0`, apply TWO cascaded 2nd-order Butterworth biquads (4th-order total; RBJ cookbook,
   Q=1/sqrt(2), Direct Form I) at `highpass_hz` (48 kHz); a single 2nd-order section is not steep enough (measured
   60 Hz/100 Hz attenuation only 0.169, two passes 0.081). This removes fan rumble / low-frequency hum before anything else.
   Expose `highpass(samples, cutoff_hz)` helper (cascade of the two sections).
3. **Noise floor**: 10 ms RMS windows over the whole window; `noise = 20*log10(percentile20(rms_values))` (0 → −120).
4. **Gain with boost cap**: `raw_peak = max(abs(hp))`; `gain_db = min(peak_dbfs - 20*log10(raw_peak), max_boost_db)`
   (raw peak 0 → 0 dB), scale the whole window by `10**(gain_db/20)`. This is the fix for over-amplification: quiet takes are
   never boosted more than `max_boost_db`.
5. **Trim** exactly as §11.4 (relative threshold on the scaled window, 15 ms pre, 250 ms tail, ≥200 ms min).
6. **Soft noise gate** (if `gate_db > 0` and noise floor > 0): `hi = noise_lin * gain_lin * 10**(gate_db/20)`,
   `lo = hi/2`; per sample `a=|v|`: `a>=hi` keep; `a<=lo` → 0; else `v *= (a-lo)/(hi-lo)`. This zeroes fan/whine in the
   quiet parts and in the tail, while leaving the click and its decay untouched.
7. `stats` dict: `raw_peak_dbfs`, `noise_floor_dbfs`, `snr_db = raw_peak_dbfs - noise_floor_dbfs`, `gain_db`,
   `gate_db`, `highpass_hz`, `duration_s` (final). Engine stores it as `engine.last_stats` for the UI.

**Engine defaults**: `ring_ms=400, post_ms=500, peak_dbfs=-3.0, pre_ms=15, tail_ms=250, min_ms=200,
threshold_ratio=0.02, threshold_floor=0.0005, highpass_hz=100.0, gate_db=10.0, max_boost_db=18.0` (all constructor kwargs;
backward compatible). Tests for trim/gain must pass explicit `highpass_hz=0, gate_db=0, max_boost_db=60` to isolate behavior.

**CLI/GUI**: `--gate-db` (default 10, 0 disables), `--max-boost-db` (default 18), `--highpass-hz` (default 100, 0 disables);
settings row adds "Gate (dB)" (0–30, step 1) and "Boost max (dB)" (3–36, step 1) spinbuttons wired live to the engine.
After each save the status shows e.g. `Saved H take 1 (SNR 26 dB, gain +6 dB)`; when `snr_db < 18` append
`⚠ low signal — move the mic closer or raise input gain`. Keep everything else unchanged.

**Tests** (add to `tests/recorder/test_audio_engine.py`, keep existing green):
- gain cap: 0.05-peak click window, defaults → output peak ≈ 0.397 (−8 dBFS, i.e. +18 dB max), `stats.gain_db == 18.0`.
- noise gate: 0.9 s window with 0.2-peak click at 0.2 s + 100 Hz 0.01 sine + 0.002 white noise → tail RMS after gate
  < 0.001 while click region stays > 0.1.
- high-pass: `highpass()` on a 60 Hz 0.5-amplitude sine → filtered peak < 0.1.
- SNR stats: click + noise → `stats['snr_db']` within 5 dB of expected.
**Docs**: recorder README section "Noise handling (Gate / Boost max)" + top README note; mention raising input gain /
moving mic closer is still the best fix. Existing noisy recordings must be re-recorded.

## 11.6 Preview + approval after each take, manual amplification

**Goal** (user request): after each recorded take the user must hear a preview and explicitly APPROVE it before the app moves
on (with the §11.5 noise fixes already applied), and there must be a manual amplification control.

**Engine (`recorder/audio.py`)**: `process_window(...)` and `RecorderEngine` gain a final manual gain parameter
`final_gain_db=0.0` (range −24..+24): after the gate, scale samples by `10**(final_gain_db/20)`, then apply a soft-limit
guard: if the resulting peak > 0.89, scale the whole sample down by `0.89/peak`. `stats` gains
`final_gain_db` and `final_peak_dbfs`.

**App (`recorder/app.py`)**:
- CLI: `--amp-db` (float, default 0.0), `--auto-approve` (bool, default off — for headless tests/back-compat),
  `--no-preview-sound` (bool, default off), and env override `TYPENOISE_RECORDER_PLAY_CMD`.
- Settings row: add "Amp (dB)" spinbutton (−24..24, step 0.5, default args.amp_db) wired live to the engine; it applies to
  the next take (and to the preview of a re-recorded take).
- New flow: on a successful capture the take is saved as before, then the app enters REVIEW state for that take:
  - auto-play the saved WAV as a preview (prefer `paplay <file>`, fall back to `pw-play <file>`; start detached with
    `subprocess.Popen`, stop/ignore errors when no audio server; never block the UI; skip if `--no-preview-sound`);
  - status line: `Take H 1/2 ready — preview playing (SNR 26 dB, gain +6 dB, amp 0 dB) — A/Enter = approve, R = redo, P = play again, S = skip key`
    (append `⚠ low signal — move the mic closer or raise input gain` when `stats['snr_db'] < 18`);
  - key handling in REVIEW state: `a`/`Return` approve → advance to next take/key (existing progression); `r` redo →
    delete the saved WAV and re-arm the same take; `p` replay the preview; `s` skip key (existing skip); other keys ignored;
  - add buttons: "Approve", "Play preview" (and keep Pause, Redo last, Skip key, Delete last); Approve disabled until review;
  - when `--auto-approve` is passed, behave like the old flow (save → advance immediately) so `tests/recorder/run_gui_test.sh`
    keeps working without key approvals.
- `tests/recorder/run_gui_test.sh`: launch the app with additional `--auto-approve --no-preview-sound` (deterministic headless);
  everything else unchanged (4 WAVs, screenshot, `GUI TEST PASSED`).

**Tests/docs**: unit tests for `final_gain_db` (positive gain raises peak, negative lowers it, soft-limit keeps peak ≤ 0.89);
recorder README + top-level README sections on preview/approve keys, Amp setting, and that preview uses paplay/pw-play;
SPEC acceptance updated: manual Xvfb check that a take is saved, preview does not crash without audio server, Approve advances
and Redo re-records.

## 11.7 Default sample folder (user request, round 4)

The recorder currently defaults its output to `<repo>/samples`, which puts recorded takes inside the cloned git repository. Change the default output folder to:
`~/Documents/sample-recorder/` (expanded with `os.path.expanduser` at runtime, so tests can override `HOME`).

Contract:
- `RecorderEngine`/app default `--output` = `os.path.expanduser("~/Documents/sample-recorder")`; the directory is created automatically (`os.makedirs(..., exist_ok=True)`) on app start when it does not exist; `--output DIR` still overrides it.
- `.recorder_state.json` stays inside the output dir (unchanged).
- `--check` prints one extra line: `OUTPUT <expanded absolute path>` (before/after the existing keys/takes line; parse-friendly, exactly two tokens).
- GUI "Output:" entry shows the expanded absolute path; choosing a folder overrides for this session (unchanged).
- `tools/build_pack.py` continues to be invoked with `--input <output dir>`.
- Docs: `recorder/README.md` and top-level `README.md` state the new default path; remove any implication that samples land inside the repo.
- Tests: extend `tests/recorder/test_app_check.py`:
  1. `--check` output contains a line matching `^OUTPUT /` and endswith `Documents/sample-recorder` for the normal environment;
  2. with env `HOME=<temp dir>`, `OUTPUT == <temp>/Documents/sample-recorder`;
  3. `--check` still prints `CHECK OK keys=<n> takes=<n>`.
  Keep GUI E2E (`run_gui_test.sh`) and unit tests green; it passes `--output` explicitly so nothing else changes.
- Acceptance: `python3 recorder/app.py --check | grep -c '^OUTPUT '` = 1; isolated-HOME check shows the temp HOME path; unit tests `OK`; GUI E2E `GUI TEST PASSED`; a real-ish smoke run with default output + fake capture writes `<HOME>/Documents/sample-recorder/<key>_0.wav`, and no WAV is written under the repo `samples/` directory.

## 11.8 Noise cleanup step (spectral denoise, round 5)

User asked for an explicit noise-cleanup step (steady mic/coil-whine/fan noise), beyond the gate. Add a spectral-subtraction denoise stage to the recorder processing chain.

Pipeline order in `recorder/audio.py::process_window`: (1) high-pass → **(1b) spectral denoise** → (2) noise-floor estimate → (3) boost-capped peak normalize → (4) trim → (5) soft gate → (6) final gain. The denoise step runs BEFORE normalization so the noise floor is estimated on raw levels.

Engine contract:
- `spectral_denoise(samples, rate=RATE, reduction_db=12.0, frame=1024, hop=256, percentile=20.0, smooth=0.5) -> (out, stats)`:
  - STFT with Hann window (frame 1024, hop 256); rfft magnitude/phase (use numpy if importable, otherwise a pure-Python radix-2 FFT fallback — numpy is OPTIONAL, the module must import without it).
  - Noise profile per bin = `percentile(percentile)` of |X| across frames (percentile 20 default).
  - Per frame/bin gain `g = clip(1 - (noise*2.0)/max(mag,1e-9), floor, 1)` where `floor = 10**(-reduction_db/20)`; smooth gains in time (EMA `smooth`) and across 3 neighbouring bins (0.25/0.5/0.25).
  - Overlap-add with Hann analysis+synthesis windows and proper window-power normalization; no clipping (output may exceed 1 temporarily; the next normalize stage handles it).
  - stats: `denoise_db` (effective average attenuation in dB over frames where gate applied), `denoise_reduction_db` (RMS reduction in the quietest 100 ms segment before/after).
  - `reduction_db <= 0` → pass-through (out = copy, stats zeros). Works on mono float lists; rate is 48000 in practice.
- `process_window(..., denoise_db=12.0)` new last kwarg; stats gain `denoise_db`, `denoise_reduction_db`. `trim_normalize(..., denoise_db=0.0)` default disabled to keep old callers identical.
- `RecorderEngine(..., denoise_db=12.0)` kwarg + `self.denoise_db` live attribute; `last_stats` includes the new keys.

App contract (`recorder/app.py`):
- CLI `--denoise-db` (float, default 12.0, help "spectral noise cleanup amount in dB, 0 disables").
- GUI: first settings row AFTER "Pack name" add label `Denoise (dB):` + `Gtk.SpinButton.new_with_range(0, 30, 1)` with value `args.denoise_db`; handler updates `self.engine.denoise_db` live (same pattern as Amp/Gate/Boost). Keep the existing second row unchanged.
- Status line / stats display may append `denoise -X.X dB` when `denoise_reduction_db > 0.5` (optional but nice).
- Docs: `recorder/README.md` add a "Noise cleanup (spectral denoise)" subsection: default 12 dB, 0 disables, processing order (high-pass → denoise → normalize → trim → gate → amp), what it removes (steady broadband/tonal noise) vs what it cannot (non-stationary noise, speech), CPU cost note, and that old noisy takes must be re-recorded. Top-level `README.md` recorder section: mention the Denoise control in the feature sentence.
- Tests (`tests/recorder/test_audio_engine.py`): add
  1. `test_spectral_denoise_reduces_steady_noise`: synthetic 0.9 s window = quiet tail + one click (0.2 peak) + steady 100 Hz tone at 0.01 amplitude; compare tail (last 150 ms) RMS before/after `spectral_denoise(..., reduction_db=12)`; assert tail RMS drops by >= 6 dB and click peak retained >= 80% of before.
  2. `test_spectral_denoise_disabled`: `reduction_db=0` returns identical samples (allclose 1e-9).
  3. `test_process_window_reports_denoise_stats`: stats contains `denoise_db` / `denoise_reduction_db` keys; with denoise_db=0 they are 0.
  Keep all existing 15 tests green.
- Acceptance: unit tests `OK` (18); `python3 recorder/app.py --check` unchanged; GUI E2E `GUI TEST PASSED`; a measured demo on the real noisy take `~/Documents/sample-recorder/a_0.wav` reports (write `tests/out/denoise_demo.txt`): tail noise floor before/after in dBFS and the reduction, plus click peak before/after; reduce noise floor by >= 6 dB without losing the click (Peak retained >= 80%).

## 11.9 Start delay + pre-roll clearing (round 6)

User asked: "add a bit delay before record 200ms or something to not record mouse/keyboard clicks before record starts". The recorder currently starts capturing the ring buffer immediately and reuses 400 ms of pre-roll, so the mouse click on Start (and the Enter/approve key between takes) can end up inside the recorded WAV. Fix in two layers.

Engine (`recorder/audio.py`):
- Add thread-safe `clear_ring()`: empties the pre-roll ring buffer (guard with the existing lock if one exists; otherwise add a `threading.Lock` around ring append/read paths). Safe to call when not started (no-op).
- Add `buffered_ms() -> int`: number of pre-roll milliseconds currently buffered (ring samples / RATE * 1000).
- No behaviour change otherwise; `start()` still begins the reader thread.

App (`recorder/app.py`):
- CLI `--start-delay-ms` (int, default 200, range 0..1000, metavar MS, help "delay before recording starts after Start, to avoid capturing the mouse click (0 disables)").
- GUI: THIRD settings row below the Tail/Min/Amp/Gate/Boost row: label `Start delay (ms):` + `Gtk.SpinButton.new_with_range(0, 1000, 50)` value `args.start_delay_ms`, stored as `self.start_delay_spin`; handler updates `self.start_delay_ms` live.
- Start/Pause button behaviour when starting: do NOT call `engine.start()` immediately. If `start_delay_ms > 0`: set status text `Recording starts in {ms} ms — get ready…`, call `GLib.timeout_add(start_delay_ms, self._begin_recording)` (one-shot; store the source id so a second click can cancel it); `_begin_recording` clears the ring (`engine.clear_ring()`), calls `engine.start()`, then restores normal status ("Recording — press <key> now …") and returns False. If `start_delay_ms == 0`: clear ring + start immediately (old behaviour). Clicking Start/Pause while the delay is pending must cancel it and return to idle without starting.
- After each take is handled (approve path, auto-approve path, redo, skip, delete-last) and the next key is armed, call `engine.clear_ring()` if the engine is running, so the approve press (Enter/A/click) sound is not part of the next take's pre-roll.
- Status/HUD: nothing else required.
- Docs: `recorder/README.md` — new subsection "Start delay and click-free takes": default 200 ms delay after Start (0 disables, `--start-delay-ms`), why (mouse click on Start), pre-roll cleared after every approved/redone/skipped take (approve key not captured), tips (increase to 400–500 ms if your mouse is noisy); table row. Top `README.md`: one sentence in the recorder section.
- Tests:
  - `tests/recorder/test_audio_engine.py`: `test_clear_ring_drops_preroll` — start engine with existing fake capture, wait until `buffered_ms() > 150`, call `clear_ring()`, assert `buffered_ms() == 0`, then `trigger()` still works (returns True, WAV written with duration >= 0.5 s). Keep all 21 existing tests green (now 22).
  - `tests/recorder/test_app_check.py`: `--check` additionally prints `DELAY <ms>` (the effective start delay; default 200; respects `--start-delay-ms 0`) and tests assert `DELAY 200` and `DELAY 0` lines present with `--start-delay-ms 0` override. Keep GUI E2E green: it launches with `--start-delay-ms 250` (explicit) and still gets `GUI TEST PASSED`.
Acceptance: unit tests 22 OK; `--check` shows `DELAY 200`; GUI E2E PASSED with delayed start; `tests/run_all.sh` ALL TESTS PASSED; `scripts/verify.sh` VERIFY OK; Lead manual Xvfb check: clicking Start keeps status "Recording starts in … ms" for ~200 ms before engine starts (screenshot optional).
