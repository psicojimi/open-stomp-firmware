/* "desc": what the Managers would otherwise have to copy from this firmware by hand (settings, their names and lists,
 * the factory types' controls, EQ presets), read out of the pedal's own menu tables. Included by main.c before
 * commands.h.
 *   desc          desc n=<items> sum=<FNV-1a of every item>   (a Manager keeps the items by their sum)
 *   desc sums     desc sums=<8 hex digits an item>            (a Manager reads only the items it hasn't)
 *   desc <from> [<to>]   desc i=<from> next=<j> <item> ...     (items from..to-1, about DESC_PIECE bytes a reply)
 * Items (texts %XX-coded):
 *   s,key,lo,hi[,step,fmt,group,name,help,labels]   a setting (the part in [] only if a menu shows it)
 *   t,kind,type,name,row,row..                      a factory type: row = key:name:lo:hi:step:fmt:labels
 *   e,set,name:v;v;..,name:v;v;..                   EQ presets (0 Parametric, 1 Graphic 6, 2 Graphic 10, 3 Global)
 *   l,id,label;label;..                             another list (scenes, chain: the blocks' chain names)
 * A new setting or list entry shows by itself; a new fmt or kind of item needs the Managers to know it. */

#define DESC_ITEM 4096u
#define DESC_PIECE 1400u
static char desc_item[DESC_ITEM] __attribute__((section(".sdram.desc")));
static char *desc_o;

static void d_raw(const char *s)
{
    while (*s && desc_o < desc_item + DESC_ITEM - 1u) *desc_o++ = *s++;
    *desc_o = 0;
}
static void d_text(const char *s)                  /* a name, up to a tab (a label's help line) */
{
    char t[2] = {0, 0}, e[4];
    for (; s && *s && *s != '\t'; s++) { t[0] = *s; put_pct(e, t); d_raw(e); }
}
static void d_num(float v)                          /* 3 decimals at most, no trailing zeros */
{
    char b[24], *e = fmt_val(b, v);
    while (e > b && e[-1] == '0') e--;
    if (e > b && e[-1] == '.') e--;
    *e = 0;
    d_raw(b);
}
static void d_labels(const struct ui_param *p, float lo, float hi)
{
    if (!p->label || (p->fmt != UI_LIST && p->fmt != UI_ONOFF)) return;
    for (int i = (int)lo; i <= (int)hi && i < (int)lo + 130; i++) {
        if (i != (int)lo) d_raw(";");
        d_text(p->label(i));
    }
}
static const char *d_key(const volatile float *v)
{
    for (unsigned i = 0; i < NKEYS; i++) if (keys[i].v == v) return keys[i].key;
    return 0;
}

static void d_setting(unsigned j)
{
    const volatile float *v = skeys[j].v;
    const struct ui_param *p = 0;
    const char *group = 0, *help = 0;
#ifdef OPENSTOMP_CUSTOM_HOME
    if (v == &s_ui_style) v = &s_style_row;                 /* (shown by its row in the list) */
#endif
    for (int g = 0; g < NGROUPS && !p; g++)
        for (int r = 0; groups_def[g].p && r < groups_def[g].n; r++)
            if (groups_def[g].p[r].v == v && groups_def[g].p[r].fmt != UI_HEAD) {
                p = &groups_def[g].p[r];
                group = groups_def[g].name;
                help = groups_def[g].help ? groups_def[g].help[r] : 0;
                break;
            }
    const struct ui_block *pages[2] = {&mixer_page, &geq_block};
    for (int g = 0; g < 2 && !p; g++)
        for (int r = 0; r < pages[g]->n; r++)
            if (pages[g]->params[r].v == v) { p = &pages[g]->params[r]; group = pages[g]->name; break; }
    d_raw("s,"); d_raw(skeys[j].key);
    d_raw(","); d_num(skeys[j].lo); d_raw(","); d_num(skeys[j].hi);
    if (!p) return;
    d_raw(","); d_num(p->step); d_raw(","); d_num((float)p->fmt);
    d_raw(","); d_text(group); d_raw(","); d_text(p->name); d_raw(","); d_text(help); d_raw(",");
#ifdef OPENSTOMP_CUSTOM_HOME
    if (v == &s_style_row) {                                /* by the saved value, not the list's order */
        for (int id = 0; id < UI_CSTYLE_COUNT; id++) {
            if (id) d_raw(";");
            for (int r = 0; r < UI_CSTYLE_COUNT; r++) if (style_rows[r] == id) d_text(lab_ui_style(r));
        }
        return;
    }
#endif
    d_labels(p, p->min, p->max);
}

typedef const struct ui_param *(*d_rows_fn)(int t, uint8_t *n);
static const struct { uint8_t kind, types; d_rows_fn rows; } d_types[] = {
    {1, OD_TYPES, od_rows}, {4, 3, eq_rows}, {5, MOD_N, mod_rows}, {6, DLY_N, dly_rows}, {7, REV_N, rev_rows},
};
static void d_row(const struct ui_param *p)
{
    const char *k = d_key(p->v);
    if (!k) return;                                         /* (a view: the EQ's Preset row) */
    d_raw(","); d_raw(k); d_raw(":"); d_text(p->name);
    d_raw(":"); d_num(p->min); d_raw(":"); d_num(p->max); d_raw(":"); d_num(p->step);
    d_raw(":"); d_num((float)p->fmt); d_raw(":");
    if (p->v != &amp_model && p->v != &cab_ir) d_labels(p, p->min, p->max);   /* (slots: the pedal's lists) */
}
static void d_type(int kind, int t, const char *name, const struct ui_param *r, int n)
{
    d_raw("t,"); d_num((float)kind); d_raw(","); d_num((float)t); d_raw(","); d_text(name);
    for (int i = 0; i < n; i++) d_row(&r[i]);
}

static void d_presets(int set, const char *const *names, const float (*v)[EQ_K], int n, int knobs)
{
    d_raw("e,"); d_num((float)set);
    for (int i = 1; i < n; i++) {                           /* ([0]: Custom) */
        d_raw(","); d_text(names[i]); d_raw(":");
        for (int k = 0; k < knobs; k++) { if (k) d_raw(";"); d_num(v[i][k]); }
    }
}

/* Item i into desc_item; 0: there is none. */
static int desc_make(unsigned i)
{
    desc_o = desc_item; *desc_o = 0;
    if (i < NSKEYS) { d_setting(i); return 1; }
    i -= NSKEYS;
    for (unsigned k = 0; k < sizeof d_types / sizeof d_types[0]; k++) {
        if (i < d_types[k].types) {
            uint8_t n;
            const struct ui_param *r = d_types[k].rows((int)i, &n);
            /* (the first row is the Type: its label names this type) */
            d_type(d_types[k].kind, (int)i, r[0].label ? r[0].label((int)i) : "", r + 1, n - 1);
            return 1;
        }
        i -= d_types[k].types;
    }
    switch (i) {
    case 0: d_type(0, 0, "Noise Gate", gate_params, (int)NROWS(gate_params)); return 1;
    case 1: d_type(2, 0, UI_AMP, amp_params, (int)NROWS(amp_params)); return 1;
    case 2: d_type(3, 0, UI_CAB, cab_params, (int)NROWS(cab_params)); return 1;
    case 3: d_presets(0, eqp_par_n, eqp_par, NEQP(eqp_par_n), EQ_K); return 1;
    case 4: d_presets(1, eqp_g6_n, eqp_g6, NEQP(eqp_g6_n), 7); return 1;
    case 5: d_presets(2, eqp_g10_n, eqp_g10, NEQP(eqp_g10_n), 11); return 1;
    case 6: d_presets(3, eqp_geq_n, eqp_geq, NEQP(eqp_geq_n), EQ_K); return 1;
    case 7: d_raw("l,chain,"); for (int b = 0; b < NINST; b++) { if (DSP_KIND(b) == DSP_NONE) continue; if (b) d_raw(";"); d_text(chain_name[b]); } return 1;
#ifdef OPENSTOMP_CUSTOM_HOME
    case 8: d_raw("l,scenes,"); for (int s = 0; s <= SCN_NAMES; s++) { if (s) d_raw(";"); d_text(lab_scn(s)); } return 1;
#endif
    default: return 0;
    }
}

static uint32_t desc_fnv(uint32_t h)
{
    for (const char *q = desc_item; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    return h;
}

static void desc_usb(const char *arg)
{
    static uint32_t n, sum;
    if (!n) {
        uint32_t h = 2166136261u;
        while (desc_make(n)) {
            h = (desc_fnv(h) ^ ' ') * 16777619u;
            n++;
        }
        sum = h;
    }
    while (*arg == ' ') arg++;
    char b[96], *o = put(b, "desc ");
    if (word(arg, "sums")) {
        o = put(o, "sums=");
        for (uint32_t k = 0; k < n; k++) {
            desc_make(k);
            o = fmt_hex(o, desc_fnv(2166136261u));
            if (o > b + sizeof b - 12) { out_write(b); o = b; *o = 0; }
        }
        out_write(b);
        return;
    }
    if (*arg < '0' || *arg > '9') {
        o = put(o, "n="); o = fmt_u(o, n); o = put(o, " sum="); fmt_u(o, sum);
        out_write(b);
        return;
    }
    uint32_t from, to = n, len = 0, j;
    arg = parse_u(arg, &from);
    while (*arg == ' ') arg++;
    if (*arg >= '0' && *arg <= '9') parse_u(arg, &to);
    if (to > n) to = n;
    if (from > to) from = to;
    for (j = from; j < to && len < DESC_PIECE; j++) { desc_make(j); len += (uint32_t)(desc_o - desc_item) + 1u; }
    o = put(o, "i="); o = fmt_u(o, from); o = put(o, " next="); fmt_u(o, j);
    out_write(b);
    for (uint32_t k = from; k < j; k++) { desc_make(k); out_write(" "); out_write(desc_item); }
}
