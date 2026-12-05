/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* blurwipe.c - Directional Blur / Smear Wipe transition.
 *
 * frei0r MIXER2 plugin: a directional motion-blur smear wipe. A smoothstep
 * wipe edge sweeps along a projection direction while K=8 directional blur
 * samples with triangular weights smear the pixels across the edge. The
 * blurred result is blended with the exact wipe by env = sin(M_PI*p), so
 * p=0 -> exactly A and p=1 -> exactly B.
 */
#include <stdlib.h>
#include <stdint.h>
#include <frei0r.h>
#include "frei0r_common.h"

#define NUM_PARAMS 4
#define BLUR_SAMPLES 8

typedef struct {
    unsigned int width, height;
    double params[NUM_PARAMS]; /* index 0 = progress */
} inst_t;

static const double defaults[NUM_PARAMS] = { 0.0, 0.50, 0.25, 0.50 };

static const char *param_names[NUM_PARAMS] = {
    "position", "amount", "angle", "smear"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Motion blur length",
    "Wipe direction (0..1 = 0..360 deg)",
    "Trailing smear on the outgoing clip"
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
    info->name = "blurwipe";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Directional blur / smear wipe transition";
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
    int w, h, x, y, i;
    double p, amount, angle, smear;
    double env, ang, dx, dy, denom, edge, L, proj_off;
    (void)time;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    amount = fr_clampd(inst->params[1], 0.0, 1.0);
    angle = fr_clampd(inst->params[2], 0.0, 1.0);
    smear = fr_clampd(inst->params[3], 0.0, 1.0);

    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */
    ang = 2.0 * M_PI * angle;
    dx = cos(ang);
    dy = sin(ang);
    denom = (double)w * fabs(dx) + (double)h * fabs(dy);
    if (denom < 1e-6) denom = 1e-6; /* guard degenerate direction */
    /* Projection offset: subtract the minimum corner projection so that
     * s spans [0,1] over the frame (the SPEC's +0.5*denom offset maps s
     * to ~[0.5,1.5] and clamping would flatten half the frame). */
    {
        double c0 = 0.0;
        double c1 = (double)w * dx;
        double c2 = (double)h * dy;
        double c3 = c1 + c2;
        double mn = c0;
        if (c1 < mn) mn = c1;
        if (c2 < mn) mn = c2;
        if (c3 < mn) mn = c3;
        proj_off = mn;
    }
    edge = -0.10 + 1.20 * p;
    L = (amount * 0.10 + smear * 0.05)
        * (double)(w < h ? w : h) * env;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            float s = (float)(((double)x + 0.5) * dx
                              + ((double)y + 0.5) * dy
                              - proj_off) / denom;
            /* Reversed smoothstep edges vs SPEC: wB must be 0 at p=0 and
             * 1 at p=1 so the endpoint rule (p=0 -> A, p=1 -> B) holds;
             * the SPEC's edge order gives wB=1 at p=0 (fully B). */
            float wB = fr_smoothstep((float)(edge + 0.06),
                                     (float)(edge - 0.06), s);
            float eA[4], eB[4];
            float acc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            float wsum = 0.0f;
            float r, g, b;

            s = fr_clampf(s, 0.0f, 1.0f);

            /* Exact (unblurred) wipe at this pixel. */
            fr_bilinear(inframe1, w, h, (float)x, (float)y, eA);
            fr_bilinear(inframe2, w, h, (float)x, (float)y, eB);

            /* Directional blur smear across the wipe edge. */
            for (i = 0; i < BLUR_SAMPLES; i++) {
                double f = (double)i / (double)(BLUR_SAMPLES - 1);
                double o = (f - 0.5) * L;
                double wt = 1.0 - fabs(f - 0.5) * 0.8;
                float sx = (float)((double)x + o * dx);
                float sy = (float)((double)y + o * dy);
                float ss = (float)(((double)sx + 0.5) * dx
                                   + ((double)sy + 0.5) * dy
                                   - proj_off) / denom;
                float wBs = fr_smoothstep((float)(edge + 0.06),
                                          (float)(edge - 0.06),
                                          fr_clampf(ss, 0.0f, 1.0f));
                float sA[4], sB[4];
                fr_bilinear(inframe1, w, h, sx, sy, sA);
                fr_bilinear(inframe2, w, h, sx, sy, sB);
                acc[0] += (float)wt * fr_mix(sA[0], sB[0], wBs);
                acc[1] += (float)wt * fr_mix(sA[1], sB[1], wBs);
                acc[2] += (float)wt * fr_mix(sA[2], sB[2], wBs);
                acc[3] += (float)wt * fr_mix(sA[3], sB[3], wBs);
                wsum += (float)wt;
            }
            if (wsum > 0.0f) {
                acc[0] /= wsum;
                acc[1] /= wsum;
                acc[2] /= wsum;
                acc[3] /= wsum;
            }

            /* Blend blurred smear with the exact wipe by env so that
             * p=0 -> exactly A and p=1 -> exactly B. */
            r = fr_mix(fr_mix(eA[0], eB[0], wB), acc[0], (float)env);
            g = fr_mix(fr_mix(eA[1], eB[1], wB), acc[1], (float)env);
            b = fr_mix(fr_mix(eA[2], eB[2], wB), acc[2], (float)env);

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}