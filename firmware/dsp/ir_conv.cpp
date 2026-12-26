/* The Cab's IR convolution (see ir_conv.h) and the partitioned convolution engine (pconv.h). */
#include "ir_conv.h"
#include "pconv.h"

namespace {

constexpr int N = 2 * IR_BLOCK;          /* FFT size */
constexpr int PMAX = IR_MAX / IR_BLOCK;  /* 128 partitions; a power of two (ring index masking) */
static_assert((PMAX & (PMAX - 1)) == 0, "PMAX must be a power of two");

const float tw_re[32] = {1.0f, 0.995184727f, 0.98078528f, 0.956940336f, 0.923879533f, 0.881921264f,
    0.831469612f, 0.773010453f, 0.707106781f, 0.634393284f, 0.555570233f, 0.471396737f, 0.382683432f,
    0.290284677f, 0.195090322f, 0.0980171403f, 0.0f, -0.0980171403f, -0.195090322f, -0.290284677f,
    -0.382683432f, -0.471396737f, -0.555570233f, -0.634393284f, -0.707106781f, -0.773010453f,
    -0.831469612f, -0.881921264f, -0.923879533f, -0.956940336f, -0.98078528f, -0.995184727f};
const float tw_im[32] = {0.0f, -0.0980171403f, -0.195090322f, -0.290284677f, -0.382683432f, -0.471396737f,
    -0.555570233f, -0.634393284f, -0.707106781f, -0.773010453f, -0.831469612f, -0.881921264f,
    -0.923879533f, -0.956940336f, -0.98078528f, -0.995184727f, -1.0f, -0.995184727f, -0.98078528f,
    -0.956940336f, -0.923879533f, -0.881921264f, -0.831469612f, -0.773010453f, -0.707106781f,
    -0.634393284f, -0.555570233f, -0.471396737f, -0.382683432f, -0.290284677f, -0.195090322f,
    -0.0980171403f};

/* the Cab: P = PMAX, in DTCM; build 139: the second Cab's (engine 1) in OCRAM */
float H0[2 * PC_BINS * PMAX], X0[2 * PC_BINS * PMAX];
float frame[N];
__attribute__((section(".ocram.cab1"), aligned(8))) float mem1[4 * PC_BINS * PMAX + N];
struct CabE {
    PConv cab;
    int loaded;
    uint32_t length, skip;                   /* skip: leading silence dropped at load */
    /* v73: the Cab's Length (ir_set_len): the last partition in use is faded out over its 32 samples (a half cosine),
     * its own samples kept in bk to undo it (faded: its index, -1 none) */
    uint32_t want_len;
    int faded;
    float bk[IR_BLOCK];
};
CabE ce_[IR_ENGINES];                    /* (zero-initialized, not in .data: C() gives each its memory) */
CabE &C(int e)
{
    CabE &c = ce_[e];
    if (!c.cab.H) {
        c.cab.H = e ? mem1 : H0;                          /* (the rest of it: zero) */
        c.cab.X = e ? mem1 + 2 * PC_BINS * PMAX : X0;
        c.cab.frame = e ? mem1 + 4 * PC_BINS * PMAX : frame;
        c.cab.P = PMAX;
        c.faded = -1;
    }
    return c;
}

uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
float rdf(const uint8_t *p) { uint32_t v = rd32(p); float f; __builtin_memcpy(&f, &v, 4); return f; }

}  // namespace

/* ---- the 64-point real FFT, through a 32-point complex one -------------------------------------- */
namespace {

const uint8_t br5[32] = {0, 16, 8, 24, 4, 20, 12, 28, 2, 18, 10, 26, 6, 22, 14, 30,
                         1, 17, 9, 25, 5, 21, 13, 29, 3, 19, 11, 27, 7, 23, 15, 31};

/* z: 32 complex, interleaved, in bit-reversed order; out in order */
/* (O2, and the two below not inlined: the code stays small, the ITCM is the effects' too) */
__attribute__((optimize("O2"))) void fft32(float *z)
{
    for (int i = 0; i < 64; i += 8) {                  /* the first two stages have no multiplies */
        float *q = z + i;
        const float ar = q[0] + q[2], ai = q[1] + q[3], br = q[0] - q[2], bi = q[1] - q[3];
        const float cr = q[4] + q[6], ci = q[5] + q[7], dr = q[4] - q[6], di = q[5] - q[7];
        q[0] = ar + cr; q[1] = ai + ci; q[4] = ar - cr; q[5] = ai - ci;
        q[2] = br + di; q[3] = bi - dr; q[6] = br - di; q[7] = bi + dr;
    }
    for (int size = 8; size <= 32; size *= 2) {
        const int half = size / 2, step = 64 / size;   /* (tw: e^(-2 pi i k / 64)) */
        for (int k = 0; k < half; k++) {
            const float wr = tw_re[k * step], wi = tw_im[k * step];
            for (int a = k; a < 32; a += size) {
                float *u = z + 2 * a, *v = u + 2 * half;
                const float tr = v[0] * wr - v[1] * wi, ti = v[0] * wi + v[1] * wr;
                v[0] = u[0] - tr; v[1] = u[1] - ti;
                u[0] += tr; u[1] += ti;
            }
        }
    }
}

/* Bins 0..32 of the 64 real samples x, to X[2 k stride] (re) and X[2 k stride + 1] (im) */
__attribute__((noinline)) void rfft64(const float *x, float *X, int stride)
{
    float z[64];
    for (int i = 0; i < 32; i++) { z[2 * br5[i]] = x[2 * i]; z[2 * br5[i] + 1] = x[2 * i + 1]; }
    fft32(z);
    X[0] = z[0] + z[1]; X[1] = 0.0f;
    X[64 * stride] = z[0] - z[1]; X[64 * stride + 1] = 0.0f;
    for (int k = 1; k < 32; k++) {
        const float ar = z[2 * k], ai = z[2 * k + 1], br = z[2 * (32 - k)], bi = -z[2 * (32 - k) + 1];
        const float er = 0.5f * (ar + br), ei = 0.5f * (ai + bi), pr = 0.5f * (ai - bi), pi = -0.5f * (ar - br);
        const float wr = tw_re[k], wi = tw_im[k];
        X[2 * k * stride] = er + wr * pr - wi * pi;
        X[2 * k * stride + 1] = ei + wr * pi + wi * pr;
    }
}

/* The inverse, unscaled, of bins 0..32 (yr / yi): sample 2 n is z[2 n], sample 2 n + 1 is -z[2 n + 1] */
__attribute__((noinline)) void irfft64(const float *yr, const float *yi, float *z)
{
    for (int k = 0; k < 32; k++) {
        const float ar = yr[k], ai = yi[k], br = yr[32 - k], bi = -yi[32 - k];
        const float er = ar + br, ei = ai + bi, dr = ar - br, di = ai - bi;
        const float wr = tw_re[k], wi = -tw_im[k];
        const float pr = wr * dr - wi * di, pi = wr * di + wi * dr;
        z[2 * br5[k]] = er - pi;
        z[2 * br5[k] + 1] = -(ei + pr);
    }
    fft32(z);
}

/* (a macro: four of these per turn of the loop below, in two independent sums, so the FPU doesn't wait) */
#define PC_MAC(re, im)                                        \
    do {                                                      \
        const float a = h[0], b_ = h[1], c = x[0], d = x[1];  \
        h += 2; x += 2;                                       \
        re = __builtin_fmaf(a, c, re);                        \
        im = __builtin_fmaf(a, d, im);                        \
        re = __builtin_fmaf(-b_, d, re);                      \
        im = __builtin_fmaf(b_, c, im);                       \
    } while (0)

}  // namespace

/* ---- PConv ---------------------------------------------------------------------------------- */
void PConv::init(float *mem, int P_)
{
    P = P_;
    H = mem; X = H + 2 * PC_BINS * P; frame = X + 2 * PC_BINS * P;
    parts = lim = 0;
    reset();
}

__attribute__((cold)) void PConv::set_part(int k, const float *x)
{
    float t[N];
    for (int i = 0; i < N; i++) t[i] = i < IR_BLOCK ? x[i] * (1.0f / N) : 0.0f;
    rfft64(t, H + 2 * k, P);
}

/* the unscaled inverse of H (the 1/64 is in it) */
__attribute__((cold)) void PConv::get_part(int k, float *x) const
{
    float yr[PC_BINS], yi[PC_BINS], z[N];
    for (int j = 0; j < PC_BINS; j++) { yr[j] = H[2 * (j * P + k)]; yi[j] = H[2 * (j * P + k) + 1]; }
    irfft64(yr, yi, z);
    for (int i = 0; i < IR_BLOCK / 2; i++) { x[2 * i] = z[2 * i]; x[2 * i + 1] = -z[2 * i + 1]; }
}

void PConv::reset()
{
    for (int i = 0; i < N; i++) frame[i] = 0.0f;
    head = 0;
    fill = 0;
}

void PConv::process(const float *in, float *out, int n)
{
    const int mask = P - 1;
    for (int b = 0; b < n; b += IR_BLOCK) {
        for (int i = 0; i < IR_BLOCK; i++) { frame[i] = frame[i + IR_BLOCK]; frame[i + IR_BLOCK] = in[b + i]; }
        head = (head - 1) & mask;                        /* backwards: older blocks are further on */
        rfft64(frame, X + 2 * head, P);
        if (fill < P) fill++;

        /* Y_j = sum over k < used of H_j[k] * X_j[head + k], wrapping to the start of the ring */
        const int used = lim < fill ? lim : fill;
        const int n1 = used < P - head ? used : P - head, n2 = used - n1;
        float yr[PC_BINS], yi[PC_BINS];
        for (int j = 0; j < PC_BINS; j++) {
            const float *h = H + 2 * j * P, *x = X + 2 * (j * P + head);
            float r0 = 0.0f, i0 = 0.0f, r1 = 0.0f, i1 = 0.0f;
            for (int pass = 0, cnt = n1; pass < 2; pass++, cnt = n2, x = X + 2 * j * P) {
                for (; cnt >= 4; cnt -= 4) { PC_MAC(r0, i0); PC_MAC(r1, i1); PC_MAC(r0, i0); PC_MAC(r1, i1); }
                for (; cnt > 0; cnt--) PC_MAC(r0, i0);
            }
            yr[j] = r0 + r1; yi[j] = i0 + i1;
        }
        float z[N];
        irfft64(yr, yi, z);
        for (int i = 0; i < IR_BLOCK / 2; i++) {          /* the last 32 samples */
            out[b + 2 * i] = z[IR_BLOCK + 2 * i];
            out[b + 2 * i + 1] = -z[IR_BLOCK + 2 * i + 1];
        }
    }
}

/* ---- the Cab -------------------------------------------------------------------------------- */
namespace {
void unfade(CabE &c)
{
    if (c.faded < 0) return;
    c.cab.set_part(c.faded, c.bk);
    c.faded = -1;
}
void fade(CabE &c, int k)                                /* partition k fades out over its 32 samples (its own in bk) */
{
    float x[IR_BLOCK];
    c.cab.get_part(k, c.bk);
    for (int i = 0; i < IR_BLOCK; i++) x[i] = c.bk[i] * (0.5f + 0.5f * tw_re[i]);   /* cos(pi i / 32) */
    c.cab.set_part(k, x);
    c.faded = k;
}
/* the Length: partitions in use, the last faded out (main loop; the audio meanwhile may use a half-changed partition
 * for a block: the IR's tail, not heard) */
void apply_len(CabE &c)
{
    PConv &cab = c.cab;
    int lp = c.want_len ? (int)((c.want_len + IR_BLOCK - 1) / IR_BLOCK) : cab.parts;
    if (lp > cab.parts) lp = cab.parts;
    if (lp < 1) lp = 1;
    if (lp == cab.lim && (lp == cab.parts) == (c.faded < 0)) return;
    if (lp < cab.lim) {                                  /* shorter: fade the new last one, then stop using the rest */
        unfade(c);
        if (lp < cab.parts) fade(c, lp - 1);
        cab.lim = lp;
    } else {                                             /* longer: use them, then fade the new last one */
        cab.lim = lp;
        unfade(c);
        if (lp < cab.parts) fade(c, lp - 1);
    }
}
}  // namespace

extern "C" int ir_validate(const void *blob, size_t len)
{
    const uint8_t *p = (const uint8_t *)blob;
    if (!p || len < 20 || p[0] != 'O' || p[1] != 'S' || p[2] != 'I' || p[3] != 'R' || rd32(p + 4) != 1) return -1;
    uint32_t n = rd32(p + 8);
    if (n < 1 || n > IR_MAX || len != 16 + (size_t)n * 4) return -2;
    float sr = rdf(p + 12);
    if (!(sr > 47999.0f && sr < 48001.0f)) return -3;
    for (uint32_t i = 0; i < n; i++) {
        float v = rdf(p + 16 + 4 * i);
        if (!(v > -64.0f && v < 64.0f)) return -4;           /* NaN, inf or absurd */
    }
    return 0;
}

extern "C" int ir_load_at(int en, const void *blob, size_t len)
{
    int e = ir_validate(blob, len);
    if (e) return e;
    if (en < 0 || en >= IR_ENGINES) return -5;
    CabE &c = C(en);
    PConv &cab = c.cab;
    const uint8_t *p = (const uint8_t *)blob;
    c.loaded = 0;
    uint32_t length = rd32(p + 8), skip;
    /* Silence before the impulse (mic distance left in, padding) only delays the sound: start 2 samples before the
     * first one within 40 dB of the peak (v38; tools/ir2os.py trims new files the same way) */
    auto mag = [p](uint32_t i) { float v = rdf(p + 16 + 4 * i); return v < 0 ? -v : v; };
    float peak = 0.0f;
    for (uint32_t i = 0; i < length; i++) if (mag(i) > peak) peak = mag(i);
    uint32_t on = 0;
    while (on < length && mag(on) < peak * 0.01f) on++;
    skip = on > 2 ? on - 2 : 0;
    length -= skip;
    c.skip = skip; c.length = length;
    p += 4 * skip;                                       /* (sample s is now at p + 16 + 4 s) */
    cab.parts = (int)((length + IR_BLOCK - 1) / IR_BLOCK);
    float x[IR_BLOCK];
    for (int k = 0; k < cab.parts; k++) {
        for (int i = 0; i < IR_BLOCK; i++) {
            uint32_t sm = (uint32_t)(k * IR_BLOCK + i);
            x[i] = sm < length ? rdf(p + 16 + 4 * sm) : 0.0f;
        }
        cab.set_part(k, x);
    }
    cab.lim = cab.parts;
    c.faded = -1;
    apply_len(c);
    cab.reset();
    c.loaded = 1;
    return 0;
}

/* Cheap enough for the audio interrupt: the ring is not cleared, only entries written since are used. */
extern "C" void ir_reset_at(int en) { C(en).cab.reset(); }
extern "C" void ir_unload_at(int en) { C(en).loaded = 0; }
extern "C" int ir_loaded_at(int en) { return C(en).loaded; }
extern "C" uint32_t ir_length_at(int en) { return C(en).loaded ? C(en).length : 0; }
extern "C" uint32_t ir_skipped_at(int en) { return C(en).loaded ? C(en).skip : 0; }
extern "C" void ir_set_len_at(int en, uint32_t n) { CabE &c = C(en); c.want_len = n; if (c.loaded) apply_len(c); }
extern "C" uint32_t ir_used_at(int en) { return C(en).loaded ? (uint32_t)C(en).cab.lim * IR_BLOCK : 0; }

extern "C" void ir_process_at(int en, const float *in, float *out, int n)
{
    CabE &c = C(en);
    if (!c.loaded) {
        if (out != in) for (int i = 0; i < n; i++) out[i] = in[i];
        return;
    }
    c.cab.process(in, out, n);
}

/* engine 0: the first Cab (the API before build 139) */
extern "C" int ir_load(const void *blob, size_t len) { return ir_load_at(0, blob, len); }
extern "C" void ir_reset(void) { ir_reset_at(0); }
extern "C" void ir_unload(void) { ir_unload_at(0); }
extern "C" int ir_loaded(void) { return ir_loaded_at(0); }
extern "C" uint32_t ir_length(void) { return ir_length_at(0); }
extern "C" uint32_t ir_skipped(void) { return ir_skipped_at(0); }
extern "C" void ir_set_len(uint32_t n) { ir_set_len_at(0, n); }
extern "C" uint32_t ir_used(void) { return ir_used_at(0); }
extern "C" void ir_process(const float *in, float *out, int n) { ir_process_at(0, in, out, n); }
