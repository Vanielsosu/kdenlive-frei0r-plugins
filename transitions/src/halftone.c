/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* halftone.c - Halftone / Dot-Screen Dither Dissolve transition.
 *
 * frei0r MIXER2 plugin: a rotated dot-grid halftone screen dissolves clip A
 * into clip B. Each RGB channel gets its own screen angle (0/30/60 deg) and
 * a per-cell jittered dot radius grows with progress, so the image breaks
 * into colored dots in the middle of the transition. The dot mask is blended
 * with the plain progress by env = sin(M_PI*p), so p=0 -> exactly A and
 * p=1 -> exactly B (the dot screen fades out at both ends).
 */
#include <stdlib.h>
#include <stdint.h>
#include <frei0r.h>
#include "frei0r_common.h"

#define NUM_PARAMS 4

typedef struct {
    unsigned int width, height;
    double params[NUM_PARAMS]; /* index 0 = progress */
} inst_t;

static const double defaults[NUM_PARAMS] = { 0.0, 0.50, 0.25, 0.50 };

static const char *param_names[NUM_PARAMS] = {
    "position", "cellsize", "angle", "softness"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress",
    "Dot cell size",
    "Screen rotation (0..1 = 0..360 deg)",
    "Dot edge softness"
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
    info->name = "halftone";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Halftone / dot-screen dither dissolve transition";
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
    int w, h, x, y, c;
    double p, cellsize, angle, softness;
    double env, cell, base_ang;
    double ca[3], sa[3];
    (void)time;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    cellsize = fr_clampd(inst->params[1], 0.0, 1.0);
    angle = fr_clampd(inst->params[2], 0.0, 1.0);
    softness = fr_clampd(inst->params[3], 0.0, 1.0);

    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */
    cell = 4.0 + cellsize * 20.0;
    base_ang = 2.0 * M_PI * angle;
    for (c = 0; c < 3; c++) {
        double a = base_ang + c * 0.5236; /* 0, 30, 60 deg per channel */
        ca[c] = cos(a);
        sa[c] = sin(a);
    }

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            float aC[4], bC[4];
            float r, g, b;

            fr_unpack(fr_at(inframe1, w, h, x, y), aC);
            fr_unpack(fr_at(inframe2, w, h, x, y), bC);

            r = aC[0]; g = aC[1]; b = aC[2];
            for (c = 0; c < 3; c++) {
                double fx = (double)x, fy = (double)y;
                double u = (fx * ca[c] + fy * sa[c]) / cell;
                double v = (-fx * sa[c] + fy * ca[c]) / cell;
                double cu = u - floor(u) - 0.5;
                double cv = v - floor(v) - 0.5;
                double d = sqrt(cu * cu + cv * cv) * 2.0;
                double j, R, e0, e1;
                float mask, wB;

                if (d > 1.45) d = 1.45; /* clamp corner distance */
                j = ((double)fr_hash01((int)floor(u), (int)floor(v), 90 + c)
                     - 0.5) * 0.35;
                R = -0.10 + p * 1.60 + j;
                if (R > 1.5) R = 1.5;
                e0 = R + 0.10 + softness * 0.15;
                e1 = R - 0.10 - softness * 0.15;
                mask = fr_smoothstep((float)e0, (float)e1, (float)d);
                /* Blend the dot mask with the plain progress by env so the
                 * dot screen fades out at both ends: p=0 -> wB=0 (A exact),
                 * p=1 -> wB=1 (B exact). */
                wB = fr_mix((float)p, mask, (float)env);
                if (c == 0)      r = fr_mix(aC[0], bC[0], wB);
                else if (c == 1) g = fr_mix(aC[1], bC[1], wB);
                else             b = fr_mix(aC[2], bC[2], wB);
            }

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}