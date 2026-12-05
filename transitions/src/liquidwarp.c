/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* liquidwarp.c - Liquid / Wave Warp Morph transition.
 *
 * frei0r MIXER2 plugin: wave displacement plus a central swirl vortex warps
 * both clips while they crossfade, morphing clip A into clip B. Exact at the
 * endpoints: p=0 -> A, p=1 -> B.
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.35, 0.50, 0.40 };

static const char *param_names[NUM_PARAMS] = {
    "position", "amplitude", "wave", "swirl"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Warp displacement strength",
    "Wave frequency",
    "Rotational vortex amount"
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
    info->name = "liquidwarp";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Liquid / wave warp morph transition";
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
    double p, amplitude, wave, swirl;
    double env, wmix, freq, amp, denom_x, denom_y;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    amplitude = fr_clampd(inst->params[1], 0.0, 1.0);
    wave = fr_clampd(inst->params[2], 0.0, 1.0);
    swirl = fr_clampd(inst->params[3], 0.0, 1.0);

    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */
    wmix = p * p * (3.0 - 2.0 * p); /* smoothstep(0,1,p) */

    freq = 2.0 + wave * 8.0;
    amp = amplitude * 0.09 * env;

    /* Normalized centered coords; guard 1-pixel dimensions. */
    denom_x = (w > 1) ? (double)(w - 1) : 1.0;
    denom_y = (h > 1) ? (double)(h - 1) : 1.0;

    for (y = 0; y < h; y++) {
        double v = (double)y / denom_y - 0.5;
        for (x = 0; x < w; x++) {
            double u = (double)x / denom_x - 0.5;
            double dx, dy, ang, ca, sa, dxr, dyr;
            float ax, ay, bx, by;
            float cA[4], cB[4];
            float r, g, b;

            dx = amp * sin(v * freq + p * 6.283 + time * 0.9)
                    * cos(u * 3.1 + time * 0.5);
            dy = amp * cos(u * freq - p * 4.0 + time * 0.8)
                    * sin(v * 2.7 + time * 0.4);

            /* Swirl: rotate the displacement around the image center. */
            ang = swirl * env * 0.9 * exp(-(u * u + v * v) * 6.0);
            ca = cos(ang);
            sa = sin(ang);
            dxr = dx * ca - dy * sa;
            dyr = dx * sa + dy * ca;

            ax = (float)((double)x + dxr * wmix * (double)w);
            ay = (float)((double)y + dyr * wmix * (double)h);
            bx = (float)((double)x - dxr * wmix * 0.6 * (double)w);
            by = (float)((double)y - dyr * wmix * 0.6 * (double)h);

            fr_bilinear(inframe1, w, h, ax, ay, cA);
            fr_bilinear(inframe2, w, h, bx, by, cB);

            r = fr_mix(cA[0], cB[0], (float)wmix);
            g = fr_mix(cA[1], cB[1], (float)wmix);
            b = fr_mix(cA[2], cB[2], (float)wmix);

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}