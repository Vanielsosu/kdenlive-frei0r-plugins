/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* filmburn.c - Film Burn / Light Leak Dissolve transition.
 *
 * frei0r MIXER2 plugin: a diagonal burn front reveals clip B over clip A
 * with an orange edge glow, additive warm light-leak flicker and film grain.
 * Exact at the endpoints: p=0 -> A, p=1 -> B.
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.55, 0.35, 0.50 };

static const char *param_names[NUM_PARAMS] = {
    "position", "warmth", "grain", "lightleak"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Strength of the orange burn edge",
    "Film grain amount",
    "Additive warm light leak flicker"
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
    info->name = "filmburn";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Film burn / light leak dissolve transition";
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
    double p, warmth, grain, lightleak, env;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    warmth = fr_clampd(inst->params[1], 0.0, 1.0);
    grain = fr_clampd(inst->params[2], 0.0, 1.0);
    lightleak = fr_clampd(inst->params[3], 0.0, 1.0);
    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            float rgba[4];
            float u = ((float)x + 0.5f) / (float)w;
            float v = ((float)y + 0.5f) / (float)h;
            float d = 0.65f * u + 0.35f * (1.0f - v);
            float front = (float)(-0.12 + p * 1.24);
            float dd = d - front;
            float bm = fr_smoothstep(0.06f, -0.06f, dd);
            float edge = expf(-(dd * dd) / 0.0016f);
            float leak = (float)(lightleak * (0.5 + 0.5 * sin(time * 2.7 + d * 7.0))
                                 * (0.25 + 0.75 * edge));
            float n = fr_hash01(x, y, (int)(time * 24.0)) - 0.5f;
            float r, g, b;
            float ra, ga, ba, rb, gb, bb;

            fr_unpack(fr_at(inframe1, w, h, x, y), rgba);
            ra = rgba[0]; ga = rgba[1]; ba = rgba[2];
            fr_unpack(fr_at(inframe2, w, h, x, y), rgba);
            rb = rgba[0]; gb = rgba[1]; bb = rgba[2];

            r = fr_mix(ra, rb, bm);
            g = fr_mix(ga, gb, bm);
            b = fr_mix(ba, bb, bm);

            /* Burn edge glow (envelope-scaled for endpoint exactness). */
            r += (1.0f) * edge * warmth * 0.9f * env;
            g += (0.38f) * edge * warmth * 0.9f * env;
            b += (0.06f) * edge * warmth * 0.9f * env;

            /* Additive warm light leak flicker. */
            r += (1.0f) * leak * 0.55f * env;
            g += (0.45f) * leak * 0.55f * env;
            b += (0.12f) * leak * 0.55f * env;

            /* Film grain. */
            r += n * grain * 0.30f * env;
            g += n * grain * 0.30f * env;
            b += n * grain * 0.30f * env;

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}