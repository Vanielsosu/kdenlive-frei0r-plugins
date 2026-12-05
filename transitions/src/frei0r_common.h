/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Kdenlive frei0r plugin pack contributors
 */
/* frei0r_common.h - shared helpers for the Kdenlive frei0r FX transition pack.
 *
 * Header-only, C99, static inline. No mutable globals, no static buffers.
 * All helpers are safe for out-of-bounds coordinates and never read outside
 * the supplied pixel buffer.
 */
#ifndef FREI0R_COMMON_H
#define FREI0R_COMMON_H

#include <stdint.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ------------------------------------------------------------------ */
/* Basic math                                                          */
/* ------------------------------------------------------------------ */

static inline float fr_clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline double fr_clampd(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline float fr_mix(float a, float b, float t)
{
    return a + (b - a) * t;
}

static inline float fr_smoothstep(float e0, float e1, float x)
{
    float t = fr_clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/* ------------------------------------------------------------------ */
/* Hashing / noise                                                     */
/* ------------------------------------------------------------------ */

/* 32-bit avalanche mix (murmur3 finalizer style). */
static inline uint32_t fr_hash_u32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

/* Deterministic float in [0,1) from integer coordinates and a seed. */
static inline float fr_hash01(int x, int y, int seed)
{
    uint32_t h = (uint32_t)x * 0x9e3779b9U
               ^ (uint32_t)y * 0x85ebca6bU
               ^ (uint32_t)seed * 0xc2b2ae35U;
    h = fr_hash_u32(h);
    return (float)(h >> 8) * (1.0f / 16777216.0f); /* 24 bits -> [0,1) */
}

/* Bilinear value noise in [0,1]. */
static inline float fr_noise2(float x, float y, int seed)
{
    int xi = (int)floorf(x);
    int yi = (int)floorf(y);
    float fx = x - (float)xi;
    float fy = y - (float)yi;
    float sx = fx * fx * (3.0f - 2.0f * fx);
    float sy = fy * fy * (3.0f - 2.0f * fy);
    float n00 = fr_hash01(xi, yi, seed);
    float n10 = fr_hash01(xi + 1, yi, seed);
    float n01 = fr_hash01(xi, yi + 1, seed);
    float n11 = fr_hash01(xi + 1, yi + 1, seed);
    float nx0 = fr_mix(n00, n10, sx);
    float nx1 = fr_mix(n01, n11, sx);
    return fr_mix(nx0, nx1, sy);
}

/* Fractal (sum of octaves) value noise in [0,1]. */
static inline float fr_fbm2(float x, float y, int octaves, int seed)
{
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    float fx = x;
    float fy = y;
    int i;
    for (i = 0; i < octaves; i++) {
        sum += fr_noise2(fx, fy, seed + i * 101) * amp;
        norm += amp;
        fx *= 2.0f;
        fy *= 2.0f;
        amp *= 0.5f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

/* ------------------------------------------------------------------ */
/* Pixel packing (RGBA8888, little-endian: A<<24|B<<16|G<<8|R)         */
/* ------------------------------------------------------------------ */

static inline void fr_unpack(uint32_t px, float rgba[4])
{
    rgba[0] = (float)((px >>  0) & 0xffU) * (1.0f / 255.0f); /* R */
    rgba[1] = (float)((px >>  8) & 0xffU) * (1.0f / 255.0f); /* G */
    rgba[2] = (float)((px >> 16) & 0xffU) * (1.0f / 255.0f); /* B */
    rgba[3] = (float)((px >> 24) & 0xffU) * (1.0f / 255.0f); /* A */
}

static inline uint32_t fr_pack(float r, float g, float b, float a)
{
    uint32_t ri = (uint32_t)(fr_clampf(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t gi = (uint32_t)(fr_clampf(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t bi = (uint32_t)(fr_clampf(b, 0.0f, 1.0f) * 255.0f + 0.5f);
    uint32_t ai = (uint32_t)(fr_clampf(a, 0.0f, 1.0f) * 255.0f + 0.5f);
    return (ai << 24) | (bi << 16) | (gi << 8) | ri;
}

/* Nearest-neighbour sample with coordinate clamping (full-frame safe). */
static inline uint32_t fr_at(const uint32_t *src, int w, int h, int x, int y)
{
    if (w <= 0 || h <= 0 || src == (const uint32_t *)0) return 0xff000000U;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= w) x = w - 1;
    if (y >= h) y = h - 1;
    return src[y * w + x];
}

/* Bilinear sample with clamped coordinates; returns floats 0..1 in rgba[4]. */
static inline void fr_bilinear(const uint32_t *src, int w, int h,
                               float x, float y, float rgba[4])
{
    int x0, y0, x1, y1;
    float tx, ty;
    float c00[4], c10[4], c01[4], c11[4];
    int i;

    if (w <= 0 || h <= 0 || src == (const uint32_t *)0) {
        rgba[0] = rgba[1] = rgba[2] = rgba[3] = 0.0f;
        return;
    }
    if (!(x >= 0.0f)) x = 0.0f; /* also catches NaN */
    if (!(y >= 0.0f)) y = 0.0f;
    if (x > (float)(w - 1)) x = (float)(w - 1);
    if (y > (float)(h - 1)) y = (float)(h - 1);

    x0 = (int)floorf(x);
    y0 = (int)floorf(y);
    x1 = x0 + 1 < w ? x0 + 1 : w - 1;
    y1 = y0 + 1 < h ? y0 + 1 : h - 1;
    tx = x - (float)x0;
    ty = y - (float)y0;

    fr_unpack(src[y0 * w + x0], c00);
    fr_unpack(src[y0 * w + x1], c10);
    fr_unpack(src[y1 * w + x0], c01);
    fr_unpack(src[y1 * w + x1], c11);

    for (i = 0; i < 4; i++) {
        float a = fr_mix(c00[i], c10[i], tx);
        float b = fr_mix(c01[i], c11[i], tx);
        rgba[i] = fr_mix(a, b, ty);
    }
}

/* ------------------------------------------------------------------ */
/* HSV conversion (optional helpers)                                   */
/* ------------------------------------------------------------------ */

static inline void fr_rgb_to_hsv(float r, float g, float b,
                                 float *h, float *s, float *v)
{
    float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    float d = mx - mn;
    float hh = 0.0f;

    *v = mx;
    *s = mx > 0.0f ? d / mx : 0.0f;
    if (d > 1e-6f) {
        if (mx == r)      hh = fmodf((g - b) / d, 6.0f);
        else if (mx == g) hh = (b - r) / d + 2.0f;
        else              hh = (r - g) / d + 4.0f;
        hh *= 60.0f;
        if (hh < 0.0f) hh += 360.0f;
    }
    *h = hh;
}

static inline void fr_hsv_to_rgb(float h, float s, float v,
                                 float *r, float *g, float *b)
{
    float hh = fmodf(h, 360.0f);
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(hh / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float rf = 0.0f, gf = 0.0f, bf = 0.0f;

    if (hh < 60.0f)       { rf = c; gf = x; bf = 0.0f; }
    else if (hh < 120.0f) { rf = x; gf = c; bf = 0.0f; }
    else if (hh < 180.0f) { rf = 0.0f; gf = c; bf = x; }
    else if (hh < 240.0f) { rf = 0.0f; gf = x; bf = c; }
    else if (hh < 300.0f) { rf = x; gf = 0.0f; bf = c; }
    else                  { rf = c; gf = 0.0f; bf = x; }

    *r = fr_clampf(rf + m, 0.0f, 1.0f);
    *g = fr_clampf(gf + m, 0.0f, 1.0f);
    *b = fr_clampf(bf + m, 0.0f, 1.0f);
}

#endif /* FREI0R_COMMON_H */