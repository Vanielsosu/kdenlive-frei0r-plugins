/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* crtpower.c - Retro CRT Power-Off transition.
 *
 * frei0r MIXER2 plugin: three-phase retro CRT power-off. Phase 1 collapses
 * clip A vertically to a bright horizontal line, phase 2 collapses the line
 * horizontally to a dot, phase 3 fades the dot out with a white flash while
 * clip B appears via smoothstep. Black background during phases 1-2, scanline
 * overlay on the A sample region (scaled by the collapse phase so p=0 is
 * exactly A). Exact at the endpoints: p=0 -> A, p=1 -> B.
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.50, 0.50, 0.40 };

static const char *param_names[NUM_PARAMS] = {
    "position", "collapse", "glow", "scanlines"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Collapse speed profile",
    "Line/dot glow strength",
    "Scanline intensity"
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
    info->name = "crtpower";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Retro CRT power-off transition";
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
    double p, collapse, glow, scanlines;
    double edge1, edge2, cx, cy;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    collapse = fr_clampd(inst->params[1], 0.0, 1.0);
    glow = fr_clampd(inst->params[2], 0.0, 1.0);
    scanlines = fr_clampd(inst->params[3], 0.0, 1.0);

    /* Phase boundaries shaped by the collapse parameter; endpoints fixed. */
    edge1 = 0.20 + 0.35 * collapse;
    edge2 = edge1 + 0.20 + 0.15 * collapse;
    cx = (double)w * 0.5;
    cy = (double)h * 0.5;

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            float aA[4], aB[4];
            double dy, dx, dist2;
            double ph, sy, sx, bp, sl;
            float r, g, b;

            if (p <= edge1) {
                /* Phase 1: vertical collapse of A to a horizontal line. */
                ph = p / edge1;
                sy = 1.0 - ph;
                if (sy < 0.02) sy = 0.02;
                bp = 1.0 + 2.2 * glow * ph * ph;
                /* Scanline overlay, scaled by ph so p=0 is exactly A. */
                sl = 1.0 - scanlines * 0.35
                     * (0.5 + 0.5 * sin((double)y * 2.1 + time * 20.0)) * ph;
                dy = (double)y - cy;
                if (fabs(dy) > (double)h * sy * 0.5) {
                    outframe[y * w + x] = 0xff000000U; /* black */
                    continue;
                }
                fr_bilinear(inframe1, w, h, (float)x,
                            (float)(cy + dy / sy), aA);
                r = aA[0] * (float)bp * (float)sl;
                g = aA[1] * (float)bp * (float)sl;
                b = aA[2] * (float)bp * (float)sl;
                /* Line glow within +/-1px of cy (scaled by ph for exactness). */
                if (fabs(dy) <= 1.0) {
                    float lg = (float)(glow * 0.5 * ph);
                    r += lg; g += lg; b += lg;
                }
                outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
            } else if (p <= edge2) {
                /* Phase 2: horizontal collapse of the line to a dot. */
                ph = (p - edge1) / (edge2 - edge1);
                sx = 1.0 - ph;
                if (sx < 0.02) sx = 0.02;
                bp = 1.0 + 2.0 * glow * (1.0 - ph);
                sl = 1.0 - scanlines * 0.35
                     * (0.5 + 0.5 * sin((double)y * 2.1 + time * 20.0)) * ph;
                dx = (double)x - cx;
                dy = (double)y - cy;
                /* Keep the ~2px-thick line band collapsing to a dot. */
                if (fabs(dx) > (double)w * sx * 0.5 || fabs(dy) > 1.0) {
                    outframe[y * w + x] = 0xff000000U; /* black */
                    continue;
                }
                fr_bilinear(inframe1, w, h,
                            (float)(cx + dx / sx), (float)cy, aA);
                r = aA[0] * (float)bp * (float)sl;
                g = aA[1] * (float)bp * (float)sl;
                b = aA[2] * (float)bp * (float)sl;
                outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
            } else {
                /* Phase 3: dot fades out with a white flash, B appears. */
                ph = (p - edge2) / (1.0 - edge2);
                fr_unpack(fr_at(inframe2, w, h, x, y), aB);
                r = aB[0] * fr_smoothstep(0.0f, 0.6f, (float)ph);
                g = aB[1] * fr_smoothstep(0.0f, 0.6f, (float)ph);
                b = aB[2] * fr_smoothstep(0.0f, 0.6f, (float)ph);
                dx = (double)x - cx;
                dy = (double)y - cy;
                dist2 = dx * dx + dy * dy;
                /* Residual dot glow within 3px of the center. */
                if (dist2 <= 9.0) {
                    float dg = (float)(glow * 1.2 * (1.0 - ph));
                    r += dg; g += dg; b += dg;
                }
                /* White flash at the dot. */
                {
                    float fl = (float)(exp(-dist2 / 4.0) * glow * (1.0 - ph));
                    r += fl; g += fl; b += fl;
                }
                outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
            }
        }
    }
}