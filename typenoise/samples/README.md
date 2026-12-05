# Mechanical keyboard sample pack — recording guide

This directory holds raw recordings of real keyboard clicks. `tools/build_pack.py`
turns them into a normalized **sample pack** that the Kdenlive *Typing Sound*
generator (native MLT producer `typenoise`) can play instead of its built-in
synthesized clicks. If no pack is configured (or the pack is empty/unreadable),
the generator falls back to the built-in synth — nothing breaks.

## Recording spec

- **Mono, 48 kHz WAV** (16- or 24-bit PCM; 44.1 kHz and other rates are also
  accepted — the builder resamples automatically).
- **3 takes per key** so the generator can vary the sound between clicks.
- Record in a **quiet room**, with the **mic close** to the keyboard, capturing
  **short, natural keypresses** (no bottoming out harder than usual, no double
  hits, no background noise).
- Include at least: `space`, `enter`, `backspace`. Optional release sounds:
  `keyup_0.wav` etc.

## File naming

Stem grammar: `<key>` or `<key>_<take>` or `<key>-<take>`, where `<key>` is a
single letter/digit or one of the special keys `space`, `enter`, `backspace`,
`keyup`. Examples:

```
h.wav          h_0.wav        space_1.wav
enter_0.wav    backspace_0.wav    keyup_0.wav
```

Files whose name does not match this grammar are ignored with a warning.

## Which keys to record

At minimum **a–z and 0–9**. If that is too much, a representative set works
well (e.g. `h`, `e`, `t`, `a`, `l`, `o` — enough to spell common words) plus
`space`, `enter`, `backspace`. Characters without a dedicated recording fall
back to the built-in synth click inside the generator.

## Workflow

1. Put your recordings into `samples/` (this directory), or any folder you like.
2. Build the pack:

   ```
   python3 tools/build_pack.py --input samples \
       --output ~/.local/share/kdenlive/typing-sound/my-keyboard \
       --name "My keyboard"
   ```

   Options: `--peak -3.0` (normalization peak in dBFS), `--rate 48000`
   (output sample rate). Re-running overwrites the output directory safely.
3. In Kdenlive, add the **Typing Sound** generator and set its **Sample pack**
   parameter to the pack folder name (`my-keyboard`, resolved under the
   typing-sound data dir) or to the absolute path of the output directory.

## What the builder does automatically

- downmixes any channel count to mono,
- resamples to the target rate (linear interpolation),
- trims leading/trailing silence,
- normalizes every take to the chosen peak level (default −3 dBFS),
- writes 16-bit PCM mono WAVs named `<key>_<i>.wav` plus `pack.json`.

Empty or all-zero recordings are skipped with a warning; if nothing valid is
found the builder exits with an error and no pack is written.
