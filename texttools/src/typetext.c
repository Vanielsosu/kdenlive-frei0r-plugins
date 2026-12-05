/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* typetext.c - Animated "typing text" overlay.
 *
 * frei0r FILTER plugin: overlays animated typing text on the clip using
 * cairo + pango (ARGB32 premultiplied surface cached per instance).
 * 14 parameters: progress, typing style preset, cursor style, blink mode,
 * font size, text color, background color, background opacity, x/y position,
 * font family, the text itself and horizontal/vertical alignment.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <frei0r.h>
#include <pango/pangocairo.h>
#include "frei0r_common.h"

#define NUM_PARAMS 14

typedef struct {
    int w, h;

    /* parameters */
    double progress;        /* 0 */
    double style;           /* 1: 0..4 */
    double cursor_style;    /* 2: 0..4 */
    double blink;           /* 3: 0..2 */
    double align_h;         /* 12: 0..2 */
    double align_v;         /* 13: 0..2 */
    double fontsize;        /* 4: 0..1 */
    f0r_param_color_t text_color;   /* 5 */
    f0r_param_color_t bg_color;     /* 6 */
    double bg_opacity;      /* 7 */
    double xpos;            /* 8 */
    double ypos;            /* 9 */
    char *fontfamily;       /* 10 (owned) */
    char *text;             /* 11 (owned) */

    /* cached rendering state */
    cairo_surface_t *surface;
    cairo_t *cr;
    PangoLayout *layout;
    char *visible;          /* owned: currently displayed prefix of text */
    int cache_w, cache_h;
    int cache_style;
    int cache_size_px;
    int cache_valid;
    char cache_font[256];
} inst_t;

static const char *param_names[NUM_PARAMS] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11",
    "12", "13"
};

static const char *param_expl[NUM_PARAMS] = {
    "Typing progress 0..1 (fraction of characters shown)",
    "Typing style preset: 0 Clean, 1 Typewriter, 2 Terminal, 3 Handwriting, 4 Comic",
    "Cursor style: 0 None, 1 Block, 2 Bar, 3 Underscore, 4 Hollow block",
    "Cursor blink mode: 0 Steady, 1 Blink 1 Hz, 2 Fast blink 2 Hz",
    "Font size 0..1 (pixel size = 12 + round(140*value))",
    "Text color (alpha ignored)",
    "Background box color",
    "Background box opacity 0..1",
    "X position 0..1",
    "Y position 0..1",
    "Font family (empty = style preset font)",
    "The text to type (multi-line allowed)",
    "Horizontal alignment: 0 Left, 1 Center, 2 Right",
    "Vertical alignment: 0 Top, 1 Middle, 2 Bottom"
};

static f0r_plugin_info_t typetext_info = {
    "typetext",
    "Kdenlive frei0r text tools",
    F0R_PLUGIN_TYPE_FILTER,
    F0R_COLOR_MODEL_RGBA8888,
    FREI0R_MAJOR_VERSION,
    1, /* major_version */
    1, /* minor_version */
    NUM_PARAMS,
    "Animated typing text with style presets, cursor styles and blinking cursors."
};

FREI0R_PUBLIC int f0r_init(void)
{
    return 1;
}

FREI0R_PUBLIC void f0r_deinit(void)
{
}

FREI0R_PUBLIC void f0r_get_plugin_info(f0r_plugin_info_t *info)
{
    if (info != NULL) {
        *info = typetext_info;
    }
}

FREI0R_PUBLIC void f0r_get_param_info(f0r_param_info_t *info, int param_index)
{
    if (info == NULL || param_index < 0 || param_index >= NUM_PARAMS) {
        return;
    }
    info->name = param_names[param_index];
    info->explanation = param_expl[param_index];
    switch (param_index) {
    case 5:
    case 6:
        info->type = F0R_PARAM_COLOR;
        break;
    case 10:
    case 11:
        info->type = F0R_PARAM_STRING;
        break;
    case 12:
        info->type = F0R_PARAM_DOUBLE;
        info->name = "align_h";
        break;
    case 13:
        info->type = F0R_PARAM_DOUBLE;
        info->name = "align_v";
        break;
    default:
        info->type = F0R_PARAM_DOUBLE;
        break;
    }
}

FREI0R_PUBLIC f0r_instance_t f0r_construct(unsigned int width, unsigned int height)
{
    inst_t *inst = (inst_t *)calloc(1, sizeof(inst_t));
    if (!inst) return NULL;
    inst->w = (int)width;
    inst->h = (int)height;
    inst->progress = 0.0;
    inst->style = 0.0;
    inst->cursor_style = 1.0;
    inst->blink = 1.0;
    inst->fontsize = 0.5;
    inst->text_color.r = 1.0; inst->text_color.g = 0.941; inst->text_color.b = 0.749;
    inst->bg_color.r = 0.0; inst->bg_color.g = 0.0; inst->bg_color.b = 0.0;
    inst->bg_opacity = 0.0;
    inst->xpos = 0.08;
    inst->ypos = 0.42;
    inst->align_h = 0.0;
    inst->align_v = 0.0;
    inst->fontfamily = strdup("DejaVu Sans");
    inst->text = strdup("");
    inst->visible = strdup("");
    inst->cache_valid = 0;
    return inst;
}

FREI0R_PUBLIC void f0r_destruct(f0r_instance_t instance)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst) return;
    if (inst->layout) g_object_unref(inst->layout);
    if (inst->cr) cairo_destroy(inst->cr);
    if (inst->surface) cairo_surface_destroy(inst->surface);
    free(inst->fontfamily);
    free(inst->text);
    free(inst->visible);
    free(inst);
}

FREI0R_PUBLIC void f0r_set_param_value(f0r_instance_t instance,
                                       f0r_param_t param, int param_index)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst || !param || param_index < 0 || param_index >= NUM_PARAMS) {
        return;
    }
    switch (param_index) {
    case 0:  inst->progress = *(const double *)param; break;
    case 1:  inst->style = *(const double *)param; break;
    case 2:  inst->cursor_style = *(const double *)param; break;
    case 3:  inst->blink = *(const double *)param; break;
    case 4:  inst->fontsize = *(const double *)param; break;
    case 5:  inst->text_color = *(const f0r_param_color_t *)param; break;
    case 6:  inst->bg_color = *(const f0r_param_color_t *)param; break;
    case 7:  inst->bg_opacity = *(const double *)param; break;
    case 8:  inst->xpos = *(const double *)param; break;
    case 9:  inst->ypos = *(const double *)param; break;
    case 10: {
        const char *src = *(const char *const *)param;
        char *s = src ? strdup(src) : strdup("");
        if (s) { free(inst->fontfamily); inst->fontfamily = s; }
        break;
    }
    case 11: {
        const char *src = *(const char *const *)param;
        char *s = src ? strdup(src) : strdup("");
        if (s) { free(inst->text); inst->text = s; }
        break;
    }
    case 12:  inst->align_h = *(const double *)param; break;
    case 13:  inst->align_v = *(const double *)param; break;
    default:
        break;
    }
}

FREI0R_PUBLIC void f0r_get_param_value(f0r_instance_t instance,
                                       f0r_param_t param, int param_index)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst || !param || param_index < 0 || param_index >= NUM_PARAMS) {
        return;
    }
    switch (param_index) {
    case 0:  *(double *)param = inst->progress; break;
    case 1:  *(double *)param = inst->style; break;
    case 2:  *(double *)param = inst->cursor_style; break;
    case 3:  *(double *)param = inst->blink; break;
    case 4:  *(double *)param = inst->fontsize; break;
    case 5:  *(f0r_param_color_t *)param = inst->text_color; break;
    case 6:  *(f0r_param_color_t *)param = inst->bg_color; break;
    case 7:  *(double *)param = inst->bg_opacity; break;
    case 8:  *(double *)param = inst->xpos; break;
    case 9:  *(double *)param = inst->ypos; break;
    case 10: *(const char **)param = inst->fontfamily; break;
    case 11: *(const char **)param = inst->text; break;
    case 12: *(double *)param = inst->align_h; break;
    case 13: *(double *)param = inst->align_v; break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Rendering helpers                                                   */
/* ------------------------------------------------------------------ */

static int clampi(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Take the first n UTF-8 characters of src into a fresh NUL-terminated copy. */
static char *utf8_prefix(const char *src, int n)
{
    const char *p = src;
    int i;
    size_t len;
    if (!src || n <= 0) return strdup("");
    len = strlen(src);
    for (i = 0; i < n; i++) {
        const char *next;
        /* stop at the terminator: g_utf8_next_char may advance past NUL */
        if ((size_t)(p - src) >= len) break;
        next = g_utf8_next_char(p);
        if (next <= p) break; /* defensive */
        p = next;
    }
    /* p points to the end of the first n characters (start of n+1-th).
     * Copy src[0 .. p-src) which is exactly the first n characters. */
    return strndup(src, (size_t)(p - src));
}

static void rounded_rect(cairo_t *cr, double x, double y, double w, double h,
                         double r)
{
    if (r > w / 2.0) r = w / 2.0;
    if (r > h / 2.0) r = h / 2.0;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2.0, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI / 2.0);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2.0, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3.0 * M_PI / 2.0);
    cairo_close_path(cr);
}

static void clear_surface(inst_t *inst)
{
    if (!inst->surface) return;
    unsigned char *data = cairo_image_surface_get_data(inst->surface);
    int stride = cairo_image_surface_get_stride(inst->surface);
    int h = inst->h;
    int y;
    if (!data) return;
    for (y = 0; y < h; y++) {
        memset(data + (size_t)y * (size_t)stride, 0, (size_t)stride);
    }
    cairo_surface_mark_dirty(inst->surface);
}

/* Composite the premultiplied ARGB32 surface over dest:
 * dest.rgb = tmp.rgb + dest.rgb*(255-a)/255, keeping dest alpha. */
static void composite_over_dest(inst_t *inst, uint32_t *dest)
{
    unsigned char *data;
    int stride, w, h, x, y;
    if (!inst->surface || !dest) return;
    data = cairo_image_surface_get_data(inst->surface);
    if (!data) return;
    stride = cairo_image_surface_get_stride(inst->surface);
    w = inst->w;
    h = inst->h;
    for (y = 0; y < h; y++) {
        const uint32_t *row = (const uint32_t *)(data + (size_t)y * (size_t)stride);
        uint32_t *drow = dest + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            uint32_t tmp = row[x];
            uint32_t d = drow[x];
            unsigned a = (tmp >> 24) & 0xffU;
            unsigned dr, dg, db;
            if (a == 0) continue;
            dr = ((tmp >>  0) & 0xffU) + (((d >>  0) & 0xffU) * (255u - a)) / 255u;
            dg = ((tmp >>  8) & 0xffU) + (((d >>  8) & 0xffU) * (255u - a)) / 255u;
            db = ((tmp >> 16) & 0xffU) + (((d >> 16) & 0xffU) * (255u - a)) / 255u;
            if (dr > 255u) dr = 255u;
            if (dg > 255u) dg = 255u;
            if (db > 255u) db = 255u;
            drow[x] = (d & 0xff000000U) | (db << 16) | (dg << 8) | dr;
        }
    }
}

FREI0R_PUBLIC void f0r_update(f0r_instance_t instance, double time,
                              const uint32_t *inframe, uint32_t *outframe)
{
    inst_t *inst = (inst_t *)instance;
    int W, H, style, cursor_style, blink_mode, size_px;
    int total_chars, n_visible;
    char *visible = NULL;
    cairo_t *cr;
    PangoLayout *layout;
    PangoFontDescription *desc;
    PangoRectangle ink, logical;
    int text_w, text_h, ox, oy;
    double bg_alpha, preset_min_bg;
    const char *family;
    int weight, italic;
    double spacing;
    int visible_bytes;
    int i;

    if (!inst || !inframe || !outframe || inst->w <= 0 || inst->h <= 0) {
        return;
    }
    W = inst->w;
    H = inst->h;

    /* 1. copy input frame so the video shows through */
    memcpy(outframe, inframe, (size_t)W * (size_t)H * 4u);

    style = clampi((int)floor(inst->style + 0.5), 0, 4);
    cursor_style = clampi((int)floor(inst->cursor_style + 0.5), 0, 4);
    blink_mode = clampi((int)floor(inst->blink + 0.5), 0, 2);
    size_px = 12 + (int)lround(140.0 * fr_clampd(inst->fontsize, 0.0, 1.0));

    /* 3. visible text: first n UTF-8 characters */
    total_chars = inst->text ? (int)g_utf8_strlen(inst->text, -1) : 0;
    n_visible = (int)floor(fr_clampd(inst->progress, 0.0, 1.0) * (double)total_chars + 0.5);
    if (n_visible > total_chars) n_visible = total_chars;
    if (n_visible < 0) n_visible = 0;
    visible = utf8_prefix(inst->text ? inst->text : "", n_visible);
    if (!visible) return;
    visible_bytes = (int)strlen(visible);

    /* 4. cached cairo surface */
    if (!inst->surface) {
        inst->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
        if (cairo_surface_status(inst->surface) != CAIRO_STATUS_SUCCESS) {
            free(visible);
            return;
        }
        inst->cr = cairo_create(inst->surface);
    }
    cr = inst->cr;
    clear_surface(inst);

    /* 5. pango layout (cached; recreate when inputs changed) */
    family = (inst->fontfamily && inst->fontfamily[0]) ? inst->fontfamily : NULL;
    weight = PANGO_WEIGHT_NORMAL;
    italic = FALSE;
    spacing = 0.0;
    preset_min_bg = 0.0;
    switch (style) {
    case 0: /* Clean */
        if (!family) family = "DejaVu Sans";
        break;
    case 1: /* Typewriter */
        if (!family) family = "DejaVu Serif";
        spacing = 1.0;
        break;
    case 2: /* Terminal */
        if (!family) family = "DejaVu Sans Mono";
        preset_min_bg = 0.35;
        break;
    case 3: /* Handwriting */
        if (!family) family = "URW Chancery L";
        italic = TRUE;
        spacing = 2.0;
        break;
    case 4: /* Comic */
        if (!family) family = "DejaVu Sans";
        weight = PANGO_WEIGHT_BOLD;
        spacing = 1.0;
        break;
    default:
        break;
    }

    {
        int changed = !inst->cache_valid
            || inst->cache_w != W || inst->cache_h != H
            || inst->cache_style != style
            || inst->cache_size_px != size_px
            || strcmp(inst->cache_font, family) != 0
            || strcmp(inst->visible ? inst->visible : "", visible) != 0;
        if (changed) {
            if (inst->layout) {
                g_object_unref(inst->layout);
                inst->layout = NULL;
            }
            layout = pango_cairo_create_layout(cr);
            desc = pango_font_description_new();
            pango_font_description_set_family(desc, family);
            pango_font_description_set_absolute_size(desc, (double)size_px * PANGO_SCALE);
            pango_font_description_set_weight(desc, (PangoWeight)weight);
            pango_font_description_set_style(desc, italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
            pango_layout_set_font_description(layout, desc);
            pango_font_description_free(desc);
            if (spacing > 0.0) {
                PangoAttrList *attrs = pango_attr_list_new();
                PangoAttribute *attr = pango_attr_letter_spacing_new((int)(spacing * PANGO_SCALE));
                attr->start_index = 0;
                attr->end_index = G_MAXUINT;
                pango_attr_list_insert(attrs, attr);
                pango_layout_set_attributes(layout, attrs);
                pango_attr_list_unref(attrs);
            }
            if (style == 4) {
                /* simple per-character jitter approximation */
                pango_layout_set_spacing(layout, (int)(2.0 * PANGO_SCALE));
            }
            pango_layout_set_width(layout, (int)(W * 0.86) * PANGO_SCALE);
            pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
            pango_layout_set_text(layout, visible, -1);
            inst->layout = layout;
            free(inst->visible);
            inst->visible = visible;
            visible = NULL; /* ownership moved to cache */
            inst->cache_w = W;
            inst->cache_h = H;
            inst->cache_style = style;
            inst->cache_size_px = size_px;
            inst->cache_valid = 1;
            snprintf(inst->cache_font, sizeof(inst->cache_font), "%s", family);
        } else {
            layout = inst->layout;
            free(visible);
        }
    }
    layout = inst->layout;

    /* 6. extents and origin */
    pango_layout_get_pixel_extents(layout, &ink, &logical);
    text_w = logical.width > 0 ? logical.width : ink.width;
    text_h = logical.height > 0 ? logical.height : ink.height;
    {
        int halign = clampi((int)floor(inst->align_h + 0.5), 0, 2);
        int valign = clampi((int)floor(inst->align_v + 0.5), 0, 2);
        int slackX = W - text_w;
        int slackY = H - text_h;
        double xf = fr_clampd(inst->xpos, 0.0, 1.0);
        double yf = fr_clampd(inst->ypos, 0.0, 1.0);
        if (slackX < 0) slackX = 0;
        if (slackY < 0) slackY = 0;
        switch (halign) {
        case 1: ox = (int)(slackX * 0.5); break;
        case 2: ox = (int)(slackX - xf * (double)slackX); break;
        default: ox = (int)(xf * (double)slackX); break;
        }
        switch (valign) {
        case 1: oy = (int)(slackY * 0.5); break;
        case 2: oy = (int)(slackY - yf * (double)slackY); break;
        default: oy = (int)(yf * (double)slackY); break;
        }
    }

    /* background box */
    bg_alpha = fr_clampd(inst->bg_opacity, 0.0, 1.0);
    if (bg_alpha < preset_min_bg) bg_alpha = preset_min_bg;
    if (bg_alpha > 0.01 && text_w > 0 && text_h > 0) {
        cairo_set_source_rgba(cr,
                              inst->bg_color.r, inst->bg_color.g, inst->bg_color.b,
                              bg_alpha);
        rounded_rect(cr, ox - 6.0, oy - 6.0,
                     (double)text_w + 12.0, (double)text_h + 12.0, 6.0);
        cairo_fill(cr);
    }

    /* 7. draw text */
    cairo_set_source_rgba(cr,
                          fr_clampd(inst->text_color.r, 0.0, 1.0),
                          fr_clampd(inst->text_color.g, 0.0, 1.0),
                          fr_clampd(inst->text_color.b, 0.0, 1.0),
                          1.0);
    if (style == 3) {
        cairo_save(cr);
        cairo_translate(cr, (double)ox, (double)oy);
        cairo_rotate(cr, -2.0 * M_PI / 180.0);
        pango_cairo_show_layout(cr, layout);
        cairo_restore(cr);
    } else {
        cairo_move_to(cr, (double)ox, (double)oy);
        pango_cairo_show_layout(cr, layout);
    }

    /* style 1: last-character highlight pulse */
    if (style == 1 && n_visible > 0 && total_chars > 0) {
        double frac = inst->progress * (double)total_chars
                    - floor(inst->progress * (double)total_chars);
        cairo_set_source_rgba(cr,
                              fr_clampd(inst->text_color.r, 0.0, 1.0),
                              fr_clampd(inst->text_color.g, 0.0, 1.0),
                              fr_clampd(inst->text_color.b, 0.0, 1.0),
                              0.18 * (1.0 - frac));
        cairo_rectangle(cr, (double)ox + (double)text_w - (double)size_px * 0.55,
                        (double)oy, (double)size_px * 0.55, (double)size_px * 1.25);
        cairo_fill(cr);
    }

    /* style 2: scanline overlay — every 4th text row darkened by 12% */
    if (style == 2 && text_h > 0) {
        int y0 = clampi(oy, 0, H);
        int y1 = clampi(oy + text_h, 0, H);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.12);
        for (i = y0; i < y1; i++) {
            if ((i % 4) == 0) {
                cairo_rectangle(cr, 0.0, (double)i, (double)W, 1.0);
                cairo_fill(cr);
            }
        }
    }

    /* 8. cursor */
    if (cursor_style != 0) {
        int visible_now = 1;
        double period;
        switch (blink_mode) {
        case 0: visible_now = 1; break;
        case 1: period = 1.0; visible_now = (fmod(time, period) < 0.5); break;
        default: period = 0.5; visible_now = (fmod(time, period) < 0.25); break;
        }
        if (visible_now) {
            PangoRectangle strong, weak;
            int cx, cy, cw, ch, ctop, ry;
            pango_layout_get_cursor_pos(layout, visible_bytes, &strong, &weak);
            cx = ox + (int)lround((double)strong.x / (double)PANGO_SCALE);
            cy = oy + (int)lround((double)strong.y / (double)PANGO_SCALE);
            ch = (strong.height > 0)
                     ? (int)lround((double)strong.height / (double)PANGO_SCALE)
                     : (int)(size_px * 1.25);
            ctop = cy;
            /* Clamp the cursor rectangle to the frame bounds (SPEC §4 step 8):
             * long/wrapped text can put the caret outside the surface. */
            cx = clampi(cx, 0, W - 1);
            cy = clampi(cy, 0, H - 1);
            ctop = clampi(ctop, 0, H - 1);
            /* cursor drawn in white for visibility against any background */
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.95);
            switch (cursor_style) {
            case 1: /* Block */
                cw = (int)(size_px * 0.55);
                if (cw < 2) cw = 2;
                if (cx + cw > W) cw = W - cx;
                if (ctop + ch > H) ch = H - ctop;
                if (cw > 0 && ch > 0)
                    cairo_rectangle(cr, (double)cx, (double)ctop, (double)cw, (double)ch);
                cairo_fill(cr);
                break;
            case 2: /* Bar */
                cw = (int)(size_px * 0.08);
                if (cw < 2) cw = 2;
                if (cx + cw > W) cw = W - cx;
                if (ctop + ch > H) ch = H - ctop;
                if (cw > 0 && ch > 0)
                    cairo_rectangle(cr, (double)cx, (double)ctop, (double)cw, (double)ch);
                cairo_fill(cr);
                break;
            case 3: /* Underscore */
                cw = (int)(size_px * 0.55);
                if (cw < 2) cw = 2;
                ch = (int)fmax(3.0, size_px * 0.08);
                ry = ctop + ch - (int)fmax(3.0, size_px * 0.08);
                if (cx + cw > W) cw = W - cx;
                if (ry + ch > H) ch = H - ry;
                if (cw > 0 && ch > 0)
                    cairo_rectangle(cr, (double)cx, (double)ry,
                                    (double)cw, (double)ch);
                cairo_fill(cr);
                break;
            case 4: /* Hollow block */
                cw = (int)(size_px * 0.55);
                if (cw < 2) cw = 2;
                if (cx + cw > W) cw = W - cx;
                if (ctop + ch > H) ch = H - ctop;
                cairo_set_line_width(cr, 2.0);
                if (cw > 2 && ch > 2)
                    cairo_rectangle(cr, (double)cx + 1.0, (double)ctop + 1.0,
                                    (double)(cw - 2), (double)(ch - 2));
                cairo_stroke(cr);
                break;
            default:
                break;
            }
        }
    }

    /* 9. composite over dest */
    composite_over_dest(inst, outframe);
}