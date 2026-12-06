# Kdenlive **Typing Sound** generator (native MLT producer)

**Typing Sound** generates synchronized mechanical-keyboard / typing sound from your text, right inside
Kdenlive. Drop the clip on a timeline, type your text into its parameters, and every character that appears
gets a matching key click — perfectly aligned with the *Typing Text* frei0r effect so the audio and the
animation never drift apart. It ships five built-in synthesized styles (clean, typewriter, terminal,
handwriting, comic) and optionally plays real recorded keyboard sample packs you build from your own WAVs.
Under the hood it is a native MLT producer module `typenoise` wrapped as a Kdenlive generator — a native
plugin rather than a frei0r effect, because frei0r is video-only and cannot emit audio.

## Features

- **Live typing-click audio generated from text** — one click per newly revealed character, computed at
  render time, so the sound always matches the clip length and the text you type.
- **5 synth styles** with a variation seed: `clean`, `typewriter`, `terminal`, `handwriting`, `comic`.
  Each style has its own click timbre; the seed varies pitch/level per click so repeated letters don't
  sound machine-gun identical.
- **Recorded sample-pack support** — per-key takes with random selection between takes, automatic
  resampling/downmixing, and automatic fallback to the built-in synth for missing keys or a missing pack.
- **Keyboard sample recorder app** (`recorder/`) — a GTK3 GUI that captures one click per key/take from
  your microphone (PipeWire/PulseAudio), trims/normalizes it and writes a pack-ready WAV set; see
  [Recorder app](#recorder-app--record-your-keyboard-easily) below.
- **6 generator parameters**: Text, Style, Volume, Sample pack, Variation seed, Cursor clicks.
- **User-local install** — no root required; everything lands under `~/.local` and is loaded via
  launch-time environment only.
- **Works in the Kdenlive timeline** — an audio+video producer that trims to clip length; audio renders
  natively through MLT (no proxy files, no post-render foley pass).
- **Companion to the Typing Text effect** from the frei0r pack: same timing formula, so clicks land exactly
  on the characters as they appear.

## Requirements

- Linux with **Kdenlive >= 23** built against **MLT 7** (tested with Kdenlive 26.08.3 / MLT 7.42).
- `gcc` + `make` to build the module.
- `libsndfile` (runtime library; needed for sample-pack loading).
- `melt` (MLT command line) — only for running the tests and `scripts/verify.sh`.
- Python 3 (stdlib only) — only for `tools/build_pack.py` and parts of the test suite.
- MLT development headers are **not** required to run the install script, but **are** required to build:
  the Makefile expects `mlt-framework-7` headers at `/usr/include/mlt-7`.

## Build

```sh
make
```

Produces `build/libmlttypenoise.so`, the MLT producer module. The build is a single gcc invocation and
should complete with zero warnings.

## Install (user-local)

```sh
./scripts/install.sh
```

The installer creates a symlink farm and registers everything under your home directory:

| Path | Purpose |
| --- | --- |
| `~/.local/lib/mlt-7/` | MLT repository dir; symlinks to the built module (plus symlinks to stock modules so nothing else is lost) |
| `~/.local/share/kdenlive/generators/typenoise.xml` | Kdenlive generator wrapper XML |
| `~/.local/share/kdenlive/typing-sound/` | sample-pack data directory (put built packs here) |
| `~/.local/bin/kdenlive-typenoise` | launcher wrapper that exports `MLT_REPOSITORY=~/.local/lib/mlt-7` and execs `kdenlive` |
| menu entry **"Kdenlive (Typing Sound)"** | desktop override so the launcher appears in your application menu |

> **IMPORTANT:** start Kdenlive **via the launcher** (`kdenlive-typenoise` or the menu entry). A plain
> `kdenlive` does not see the user MLT repository, and the *Typing Sound* generator will not appear.
> You can check the environment inside a terminal: `MLT_REPOSITORY` must point at `~/.local/lib/mlt-7`.

## Quick start in Kdenlive

1. Launch Kdenlive via the **Kdenlive (Typing Sound)** launcher/menu entry.
2. `Add Media → Generators → Typing Sound`.
3. Set **Text** to what should be "typed", pick a **Style**, adjust **Volume**, tweak **Variation seed**
   and **Cursor clicks**, and optionally set **Sample pack**.
4. Add the clip to an audio track and trim it to match your *Typing Text* animation — the producer is
   `updateonduration`, so clicks are distributed over exactly the clip length.

## Parameters

| # | Parameter | Type | Default | Description |
| --- | --- | --- | --- | --- |
| 0 | **Text** | keywords (multiline) | sample sentence | The text to "type"; one click per revealed character. |
| 1 | **Style** | list | `clean` | Synth style: Clean / Typewriter / Terminal / Handwriting / Comic. |
| 2 | **Volume** | constant 0..1 | 0.8 | Output level (soft-clipped, never saturates). |
| 3 | **Sample pack** | keywords | empty | Folder name under `~/.local/share/kdenlive/typing-sound/` or an absolute path. Empty = built-in synth. |
| 4 | **Variation seed** | constant 0..1 | 0.5 | Deterministic per-click variation (pitch/level jitter). |
| 5 | **Cursor clicks** | constant 0..1 | 0.0 | Amount of extra clicks on cursor blinks. |

## Sample packs

Record your own keyboard and turn the recordings into a pack (full guide: [`samples/README.md`](samples/README.md)):

- mono, 48 kHz WAV (other rates are resampled automatically), ~3 takes per key;
- at minimum `space`, `enter`, `backspace`; letters/digits as many as you can record — missing keys fall
  back to the built-in synth click.

Build a pack with:

```sh
python3 tools/build_pack.py --input samples \
    --output ~/.local/share/kdenlive/typing-sound/my-keyboard \
    --name "My keyboard"
```

The builder downmixes to mono, resamples, trims silence, normalizes each take (default −3 dBFS) and writes
16-bit PCM WAVs plus a `pack.json` manifest:

```json
{
  "name": "My keyboard",
  "sample_rate": 48000,
  "keys": { "h": ["h_0.wav", "h_1.wav", "h_2.wav"], "space": ["space_0.wav"] },
  "keyup": true
}
```

Then set generator parameter **3 (Sample pack)** to `my-keyboard` (resolved under the typing-sound data
dir) or to the absolute path of the pack directory. If the pack is missing, empty or unreadable, the
generator silently falls back to the built-in synth — nothing breaks.

## Recorder app — record your keyboard easily

The repo ships a small GTK3 GUI that turns recording a sample pack into a one-key-at-a-time exercise:
press **Start**, hit the highlighted key, and each click is captured (raw mono 48 kHz via `parec`, so
PipeWire and PulseAudio both work), trimmed, normalized and saved as `<key>_<take>.wav`.

Launch it via either:

```sh
kdenlive-record-samples          # after ./scripts/install.sh (also in the app menu)
python3 recorder/app.py          # straight from the repo
```

Takes are saved to `~/Documents/sample-recorder/` by default (created on
startup — recordings no longer land inside the repo); override with
`--output DIR`. Recording starts 200 ms after the Start click by default
(`--start-delay-ms`, 0 disables) so the mouse click is not captured, and the
pre-roll ring is cleared after every settled take so approve-key sounds never
leak into the next recording.

Workflow: record your takes → build a pack with `tools/build_pack.py` (the **Build pack…** button does
this for you) → set the generator's **Sample pack** parameter to the pack name or path. The Settings row also
exposes **Tail (ms)** (default 250 — audio kept after the click, preserving key-release and decay) and
**Min (ms)** (default 200 — minimum sample length), matching `--tail-ms` / `--min-ms`. Note: samples recorded
before the trim fix were cut at the source — re-record them. Usage details, presets and troubleshooting:
[`recorder/README.md`](recorder/README.md).

Each saved take is now auto-played for review before it counts: approve with **A**/**Enter**, redo with **R**,
replay with **P**, skip with **S**; the **Amp (dB)** spinbutton (`--amp-db`) adds a soft-limited manual gain
after the noise gate. Use `--auto-approve` (and `--no-preview-sound`) to keep the old immediate-advance flow
for scripting and headless tests. Noise handling is on by default — 100 Hz high-pass, a 10 dB soft noise gate
(`--gate-db`), an 18 dB boost cap (`--max-boost-db`) and a **Denoise (dB)** spectral denoise control
(`--denoise-db`, default 12, 0 disables) that strips steady fan/coil noise; these stop quiet takes from
amplifying fan/coil noise; a low-SNR take shows a warning, but raising the input gain or moving the mic
closer is still the best fix.

Headless end-to-end test (Xvfb + xdotool, no display needed):

```sh
bash tests/recorder/run_gui_test.sh   # expected tail: GUI TEST PASSED
```

## Testing

```sh
bash tests/run_all.sh     # expected tail: ALL TESTS PASSED (1/1 artifact)
bash scripts/verify.sh    # expected tail: VERIFY OK
```

`run_all.sh` builds the module, validates the generator XML contract, builds and loads a synthetic sample
pack, and renders audio through `melt` with `MLT_REPOSITORY` set. The audio test matrix:

| Variant | Render | Asserts |
| --- | --- | --- |
| a) silent | empty text, 24 frames | near-silence (max abs ≤ 0.01), zero click triggers |
| b) short | "Hi there", 48 frames @24 fps | exactly 7 clicks (non-space character count) |
| c) full | default text, 120 frames | click count equals non-space character count of the default text |
| d) volume | same as full, volume 0.25 | clicks present; peak 0.15–0.40× of the full-volume peak |
| e) pack | synthetic pack from `test_pack.py` | non-silent output; click count matches with pack loaded |
| f) fallback | missing pack directory | still renders via synth fallback (no crash, clicks present) |

## Uninstall

```sh
./scripts/uninstall.sh
```

Removes exactly what the installer added: the module symlink farm, the generator XML, the launcher and the
desktop override. **Sample packs under `~/.local/share/kdenlive/typing-sound/` are preserved** — delete
them manually if you want them gone too. After uninstalling, `melt -query producers` no longer lists
`typenoise`.

## How it works

- `src/typenoise.c` is an MLT producer module with an audio frame handler; the Kdenlive XML wrapper
  (`xml/typenoise.xml`) exposes it as a generator with `type="audio;video"` and `updateonduration="1"`.
- **Timing model:** visible characters are `n_visible = floor(progress * chars + 0.5)` (spaces count as
  characters). A click is triggered on every newly revealed character between the previous and current
  frame, so audio stays in lockstep with the *Typing Text* effect, which uses the same formula.
- **Mixer:** a 6-voice mixer sums key clicks, cursor clicks and release sounds; output passes through a
  soft clip (`tanh`) so it can never saturate.
- **Synth styles** are small per-style click tables (noise burst + resonant body); variation is derived
  deterministically from (character, click index, seed).
- **Sample packs** are loaded via libsndfile (`src/wavpack.c`), resampled and downmixed to the project
  rate/channel layout on load; a take is picked at random per click.

## Troubleshooting

- **"Typing Sound" not in Generators** — you started plain `kdenlive` instead of the launcher, or
  `scripts/install.sh` was never run, or `MLT_REPOSITORY` is missing/not pointing at
  `~/.local/lib/mlt-7`. Relaunch via `kdenlive-typenoise`.
- **No sound** — check the audio track is not muted and the clip length is not 0; also verify Volume,
  Cursor clicks and that Text is non-empty (empty text intentionally produces zero clicks).
- **Sample pack ignored** — check `~/.local/share/kdenlive/typing-sound/<name>/pack.json` exists, or use
  an absolute path in parameter 3. Missing keys fall back to the synth by design.
- **Crashes on render / stale behavior after rebuild** — rerun `make` and restart Kdenlive; MLT caches
  loaded modules per process.
- **Tests fail on another distro** — the test scripts assume MLT 7 paths such as `/usr/lib/mlt-7`; adjust
  the repository path or run tests where `melt` is installed with the standard layout.

## Limitations

- Audio-only generation: the video half of the producer is a transparent frame; all content is sound.
- Pack key coverage is user-dependent — unrecorded characters use the built-in synth click.
- Spaces count as characters for timing (matching the Typing Text effect), so a run of spaces produces
  clicks without visible glyphs.
- Per-frame randomness cannot be driven by timeline keyframes; variation comes from the seed parameter.

## Project layout

```
SPEC.md            authoritative specification
README.md          this file
LICENSE            GPL-2.0-or-later
Makefile           build (build/libmlttypenoise.so)
src/               typenoise.c, wavpack.c/.h, synth.c/.h
xml/               typenoise.xml — Kdenlive generator wrapper
scripts/           install.sh, uninstall.sh, verify.sh, kdenlive-typenoise launcher
tests/             run_all.sh, render_audio_test.sh, check_audio.py, test_xml.py, test_pack.py, params.json
tests/recorder/    fake_capture.py, test_audio_engine.py, test_app_check.py, run_gui_test.sh
tools/             build_pack.py — raw recordings → sample pack
recorder/          app.py (GTK3 GUI), audio.py (capture engine), README.md
samples/           recording guide + example raw takes
```

## License

GPL-2.0-or-later, consistent with Kdenlive and the frei0r plugin ecosystem. All source files carry SPDX
headers. See [LICENSE](LICENSE).

## Credits

- [Kdenlive](https://kdenlive.org) — the video editor this generator plugs into.
- [MLT framework](https://www.mltframework.org) — the multimedia framework providing the producer API.
