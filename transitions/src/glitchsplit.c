/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* glitchsplit.c - Glitch / RGB Split transition.
 *
 * frei0r MIXER2 plugin: horizontal glitch bands displace the image while
 * the RGB channels separate, with animated scanline darkening, crossfading
 * from clip A to clip B. Exact at the endpoints: p=0 -> A, p=1 -> B.
 */
#include <stdlib.h>
#include <stdint.h>
#include <frei0r.h>
#include "frei0r_common.h"

#define NUM_PARAMS 5

typedef struct {
    unsigned int width, height;
    double params[NUM_PARAMS]; /* index 0 = progress */
} inst_t;

static const double defaults[NUM_PARAMS] = { 0.0, 0.60, 0.50, 0.40, 0.50 };

static const char *param_names[NUM_PARAMS] = {
    "position", "intensity", "blocks", "scanlines", "rgbsplit"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Overall glitch strength",
    "Horizontal band displacement size/amount",
    "Scanline darkening",
    "Channel separation"
};

int f0r_init(void)
{
    return 1;
}

void f0r_deinit(void)
{
}

void f0r_get_plugin_info(f0r_plugin_info_t *info)
{
    info->name = "glitchsplit";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Glitch / RGB split transition";
}

void f0r_get_param_info(f0r_param_info_t *info, int param_index)
{
    if (param_index < 0 || param_index >= NUM_PARAMS) return;
    info->name = param_names[param_index];
    info->type = F0R_PARAM_DOUBLE;
    info->explanation = param_expl[param_index];
}

f0r_instance_t f0r_construct(unsigned int width, unsigned int height)
{
    inst_t *inst = (inst_t *)malloc(sizeof(inst_t));
    int i;
    if (!inst) return NULL;
    inst->width = width;
    inst->height = height;
    for (i = 0; i < NUM_PARAMS; i++) {
        inst->params[i] = fr_clampd(defaults[i], 0.0, 1.0);
    }
    return (f0r_instance_t)inst;
}

void f0r_destruct(f0r_instance_t instance)
{
    free(instance);
}

void f0r_set_param_value(f0r_instance_t instance, f0r_param_t param, int param_index)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst || !param || param_index < 0 || param_index >= NUM_PARAMS) return;
    inst->params[param_index] = fr_clampd(*(double *)param, 0.0, 1.0);
}

void f0r_get_param_value(f0r_instance_t instance, f0r_param_t param, int param_index)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst || !param || param_index < 0 || param_index >= NUM_PARAMS) return;
    *(double *)param = inst->params[param_index];
}

void f0r_update(f0r_instance_t instance, double time,
                const uint32_t *inframe, uint32_t *outframe)
{
    inst_t *inst = (inst_t *)instance;
    unsigned int n;
    (void)time;
    if (!inst || !inframe || !outframe) return;
    /* Not used by MLT for MIXER2; copy the slice for completeness. */
    n = inst->width * inst->height;
    for (unsigned int i = 0; i < n; i++) {
        outframe[i] = inframe[i];
    }
}

void f0r_update2(f0r_instance_t instance, double time,
                 const uint32_t *inframe1, const uint32_t *inframe2,
                 const uint32_t *inframe3, uint32_t *outframe)
{
    inst_t *inst = (inst_t *)instance;
    int w, h, x, y;
    double p, intensity, blocks, scanlines, rgbsplit;
    double env, t, dx;
    int bands, band_h, ph;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    intensity = fr_clampd(inst->params[1], 0.0, 1.0);
    blocks = fr_clampd(inst->params[2], 0.0, 1.0);
    scanlines = fr_clampd(inst->params[3], 0.0, 1.0);
    rgbsplit = fr_clampd(inst->params[4], 0.0, 1.0);

    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */
    t = p * p * (3.0 - 2.0 * p); /* smoothstep(0,1,p) */

    bands = 6 + (int)(blocks * 46.0);
    band_h = h / bands;
    if (band_h < 1) band_h = 1;
    ph = (int)(time * 14.0);

    /* RGB channel separation offset (envelope-scaled for endpoint exactness). */
    dx = rgbsplit * env * intensity * 0.025 * (double)w;

    for (y = 0; y < h; y++) {
        int b = y / band_h;
        double shift = ((double)fr_hash01(b, ph, 1234) * 2.0 - 1.0)
                       * env * intensity * 0.18 * (double)w;
        double scan = 1.0 - scanlines * 0.35 * env
                      * (0.5 + 0.5 * sin((double)y * 1.7 + time * 25.0));

        for (x = 0; x < w; x++) {
            float rgba[4];
            float rA, gA, bA, rB, gB, bB;
            float sx = (float)((double)x + shift);
            float xr = sx + (float)dx;
            float xb = sx - (float)dx;
            float r, g, bl;

            fr_unpack(fr_at(inframe1, w, h, (int)xr, y), rgba);
            rA = rgba[0]; gA = rgba[1]; bA = rgba[2];
            fr_unpack(fr_at(inframe1, w, h, (int)sx, y), rgba);
            gA = rgba[1]; bA = rgba[2];
            fr_unpack(fr_at(inframe1, w, h, (int)xb, y), rgba);
            bA = rgba[2];

            fr_unpack(fr_at(inframe2, w, h, (int)xr, y), rgba);
            rB = rgba[0]; gB = rgba[1]; bB = rgba[2];
            fr_unpack(fr_at(inframe2, w, h, (int)sx, y), rgba);
            gB = rgba[1]; bB = rgba[2];
            fr_unpack(fr_at(inframe2, w, h, (int)xb, y), rgba);
            bB = rgba[2];

            r = fr_mix(rA, rB, (float)t);
            g = fr_mix(gA, gB, (float)t);
            bl = fr_mix(bA, bB, (float)t);

            r *= scan;
            g *= scan;
            bl *= scan;

            outframe[y * w + x] = fr_pack(r, g, bl, 1.0f);
        }
    }
}