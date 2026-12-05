/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* emptysrc.c - frei0r SOURCE plugin: transparent, solid-color or
 * checkerboard-preview source clip.
 *
 * MLT service name comes from the file name (emptysrc.so -> frei0r.emptysrc).
 * Parameters:
 *   0 mode    DOUBLE  default 0.0  (0 = fully transparent, 1 = solid color,
 *                                   2 = opaque checkerboard preview)
 *   1 color   COLOR   default {0,0,0,1} (alpha ignored by MLT; use opacity)
 *   2 opacity DOUBLE  default 1.0  (0..1 alpha multiplier for solid/checker modes)
 */

#include <frei0r.h>
#include <stdlib.h>
#include <string.h>

#include "frei0r_common.h"

typedef struct
{
    int width;
    int height;
    double mode;
    f0r_param_color_t color;
    double opacity;
} emptysrc_state_t;

static f0r_plugin_info_t emptysrc_info = {
    "emptysrc",
    "Kdenlive frei0r text tools",
    F0R_PLUGIN_TYPE_SOURCE,
    F0R_COLOR_MODEL_RGBA8888,
    FREI0R_MAJOR_VERSION,
    1, /* major_version */
    0, /* minor_version */
    3, /* num_params */
    "Generates a transparent, solid-color or checkerboard-preview source clip."
};

FREI0R_PUBLIC int f0r_init(void)
{
    return 0;
}

FREI0R_PUBLIC void f0r_deinit(void)
{
}

FREI0R_PUBLIC void f0r_get_plugin_info(f0r_plugin_info_t *info)
{
    if (info != NULL) {
        *info = emptysrc_info;
    }
}

FREI0R_PUBLIC void f0r_get_param_info(f0r_param_info_t *info, int param_index)
{
    if (info == NULL) {
        return;
    }
    switch (param_index) {
    case 0:
        info->type = F0R_PARAM_DOUBLE;
        info->name = "mode";
        break;
    case 1:
        info->type = F0R_PARAM_COLOR;
        info->name = "color";
        break;
    case 2:
        info->type = F0R_PARAM_DOUBLE;
        info->name = "opacity";
        break;
    default:
        info->type = F0R_PARAM_DOUBLE;
        info->name = "";
        break;
    }
}

FREI0R_PUBLIC f0r_instance_t f0r_construct(unsigned int width,
                                           unsigned int height)
{
    emptysrc_state_t *st = (emptysrc_state_t *)malloc(sizeof(*st));
    if (st == NULL) {
        return NULL;
    }
    st->width = (int)width;
    st->height = (int)height;
    st->mode = 0.0;
    st->color.r = 0.0f;
    st->color.g = 0.0f;
    st->color.b = 0.0f;
    st->opacity = 1.0;
    return (f0r_instance_t)st;
}

FREI0R_PUBLIC void f0r_destruct(f0r_instance_t instance)
{
    free(instance);
}

FREI0R_PUBLIC void f0r_set_param_value(f0r_instance_t instance,
                                       f0r_param_t param, int param_index)
{
    emptysrc_state_t *st = (emptysrc_state_t *)instance;
    if (st == NULL || param == NULL) {
        return;
    }
    switch (param_index) {
    case 0:
        st->mode = *(f0r_param_double *)param;
        break;
    case 1:
        st->color = *(const f0r_param_color_t *)param;
        break;
    case 2:
        st->opacity = *(f0r_param_double *)param;
        break;
    default:
        break;
    }
}

FREI0R_PUBLIC void f0r_get_param_value(f0r_instance_t instance,
                                       f0r_param_t param, int param_index)
{
    const emptysrc_state_t *st = (const emptysrc_state_t *)instance;
    if (st == NULL || param == NULL) {
        return;
    }
    switch (param_index) {
    case 0:
        *(f0r_param_double *)param = st->mode;
        break;
    case 1:
        *(f0r_param_color_t *)param = st->color;
        break;
    case 2:
        *(f0r_param_double *)param = st->opacity;
        break;
    default:
        break;
    }
}

FREI0R_PUBLIC void f0r_update(f0r_instance_t instance, double time,
                              const uint32_t *inframe, uint32_t *outframe)
{
    const emptysrc_state_t *st = (const emptysrc_state_t *)instance;
    uint32_t *out;
    size_t npixels;
    size_t i;

    (void)time;
    (void)inframe;

    if (st == NULL || outframe == NULL) {
        return;
    }
    out = outframe;
    npixels = (size_t)(st->width > 0 ? st->width : 0) *
              (size_t)(st->height > 0 ? st->height : 0);

    if (st->mode < 0.5) {
        /* Fully transparent black. */
        for (i = 0; i < npixels; i++) {
            out[i] = fr_pack(0.0f, 0.0f, 0.0f, 0.0f);
        }
    } else if (st->mode < 1.5) {
        /* Solid color, straight alpha (MLT applies alpha itself). */
        float a = fr_clampf((float)st->opacity, 0.0f, 1.0f);
        uint8_t r = (uint8_t)(fr_clampf(st->color.r, 0.0f, 1.0f) * 255.0f + 0.5f);
        uint8_t g = (uint8_t)(fr_clampf(st->color.g, 0.0f, 1.0f) * 255.0f + 0.5f);
        uint8_t b = (uint8_t)(fr_clampf(st->color.b, 0.0f, 1.0f) * 255.0f + 0.5f);
        uint8_t al = (uint8_t)(a * 255.0f + 0.5f);
        uint32_t px = ((uint32_t)al << 24) | ((uint32_t)b << 16) |
                      ((uint32_t)g << 8) | (uint32_t)r;
        for (i = 0; i < npixels; i++) {
            out[i] = px;
        }
    } else {
        /* mode 2: opaque checkerboard preview (SPEC 9.3) */
        const int cell = 16;
        float a = fr_clampf((float)st->opacity, 0.0f, 1.0f);
        uint8_t al = (uint8_t)(a * 255.0f + 0.5f);
        /* dark = base * 0.30; light = mix(base, white, 0.35) per channel */
        float dr = fr_clampf(st->color.r, 0.0f, 1.0f) * 0.30f;
        float dg = fr_clampf(st->color.g, 0.0f, 1.0f) * 0.30f;
        float db = fr_clampf(st->color.b, 0.0f, 1.0f) * 0.30f;
        float lr = fr_clampf(st->color.r, 0.0f, 1.0f) * 0.65f + 0.35f;
        float lg = fr_clampf(st->color.g, 0.0f, 1.0f) * 0.65f + 0.35f;
        float lb = fr_clampf(st->color.b, 0.0f, 1.0f) * 0.65f + 0.35f;
        uint8_t dr8 = (uint8_t)(dr * 255.0f + 0.5f);
        uint8_t dg8 = (uint8_t)(dg * 255.0f + 0.5f);
        uint8_t db8 = (uint8_t)(db * 255.0f + 0.5f);
        uint8_t lr8 = (uint8_t)(lr * 255.0f + 0.5f);
        uint8_t lg8 = (uint8_t)(lg * 255.0f + 0.5f);
        uint8_t lb8 = (uint8_t)(lb * 255.0f + 0.5f);
        uint32_t dark_px = ((uint32_t)al << 24) | ((uint32_t)db8 << 16) |
                           ((uint32_t)dg8 << 8) | (uint32_t)dr8;
        uint32_t light_px = ((uint32_t)al << 24) | ((uint32_t)lb8 << 16) |
                            ((uint32_t)lg8 << 8) | (uint32_t)lr8;
        int w = st->width > 0 ? st->width : 0;
        for (i = 0; i < npixels; i++) {
            int x = (int)(i % (size_t)w);
            int y = (int)(i / (size_t)w);
            out[i] = ((((x / cell) + (y / cell)) & 1) != 0) ? light_px
                                                            : dark_px;
        }
    }
}
