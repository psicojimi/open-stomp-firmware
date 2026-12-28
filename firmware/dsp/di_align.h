/* build 209: Auto Align for the DI (os_dsp.h DSP_DI). From a capture of the DI (x) and of the chain's output without
 * it (y): the DI's delay (samples, lo .. lo + DI_ALIGN_LAGS - 1) and polarity that add up best in the lows. Both are
 * low-passed alike (400 Hz), then correlated, a slice per call (the main loop). */
#pragma once
#include <stdint.h>
#define DI_ALIGN_N    32768          /* 0.68 s at 48 kHz */
#define DI_ALIGN_LAGS 241            /* 0 .. 5 ms past lo */
#define DI_ALIGN_SKIP 512            /* the first samples left out, so every lag sums the same length */
struct di_align {
    int16_t *x, *y;                  /* DI_ALIGN_N each (filtered in place) */
    int lo, pos, lag;                /* lag: the result, past lo */
    int inv;                         /* the result: 1 inverted */
    float z[2][4], ex, ey, r[DI_ALIGN_LAGS];
};
static inline void di_align_begin(struct di_align *a, int lo)
{
    a->lo = lo < 0 ? 0 : lo > DI_ALIGN_SKIP - DI_ALIGN_LAGS ? DI_ALIGN_SKIP - DI_ALIGN_LAGS : lo;
    a->pos = 0; a->ex = a->ey = 0;
    for (int i = 0; i < 8; i++) (&a->z[0][0])[i] = 0;
}
/* two one-pole pairs: 400 Hz */
static inline void di_align_lp(int16_t *v, int n, float *z)
{
    for (int i = 0; i < n; i++) {
        float s = (float)v[i];
        for (int k = 0; k < 4; k++) s = z[k] += 0.0511f * (s - z[k]);
        v[i] = (int16_t)s;
    }
}
/* 0: more to do; 1: done (lag, inv); -1: no clear answer (quiet, unrelated, or two delays about as good) */
static inline int di_align_step(struct di_align *a)
{
    const int filt = DI_ALIGN_N / 2048;
    if (a->pos < filt) {
        const int o = a->pos++ * 2048;
        di_align_lp(a->x + o, 2048, a->z[0]);
        di_align_lp(a->y + o, 2048, a->z[1]);
        return 0;
    }
    int l = a->pos - filt;
    for (int k = 0; k < 4 && l < DI_ALIGN_LAGS; k++, l++, a->pos++) {
        const int16_t *x = a->x + DI_ALIGN_SKIP - a->lo - l, *y = a->y + DI_ALIGN_SKIP;
        int64_t s = 0;
        for (int i = 0; i < DI_ALIGN_N - DI_ALIGN_SKIP; i++) s += (int32_t)x[i] * y[i];
        a->r[l] = (float)s;
    }
    if (l < DI_ALIGN_LAGS) return 0;
    for (int i = DI_ALIGN_SKIP; i < DI_ALIGN_N; i++) {
        const float u = a->x[i - a->lo], v = a->y[i];
        a->ex += u * u; a->ey += v * v;
    }
    int best = 0;
    for (int i = 1; i < DI_ALIGN_LAGS; i++) if (__builtin_fabsf(a->r[i]) > __builtin_fabsf(a->r[best])) best = i;
    const float b = __builtin_fabsf(a->r[best]);
    if (a->ex <= 0 || a->ey <= 0 || b * b < 0.09f * a->ex * a->ey) return -1;
    for (int i = 0; i < DI_ALIGN_LAGS; i++) {          /* another peak (either sign) about as high */
        const float m = __builtin_fabsf(a->r[i]);
        if (i != best && (i == 0 || m >= __builtin_fabsf(a->r[i - 1])) && (i == DI_ALIGN_LAGS - 1 || m >= __builtin_fabsf(a->r[i + 1]))
            && m > 0.92f * b)
            return -1;
    }
    a->lag = best;
    a->inv = a->r[best] < 0;
    return 1;
}
