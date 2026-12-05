/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* shatter.c - Shatter / Glass-Break transition.
 *
 * frei0r MIXER2 plugin: the outgoing clip breaks into a randomized brick
 * grid of shards. Each shard is displaced outward from the image center
 * (explosion), jittered per-piece, and falls downward (gravity) while the
 * envelope sin(M_PI*p) peaks mid-transition. Shard shading uses per-piece
 * randoms plus cheap edge highlight/crack darkening. The outgoing alpha
 * am = 1 - smoothstep(0.55, 1.0, p) fades A out, so p=0 -> exactly A and
 * p=1 -> exactly B.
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

static const double defaults[NUM_PARAMS] = { 0.0, 0.45, 0.50, 0.50 };

static const char *param_names[NUM_PARAMS] = {
    "position", "pieces", "gravity", "explosion"
};

static const char *param_expl[NUM_PARAMS] = {
    "Transition progress (animate 0->1)",
    "Number of shards (grid density)",
    "Downward fall acceleration",
    "Outward shard displacement"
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
    info->name = "shatter";
    info->author = "Kdenlive frei0r FX pack";
    info->plugin_type = F0R_PLUGIN_TYPE_MIXER2;
    info->color_model = F0R_COLOR_MODEL_RGBA8888;
    info->frei0r_version = FREI0R_MAJOR_VERSION;
    info->major_version = 1;
    info->minor_version = 0;
    info->num_params = NUM_PARAMS;
    info->explanation = "Shatter / glass-break transition";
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

/* Piece id at pixel (x,y) for the randomized brick grid. Returns the
 * column index; *row receives the row index. Shared by the main loop and
 * the cheap edge/crack detection so ids stay consistent. */
static int shatter_piece_col(int x, int y, int w, int h, int n, int *row_out)
{
    int row = (int)((double)y / ((double)h / (double)n));
    double cw = (double)w / (double)n;
    double off = ((double)fr_hash01(row, 0, 555) * 2.0 - 1.0) * cw * 0.75;
    int col;
    if (row < 0) row = 0;
    if (row > n - 1) row = n - 1;
    col = (int)(((double)x + off) / cw);
    if (col < 0) col = 0;
    if (col > n - 1) col = n - 1;
    *row_out = row;
    return col;
}

void f0r_update2(f0r_instance_t instance, double time,
                 const uint32_t *inframe1, const uint32_t *inframe2,
                 const uint32_t *inframe3, uint32_t *outframe)
{
    inst_t *inst = (inst_t *)instance;
    int w, h, x, y;
    double p, pieces, gravity, explosion;
    double env, am, n_d, cw, chh, mag;
    (void)time;
    (void)inframe3;

    if (!inst || !inframe1 || !inframe2 || !outframe) return;
    w = (int)inst->width;
    h = (int)inst->height;
    if (w <= 0 || h <= 0) return;

    p = fr_clampd(inst->params[0], 0.0, 1.0);
    pieces = fr_clampd(inst->params[1], 0.0, 1.0);
    gravity = fr_clampd(inst->params[2], 0.0, 1.0);
    explosion = fr_clampd(inst->params[3], 0.0, 1.0);

    env = sin(M_PI * p);         /* 0 at both endpoints */
    am = 1.0 - fr_smoothstep(0.55f, 1.0f, (float)p); /* outgoing alpha */

    n_d = 3.0 + pieces * 9.0 + 0.5;
    if (n_d > 12.0) n_d = 12.0;
    cw = (double)w / n_d;
    chh = (double)h / n_d;
    if (cw < 1e-6) cw = 1e-6; /* guard degenerate grid */
    if (chh < 1e-6) chh = 1e-6;
    mag = env * explosion * 0.35 * (double)(w < h ? w : h);

    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int row, col, rowN, colN;
            double off, pcx, pcy, ox, oy, len, dx, dy;
            double rx, ry, rz, shade;
            float aA[4], aB[4], aS[4];
            float r, g, b;

            col = shatter_piece_col(x, y, w, h, (int)n_d, &row);
            off = ((double)fr_hash01(row, 0, 555) * 2.0 - 1.0) * cw * 0.75;

            rx = (double)fr_hash01(col, row, 11) * 2.0 - 1.0;
            ry = (double)fr_hash01(col, row, 22) * 2.0 - 1.0;
            rz = (double)fr_hash01(col, row, 33);

            pcx = (double)col * cw - off + cw * 0.5;
            pcy = (double)row * chh + chh * 0.5;
            ox = pcx - (double)w * 0.5;
            oy = pcy - (double)h * 0.5;
            len = sqrt(ox * ox + oy * oy) + 1e-3;

            dx = (ox / len) * mag * (0.6 + 0.8 * rz) + rx * mag * 0.6;
            dy = (oy / len) * mag * (0.6 + 0.8 * rz) + ry * mag * 0.6
                 + gravity * 0.55 * (double)h * p * p;

            /* Sample A at the displaced position (bilinear, clamped). */
            fr_bilinear(inframe1, w, h, (float)((double)x - dx),
                        (float)((double)y - dy), aA);
            fr_unpack(fr_at(inframe2, w, h, x, y), aB);

            /* Shard shading: per-piece random tilt + edge highlight /
             * crack darkening from neighbouring piece ids. */
            shade = 1.0 + 0.45 * (rz - 0.5) * env;
            colN = shatter_piece_col(x - 2, y, w, h, (int)n_d, &rowN);
            if (colN != col || rowN != row) shade += 0.35 * env;
            colN = shatter_piece_col(x + 2, y, w, h, (int)n_d, &rowN);
            if (colN != col || rowN != row) shade += 0.35 * env;
            colN = shatter_piece_col(x, y - 2, w, h, (int)n_d, &rowN);
            if (colN != col || rowN != row) shade += 0.35 * env;
            colN = shatter_piece_col(x, y + 2, w, h, (int)n_d, &rowN);
            if (colN != col || rowN != row) shade += 0.35 * env;

            aS[0] = fr_clampf(aA[0] * (float)shade, 0.0f, 1.0f);
            aS[1] = fr_clampf(aA[1] * (float)shade, 0.0f, 1.0f);
            aS[2] = fr_clampf(aA[2] * (float)shade, 0.0f, 1.0f);
            aS[3] = aA[3];

            /* Compose: out = mix(B, A_shaded, am). */
            r = fr_mix(aB[0], aS[0], (float)am);
            g = fr_mix(aB[1], aS[1], (float)am);
            b = fr_mix(aB[2], aS[2], (float)am);

            outframe[y * w + x] = fr_pack(r, g, b, 1.0f);
        }
    }
}