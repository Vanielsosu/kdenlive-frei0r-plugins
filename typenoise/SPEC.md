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
