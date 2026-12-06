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

## Options / presets

| Flag | Default | Meaning |
| --- | --- | --- |
| `--keys a,b,c` | full set (a–z, 0–9, space, enter, backspace) | comma-separated key list |
| `--preset letters\|alnum\|full\|hello` | — | key preset (ignored with `--keys`) |
| `--takes N` | 2 | takes per key (1..9) |
| `--output DIR` | `samples/` in repo root | where WAVs are written |
| `--pre-roll-ms` / `--post-roll-ms` | 300 / 400 | capture window around the click |
| `--peak-dbfs` | −3.0 | normalization target peak |
| `--pre-ms` | 15 | ms kept before the click |
| `--tail-ms` | 250 | ms kept after the click (key-release + decay) |
| `--min-ms` | 200 | minimum sample length in ms |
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
python3 tools/build_pack.py --input samples --output samples/pack --name recorded
```

Then set the generator's **Sample pack** parameter (parameter 3 of *Typing
Sound*) to `recorded` (resolved under
`~/.local/share/kdenlive/typing-sound/`) or to the absolute pack path.
