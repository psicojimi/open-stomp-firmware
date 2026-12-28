/* build 209: the DI block's Auto Align (dsp/di_align.h): capture from the first sound, then the search here, a slice
 * a pass. The result goes to the preset's Align and Polarity; no clear answer: nothing changes. */
#include "di_align.h"
static __attribute__((section(".tuner.di"), aligned(4))) int16_t di_x[DI_ALIGN_N], di_y[DI_ALIGN_N];
static __attribute__((section(".tuner.di"), aligned(4))) struct di_align di_al;
static int di_st;                                          /* 0 idle, 1 capturing, 2 searching */
static uint32_t di_t0, di_preset;
static const char *act_di_align(int run)
{
    if (!run) return di_st ? "Listening" : "";
    if (!inst_in(DI_I)) return "Add the DI first";
    di_st = 1; di_t0 = main_ms; di_preset = preset_ms;
    dsp_di_capture(di_x, di_y, DI_ALIGN_N);
    return run == 1 && ui_label_p ? "Play a few notes" : 0;
}
static void di_done(const char *a, const char *b)
{
    dsp_di_capture(0, 0, 0);
    di_st = 0;
    dsp_message(a, b);
}
static void di_poll(void)
{
    if (!di_st) return;
    if (!inst_in(DI_I) || preset_ms != di_preset) { di_done("Auto Align stopped", ""); return; }
    if (di_st == 1) {
        if (dsp_di_captured() >= DI_ALIGN_N) {
            const int comp = dsp_di_comp();
            dsp_di_capture(0, 0, 0);
            di_al.x = di_x; di_al.y = di_y;
            di_align_begin(&di_al, comp);
            di_st = 2;
        } else if (main_ms - di_t0 > 10000u) di_done("Auto Align: no signal", "");
        return;
    }
    const int rc = di_align_step(&di_al);
    if (!rc) return;
    if (rc < 0) { di_done("Auto Align: not clear", "unchanged"); return; }
    xk[DSP_DI][3] = (float)di_al.lag / 48.0f;
    xk[DSP_DI][2] = (float)di_al.inv;
    char t[32], *o = fmt_u(t, (uint32_t)(di_al.lag / 48)); *o++ = '.';
    o = fmt_u(o, (uint32_t)(di_al.lag % 48 * 10 / 48));
    put(o, di_al.inv ? " ms, inverted" : " ms");
    di_done("DI aligned", t);
}
