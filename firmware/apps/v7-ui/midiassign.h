/* ---- build 179: assigning MIDI ---------------------------------------------------------------------------------------
 * A knob: "Assign MIDI" on its block's page lists the block's controls (mb_rows); one pressed listens (ml_rows): move
 * the controller and it is assigned, for all presets until Works In says only this one. Holding the knob on a control
 * of a block's page (not on the Tiny Stomp: there a hold goes back) goes straight to listening.
 * An action (a scene, the next preset, the tuner, tap, the looper, a block on / off): Settings > MIDI > Actions
 * (ma_rows), the same page with a button: a CC, a note or a program change. Its map: mag (all presets), map_p (this
 * preset's, which replace the global ones of the same button).
 * Listening tells a pot from a button and ignores a pot barely touched (ml_midi). What the message does already is said
 * before it is taken (ml_busy).
 * Included by main.c after pedals.h; ml_midi and ma_midi from midi_in, ml_poll from the main loop. */

/* the actions: the footswitch jobs' numbers (lab_fs: they don't change), and these */
enum { MA_TUNER = 100, MA_FSMODE, MA_UNDO, MA_CLEAR, MA_END };
struct mact { uint16_t code; uint8_t act, how; };          /* code: as a pedal's button (pedals.h: 3 + kind * 4096 + ch *
                                                              128 + number); how 1: While held / Latching */
struct mact_rt { uint8_t dn; uint32_t ms; };
static struct mact mag[MA_G] SDRAM_CC, map_p[MA_P] SDRAM_CC, map_saved[MA_P] SDRAM_CC;
static struct mact_rt ma_rt[2][MA_G] SDRAM_CC;
static int nmag, nmap, nmap_saved;
static int ml_gen;                                         /* (the maps changed: the rows follow) */

static struct mact *ma_map(int pre, int **n) { *n = pre ? &nmap : &nmag; return pre ? map_p : mag; }
static void ma_clear(int pre) { int *n; ma_map(pre, &n); *n = 0; ml_gen++; }
static void ma_saved(void) { for (int i = 0; i < nmap; i++) map_saved[i] = map_p[i]; nmap_saved = nmap; }
static int ma_edited(void)
{
    if (nmap != nmap_saved) return 1;
    for (int i = 0; i < nmap; i++)
        if (map_p[i].code != map_saved[i].code || map_p[i].act != map_saved[i].act || map_p[i].how != map_saved[i].how) return 1;
    return 0;
}
static int ma_ok(int a) { return (a >= 0 && a <= FS_LAST && a != FS_PP) || (a >= MA_TUNER && a < MA_END); }
static int ma_block(int a) { return a <= FS_LAST && fs_target(a) >= 0; }
UI_COLD static const char *ma_name(int a)
{
    return a == MA_TUNER ? "Tuner" : a == MA_FSMODE ? "Footswitch mode" : a == MA_UNDO ? "Looper: undo / redo"
         : a == MA_CLEAR ? "Looper: clear" : lab_fs(a);
}
UI_COLD static int ma_put(int pre, int code, int a, int how)   /* 0, -1: full */
{
    int *n, i = 0;
    struct mact *m = ma_map(pre, &n);
    while (i < *n && !(m[i].code == code && m[i].act == a)) i++;
    if (i == *n) { if (*n >= (pre ? MA_P : MA_G)) return -1; (*n)++; }
    m[i] = (struct mact){(uint16_t)code, (uint8_t)a, (uint8_t)how};
    ma_rt[pre][i] = (struct mact_rt){0, main_ms};
    ml_gen++;
    if (!pre) ccg_dirty = 1;
    return 0;
}
UI_COLD static void ma_del_at(int pre, int i)
{
    int *n;
    struct mact *m = ma_map(pre, &n);
    if (i < 0 || i >= *n) return;
    for (--*n; i < *n; i++) { m[i] = m[i + 1]; ma_rt[pre][i] = ma_rt[pre][i + 1]; }
    ml_gen++;
    if (!pre) ccg_dirty = 1;
}
/* stored: "@=<action>", its code + 16384 how */
UI_COLD static int ma_load_entry(int pre, const char *num, float v)
{
    float f;
    if (!parse_float(num, &f) || !(f >= 0.0f) || f >= 256.0f || !ma_ok((int)f) || !(v >= 3.0f) || v >= 32768.0f) return 1;
    int c = (int)v, *n;
    struct mact *m = ma_map(pre, &n);
    if ((c & 16383) > 3 + 2 * 4096 + 16 * 128 + 127 || *n >= (pre ? MA_P : MA_G)) return 1;
    ma_rt[pre][*n] = (struct mact_rt){0, 0};
    m[(*n)++] = (struct mact){(uint16_t)(c & 16383), (uint8_t)(int)f, (uint8_t)(c >> 14)};
    ml_gen++;
    return 1;
}
UI_COLD static int ma_append(int pre, struct preset *p, uint32_t *k)
{
    int *n;
    const struct mact *m = ma_map(pre, &n);
    for (int i = 0; i < *n; i++) {
        if (*k >= PRESET_MAX) return -1;
        struct preset_entry *e = &p->e[(*k)++];
        for (int c = 0; c < PRESET_KEY; c++) e->key[c] = 0;
        fmt_u(put(e->key, "@="), m[i].act)[0] = 0;
        e->v = (float)(m[i].code + 16384 * m[i].how);
    }
    return 0;
}

/* ---- doing them ---- */
static void ma_run(int a, int on)                          /* on: 1 / 0 (a block held), -1 a press */
{
    if (a == MA_TUNER) { ctl_tuner(-1, SRC_PEDAL); return; }
    if (a == MA_FSMODE) { fs_mode_next(); return; }
    if (a == MA_UNDO || a == MA_CLEAR) { loop_do(LOOP_A + (a == MA_UNDO ? 2 : 3)); return; }
    if (on < 0) { fs_do(a, -1); return; }
    int t = fs_target(a);
    if (t >= 0 && inst_in(t)) ctl_inst(t, on, SRC_PEDAL);
}
static int ma_has_cc(int cc)                               /* an action answers to this CC */
{
    for (int p = 0; p < 2; p++)
        for (int i = 0, n = p ? nmap : nmag; i < n; i++) if ((((p ? map_p : mag)[i].code - 3) & ~(31 << 7)) == cc) return 1;
    return 0;
}
static int ma_code(int k, int ch, int d1) { return 3 + (k == 0xB0 ? 0 : k == 0xC0 ? 2 : 1) * 4096 + ch * 128 + d1; }
static int ma_midi(uint8_t st, uint8_t d1, uint8_t d2)     /* midi_in: 1: an action's button */
{
    int k = st & 0xF0;
    if (k != 0xB0 && k != 0x90 && k != 0x80 && k != 0xC0) return 0;
    int code = ma_code(k, (st & 15) + 1, d1), hit = 0;
    int down = k == 0xC0 || (k == 0x90 && d2) || (k == 0xB0 && d2 >= 64);
    for (int pre = 1; pre >= 0 && !hit; pre--) {           /* (the preset's replace the global ones of that button) */
        int *n;
        struct mact *m = ma_map(pre, &n);
        for (int i = 0; i < *n; i++) {
            if (m[i].code != code) continue;
            hit = 1;
            struct mact_rt *r = &ma_rt[pre][i];
            int again = main_ms - r->ms > 100u, was = r->dn;   /* (a button that only ever sends its On value) */
            r->dn = (uint8_t)down; r->ms = main_ms;
            int a = m[i].act;
            if (k == 0xC0) ma_run(a, -1);
            else if (!m[i].how) { if (down && (!was || again)) ma_run(a, -1); }
            else if (ma_block(a)) ma_run(a, down);         /* While held */
            else if (down != was || again) ma_run(a, -1);  /* Latching: each press sends one message, on then off */
        }
    }
    return hit;
}

/* ---- listening ---- */
enum { ML_OFF, ML_LISTEN, ML_ASK };
static struct {
    uint8_t mode, usb, add, told, isact, nudge;            /* usb: the Manager listens (ma listen); add: Add Another */
    int t, act, sub;                                       /* the control: its target; or the action; sub: a block's list */
    int pre, i, nth, n;                                    /* the assignment shown: the nth of n */
    int code, prog;                                        /* what came (ML_ASK; the Manager's: got) */
    uint32_t ms, last_ms;
    uint8_t lst, ld1, ld2, any;                            /* the last message (live) */
    int cc, ch;                                            /* the CC moving now */
    uint8_t lo[128], hi[128], cnt[128], mid[128];
    char name[28];
} ml SDRAM_CC;
static volatile float ml_pre, ml_rev, ml_min, ml_max, ml_how;
static struct {
    struct ccent g[CC_G], p[CC_P];
    struct mact ag[MA_G], ap[MA_P];
    int ng, np, nag, nap, preset, ok;
    float own;
} ml_undo SDRAM_CC;

/* (SDRAM_CC isn't zeroed: at power-on it holds anything. The UI draws a page as it opens, before ml_poll builds its
 * rows: build 179 crashed there on a leftover help pointer) */
static void ma_rows_build(void);
UI_COLD static void ml_init(void)
{
    memset(&ml, 0, sizeof ml); ml.cc = -1; ml_undo.ok = 0;
    memset(mb_page, 0, sizeof mb_page);
    memset(ma_rows, 0, sizeof ma_rows); memset(mb_rows, 0, sizeof mb_rows); memset(ml_rows, 0, sizeof ml_rows);
    memset(ma_help, 0, sizeof ma_help); memset(ml_help, 0, sizeof ml_help);
    ma_rows_build();
}
UI_COLD static void ml_listen(void)
{
    ml.mode = ML_LISTEN; ml.ms = main_ms; ml.any = 0; ml.told = 0; ml.cc = -1; ml.code = 0;
    for (int i = 0; i < 128; i++) { ml.lo[i] = 127; ml.hi[i] = ml.cnt[i] = ml.mid[i] = 0; }
    ml_gen++;
}
static void ml_got(int code);
/* a message while listening: 1: taken. A CC that has moved through values: a pot; one at 0 / 127 only (or at 0 and one
 * other value) that has stopped: a button (ml_poll). A pot barely touched: neither. */
UI_COLD static int ml_midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    if (ml.mode != ML_LISTEN) return 0;
    int k = st & 0xF0, ch = (st & 15) + 1;
    if (k != 0xB0 && k != 0x90 && k != 0x80 && k != 0xC0) return 0;
    ml.lst = st; ml.ld1 = d1; ml.ld2 = d2; ml.any = 1; ml.last_ms = main_ms;
    if (k == 0x80 || (k == 0x90 && !d2)) return 1;
    if (k != 0xB0) { ml_got(ma_code(k, ch, d1)); return 1; }
    ml.cc = d1; ml.ch = ch;
    if (d2 < ml.lo[d1]) ml.lo[d1] = d2;
    if (d2 > ml.hi[d1]) ml.hi[d1] = d2;
    if (ml.cnt[d1] < 255) ml.cnt[d1]++;
    if (d2 && d2 < 127 && ml.mid[d1] < 255) ml.mid[d1]++;
    if (ml.mid[d1] >= 3 && ml.hi[d1] - ml.lo[d1] >= 12) {
        if (d1 >= 32 && d1 < 64 && ml.cnt[d1 - 32]) d1 = (uint8_t)(d1 - 32);   /* (a 14-bit controller's fine half) */
        ml_got(ma_code(0xB0, ch, d1));
    }
    return 1;
}

/* ---- the assignments of a control ---- */
UI_COLD static int ml_nth(int isact, int id, int nth, int *pre, int *i, int paused)   /* how many it has; the nth's place */
{
    int k = 0;
    for (int p = 1; p >= 0; p--) {
        int n = isact ? (p ? nmap : nmag) : p ? ccp_n() : nccg;
        for (int j = 0; j < n; j++) {
            if (isact) { if ((p ? map_p : mag)[j].act != id) continue; }
            else {
                const struct ccent *e = cc_entry(p, j);
                if (e->t != id || e->cc >= EXP_CC || cc_live(e) == paused) continue;
            }
            if (k++ == nth) { *pre = p; *i = j; }
        }
    }
    return k;
}
UI_COLD static char *ml_ctext(char *o, int isact, int pre, int i)   /* "CC 20", "CC 20, Ch 3", "Note 60, Ch 1" */
{
    if (isact) {
        int c = (pre ? map_p : mag)[i].code - 3, kind = c >> 12;
        o = fmt_u(put(o, kind == 1 ? "Note " : kind == 2 ? "PC " : "CC "), (uint32_t)(c & 127));
        c = c >> 7 & 31;
        if (c == (sidx(&s_midi_ch) ? sidx(&s_midi_ch) : 1)) c = 0;   /* (the usual channel: not said) */
        if (c) o = fmt_u(put(o, ", Ch "), (uint32_t)c);
    } else {
        const struct ccent *e = cc_entry(pre, i);
        o = fmt_u(put(o, "CC "), e->cc);
        if (e->ch) o = fmt_u(put(o, ", Ch "), e->ch);
    }
    *o = 0;
    return o;
}
UI_COLD static const char *ml_value(int isact, int id)     /* a list's row: "CC 20", "CC 20 +1", "CC 20 (preset)", "" */
{
    static char t[32];
    int pre = 0, i = 0, n = ml_nth(isact, id, 0, &pre, &i, 0);
    t[0] = 0;
    if (n) {
        char *o = ml_ctext(t, isact, pre, i);
        if (n > 1) o = fmt_u(put(o, " +"), (uint32_t)(n - 1)); else if (pre) o = put(o, " (preset)");
        *o = 0;
    } else if (!isact && ml_nth(0, id, 0, &pre, &i, 1)) put(ml_ctext(t, 0, pre, i), ": paused");
    return t;
}
static int ml_mark(const volatile float *v)                /* ui_set_mark: 1 a CC moves it, 2 paused */
{
    int m = 0;
    for (int p = 0; p < 2; p++)
        for (int i = 0, n = p ? ccp_n() : nccg; i < n; i++) {
            const struct ccent *e = cc_entry(p, i);
            if (e->cc >= EXP_CC || e->t < 0 || cc_tptr(e->t) != v) continue;
            if (cc_live(e)) return 1;
            m = 2;
        }
    return m;
}

/* what a message does already, apart from the control being assigned. 0 nothing, 1 a built-in job, 2 another
 * assignment, 3 a pedal's (set up on its own page) */
UI_COLD static int ml_busy(int code, char *what)
{
    int kind = (code - 3) >> 12, num = (code - 3) & 127, ch = (code - 3) >> 7 & 31;
    for (int d = 0; d < PD_N; d++)
        if (pd_kind(d) && ((pd_kind(d) == PD_MIDI && !kind && pd_cc(d) == num && pd_ch(d) == ch) || pd_bc(d, 0) == code || pd_bc(d, 1) == code)) {
            put(what, pd_name(d));
            return 3;
        }
    for (int p = 0; p < 2; p++)
        for (int i = 0, n = p ? nmap : nmag; i < n; i++) {
            const struct mact *m = &(p ? map_p : mag)[i];
            if (m->code == code && !(ml.isact && m->act == ml.act)) { put(what, ma_name(m->act)); return 2; }
        }
    if (!kind)
        for (int p = 0; p < 2; p++)
            for (int i = 0, n = p ? ccp_n() : nccg; i < n; i++) {
                const struct ccent *e = cc_entry(p, i);
                if (e->cc == num && e->t >= 0 && cc_live(e) && (ml.isact || e->t != ml.t)) { cc_pretty(what, e->t, 22); return 2; }
            }
    if (kind == 2 && num >= sidx(&s_pc_off) && num - sidx(&s_pc_off) < PRESET_COUNT) {
        fmt_u(put(what, "Preset "), (uint32_t)(num - sidx(&s_pc_off) + 1))[0] = 0;
        return 1;
    }
    if (kind) return 0;
    for (unsigned i = 1; i < sizeof cc_fixed / sizeof cc_fixed[0]; i++) {
        if (num < cc_fixed[i].a || num > cc_fixed[i].b) continue;
        int a = num == MIDI_CC_TAP ? 2 + (int)NBLOCKS : num == MIDI_CC_TUNER ? MA_TUNER : num == MIDI_CC_PREV ? 0 : num == MIDI_CC_NEXT ? 1
              : num == MIDI_CC_LOOP ? FS_LOOP_A : num == MIDI_CC_LOOP + 1 ? FS_LOOP_B : num == MIDI_CC_LOOP + 2 ? MA_UNDO
              : num == MIDI_CC_LOOP + 3 ? MA_CLEAR : num >= MIDI_CC_BLOCK ? 2 + num - MIDI_CC_BLOCK : -1;
        if (ml.isact && a == ml.act) return 0;             /* (its own job) */
        put(what, a < 0 ? cc_fixed[i].job : ma_name(a));
        return 1;
    }
    return 0;
}
UI_COLD static void ml_keep(void)                          /* the maps before a change, for Undo */
{
    for (int i = 0; i < CC_G; i++) ml_undo.g[i] = ccg[i];
    for (int i = 0; i < CC_P; i++) ml_undo.p[i] = ccp[i];
    for (int i = 0; i < MA_G; i++) ml_undo.ag[i] = mag[i];
    for (int i = 0; i < MA_P; i++) ml_undo.ap[i] = map_p[i];
    ml_undo.ng = nccg; ml_undo.np = nccp; ml_undo.nag = nmag; ml_undo.nap = nmap;
    ml_undo.own = p_map_own; ml_undo.preset = preset_cur; ml_undo.ok = 1;
}
UI_COLD static void ml_take(int both)                      /* ml.code goes to the control (both: what has it keeps it) */
{
    int kind = (ml.code - 3) >> 12, num = (ml.code - 3) & 127, ch = (ml.code - 3) >> 7 & 31, pre = 0, i = 0, lo = 0, hi = 100, how = 0;
    ml_keep();
    if (!both) {                                           /* (its other assignments go) */
        for (int p = 0; p < 2; p++) {
            for (int j = (p ? nmap : nmag) - 1; j >= 0; j--) {
                const struct mact *m = &(p ? map_p : mag)[j];
                if (m->code == ml.code && !(ml.isact && m->act == ml.act)) ma_del_at(p, j);
            }
            for (int j = (p ? ccp_n() : nccg) - 1; !kind && j >= 0; j--) {
                const struct ccent *e = cc_entry(p, j);
                if (e->cc == num && cc_live(e) && (ml.isact || e->t != ml.t)) cc_del_at(p, j);
            }
        }
    }
    int n = ml_nth(ml.isact, ml.isact ? ml.act : ml.t, ml.add ? 0 : ml.nth, &pre, &i, 0), r;
    if (n && !ml.add) {                                    /* Change Controller: its range, where it works: kept */
        if (ml.isact) { how = (pre ? map_p : mag)[i].how; ma_del_at(pre, i); }
        else { lo = cc_entry(pre, i)->lo; hi = cc_entry(pre, i)->hi; cc_del_at(pre, i); }
    } else pre = 0;
    if (ml.isact) r = ma_put(pre, ml.code, ml.act, kind == 2 ? 0 : how);
    else {
        r = cc_put_pin(pre, num, ml.t, lo, hi, cc_pin_now(ml.t));
        struct ccent *m = pre ? ccp : ccg;
        for (int j = 0, c = pre ? nccp : nccg; !r && j < c; j++)   /* (not the channel the pedal listens on: its own) */
            if (m[j].cc == num && m[j].t == ml.t && cc_live(&m[j])) m[j].ch = (uint8_t)(sidx(&s_midi_ch) && sidx(&s_midi_ch) != ch ? ch : 0);
    }
    ml.mode = ML_OFF; ml.add = 0; ml.nth = 0;
    ml_gen++;
    if (r) { ml_undo.ok = 0; ui_message("No room: remove an assignment first", ""); return; }
    for (int k = 0, p, j; k < ml_nth(ml.isact, ml.isact ? ml.act : ml.t, k, &p, &j, 0); k++)
        if (p == pre && (ml.isact ? (p ? map_p : mag)[j].code == ml.code : cc_entry(p, j)->cc == num)) ml.nth = k;
    char m[48];
    put(fmt_u(put(m, kind == 1 ? "Note " : kind == 2 ? "PC " : "CC "), (uint32_t)num), " > ");
    ui_message(m, ml.name);
}
UI_COLD static void ml_got(int code)
{
    char what[40];
    if (ml.usb) { ml.code = code; ml.mode = ML_OFF; return; }   /* (the Manager asks: ma state) */
    if (!ml.isact && code >= 3 + 4096) {
        if (!ml.told) { ml.told = 1; ui_message("A knob needs a CC, not a note or PC", ""); }
        return;
    }
    int b = ml_busy(code, what);
    if (b == 3) {
        if (!ml.told) { ml.told = 1; ui_message("Already in use: ", what); }
        return;
    }
    ml.code = code;
    if (b) { ml.mode = ML_ASK; ml.prog = b; ml_gen++; return; }
    ml_take(1);
}

/* ---- the control's page (ml_rows) ---- */
static int ml_seen_gen = -1;
UI_COLD static const char *act_ml_live(int run)
{
    static char t[24];
    if (run) return 0;
    if (!ml.any) return main_ms - ml.ms > 8000u ? "Nothing yet" : "Waiting";
    midi_text(t, ml.lst, ml.ld1, ml.ld2);
    return t;
}
UI_COLD static const char *act_ml_cancel(int run)
{
    if (!run) return "";
    int pre, i;
    ml.mode = ML_OFF; ml.add = 0; ml_gen++;
    if (!ml_nth(ml.isact, ml.isact ? ml.act : ml.t, 0, &pre, &i, 0)) ui_settings_up();   /* (nothing to show here) */
    return 0;
}
UI_COLD static const char *act_ml_busy(int run)
{
    static char t[40];
    if (run) return 0;
    t[0] = 0;
    ml_busy(ml.code, t);
    return t;
}
UI_COLD static const char *act_ml_use(int run) { if (run) ml_take(ml.prog != 2); return run ? 0 : ""; }
UI_COLD static const char *act_ml_both(int run) { if (run) ml_take(1); return run ? 0 : ""; }
UI_COLD static const char *act_ml_listen(int run) { if (run) ml_listen(); return run ? 0 : ""; }
UI_COLD static const char *act_ml_add(int run) { if (run) { ml.add = 1; ml_listen(); } return run ? 0 : ""; }
UI_COLD static const char *act_ml_which(int run)           /* Controller: "CC 20", "CC 20 (1 of 2)": a press: the next */
{
    static char t[32];
    if (run) { if (ml.n > 1) { ml.nth = (ml.nth + 1) % ml.n; ml_gen++; } return 0; }
    char *o = ml_ctext(t, ml.isact, ml.pre, ml.i);
    if (ml.n > 1) put(fmt_u(put(fmt_u(put(o, " ("), (uint32_t)(ml.nth + 1)), " of "), (uint32_t)ml.n), ")");
    return t;
}
UI_COLD static const char *act_ml_remove(int run)
{
    if (!run) return "";
    int pre, i;
    ml_keep();
    if (ml.isact) ma_del_at(ml.pre, ml.i); else cc_del_at(ml.pre, ml.i);
    ml.nth = 0; ml_gen++;
    if (!ml_nth(ml.isact, ml.isact ? ml.act : ml.t, 0, &pre, &i, 0)) ui_settings_up();
    return "Assignment removed";
}
UI_COLD static const char *act_ml_undo(int run)
{
    if (!run) return "";
    if (!ml_undo.ok || ml_undo.preset != preset_cur) return "Nothing to undo";
    for (int i = 0; i < CC_G; i++) ccg[i] = ml_undo.g[i];
    for (int i = 0; i < CC_P; i++) ccp[i] = ml_undo.p[i];
    for (int i = 0; i < MA_G; i++) mag[i] = ml_undo.ag[i];
    for (int i = 0; i < MA_P; i++) map_p[i] = ml_undo.ap[i];
    nccg = ml_undo.ng; nccp = ml_undo.np; nmag = ml_undo.nag; nmap = ml_undo.nap; p_map_own = ml_undo.own;
    ml_undo.ok = 0; ml.nth = 0; ml_gen++;
    cc_changed(0);
    int pre, i;
    if (!ml_nth(ml.isact, ml.isact ? ml.act : ml.t, 0, &pre, &i, 0)) ui_settings_up();
    return "Undone";
}
UI_COLD static const char *act_ml_here(int run)            /* Paused: it moves this effect's knob from now on */
{
    if (!run) return "";
    int pre, i;
    ml_keep();
    if (ml_nth(0, ml.t, 0, &pre, &i, 1)) {
        cc_entry(pre, i)->pin = cc_pin_now(ml.t);
        cc_changed(pre); ml_gen++;
    }
    return 0;
}
UI_COLD static const char *act_ml_other(int run) { return run ? 0 : "Another effect"; }
LABELS(lab_ml_in, "All presets", "This preset")
LABELS(lab_ml_held, "Each press", "While held")
LABELS(lab_ml_latch, "Each press", "Latching")
#define MR(nm, val, lo_, hi_, st_, fmt_, ro_, fn_, hlp) do { ml_help[n] = hlp; \
        ml_rows[n++] = (struct ui_param){nm, val, lo_, hi_, st_, fmt_, ro_, fn_}; } while (0)
#define MA_ROW(nm, fn_, hlp) MR(nm, 0, 0, 0, 0, UI_ACTION, 0, fn_, hlp)
UI_COLD static void ml_build(void)
{
    int n = 0, id = ml.isact ? ml.act : ml.t;
    ml.pre = ml.i = 0;
    ml.n = ml_nth(ml.isact, id, ml.nth, &ml.pre, &ml.i, 0);
    if (ml.nth >= ml.n) { ml.nth = 0; ml_nth(ml.isact, id, 0, &ml.pre, &ml.i, 0); }
    MR(ml.name, 0, 0, 0, 0, UI_HEAD, 0, 0, 0);
    if (ml.mode == ML_LISTEN) {
        MR(ml.isact ? "Press your button" : "Move your controller", 0, 0, 0, 0, UI_ACTION, UI_RO, act_ml_live,
           ml.nudge ? "Nothing has come in: check its cable, and MIDI > Ports in Settings."
                    : ml.isact ? "The button or footswitch for it: a CC, a note or a program change." : "Turn the knob you want for it.");
        MA_ROW("Cancel", act_ml_cancel, "Leave it as it was.");
    } else if (ml.mode == ML_ASK) {
        MR("Already used for", 0, 0, 0, 0, UI_ACTION, UI_RO, act_ml_busy, "That message does this already.");
        MA_ROW(ml.prog == 2 ? "Replace It" : "Use It Anyway", act_ml_use,
               ml.prog == 2 ? "It moves to this one; the other loses it." : "Its usual job stops while it is assigned here.");
        if (ml.prog == 2) MA_ROW("Use It for Both", act_ml_both, "It does the two at once.");
        MA_ROW("Try Another", act_ml_listen, "Listen again.");
        MA_ROW("Cancel", act_ml_cancel, "Leave it as it was.");
    } else {
        int pre, i;
        if (ml.n) {
            MR("Controller", 0, 0, 0, 0, UI_ACTION, ml.n > 1 ? 0 : UI_RO, act_ml_which, ml.n > 1 ? "Press: the next one." : "What it answers to.");
            MR("Works In", &ml_pre, 0, 1, 1, UI_LIST, 0, lab_ml_in, "This preset: save the preset to keep it.");
            if (!ml.isact) {
                MR("Reverse", &ml_rev, 0, 1, 1, UI_ONOFF, 0, 0, "Turn it the other way round.");
                MR("From", &ml_min, 0, 1, 0.01f, UI_PCT, 0, 0, "Where the controller starts.");
                MR("To", &ml_max, 0, 1, 0.01f, UI_PCT, 0, 0, "Where the controller ends.");
            } else if ((ml.pre ? map_p : mag)[ml.i].code < 3 + 2 * 4096) {
                if (ma_block(ml.act)) MR("Button", &ml_how, 0, 1, 1, UI_LIST, 0, lab_ml_held, "Each press switches it, or it is on only while held.");
                else MR("Button", &ml_how, 0, 1, 1, UI_LIST, 0, lab_ml_latch, "Latching: for a switch that needs two presses to act.");
            }
            MA_ROW("Change Controller", act_ml_listen, "Another one instead.");
            MA_ROW("Add Another", act_ml_add, "A second one for the same.");
            MA_ROW("Remove", act_ml_remove, "It answers to nothing.");
        } else {
            if (!ml.isact && ml_nth(0, ml.t, 0, &pre, &i, 1)) {
                MR("Paused", 0, 0, 0, 0, UI_ACTION, UI_RO, act_ml_other, "It was assigned with another effect in this block.");
                MA_ROW("Use It Here Too", act_ml_here, "Its controller moves this effect's knob instead.");
            }
            MA_ROW("Listen", act_ml_listen, "Then move the controller.");
        }
        if (ml_undo.ok) MA_ROW("Undo", act_ml_undo, "As it was before the last change.");
    }
    if (ml.n && ml.isact) { const struct mact *m = &(ml.pre ? map_p : mag)[ml.i]; ml_how = m->how; }
    else if (ml.n) {
        const struct ccent *e = cc_entry(ml.pre, ml.i);
        ml_rev = e->lo > e->hi;
        ml_min = (float)(e->lo > e->hi ? e->hi : e->lo) * 0.01f; ml_max = (float)(e->lo > e->hi ? e->lo : e->hi) * 0.01f;
    }
    ml_pre = (float)ml.pre;
    groups[GR_MLRN].n = mb_page[1].n = (uint8_t)n;
}
UI_COLD static void ml_edited(void)                        /* the page's values -> the assignment */
{
    if (!ml.n || ml.mode) return;
    int to = ml_pre > 0.5f;
    if (to != ml.pre) {
        if (to && preset_cur < 0) { ml_pre = 0; ui_message("No preset loaded", ""); return; }
        ml_keep();
        int r;
        if (ml.isact) {
            struct mact m = (ml.pre ? map_p : mag)[ml.i];
            r = ma_put(to, m.code, m.act, m.how);
            if (!r) ma_del_at(ml.pre, ml.i);
        } else {
            struct ccent e = *cc_entry(ml.pre, ml.i);
            r = cc_put_pin(to, e.cc, e.t, e.lo, e.hi, e.pin);
            if (!r) {
                for (int j = 0, c = to ? nccp : nccg; j < c; j++)
                    if (cc_entry(to, j)->cc == e.cc && cc_entry(to, j)->t == e.t && cc_entry(to, j)->pin == e.pin) cc_entry(to, j)->ch = e.ch;
                cc_del_at(ml.pre, ml.i);
            }
        }
        ml.nth = 0; ml_gen++;
        if (r) { ml_undo.ok = 0; ml_pre = (float)ml.pre; ui_message("No room there: remove one first", ""); }
        else if (to) ui_message("Save the preset to keep it", "");
        return;
    }
    if (ml.isact) {
        struct mact *m = &(ml.pre ? map_p : mag)[ml.i];
        int how = ml_how > 0.5f;
        if (m->how != how) { m->how = (uint8_t)how; if (!ml.pre) ccg_dirty = 1; }
        return;
    }
    struct ccent *e = cc_entry(ml.pre, ml.i);
    int lo = (int)(ml_min * 100.0f + 0.5f), hi = (int)(ml_max * 100.0f + 0.5f);
    if (lo > hi) {                                         /* (one pushes the other: Reverse turns it round) */
        if ((e->lo > e->hi ? e->hi : e->lo) != lo) { hi = lo; ml_max = ml_min; } else { lo = hi; ml_min = ml_max; }
    }
    if (ml_rev > 0.5f) { int t = lo; lo = hi; hi = t; }
    if (e->lo != lo || e->hi != hi) { e->lo = (uint8_t)lo; e->hi = (uint8_t)hi; if (!ml.pre) ccg_dirty = 1; }
}
UI_COLD static void ml_open(int isact, int id, const char *name)   /* (then ui_settings_go_rows(ml_rows)) */
{
    int pre, i;
    ml.isact = (uint8_t)isact; ml.usb = ml.add = 0; ml.nth = 0; ml.nudge = 0; ml.mode = ML_OFF; ml_undo.ok = 0;
    if (isact) ml.act = id; else ml.t = id;
    int k = 0;
    for (; name[k] && k < (int)sizeof ml.name - 1; k++) ml.name[k] = name[k];
    ml.name[k] = 0;
    if (!ml_nth(isact, id, 0, &pre, &i, 0) && (isact || !ml_nth(0, id, 0, &pre, &i, 1))) ml_listen();
    ml_build();
    ui_settings_go_rows(ml_rows);
}

/* ---- a block's controls (mb_rows, over its page: ui_page_over) ---- */
static volatile float mb_scope[MB_ROWS] SDRAM_CC;
static int mb_b = -1;
UI_COLD static int mb_job(int b)                           /* the job that switches block b (-1: none) */
{
    for (int a = 2; a <= FS_LAST; a++) if (a != FS_PP && fs_target(a) == b) return a;
    return -1;
}
UI_COLD static const struct ui_param *mb_params(int b, int *n)
{
    uint8_t m = ublk[b].n;
    const struct ui_param *p = ublk[b].variant ? ublk[b].variant(&m) : ublk[b].params;
    *n = m;
    return p;
}
UI_COLD static const char *act_mb_row(int run)
{
    int r = (int)(ui_label_p->v - mb_scope), n;
    if (r < 0 || r >= MB_ROWS || mb_b < 0) return "";
    int j = r - 1;
    if (j < 0) {                                           /* On / Off */
        int a = mb_job(mb_b);
        if (!run) return ml_value(1, a);
        ml_open(1, a, ma_name(a));
        return 0;
    }
    const struct ui_param *p = mb_params(mb_b, &n);
    if (j >= n) return "";
    int t = cc_target_of(p[j].v);
    if (!run) return ml_value(0, t);
    ml_open(0, t, p[j].name);
    return 0;
}
UI_COLD static int mb_can(const struct ui_param *p)
{
    return p->v && p->fmt != UI_HEAD && p->fmt != UI_ACTION && p->fmt != UI_GO && !(p->readonly & (UI_RO | UI_MODEL)) && cc_target_of(p->v) >= 0;
}
UI_COLD static void mb_build(void)
{
    int n = 0, np;
    if (mb_b < 0) return;
    const struct ui_param *p = mb_params(mb_b, &np);
    if (mb_job(mb_b) >= 0) mb_rows[n++] = (struct ui_param){"On / Off", &mb_scope[0], 0, 0, 0, UI_ACTION, 0, act_mb_row};
    for (int j = 0; j < np && j < MB_ROWS - 2; j++)
        if (mb_can(&p[j])) mb_rows[n++] = (struct ui_param){p[j].name, &mb_scope[j + 1], 0, 0, 0, UI_ACTION, 0, act_mb_row};
    mb_page[0].n = (uint8_t)n;
}
UI_COLD static void mb_open(int b)
{
    static const char *help[MB_ROWS] SDRAM_CC;
    if (b < 0 || b >= NINST) return;
    mb_b = b;
    for (int i = 0; i < MB_ROWS; i++) help[i] = "Press one, then move your controller.";
    mb_page[0] = (struct ui_group){ublk[b].name, mb_rows, 0, 0, help, 0, 0, 0, 0};
    mb_page[1] = (struct ui_group){"Assign MIDI", ml_rows, 0, 0, ml_help, 0, 0, 0, 0};
    mb_build();
    ui_page_over(mb_page, 2);
}
UI_COLD static const char *act_mb_open(int run)            /* a block page's Assign MIDI row (chain_extra) */
{
    int b = (int)(ui_label_p->v - mb_blk);
    if (b < 0 || b >= NINST) return "";
    if (run) { mb_open(b); return 0; }
    static char t[16];
    int n, k = 0, a = mb_job(b), pre, i;
    const struct ui_param *p = mb_params(b, &n);
    for (int j = 0; j < n; j++) k += p[j].v && p[j].fmt != UI_HEAD && ml_mark(p[j].v) == 1;   /* (every refresh: cheap) */
    if (a >= 0) k += ml_nth(1, a, 0, &pre, &i, 0) > 0;
    if (!k) return "";
    put(fmt_u(t, (uint32_t)k), " assigned");
    return t;
}
UI_COLD static int mb_hold(int b, volatile float *v)       /* ui.c: the knob held on a block page's control */
{
    int n, a = v == ublk[b].on ? mb_job(b) : -1;
    if (a >= 0) { mb_open(b); ml_open(1, a, ma_name(a)); return 1; }
    const struct ui_param *p = mb_params(b, &n);
    for (int j = 0; j < n; j++)
        if (p[j].v == v && mb_can(&p[j])) { mb_open(b); ml_open(0, cc_target_of(v), p[j].name); return 1; }
    return 0;
}

/* ---- Settings > MIDI > Actions (ma_rows) ---- */
static char ma_names[MA_ROWS][32] SDRAM_CC;
static volatile float ma_scope[MA_END] SDRAM_CC;
UI_COLD static const char *act_ma_row(int run)
{
    int a = (int)(ui_label_p->v - ma_scope);
    if (!ma_ok(a)) return "";
    if (!run) return ml_value(1, a);
    ml_open(1, a, ma_name(a));
    return 0;
}
UI_COLD static const char *lab_ma_n(int k)                 /* Actions' value: "3 assigned" */
{
    static char t[16];
    (void)k;
    if (!(nmag + nmap)) return "";
    put(fmt_u(t, (uint32_t)(nmag + nmap)), " assigned");
    return t;
}
UI_COLD static void ma_rows_build(void)
{
    static const int8_t fixed[] = {-1, FS_SCENE_1, FS_SCENE_1 + 1, FS_SCENE_1 + 2, FS_SCENE_1 + 3, FS_SCENE_PREV, FS_SCENE_NEXT,
                                   -2, 0, 1, -3, MA_TUNER, 2 + (int)NBLOCKS, MA_FSMODE, -4, FS_LOOP_A, FS_LOOP_B, MA_UNDO, MA_CLEAR, -5};
    static const char *const head[] = {"Scenes", "Presets", "Tools", "Looper", "Blocks"};
    int n = 0;
    for (unsigned k = 0; k < sizeof fixed; k++) {
        int a = fixed[k];
        ma_help[n] = a < 0 ? 0 : "Press, then press your MIDI button.";
        if (a < 0) { ma_rows[n++] = (struct ui_param)HEAD(head[-1 - a]); continue; }
        put(ma_names[n], ma_name(a));
        ma_rows[n] = (struct ui_param){ma_names[n], &ma_scope[a], 0, 0, 0, UI_ACTION, 0, act_ma_row};
        n++;
    }
    int top = n;
    for (int a = 2; a <= FS_LAST && n < MA_ROWS; a++) {    /* the blocks in this chain, and those assigned */
        if (a == FS_PP || a == 2 + (int)NBLOCKS || !ma_block(a)) continue;
        int t = fs_target(a), pre, i;
        if (!(inst_in(t) && mb_job(t) == a) && !ml_nth(1, a, 0, &pre, &i, 0)) continue;
        ma_help[n] = "Press, then press your MIDI button.";
        put(ma_names[n], ma_name(a));
        ma_rows[n] = (struct ui_param){ma_names[n], &ma_scope[a], 0, 0, 0, UI_ACTION, 0, act_ma_row};
        n++;
    }
    if (n == top) n--;                                     /* (no heading for none) */
    groups[GR_MACT].n = (uint8_t)n;
}

/* ---- the main loop ---- */
UI_COLD __attribute__((noipa)) static void ml_poll(void)   /* (tests call it) */
{
    static uint32_t sig_was;
    if (ml.mode == ML_LISTEN) {
        uint32_t q = main_ms - ml.last_ms;
        int c = ml.cc;
        if (c >= 0 && q > 350u && ml.hi[c] >= 64 && (!ml.mid[c] || (!ml.lo[c] && ml.cnt[c] == 2))) ml_got(ma_code(0xB0, ml.ch, c));   /* a button */
        if (ml.mode == ML_LISTEN && c >= 0 && q > 350u) ml.cc = -1;
        int nudge = !ml.any && main_ms - ml.ms > 8000u;
        if (nudge != ml.nudge) { ml.nudge = (uint8_t)nudge; ml_gen++; }
        if (ml.mode == ML_LISTEN && main_ms - ml.ms > 60000u) {
            ml.mode = ML_OFF; ml_gen++;
            if (!ml.usb) ui_message("Nothing came: listening off", "");
        }
    }
    const struct ui_param *r = ui_settings_rows();
    if (r != ml_rows && ml.mode && !ml.usb) { ml.mode = ML_OFF; ml.add = 0; }   /* (left) */
    if (r != ml_rows && r != mb_rows && r != ma_rows) { ml_seen_gen = -1; return; }
    if (r == ml_rows) ml_edited();
    uint32_t h = (uint32_t)preset_cur * 131u ^ (uint32_t)ccp_n() << 8 ^ (uint32_t)nccg << 16 ^ (uint32_t)chain_len << 24;
    if (r == mb_rows) { int n; h ^= (uint32_t)(uintptr_t)mb_params(mb_b, &n); h ^= (uint32_t)n << 12; }
    else if (r == ml_rows && !ml.isact) h ^= (uint32_t)cc_pin_now(ml.t);
    if ((ml_seen_gen == ml_gen && h == sig_was) || ui_settings_editing()) return;
    int built = ml_seen_gen >= 0;
    ml_seen_gen = ml_gen; sig_was = h;
    if (r == ml_rows) ml_build(); else if (r == mb_rows) mb_build(); else ma_rows_build();
    if (built) ui_settings_changed();
}

/* USB: ma [list] | ma actions | ma set g|p <action> cc|note|pc <number> [ch [how]] | ma del g|p <action> [cc|note|pc
 * <number> ch] | ma clear g|p | ma listen [off] | ma state */
UI_COLD static char *ma_ctext(char *o, int code)           /* "cc,20,1" */
{
    int c = code - 3, kind = c >> 12;
    o = put(o, kind == 1 ? "note," : kind == 2 ? "pc," : "cc,");
    o = fmt_u(o, (uint32_t)(c & 127)); *o++ = ',';
    return fmt_u(o, (uint32_t)(c >> 7 & 31));
}
UI_COLD static int ma_parse(char tk[][12], int nt, int at)   /* cc|note|pc <number> [ch]: a code, 0: not one */
{
    float n, c = 1;
    int kind = nt > at + 1 ? keyeq(tk[at], "cc") ? 0 : keyeq(tk[at], "note") ? 1 : keyeq(tk[at], "pc") ? 2 : -1 : -1;
    if (kind < 0 || !parse_float(tk[at + 1], &n) || !(n >= 0.0f) || n > 127.0f) return 0;
    if (nt > at + 2 && (!parse_float(tk[at + 2], &c) || !(c >= 1.0f) || c > 16.0f)) return 0;
    return 3 + kind * 4096 + (int)c * 128 + (int)n;
}
UI_COLD static char *ma_usb(char *buf, char *o, const char *q)
{
    char tk[7][12];
    int nt = 0;
    while (*q && nt < 7) {
        while (*q == ' ') q++;
        if (!*q) break;
        int l = 0;
        while (*q && *q != ' ') { if (l < 11) tk[nt][l++] = *q; q++; }
        tk[nt++][l] = 0;
    }
    float fa = -1, fh = 0;
    int pre = nt > 1 && keyeq(tk[1], "p"), map_ok = nt > 1 && (pre || keyeq(tk[1], "g")), *n;
    int a = nt > 2 && parse_float(tk[2], &fa) && fa >= 0.0f && fa < 256.0f && ma_ok((int)fa) ? (int)fa : -1;
    if (!nt || keyeq(tk[0], "list")) {                     /* ma n=<g>/<p> g,<action>,<cc|note|pc>,<number>,<ch>,<how> ... */
        o = fmt_u(put(o, "ma n="), (uint32_t)nmag); *o++ = '/'; o = fmt_u(o, (uint32_t)nmap);
        for (int p = 0; p < 2; p++) {
            const struct mact *m = ma_map(p, &n);
            for (int i = 0; i < *n; i++) {
                o = out_room(buf, o);
                o = fmt_u(put(o, p ? " p," : " g,"), m[i].act); *o++ = ',';
                o = ma_ctext(o, m[i].code); *o++ = ',';
                o = fmt_u(o, m[i].how);
            }
        }
    } else if (keyeq(tk[0], "actions")) {                  /* ma actions <number>=<name>;... */
        o = put(o, "ma actions ");
        for (int i = 0; i < MA_END; i++) {
            if (!ma_ok(i)) continue;
            o = out_room(buf, o);
            o = fmt_u(o, (uint32_t)i); *o++ = '='; o = put(o, ma_name(i)); *o++ = ';';
        }
    } else if (keyeq(tk[0], "set") && map_ok && a >= 0 && ma_parse(tk, nt, 3) && (nt < 7 || parse_float(tk[6], &fh))) {
        if (pre && preset_cur < 0) o = put(o, "err ma: no preset loaded");
        else o = put(o, ma_put(pre, ma_parse(tk, nt, 3), a, fh > 0.5f) ? "err ma: the map is full" : "ok ma set");
    } else if (keyeq(tk[0], "del") && map_ok && a >= 0 && (nt == 3 || ma_parse(tk, nt, 3))) {
        const struct mact *m = ma_map(pre, &n);
        int gone = 0, code = nt > 3 ? ma_parse(tk, nt, 3) : 0;
        for (int i = *n - 1; i >= 0; i--) if (m[i].act == a && (!code || m[i].code == code)) { ma_del_at(pre, i); gone++; }
        o = fmt_u(put(o, "ok ma del "), (uint32_t)gone);
    } else if (keyeq(tk[0], "clear") && map_ok) {
        ma_clear(pre);
        if (!pre) ccg_dirty = 1;
        o = put(o, "ok ma clear");
    } else if (keyeq(tk[0], "listen")) {                   /* the Manager listens (it says what it is for itself) */
        ml.usb = 1;
        if (nt > 1 && keyeq(tk[1], "off")) { ml.mode = ML_OFF; ml.code = 0; o = put(o, "ok ma listen off"); }
        else { ml_listen(); o = put(o, "ok ma listen"); }
    } else if (keyeq(tk[0], "state")) {                    /* ma state on|off last=<..>,<value> got=cc,20,1 */
        o = put(o, ml.usb && ml.mode == ML_LISTEN ? "ma state on" : "ma state off");
        if (ml.usb && ml.any) {
            o = ma_ctext(put(o, " last="), ma_code(ml.lst & 0xF0, (ml.lst & 15) + 1, ml.ld1));
            *o++ = ','; o = fmt_u(o, ml.ld2);
        }
        if (ml.usb && ml.code) o = ma_ctext(put(o, " got="), ml.code);
    } else o = put(o, "? ma [list] | ma actions | ma set g|p <action> cc|note|pc <number> [ch 1-16 [how 0|1]] | ma del g|p <action> "
                      "[cc|note|pc <number> <ch>] | ma clear g|p | ma listen [off] | ma state");
    return o;
}
