// build 209: the DI block. Measures the drives' delay and checks the DI's sum.
#include "os_dsp.h"
#include "di_align.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
static const int DI = DSP_X0 + DSP_DI;
static dsp_params base()
{
    dsp_params p;
    memset(&p, 0, sizeof p);
    p.level = 1; p.drive = 0; p.tone = 1; p.mix = 1;
    p.x[DSP_DI].on = 1; p.x[DSP_DI].k[4] = 20; p.x[DSP_DI].k[5] = 20000;
    return p;
}
static std::vector<float> run(dsp_params p, const std::vector<float> &in, std::vector<float> *r = nullptr)
{
    dsp_init(48000);
    std::vector<float> out(in.size()), right(in.size());
    for (size_t i = 0; i + 32 <= in.size(); i += 32) {
        p.out_r = &right[i];
        dsp_process(&in[i], &out[i], 32, &p);
    }
    if (r) *r = right;
    return out;
}
static std::vector<float> noise(float a)
{
    std::vector<float> x(48000);
    unsigned s = 1;
    float lp = 0;
    for (float &v : x) { s = s * 1103515245u + 12345u; lp += 0.2f * (((s >> 8 & 0xFFFF) / 32768.0f - 1) - lp); v = a * lp; }
    return x;
}
static int lag_of(const std::vector<float> &x, const std::vector<float> &y)
{
    int best = 0; double bv = 0;
    for (int l = 0; l < 400; l++) {
        double s = 0;
        for (int i = 24000; i < 40000; i++) s += (double)x[i - l] * y[i];
        if (std::fabs(s) > std::fabs(bv)) { bv = s; best = l; }
    }
    return best;
}
static int fails;
static void check(bool ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }
int main()
{
    auto in = noise(0.05f);
    for (int t = 0; t < 10; t++) {
        dsp_params p = base();
        p.chain_n = 1; p.chain[0] = 1; p.drive_on = 1; p.od_type = (float)t;
        for (float &k : p.od_k) k = 0.3f;
        printf("     drive type %d: %d samples\n", t, lag_of(in, run(p, in)));
    }
    dsp_params empty = base();
    empty.chain_n = -1;
    auto ref = run(empty, in);
    dsp_params d = base();
    d.chain_n = 1; d.chain[0] = DI;
    auto o = run(d, in);
    float e = 0;
    for (size_t i = 4800; i < in.size(); i++) e = std::fmax(e, std::fabs(o[i] - 2 * ref[i]));
    check(e < 1e-3f, "DI alone at 0 dB: the signal twice");
    d.x[DSP_DI].on = 0;
    o = run(d, in);
    check(!memcmp(o.data(), ref.data(), o.size() * 4), "DI off: sample for sample as without it");
    d.x[DSP_DI].on = 1; d.x[DSP_DI].k[2] = 1;
    o = run(d, in);
    e = 0;
    for (size_t i = 4800; i < in.size(); i++) e = std::fmax(e, std::fabs(o[i]));
    check(e < 1e-3f, "inverted: it cancels");
    for (int geq = 0; geq < 2; geq++) {                    // DI then drive: aligned
        dsp_params p = base(), q;
        p.chain_n = 2; p.chain[0] = DI; p.chain[1] = 1; p.drive_on = 1; p.od_type = 3; p.x[DSP_DI].k[6] = (float)geq;
        q = p; q.x[DSP_DI].on = 0;
        auto wet = run(q, in), sum = run(p, in);
        std::vector<float> di(in.size());
        for (size_t i = 0; i < in.size(); i++) di[i] = sum[i] - wet[i];
        int l = lag_of(ref, di);
        printf("     DI lag behind the input %d, comp %d\n", l, dsp_di_comp());
        check(l == 40 && dsp_di_comp() == 40, geq ? "one drive after the DI: delayed 40 (skips global EQ)" : "one drive after the DI: delayed 40");
    }
    d = base(); d.chain_n = 1; d.chain[0] = DI; d.out_stereo = 1; d.x[DSP_DI].k[1] = 1;
    std::vector<float> r;
    o = run(d, in, &r);
    e = 0; float er = 0;
    for (size_t i = 4800; i < in.size(); i++) { e = std::fmax(e, std::fabs(o[i] - ref[i])); er = std::fmax(er, std::fabs(r[i] - 2 * ref[i])); }
    check(e < 1e-3f && er < 1e-3f, "stereo, panned right: DI on the right only");
    for (int inv = 0; inv < 2; inv++) {                    // Auto Align: a known delay, through the pedal's capture
        static int16_t cx[DI_ALIGN_N], cy[DI_ALIGN_N];
        static di_align a;
        std::vector<float> m(72000);
        unsigned s = 7; float env = 0;
        for (size_t i = 0; i < m.size(); i++) {
            if (i % 9000 == 0) { env = 0.3f; s = s * 1103515245u + 12345u; }
            env *= 0.9996f;
            m[i] = env * std::sin(2 * 3.14159265f * (55.0f + (s >> 16) % 60) * (float)i / 48000.0f);
        }
        dsp_params p = base();
        p.chain_n = 2; p.chain[0] = DI; p.chain[1] = 1; p.drive_on = 1; p.od_type = 3;
        dsp_init(48000);
        dsp_di_capture(cx, cy, DI_ALIGN_N);
        float o[32];
        for (size_t i = 0; i + 32 <= m.size(); i += 32) dsp_process(&m[i], o, 32, &p);
        dsp_di_capture(nullptr, nullptr, 0);
        // the chain's part, replaced by a known one: the DI 40 + 96 samples late
        for (int i = DI_ALIGN_N - 1; i >= 0; i--) cy[i] = i < 136 ? 0 : (int16_t)((inv ? -1 : 1) * cx[i - 136]);
        a.x = cx; a.y = cy;
        di_align_begin(&a, 40);
        int rc;
        while (!(rc = di_align_step(&a))) {}
        printf("     align rc %d lag %d inv %d\n", rc, a.lag, a.inv);
        check(rc == 1 && a.lag == 96 && a.inv == inv, "Auto Align finds 2 ms and the polarity");
    }
    printf("%d failed\n", fails);
    return fails != 0;
}
