/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* mosaic.c - Pixelate-to-Clear Mosaic Dissolve transition.
 *
 * frei0r MIXER2 plugin: a mosaic dissolve where tiles are large in the
 * middle of the transition and collapse to 1px at both ends, with a
 * per-tile hash-driven reveal order and edge softness. Exact at the
 * endpoints: p=0 -> A, p=1 -> B (env = sin(M_PI*p) = 0 at both ends,
 * tile = 1px and the mosaic/sharp mix weight is 0 there).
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.50, 0.50, 0.30 };

static const char *param_names[NUM_PARAMS] = {
    "position", "tilesize", "randomness", "softness"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Maximum mosaic tile size",
    "Per-tile reveal randomness",
    "Tile edge softness"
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
    info->name = "mosaic";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Pixelate-to-clear mosaic dissolve transition";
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
    double p, tilesize, randomness, softness;
    double env, max_tile, tile, t, denom;
    (void)time;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    tilesize = fr_clampd(inst->params[1], 0.0, 1.0);
    randomness = fr_clampd(inst->params[2], 0.0, 1.0);
    softness = fr_clampd(inst->params[3], 0.0, 1.0);

    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */
    max_tile = 2.0 + tilesize * 0.12 * (double)(w < h ? w : h);
    tile = max_tile * env;
    if (tile < 1.0) tile = 1.0; /* tiles big in the middle, 1px at both ends */
    t = fr_smoothstep(0.0, 1.0, (float)p); /* A->B blend */
    denom = 1.0 - 0.30 * randomness;
    if (denom < 0.2) denom = 0.2;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int ti_x = (int)((double)x / tile);
            int ti_y = (int)((double)y / tile);
            double tx = (double)ti_x * tile;
            double ty = (double)ti_y * tile;
            float hv = fr_hash01(ti_x, ti_y, 77);
            float tb, tb_f, mixw, mixw_f;
            float cxp, cyp;
            float mA[4], mB[4], sA[4], sB[4];
            float r, g, b;

            /* Per-tile reveal order: tiles flip at staggered progress. */
            tb = (t - 0.30 * (double)hv * randomness) / denom;
            tb = fr_clampd(tb, 0.0, 1.0);
            tb_f = (float)tb;

            /* Mosaic sample position: tile center + hash jitter. */
            cxp = (float)(tx + tile * 0.5
                          + ((double)fr_hash01(ti_x, ti_y, 91) - 0.5)
                            * tile * 0.35 * randomness);
            cyp = (float)(ty + tile * 0.5
                          + ((double)fr_hash01(ti_x, ti_y, 92) - 0.5)
                            * tile * 0.35 * randomness);

            fr_bilinear(inframe1, w, h, cxp, cyp, mA);
            fr_bilinear(inframe2, w, h, cxp, cyp, mB);
            fr_bilinear(inframe1, w, h, (float)x, (float)y, sA);
            fr_bilinear(inframe2, w, h, (float)x, (float)y, sB);

            /* Sharp blend s = mix(A(x,y), B(x,y), t). */
            r = fr_mix(sA[0], sB[0], (float)t);
            g = fr_mix(sA[1], sB[1], (float)t);
            b = fr_mix(sA[2], sB[2], (float)t);

            /* Edge softness: mosaic dominates in the middle, sharp at ends.
             * Spec-accepted simple variant out = mix(s, m, env), scaled by
             * softness so the parameter stays meaningful; env=0 at both
             * endpoints keeps p=0 -> A and p=1 -> B exact. */
            mixw = env * fr_clampf((float)(softness * 3.0), 0.0, 1.0);
            mixw_f = fr_clampf((float)mixw, 0.0f, 1.0f);

            r = fr_mix(r, fr_mix(mA[0], mB[0], tb_f), mixw_f);
            g = fr_mix(g, fr_mix(mA[1], mB[1], tb_f), mixw_f);
            b = fr_mix(b, fr_mix(mA[2], mB[2], tb_f), mixw_f);

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}