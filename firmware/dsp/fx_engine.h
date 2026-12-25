/* One type of an effect block (OD/FX, Comp, EQ, Wah, Mod, Delay, Reverb), as an engine: what the pedal loads as a module (one module per
 * type: dsp/modules/engine.cpp, tools/fxmods.py) and what the desktop builds run compiled in (fx_host_builtin.cpp).
 * Both run the code below, so the pedal and the desktop sound the same.
 *
 * An engine is made (constructed) and started on its memory, then runs block after block, in place:
 *   bool start(float *arena, float fs)       arena: ARENA floats (any content), its lines; false: it can't run
 *   void process(float *x, float *y, int n, bool on, const float *k, float k_ctl, unsigned flags)
 *       x[0..n) in place (n <= 64); y: nullptr (a mono block: x only, as the block always was) or, for a STEREO
 *       engine in a stereo block, the right side, in place (x the left); on: the block's switch; k: its NK knobs
 *       (os_dsp.h dsp_params: od_k / mod_k / delay_k then the time / rev_k; OD/FX type 0: drive, tone, mix; an
 *       installed module's: mk); k_ctl: the knobs' glide this block;
 *       flags: F_CUT (a silent preset change: off now, no fade or tail).
 * It does what the block always did: On / Off fades (Mod) or ring-outs (Delay, Reverb), knob glides. What a block
 * did on a type change (fade out, switch, fade in) is the host's now: os_dsp.cpp fades the old engine out and
 * starts the new one, which comes in from silence (Mod, Delay, Reverb) or from the clean signal (OD/FX). */
#pragma once
#include <stdint.h>
#include "os_math.h"
#include "arm_math.h"
#include "os4_fir.h"
#include "fx_types.h"
#include "od_fx.h"
#include "os_fx.h"

namespace fxe {

constexpr int MAXB = 64;
constexpr unsigned F_CUT = 1u;                            /* = OSFX_F_CUT (sdk/os/osfx_abi.h) */
enum { K_GATE = 0, K_OD = 1, K_EQ = 4, K_MOD = 5, K_DLY = 6, K_REV = 7, K_WAH = 8, K_AMP = 10, K_COMP = 11 };   /* the block kinds (os_dsp.h DSP_KIND) */
constexpr int MAX_NK = 5;                                 /* the most knobs an engine takes (a delay: 4 + time) */
constexpr int TYPES_OD = odfx::T_COUNT, TYPES_MOD = fxt::MOD_TYPES, TYPES_DLY = fxt::DLY_TYPES, TYPES_REV = fxt::REV_TYPES,
              TYPES_COMP = 2, TYPES_EQ = EQ_TYPES, TYPES_WAH = 5,
              TYPES_GATE = 1;                            /* (the Gate: os_dsp.cpp's own; the AMP: none of its own) */
inline int types_of(int kind)
{
    return kind == K_OD ? TYPES_OD : kind == K_MOD ? TYPES_MOD : kind == K_DLY ? TYPES_DLY : kind == K_REV ? TYPES_REV :
           kind == K_COMP ? TYPES_COMP : kind == K_EQ ? TYPES_EQ : kind == K_WAH ? TYPES_WAH : kind == K_GATE ? TYPES_GATE : 0;
}

/* ---- Mod ---------------------------------------------------------------------------------------------------- */
template <int T> struct ModE {
    static constexpr int KIND = K_MOD, NK = fxt::MOD_K;
    static constexpr bool STEREO = fxt::ModT<T>::stereo(T);
    static constexpr uint32_t ARENA = fxt::Mod::LEN;
    fxt::ModT<T> m;
    bool start(float *a, float fs) { m.init(a, fs); return true; }
    void process(float *x, float *y, int n, bool on, const float *k, float kc, unsigned fl)
    {
        if ((fl & F_CUT) && !on) { m.amt = 0.0f; m.warm = 0; }
        m.process(x, n, on, T, k, kc, STEREO ? y : nullptr);
    }
};

/* ---- Delay: k = feedback, mix, the type's own two, then the time (ms) ----------------------------------------- */
template <int T> struct DlyE {
    static constexpr int KIND = K_DLY, NK = fxt::DLY_K + 1;
    static constexpr bool STEREO = true;
    static constexpr uint32_t ARENA = fxt::Delay::LEN;
    fxt::DelayT<T> d;
    bool start(float *a, float fs) { d.init(a, fs); return true; }
    void process(float *x, float *y, int n, bool on, const float *k, float kc, unsigned)
    {
        d.process(x, n, on, T, k[fxt::DLY_K], k, kc, y);
    }
};

/* ---- Reverb: its arena, the type's lines only ------------------------------------------------------------------- */
constexpr int scx(int n) { return (int)((float)n * fxt::S48 + 0.5f); }          /* = fxt::sc, at compile time */
constexpr uint32_t rev_arena(int t)
{
    return t == fxt::REV_HALL ? 4800 + (229 + 173 + 613 + 449) + (1601 + 1867 + 2053 + 2251 + 2399 + 2617 + 2789 + 3011) + 8 * 24
         : t == fxt::REV_PLATE || t == fxt::REV_SHIMMER
             ? 4800 + scx(142) + scx(107) + scx(379) + scx(277) + scx(672) + 64 + scx(4453) + scx(1800) + scx(3720)
               + scx(908) + 64 + scx(4217) + scx(2656) + scx(3163) + (t == fxt::REV_SHIMMER ? 4096 : 0)
         : t == fxt::REV_SPRING ? 2017 + 16 + 1531
         : (1215 + 1293 + 1390 + 1476 + 1548 + 1623 + 1695 + 1760) + 2 * (605 + 480 + 371 + 245) + 4 * fxt::Room::SPREAD;
}
template <int T> struct RevE {
    static constexpr int KIND = K_REV, NK = fxt::REV_K;
    static constexpr bool STEREO = true;
    static constexpr uint32_t ARENA = rev_arena(T);
    fxt::RevT<T> r;
    bool start(float *a, float fs)
    {
        static const float zero[fxt::REV_K] = {0, 0, 0, 0};
        r.init(a, fs, (int)ARENA);
        r.reset(T, zero);                                  /* (to measure it: what it carves must fit) */
        bool fits = r.used <= (int)ARENA;
        r.type = -1;                                       /* (its first block starts it, with its knobs) */
        return fits;
    }
    void process(float *x, float *y, int n, bool on, const float *k, float kc, unsigned fl)
    {
        if ((fl & F_CUT) && !on) { r.send = 0.0f; r.idle = 2000; }
        r.process(x, n, on, T, k, kc, y);
    }
};

/* ---- OD/FX ------------------------------------------------------------------------------------------------------- */
constexpr int OS = 4, TAPS = 160;

/* 4x oversampler (CMSIS-DSP polyphase FIR) */
struct Oversampler {
    arm_fir_interpolate_instance_f32 up;
    arm_fir_decimate_instance_f32 down;
    float up_coef[TAPS];                                   /* x OS: zero-stuffing loses OS x gain */
    float up_state[TAPS / OS + MAXB - 1];
    float down_state[TAPS + OS * MAXB - 1];
    void init(int block)
    {
        for (int i = 0; i < TAPS; i++) up_coef[i] = os4_fir[i] * OS;
        arm_fir_interpolate_init_f32(&up, OS, TAPS, up_coef, up_state, block);
        arm_fir_decimate_init_f32(&down, TAPS, OS, os4_fir, down_state, OS * block);
    }
};

/* soft clipper: rational tanh approximation, slight bias for even harmonics */
inline float softclip(float x)
{
    if (x > 3.0f) x = 3.0f;
    if (x < -3.0f) x = -3.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
constexpr float BIAS = 0.12f;
constexpr float BIAS_OUT = 0.12f * (27.0f + 0.0144f) / (27.0f + 9.0f * 0.0144f);   /* softclip(BIAS) */

/* RBJ low-pass through CMSIS biquad (coefficients b0 b1 b2 -a1 -a2, normalised by a0) */
struct Tone {
    arm_biquad_cascade_df2T_instance_f32 bq;
    float coef[5], state[2];
    float cur = -1, fs = 48000.0f;
    void set(float t)
    {
        if (t - cur < 0.002f && cur - t < 0.002f) return;
        cur = t;
        float fc = 800.0f * osm::exp2(t * 4.3219f);      /* 800 Hz .. 16 kHz */
        if (fc > 0.45f * fs) fc = 0.45f * fs;
        float w = 2.0f * 3.14159265358979f * fc / fs, cw = osm::cos(w), sw = osm::sin(w);
        float alpha = sw / (2.0f * 0.7071f), a0 = 1.0f + alpha;
        coef[0] = (1.0f - cw) * 0.5f / a0;
        coef[1] = (1.0f - cw) / a0;
        coef[2] = coef[0];
        coef[3] = 2.0f * cw / a0;                          /* -a1/a0 */
        coef[4] = -(1.0f - alpha) / a0;                    /* -a2/a0 */
    }
    void init(float f) { fs = f; state[0] = state[1] = 0; cur = -1; set(1.0f); arm_biquad_cascade_df2T_init_f32(&bq, 1, coef, state); }
};

inline float glide(float cur, float target, float k) { return cur + (target - cur) * k; }

/* type T (odfx::T_*): type 0 is the original drive (k: drive 0..1 -> 0..40 dB into the 4x oversampled clipper, tone,
 * mix), 1..9 odfx::OdFx (k: its four knobs, 0..1). On / off crossfades with the dry signal (8 ms); a new engine
 * comes in from the clean signal (8 ms), as a type change always did, after running unheard for 25 ms: its filters,
 * oversampler and the input's peak level (where a compressor starts) settle first, as they had in the one shared
 * drive state the types used to have. */
template <int T> struct OdE {
    static constexpr int KIND = K_OD, NK = 4;
    static constexpr bool STEREO = false;
    static constexpr uint32_t ARENA = 0;
    float fs = 48000.0f;
    Oversampler ovs;
    Tone tone;
    odfx::OdFxT<T == odfx::T_DRIVE ? -1 : T> od;
    float s_drive_gain = 1, s_comp = 1, s_mix = 1, s_bypass = 0, s_tone = 1, s_fade = 0;
    bool first = true;
    int warm = 0;                                          /* samples still to run unheard */
    float wet[MAXB], dry[MAXB], ob[MAXB], up[OS * MAXB];

    bool start(float *, float f)
    {
        fs = f;
        ovs.init(MAXB);
        tone.init(f);
        od.init(f);
        s_drive_gain = 1.0f; s_comp = 1.0f; s_mix = 1.0f; s_bypass = 0.0f; s_tone = 1.0f; s_fade = 0.0f;
        first = true;
        warm = (int)(0.025f * f);
        return true;
    }
    /* (noinline: as before build 77, where it was not inlined into its module: its cost) */
    __attribute__((noinline)) void process(float *x, float *, int n, bool on, const float *k, float kc, unsigned fl)
    {
        float blk = (float)n / fs, kb = blk / (blk + 0.008f), inv = 1.0f / (float)n;
        if (first) { first = false; s_bypass = on ? 0.0f : 1.0f; }   /* (it came in from clean anyway) */
        if ((fl & F_CUT) && !on) s_bypass = 1.0f;
        float t_byp = on ? 0.0f : 1.0f;
        float g0 = 0, g1 = 0, c0 = 0, c1 = 0, m0 = 0, m1 = 0;
        if (T == odfx::T_DRIVE) {
            float drive = k[0] < 0 ? 0 : k[0] > 1 ? 1 : k[0];
            float t_gain = osm::pow10(2.0f * drive);       /* 0..40 dB */
            float t_comp = osm::pow10(-0.8f * drive);      /* = t_gain^-0.4: rough loudness compensation */
            float t_mix = k[2] < 0 ? 0 : k[2] > 1 ? 1 : k[2];
            s_tone = glide(s_tone, k[1], kc);
            tone.set(s_tone);
            g0 = s_drive_gain; g1 = glide(g0, t_gain, kc);
            c0 = s_comp; c1 = glide(c0, t_comp, kc);
            m0 = s_mix; m1 = glide(m0, t_mix, kc);
        }
        float b0 = s_bypass, b1 = glide(b0, t_byp, kb);
        if (t_byp >= 1.0f && b0 >= 0.9999f) {              /* off and faded out: the signal as it is */
            s_drive_gain = g1; s_comp = c1; s_mix = m1; s_bypass = 1.0f;
            return;
        }
        for (int i = 0; i < n; i++) dry[i] = x[i];
        float step = (float)n / fs / 0.008f, f0 = s_fade, f1 = f0 + step > 1.0f ? 1.0f : f0 + step;
        if (warm > 0) { warm -= n; f1 = 0.0f; }            /* (settling: unheard) */
        if (T == odfx::T_DRIVE) {
            for (int i = 0; i < n; i++) wet[i] = x[i] * (g0 + (g1 - g0) * (float)(i + 1) * inv);
            arm_fir_interpolate_f32(&ovs.up, wet, up, (uint32_t)n);                 /* drive at 4x */
            for (int i = 0; i < OS * n; i++) up[i] = softclip(up[i] + BIAS) - BIAS_OUT;
            arm_fir_decimate_f32(&ovs.down, up, wet, (uint32_t)(OS * n));
            arm_biquad_cascade_df2T_f32(&tone.bq, wet, wet, (uint32_t)n);           /* tone */
            for (int i = 0; i < n; i++) {                                           /* blend */
                float f = (float)(i + 1) * inv;
                float cc = c0 + (c1 - c0) * f, m = m0 + (m1 - m0) * f;
                ob[i] = dry[i] * (1.0f - m) + wet[i] * cc * m;
            }
        } else {
            od.process(T, k, dry, ob, n, kc, &ovs.up, &ovs.down, up);
        }
        bool fading = f0 != 1.0f || f1 != 1.0f;
        for (int i = 0; i < n; i++) {
            float f = (float)(i + 1) * inv, b = b0 + (b1 - b0) * f;
            float processed = ob[i];
            if (fading) processed = dry[i] + (processed - dry[i]) * (f0 + (f1 - f0) * f);
            x[i] = processed * (1.0f - b) + dry[i] * b;
        }
        s_drive_gain = g1; s_comp = c1; s_mix = m1; s_bypass = b1;
        s_fade = f1;
    }
};

/* ---- Comp: Red Comp, RS Comp (od_fx.h types 1, 2, in the OD/FX block before build 177) ---------------------------- */
template <int T> struct CompE : OdE<T + 1> { static constexpr int KIND = K_COMP; };

/* ---- EQ (os_fx.h; build 178: modules, in os_dsp.cpp before) ------------------------------------------------------
 * k: the type's knobs in natural units (eq_design.h). A new engine starts at its settings and comes in from the dry
 * signal over 8 ms; from there on everything glides, Off to flat. */
template <int T> struct EqE {
    static constexpr int KIND = K_EQ, NK = T == EQT_G6 ? 7 : T == EQT_G10 ? 11 : EQ_K;
    static constexpr bool STEREO = true;
    static constexpr uint32_t ARENA = 0;
    osfx::Eq l, r;
    bool first = true, two = false;                        /* two: the right side ran last block (else it starts as the left) */
    float fade = 0.0f, dry[2][MAXB];
    bool start(float *, float fs) { l.init(fs); r.init(fs); first = true; two = false; fade = 0.0f; return true; }
    void process(float *x, float *y, int n, bool on, const float *k, float kc, unsigned)
    {
        if (first) {
            first = false;
            if (on) l.snap(T, k); else fade = 1.0f;
        }
        if (y && !two) osfx::copy_eq(r, l);
        two = y != nullptr;
        const bool in = fade < 1.0f;
        if (in) for (int i = 0; i < n; i++) { dry[0][i] = x[i]; if (y) dry[1][i] = y[i]; }
        l.process(x, n, on, T, k, kc);
        if (y) r.process(y, n, on, T, k, kc);
        if (!in) return;
        float f0 = fade, f1 = f0 + (float)n / (0.008f * l.fs);
        if (f1 > 1.0f) f1 = 1.0f;
        for (int i = 0; i < n; i++) {
            float f = f0 + (f1 - f0) * (float)(i + 1) / (float)n;
            x[i] = dry[0][i] + (x[i] - dry[0][i]) * f;
            if (y) y[i] = dry[1][i] + (y[i] - dry[1][i]) * f;
        }
        fade = f1;
    }
};

/* ---- Wah (v60e; a module per model since build 178) ----------------------------------------------------------------
 * A resonant band-pass (TPT state-variable filter) swept by the pedal (k[0], 0 heel .. 1 toe) from the model's heel to
 * its toe frequency, its Q from the heel's to the toe's (real wahs get less peaky as they open), plus a little of the
 * input (the model's leak: the low end and body a real wah lets through, ~-20 dB). k[1] mix with the dry signal, k[2]
 * level (dB). Switched on / off over ~10 ms; off: no cost. The models are rough targets read off published response
 * curves, named by what they sound like:
 *   Classic: the common US wah (~420 Hz .. 2.1 kHz, Q ~5.5 .. 3.5); Vintage: the 60s British one (narrower sweep,
 *   softer peak); Vocal: a boutique high-Q inductor wah (throaty); Wide: a long sweep; Bass: low range, more body. */
struct WahModel { float f0, f1, q0, q1, leak, gain; };
constexpr WahModel wah_models[TYPES_WAH] = {
    {420.0f, 2100.0f, 5.5f, 3.5f, 0.10f, 2.0f},            /* Classic */
    {480.0f, 1600.0f, 3.5f, 2.6f, 0.16f, 1.8f},            /* Vintage */
    {380.0f, 2000.0f, 8.0f, 5.5f, 0.07f, 2.2f},            /* Vocal */
    {280.0f, 3000.0f, 5.0f, 3.0f, 0.10f, 2.0f},            /* Wide */
    {180.0f, 1200.0f, 4.0f, 3.0f, 0.30f, 1.8f},            /* Bass */
};
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
template <int T> struct WahE {
    static constexpr int KIND = K_WAH, NK = 3;
    static constexpr bool STEREO = false;
    static constexpr uint32_t ARENA = 0;
    float fs = 48000.0f, ic1 = 0, ic2 = 0, pos = 0, mix = 0, lvl = 1;
    bool start(float *, float f) { fs = f; ic1 = ic2 = pos = mix = 0.0f; lvl = 1.0f; return true; }
    void process(float *x, float *, int n, bool on, const float *kn, float k, unsigned fl)
    {
        if ((fl & F_CUT) && !on) mix = 0.0f;
        float want = on ? 1.0f : 0.0f, inv = 1.0f / (float)n;
        if (want == 0.0f && mix == 0.0f) return;
        static constexpr WahModel m = wah_models[T];
        float t = clampf(kn[0], 0.0f, 1.0f);
        float l1 = osm::exp2(clampf(kn[2], -24.0f, 12.0f) * 0.16609640f);   /* dB -> gain */
        if (mix == 0.0f) { pos = t; ic1 = ic2 = 0.0f; lvl = l1; }
        pos = glide(pos, t, k);
        float m0 = mix, m1 = glide(mix, want, k), l0 = lvl;
        lvl = glide(lvl, l1, k);
        if (m1 < 1e-4f && want == 0.0f) m1 = 0.0f;
        if (m1 > 0.9999f && want == 1.0f) m1 = 1.0f;
        float fc = clampf(m.f0 * osm::exp2(osm::log2(m.f1 / m.f0) * pos), 40.0f, 0.42f * fs);
        float g = fxt::tanf_(3.14159265f * fc / fs), kq = 1.0f / (m.q0 + (m.q1 - m.q0) * pos);
        float a1 = 1.0f / (1.0f + g * (g + kq)), a2 = g * a1, a3 = g * a2;
        float wet = clampf(kn[1], 0.0f, 1.0f), bp = m.gain * kq;
        for (int i = 0; i < n; i++) {
            float v3 = x[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
            float f = (float)(i + 1) * inv, mm = m0 + (m1 - m0) * f, lv = l0 + (lvl - l0) * f;
            float y = x[i] + wet * (bp * v1 + m.leak * x[i] - x[i]);
            x[i] += mm * (y * lv - x[i]);
        }
        mix = m1;
        if (mix == 0.0f) ic1 = ic2 = 0.0f;
    }
};

/* the engine for (kind, type) */
template <int K, int T> struct Pick;
template <int T> struct Pick<K_OD, T> { using E = OdE<T>; };
template <int T> struct Pick<K_MOD, T> { using E = ModE<T>; };
template <int T> struct Pick<K_DLY, T> { using E = DlyE<T>; };
template <int T> struct Pick<K_REV, T> { using E = RevE<T>; };
template <int T> struct Pick<K_COMP, T> { using E = CompE<T>; };
template <int T> struct Pick<K_EQ, T> { using E = EqE<T>; };
template <int T> struct Pick<K_WAH, T> { using E = WahE<T>; };

} // namespace fxe
