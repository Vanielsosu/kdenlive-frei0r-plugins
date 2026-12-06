# Keyboard Sample Recorder

A small GTK3 app that makes recording a mechanical-keyboard sample pack easy:
press **Start**, hit the highlighted key, and every click is captured through
your microphone (PipeWire/PulseAudio via `parec`), trimmed, normalized and
saved as a pack-ready 48 kHz mono 16-bit WAV.

## Launch

```sh
python3 recorder/app.py          # or: kdenlive-record-samples (after install)
```

Requires Python 3 + PyGObject/GTK3 only — no pip packages.

## Workflow

1. Press **Start** (or launch with `--autostart`).
2. The current key is highlighted blue; press that key on your keyboard.
   The app records ~0.7 s around the click (pre-roll + post-roll), trims and
   normalizes it, saves `<key>_<take>.wav` and moves to the next take/key.
3. Special keys: `space`, `Return` → enter, `BackSpace` → backspace;
   `Escape` pauses, `F5` redoes the last take, `F6` skips a key.
4. When all keys are done, press **Build pack…** (or run
   `python3 tools/build_pack.py` yourself) to produce the generator pack.

Progress is persisted in `<output>/.recorder_state.json`, so an interrupted
session resumes where it left off.

## Default output folder

Recordings are saved to `~/Documents/sample-recorder/` by default (created
automatically on startup). They no longer land inside the git repository —
use `--output DIR` to record somewhere else for a single session.

## Trim settings (Tail / Min)

The bottom **Settings** row has two spinbuttons that control how each click is
trimmed after normalization:

- **Tail (ms)** (20–800, step 10, default 250) — audio kept after the click;
  preserves the key-release transient and room decay.
- **Min (ms)** (50–1000, step 25, default 200) — minimum sample length; short
  bursts are padded up to this so every take stays usable.

Both apply immediately to new takes (same values as `--tail-ms` / `--min-ms`).

> **Note:** samples recorded before the trim fix were cut at the source and
> cannot be recovered — re-record them with the current defaults.

## Noise handling (Gate / Boost max)

Every take now goes through a noise-handling chain before it is saved:

- **High-pass** at 100 Hz (`--highpass-hz`, 0 disables) removes fan rumble and
  low-frequency hum before anything else.
- **Boost cap**: quiet takes are never boosted more than **18 dB**
  (`--max-boost-db`) — this is what stopped the app from amplifying room noise
  into audibility.
- **Soft noise gate** at **10 dB** above the measured noise floor
  (`--gate-db`, 0 disables) zeroes fan/whine in the quiet parts and tail while
  leaving the click untouched.

The settings row exposes **Gate (dB)** (0–30, step 1) and **Boost max (dB)**
(3–36, step 1) spinbuttons that apply live to new takes. After each save the
status shows the measured SNR and applied gain; when **SNR < 18 dB** a
*low-signal* warning appears — but the best fix is still to raise the input
gain or move the mic closer. Recordings made before this fix were
over-normalized and must be re-recorded.

## Noise cleanup (spectral denoise)

Beyond the gate, every take passes through a **spectral-subtraction denoise**
stage that removes steady broadband and tonal noise (fan hiss, coil whine,
electrical hum harmonics):

- Default amount is **12 dB** of attenuation; **0 disables** the stage
  (`--denoise-db`). The settings row exposes a **Denoise (dB)** spinbutton
  (0–30, step 1) that applies live to new takes.
- Processing order: **high-pass → denoise → normalize → trim → gate → amp**.
  Denoise runs before normalization so the noise floor is estimated on raw
  levels; the click peak is preserved (the next stages re-normalize anyway).
- What it removes: *steady* noise present throughout the take. What it cannot
  remove: non-stationary noise (someone talking, a door slam) or noise that
  overlaps the click in time and frequency — for those, re-record closer to a
  quieter source.
- CPU note: the STFT denoise adds noticeable per-take processing time; it is
  negligible for short takes but shows up on slow machines with long windows.
- Takes recorded **before** this stage were saved without denoise — re-record
  old noisy takes to benefit from it.

## Start delay and click-free takes

Pressing **Start** with the mouse used to capture the click itself: the app
starts the pre-roll ring immediately, so the mouse click (and later the
approve key between takes) could end up inside the recorded WAV. Two fixes
(SPEC 11.9):

- **Delayed start**: recording begins **200 ms** after the Start click by
  default (`--start-delay-ms`, range 0–1000; **0 disables** the delay and
  starts immediately). The status shows *Recording starts in … ms — get
  ready…* during the countdown; clicking Start/Pause again cancels it. The
  settings row exposes a **Start delay (ms)** spinbutton (0–1000, step 50)
  that applies live to the next Start press.
- **Pre-roll clearing**: after every approved / redone / skipped take (and
  in the auto-approve flow), the pre-roll ring buffer is emptied before the
  next key is armed — so the approve key or click sound is never part of the
  next take's pre-roll.

Tip: if your mouse is noisy, raise the delay to **400–500 ms**.

## Preview & approve

After each successful save the app now enters a short **review** state instead
of advancing immediately: it auto-plays the saved take and waits for your
verdict. While reviewing, capture is disabled and these keys work:

| Key | Action |
| --- | --- |
| `A` / `Enter` | **Approve** — keep the take and advance to the next take/key |
| `R` | **Redo** — delete the just-saved WAV and re-arm the same take |
| `P` | **Replay** — play the preview again |
| `S` | **Skip key** — keep the take, move on to the next key |

The status line shows the measured SNR, applied gain and amp values; when the
SNR is below 18 dB it appends a *low signal* warning (move the mic closer or
raise the input gain). The **Approve** and **Play preview** buttons mirror the
keys; Approve is only enabled while reviewing.

The preview auto-play uses `paplay` (fallback `pw-play`); set
`TYPENOISE_RECORDER_PLAY_CMD` to override the player command. Use
`--no-preview-sound` to silence previews and `--auto-approve` to skip the
review step entirely (old immediate-advance flow — useful for scripting and
headless tests).

## Amplification (Amp)

The settings row has an **Amp (dB)** spinbutton (−24…24, step 0.5, default 0;
same as `--amp-db`). It applies a manual final gain *after* the noise gate and
normalization, soft-limited so the output peak never exceeds 0.89 (no
clipping). Use it to lift quiet takes without re-recording; raising the input
gain or moving the mic closer is still the better fix for noisy recordings.

## Options / presets

| Flag | Default | Meaning |
| --- | --- | --- |
| `--keys a,b,c` | full set (a–z, 0–9, space, enter, backspace) | comma-separated key list |
| `--preset letters\|alnum\|full\|hello` | — | key preset (ignored with `--keys`) |
| `--takes N` | 2 | takes per key (1..9) |
| `--output DIR` | `~/Documents/sample-recorder/` | where WAVs are written (created on startup) |
| `--pre-roll-ms` / `--post-roll-ms` | 300 / 400 | capture window around the click |
| `--peak-dbfs` | −3.0 | normalization target peak |
| `--pre-ms` | 15 | ms kept before the click |
| `--tail-ms` | 250 | ms kept after the click (key-release + decay) |
| `--min-ms` | 200 | minimum sample length in ms |
| `--gate-db` | 10.0 | soft noise gate threshold in dB above the noise floor (0 disables) |
| `--max-boost-db` | 18.0 | maximum normalization boost for quiet takes |
| `--highpass-hz` | 100.0 | high-pass cutoff removing fan rumble / hum (0 disables) |
| `--amp-db` | 0.0 | manual final gain in dB (soft-limited at 0.89 peak) |
| `--denoise-db` | 12.0 | spectral noise cleanup amount in dB (0 disables) |
| `--start-delay-ms` | 200 | delay before recording starts after Start, to avoid capturing the mouse click (0 disables) |
| `--auto-approve` | off | skip the review step (immediate advance; for scripting) |
| `--no-preview-sound` | off | do not auto-play the preview of a saved take |
| `--capture-cmd CMD` | `parec --format=s16le --rate=48000 --channels=1 --raw` | custom capture command |
| `--device DEV` | — | appended to the capture command (`--device=DEV`) |
| `--pack-name NAME` | `recorded` | name used by Build pack… |
| `--no-build-button` | off | hide the Build pack… button |
| `--autostart` | off | start recording as soon as the window shows |
| `--check` | off | build widgets headlessly, print `CHECK OK`, exit |

## Troubleshooting

- **No audio device / capture fails** — pass `--device <name>` (see
  `pactl list sources short`); the app captures raw mono 48 kHz via `parec`
  and works with both PipeWire and PulseAudio.
- **Samples too quiet/clipped** — adjust `--peak-dbfs`; recording level is
  shown live by the level meter.
- **Headless/CI** — `python3 recorder/app.py --check` verifies the UI builds;
  `bash tests/recorder/run_gui_test.sh` runs the full Xvfb E2E.

## From recordings to a Kdenlive pack

Rebuild or extend a pack at any time:

```sh
python3 tools/build_pack.py --input ~/Documents/sample-recorder --output samples/pack --name recorded
```

Then set the generator's **Sample pack** parameter (parameter 3 of *Typing
Sound*) to `recorded` (resolved under
`~/.local/share/kdenlive/typing-sound/`) or to the absolute pack path.
