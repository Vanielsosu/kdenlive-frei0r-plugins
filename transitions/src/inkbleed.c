/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* inkbleed.c - Ink Bleed / Watercolor Spread transition.
 *
 * frei0r MIXER2 plugin: a noise-driven front spreads radially from the
 * image center, revealing clip B over clip A like ink bleeding into
 * watercolor paper. The front position is modulated by an fbm noise field
 * (bleed amount), a low-frequency watercolor blotch term breaks up the
 * boundary, a Gaussian ink edge darkens and tints blue-black near the
 * front, and paper grain is added on top. All time-varying terms are
 * scaled by env = sin(M_PI*p), so p=0 -> exactly A and p=1 -> exactly B.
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.50, 0.50, 0.60 };

static const char *param_names[NUM_PARAMS] = {
    "position", "bleed", "texture", "edge"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress",
    "Noise-driven bleed amount",
    "Paper/watercolor grain",
    "Dark ink edge strength"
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
    info->name = "inkbleed";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Ink bleed / watercolor spread transition";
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
    double p, bleed, texture, edge;
    double env, front;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    bleed = fr_clampd(inst->params[1], 0.0, 1.0);
    texture = fr_clampd(inst->params[2], 0.0, 1.0);
    edge = fr_clampd(inst->params[3], 0.0, 1.0);

    env = sin(M_PI * p);            /* 0 at both endpoints */
    front = -0.20 + p * 1.55;       /* p=0: below field range, p=1: above */

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            float aA[4], aB[4];
            float u, v, rad, n, field, bm, blotch, e, grain;
            float rb, gb, bb;
            float r, g, b;

            u = ((float)x + 0.5f) / (float)w;
            v = ((float)y + 0.5f) / (float)h;
            rad = sqrtf((u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f)) * 1.41f;

            /* Noise field driving the bleed front. */
            n = fr_fbm2((float)x * 0.018f + 3.0f,
                        (float)y * 0.018f - 7.0f + (float)(time * 0.35),
                        3, 17);
            field = 0.72f * rad
                  + 0.55f * (n - 0.5f) * (float)bleed
                  + 0.5f * (u * 0.2f + v * 0.2f);
            field = fr_clampf(field, 0.0f, 1.4f);

            /* Ink front: bm = 1 behind the front, 0 ahead of it. */
            bm = 1.0f - fr_smoothstep((float)(front - 0.10),
                                      (float)(front + 0.10), field);

            /* Watercolor blotch: low-frequency noise breaks up the
             * boundary; envelope-scaled for exact endpoints. */
            blotch = (fr_noise2((float)x * 0.006f + 11.0f,
                                (float)y * 0.006f - 5.0f, 5) - 0.5f)
                   * 0.35f * (float)bleed * (float)env;
            bm = fr_clampf(bm + blotch, 0.0f, 1.0f);

            /* Gaussian ink edge: darken B and add a blue-black tint. */
            e = expf(-((field - (float)front) * (field - (float)front))
                     / (0.055f * 0.055f))
                * (float)(edge * env);

            fr_unpack(fr_at(inframe1, w, h, x, y), aA);
            fr_unpack(fr_at(inframe2, w, h, x, y), aB);

            /* Darken near the edge and add a slight blue-black tint. */
            rb = aB[0] * (1.0f - 0.55f * e) + 0.02f * e;
            gb = aB[1] * (1.0f - 0.55f * e) + 0.03f * e;
            bb = aB[2] * (1.0f - 0.55f * e) + 0.08f * e;
            rb = fr_clampf(rb, 0.0f, 1.0f);
            gb = fr_clampf(gb, 0.0f, 1.0f);
            bb = fr_clampf(bb, 0.0f, 1.0f);

            /* Compose out = mix(A, Btinted, bm). */
            r = fr_mix(aA[0], rb, bm);
            g = fr_mix(aA[1], gb, bm);
            b = fr_mix(aA[2], bb, bm);

            /* Paper grain (envelope-scaled for exact endpoints). */
            grain = (fr_hash01(x * 3, y * 3, (int)(time * 12.0)) - 0.5f)
                  * texture * 0.10f * (float)env;
            r += grain;
            g += grain;
            b += grain;

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}