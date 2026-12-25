/* ---- assignable MIDI CCs (v55) -------------------------------------------------------------------------------------
 * A map of CC number -> target (a parameter by its key name) and a range, in two layers: the global map (Settings,
 * up to CC_G entries) and the loaded preset's (up to CC_P), whose entries for a CC replace all of the global map's for
 * that CC while the preset is loaded (an entry with no target just silences the global one there). One CC may drive
 * several targets; a CC nobody assigned keeps its fixed job (80..87 blocks, 64 tap, 68 tuner, ...).
 * Value: CC 0..127 runs over the range lo..hi (percent of the target's own range: lo > hi turns it round), linear,
 * along a log scale for frequencies / rates / times (lo > 0, hi >= 10 lo), rounded for lists; switches: >= 64 on.
 * MIDI out: a change made on the pedal (or over USB) to a mapped parameter of the preset is sent as its CC.
 * MIDI learn (USB "cc learn"; on the pedal, build 179: midiassign.h): the next CC goes to the control selected on the screen (a
 * page's row or its On / Off card, a Settings row), into the global map or the preset's (Learn into).
 * build 179: an effect's knob that other effects of its block have too (a module's, a copy's) remembers the effect it was
 * assigned with (pin, stored as a "@~" entry right after its own): with another effect in the block it is paused.
 * MIDI actions (midiassign.h) are stored the same way, as "@=<action>".
 * Stored: the global map with the settings, the preset's in the preset, as entries "@<target>" (or "@-": no target)
 * whose value is cc + 128 lo + 16384 hi (exact in a float). Older firmware ignores them.
 * Included by main.c after midi_send(). */

static struct ccent ccg[CC_G] SDRAM_CC, ccp[CC_P] SDRAM_CC, ccp_saved[CC_P] SDRAM_CC;   /* (DTCM and OCRAM are full: SDRAM, cached) */
static int nccg, nccp, nccp_saved;

/* targets: t < NKEYS: keys[t]; then skeys (a few: the global EQ, the drums, the loop level); then cc_xt */
static const struct { const char *key; volatile float *v; } cc_xt[] = {
    {"volume", &cc_vol}, {"drums", &s_dr_run}, {"looper", &s_loop_on},
    {"volume_pedal", &exp_vpos},                           /* build 124: a volume pedal (the master volume's curve) */
};
#define CC_NT ((int)(NKEYS + NSKEYS + sizeof cc_xt / sizeof cc_xt[0]))
static const char *cc_tname(int t)
{
    return t < (int)NKEYS ? keys[t].key : t < (int)(NKEYS + NSKEYS) ? skeys[t - NKEYS].key : cc_xt[t - NKEYS - NSKEYS].key;
}
static volatile float *cc_tptr(int t)
{
    return t < (int)NKEYS ? keys[t].v : t < (int)(NKEYS + NSKEYS) ? skeys[t - NKEYS].v : cc_xt[t - NKEYS - NSKEYS].v;
}
static float cc_tlo(int t) { return t < (int)NKEYS ? keys[t].lo : t < (int)(NKEYS + NSKEYS) ? skeys[t - NKEYS].lo : 0.0f; }
static float cc_thi(int t) { return t < (int)NKEYS ? keys[t].hi : t < (int)(NKEYS + NSKEYS) ? skeys[t - NKEYS].hi : 1.0f; }
static int cc_prefix(const char *s, const char *p) { while (*p && *s == *p) { s++; p++; } return !*p; }
static int cc_tok(int t)                                   /* a target a CC may drive */
{
    if (t < 0 || t >= CC_NT) return 0;
    const char *k = cc_tname(t);
    int n = 0;
    while (k[n]) n++;
    if (n > PRESET_KEY - 2) return 0;                      /* ("@" + the name must fit a stored key) */
    if (t < (int)NKEYS)                                    /* not the chain order, nor a model / IR (a load each) */
        return !cc_prefix(k, "pos_") && !pick_key(keys[t].v);
    if (t < (int)(NKEYS + NSKEYS))
        return cc_prefix(k, "geq") || keyeq(k, "dr_pat") || keyeq(k, "dr_bpm") || keyeq(k, "dr_level") ||
               keyeq(k, "dr_tap") || keyeq(k, "loop_level") || keyeq(k, "mix_gtr");   /* (build 92: the Guitar) */
    return 1;
}
static int cc_target_of(volatile float *v)                 /* the target with this value, -1: none */
{
    for (int t = 0; t < CC_NT; t++) if (cc_tptr(t) == v && cc_tok(t)) return t;
    return -1;
}
static int cc_target_named(const char *name)
{
    for (int t = 0; t < CC_NT; t++) if (keyeq(cc_tname(t), name) && cc_tok(t)) return t;
    return -1;
}
/* build 179: the effect target t's knob belongs to now, + 1 (0: always the same parameter: its key names it) */
static int32_t cc_pin_now(int t)
{
    if (t < 0) return 0;
    volatile float *v = cc_tptr(t);
    int i = -1;
    if (v >= &mk[0][0] && v < &mk[0][0] + TV_M * OSFX_MAX_KNOBS) i = (int)(v - &mk[0][0]) / OSFX_MAX_KNOBS;
    else if (v >= &xk[0][0] && v < &xk[0][0] + DSP_NX * DSP_XK) i = tv_of_x((int)(v - &xk[0][0]) / DSP_XK);
    return i < 0 ? 0 : tv_val(i) + 1;
}
static int cc_live(const struct ccent *e) { return !e->pin || e->pin == cc_pin_now(e->t); }   /* (0: paused) */
enum { CK_LIN, CK_LOG, CK_INT, CK_SW };
/* build 127: a module's knob (od_m0.., a copy's drive2_k0..; their keys say -1e6..1e6, any module's): the range and
 * taper of the knob the module its block plays now has (a pedal at the toe wrote 1e6 ms into Talker's Attack,
 * 2026-12-15). 0: not one; else its kind, lo / hi set (0..1 while no module with that knob plays) */
static int cc_mknob(volatile float *v, float *lo, float *hi)
{
    int i = -1, j = 0, x = -1;
    if (v >= &mk[0][0] && v < &mk[0][0] + TV_M * OSFX_MAX_KNOBS) { i = (int)(v - &mk[0][0]) / OSFX_MAX_KNOBS; j = (int)(v - &mk[0][0]) % OSFX_MAX_KNOBS; }
    else if (v >= &xk[0][0] && v < &xk[0][0] + DSP_NX * DSP_XK) { x = (int)(v - &xk[0][0]) / DSP_XK; i = tv_of_x(x); j = (int)(v - &xk[0][0]) % DSP_XK; }
    else return 0;
    if (x >= 0 && (i < 0 || tv_val(i) < (int32_t)OSFX_NUM_BASE)) {   /* build 178: a copy's own type: its row's range
                                                              (its key says -1e6..1e6: 0..1 before, whatever the knob) */
        uint8_t n;
        const struct ui_param *r = xvar[x](&n);
        for (int k = 0; k < n; k++)
            if (r[k].v == v) {
                *lo = r[k].min; *hi = r[k].max;
                return 1 + (r[k].fmt == UI_LIST ? CK_INT : *lo > 0.0f && *hi >= 10.0f * *lo ? CK_LOG : CK_LIN);
            }
    }
    const struct fxreg *g = i < 0 ? 0 : fxreg_find(tv_kind[i], tv_val(i));
    if (!g || g->where != FXR_INSTALLED || j >= g->nknobs) { *lo = 0.0f; *hi = 1.0f; return 1 + CK_LIN; }
    const struct osfx_knob *kn = &g->knob[j];
    *lo = kn->lo; *hi = kn->hi;
    return 1 + (kn->unit == 8 ? CK_INT : kn->taper == 1 && kn->lo > 0.0f && kn->hi > kn->lo ? CK_LOG : CK_LIN);
}
static int cc_kind(int t)
{
    volatile float *v = cc_tptr(t);
    for (unsigned b = 0; b < NBLOCKS; b++) if (blocks[b].on == v) return CK_SW;
    if (v == &geq_on || v == &s_dr_run || v == &s_loop_on || v == &s_dr_tap || v == &delay_sync) return CK_SW;
    static const char *const ints[] = {"eq_type", "mod_type", "delay_type", "delay_note", "rev_type", "od_type",
                                       "vibe_mode", "rot_speed", "env_mode", "dr_pat", "dr_bpm"};
    for (unsigned i = 0; i < sizeof ints / sizeof ints[0]; i++) if (keyeq(cc_tname(t), ints[i])) return CK_INT;
    float lo = cc_tlo(t), hi = cc_thi(t);
    return lo > 0.0f && hi >= 10.0f * lo ? CK_LOG : CK_LIN;
}
static int cc_range(int t, float *lo, float *hi)            /* the target's kind and range */
{
    *lo = cc_tlo(t); *hi = cc_thi(t);
    int m = cc_mknob(cc_tptr(t), lo, hi);
    return m ? m - 1 : cc_kind(t);
}
static float cc_valuef(const struct ccent *e, float r)     /* r 0..1 (a CC / 127, the expression pedal) -> the target's */
{
    float lo, hi;
    int t = e->t, k = cc_range(t, &lo, &hi);
    if (k == CK_SW) return r >= 0.5f ? hi : lo;            /* (CC >= 64) */
    float f = ((float)e->lo + (float)(e->hi - e->lo) * r) * 0.01f;
    if (k == CK_LOG) return lo * osm_exp2(f * osm_log2(hi / lo));
    float x = lo + f * (hi - lo);
    if (k == CK_INT) x = (float)(int)(x + 0.5f);
    return x < lo ? lo : x > hi ? hi : x;
}
__attribute__((noipa, used)) static float cc_value(const struct ccent *e, int v)   /* CC value -> the target's (tests) */
{
    return cc_valuef(e, (float)v * (1.0f / 127.0f));
}
static int cc_out_value(const struct ccent *e, float x)    /* the target's value -> CC value (MIDI out) */
{
    float lo, hi;
    int t = e->t, k = cc_range(t, &lo, &hi);
    if (k == CK_SW) return x > 0.5f * (lo + hi) ? 127 : 0;
    if (e->hi == e->lo || hi == lo) return 0;
    float f = k == CK_LOG ? (x > 0.0f ? osm_log2(x / lo) / osm_log2(hi / lo) : 0.0f) : (x - lo) / (hi - lo);
    float r = (f * 100.0f - (float)e->lo) / (float)(e->hi - e->lo);
    r = r < 0.0f ? 0.0f : r > 1.0f ? 1.0f : r;
    return (int)(r * 127.0f + 0.5f);
}
/* build 122 (#64): the preset's entries count only while it doesn't follow the global mappings (Follow Global off) */
static int ccp_n(void) { return p_map_own > 0.5f ? nccp : 0; }
static int cc_in_preset(int cc) { for (int i = 0, n = ccp_n(); i < n; i++) if (ccp[i].cc == cc) return 1; return 0; }
static void cc_set_target(int t, float x)
{
    if (t < (int)NKEYS) { ctl_set(t, x, SRC_MIDI); return; }
    float lo, hi;
    cc_range(t, &lo, &hi);
    *cc_tptr(t) = x < lo ? lo : x > hi ? hi : x;
}
/* build 179: a CC came for a knob whose block plays another effect now: said once for each effect */
UI_COLD static void cc_paused_note(int cc, int t)
{
    static int was_cc = -1;
    static int32_t was_pin;
    int32_t now = cc_pin_now(t);
    if (cc >= EXP_CC || (cc == was_cc && now == was_pin)) return;
    was_cc = cc; was_pin = now;
    char m[24];
    fmt_u(put(m, "CC "), (uint32_t)cc)[0] = 0;
    ui_message(m, " paused: another effect is loaded");
}
/* a CC received: the map's entries for it (the preset's if it has any); 1: it is mapped (the fixed jobs skipped).
 * ch: the message's channel 1..16 (build 104: an entry with its own channel takes that one, the others the receive
 * channel), 0 any (the expression pedal) */
static int cc_applyf(int cc, float r, int ch)              /* (r 0..1; cc: also the expression pedal's EXP_CC + slot) */
{
    int pre = cc_in_preset(cc), hit = 0, n = pre ? ccp_n() : nccg, rx = sidx(&s_midi_ch);
    const struct ccent *m = pre ? ccp : ccg;
    for (int i = 0; i < n; i++) {
        if (m[i].cc != cc || (ch && (m[i].ch ? m[i].ch != ch : rx && rx != ch))) continue;
        hit = 1;
        if (!cc_live(&m[i])) { cc_paused_note(cc, m[i].t); continue; }
        if (m[i].t >= 0) cc_set_target(m[i].t, cc_valuef(&m[i], r));
    }
    return hit;
}
__attribute__((noipa, used)) static int cc_apply(int cc, int v)  /* (noipa: tests call it) */
{
    return cc_applyf(cc, (float)v * (1.0f / 127.0f), 0);
}
static int cc_mapped(int cc)                               /* any entry for cc (the preset's or the global map's) */
{
    if (cc_in_preset(cc)) return 1;
    for (int i = 0; i < nccg; i++) if (ccg[i].cc == cc) return 1;
    return 0;
}
static void cc_send_key(int k, float x)                    /* MIDI out: preset key k changed (not from MIDI) */
{
    for (int i = 0, n = ccp_n(); i < n; i++)
        if (ccp[i].t == k && ccp[i].cc < EXP_CC && cc_live(&ccp[i])) midi_send_ch(MO_CC, ccp[i].ch, 0xB0, ccp[i].cc, (uint8_t)cc_out_value(&ccp[i], x));
    for (int i = 0; i < nccg; i++)
        if (ccg[i].t == k && ccg[i].cc < EXP_CC && cc_live(&ccg[i]) && !cc_in_preset(ccg[i].cc))
            midi_send_ch(MO_CC, ccg[i].ch, 0xB0, ccg[i].cc, (uint8_t)cc_out_value(&ccg[i], x));
}

/* ---- editing the maps ---- */
static void cc_rows_build(void);
static void cc_changed(int pre) { if (!pre) ccg_dirty = 1; cc_rows_build(); }
/* add (or replace: the same CC and target) an entry; returns 0, or -1 when the map is full */
static int cc_put_pin(int pre, int cc, int t, int lo, int hi, int32_t pin)   /* pin 0: a replaced one keeps its own */
{
    struct ccent *m = pre ? ccp : ccg;
    int *n = pre ? &nccp : &nccg, i = 0;
    while (i < *n && !(m[i].cc == cc && m[i].t == t && (pin ? m[i].pin == pin || !m[i].pin : cc_live(&m[i])))) i++;
    if (!pin && i < *n) pin = m[i].pin;
    uint8_t ch = i < *n ? m[i].ch : 0;                     /* (a replaced one keeps its channel) */
    if (i == *n) { if (*n >= (pre ? CC_P : CC_G)) return -1; (*n)++; }
    m[i] = (struct ccent){(uint8_t)cc, (uint8_t)lo, (uint8_t)hi, ch, (int16_t)t, pin};
    if (pre) p_map_own = 1.0f;                             /* (build 122: a mapping made for the preset is used) */
    cc_changed(pre);
    return 0;
}
static int cc_put(int pre, int cc, int t, int lo, int hi) { return cc_put_pin(pre, cc, t, lo, hi, 0); }
static void cc_del_at(int pre, int i)                      /* build 179: one entry */
{
    struct ccent *m = pre ? ccp : ccg;
    int *n = pre ? &nccp : &nccg;
    if (i < 0 || i >= *n) return;
    for (--*n; i < *n; i++) m[i] = m[i + 1];
    cc_changed(pre);
}
static int cc_del(int pre, int cc, int t, int live)        /* t -2: every entry for cc; live: not a paused one; how many went */
{
    struct ccent *m = pre ? ccp : ccg;
    int *n = pre ? &nccp : &nccg, k = 0, gone = 0;
    for (int i = 0; i < *n; i++) {
        if (m[i].cc == cc && (t == -2 || m[i].t == t) && (!live || cc_live(&m[i]))) { gone++; continue; }
        m[k++] = m[i];
    }
    *n = k;
    if (gone) cc_changed(pre);
    return gone;
}

/* ---- storage ---- */
/* (v60: the expression pedal's slots, cc EXP_CC + 0 / 1: bit 21 set, the slot in bits 0..6; v55..v59 drop them;
 * build 124: the pedals' ids, EXP_CC + 0..47: older firmware drops all but 0 / 1) */
static uint32_t cc_code(const struct ccent *e)
{
    return (e->cc & 127u) | (uint32_t)e->lo << 7 | (uint32_t)e->hi << 14 | (e->cc >= EXP_CC ? 1u << 21 : 0u);
}
/* (build 104: "@<A..P><target>": its own channel 1..16; older firmware drops those, not knowing the target) */
static int ma_load_entry(int pre, const char *num, float v);   /* build 179 (midiassign.h): "@=<action>" */
static int ma_append(int pre, struct preset *p, uint32_t *k);
static void ma_clear(int pre);
static void ma_saved(void);
static int ma_edited(void);
static int cc_load_entry(int pre, const char *key, float v)   /* a stored "@..." entry; 1 if it was one */
{
    static struct ccent *last;                             /* (the entry just read: a "@~" after it is its pin) */
    if (key[0] != '@') return 0;
    const char *nm = key + 1;
    if (nm[0] == '=') { last = 0; return ma_load_entry(pre, nm + 1, v); }
    if (nm[0] == '~') { if (last && v >= 1.0f && v <= 16777216.0f) last->pin = (int32_t)v; last = 0; return 1; }
    last = 0;
    uint8_t ch = 0;
    if (*nm >= 'A' && *nm <= 'P') ch = (uint8_t)(*nm++ - 'A' + 1);
    int none = nm[0] == '-' && !nm[1], t = none ? -1 : cc_target_named(nm);
    if (t == -1 && !none) return 1;                        /* (a target this firmware doesn't know: dropped) */
    if (!(v >= 0.0f) || v >= 4194304.0f) return 1;
    uint32_t c = (uint32_t)v;
    if (c >> 21 && (c & 127u) >= (uint32_t)PD_IDS) return 1;
    struct ccent *m = pre ? ccp : ccg;
    int *n = pre ? &nccp : &nccg;
    if (*n >= (pre ? CC_P : CC_G)) return 1;
    uint8_t lo = (uint8_t)(c >> 7 & 127u), hi = (uint8_t)(c >> 14 & 127u);
    last = &m[(*n)++];
    *last = (struct ccent){(uint8_t)((c & 127u) + (c >> 21 ? EXP_CC : 0u)), lo > 100 ? 100 : lo, hi > 100 ? 100 : hi, ch, (int16_t)t, 0};
    return 1;
}
static int cc_append(const struct ccent *m, int n, struct preset *p, uint32_t *k)   /* 0, or -1: no room */
{
    for (int i = 0; i < n; i++) {
        if (*k >= PRESET_MAX) return -1;
        struct preset_entry *e = &p->e[(*k)++];
        const char *s = m[i].t < 0 ? "-" : cc_tname(m[i].t);
        int c = 0, l = 0;
        while (s[l]) l++;
        e->key[c++] = '@';
        if (m[i].ch && l <= PRESET_KEY - 3) e->key[c++] = (char)('A' + m[i].ch - 1);   /* (no room: the receive channel) */
        for (; c < PRESET_KEY - 1 && *s; c++) e->key[c] = *s++;
        for (; c < PRESET_KEY; c++) e->key[c] = 0;
        e->v = (float)cc_code(&m[i]);
        if (!m[i].pin) continue;
        if (*k >= PRESET_MAX) return -1;
        e = &p->e[(*k)++];                                 /* build 179: its effect ("@~": older firmware drops it) */
        for (c = 0; c < PRESET_KEY; c++) e->key[c] = c == 0 ? '@' : c == 1 ? '~' : 0;
        e->v = (float)m[i].pin;
    }
    return 0;
}
static int cc_settings_append(struct preset *p, uint32_t *k) { return cc_append(ccg, nccg, p, k) || ma_append(0, p, k) ? -1 : 0; }
static int cc_preset_append(struct preset *p, uint32_t *k) { return cc_append(ccp, nccp, p, k) || ma_append(1, p, k) ? -1 : 0; }
static void cc_preset_clear(void) { nccp = 0; ma_clear(1); }
static void cc_preset_saved(void) { for (int i = 0; i < nccp; i++) ccp_saved[i] = ccp[i]; nccp_saved = nccp; ma_saved(); cc_rows_build(); }
static int cc_preset_edited(void)
{
    if (nccp != nccp_saved || ma_edited()) return 1;
    for (int i = 0; i < nccp; i++)
        if (cc_code(&ccp[i]) != cc_code(&ccp_saved[i]) || ccp[i].t != ccp_saved[i].t || ccp[i].ch != ccp_saved[i].ch
            || ccp[i].pin != ccp_saved[i].pin) return 1;
    return 0;
}
static void cc_settings_reset(void) { nccg = 0; ma_clear(0); cc_changed(0); }

/* ---- MIDI learn ---- */
static int cc_learn_on;
static uint32_t cc_learn_ms;
static char *pd_idname(char *o, int id);                   /* build 124 (pedals.h): "Built-in Pedal, State 2" */
__attribute__((noipa)) static int cc_learn(int cc)         /* the CC that came while learning (tests call it); 1: learnt */
{
    volatile float *v;
    char lab[48], m[64], *o;
    if (!ui_selected(&v, lab)) { ui_message(cc >= EXP_CC ? "Select a control first" : "MIDI learn: select a control first", ""); return 0; }
    int t = cc_target_of(v);
    if (t < 0) { ui_message(lab, cc >= EXP_CC ? ": not for the pedal" : ": not for MIDI"); return 0; }
    int pre = s_cc_into > 0.5f && preset_cur >= 0;
    if (cc >= EXP_CC) o = pd_idname(m, cc);
    else { o = put(m, "CC "); o = fmt_u(o, (uint32_t)cc); }
    o = put(o, pre ? " (preset) > " : " > ");
    if (cc_put_pin(pre, cc, t, 0, 100, cc_pin_now(t))) { ui_message(pre ? "The preset's CC map is full" : "The CC map is full", ""); return 0; }
    cc_learn_on = 0;
    ui_message(m, lab);
    return 1;
}
static void cc_poll(uint32_t ms);
static void pl_arm(int mode, int dev, int pre, int ui);    /* build 124 (pedals.h): Add a Pedal, Set Up a Button */
static int pl_arm_button(int d);                          /* (build 125: USB cc learn button n; pedals.h) */

/* ---- MIDI > Incoming's rows (settings.h: cc_rows_build): a row per entry ---- */
static char cc_names[CC_G + CC_P][16] SDRAM_CC;
static volatile float cc_scope[CC_G + CC_P] SDRAM_CC;     /* (each row's v: which row an action is for) */
static uint8_t cc_row_pre[CC_G + CC_P] SDRAM_CC, cc_row_i[CC_G + CC_P] SDRAM_CC;
__attribute__((noipa)) static void cc_poll(uint32_t ms)   /* main loop (tests call it): learning timed out */
{
    if (cc_learn_on && ms - cc_learn_ms > 60000u) { cc_learn_on = 0; ui_message("MIDI learn off (no CC came)", ""); }
}

/* USB: cc [list] | cc targets | cc set / del / clear g|p ... | cc learn ... (the reply: o, in buf: out_room) */
static char *cc_usb(char *buf, char *o, const char *a)
{
    const char *q;
    char tk[8][20];                                    /* the words after "cc" */
    int nt = 0;
    for (q = a; *q && nt < 8;) {
        while (*q == ' ') q++;
        if (!*q) break;
        int l = 0;
        while (*q && *q != ' ') { if (l < 19) tk[nt][l++] = *q; q++; }
        tk[nt++][l] = 0;
    }
    float f1 = -1, f2 = 0, f3 = 100, f4 = 0, f5 = 0;
    int pre = nt > 1 && keyeq(tk[1], "p"), map_ok = nt > 1 && (pre || keyeq(tk[1], "g"));
    if (!nt || keyeq(tk[0], "list")) {                 /* cc n=<g>/<p> g,<cc>,<target>,<lo>,<hi> ... p,... */
        int wch = nt > 1 && keyeq(tk[1], "ch");        /* (build 120: "cc list ch": also ,<ch>, 0 the receive channel;
                                                          plain "cc list" as before, for older Managers) */
        int wpd = nt > 2 && keyeq(tk[2], "pd");        /* (build 124: "cc list ch pd": also the pedals' ids above 129,
                                                          which older Managers can't read: without it, left out) */
        int wpn = nt > 3 && keyeq(tk[3], "pin");       /* (build 179: "cc list ch pd pin": also ,<effect + 1, 0 any>,<1
                                                          in use, 0 paused>) */
        int ng = 0, np = 0;
        for (int i = 0; i < nccg; i++) ng += wpd || ccg[i].cc < EXP_CC + 2;
        for (int i = 0; i < nccp; i++) np += wpd || ccp[i].cc < EXP_CC + 2;
        o = put(o, "cc n="); o = fmt_u(o, (uint32_t)ng); *o++ = '/'; o = fmt_u(o, (uint32_t)np);
        for (int m = 0; m < 2; m++)
            for (int i = 0, n = m ? nccp : nccg; i < n; i++) {
                const struct ccent *e = m ? &ccp[i] : &ccg[i];
                if (!wpd && e->cc >= EXP_CC + 2) continue;
                o = out_room(buf, o);
                o = put(o, m ? " p," : " g,"); o = fmt_u(o, e->cc); *o++ = ',';
                o = put(o, e->t < 0 ? "none" : cc_tname(e->t)); *o++ = ',';
                o = fmt_u(o, e->lo); *o++ = ','; o = fmt_u(o, e->hi);
                if (wch) { *o++ = ','; o = fmt_u(o, e->ch); }
                if (wpn) { *o++ = ','; o = fmt_u(o, (uint32_t)e->pin); *o++ = ','; o = fmt_u(o, (uint32_t)cc_live(e)); }
            }
    } else if (keyeq(tk[0], "targets")) {              /* every name a CC may drive */
        o = put(o, "cc targets");
        for (int t = 0; t < CC_NT; t++) if (cc_tok(t)) { o = out_room(buf, o); *o++ = ' '; o = put(o, cc_tname(t)); }
    } else if (keyeq(tk[0], "set") && map_ok && nt >= 4 && parse_float(tk[2], &f1) && f1 >= 0 && f1 < EXP_CC + PD_IDS
               && (nt < 6 || (parse_float(tk[4], &f2) && parse_float(tk[5], &f3)))
               && (nt < 7 || (parse_float(tk[6], &f4) && f4 >= 0 && f4 <= 16))) {   /* (build 120: [ch]) */
        int t = keyeq(tk[3], "none") ? -1 : cc_target_named(tk[3]);
        int lo = f2 < 0 ? 0 : f2 > 100 ? 100 : (int)(f2 + 0.5f), hi = f3 < 0 ? 0 : f3 > 100 ? 100 : (int)(f3 + 0.5f);
        int32_t pin = nt < 8 ? 0 : keyeq(tk[7], "pin") ? cc_pin_now(t) : parse_float(tk[7], &f5) && f5 > 0.0f && f5 <= 16777216.0f ? (int32_t)f5 : 0;
        if (t == -1 && !keyeq(tk[3], "none")) o = put(o, "err cc: no such target (cc targets)");
        else if (pre && preset_cur < 0) o = put(o, "err cc: no preset loaded");
        else if (cc_put_pin(pre, (int)f1, t, lo, hi, pin)) o = put(o, "err cc: the map is full");
        else {
            if (nt >= 7) {                             /* the entry's own channel (0: the receive channel) */
                struct ccent *m = pre ? ccp : ccg;
                for (int i = 0, n = pre ? nccp : nccg; i < n; i++)
                    if (m[i].cc == (int)f1 && m[i].t == t && (pin ? m[i].pin == pin : cc_live(&m[i]))) m[i].ch = (uint8_t)(int)(f4 + 0.5f);
                cc_changed(pre);
            }
            o = put(o, "ok cc set");
        }
    } else if (keyeq(tk[0], "del") && map_ok && nt >= 3 && parse_float(tk[2], &f1)) {
        int t = nt >= 4 ? (keyeq(tk[3], "none") ? -1 : cc_target_named(tk[3])) : -2;
        o = put(o, "ok cc del "); o = fmt_u(o, (uint32_t)cc_del(pre, (int)f1, t, nt > 4 && keyeq(tk[4], "live")));
    } else if (keyeq(tk[0], "clear") && map_ok) {
        if (pre) { nccp = 0; cc_changed(1); } else { nccg = 0; cc_changed(0); }
        o = put(o, "ok cc clear");
    } else if (keyeq(tk[0], "learn") && nt > 1 && (keyeq(tk[1], "a") || keyeq(tk[1], "b") || keyeq(tk[1], "exp_off"))) {
        exp_learn_arm(keyeq(tk[1], "a") ? 1 : keyeq(tk[1], "b") ? 2 : 0);   /* build 89: cc learn a|b|exp_off */
        o = put(o, "ok cc learn "); o = put(o, tk[1]);
    } else if (keyeq(tk[0], "learn") && nt > 1 && (keyeq(tk[1], "pedal") || keyeq(tk[1], "pedal_off"))) {
        pl_arm(keyeq(tk[1], "pedal"), -1, 0, 0);      /* build 123 (#66): Add a Pedal, listening (pedals.h) */
        o = put(o, "ok cc learn "); o = put(o, tk[1]);
    } else if (keyeq(tk[0], "learn") && nt > 2 && keyeq(tk[1], "button")) {   /* build 125: Add a Footswitch, pedal n */
        float fd;
        if (!parse_float(tk[2], &fd) || !pl_arm_button((int)fd - 1)) o = put(o, "? cc learn button: no such pedal, or 2 footswitches already");
        else o = put(o, "ok cc learn button");
    } else if (keyeq(tk[0], "learn")) {                /* cc learn [on|off] */
        cc_learn_on = nt > 1 ? keyeq(tk[1], "on") : !cc_learn_on;
        cc_learn_ms = main_ms;
        o = put(o, cc_learn_on ? "ok cc learn on" : "ok cc learn off");
    } else o = put(o, "? cc [list [ch [pd [pin]]]] | cc targets | cc set g|p <cc (128 + 4 pedal + state; 160 + 2 pedal + button: its toggle)> <target|none> [lo% hi% [ch 0-16 [pin|<n>]]] | cc del g|p <cc> [target [live]] | "
                      "cc clear g|p | cc learn [on|off|a|b|exp_off|pedal|pedal_off|button <pedal 1-8>]");
    return o;
}
