/* build 202: installed effects' views (sdk/README.md, "Views"). The module's view payload is read from flash when
 * its block's type changes; an EQ's becomes the block's curve, a microphone's its .view. Included after chain.h. */
struct view_inst {
    int32_t val;
    uint32_t gen;
    struct ui_view v;                                      /* type 0: none */
    struct osfx_view_eq eq;
    struct osfx_band band[OSFX_VIEW_BANDS];                /* (also a microphone's payload, at eq) */
};
static SDRAM_KEYS struct view_inst vinst[TV_N];

static int view_block(int i) { return tv_x[i] < 0 ? tv_kind[i] : DSP_BLOCKS + tv_x[i]; }
static struct view_inst *view_of(int b)
{
    for (int i = 0; i < TV_N; i++) if (view_block(i) == b && vinst[i].v.type) return &vinst[i];
    return 0;
}
static float view_knob(const struct view_inst *w, int k) { return tv_knob((int)(w - vinst))[k]; }
static float view_hz(const struct view_inst *w, const struct osfx_band *b)
{
    return b->f_knob == OSFX_NO_KNOB ? b->f : eqd_clamp(view_knob(w, b->f_knob) * b->f, b->f_lo, b->f_hi);
}
static float view_db(const struct view_inst *w, const struct osfx_band *b)
{
    return b->g_knob == OSFX_NO_KNOB ? b->g_add : view_knob(w, b->g_knob) * b->g_mul + b->g_add;
}
static void view_resp(const float *hz, int n, float *db)
{
    const struct view_inst *w = view_of(ui_curve_b);
    if (!w) { for (int i = 0; i < n; i++) db[i] = 0.0f; return; }
    struct eq_band eb[OSFX_VIEW_BANDS];
    int m = w->eq.bands > OSFX_VIEW_BANDS ? (int)OSFX_VIEW_BANDS : w->eq.bands;
    for (int i = 0; i < m; i++) {
        const struct osfx_band *b = &w->band[i];
        eb[i].kind = b->kind > EQB_HCUT ? EQB_PEAK : b->kind;
        eb[i].hz = view_hz(w, b);
        eb[i].db = eqd_clamp(view_db(w, b), -36.0f, 36.0f);
        eb[i].q = eqd_clamp(b->q + b->q_db * (eb[i].db < 0 ? -eb[i].db : eb[i].db), 0.05f, 20.0f);
        eb[i].off = (eb[i].kind == EQB_LCUT && !(eb[i].hz > EQ_LCUT_OFF)) || (eb[i].kind == EQB_HCUT && !(eb[i].hz < EQ_HCUT_OFF));
    }
    float lvl = w->eq.level_knob == OSFX_NO_KNOB ? w->eq.level_add
              : view_knob(w, w->eq.level_knob) * w->eq.level_mul + w->eq.level_add;
    eqd_response_bands(eb, m, lvl, 48000.0f, hz, n, db);
}
/* band i's point; p0..p1: the rows that move it (Type is row 0) */
static int view_band(int i, float *hz, uint8_t *p0, uint8_t *p1)
{
    const struct view_inst *w = view_of(ui_curve_b);
    if (!w || i < 0 || i >= w->eq.bands || i >= (int)OSFX_VIEW_BANDS) return 0;
    const struct osfx_band *b = &w->band[i];
    int g = b->g_knob == OSFX_NO_KNOB ? -1 : b->g_knob + 1, f = b->f_knob == OSFX_NO_KNOB ? -1 : b->f_knob + 1;
    if (g < 0) g = f;
    if (f < 0 || (f - g != 1 && g - f != 1)) f = g;        /* (not beside it: the gain's row) */
    *hz = view_hz(w, b);
    *p0 = (uint8_t)(g < 0 ? 255 : g < f ? g : f);
    *p1 = (uint8_t)(g < 0 ? 255 : g < f ? f : g);
    return 1;
}
static const struct ui_curve view_curve = {view_resp, view_band};

static void view_load(int i, int32_t val)
{
    struct view_inst *w = &vinst[i];
    w->v.type = 0;
    const struct fxreg *g = val >= (int32_t)OSFX_NUM_BASE ? fxreg_find(tv_kind[i], val) : 0;
    if (!g || !g->view_type || g->view_len > sizeof w->eq + sizeof w->band || flash_read(g->view_at, &w->eq, g->view_len)) return;
    if (g->view_type == OSFX_VIEW_MIC) {
        const struct osfx_view_mic *m = (const struct osfx_view_mic *)&w->eq;
        const uint8_t k[8] = {m->x, m->y, m->z, m->tilt, m->floor, m->spot, m->dist, m->mic};
        for (int j = 0; j < 8; j++) w->v.row[j] = k[j] < g->nknobs ? (uint8_t)(k[j] + 2) : 0;
        w->v.flip = m->flip;
    } else {
        for (int j = 0; j < w->eq.bands && j < (int)OSFX_VIEW_BANDS; j++) {
            struct osfx_band *b = &w->band[j];
            if (b->f_knob >= g->nknobs) b->f_knob = OSFX_NO_KNOB;
            if (b->g_knob >= g->nknobs) b->g_knob = OSFX_NO_KNOB;
        }
        if (w->eq.level_knob >= g->nknobs) w->eq.level_knob = OSFX_NO_KNOB;
    }
    w->v.type = g->view_type;
}
__attribute__((noipa)) static void views_poll(void)      /* every main-loop pass, after tv_poll */
{
    for (int i = 0; i < TV_N; i++) {
        struct view_inst *w = &vinst[i];
        int32_t val = tv_val(i);
        if (val != w->val || w->gen != fxreg_gen()) { w->val = val; w->gen = fxreg_gen(); view_load(i, val); }
        int b = view_block(i), x = tv_x[i];
        ui_set_view(b, w->v.type == OSFX_VIEW_EQ ? &view_curve
                       : x < 0 ? blocks[b].curve : tv_kind[i] == 4 ? &xeq_curve[x - 2] : 0,
                    w->v.type ? &w->v : 0);
    }
}
