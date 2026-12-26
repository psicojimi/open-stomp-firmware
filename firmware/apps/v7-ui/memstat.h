/* How full the pedal's memories are: Settings > Info and Reset > Memory, and "mem" for the Managers (one item a type,
 * "name,unit,total,segment:n;segment:n", unit B bytes / n places; the last segment is what's free). Included by main.c.
 * A new type or segment shows in the Managers by itself. */

extern const uint32_t __sdcode_start[], __sdcode_end[], __sdcode_load[];   /* (in words, as crash.h has them) */
extern char __modcode_start[], __bss_end[], __ocram_end[],
   
    __sdram_start[], __sdram_end[], __tuner_start[], __tuner_end[], __res_end[], __looper_start[], __looper_end[];

#define MEM_TYPES 10
#define MEM_SEGS  7
struct mem_info {
    const char *name;
    uint8_t count, n;                                    /* count: places, not bytes */
    uint32_t total;
    const char *seg[MEM_SEGS];
    uint32_t v[MEM_SEGS];
};

static void mem_seg(struct mem_info *m, const char *name, uint32_t v)
{
    if (m->n < MEM_SEGS) { m->seg[m->n] = name; m->v[m->n++] = v; }
}

static void mem_read_type(int t, struct mem_info *m)
{
    uint32_t presets = 0, nam = 0, ir = 0;
    for (int i = 0; i < PRESET_COUNT; i++) presets += preset_used[i] != 0;
    for (int i = 0; i < SLOT_COUNT; i++) { nam += nam_slots[i].used != 0; ir += ir_slots[i].used != 0; }
    uint32_t fx = (uint32_t)fxstore_used();
    uint32_t code = fxmods_code_size(), code_used = code - fxmods_code_free(), ram_used = FXMODS_RAM_SIZE - fxmods_ram_free();
    m->n = 0; m->count = 0; m->total = 0;
    switch (t) {
    case 0:
        m->name = "Storage"; m->total = 16u << 20;
        mem_seg(m, "Firmware", (uint32_t)((uint32_t)__sdcode_load + (uint32_t)(__sdcode_end - __sdcode_start) * 4u) + ((uint32_t)__res_end - 0x600C0000u));
        mem_seg(m, "NAM models", nam * slot_capacity(SLOT_KIND_NAM));
        mem_seg(m, "Cab IRs", ir * slot_capacity(SLOT_KIND_IR));
        mem_seg(m, "Presets", presets * 0x1000u);
        mem_seg(m, "Effects", fx * FXSTORE_PLACE);
        break;
    case 1:
        m->name = "Program memory"; m->total = (uint32_t)__modcode_start + code;
        mem_seg(m, "Firmware", (uint32_t)__modcode_start);
        mem_seg(m, "Effects", code_used);
        break;
    case 2:
        m->name = "Effects RAM"; m->total = FXMODS_RAM_SIZE;
        mem_seg(m, "Effects", ram_used);
        break;
    case 3:
        m->name = "SDRAM"; m->total = 32u << 20;
        mem_seg(m, "Screen", 1u << 20);
        mem_seg(m, "Code and tables", (uint32_t)((__sdcode_end - __sdcode_start) * 4 + (__sdram_end - __sdram_start) + (__tuner_end - __tuner_start)));
        mem_seg(m, "Effects", FXMODS_RAM_SIZE);
        mem_seg(m, "Looper", (uint32_t)(__looper_end - __looper_start));
        break;
    case 4:
        m->name = "Fast memory"; m->total = 0x40000u;
        mem_seg(m, "Firmware", (uint32_t)__bss_end - 0x20000000u);
        break;
    case 5:
        m->name = "Buffer memory"; m->total = 0x40000u;
        mem_seg(m, "Firmware", (uint32_t)__ocram_end - 0x20200000u);
        break;
    case 6: m->name = "Presets"; m->count = 1; m->total = PRESET_COUNT; mem_seg(m, "Saved", presets); break;
    case 7: m->name = "NAM slots"; m->count = 1; m->total = SLOT_COUNT; mem_seg(m, "Used", nam); break;
    case 8: m->name = "IR slots"; m->count = 1; m->total = SLOT_COUNT; mem_seg(m, "Used", ir); break;
    default: m->name = "Effect slots"; m->count = 1; m->total = FXSTORE_PLACES; mem_seg(m, "Installed", fx); break;
    }
    uint32_t used = 0;
    for (int i = 0; i < m->n; i++) used += m->v[i];
    mem_seg(m, t == 0 ? "Free or reserved" : t == 4 ? "Stack and free" : "Free", used < m->total ? m->total - used : 0u);
}

static char *mem_fmt(char *o, const struct mem_info *m, uint32_t v)
{
    if (m->count) return fmt_u(o, v);
    if (v >= (10u << 20)) return put(fmt_u(o, (v + (1u << 19)) >> 20), " MB");
    if (v >= (1u << 20)) return put(fmt_fix(o, (int32_t)((uint64_t)v * 10u >> 20), 1), " MB");
    return put(fmt_u(o, (v + 512u) >> 10), " KB");
}

static uint8_t mem_type_shown, mem_picking;               /* (build 186: the selector: the knob turns the type) */
static int mem_line(int i, char *l, char *v)
{
    static struct mem_info m;
    *l = 0; *v = 0;
    if (i == -1) { mem_picking = !mem_picking; return UI_INFO_PICK; }   /* press: choose, and again: done */
    if (i == -4 || i == -5) { mem_type_shown = (uint8_t)((mem_type_shown + (i == -5 ? 1u : MEM_TYPES - 1u)) % MEM_TYPES); return 0; }
    if (i == -6) { mem_picking = 0; return 0; }
    if (i == 0 || i == -2) mem_read_type(mem_type_shown, &m);
    if (i < 0) return UI_INFO_END;
    if (i == 0) {                                          /* the selector's row */
        put(l, "View");
        put(put(put(v, mem_picking ? "< " : ""), m.name), mem_picking ? " >" : "");
        return UI_INFO_TEXT;
    }
    if (i == 1) {
        put(l, "Used");
        char *o = mem_fmt(v, &m, m.total - m.v[m.n - 1]);
        mem_fmt(put(o, " of "), &m, m.total);
        return UI_INFO_TEXT;
    }
    if (i == 2) {
        char *o = v;
        for (int k = 0; k < m.n - 1; k++) {
            if (k) *o++ = ',';
            o = fmt_u(o, (uint32_t)((uint64_t)m.v[k] * 1000u / (m.total ? m.total : 1u)));
        }
        return UI_INFO_BAR;
    }
    int k = i - 3;
    if (k >= m.n) return UI_INFO_END;
    put(l, m.seg[k]);
    mem_fmt(v, &m, m.v[k]);
    return UI_INFO_SEG + (k == m.n - 1 ? 6 : k);
}

static void mem_usb(void)
{
    char b[512], *o = put(b, "mem");
    for (int t = 0; t < MEM_TYPES; t++) {
        struct mem_info m;
        mem_read_type(t, &m);
        if (o > b + sizeof b - 200) { out_write(b); o = b; }
        *o++ = ' '; o = put_pct(o, m.name); *o++ = ','; *o++ = m.count ? 'n' : 'B'; *o++ = ',';
        o = fmt_u(o, m.total); *o++ = ',';
        for (int k = 0; k < m.n; k++) {
            if (k) *o++ = ';';
            o = put_pct(o, m.seg[k]); *o++ = ':'; o = fmt_u(o, m.v[k]);
        }
    }
    out_write(b);
}
