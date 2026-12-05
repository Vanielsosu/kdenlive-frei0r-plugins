# Kdenlive frei0r Text Tools: Empty Source + Typing Text

Two custom frei0r plugins for Kdenlive, wrapped as native Kdenlive
generators/effects:

| Artifact | Type | What it does |
|---|---|---|
| **Empty Source** (`frei0r.emptysrc`) | Generator (frei0r SOURCE) | Generates a fully transparent, solid-color or checkerboard-preview source clip for compositing over/under other clips. Mode, color and opacity parameters. |
| **Typing Text** (`frei0r.typetext`) | Effect (frei0r FILTER) | Overlays animated "typing" text on a clip: 5 typing styles, 5 cursor styles, 3 blink modes, font/color/position/alignment controls, keyframe-animatable progress. 14 parameters. |

Both are built from C sources against the frei0r SDK headers and rendered
with **cairo + pango** (Typing Text). They register with MLT/Kdenlive as
`frei0r.emptysrc` (producer) and `frei0r.typetext` (filter).

## Requirements

- Linux
- Kdenlive >= 23.x (MLT 7)
- `gcc`, `make`, `pkg-config`
- Development packages for **cairo** and **pango** (e.g. on Debian/Ubuntu:
  `libcairo2-dev libpango1.0-dev`; on Fedora: `cairo-devel pango-devel`)
- `melt` (MLT CLI) — only needed for the test harness / verification
- Python 3 with Pillow — only needed for the test harness

## Build, install, uninstall, verify

```bash
make                      # build both plugins into build/
bash scripts/install.sh   # install into user directories (no root needed)
bash scripts/uninstall.sh # remove exactly the installed files
bash scripts/verify.sh    # full check: build + melt registration + tests + install simulation
```

`scripts/install.sh` copies:

- `build/emptysrc.so`, `build/typetext.so` → `~/.frei0r-1/lib/`
- `xml/emptysrc.xml` → `~/.local/share/kdenlive/generators/`
- `xml/typetext.xml` → `~/.local/share/kdenlive/effects/`

It is idempotent and builds first if the `.so` files are missing. After
installing, **restart Kdenlive**: Empty Source appears under
**Project → Generators**, Typing Text under the **Effects** panel.

## Usage in Kdenlive

### Empty Source (generator)

1. Restart Kdenlive after installing.
2. **Project panel → Generators → Empty Source**; drag it onto a timeline
   track above your footage.
3. In the Effect/Composer panel set:
   - **Mode**: `Transparent` (fully empty clip), `Custom color` or
     `Checkerboard preview`.
   - **Color**: the fill color used in Custom color mode.
   - **Opacity**: 0..1 alpha multiplier for the solid mode (e.g. 0.5 gives a
     50% blend with the clip underneath).
4. Composite normally (e.g. add a *Composite and Transition* / cairoblend
   transition, or rely on the generator's alpha over lower tracks).

### Typing Text (effect)

1. Select a clip on the timeline, open the **Effects** panel, find
   **Typing Text**, drag it onto the clip.
2. Set **Text** (multi-line allowed) and **Font**; pick a **Typing style**
   (Clean / Typewriter / Terminal / Handwriting / Comic), a **Cursor style**
   (None / Block / Bar / Underscore / Hollow block) and a **Cursor blink**
   mode (Steady / Blink 1 Hz / Fast blink 2 Hz).
3. Animate the typing: set a keyframe on **Typing progress** at the start of
   the clip with value `0`, move to the end and set it to `1` (the wrapper
   default already animates `0 → %out`). The text then types itself out over
   the clip duration.
4. Optional: **Font size**, **Text color**, **Background color** +
   **Background opacity** (box behind the text), **X/Y position**.

## Parameters

### Empty Source (`frei0r.emptysrc`)

| # | Parameter | Type | Range / values | Default | Meaning |
|---|---|---|---|---|---|
| 0 | Mode | list | Transparent (0) / Custom color (1) / Checkerboard preview (2) | Transparent | 0 = fully transparent frame; 1 = solid fill; 2 = checkerboard preview |
| 1 | Color | color | any RGBA | `#3388cc` | Fill color in Custom color mode (alpha ignored by MLT) |
| 2 | Opacity | double | 0..1 | 1.0 | Alpha multiplier for the solid fill |

Transparent mode writes invisible RGB pixels by design — that is what makes
the clip usable as a key/overlay spacer. If you want to *see* the effect in
the preview, switch Mode to `Checkerboard preview`; use Transparent mode for
keys and overlays.

### Typing Text (`frei0r.typetext`)

| # | Parameter | Type | Range / values | Default | Meaning |
|---|---|---|---|---|---|
| 0 | Typing progress | animated double | 0..1 (XML: 0..1000, factor 1000) | `0=0;%out=1` | Fraction of the text shown; animate with keyframes |
| 1 | Typing style | list | Clean / Typewriter / Terminal / Handwriting / Comic | Clean | Visual preset: font, spacing, effects |
| 2 | Cursor style | list | None / Block / Bar / Underscore / Hollow block | Block | Caret shape drawn after the last visible character |
| 3 | Cursor blink | list | Steady / Blink (1 Hz) / Fast blink (2 Hz) | Blink (1 Hz) | Caret visibility animation over clip time |
| 4 | Font size | double | 0..1 | 0.5 | Pixel size = `12 + round(140 * value)` |
| 5 | Text color | color | any RGBA | `#fff0c0` | Text and cursor color (alpha ignored) |
| 6 | Background color | color | any RGBA | `#000000` | Color of the box behind the text |
| 7 | Background opacity | double | 0..1 | 0.0 | Box alpha; Terminal preset forces at least 0.35 |
| 8 | X position | double | 0..1 | 0.08 | Left edge at `x * (width - text_width)` |
| 9 | Y position | double | 0..1 | 0.42 | Top edge at `y * (height - text_height)` |
| 10 | Font | font family | any installed family | DejaVu Sans | Empty string = use the style preset's font |
| 11 | Text | keywords | multi-line string | "Hello! I am typing…" | The text to type out |
| 12 | Horizontal alignment | list | Left (0) / Center (1) / Right (2) | Left | Where the text block sits horizontally inside the free space; Left keeps the old X-position behavior |
| 13 | Vertical alignment | list | Top (0) / Middle (1) / Bottom (2) | Top | Where the text block sits vertically inside the free space; Top keeps the old Y-position behavior |

The alignment parameters control where the whole text block is placed inside
the free space of the frame. `Left`/`Top` reproduce the classic X/Y position
behavior; `Center`/`Middle` center the block, and `Right`/`Bottom` push it to
the opposite edge.

## Typing sound (companion)

The frei0r API is **video-only**: a frei0r filter cannot emit audio, so the
Typing Text effect is silent by design. To add typing sounds, use the
companion generator `tools/typing_sound.py`, which writes a WAV whose click
timing matches the effect's progress keyframes (one click per character,
spread evenly over the animated frames).

```bash
# Clean style, 25 fps, text typed out over frames 0..60:
python3 tools/typing_sound.py --text "Hello, world!" --fps 25 --end-frame 60 --style 0 -o typing_clean.wav
python3 tools/typing_sound.py --text "Hello, world!" --fps 25 --end-frame 60 --style 1 -o typing_typewriter.wav   # typewriter
python3 tools/typing_sound.py --text "Hello, world!" --fps 25 --end-frame 60 --style 2 -o typing_terminal.wav     # terminal
python3 tools/typing_sound.py --text "Hello, world!" --fps 25 --end-frame 60 --style 3 -o typing_handwriting.wav  # handwriting
python3 tools/typing_sound.py --text "Hello, world!" --fps 25 --end-frame 60 --style 4 -o typing_comic.wav        # comic
python3 tools/typing_sound.py --list-styles   # print the five style names and exit
```

Use `--chars N` instead of `--text` if you only know the character count.
Then place the WAV on an audio track in Kdenlive with its **clip start aligned
to the text clip start** (and the same duration as the animated progress), so
the clicks land on the typed characters.

## How it works

- **Empty Source** is a frei0r `F0R_PLUGIN_TYPE_SOURCE` plugin. MLT exposes
  every frei0r SOURCE as a producer (`frei0r.emptysrc`), and the Kdenlive
  generator wrapper (`xml/emptysrc.xml`) makes it appear under
  **Project → Generators**. Each frame is filled with either fully
  transparent pixels or the solid color.
- **Typing Text** is a frei0r `F0R_PLUGIN_TYPE_FILTER` plugin. MLT exposes
  it as a filter (`frei0r.typetext`) and the effect wrapper
  (`xml/typetext.xml`, `type="video"`) lists it in the Effects panel.
- Both plugins use `F0R_COLOR_MODEL_RGBA8888`. MLT treats RGBA as **straight
  (not premultiplied) alpha**, so Empty Source writes straight RGB values;
  compositing darkens correctly because MLT multiplies by alpha itself.
- Typing Text renders text with **pango** into a cached cairo ARGB32 image
  surface, then composites that surface over the input frame using cairo's
  **premultiplied** convention (`dest.rgb = tmp.rgb + dest.rgb*(255-a)/255`).
  The caret rectangle is clamped to the frame bounds so wrapped/long text can
  never draw outside the image.
- Animation works through the animated `Typing progress` parameter: Kdenlive
  interpolates it per frame (keyframes or the `%out` default), and the plugin
  shows `floor(progress * char_count)` UTF-8 characters plus the cursor.

## Limitations

- The alpha component of frei0r **color parameters is ignored** by MLT, so
  Empty Source has a separate **Opacity** parameter instead.
- Text rendering is **CPU-only** (cairo/pango); there is no GPU path.
- With MLT threads > 1 the filter still renders whole-frame per thread; the
  effect is stateless per frame apart from cached pango/cairo objects, so it
  remains correct but not faster with more threads.
- Parameter defaults for strings (Font, Text) are set by the Kdenlive XML
  wrapper; raw `melt` probes that do not load the wrapper must set property
  `"11"` (Text) explicitly or the effect draws nothing.
- The Typing Text effect is **silent** — frei0r filters cannot produce audio.
  Use the companion `tools/typing_sound.py` WAV generator instead (see
  [Typing sound (companion)](#typing-sound-companion)).

## Testing

```bash
bash tests/run_all.sh   # full harness: renders + pixel checks + XML checks
bash scripts/verify.sh  # build + melt registration + run_all + install/uninstall simulation
```

The harness renders test clips with `melt` and asserts exact pixels with
Python/Pillow, validates both XML wrappers against `tests/params.json`, and
runs the typing-sound tool's own test. Three artifacts are covered: Empty
Source, Typing Text and the Typing Sound companion tool; a successful run
ends with `ALL TESTS PASSED (3/3 artifacts)`. When probing the plugins
manually, point MLT at the build directory:

```bash
FREI0R_PATH="$PWD/build" melt -query producers   # must list frei0r.emptysrc
FREI0R_PATH="$PWD/build" melt -query filters     # must list frei0r.typetext
```

`scripts/verify.sh` additionally simulates install/uninstall into a
throwaway `HOME` (`tests/out/_verifyhome`) and checks that exactly 4 files
appear and then disappear.

## Troubleshooting

- **Generator/effect not listed in Kdenlive** — restart Kdenlive; check the
  install dirs exist and contain the files:
  `ls ~/.frei0r-1/lib/emptysrc.so ~/.frei0r-1/lib/typetext.so
  ~/.local/share/kdenlive/generators/emptysrc.xml
  ~/.local/share/kdenlive/effects/typetext.xml`
- **`melt -query` does not list them** — the plugins must be in
  `~/.frei0r-1/lib/` or you must export `FREI0R_PATH` to the directory with
  the `.so` files (see Testing above).
- **Install needs no root** — everything goes into `$HOME`; if you want a
  system-wide install, copy the `.so` files to `/usr/lib/frei0r-1/` and the
  XML wrappers to the Kdenlive share directories yourself.
- **Cursor drawn away from the text** — fixed in this round: the caret is now
  positioned right after the last visible character and clamped to the frame;
  `tests/check_typing_frames.py` asserts cursor/text overlap on rendered
  frames, so regressions fail the harness.
- **No typing sound from the effect** — expected: frei0r is video-only. Use
  `tools/typing_sound.py` to generate a companion WAV (see above).

## Project layout

```
src/emptysrc.c        Empty Source frei0r plugin (SOURCE)
src/typetext.c        Typing Text frei0r plugin (FILTER, cairo+pango)
src/frei0r_common.h   Shared frei0r helpers (clamp, pack, hash)
xml/emptysrc.xml      Kdenlive generator wrapper
xml/typetext.xml      Kdenlive effect wrapper
tests/                Render + pixel-assertion harness, XML checks
tools/typing_sound.py Typing-sound companion WAV generator (pure Python)
scripts/              install.sh / uninstall.sh / verify.sh
Makefile              Builds both .so into build/
```

## License

GPL-2.0-or-later — see [LICENSE](LICENSE).
