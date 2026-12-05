/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* lagsim.c - Lag Simulation filter.
 *
 * frei0r FILTER plugin: simulates a laggy/unstable capture. Frames are
 * dropped (sample-and-hold), the effective framerate is unstable (jittered
 * hold periods plus occasional extra long freezes), and the result can be
 * blurred (motion-blur-ish look). Stateful per-instance filter with a
 * previous-frame cache.
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <frei0r.h>
#include "frei0r_common.h"

#define NUM_PARAMS 3

typedef struct {
    int w, h;
    uint32_t *display;  /* last released frame, RGBA (w*h*4 bytes) */
    uint32_t *scratch;  /* blur intermediate (w*h*4 bytes) */
    int have_last;
    double last_t;
    double next_release;
    uint32_t segment;
    float drop, instability, blur;
} inst_t;

static const double defaults[NUM_PARAMS] = { 0.40, 0.50, 0.25 };

static const char *param_names[NUM_PARAMS] = { "0", "1", "2" };

static const char *param_expl[NUM_PARAMS] = {
    "Amount of dropped frames (sample-and-hold)",
    "Unstable framerate: jittered hold periods and long freezes",
    "Motion-blur-ish blur amount"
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
    info->name = "lagsim";
    info->author = "Kdenlive frei0r extras";
    info->plugin_type = F0R_PLUGIN_TYPE_FILTER;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 0;
    info->minor_version = 1;
    info->num_params = NUM_PARAMS;
    info->explanation = "Lag simulation: dropped frames, unstable framerate and blur";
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
    size_t nbytes;
    if (!inst) return NULL;
    inst->w = (int)width;
    inst->h = (int)height;
    nbytes = (size_t)inst->w * (size_t)inst->h * 4u;
    inst->display = nbytes ? (uint32_t *)malloc(nbytes) : NULL;
    inst->scratch = nbytes ? (uint32_t *)malloc(nbytes) : NULL;
    inst->have_last = 0;
    inst->last_t = 0.0;
    inst->next_release = 0.0;
    inst->segment = 0;
    inst->drop = (float)fr_clampd(defaults[0], 0.0, 1.0);
    inst->instability = (float)fr_clampd(defaults[1], 0.0, 1.0);
    inst->blur = (float)fr_clampd(defaults[2], 0.0, 1.0);
    return (f0r_instance_t)inst;
}

void f0r_destruct(f0r_instance_t instance)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst) return;
    free(inst->display);
    free(inst->scratch);
    free(inst);
}

void f0r_set_param_value(f0r_instance_t instance, f0r_param_t param, int param_index)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst || !param || param_index < 0 || param_index >= NUM_PARAMS) return;
    switch (param_index) {
    case 0: inst->drop = (float)fr_clampd(*(double *)param, 0.0, 1.0); break;
    case 1: inst->instability = (float)fr_clampd(*(double *)param, 0.0, 1.0); break;
    case 2: inst->blur = (float)fr_clampd(*(double *)param, 0.0, 1.0); break;
    default: break;
    }
}

void f0r_get_param_value(f0r_instance_t instance, f0r_param_t param, int param_index)
{
    inst_t *inst = (inst_t *)instance;
    if (!inst || !param || param_index < 0 || param_index >= NUM_PARAMS) return;
    switch (param_index) {
    case 0: *(double *)param = inst->drop; break;
    case 1: *(double *)param = inst->instability; break;
    case 2: *(double *)param = inst->blur; break;
    default: break;
    }
}

/* Jittered effective hold period for segment k. */
static double seg_period(const inst_t *inst, uint32_t k)
{
    double target = 30.0 - 27.0 * (double)inst->drop; /* 3..30 fps */
    double period = 1.0 / target;
    double j1 = (double)fr_hash01((int)(k * 2654435761u), 7, 42);
    double j2 = (double)fr_hash01((int)(k * 2654435761u), 21, 43);
    double j3 = (double)fr_hash01((int)(k * 2654435761u), 22, 44);
    double p = period * (1.0 + (j1 - 0.5) * 1.2 * (double)inst->instability);
    if (j2 < (double)inst->instability * 0.30) {
        p *= (1.0 + j3 * 2.5);
    }
    return fr_clampd(p, 1e-3, 3.0);
}

/* Separable box blur: src -> dst, radius r, clamped edges, all 4 channels. */
static void box_blur(const inst_t *inst, const uint32_t *src, uint32_t *dst, int r)
{
    int w = inst->w, h = inst->h;
    int x, y;
    int win = 2 * r + 1;
    uint32_t *tmp = inst->scratch;

    /* Horizontal pass: src -> scratch (sliding window per row). */
    for (y = 0; y < h; y++) {
        int sums[4] = { 0, 0, 0, 0 };
        const uint32_t *row = src + (size_t)y * w;
        uint32_t *orow = tmp + (size_t)y * w;
        int i;
        for (i = -r; i <= r; i++) {
            uint32_t px = row[i < 0 ? 0 : (i >= w ? w - 1 : i)];
            sums[0] += (int)(px & 0xffU);
            sums[1] += (int)((px >> 8) & 0xffU);
            sums[2] += (int)((px >> 16) & 0xffU);
            sums[3] += (int)((px >> 24) & 0xffU);
        }
        for (x = 0; x < w; x++) {
            uint32_t px_add, px_sub;
            int xa = x + r + 1;
            int xs = x - r;
            orow[x] = ((uint32_t)(sums[3] / win) << 24) |
                      ((uint32_t)(sums[2] / win) << 16) |
                      ((uint32_t)(sums[1] / win) << 8) |
                      (uint32_t)(sums[0] / win);
            if (x + 1 < w) {
                px_add = row[xa < w ? xa : w - 1];
                px_sub = row[xs >= 0 ? xs : 0];
                sums[0] += (int)(px_add & 0xffU) - (int)(px_sub & 0xffU);
                sums[1] += (int)((px_add >> 8) & 0xffU) - (int)((px_sub >> 8) & 0xffU);
                sums[2] += (int)((px_add >> 16) & 0xffU) - (int)((px_sub >> 16) & 0xffU);
                sums[3] += (int)((px_add >> 24) & 0xffU) - (int)((px_sub >> 24) & 0xffU);
            }
        }
    }

    /* Vertical pass: scratch -> dst (sliding window per column). */
    for (x = 0; x < w; x++) {
        int sums[4] = { 0, 0, 0, 0 };
        int i;
        for (i = -r; i <= r; i++) {
            uint32_t px = tmp[(i < 0 ? 0 : (i >= h ? h - 1 : i)) * w + x];
            sums[0] += (int)(px & 0xffU);
            sums[1] += (int)((px >> 8) & 0xffU);
            sums[2] += (int)((px >> 16) & 0xffU);
            sums[3] += (int)((px >> 24) & 0xffU);
        }
        for (y = 0; y < h; y++) {
            uint32_t px_add, px_sub;
            int ya = y + r + 1;
            int ys = y - r;
            dst[(size_t)y * w + x] = ((uint32_t)(sums[3] / win) << 24) |
                                     ((uint32_t)(sums[2] / win) << 16) |
                                     ((uint32_t)(sums[1] / win) << 8) |
                                     (uint32_t)(sums[0] / win);
            if (y + 1 < h) {
                px_add = tmp[(ya < h ? ya : h - 1) * w + x];
                px_sub = tmp[(ys >= 0 ? ys : 0) * w + x];
                sums[0] += (int)(px_add & 0xffU) - (int)(px_sub & 0xffU);
                sums[1] += (int)((px_add >> 8) & 0xffU) - (int)((px_sub >> 8) & 0xffU);
                sums[2] += (int)((px_add >> 16) & 0xffU) - (int)((px_sub >> 16) & 0xffU);
                sums[3] += (int)((px_add >> 24) & 0xffU) - (int)((px_sub >> 24) & 0xffU);
            }
        }
    }
}

void f0r_update(f0r_instance_t instance, double time,
                const uint32_t *inframe, uint32_t *outframe)
{
    inst_t *inst = (inst_t *)instance;
    int w, h;
    size_t n;
    double t = time;
    int r;

    if (!inst || !inframe || !outframe) return;
    w = inst->w;
    h = inst->h;
    if (w <= 0 || h <= 0) return;
    n = (size_t)w * (size_t)h;

    /* Safe fallback: plain copy if buffers could not be allocated. */
    if (!inst->display || !inst->scratch) {
        memcpy(outframe, inframe, n * sizeof(uint32_t));
        return;
    }

    /* 1. Backwards seek -> reset state. */
    if (inst->have_last && t + 1e-9 < inst->last_t) {
        inst->have_last = 0;
    }

    /* 2. Passthrough when drop is effectively zero. */
    if (inst->drop <= 0.004f) {
        memcpy(inst->display, inframe, n * sizeof(uint32_t));
        r = (int)(inst->blur * (float)(w < h ? w : h) * 0.05f + 0.5f);
        if (r > 32) r = 32;
        if (r >= 1) {
            box_blur(inst, inst->display, outframe, r);
        } else {
            memcpy(outframe, inst->display, n * sizeof(uint32_t));
        }
        inst->last_t = t;
        inst->have_last = 1;
        inst->segment = 0;
        return;
    }

    /* 3/4. Scheduling with jittered hold periods. */
    if (!inst->have_last) {
        memcpy(inst->display, inframe, n * sizeof(uint32_t));
        inst->next_release = t + seg_period(inst, 0);
        inst->segment = 1;
    } else if (t + 1e-9 >= inst->next_release) {
        memcpy(inst->display, inframe, n * sizeof(uint32_t));
        inst->next_release = t + seg_period(inst, inst->segment);
        inst->segment++;
    }
    /* else: hold (display untouched) */
    if (inst->segment > 100000000u) inst->segment = 0;

    /* 5. Blur display -> out. */
    r = (int)(inst->blur * (float)(w < h ? w : h) * 0.05f + 0.5f);
    if (r > 32) r = 32;
    if (r >= 1) {
        box_blur(inst, inst->display, outframe, r);
    } else {
        memcpy(outframe, inst->display, n * sizeof(uint32_t));
    }

    /* 6. */
    inst->last_t = t;
    inst->have_last = 1;
}
