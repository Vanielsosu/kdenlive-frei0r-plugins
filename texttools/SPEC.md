# SPEC — Kdenlive frei0r Text Tools (Empty Source + Typing Text)

Authoritative contract for this repository. The orchestrating agent (Lead) wrote this file; **workers implement exactly this**, they do not invent APIs or explore MLT/Kdenlive internals (all needed facts are in §2 + `docs/reference/`). Target: two CPU-only frei0r plugins with Kdenlive XML wrappers, full test harness, install scripts, README.

Deliverables (all must exist and pass):

| # | Artifact | Kind | Tag | Role |
|---|----------|------|-----|------|
| 1 | **Empty Source** (`src/emptysrc.c` + `xml/emptysrc.xml`) | frei0r SOURCE → Kdenlive **generator** | `frei0r.emptysrc` | generates a separate source clip that is either fully transparent or a solid custom color |
| 2 | **Typing Text** (`src/typetext.c` + `xml/typetext.xml`) | frei0r FILTER → Kdenlive **video effect** | `frei0r.typetext` | animated typing text with 5 typing styles ("sound-simulation" motion), 5 blinking cursor styles, on-screen text drawn over the input video |

---

## 1. Repository layout

```
Makefile                      # provided, do not change
SPEC.md                       # this file
.gitignore  LICENSE
src/frei0r_common.h           # provided helpers, do not change
src/emptysrc.c                # plugin 1 (worker writes)
src/typetext.c                # plugin 2 (worker writes)
xml/emptysrc.xml              # generator wrapper (worker writes)
xml/typetext.xml              # effect wrapper (worker writes)
tests/params.json             # parameter manifest shared by test scripts
tests/make_assets.sh          # generates tests/assets/a.mp4 (testsrc2)
tests/render_test_source.sh   # renders 4 generator variants into tests/out/source/
tests/check_source_frames.py  # pixel assertions for variant frames
tests/render_test_typing.sh   # renders 6 filter variants into tests/out/typing/
tests/check_typing_frames.py  # pixel assertions for typing/cursor/style/blink
tests/test_xml.py             # validates both XML wrappers against params.json
tests/run_all.sh              # top-level runner (assets → build → renders → checks → xml)
scripts/install.sh            # user-local install (no root)
scripts/uninstall.sh          # removes exactly what install.sh installs
scripts/verify.sh             # build + melt registration + run_all + install simulation
README.md
docs/reference/*              # read-only reference material (previous pack, XML examples)
```

Build contract: `make` builds `build/emptysrc.so` and `build/typetext.so` via the provided Makefile (wildcard over `src/*.c`, flags include cairo/pango from pkg-config). Each plugin is one self-contained `.c` file. The file base name IS the MLT service name suffix: `build/emptysrc.so` → MLT service `frei0r.emptysrc`.

## 2. Known MLT/Kdenlive facts (do not explore; verified by Lead)

frei0r ABI (full header: `docs/reference/frei0r.h`):
- plugin type constants: `F0R_PLUGIN_TYPE_SOURCE=1`, `F0R_PLUGIN_TYPE_FILTER=0`; color model `F0R_COLOR_MODEL_RGBA8888=1`.
- required exported symbols for both plugins: `f0r_init`, `f0r_deinit`, `f0r_get_plugin_info`, `f0r_get_param_info`, `f0r_construct`, `f0r_destruct`, `f0r_set_param_value`, `f0r_get_param_value`, and `f0r_update` (SOURCE/FILTER). `f0r_update2` is NOT needed (no MIXER).
- frame format: RGBA 8-bit straight (`RGBA8888`); `in`/`out` buffers are `uint32_t*`, `width*height` pixels, laid out top line first; alpha in the high byte when packed as `0xAARRGGBB` (use `fr_unpack`/`fr_pack` from `src/frei0r_common.h`).
- version macros in the system header: `FREI0R_MAJOR_VERSION` / `FREI0R_MINOR_VERSION` (not `F0R_VERSION_MAJOR`).

MLT runtime (`src/modules/frei0r/`):
- SOURCE plugin → MLT **producer**: MLT allocates the RGBA frame and calls `f0r_update(inst, time, NULL, dest)`. `time` = frame position / profile fps (seconds). `f0r_construct(width, height)` receives the frame size.
- FILTER plugin → MLT **filter**: `f0r_update(inst, time, src, dest)`; `src` and `dest` are full-frame RGBA buffers; `time` = ABSOLUTE frame position / fps.
- Default Kdenlive sets no `threads` property on the service, so MLT calls the plugin once per frame with the WHOLE frame (slice_count = 1) and one instance per thread; per-instance state is safe (default case).
- Parameter propagation each frame, for parameter index i (0-based): MLT looks up property named `"i"` (e.g. `"0"`, `"1"`, …), then falls back to the parameter's `pinfo->name`; doubles via `mlt_properties_anim_get_double(prop, name, position, length)` (so Kdenlive animated keyframes reach the plugin as time-varying doubles), colors via `mlt_properties_anim_get_color` → frei0r `f0r_param_color` receives **r,g,b normalized 0..1 and alpha is ignored**, strings via `mlt_properties_anim_get` → `f0r_param_string`.
- Consequence: **name every XML wrapper parameter with the frei0r parameter INDEX as its `name` attribute** (`"0"`, `"1"`, ...) so MLT maps values to `f0r_set_param_value(inst, &val, i)` reliably.

Kdenlive XML wrappers (verified against Kdenlive 26.08.3 source + installed data; examples in `docs/reference/`):
- **generator** XML (data dir `generators/`, user dir `~/.local/share/kdenlive/generators/`): root `<!DOCTYPE kpartgui><generator tag="frei0r.emptysrc" id="frei0r.emptysrc" updateonduration="1">` with `<name>`, `<description>`, `<author>`, then parameters. The `tag` must be an MLT producer that exists at Kdenlive startup; user-dir XMLs are scanned. Parameter types usable in generator XML: `list` (with `paramlist` and `paramlistdisplay`), `constant`, `bool`, `switch`, `color`, `animated`, etc. The dialog creates the MLT producer, shows a preview thumbnail and (with `updateonduration="1"`) a duration widget; accepting adds the clip to the bin ("Add").
- **effect** XML (data dir `effects/`, user dir `~/.local/share/kdenlive/effects/`): file root `<group xmlns="https://www.kdenlive.org">` containing one or more `<effect tag="frei0r.typetext" id="frei0r.typetext" type="video">` blocks, each with `<name>`, `<description>`, `<author>`, `<parameter …><name>Label</name></parameter>`. Parameter types: `animated` (keyframes; `default="0=0;%out=1"` auto-animates across the clip on the timeline — `%out` is replaced by the item's last frame), `constant`/`double` (values are stored as-is; `factor` only scales the UI), `list` (`paramlist` numeric values, `paramlistdisplay` labels), `color` (MLT color string `0xRRGGBBAA`; the UI writes it directly), `fontfamily` (writes the font family string), `keywords` (free multi-line text editor; the ONLY free-text parameter type — there is no `string` type).
- Animated double XML example: `<parameter type="animated" name="0" min="0" max="1000" factor="1000" default="0=0;%out=1"><name>Typing progress</name></parameter>`.
- Constant double XML example: `<parameter type="constant" name="4" min="0" max="1" default="0.5" decimals="2"><name>Font size</name></parameter>`.
- List XML example: `<parameter type="list" name="1" default="0" paramlist="0;1;2;3;4" paramlistdisplay="Clean;Typewriter;Terminal;Handwriting;Comic"><name>Typing style</name></parameter>`.
- Color XML example: `<parameter type="color" name="5" default="0xfff0c0ff"><name>Text color</name></parameter>`.
- Font XML example: `<parameter type="fontfamily" name="10" default="DejaVu Sans"><name>Font</name></parameter>`.
- Text XML example: `<parameter type="keywords" name="11" default="Hello world"><name>Text</name></parameter>`.

Host facts:
- gcc 16.2.1, make, pkg-config; cairo 1.18.6, pango 1.58.3, pangocairo 1.58.3 dev headers installed (already wired into the Makefile); ffmpeg 9.1 / ffprobe; melt 7.42.0; python3 + Pillow.
- Test renders must run with `FREI0R_PATH="$PWD/build"` when no system plugin is needed (avoids installing during tests). When a project needs a SYSTEM frei0r plugin too (e.g. `frei0r.cairoblend` compositing), use the COLON-separated form `FREI0R_PATH="$PWD/build:/usr/lib/frei0r-1"` — MLT tokenizes FREI0R_PATH on `:`.
- MLT compositing for probes: use `frei0r.cairoblend` transition with `a_track=0` (background/lower) and `b_track=1` (foreground/top). Do NOT use `frei0r.alphaover` for these probes: it composites A over B (background over foreground) and silently flips the expected result. Verified on host.
- MLT resolves `<property name="resource">` RELATIVE to the current working directory — always write ABSOLUTE asset paths into generated `.mlt` files.
- Use `-fps_mode passthrough` (ffmpeg 9.1 removed `-vsync`) when extracting exact frames, and `timeout 120 melt … -consumer avformat:out.mp4 vcodec=mpeg4 qscale=2 real_time=-1`.
- Do NOT use the `av:test` consumer (it hangs in this environment). Do NOT redirect to `/dev/null` (sandbox guard). The `write` tool can truncate very large content — after writing a big XML, verify the tail line.

## 3. Plugin 1 — Empty Source (`frei0r.emptysrc`, MLT SOURCE → Kdenlive generator)

Purpose: a separate, empty (transparent) or custom-solid-color source clip that can be added to a project and composited over/under other clips.

frei0r plugin info: `name = "emptysrc"` (string inside struct; MLT service name comes from the .so file name `emptysrc.so`), `author = "Kdenlive frei0r text tools"`, `plugin_type = F0R_PLUGIN_TYPE_SOURCE`, `color_model = F0R_COLOR_MODEL_RGBA8888`, `frei0r_version = FREI0R_VERSION` (from header), `major_version = 1`, `minor_version = 0`, `num_params = 3`, `explanation = "Generates a transparent or solid-color source clip."`.

Parameters (indices must match the XML):
| index | name | frei0r type | default | meaning |
|---|---|---|---|---|
| 0 | `mode` | `F0R_PARAM_DOUBLE` | 0.0 | 0.0 = fully transparent, 1.0 = solid color (threshold 0.5) |
| 1 | `color` | `F0R_PARAM_COLOR` | {0,0,0,1} | custom fill color (alpha component ignored by MLT; use opacity below) |
| 2 | `opacity` | `F0R_PARAM_DOUBLE` | 1.0 | 0..1 alpha multiplier for the solid mode |

Update algorithm (per frame): `uint32_t *out = (uint32_t*)outframe;`
- if `mode < 0.5`: fill the whole frame with `fr_pack(0,0,0,0)` (fully transparent black).
- else: `a = clamp(opacity,0,1)`; `r = (uint8_t)(fr_clampf(color.r,0,1)*255 + 0.5)` and likewise g,b (STRAIGHT/not premultiplied RGB — MLT treats RGBA as straight alpha and multiplies by alpha itself when compositing; a premultiplied color gets darkened twice, verified with a host probe); fill every pixel with `fr_pack(r,g,b,(uint8_t)(a*255+0.5))`.
- construct/destruct: no buffers needed (stateless); store nothing. `f0r_update` must be fast (fill only).

`xml/emptysrc.xml` — Kdenlive generator wrapper, exact content:

```xml
<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE kpartgui>
<generator tag="frei0r.emptysrc" id="frei0r.emptysrc" updateonduration="1">
  <name>Empty Source</name>
  <description>Generates a transparent or solid-color source clip for compositing.</description>
  <author>Kdenlive frei0r text tools</author>
  <parameter type="list" name="0" default="0" paramlist="0;1" paramlistdisplay="Transparent;Custom color">
    <name>Mode</name>
  </parameter>
  <parameter type="color" name="1" default="0x3388ccff">
    <name>Color</name>
  </parameter>
  <parameter type="constant" name="2" min="0" max="1" default="1.0" decimals="2">
    <name>Opacity</name>
  </parameter>
</generator>
```

Verification (host) for the generator: a `.mlt` project with a blue `color` background on track 0 and the generator producer on track 1 connected by a `frei0r.cairoblend` composite transition (in=0 out=35, a_track=0 b_track=1); transparent mode frames must be pure blue, solid mode frames must be exactly the custom color (allow ±8), half-opacity mode must be a straight red/blue 50% mix ≈(127,0,127). Verified on host: transparent→(0,0,254), solid red→(254,0,0), custom #3388cc→(51,135,203), half→(64,0,126) with the premultiplied version (now fixed to straight). In the real Kdenlive UI the generator appears under Project → Generators ("Empty Source"), and on the timeline above a lower clip it shows transparency.

## 4. Plugin 2 — Typing Text (`frei0r.typetext`, MLT FILTER → Kdenlive effect)

Purpose: overlay animated "typing" text on the clip, with selectable typing styles (visual keystroke animation / simulated typing sound feel), cursor styles and blinking cursors. Rendering must use **cairo + pango** (`pkg-config` flags already in the Makefile): `<pango/pangocairo.h>`.

frei0r plugin info: `name = "typetext"`, `author = "Kdenlive frei0r text tools"`, `plugin_type = F0R_PLUGIN_TYPE_FILTER`, `color_model = F0R_COLOR_MODEL_RGBA8888`, `num_params = 12`, `frei0r_version = FREI0R_VERSION`, `major_version = 1`, `minor_version = 0`, `explanation = "Animated typing text with style presets, cursor styles and blinking cursors."`.

Parameters (indices MUST match; all names are numeric strings in the XML wrapper):
| index | XML name | frei0r type | default | meaning |
|---|---|---|---|---|
| 0 | `"0"` | DOUBLE (animated) | 0.0 | typing progress 0..1: fraction of `text` characters shown |
| 1 | `"1"` | DOUBLE (list) | 0.0 | typing style preset 0..4 (Clean, Typewriter, Terminal, Handwriting, Comic) |
| 2 | `"2"` | DOUBLE (list) | 1.0 | cursor style 0..4 (None, Block, Bar, Underscore, Hollow block) |
| 3 | `"3"` | DOUBLE (list) | 1.0 | blink mode 0..2 (Steady, Blink 1 Hz, Fast blink 2 Hz) |
| 4 | `"4"` | DOUBLE | 0.5 | font size 0..1 (pixel size = 12 + round(140*value)) |
| 5 | `"5"` | COLOR | 0xfff0c0ff | text color (alpha ignored) |
| 6 | `"6"` | COLOR | 0x000000ff | background box color (used when bg opacity > 0) |
| 7 | `"7"` | DOUBLE | 0.0 | background box opacity 0..1 |
| 8 | `"8"` | DOUBLE | 0.08 | x position 0..1 (left edge at x*(width-text_width)) |
| 9 | `"9"` | DOUBLE | 0.42 | y position 0..1 (top edge at y*(height-text_height)) |
| 10 | `"10"` | STRING (fontfamily) | "DejaVu Sans" | font family; empty string = use style preset font |
| 11 | `"11"` | STRING (keywords) | (see XML) | the text to type (multi-line allowed) |

Update algorithm (`src`, `dest` both `const uint32_t*`/`uint32_t*`, width W, height H, time T seconds):
1. Copy the input frame to `dest` (`memcpy(dest, src, W*H*4)`) so the video shows through.
2. Style presets (applied on top of the user font when param 10 is empty):
   - 0 Clean: family "DejaVu Sans", weight normal, no bg box by default.
   - 1 Typewriter: family "DejaVu Serif", slight letter-spacing (+1 px), last-character highlight shimmer.
   - 2 Terminal: family "DejaVu Sans Mono", default background box (use param 7 value; if 0 use 0.35 internally? NO — keep strictly param 7, but the preset also draws a dark box with alpha = max(param7, 0.35) and color param 6), scanline overlay: every 4th text-row darkened by 12%.
   - 3 Handwriting: family "URW Chancery L" (fallback "DejaVu Serif"), italic, letter-spacing +2 px, rotated -2 degrees around the text origin.
   - 4 Comic: family "DejaVu Sans", weight bold, letter-spacing +1 px, per-character vertical jitter of ±2 px based on `fr_hash01(char_index, 7, 12345)`.
3. Determine visible text: `n = (int)floor(clamp(progress,0,1) * char_count + 0.5)`; take the first `n` UTF-8 characters of param 11 (walk with `g_utf8_next_char`; never split multibyte sequences). If `text` is empty, draw nothing but still draw the cursor.
4. Create/refresh a cached cairo `cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H)` in the instance state; each frame `cairo_set_operator(surface_ctx, CAIRO_OPERATOR_SOURCE)` + `cairo_paint_with_alpha(0)` or clear via `memset` of the surface data (`cairo_image_surface_get_data`) then `cairo_surface_mark_dirty`.
5. Build a pango layout on that surface: `pango_layout_set_font_description` (family, absolute size in px, weight/italic per style), `pango_layout_set_width(layout, (int)(W*0.86)*PANGO_SCALE)`, `pango_layout_set_wrap(PANGO_WRAP_WORD_CHAR)`, `pango_layout_set_text(layout, visible_text, -1)`. The layout is cached per instance and recreated only when any of (visible_text, W, H, style, size, font, color) changed.
6. Compute layout pixel extents via `pango_layout_get_pixel_extents`; origin `ox = clamp(x,0,1) * max(0, W - text_width)`, `oy = clamp(y,0,1) * max(0, H - text_height)`. Background box (if alpha = max(bg_opacity, preset_min) > 0.01): rounded rect (radius 6) of layout extents inflated by 6 px, filled with param 6 color and that alpha.
7. Draw text: `cairo_move_to(cr, ox, oy)`; if style 4 apply per-character jitter by drawing each char manually? KISS: for style 4 use layout with `pango_layout_set_spacing` and after drawing, no per-char split (keep it simple); style 3 rotate via `cairo_rotate(cr, -2*M_PI/180)` about the origin then translate back. Draw with `pango_cairo_show_layout`. Then if style 1 and `n>0`: highlight the last character cell with a subtle rect (alpha 0.18 * (1 - frac)) where `frac = progress*char_count - floor(progress*char_count)` (the typing "pulse" that simulates keystroke feedback).
8. Cursor: compute caret x,y from the layout line (IMPORTANT: clamp the drawn cursor rectangle to the frame bounds — long/wrapped text can put the caret outside the surface; never draw outside 0..W-1 / 0..H-1): `pango_layout_get_line(layout, 0)`, `pango_layout_line_get_pixel_extents`, or use `pango_layout_get_cursor_pos(layout, byte_index_of_visible_text_end, &strong_pos, &weak_pos)` — use the strong position (Pango units /PANGO_SCALE). Cursor metrics: height = font_px*1.25, top = caret_y - font_px*1.0, width per style: Block = font_px*0.55 filled rect; Bar = max(2,font_px*0.08) wide rect full height; Underscore = full advance width, height max(3,font_px*0.08) at bottom; Hollow block = 2 px outline rect; None = nothing. Blink: mode 0 → always visible; mode 1 → visible when `fmod(T,1.0) < 0.5`; mode 2 → visible when `fmod(T,0.5) < 0.25`. Draw cursor in text color at 0.95 alpha.
9. Composite the ARGB32 (PREMULTIPLIED) surface over `dest`: for each pixel, `a = tmp.a; dest.rgb = tmp.rgb + dest.rgb*(255-a)/255` (keep dest alpha from input); clamp. Fast path: only iterate rows/cols within the drawn bounding box (union of layout extents + cursor), or simply all pixels (320x240/1080p per-frame acceptable for tests; still skip pixels where `tmp` word == 0 quickly for speed).
10. `f0r_construct(w,h)`: allocate state (`malloc`) with no large buffers; cache cairo surface created lazily on first update. `f0r_destruct`: destroy surface/cairo objects and free state. `f0r_set_param_value`: copy values into state (defensive for colors/strings: strings must be duplicated; `f0r_get_param_value` returns them).

`xml/typetext.xml` — Kdenlive effect wrapper, exact content:

```xml
<?xml version="1.0" encoding="utf-8"?>
<group xmlns="https://www.kdenlive.org">
  <effect tag="frei0r.typetext" id="frei0r.typetext" type="video">
    <name>Typing Text</name>
    <description>Animated typing text with 5 typing styles, 5 cursor styles and 3 blinking modes.</description>
    <author>Kdenlive frei0r text tools</author>
    <parameter type="animated" name="0" min="0" max="1000" factor="1000" default="0=0;%out=1">
      <name>Typing progress</name>
    </parameter>
    <parameter type="list" name="1" default="0" paramlist="0;1;2;3;4" paramlistdisplay="Clean;Typewriter;Terminal;Handwriting;Comic">
      <name>Typing style</name>
    </parameter>
    <parameter type="list" name="2" default="1" paramlist="0;1;2;3;4" paramlistdisplay="None;Block;Bar;Underscore;Hollow block">
      <name>Cursor style</name>
    </parameter>
    <parameter type="list" name="3" default="1" paramlist="0;1;2" paramlistdisplay="Steady;Blink (1 Hz);Fast blink (2 Hz)">
      <name>Cursor blink</name>
    </parameter>
    <parameter type="constant" name="4" min="0" max="1" default="0.5" decimals="2">
      <name>Font size</name>
    </parameter>
    <parameter type="color" name="5" default="0xfff0c0ff">
      <name>Text color</name>
    </parameter>
    <parameter type="color" name="6" default="0x000000ff">
      <name>Background color</name>
    </parameter>
    <parameter type="constant" name="7" min="0" max="1" default="0.0" decimals="2">
      <name>Background opacity</name>
    </parameter>
    <parameter type="constant" name="8" min="0" max="1" default="0.08" decimals="2">
      <name>X position</name>
    </parameter>
    <parameter type="constant" name="9" min="0" max="1" default="0.42" decimals="2">
      <name>Y position</name>
    </parameter>
    <parameter type="fontfamily" name="10" default="DejaVu Sans">
      <name>Font</name>
    </parameter>
    <parameter type="keywords" name="11" default="Hello! I am typing this text live, one character at a time.&#10;The red cursor is blinking while I talk.">
      <name>Text</name>
    </parameter>
  </effect>
</group>
```

## 5. Tests (must all pass on the host)

`tests/params.json` — manifest consumed by `test_xml.py` and render scripts:
```json
{
  "emptysrc": {"tag": "frei0r.emptysrc", "kind": "generator", "xml": "xml/emptysrc.xml",
    "params": [{"index": 0, "name": "0", "type": "list", "default": "0"},
               {"index": 1, "name": "1", "type": "color", "default": "0x3388ccff"},
               {"index": 2, "name": "2", "type": "constant", "default": 1.0}]},
  "typetext": {"tag": "frei0r.typetext", "kind": "effect", "xml": "xml/typetext.xml",
    "params": [ ... 12 entries index/name/type/default as in §4 ... ]}
}
```
(Exact JSON is written by the worker; keys must match §3/§4 and the XML.)

`tests/make_assets.sh`: create `tests/assets/a.mp4` with `ffmpeg -f lavfi -i testsrc2=size=320x240:rate=24:duration=1.5` (libx264 yuv420p), skip if it exists; print `make_assets: OK`.

`tests/render_test_source.sh` (generator variants, all 36 frames, 320x240@24):
- Build one `.mlt` per variant in `tests/out/source/`: background `color` producer blue on track 0, generator producer `mlt_service=frei0r.emptysrc` on track 1, composite transition `frei0r.cairoblend` in=0 out=35 a_track=0 b_track=1 (NOT frei0r.alphaover — alphaover composites A over B and silently flips the result; verified on host); generator properties per variant:
  - `transparent`: 0=0.0
  - `solid`: 0=1.0, 1=0xff0000ff (red), 2=1.0
  - `custom`: 0=1.0, 1=0x3388ccff, 2=1.0
  - `half`: 0=1.0, 1=0xff0000ff, 2=0.5
- render with `FREI0R_PATH="$ROOT/build:/usr/lib/frei0r-1" timeout 120 melt … (colon-separated: cairoblend is a system frei0r plugin) -consumer avformat:… vcodec=mpeg4 qscale=2 real_time=-1`; extract frames 0,18,35 as `tests/out/source/<variant>_<n>.png` (`-fps_mode passthrough`); print `PASS source render`.

`tests/check_source_frames.py` (Pillow): mean RGB of each variant frame; assertions (±10 where "exact"):
- `transparent_*` ≈ (0,0,255) pure blue (background visible; ±10).
- `solid_*` ≈ (255,0,0) (±10).
- `custom_*` ≈ (51,136,204) i.e. #3388cc (±10).
- `half_*`: R in [100,155], G ≤ 12, B in [100,155] (straight red over blue at 50% ≈(127,0,127)); also transparent ≠ solid and solid ≠ custom (mean diff ≥ 40).
- print `OK: empty source frames validated`.

`tests/render_test_typing.sh` (filter variants on `tests/assets/a.mp4`, 320x240@24, 36 frames):
Write MLT files `tests/out/typing/<name>.mlt` with producer avformat (ABSOLUTE `$ROOT/tests/assets/a.mp4`), playlist, tractor with `<filter mlt_service="frei0r.typetext" in="0" out="35" track="0">` and numeric properties (0 progress curve; 1..11 statics). Variants:
- `ramp`: 0="0=0;35=1", defaults (style 0, cursor 1, blink 1, size .5, fg 0xfff0c0ff, bg 0, x .08, y .42, font "", text "Hello, world! Testing the typing effect.")
- `full`: 0=1.0 (constant 1), same defaults
- `style2`: 0=1.0, 1=2.0
- `style4`: 0=1.0, 1=4.0
- `cursor0`: 0=1.0, 2=0.0
- `blink`: 0=1.0, 3=1.0
Every variant ALSO sets these properties explicitly (do NOT rely on plugin built-in defaults in raw MLT; the plugin text default is empty): `2=1.0` (cursor block), `3=0.0`, `4=0.5`, `5=0xfff0c0ff`, `7=0.0`, `8=0.08`, `9=0.42`, `10=` (empty font), `11=Hello, typing test!` — variant-specific keys override these.
Additionally render one `plain` project: byte-identical producer/playlist/tractor but WITHOUT the filter; extract `tests/out/typing/plain_6.png`, `plain_18.png`, `plain_30.png` as reference frames.
Render each; extract frames 0,6,12,18,24,30,35 as `tests/out/typing/<name>_<n>.png`. Print `PASS typing render`.

`tests/check_typing_frames.py` (Pillow):
- Text coverage metric `cov(img)` = number of pixels whose max channel abs difference vs the matching `plain_<n>.png` reference is > 40 (pixels drawn by the filter; robust against any background).
- typing growth: `cov(ramp_6) < 0.6 * cov(ramp_30)` and `cov(ramp_30) > 300`; `cov(ramp_0) < cov(ramp_12)`.
- full text: `cov(full_18) > 500`; all frames 320x240.
- style variety: `d(full_18, style2_18) >= 3.0` and `d(full_18, style4_18) >= 3.0` (d = mean abs RGB diff).
- cursor variants: `d(cursor0_18, full_18) >= 1.0` (cursor removed changes pixels); `d(full_18, cursor0_18) > 0`.
- blink: `d(blink_6, blink_18) >= 0.2` (frame 6 T=0.25 s → 1 Hz blink cursor VISIBLE; frame 18 T=0.75 s → HIDDEN) OR number of pixels differing from `plain` inside the top-left 40% region > 20.
- print `OK: typing frames validated`.

`tests/test_xml.py`: parse `tests/params.json`; validate `xml/emptysrc.xml` (root generator, tag/id == frei0r.emptysrc, updateonduration present, name/description/author non-empty, 3 params with matching names/types/defaults; model item 0 param list default "0"; color default "0x3388ccff"; constant default 1.0) and `xml/typetext.xml` (root group with namespace; exactly one `effect` child tag/id == frei0r.typetext, type video; 12 params in index order, names equal to params.json names, types match; animated param 0 min0 max1000 factor1000 default contains "0=0" and "%out=1"; list params paramlist values match defaults; keywords/ fontfamily present; defaults of doubles match ±1e-6). print `OK: 2 XML wrappers validated`.

`tests/run_all.sh`: `set -u -o pipefail`; run make_assets, make, render_test_source, check_source_frames, render_test_typing, check_typing_frames, test_xml; print `Empty Source generator: PASS`, `Typing Text effect: PASS`, `ALL TESTS PASSED (2/2 artifacts)`; exit 1 with `FAIL: …` on any failure.

## 6. Scripts

- `scripts/install.sh`: builds if `build/*.so` missing; copies `build/emptysrc.so`, `build/typetext.so` → `$HOME/.frei0r-1/lib/`; `xml/emptysrc.xml` → `$HOME/.local/share/kdenlive/generators/`; `xml/typetext.xml` → `$HOME/.local/share/kdenlive/effects/`; prints counts and the note "restart Kdenlive; Empty Source appears in Project → Generators, Typing Text in the Effects panel"; exit 1 with a clear message on missing files.
- `scripts/uninstall.sh`: removes exactly those 4 installed files if present; keeps directories; prints removed count; exit 0.
- `scripts/verify.sh`: `make`; `FREI0R_PATH="$PWD/build" melt -query producers | grep -c frei0r.emptysrc` = 1; `… melt -query filters | grep -c frei0r.typetext` = 1; `bash tests/run_all.sh`; install/uninstall simulation in `tests/out/_verifyhome` via `HOME="$PWD/tests/out/_verifyhome" bash scripts/install.sh` then `… uninstall.sh`, checking 2 .so + 1 generator XML + 1 effect XML installed and 0 remaining; print `VERIFY OK` at the end; exit 1 on any failure.

## 7. README.md

~150-200 lines: title "Kdenlive frei0r Text Tools: Empty Source + Typing Text"; features table (Empty Source | generator | mode/color/opacity; Typing Text | effect | 12 params); requirements (Linux, Kdenlive >= 23.x, MLT 7, gcc, make, cairo/pango dev); build/install/uninstall/verify commands; usage in Kdenlive (Project → Generators → Empty Source; Effects → Typing Text; animate Typing progress with keyframes); parameter tables both artifacts with ranges/defaults; how it works (frei0r SOURCE/FILTER, RGBA8888, pango/cairo text, cairo premultiplied compositing, animation via animated `progress`) and limitations (frei0r color param alpha is ignored — Empty Source opacity is a separate parameter; text effect renders on CPU; with MLT threads>1 the filter still renders whole-frame); testing; troubleshooting (generator/effect not listed → check `melt -query` and the install dirs; render with `FREI0R_PATH`); project layout; MIT license note.

## 8. Acceptance checklist

1. `make` exits 0, zero warnings, produces both `.so`.
2. `FREI0R_PATH="$PWD/build" melt -query producers | grep -c frei0r.emptysrc` == 1; same for filters/typetext.
3. `bash tests/run_all.sh` → all checks pass, final `ALL TESTS PASSED (2/2 artifacts)`.
4. `bash scripts/verify.sh` → `VERIFY OK`.
5. XML wrappers load in Kdenlive: Empty Source listed under Project → Generators; Typing Text under Effects (verified by Lead in headless Kdenlive).
6. No compiler warnings; no TODO/FIXME markers; scripts executable (755), XML/README 644.
7. Final report from worker: file list + line counts, exact PASS/OK lines, deviations with reasons.
