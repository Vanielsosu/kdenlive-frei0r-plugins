/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* firecircle.c - "Meme Fire Circle" burn transition.
 *
 * frei0r MIXER2 plugin: a circular ring of fire starts at the frame center
 * and expands outward, burning away clip A and revealing clip B inside the
 * ring; glowing, noisy flames form the leading edge, embers fly outward,
 * and the whole pattern slowly rotates.
 * Exact at the endpoints: p=0 -> clip A, p=1 -> clip B.
 */
#include <stdlib.h>
#include <stdint.h>
#include <frei0r.h>
#include "frei0r_common.h"

#define NUM_PARAMS 6

typedef struct {
    unsigned int width, height;
    double params[NUM_PARAMS]; /* index 0 = progress */
} inst_t;

static const double defaults[NUM_PARAMS] = { 0.0, 0.30, 0.55, 0.50, 0.40, 0.30 };

static const char *param_names[NUM_PARAMS] = {
    "position", "1", "2", "3", "4", "5"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Width of the fire ring",
    "Flame noise intensity",
    "Outer glow strength",
    "Flying embers amount",
    "Rotation speed of the pattern"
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
    info->name = "firecircle";
    info->author = "Kdenlive frei0r extras";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 0;
    info->minor_version = 1;
    info->num_params = NUM_PARAMS;
    info->explanation = "Meme fire circle burn transition";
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

void f0r_update2(f0r_instance_t instance, double time,
                 const uint32_t *inframe1, const uint32_t *inframe2,
                 const uint32_t *inframe3, uint32_t *outframe)
{
    inst_t *inst = (inst_t *)instance;
    int w, h, x, y;
    float p, ringwidth, flames, glow, embers, spin;
    float cx, cy, maxR, R, env, ca, sa;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampf((float)inst->params[0], 0.0f, 1.0f);
    ringwidth = fr_clampf((float)inst->params[1], 0.01f, 1.0f);
    flames = fr_clampf((float)inst->params[2], 0.0f, 1.0f);
    glow = fr_clampf((float)inst->params[3], 0.0f, 1.0f);
    embers = fr_clampf((float)inst->params[4], 0.0f, 1.0f);
    spin = fr_clampf((float)inst->params[5], 0.0f, 1.0f);

    cx = (float)(w - 1) * 0.5f;
    cy = (float)(h - 1) * 0.5f;
    maxR = 0.5f * sqrtf((float)((w - 1) * (w - 1) + (h - 1) * (h - 1)));
    env = fr_smoothstep(0.0f, 0.05f, p) * fr_smoothstep(1.0f, 0.95f, p);
    R = -0.12f + 1.30f * p;
    {
        float ang = (float)time * spin * 1.5f;
        ca = cosf(ang);
        sa = sinf(ang);
    }

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            float dx, dy, d, Reff, m, band, inten, tt, wh;
            float fr, fg, fb, o_r, o_g, o_b, g, orr, og, ob;
            float u1[4], u2[4], base[4];
            float noise, f2, nu, nv;
            int lx = x & ~1, ly = y & ~1;
            float dxl = (float)(lx) - cx;
            float dyl = (float)(ly) - cy;
            uint32_t px;

            dx = (float)x - cx;
            dy = (float)y - cy;
            d = sqrtf(dx * dx + dy * dy) / maxR;

            nu = (dxl / maxR) * ca - (dyl / maxR) * sa + 0.5f;
            nv = (dxl / maxR) * sa + (dyl / maxR) * ca + 0.5f;
            noise = fr_fbm2(nu * 5.0f + 0.37f, nv * 5.0f - 0.23f, 3, 11);
            f2 = fr_fbm2(nu * 13.0f - 0.6f * (float)time,
                         nv * 13.0f + 0.5f * (float)time, 2, 23);

            Reff = R + (noise - 0.5f) * ringwidth * flames * 1.4f;
            m = fr_smoothstep(-0.015f, 0.015f, Reff - d);

            fr_unpack(inframe1[y * w + x], u1);
            fr_unpack(inframe2[y * w + x], u2);
            base[0] = fr_mix(u1[0], u2[0], m);
            base[1] = fr_mix(u1[1], u2[1], m);
            base[2] = fr_mix(u1[2], u2[2], m);
            base[3] = fr_mix(u1[3], u2[3], m);

            band = expf(-powf((d - Reff) / (ringwidth * 0.55f + 1e-4f), 2.0f));
            inten = fr_clampf(band * (0.45f + f2) * flames * 1.8f, 0.0f, 1.0f) * env;

            tt = fr_smoothstep(0.30f, 1.0f, inten);
            fr = fr_mix(0.55f, 1.00f, tt);
            fg = fr_mix(0.05f, 0.36f, tt);
            fb = fr_mix(0.00f, 0.02f, tt);
            wh = fr_smoothstep(0.70f, 1.0f, inten);
            fr = fr_mix(fr, 1.00f, wh * 0.7f);
            fg = fr_mix(fg, 0.92f, wh * 0.7f);
            fb = fr_mix(fb, 0.55f, wh * 0.7f);

            o_r = fr_mix(base[0], fr, inten * 0.92f);
            o_g = fr_mix(base[1], fg, inten * 0.92f);
            o_b = fr_mix(base[2], fb, inten * 0.92f);

            /* Outer glow. */
            g = expf(-powf((d - Reff) / (ringwidth * 2.5f + 1e-4f), 2.0f))
                * glow * env * 0.45f;
            orr = o_r + 1.0f * g;
            og = o_g + 0.33f * g;
            ob = o_b + 0.07f * g;

            /* Embers (only outside the front). */
            if (d > Reff && embers > 0.01f) {
                int cx2 = (int)(dx / 3.0f);
                int cy2 = (int)(dy / 3.0f - (float)time * 10.0f);
                float hh = fr_hash01(cx2, cy2, 7);
                if (hh > 1.0f - 0.006f * embers) {
                    float s = (0.8f + 0.4f * hh) * embers * env * 0.8f;
                    orr += 1.0f * s;
                    og += 0.50f * s;
                    ob += 0.12f * s;
                }
            }

            px = fr_pack(fr_clampf(orr, 0.0f, 1.0f),
                         fr_clampf(og, 0.0f, 1.0f),
                         fr_clampf(ob, 0.0f, 1.0f),
                         base[3]);
            outframe[y * w + x] = px;
        }
    }
}
