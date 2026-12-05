/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* pagepeel.c - Page Peel / Curl transition with lighting.
 *
 * frei0r MIXER2 plugin: a diagonal page curl (top-right corner toward
 * bottom-left) peels clip A away to reveal clip B, with page lighting,
 * a warm fold highlight and a shadow cast on the revealed clip. Exact at
 * the endpoints: p=0 -> A, p=1 -> B (all displacement/light/shadow scaled
 * by env = sin(M_PI*p)).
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.45, 0.60, 0.50 };

static const char *param_names[NUM_PARAMS] = {
    "position", "curl", "shadow", "light"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Width of the curled paper zone",
    "Shadow cast on the revealed clip",
    "Highlight on the curled page"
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
    info->name = "pagepeel";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Page peel / curl transition with lighting";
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
    double p, curl, shadow, light;
    double env, front, curlW, total;
    (void)time;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    curl = fr_clampd(inst->params[1], 0.0, 1.0);
    shadow = fr_clampd(inst->params[2], 0.0, 1.0);
    light = fr_clampd(inst->params[3], 0.0, 1.0);

    /* Peel front along the diagonal s = (w-1-x)+(h-1-y), top-right corner
     * toward bottom-left. Guard degenerate dimensions. */
    total = (double)(w - 1) + (double)(h - 1);
    if (total <= 0.0) {
        /* 1x1 frame: nothing to peel along. */
        outframe[0] = inframe1[0];
        return;
    }

    env = sin(M_PI * p); /* 0 at both endpoints -> exact A / B */
    front = -0.18 * total + p * 1.30 * total;
    curlW = 4.0 + curl * 0.11 * total;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            double s = (double)(w - 1 - x) + (double)(h - 1 - y);
            double bm, am, zc, sh, bright, hl, sh_amt, d;
            float cA[4], cB[4];
            float r, g, b;

            /* Revealed B weight: 1 when s is well below the front. */
            bm = (double)fr_smoothstep((float)(front + curlW),
                                       (float)(front - curlW), (float)s);
            am = 1.0 - bm;

            /* Curled-zone page sample: shift along the diagonal normal. */
            zc = (s - front) / curlW;
            sh = zc * curl * curlW * 0.9 * env;
            fr_bilinear(inframe1, w, h,
                        (float)((double)x + sh * 0.7071),
                        (float)((double)y + sh * 0.7071), cA);
            fr_bilinear(inframe2, w, h, (float)x, (float)y, cB);

            /* Page lighting: brighter toward the fold. */
            bright = 1.0 + light * env * 0.9
                     * sin(fr_clampf((float)zc, -1.0f, 1.0f) * 1.5708f);
            /* Warm fold highlight. */
            hl = light * env * exp(-(zc * zc) / 0.18);

            /* Shadow cast on B under the page. */
            d = front - s;
            if (d < 0.0) d = 0.0;
            sh_amt = shadow * env * 0.85 * exp(-d / (curlW * 1.6));

            r = (float)(am * cA[0] * bright + bm * cB[0] * (1.0 - sh_amt)
                        + hl * 0.45);
            g = (float)(am * cA[1] * bright + bm * cB[1] * (1.0 - sh_amt)
                        + hl * 0.95 * 0.45);
            b = (float)(am * cA[2] * bright + bm * cB[2] * (1.0 - sh_amt)
                        + hl * 0.85 * 0.45);

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}