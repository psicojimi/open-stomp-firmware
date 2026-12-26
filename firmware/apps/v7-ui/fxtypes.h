/* v77: the effect blocks' Type rows and pages, from the registry (drivers/fxstore.h). Included by main.c before
 * chain.h.
 *
 * Each effect block (the main block and the copies) has a Type row that is a view of its type value
 * (what presets, scenes and USB hold: a factory index or an installed module's number), as Model / Variant are of the
 * slot: turned here -> the type; the type -> the row (every main-loop pass, tv_poll). The list: the factory types
 * not deleted, in their order, then the installed modules of that kind; a type that isn't on the pedal shows as an
 * extra last entry ("Missing", or the deleted one's name), until the owner picks another.
 * A factory type keeps its own page (blocks.h); an installed module's page is its knobs, in its own units (mk for the
 * main blocks, the copy's xk). Picking one sets its defaults (tv_knobs_poll, x_poll), as a copy's new type does. */

LABELS2(wah_label, "Classic", "Vintage", "Vocal", "Wide", "Bass")
#define TV_N 24                                            /* the main blocks (TV_M of them); then the copies */
#define TV_M 6                                             /* OD/FX, Mod, Delay, Reverb, EQ, Gate (their mk rows) */
static volatile float *const tv_type[TV_N] = {&od_type, &mod_type, &delay_type, &rev_type, &eq_type, &gate_type,
                                              &x_type[0], &x_type[1],
                                              &x_type[4], &x_type[5], &x_type[6], &x_type[7], &x_type[8],
                                              &x_type[13], &x_type[14], &x_type[18], &x_type[19],
                                              &x_type[20], &x_type[21], &x_type[22], &x_type[23],
                                              &x_type[2], &x_type[3], &x_type[DSP_WAH]};
static const int8_t tv_x[TV_N] = {-1, -1, -1, -1, -1, -1, 0, 1, 4, 5, 6, 7, 8, 13, 14, 18, 19, 20, 21, 22, 23, 2, 3, DSP_WAH};
static const uint8_t tv_kind[TV_N] = {1, 5, 6, 7, 4, 0, 1, 1, 5, 5, 6, 6, 7, 1, 1, 5, 5, 10, 10, 11, 11, 4, 4, 8};
static volatile float tv_ui[TV_N];                         /* the Type rows' values: a place in the list */
static int16_t tv_seen[TV_N] = {[0 ... TV_N - 1] = -1};
static uint8_t tv_miss[TV_N];                              /* the type isn't in the list: an extra last entry */
static char tv_mname[TV_N][32];
#define TV_KINDS 9
static __attribute__((section(".sdram"))) int32_t tv_list[TV_KINDS][FXREG_MAX];   /* by kind: the type values */
static int tv_n[TV_KINDS];
static uint32_t tv_gen;
static const uint8_t tv_kinds[TV_KINDS] = {1, 5, 6, 7, 10, 11, 4, 0, 8};   /* tv_list's rows: OD/FX, Mod, Delay, Reverb, AMP,
                                                              Comp, EQ, Gate, Wah */
static int tv_k(int kind) { int k = TV_KINDS - 1; while (k > 0 && tv_kinds[k] != kind) k--; return k; }
static int tv_of_x(int x) { for (int i = TV_M; i < TV_N; i++) if (tv_x[i] == x) return i; return -1; }
static int32_t tv_val(int i) { float f = *tv_type[i]; return f >= (float)OSFX_NUM_BASE ? (int32_t)f : (int32_t)(f + 0.5f); }
static volatile float *tv_knob(int i) { return tv_x[i] < 0 ? mk[i] : xk[tv_x[i]]; }
static int tv_nfactory(int kind) { return kind == 1 ? OD_TYPES : kind == 5 ? MOD_N : kind == 6 ? DLY_N : kind == 7 ? REV_N :
                                                   kind == 11 ? DSP_COMP_TYPES : kind == 4 ? EQ_TYPES : kind == 8 ? DSP_WAH_MODELS :
                                                   kind == 0 ? 1 : 0; }   /* (the AMP: none) */
/* v is one of kind's factory types (OD/FX 1 and 2 were the comps, a block of their own since build 177) */
static int tv_fact(int kind, int32_t v) { return v >= 0 && v < tv_nfactory(kind) && !(kind == 1 && (v == 1 || v == 2)); }

static const char *tv_name(int kind, int32_t v);
#ifdef OPENSTOMP_CUSTOM_HOME
/* the lists by name, A to Z (what is stored is the type's value, not its place: presets and USB as before) */
UI_COLD static void tv_sort(int k)
{
    for (int i = 1; i < tv_n[k]; i++) {
        int32_t v = tv_list[k][i];
        int at = i;
        for (; at > 0; at--) {
            const char *a = tv_name(tv_kinds[k], tv_list[k][at - 1]), *b = tv_name(tv_kinds[k], v);
            while (*a && (*a | 32) == (*b | 32)) { a++; b++; }
            if ((*a | 32) <= (*b | 32)) break;
            tv_list[k][at] = tv_list[k][at - 1];
        }
        tv_list[k][at] = v;
    }
}
#endif
UI_COLD static void tv_lists(void)
{
    int has = 0;                                           /* kinds the registry has factory types of, deleted or not */
    for (int k = 0; k < TV_KINDS; k++) tv_n[k] = 0;
    for (int pass = 0; pass < 2; pass++)                   /* the factory types (or what replaces them), then the rest */
        for (int j = 0; j < fxreg_count(); j++) {
            const struct fxreg *g = fxreg_at(j);
            if (g->where != FXR_INSTALLED) has |= 1 << tv_k(g->kind);
            if (g->where == FXR_HIDDEN || g->where == FXR_REPLACED) continue;
            if ((g->val < (int32_t)OSFX_NUM_BASE) != (pass == 0)) continue;
            int k = tv_k(g->kind);
            if (pass == 0) {                               /* (in the factory order, however the registry has them) */
                int at = tv_n[k];
                while (at > 0 && tv_list[k][at - 1] > g->val) { tv_list[k][at] = tv_list[k][at - 1]; at--; }
                tv_list[k][at] = g->val;
                tv_n[k]++;
            } else tv_list[k][tv_n[k]++] = g->val;
        }
    for (int k = 0; k < TV_KINDS; k++)                     /* (no factory modules at all: the browser build. All of a
                                                              kind deleted: they stay out of the list, #95) */
        if (!(has >> k & 1)) {
            int nf = 0, at = 0;
            for (int j = 0; j < tv_nfactory(tv_kinds[k]); j++) nf += tv_fact(tv_kinds[k], j);
            for (int j = tv_n[k] - 1; j >= 0; j--) tv_list[k][j + nf] = tv_list[k][j];
            for (int j = 0; at < nf; j++) if (tv_fact(tv_kinds[k], j)) tv_list[k][at++] = j;
            tv_n[k] += nf;
        }
#ifdef OPENSTOMP_CUSTOM_HOME
    for (int k = 0; k < TV_KINDS; k++) tv_sort(k);
#endif
    tv_gen = fxreg_gen();
}

/* a type's name in the list: a factory type by the UI's own names (blocks.h) */
static const char *tv_name(int kind, int32_t v)
{
    const struct fxreg *g = fxreg_find(kind, v);
    if (tv_fact(kind, v) && (!g || g->where != FXR_INSTALLED))
        return kind == 1 ? od_label(v) : kind == 5 ? mod_label(v) : kind == 6 ? dly_label(v) :
               kind == 11 ? od_label(v + 1) : kind == 4 ? eq_label(v) : kind == 8 ? wah_label(v) :
               kind == 0 ? "Noise Gate" : rev_label(v);
    return g ? g->name : kind == 10 && v == 0 ? "None" : "Missing";
}
static const char *tv_label(int i, int pos)
{
    int k = tv_k(tv_kind[i]);
    if (pos >= 0 && pos < tv_n[k]) return tv_name(tv_kind[i], tv_list[k][pos]);
    return tv_miss[i] ? tv_mname[i] : "?";
}
#define TVT(i) static const char *tvt##i(int p) { return tv_label(i, p); }
TVT(0) TVT(1) TVT(2) TVT(3) TVT(4) TVT(5) TVT(6) TVT(7) TVT(8) TVT(9) TVT(10) TVT(11) TVT(12) TVT(13) TVT(14) TVT(15) TVT(16) TVT(17)
TVT(18) TVT(19) TVT(20) TVT(21) TVT(22) TVT(23)
static const char *(*const tvt[TV_N])(int) = {tvt0, tvt1, tvt2, tvt3, tvt4, tvt5, tvt6, tvt7, tvt8, tvt9, tvt10,
    tvt11, tvt12, tvt13, tvt14, tvt15, tvt16, tvt17, tvt18, tvt19, tvt20, tvt21, tvt22, tvt23};

static struct ui_curve xeq_curve[2];                       /* (chain.h) */
static void xeq2_resp(const float *hz, int n, float *db), xeq3_resp(const float *hz, int n, float *db);
static void tv_sync(int i)                                 /* block i's row -> its type, its type -> the row */
{
    if (tv_gen != fxreg_gen()) tv_lists();
    int k = tv_k(tv_kind[i]), n = tv_n[k], ui = (int)(tv_ui[i] + 0.5f);
    int32_t cur = tv_val(i);
    if (tv_seen[i] >= 0 && ui != tv_seen[i] && ui >= 0 && ui < n && tv_list[k][ui] != cur) {   /* turned on the
                                                          pedal (not before the first pass: a preset at power-on) */
        cur = tv_list[k][ui];
        *tv_type[i] = (float)cur;
    }
    int pos = -1;
    for (int j = 0; j < n && pos < 0; j++) if (tv_list[k][j] == cur) pos = j;
    tv_miss[i] = pos < 0;
    if (pos < 0) {
        const struct fxreg *g = fxreg_find(tv_kind[i], cur);
        char *o = put(tv_mname[i], tv_name(tv_kind[i], cur));
        if (g) put(o, " (deleted)");
        pos = n;
    }
    tv_ui[i] = (float)pos;
    tv_seen[i] = (int16_t)pos;
    if (tv_kind[i] == 4) {                                 /* (the curve: the factory EQs') */
        int x = tv_x[i], f = tv_fact(4, cur);
        (x < 0 ? &eq_curve : &xeq_curve[x - 2])->response = !f ? 0 : x < 0 ? eq_resp : x == 2 ? xeq2_resp : xeq3_resp;
    }
    const struct fxreg *g = cur >= (int32_t)OSFX_NUM_BASE ? fxreg_find(tv_kind[i], cur) : 0;   /* (the guard's cost) */
    ovl_mcost[tv_x[i] < 0 ? tv_kind[i] : DSP_X0 + tv_x[i]] = g ? (float)g->cost / OVL_INSTR_PCT : 0.0f;
}
__attribute__((noipa)) static void tv_poll(void) { for (int i = 0; i < TV_N; i++) tv_sync(i); }   /* (every pass) */

/* an installed module's list knob: its entry p (the row, ui_label_p, says which block and knob: its value's place) */
static const char *tv_klabel(int p)
{
    const volatile float *v = ui_label_p ? ui_label_p->v : 0;
    int i = -1, j = 0;
    if (v >= &mk[0][0] && v < &mk[0][0] + TV_M * OSFX_MAX_KNOBS) { i = (int)(v - &mk[0][0]) / OSFX_MAX_KNOBS; j = (int)(v - &mk[0][0]) % OSFX_MAX_KNOBS; }
    else if (v >= &xk[0][0] && v < &xk[0][0] + DSP_NX * DSP_XK) { i = tv_of_x((int)(v - &xk[0][0]) / DSP_XK); j = (int)(v - &xk[0][0]) % DSP_XK; }
    return i < 0 ? "?" : fxreg_knob_label(fxreg_find(tv_kind[i], tv_val(i)), j, p);
}
/* an installed module's knob as a row */
static struct ui_param tv_knob_row(int i, const struct fxreg *g, int j)
{
    const struct osfx_knob *kn = &g->knob[j];
    float lo = kn->lo, hi = kn->hi, span = hi - lo, st = span / 100.0f;
    uint8_t f = UI_NUM;
    switch (kn->unit) {
    case 1: f = UI_PCT; st = span / 50.0f; break;          /* (percent knobs hold 0..1) */
    case 2: f = UI_DB; st = span >= 12.0f ? 1.0f : 0.5f; break;
    case 3: f = UI_HZ; st = 0.06f; break;                  /* (stepped in proportion, like the EQs') */
    case 4: f = UI_MS; st = span >= 400.0f ? 10.0f : span >= 40.0f ? 1.0f : 0.5f; break;
    case 5: f = UI_CENT; st = 1.0f; break;
    case 6: f = UI_SEMI; st = 1.0f; break;
    case 8: f = UI_LIST; st = 1.0f; break;
    default: break;
    }
    if (f == UI_HZ && lo <= 0.0f) { f = UI_NUM; st = span / 100.0f; }   /* (proportional steps need lo > 0) */
    return (struct ui_param){kn->name, &tv_knob(i)[j], lo, hi, st, f, 0, f == UI_LIST ? tv_klabel : 0};
}

static const char *tv_about(const struct ui_param *p, int pos)   /* (ui_set_about_hook) */
{
    for (int i = 0; i < TV_N; i++) {
        if (p->v != &tv_ui[i]) continue;
        int k = tv_k(tv_kind[i]);
        const struct fxreg *g = pos >= 0 && pos < tv_n[k] ? fxreg_find(tv_kind[i], tv_list[k][pos]) : 0;
        return g ? g->about : "";
    }
    return 0;
}
static SDRAM_KEYS struct ui_param tv_rows[TV_N][24];
/* block i's rows: Type, then its type's */
static const struct ui_param *tv_page(int i, uint8_t *n)
{
    struct ui_param *r = tv_rows[i];
    int kind = tv_kind[i], k = 0, x = tv_x[i];
    tv_sync(i);                                            /* (turned just now: the page follows at once) */
    int32_t cur = tv_val(i);
    if (kind || cur || tv_n[tv_k(0)] > 1)                 /* (no gate installed: the Gate's page as before) */
        r[k++] = (struct ui_param){"Type", &tv_ui[i], 0, (float)(tv_n[tv_k(kind)] - 1 + tv_miss[i]), 1, UI_LIST, 0, tvt[i]};
    const struct fxreg *g = fxreg_find(kind, cur);
    if (tv_fact(kind, cur) && !(g && g->where == FXR_HIDDEN)) {   /* a factory type: its own page */
        uint8_t m;
        const struct ui_param *src = kind_rows(kind, cur, &m);
        /* build 86: a Delay on Tempo shows the tempo's Time (read-only, once there is a tempo); on Own, no Tap note */
        int dl = kind == 6, fol = dl && dly_follows(x < 0 ? -1 : x), own = dl && (x < 0 ? delay_sync : xk[x][6]) > 0.5f;
        for (int j = 1; j < m && k < 24; j++) {
            if (own && src[j].v == &delay_note) continue;
            int sl = x < 0 ? 0 : xslot(kind, src[j].v);
            if (sl < 0) continue;
            r[k] = src[j];
            if (x >= 0) r[k].v = &xk[x][sl];
            if (fol && src[j].v == &delay_time) r[k].readonly = 1;
            k++;
        }
    } else if (g && g->where == FXR_INSTALLED)
        for (int j = 0; j < g->nknobs && k < 24; j++) r[k++] = tv_knob_row(i, g, j);
    *n = (uint8_t)k;
    return r;
}
static const struct ui_param *od_variant(uint8_t *n) { return tv_page(0, n); }
static const struct ui_param *mod_variant(uint8_t *n) { return tv_page(1, n); }
static const struct ui_param *dly_variant(uint8_t *n) { return tv_page(2, n); }
static const struct ui_param *rev_variant(uint8_t *n) { return tv_page(3, n); }

static const struct ui_param *eq_variant(uint8_t *n) { return tv_page(4, n); }
static const struct ui_param *gate_variant(uint8_t *n) { return tv_page(5, n); }

/* an installed module's defaults into block i's knobs */
UI_COLD static int tv_defaults(int i)
{
    const struct fxreg *g = fxreg_find(tv_kind[i], tv_val(i));
    if (!g || g->where != FXR_INSTALLED || tv_val(i) < (int32_t)OSFX_NUM_BASE) return 0;
    volatile float *kv = tv_knob(i);
    for (int j = 0; j < OSFX_MAX_KNOBS; j++) kv[j] = j < g->nknobs ? g->knob[j].def : 0.0f;
    return 1;
}
/* build 185: the first type in block b's list (as shown: what is installed). always: a block just added; else only
 * when its type isn't there (a new preset). 0: nothing is installed for it */
UI_COLD __attribute__((noipa)) static int tv_place(int b, int always)
{
    for (int i = 0; i < TV_N; i++) {
        if ((tv_x[i] < 0 ? tv_kind[i] : DSP_X0 + tv_x[i]) != b) continue;
        int k = tv_k(tv_kind[i]), there = 0;
        if (tv_gen != fxreg_gen()) tv_lists();
        if (!tv_n[k]) return 0;
        for (int j = 0; j < tv_n[k]; j++) there |= tv_list[k][j] == tv_val(i);
        if (always || !there) {
            *tv_type[i] = (float)tv_list[k][0];
            tv_seen[i] = -1;                               /* (the row follows the type, not the other way) */
            tv_defaults(i);
        }
    }
    return 1;
}
static float tv_seen_type[TV_M];
static void tv_knobs_sync(void) { for (int b = 0; b < TV_M; b++) tv_seen_type[b] = *tv_type[b]; }   /* (a load: as loaded) */
__attribute__((noipa)) static void tv_knobs_poll(void)    /* a main block's type changed here (not by a load) */
{
    for (int b = 0; b < TV_M; b++)
        if (*tv_type[b] != tv_seen_type[b]) { tv_seen_type[b] = *tv_type[b]; tv_defaults(b); }
}
