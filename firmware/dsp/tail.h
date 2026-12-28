/* Build 207: what the guitar sounds like while a preset loads (Settings > Sound > Preset Change). The effect chain
 * rests; this carries its last output on, from a short history of it:
 *   Fade: that output played backwards (no step where it stops), fading out in 15 ms.
 *   Tail: the same for 5 ms, crossfading into a small reverb (a 4-line feedback delay network whose lines start
 *         out full of the history, so it costs nothing until a preset change and nothing has to be copied).
 * Back from the rest the new chain fades in over 15 ms and the tail fades out over 200 ms. Both chains never run
 * at once. All from the audio interrupt. */
#pragma once
#include <stdint.h>
#ifndef TAIL_FN                                            /* (the pedal: in ITCM, main.c) */
#define TAIL_FN static inline
#define TAIL_RO
#endif

#define TAIL_HIST 8192u                                    /* samples of history (a power of two) */
#define TAIL_IN   720u                                     /* 15 ms: the new chain's fade in, Fade's fade out */
#define TAIL_X    240u                                     /* 5 ms: Tail, from the mirrored output into the reverb */
#define TAIL_OUT  9600u                                    /* 200 ms: the reverb's fade out under the new chain */
enum { TAIL_CUT, TAIL_FADE, TAIL_REVERB };

#define TAIL_D0 1423u                                      /* the lines' lengths (samples, primes) */
#define TAIL_D1 1777u
#define TAIL_D2 2137u
#define TAIL_D3 2557u

struct tail {
    float h[TAIL_HIST], line[TAIL_D0 + TAIL_D1 + TAIL_D2 + TAIL_D3];
    float lp[4];
    uint32_t w, h0, t, k, pos[4];                          /* h0: w at the rest's start; t, k: samples since its start / end */
    int mode, state;                                       /* state: 0 idle, 1 resting, 2 the new chain coming in */
};

static inline void tail_init(struct tail *s)               /* (the memory it is in is not zeroed at start) */
{
    for (uint32_t i = 0; i < TAIL_HIST; i++) s->h[i] = 0.0f;
    s->w = 0; s->state = 0; s->mode = TAIL_CUT;
}

/* one sample of the rest's sound, at s->t */
TAIL_FN void tail_gen(struct tail *s, float *l, float *r)
{
    uint32_t t = s->t++, len = s->mode == TAIL_FADE ? TAIL_IN : TAIL_X;
    float m = 0.0f;
    if (s->mode != TAIL_CUT && t < len) m = s->h[(s->h0 - 1u - t) & (TAIL_HIST - 1u)] * (1.0f - (float)t / (float)len);
    *l = *r = m;
    if (s->mode != TAIL_REVERB) return;
    static const uint32_t TAIL_RO d[4] = {TAIL_D0, TAIL_D1, TAIL_D2, TAIL_D3};
    static const float TAIL_RO g[4] = {0.774f, 0.726f, 0.681f, 0.631f};   /* -60 dB in 0.8 s */
    float y[4], *line = s->line;
    for (int i = 0; i < 4; i++) {
        float x = t < d[i] ? s->h[(s->h0 - d[i] + t) & (TAIL_HIST - 1u)] : line[s->pos[i]];
        s->lp[i] += 0.6f * (x - s->lp[i]);                 /* (damping: the highs die first) */
        y[i] = s->lp[i];
        line += d[i];
    }
    float half = 0.5f * (y[0] + y[1] + y[2] + y[3]);
    line = s->line;
    for (int i = 0; i < 4; i++) {
        line[s->pos[i]] = g[i] * (y[i] - half);            /* (Householder: lossless before the gains) */
        if (++s->pos[i] == d[i]) s->pos[i] = 0;
        line += d[i];
    }
    float a = t < TAIL_X ? (float)t / (float)TAIL_X : 1.0f;
    *l += a * half;
    *r += a * 0.5f * (y[0] - y[1] + y[2] - y[3]);
}

/* a block of the output (r: 0 in mono): kept as history */
TAIL_FN void tail_feed(struct tail *s, const float *l, const float *r, int n)
{
    for (int i = 0; i < n; i++) s->h[s->w++ & (TAIL_HIST - 1u)] = r ? 0.5f * (l[i] + r[i]) : l[i];
}

/* the chain rests: the block to play. mode is read at the rest's start. */
TAIL_FN void tail_rest(struct tail *s, int mode, float *l, float *r, int n)
{
    if (s->state != 1) {
        s->state = 1; s->mode = mode; s->h0 = s->w; s->t = 0;
        for (int i = 0; i < 4; i++) { s->pos[i] = 0; s->lp[i] = 0.0f; }
    }
    for (int i = 0; i < n; i++) {
        float a, b;
        tail_gen(s, &a, &b);
        l[i] = a;
        if (r) r[i] = b;
    }
    tail_feed(s, l, r, n);
}

/* the chain ran: after a rest, bring it in over what is left of the tail */
TAIL_FN void tail_mix(struct tail *s, float *l, float *r, int n)
{
    if (s->state == 1) { s->state = s->mode == TAIL_CUT ? 0 : 2; s->k = 0; }
    if (s->state == 2) {
        uint32_t end = s->mode == TAIL_REVERB ? TAIL_OUT : TAIL_IN;
        for (int i = 0; i < n; i++) {
            float a = 0.0f, b = 0.0f, up = 1.0f;
            if (s->k < end) {
                tail_gen(s, &a, &b);
                float down = 1.0f - (float)s->k / (float)end;
                a *= down; b *= down;
                if (s->k < TAIL_IN) up = (float)s->k / (float)TAIL_IN;
                s->k++;
            }
            l[i] = l[i] * up + a;
            if (r) r[i] = r[i] * up + b;
        }
        if (s->k >= end) s->state = 0;
    }
    tail_feed(s, l, r, n);
}
