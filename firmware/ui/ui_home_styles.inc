/* Sixteen more styles (UI_CSTYLE_BOARD and later): each one's Performance Home, built from the same few pieces, and each
 * for a different use. Part of ui_home_custom.c. The rest of the screens take their look from fb_card_box, draw_tile,
 * draw_bar_pct, draw_top_bar_frame and ui_style_backdrop. Code in the SDRAM (.sdcode), no tables: .res is full.
 *
 *   BOARD      the chain as a pedalboard, two knobs of each pedal       RACK       a fader per block: its first setting
 *   METRO      the signal's path as an underground map                  PADS       the blocks as large pads
 *   TERMINAL   each block's model, as text                              BLUEPRINT  a circuit: values, and what is bypassed
 *   VINTAGE    an amp's panel: every block's knobs                      STAGE      the number and the footswitches, huge
 *   NEON       four large scenes                                        INK        type only: the easiest to read in the sun
 *   PUNK       a plaster per block, a ransom-note name                  SKATE      a creature sticker per block
 *   NOIR       a rainy neon city, a sign per block                      TAROT      a card per block
 *   POTIONS    a bottle per block                                       TAPES      a cassette per block
 *   MODULAR    a synth rack, patched
 *   VALVES     a glowing tube per block                                 BRICKS     a tower of bricks per block
 *   ARCADE     sprites on a screen, lit buttons                         VU         a studio rack of meters
 */

typedef struct { int16_t x; int8_t row; bool on; } cell_t;            /* x: its centre; row: 0 main, 1 Row A, 2 Row B */

/* The chain over w px from x: a column per block, the Split's rows side by side. Returns the columns' pitch; the fork
 * is at *xs and the merge at *xm (Split only). */
static int chain_cells(const ui_custom_home_state_t *st, int x, int w, int pmax, int fork, cell_t *c, int *xs, int *xm)
{
    int n = st->block_count < UI_CUSTOM_MAX_BLOCKS ? st->block_count : UI_CUSTOM_MAX_BLOCKS;
    int cnt[3] = {0, 0, 0}, pre = 0;
    for (int i = 0; i < n; i++) {
        int l = st->has_split && st->blocks[i].lane <= 2u ? st->blocks[i].lane : 0;
        c[i].row = (int8_t)l;
        c[i].on = st->blocks[i].active && (!l || st->split_active);
        if (!l && !(st->has_split && st->blocks[i].is_post)) pre++;
        cnt[l]++;
    }
    int par = cnt[1] > cnt[2] ? cnt[1] : cnt[2];
    if (st->has_split && !par) par = 1;
    if (!st->has_split) fork = par = 0;
    int cols = cnt[0] + par, p = (w - 2 * fork) / (cols ? cols : 1);
    if (p > pmax) p = pmax;
    int x0 = x + (w - cols * p - 2 * fork) / 2;
    *xs = x0 + pre * p;
    *xm = *xs + 2 * fork + par * p;
    int at[4] = {x0, *xs + fork, *xs + fork, *xm};         /* before the Split, A, B, after it */
    for (int i = 0; i < n; i++) {
        int k = c[i].row ? c[i].row : st->has_split && st->blocks[i].is_post ? 3 : 0;
        c[i].x = (int16_t)(at[k] + p / 2);
        at[k] += p;
    }
    return p;
}

/* The names of the chain's blocks all in one font: the small bitmap one if one of them is wider than w */
static void ids_fit(const ui_custom_home_state_t *st, int w)
{
    ids_small = false;
    for (int i = 0; i < st->block_count; i++) ids_small = ids_small || fb_measure_aa(st->blocks[i].id, &font_small) > w;
}

/* A short name, in the small font if it fits in w */
__attribute__((noinline)) static void draw_id(uint16_t *fb, int cx, int y, int h, int w, const char *id, uint16_t c)
{
    if (!ids_small && fb_measure_aa(id, &font_small) <= w) fb_draw_aa_centered(fb, cx, fb_aa_vcenter_y(y, h, &font_small), id, c, &font_small);
    else {
        int tw = fb_measure_text(id, 1), k = w + 2 < tw ? (w + 2) / 6 * 6 - 1 : tw;   /* (narrow: its first letters) */
        fb_draw_text_max(fb, cx - k / 2, y + (h - 7) / 2, id, c, 1, k);
    }
}

static void draw_disc(uint16_t *fb, int cx, int cy, int r, uint16_t c) { fb_rbox_aa(fb, cx - r, cy - r, 2 * r, 2 * r, r, c); }

/* 256 * sin of whole degrees (Bhaskara's approximation) */
static int isin(int d)
{
    d %= 360;
    if (d < 0) d += 360;
    int s = d >= 180 ? -1 : 1, x = d % 180, q = x * (180 - x);
    return s * (4 * q * 256 / (40500 - q));
}

/* A knob: 7 o'clock to 5 o'clock; ticks: marks round it */
static void draw_knob(uint16_t *fb, int cx, int cy, int r, int pct, uint16_t rim, uint16_t body, uint16_t mark, uint16_t ticks)
{
    if (r >= 10)
        for (int d = -135; d <= 135; d += 27) {
            int tx = cx + (r + 3) * isin(d) / 256, ty = cy - (r + 3) * isin(d + 90) / 256;
            fb_fill_rect(fb, tx, ty, 2, 2, d <= -135 + pct * 27 / 10 ? mark : ticks);
        }
    draw_disc(fb, cx, cy, r, rim);
    draw_disc(fb, cx, cy, r - 1 - (r >= 10), body);
    int a = -135 + pct * 27 / 10, s = isin(a), c = isin(a + 90);
    for (int k = r >= 10 ? r / 3 : 0; k < r; k++) fb_fill_rect(fb, cx + k * s / 256 - (r >= 10), cy - k * c / 256 - (r >= 10), r >= 10 ? 2 : 1, r >= 10 ? 2 : 1, mark);
}

/* A line of thickness th that goes down (or up) at 45 degrees from (x, y) */
static void draw_diag(uint16_t *fb, int x, int y, int n, int dir, int th, uint16_t c)
{
    for (int i = 0; i <= n; i++) fb_fill_rect(fb, x + i, y + dir * i - th * 3 / 4, 1, th * 3 / 2, c);
}

static void draw_glow(uint16_t *fb, int x, int y, int w, int h, uint16_t c, int a)   /* light round a box */
{
    for (int k = 1; k <= 2; k++, a /= 2) {
        fb_tint_rect(fb, x + 2, y - k, w - 4, 1, c, a);
        fb_tint_rect(fb, x + 2, y + h - 1 + k, w - 4, 1, c, a);
        fb_tint_rect(fb, x - k, y + 2, 1, h - 4, c, a);
        fb_tint_rect(fb, x + w - 1 + k, y + 2, 1, h - 4, c, a);
    }
}

/* the frame of what the knob is on */
static void draw_focus(uint16_t *fb, int x, int y, int w, int h, uint16_t c) { fb_draw_rrect(fb, x, y, w, h, 4, c, 2); }

static void put_preset_num(char *buf, const ui_custom_home_state_t *st)
{
    if (st->preset_num) c_put_pad2(buf, st->preset_num);
    else c_put(buf, "--");
}

static const char *preset_name(const ui_custom_home_state_t *st) { return st->name[0] ? st->name : "No preset"; }

/* the top bar of these Homes and of BRUTAL's, SOFT's and GLASS's */
__attribute__((noinline)) static void draw_perf_top(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int lx)
{
    char buf[16];
    draw_top_bar_frame(fb, t);
    if (st->has_menu_icon) { draw_menu_icon(fb, lx - 2, st->perf_focus == 5u, t); lx += 28; }
    c_put(c_put_u(buf, st->bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 30, &font_small), buf, t->muted, &font_small);
    draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 7, 9, st->show_dsp ? 132 : 200, st, t);
    if (st->show_dsp) draw_dsp_text(fb, 0, st->dsp_load, t, true);
    draw_top_status_right(fb, st, t, !style_is(STY_SQUARE | STY_OPEN));
}

/* The preset in a w x h box: its number, its name as large as it fits, the edited mark */
static void draw_preset(uint16_t *fb, int x, int y, int w, int h, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    char buf[8];
    const bool word = st->edited_word && st->preset_edited, wait = st->preset_pending, metro = cur_style == UI_CSTYLE_METRO;
    const int nh = h - (word ? 13 : 0);
    put_preset_num(buf, st);
    const struct lcd_font *f = nh >= 40 && !metro && fb_measure_aa(buf, &font_big) <= 60 ? &font_big : &font_title;
    int nw = fb_measure_aa(buf, f), bw = nw + 8;
    uint16_t c = wait ? t->amber : t->accent;
    if (metro) {                                           /* (the line's number, in its disc) */
        int d = nh < 40 ? nh : 40;
        bw = nw + 8 > d ? nw + 8 : d;
        fb_rbox_aa(fb, x + 2, y + (nh - d) / 2, bw, d, d / 2, c);
        c = ink_on(t);
    }
    fb_draw_aa(fb, x + 2 + (bw - nw) / 2, fb_aa_vcenter_y(y, nh, f), buf, c, f);
    if (word) fb_draw_aa_centered(fb, x + 2 + bw / 2, fb_aa_vcenter_y(y + h - 14, 12, &font_small), ui_case(st->edited_txt), t->accent, &font_small);
    x += bw + 10;
    w -= bw + 10;
    const int gr = gear_room(st);
    if (gr) draw_perf_gear_btn(fb, x + w - GEAR_BTN, y + (h - GEAR_BTN) / 2, GEAR_BTN, st->perf_focus == 4u, t);
    w -= gr;
    int size = h < 38 ? 2 : h < 50 ? 1 : 0;                /* (one line of the largest font this height holds) */
    if (cur_skins == 2 && h >= 66 && !st->name_size) {     /* (build 201: CUSTOM_COMPACT, a short name: bigger still) */
        char s[32];
        char *e = c_put(s, preset_name(st));
        const bool star = st->preset_edited && !word;
        if (star) c_put(e, "*");
        if (fb_measure_aa(s, &font_giant) <= w) {
            const int ty = fb_aa_vcenter_y(y, h, &font_giant);
            *e = '\0';
            fb_draw_aa(fb, x, ty, s, t->text, &font_giant);
            if (star) fb_draw_aa(fb, x + fb_measure_aa(s, &font_giant), ty, "*", t->accent, &font_giant);
            return;
        }
    }
    draw_name_fit(fb, x, y - (size == 1 && h < 44 ? 2 : 0), w, h, preset_name(st), st->preset_edited && !word, st->name_size > size ? st->name_size : size, t);
}

static void draw_scenes(uint16_t *fb, int x, int y, int w, int h, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    const int cw = w / 4;
    const bool pick = st->perf_focus == 3u;
    ids_small = false;
    for (int i = 0; i < 4; i++) {
        int bx = x + i * cw + 1, bw = cw - 2;
        bool act = st->active_scene == i;
        uint16_t c = act ? ink_on(t) : t->muted;
        if (cur_style == UI_CSTYLE_INK) {
            c = act ? t->text : t->muted;
            if (act) fb_fill_rect(fb, bx + 6, y + h - 4, bw - 12, 3, t->accent);
        } else if (cur_style == UI_CSTYLE_TERMINAL) {
            if (act) fb_fill_rect(fb, bx, y + 1, bw, h - 2, t->accent);
        } else
            fb_card_box(fb, bx, y, bw, h, 3, act ? t->accent : t->surface, act ? t->accent : t->border, 1);
        draw_id(fb, bx + bw / 2, y, h - (cur_style == UI_CSTYLE_INK ? 3 : 0), bw - 2, st->scene_name[i], c);
        if (act && pick) draw_focus(fb, bx, y, bw, h, t->text);
    }
    if (st->perf_focus == 2u) draw_focus(fb, x - 1, y - 2, w + 2, h + 4, t->accent);
}

static void draw_switches(uint16_t *fb, int x, int y, int w, int h, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    char buf[20];
    const int cw = (w - 4) / 2;
    const bool two = h >= 36;
    for (int i = 0; i < 2; i++, x += cw + 4) {
        const ui_custom_fs_card_t *fs = &st->fs[i];
        fb_card_box(fb, x, y, cw, h, 4, t->surface, t->border, 1);
        int ly = two ? y + 3 : y, lh = two ? 15 : h, r = style_is(STY_SQUARE) ? 0 : 4;
        fb_rbox_aa(fb, x + 8, ly + (lh - 8) / 2, 8, 8, r, fs->led_color ? fs->led_color : t->dim);
        c_put(buf, i ? "FS2" : "FS1");
        if (two) c_put(c_put(buf + 3, "  "), fs->mode);
        int ty = fb_aa_vcenter_y(ly, lh, &font_small), tx = x + 22;
        if (!two && fb_measure_aa(buf, &font_small) + 7 + fb_measure_aa(fs->label, &font_small) > x + cw - 6 - tx)
            buf[0] = '\0';                                 /* (a long name: it says which by its side) */
        fb_draw_aa(fb, tx, ty, buf, t->muted, &font_small);
        int lx = two ? x + 8 : tx + (buf[0] ? fb_measure_aa(buf, &font_small) + 7 : 0), lw = x + cw - 6 - lx;
        const struct lcd_font *f = two && fb_measure_aa(fs->label, &font_body) <= lw ? &font_body : &font_small;
        if (fb_measure_aa(fs->label, f) <= lw || two)
            fb_draw_aa_max(fb, lx, two ? fb_aa_vcenter_y(y + 17, h - 19, f) : ty, fs->label, t->text, f, lw);
        else
            fb_draw_text_max(fb, lx, y + (h - 7) / 2, fs->label, t->text, 1, lw);
    }
}

/* The Split's wires round rows at y - d and y + d */
static void draw_fork(uint16_t *fb, int xs, int xm, int y, int d, int th, uint16_t c)
{
    fb_fill_rect(fb, xs, y - d, th, 2 * d + th, c);
    fb_fill_rect(fb, xm - th, y - d, th, 2 * d + th, c);
    fb_fill_rect(fb, xs, y - d, xm - xs, th, c);
    fb_fill_rect(fb, xs, y + d, xm - xs, th, c);
}

#define BLACK UI_RGB565(0x0C, 0x0C, 0x0E)
/* ---- CUSTOM ---- an installed effect's skin (build 194, sdk/os/osfx_abi.h), and the Amp's and the Cab's own looks */
static void draw_disc(uint16_t *fb, int cx, int cy, int r, uint16_t c);

/* which face a pedal h px high shows: compact under 60 px, else normal; the other one if that view is missing */
static int skin_view(const struct osfx_skin *s, int h)
{
    return h < 60 && (s->views & OSFX_SKIN_COMPACT) ? 1 : (s->views & OSFX_SKIN_NORMAL) ? 0 : 1;
}

/* how far in a skinned body starts, k rows under the top of its h */
static int skin_inset(int shape, int k, int w, int h)
{
    const int e = h - 1 - k;
    if (shape == 1) { const int d1 = k < e ? k : e; return d1 == 0 ? 3 : d1 == 1 ? 1 : d1 == 2 ? 1 : 0; }   /* square, corners eased */
    if (shape == 2) { const int c = w > 26 ? 7 : 4; return k < c ? c - k : e < c ? c - e : 0; }
    const int r = shape == 3 && k < e ? w / 2 : 5, d = r - (k < e ? k : e);
    if (d <= 0) return 0;
    int q = 0;
    while ((q + 1) * (q + 1) <= r * r - d * d) q++;
    return r - q;
}

static bool skin_pat(int pattern, int x, int y, int w, int h)
{
    switch (pattern) {
    case 1: return y % 10 < 4;
    case 2: return x % 6 == 2;
    case 3: return (x + y) % 12 < 5;
    case 4: return ((x / 6) ^ (y / 6)) & 1;
    case 5: return x % 7 > 1 && x % 7 < 4 && y % 7 > 1 && y % 7 < 4;
    case 6: return y < h * 45 / 100;
    case 7: return (y + (x % 12 < 6 ? x % 6 : 6 - x % 6)) % 14 < 4;
    case 8: return (x > 2 && x < w - 3 && y > 2 && y < h - 3) && (x < 5 || x > w - 6 || y < 5 || y > h - 6);
    default: return false;
    }
}

/* the emblem: its src x src rows drawn n x n, a line round it */
static void skin_art(uint16_t *fb, int x, int y, int n, const uint16_t *art, int src, uint16_t c, uint16_t line, bool round)
{
    for (int pass = round ? 0 : 1; pass < 2; pass++)
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                if (!(art[j * src / n] >> (src - 1 - i * src / n) & 1u)) continue;
                if (pass) fb_px(fb, x + i, y + j, c);
                else fb_fill_rect(fb, x + i - 1, y + j - 1, 3, 3, line);
            }
}

static void skin_name(uint16_t *fb, int cx, int y, int w, const char *id, int plate, bool on, uint16_t ink, uint16_t line,
                      const ui_custom_theme_t *t)
{
    if (plate == 1 || plate == 2) {
        const uint16_t bg = !on ? t->surface2 : plate == 1 ? UI_RGB565(0xF4, 0xEE, 0xDC) : UI_RGB565(0x10, 0x10, 0x14);
        fb_rbox_aa(fb, cx - w / 2 + 1, y, w - 2, 14, 2, bg);
        draw_id(fb, cx, y, 14, w - 3, id, !on ? t->muted : plate == 1 ? BLACK : 0xFFFF);
        return;
    }
    for (int k = 0; on && k < 4; k++) draw_id(fb, cx + (k == 0) - (k == 1), y + (k == 2) - (k == 3), 14, w - 2, id, line);
    draw_id(fb, cx, y, 14, w - 2, id, ink);
}

static void skin_foot(uint16_t *fb, int cx, int y, bool on, const ui_custom_theme_t *t)   /* LED, then the switch under it */
{
    fb_rbox_aa(fb, cx - 3, y - 20, 6, 6, 3, on ? UI_RGB565(0xFF, 0xF0, 0xE8) : UI_RGB565(0x30, 0x10, 0x10));
    if (on) fb_rbox_aa(fb, cx - 2, y - 19, 4, 4, 2, UI_RGB565(0xFF, 0x30, 0x28));
    draw_disc(fb, cx, y - 8, 7, on ? UI_RGB565(0x30, 0x30, 0x38) : t->dim);
    draw_disc(fb, cx, y - 8, 6, on ? UI_RGB565(0xE8, 0xEA, 0xF0) : t->muted);
    draw_disc(fb, cx, y - 8, 4, on ? UI_RGB565(0x80, 0x84, 0x90) : t->dim);
    draw_disc(fb, cx, y - 9, 3, on ? UI_RGB565(0xD8, 0xDC, 0xE4) : t->muted);
}

static void skin_knobs(uint16_t *fb, int x, int y, int w, const ui_custom_block_t *b, uint16_t body, uint16_t mark)
{
    const int cx = x + w / 2, r = w >= 34 ? 6 : w >= 24 ? 5 : 4, dx = w / 4 + (w < 30);
    for (int k = 0; k < 2; k++)
        if (b->params[k].valid) draw_knob(fb, cx + (k ? dx : -dx), y + 5 + r, r, b->params[k].pct, BLACK, body, mark, 0);
}

static void sk_screw(uint16_t *fb, int x, int y, bool on, const ui_custom_theme_t *t);
/* build 195: shape 4, an amp's head: black tolex, a grille in body (the pattern in it), a panel in accent */
static void draw_skin_head(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    const struct osfx_skin *s = b->skin;
    const bool low = h < 60;
    const int v = skin_view(s, h);
    const int src = v ? 12 : 16, n = low ? 12 : 16, cx = x + w / 2;
    const struct osfx_face *f = &s->face[v];
    const int ph = low ? 9 : 13, gh = n + (low ? 6 : 4), bh = gh + ph + 4;
    const int y0 = y + (h - bh - 5) / 2 + 3;
    const bool top = f->pattern == 6;                      /* TwoTone: the panel over the grille */
    const uint16_t tolex = on ? UI_RGB565(0x12, 0x12, 0x14) : t->surface, grille = on ? s->body : t->surface;
    const uint16_t accent = on ? s->accent : blend565(t->surface, s->accent, 70), edge = on ? UI_RGB565(0x70, 0x70, 0x78) : t->dim;
    fb_rbox_aa(fb, cx - w / 4, y0 - 3, w / 2, 5, 2, edge);              /* the handle */
    fb_rbox_aa(fb, cx - w / 4 + 3, y0 - 1, w / 2 - 6, 3, 1, t->surface2);
    fb_rbox_aa(fb, x - 1, y0, w + 2, bh, 4, edge);
    fb_rbox_aa(fb, x, y0 + 1, w, bh - 2, 3, tolex);
    fb_fill_rect(fb, x + 3, y0 + bh, 5, 2, edge); fb_fill_rect(fb, x + w - 8, y0 + bh, 5, 2, edge);   /* feet */
    const int gy = y0 + 2 + (top ? ph : 0), py = top ? y0 + 2 : y0 + 2 + gh;
    for (int k = 0; k < gh; k++)
        for (int i = 0; i < w - 4; i++) {
            bool lit = f->pattern == 3 ? (i + k) % 8 == 0 || (i - k + 64) % 8 == 0 : (i % 3 == 0 && k % 3 == 0);
            fb_px(fb, x + 2 + i, gy + k, lit ? blend565(grille, accent, f->pattern == 3 ? 150 : 80) : grille);
        }
    fb_fill_rect(fb, x + 2, top ? gy : gy + gh - 1, w - 4, 1, accent);  /* piping */
    fb_fill_rect(fb, x + 2, py, w - 4, ph, accent);
    const uint16_t knob = on ? UI_RGB565(0x14, 0x14, 0x16) : t->surface2;
    if (low) {
        for (int k = 0; k < (w >= 34 ? 4 : 2); k++) draw_disc(fb, x + 6 + k * (w - 17) / (w >= 34 ? 3 : 1), py + ph / 2, 2, knob);
    } else
        for (int k = 0; k < 2; k++)
            if (b->params[k].valid) draw_knob(fb, w >= 34 ? x + 10 + k * 14 : x + w / 2 - 5 + k * 10, py + ph / 2, w >= 34 ? 5 : 4, b->params[k].pct, BLACK, knob, on ? 0xFFFF : t->muted, 0);
    if (low || w >= 34)
        fb_rbox_aa(fb, x + w - 9, py + ph / 2 - 3, 6, 6, 3, on ? UI_RGB565(0xFF, 0x30, 0x28) : UI_RGB565(0x30, 0x10, 0x10));   /* pilot */
    fb_tint_rect(fb, x + 2, gy + gh / 2, w - 4, gh - gh / 2 - 1, 0, on ? 60 : 20);
    fb_tint_rect(fb, x + 3, y0 + 1, w - 6, 1, 0xFFFF, on ? 120 : 30);
    for (int k = 0; k < 4; k++) sk_screw(fb, k & 1 ? x + w - 3 : x + 2, k & 2 ? y0 + bh - 3 : y0 + 2, on, t);
    const uint16_t ec = on ? s->accent : t->dim, el = on ? BLACK : t->surface;
    skin_art(fb, cx - n / 2, gy + 2, n, v ? s->art_compact : s->art, src, ec, el, on);
    /* (no name on it: the head says what it is) */
}

/* build 195: relief over a skinned body: the lower shade, an outline, a light on top, screws, jacks */
static void skin_relief(uint16_t *fb, int x, int y, int w, int h, int shape, bool on)
{
    const int py = h - h * 2 / 5;
    for (int k = 0; k < h; k++) {
        const int in = skin_inset(shape, k, w, h);
        if (k >= py) fb_tint_rect(fb, x + in, y + k, w - 2 * in, 1, 0, on ? (k == py ? 140 : 75) : 30);
        else if (k == py - 1) fb_tint_rect(fb, x + in, y + k, w - 2 * in, 1, 0xFFFF, on ? 70 : 15);
        fb_tint_rect(fb, x + in, y + k, 1, 1, 0, on ? 130 : 0);
        fb_tint_rect(fb, x + w - 1 - in, y + k, 1, 1, 0, on ? 150 : 0);
        fb_tint_rect(fb, x + in + 1, y + k, 1, 1, 0xFFFF, on ? 55 : 0);          /* the bevel */
        fb_tint_rect(fb, x + w - 2 - in, y + k, 1, 1, 0, on ? 60 : 0);
    }
    const int a = skin_inset(shape, 1, w, h), z = skin_inset(shape, h - 1, w, h);
    fb_tint_rect(fb, x + a + 1, y + 1, w - 2 * a - 2, 1, 0xFFFF, on ? 140 : 30);
    fb_tint_rect(fb, x + z, y + h - 2, w - 2 * z, 2, 0, on ? 120 : 40);
}

static void sk_screw(uint16_t *fb, int x, int y, bool on, const ui_custom_theme_t *t)
{
    draw_disc(fb, x, y, 2, on ? UI_RGB565(0x40, 0x40, 0x48) : t->dim);
    fb_px(fb, x - 1, y - 1, on ? 0xFFFF : t->muted); fb_px(fb, x, y, on ? UI_RGB565(0xC8, 0xCC, 0xD4) : t->surface);
}

static void skin_jacks(uint16_t *fb, int x, int y, int w, bool on, const ui_custom_theme_t *t)
{
    for (int s = 0; s < 2; s++) {
        const int jx = s ? x + w : x - 2;
        fb_fill_rect(fb, jx, y - 3, 2, 7, on ? UI_RGB565(0xA8, 0xAC, 0xB8) : t->dim);
        fb_fill_rect(fb, jx, y - 1, 2, 1, on ? 0xFFFF : t->muted);
    }
}

static void draw_skin_pedal(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    const struct osfx_skin *s = b->skin;
    if (s->face[skin_view(s, h)].shape == 4) { draw_skin_head(fb, x - 1, y, w + 2, h, b, on, t); return; }
    const bool low = h < 60;                               /* the compact view: the rows of a Split */
    const int v = skin_view(s, h);
    const struct osfx_face *f = &s->face[v];
    const uint16_t body = on ? s->body : t->surface, accent = on ? s->accent : blend565(t->surface, s->accent, 70);
    const uint16_t ink = on ? ink_over(body) : t->muted, line = ink == 0xFFFF ? BLACK : 0xFFFF;
    for (int k = 0; k < h; k++) {
        const int in = skin_inset(f->shape, k, w, h);
        for (int i = in; i < w - in; i++) fb_px(fb, x + i, y + k, skin_pat(f->pattern, i, k, w, h) ? accent : body);
        if (!on) { fb_px(fb, x + in, y + k, t->dim); fb_px(fb, x + w - 1 - in, y + k, t->dim); }
    }
    if (!on) {
        const int a = skin_inset(f->shape, 0, w, h), z = skin_inset(f->shape, h - 1, w, h);
        fb_fill_rect(fb, x + a, y, w - 2 * a, 1, t->dim);
        fb_fill_rect(fb, x + z, y + h - 1, w - 2 * z, 1, t->dim);
    }
    skin_relief(fb, x, y, w, h, f->shape, on);
    if (!low && w >= 33) {
        skin_jacks(fb, x, y + h / 2 - 8, w, on, t);
        const int top_in = f->shape == 3 ? 0 : 5;
        if (top_in) { sk_screw(fb, x + 4, y + h - 5, on, t); sk_screw(fb, x + w - 5, y + h - 5, on, t); }
    }
    const uint16_t *art = v ? s->art_compact : s->art;
    const int src = v ? 12 : 16, cx = x + w / 2;
    bool drawn = false;
    for (int k = 0; k < src; k++) drawn = drawn || art[k];
    const uint16_t ec = on ? s->accent : t->dim, el = on ? ink_over(s->accent) : t->surface;
    int ny, top, n;
    if (low) {
        n = h >= 40 && drawn ? 12 : 0;
        top = y + 4;
        ny = n ? y + 18 : y + (h - 9 - 14) / 2;
        fb_rbox_aa(fb, cx - 3, y + h - 9, 6, 6, 3, on ? UI_RGB565(0xFF, 0xF0, 0xE8) : UI_RGB565(0x30, 0x10, 0x10));
        if (on) fb_rbox_aa(fb, cx - 2, y + h - 8, 4, 4, 2, UI_RGB565(0xFF, 0x30, 0x28));
    } else {
        const uint16_t cap = f->cap == 1 ? UI_RGB565(0xF0, 0xE4, 0xC4) : f->cap == 2 ? UI_RGB565(0xC8, 0xCC, 0xD4) :
                             f->cap == 3 ? s->accent : UI_RGB565(0x20, 0x20, 0x24);
        const int r = w >= 34 ? 6 : w >= 24 ? 5 : 4, kb = y + 5 + 2 * r;
        skin_knobs(fb, x, y + (f->shape == 3) * 3, w, b, on ? cap : t->surface2, on ? ink_over(cap) : t->muted);
        ny = y + h - 36;
        const int room = ny - kb - 3;
        n = !drawn ? 0 : room >= 17 && w >= 19 ? 16 : room >= 12 ? 12 : 0;
        top = kb + 2 + (room - n) / 2 + (f->shape == 3) * 2;
        if (!n) ny = kb + (y + h - 22 - kb - 14) / 2;
        skin_foot(fb, cx, y + h, on, t);
    }
    if (n) skin_art(fb, cx - n / 2, top, n, art, src, ec, el, on);
    skin_name(fb, cx, ny, w, b->id, f->plate, on, ink, line, t);
}

/* ---- build 204: colour art on the pedals (struct osfx_art: the factory's below, an installed effect's its own) ---- */
#include "ui_art.inc"
UI_CUSTOM_COLD const struct osfx_art *ui_custom_factory_art(uint32_t k)
{
    return k < sizeof ui_factory_art / sizeof ui_factory_art[0] ? &ui_factory_art[k] : 0;
}

/* art's palette as drawn: off, grey and dim */
UI_CUSTOM_FN static void art_pal(uint16_t *p, const struct osfx_art *a, bool on)
{
    for (int i = 0; i < 16; i++) {
        uint16_t c = a->pal[i];
        if (!on) {
            const int g = 6 + ((c >> 11) * 2 + (c >> 5 & 63) + (c & 31) * 2) / 4 * 2 / 5;
            c = (uint16_t)((g / 2 << 11) | (g << 5) | (g / 2 + 2));
        }
        p[i] = c;
    }
}
/* a sw x sh picture centred on cx, index 0 see-through, inside x0..x1 */
UI_CUSTOM_FN static void art_sprite(uint16_t *fb, int cx, int y, int sw, int sh, const uint8_t *px, const uint16_t *pal, int x0, int x1)
{
    for (int j = 0; j < sh; j++)
        for (int i = 0; i < sw; i++) {
            const int k = j * sw + i, c = k & 1 ? px[k / 2] & 15 : px[k / 2] >> 4, x = cx - sw / 2 + i;
            if (c && x >= x0 && x < x1) fb_px(fb, x, y + j, pal[c]);
        }
}
/* the background's row r, w px wide from x (narrower than 40: its middle; wider: its edges repeated) */
UI_CUSTOM_FN static void art_row(uint16_t *fb, int x, int y, int from, int to, int w, int r, const struct osfx_art *a, const uint16_t *pal)
{
    if ((unsigned)y >= UI_CUSTOM_H) return;
    const uint8_t *src = a->bg + (r < 84 ? r : 83) * 20;
    uint16_t *row = fb + y * UI_CUSTOM_W;
    const int off = (40 - w) / 2;
    if (x + from < 0) from = -x;
    if (x + to > UI_CUSTOM_W) to = UI_CUSTOM_W - x;
    for (int i = from; i < to; i++) {
        int u = off + i;
        u = u < 0 ? 0 : u > 39 ? 39 : u;
        row[x + i] = pal[u & 1 ? src[u / 2] & 15 : src[u / 2] >> 4];
    }
}

UI_CUSTOM_FN static void art_head(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool on,
                                  const ui_custom_theme_t *t, const struct osfx_art *a)
{
    const bool low = h < 60, small = w < 32 || h < 50;
    const int cx = x + w / 2, ph = low ? 9 : 13, gh = small ? 18 : 27, bh = gh + ph + 4;
    const int y0 = y + (h - bh - 5) / 2 + 3, gy = y0 + 2, py = gy + gh;
    const uint16_t tolex = on ? UI_RGB565(0x12, 0x12, 0x14) : t->surface, edge = on ? UI_RGB565(0x70, 0x70, 0x78) : t->dim;
    const uint16_t accent = on ? b->skin->accent : blend565(t->surface, b->skin->accent, 70);
    const uint16_t knob = on ? UI_RGB565(0x14, 0x14, 0x16) : t->surface2;
    uint16_t pal[16];
    art_pal(pal, a, on);
    fb_rbox_aa(fb, cx - w / 4, y0 - 3, w / 2, 5, 2, edge);
    fb_rbox_aa(fb, cx - w / 4 + 3, y0 - 1, w / 2 - 6, 3, 1, t->surface2);
    fb_rbox_aa(fb, x - 1, y0, w + 2, bh, 4, edge);
    fb_rbox_aa(fb, x, y0 + 1, w, bh - 2, 3, tolex);
    fb_fill_rect(fb, x + 3, y0 + bh, 5, 2, edge); fb_fill_rect(fb, x + w - 8, y0 + bh, 5, 2, edge);
    for (int j = 0; j < gh; j++) art_row(fb, x, gy + j, 2, w - 2, w, 10 + j, a, pal);
    art_sprite(fb, cx, gy + 1, small ? 16 : 32, small ? 16 : 25, small ? a->mini : a->pic, pal, x + 2, x + w - 2);
    fb_fill_rect(fb, x + 2, py - 1, w - 4, 1, BLACK);
    fb_fill_rect(fb, x + 2, py, w - 4, ph, accent);
    if (low) {
        for (int k = 0; k < (w >= 34 ? 4 : 2); k++) draw_disc(fb, x + 6 + k * (w - 17) / (w >= 34 ? 3 : 1), py + ph / 2, 2, knob);
    } else
        for (int k = 0; k < 2; k++)
            if (b->params[k].valid) draw_knob(fb, w >= 34 ? x + 10 + k * 14 : x + w / 2 - 5 + k * 10, py + ph / 2, w >= 34 ? 5 : 4, b->params[k].pct, BLACK, knob, on ? 0xFFFF : t->muted, 0);
    if (low || w >= 34)
        fb_rbox_aa(fb, x + w - 9, py + ph / 2 - 3, 6, 6, 3, on ? UI_RGB565(0xFF, 0x30, 0x28) : UI_RGB565(0x30, 0x10, 0x10));
    for (int k = 0; k < 4; k++) sk_screw(fb, k & 1 ? x + w - 3 : x + 2, k & 2 ? y0 + bh - 3 : y0 + 2, on, t);
}

/* today's pedal (shape, knobs, plate, LED, switch) with the art printed on it; b->skin: an installed effect's, or 0 */
UI_CUSTOM_FN static void art_pedal(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool on,
                                   const ui_custom_theme_t *t, const struct osfx_art *a)
{
    const struct osfx_skin *s = b->art_at ? b->skin : 0;
    const struct osfx_face *f = s ? &s->face[skin_view(s, h)] : 0;
    if (f && f->shape == 4) { art_head(fb, x - 1, y, w + 2, h, b, on, t, a); return; }
    const bool low = h < 60, small = w < 30 || h < 50;
    const bool gold = !s && (b->icon == UI_CICON_NAM || b->icon == UI_CICON_CAB);
    const int shape = f ? f->shape : 0, cx = x + w / 2;
    const uint16_t plate = on ? UI_RGB565(0xF0, 0xC0, 0x40) : t->surface2;
    uint16_t pal[16];
    art_pal(pal, a, on);
    for (int k = 0; k < h; k++) {
        const int in = skin_inset(shape, k, w, h);
        art_row(fb, x, y + k, in, w - in, w, k, a, pal);
    }
    skin_relief(fb, x, y, w, h, shape, on);
    int prev = skin_inset(shape, 0, w, h);                 /* the outline */
    const uint16_t line = on ? BLACK : t->dim;
    for (int k = 0; k < h; k++) {
        const int in = skin_inset(shape, k, w, h), lo = in < prev ? in : prev, n = (in > prev ? in - prev : prev - in) + 1;
        fb_fill_rect(fb, x + lo, y + k, n, 1, line);
        fb_fill_rect(fb, x + w - lo - n, y + k, n, 1, line);
        prev = in;
    }
    const int top_in = skin_inset(shape, 0, w, h), end_in = skin_inset(shape, h - 1, w, h);
    fb_fill_rect(fb, x + top_in, y, w - 2 * top_in, 1, line);
    fb_fill_rect(fb, x + end_in, y + h - 1, w - 2 * end_in, 1, line);
    int ny, top;
    if (!low) {
        const int r = w >= 34 ? 6 : w >= 24 ? 5 : 4;
        const bool knobs = s || b->icon != UI_CICON_CAB;
        ny = y + h - 39;
        if (gold && b->icon == UI_CICON_NAM) {
            fb_fill_rect(fb, x + 2, y + 2, w - 4, 2 * r + 7, BLACK);
            fb_fill_rect(fb, x + 3, y + 3, w - 6, 2 * r + 5, plate);
        }
        const uint16_t cap = !on ? t->surface2 : !s ? (b->icon == UI_CICON_EQ ? UI_RGB565(0xF0, 0xE4, 0xC4) : UI_RGB565(0x20, 0x20, 0x28)) :
                             f->cap == 1 ? UI_RGB565(0xF0, 0xE4, 0xC4) : f->cap == 2 ? UI_RGB565(0xC8, 0xCC, 0xD4) :
                             f->cap == 3 ? s->accent : UI_RGB565(0x20, 0x20, 0x24);
        if (knobs) skin_knobs(fb, x, y + (shape == 3) * 3, w, b, cap, on ? ink_over(cap) : t->muted);
        top = knobs ? y + 7 + 2 * r : y + 4;
    } else {
        ny = y + h - 24;
        top = y + 1;
    }
    const int room = ny - top - 1;
    if (!small && room >= 25) art_sprite(fb, cx, top + (room - 25) / 2, 32, 25, a->pic, pal, x + 1, x + w - 1);
    else art_sprite(fb, cx, top + (room - 16) / 2, 16, 16, a->mini, pal, x + 1, x + w - 1);
    if (s) {
        const uint16_t ink = on ? 0xFFFF : t->muted;
        skin_name(fb, cx, ny, w, b->id, f->plate, on, ink, BLACK, t);
    } else {
        fb_rbox_aa(fb, x + 2, ny, w - 4, 14, 2, gold ? plate : BLACK);
        draw_id(fb, cx, ny, 14, w - 3, b->id, !on ? t->muted : gold ? BLACK : 0xFFFF);
    }
    if (!low) {
        if (w >= 33) {
            skin_jacks(fb, x, y + h / 2 - 8, w, on, t);
            sk_screw(fb, x + 4, y + h - 5, on, t); sk_screw(fb, x + w - 5, y + h - 5, on, t);
        }
        skin_foot(fb, cx, y + h, on, t);
    } else {
        fb_rbox_aa(fb, cx - 3, y + h - 9, 6, 6, 3, on ? UI_RGB565(0xFF, 0xF0, 0xE8) : UI_RGB565(0x30, 0x10, 0x10));
        if (on) fb_rbox_aa(fb, cx - 2, y + h - 8, 4, 4, 2, UI_RGB565(0xFF, 0x30, 0x28));
    }
}

/* ---- BOARD ---- */
static void draw_pedal(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    uint16_t body = on ? b->color : t->surface, ink = on ? ink_over(body) : t->muted;
    const struct osfx_skin *sk = cur_skins ? b->skin : 0;   /* (BOARD itself: plain pedals) */
    if (!sk || sk->face[skin_view(sk, h)].shape != 4) fb_tint_rect(fb, x + 2, y + h, w - 2, 2, 0, 120);
    if (cur_skins && (!sk || b->art_at) && b->icon != UI_CICON_SPL) {   /* build 204: colour art */
        const struct osfx_art *a = sk ? ui_custom_art(b->art_at) : &ui_factory_art[b->icon - (b->icon > UI_CICON_SPL)];
        if (a) { art_pedal(fb, x, y, w, h, b, on, t, a); return; }
    }
    if (sk) { draw_skin_pedal(fb, x, y, w, h, b, on, t); return; }
    if (on) fb_rbox_aa(fb, x, y, w, h, 4, body);
    else fb_rframe_aa(fb, x, y, w, h, 4, 1, t->dim, body);
    fb_tint_rect(fb, x + 3, y + 1, w - 6, 1, 0xFFFF, on ? 110 : 30);
    int py = y + h - h * 2 / 5;                             /* (the plate under the foot) */
    fb_tint_rect(fb, x + 2, py, w - 4, y + h - 2 - py, 0, on ? 60 : 30);
    int cx = x + w / 2, ly = y;
    if (h >= 60) {
        int r = w >= 34 ? 6 : w >= 24 ? 5 : 4, dx = w / 4 + (w < 30);
        for (int k = 0; k < 2; k++)
            if (b->params[k].valid)
                draw_knob(fb, cx + (k ? dx : -dx), y + 5 + r, r, b->params[k].pct, on ? 0 : t->dim, on ? UI_RGB565(0x20, 0x20, 0x24) : t->surface2,
                          on ? 0xFFFF : t->muted, 0);
        ly = y + 5 + 2 * r;
        draw_disc(fb, cx, y + h - 10, 6, on ? UI_RGB565(0x50, 0x50, 0x58) : t->dim);
        draw_disc(fb, cx, y + h - 10, 5, UI_RGB565(0xC8, 0xCC, 0xD4));
        fb_rbox_aa(fb, cx - 3, py - 1, 6, 6, 3, on ? UI_RGB565(0xFF, 0xF0, 0xE8) : UI_RGB565(0x30, 0x10, 0x10));
        if (on) fb_rbox_aa(fb, cx - 2, py, 4, 4, 2, UI_RGB565(0xFF, 0x30, 0x28));
    } else {
        fb_rbox_aa(fb, cx - 3, y + h - 9, 6, 6, 3, on ? UI_RGB565(0xFF, 0xF0, 0xE8) : UI_RGB565(0x30, 0x10, 0x10));
        if (on) fb_rbox_aa(fb, cx - 2, y + h - 8, 4, 4, 2, UI_RGB565(0xFF, 0x30, 0x28));
        py = y + h - 9;
    }
    draw_id(fb, cx, ly, py - ly, w - 2, b->id, ink);
}

static void home_board(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int ch = cur_skins != 2 ? 42 : st->has_split ? 46 : 72; /* (CUSTOM_COMPACT: the pedals leave room for the preset) */
    fb_card_box(fb, 6, y, 308, ch, 4, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 12, y + 2, 296, ch - 4, st, t);
    y += ch + 4;
    const int h = end - y, my = y + h / 2;
    fb_rbox_aa(fb, 6, y, 308, h, 5, t->surface2);          /* the board: its rails, its edge */
    for (int k = 0; k < 4; k++) fb_fill_rect(fb, 12, y + 8 + k * (h - 20) / 3, 296, 4, t->bg);
    int p = chain_cells(st, 12, 296, 48, 8, c, &xs, &xm), pw = p - (p > 30 ? 4 : 3);
    ids_fit(st, pw - 2);
    uint16_t cable = t->is_light ? t->muted : t->dim;
    if (st->has_split) {
        fb_fill_rect(fb, 6, my - 1, xs - 6, 3, cable);
        fb_fill_rect(fb, xm, my - 1, 314 - xm, 3, cable);
        draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 3, cable);
    } else
        fb_fill_rect(fb, 6, my - 1, 308, 3, cable);
    for (int i = 0; i < st->block_count; i++) {
        int ph = c[i].row ? h / 2 - (cur_skins == 2 ? 5 : 7) : h - 14 > 84 ? 84 : h - 14, cy = c[i].row == 1 ? y + h / 4 + 1 : c[i].row ? y + h * 3 / 4 - 1 : my;
        if (cur_skins == 2 && ph > 58) ph = 58;              /* (CUSTOM_COMPACT: under 60 px, the compact view) */
        draw_pedal(fb, c[i].x - pw / 2, cy - ph / 2, pw, ph, &st->blocks[i], c[i].on, t);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 6, y, 308, h, t->accent);
}

/* ---- METRO ---- */
static void home_metro(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    draw_preset(fb, 8, y, 304, 44, st, t);
    if (st->perf_focus == 1u) draw_focus(fb, 4, y - 1, 312, 46, t->accent);
    y += 48;
    const int h = end - y, my = y + h / 2, d = 20;
    fb_card_box(fb, 6, y, 308, h, 4, t->surface, t->border, 1);
    int p = chain_cells(st, 22, 276, 46, d + 4, c, &xs, &xm);
    ids_fit(st, st->has_split ? p - 2 : 2 * p - 2);
    const uint16_t la = t->accent, lb = t->amber, off = t->border;
    if (st->has_split) {
        fb_fill_rect(fb, 16, my - 3, xs + 2 - 16, 6, la);
        fb_fill_rect(fb, xm - 2, my - 3, 304 - xm + 2, 6, la);
        for (int l = 1; l >= -1; l -= 2) {                 /* B under A */
            uint16_t lc = !st->split_active ? off : l > 0 ? lb : la;
            draw_diag(fb, xs, my, d, l, 6, lc);
            draw_diag(fb, xm - d, my + l * d, d, -l, 6, lc);
            fb_fill_rect(fb, xs + d, my + l * d - 3, xm - xs - 2 * d + 1, 6, lc);
        }
        if (!st->split_active) fb_fill_rect(fb, xs, my - 3, xm - xs, 6, la);
        draw_disc(fb, xs, my, 6, t->text); draw_disc(fb, xs, my, 3, t->surface);
        draw_disc(fb, xm, my, 6, t->text); draw_disc(fb, xm, my, 3, t->surface);
    } else
        fb_fill_rect(fb, 16, my - 3, 288, 6, la);
    fb_rbox_aa(fb, 13, my - 8, 5, 16, 2, la);              /* the ends of the line */
    fb_rbox_aa(fb, 302, my - 8, 5, 16, 2, la);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        int x = c[i].x, sy = my + (c[i].row == 1 ? -d : c[i].row ? d : 0), r = p >= 30 ? 10 : 7;
        if (c[i].on) { draw_disc(fb, x, sy, r, t->text); draw_disc(fb, x, sy, r - 2, b->color); }
        else { draw_disc(fb, x, sy, 5, t->muted); draw_disc(fb, x, sy, 3, t->surface); }   /* (it doesn't stop here) */
        bool up = c[i].row == 1 || (!st->has_split && (i & 1));
        int lw = st->has_split ? p : 2 * p, tw = fb_measure_aa(b->name, &font_small);
        const char *s = !st->has_split && tw <= lw - 4 ? b->name : b->id;
        int tx = x, hw = fb_measure_aa(s, &font_small) / 2;
        if (tx - hw < 10) tx = 10 + hw;
        if (tx + hw > 310) tx = 310 - hw;
        draw_id(fb, tx, up ? sy - r - 16 : sy + r + 2, 14, lw - 2, s, c[i].on ? t->text : t->muted);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 6, y, 308, h, t->accent);
}

/* ---- TERMINAL ---- */
static void home_terminal(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    char buf[40];
    char *o = c_put(buf, st->preset_pending ? "> LOADING " : "> PRESET ");
    put_preset_num(o, st);
    fb_draw_text(fb, 8, y + 2, buf, st->preset_pending ? t->amber : t->accent, 1);
    if (st->preset_edited) {
        const char *e = st->edited_word ? st->edited_txt : "*";
        fb_draw_text(fb, 312 - fb_measure_text(e, 1), y + 2, e, t->amber, 1);
    }
    const char *nm = preset_name(st);
    const int gr = gear_room(st), room = 286 - gr;
    int sc = st->name_size != 2u && fb_measure_text(nm, 3) <= room ? 3 : 2, nw = fb_measure_text(nm, sc);
    int ny = y + 13 + (sc == 2 ? 4 : 0);
    if (sc == 2 && nw > room + 4) {                        /* (build 187: two lines, a broken word with "-") */
        char a1[32], a2[32];
        wrap_hyphen(nm, (room - 10) / 12, (room - 10) / 12, a1, a2);
        ny = y + 8;
        fb_draw_text_max(fb, 8, ny, a1, t->text, 2, room);
        ny += 18;
        fb_draw_text_max(fb, 8, ny, a2, t->text, 2, room);
        nw = fb_measure_text(a2, 2);
    } else
        fb_draw_text_max(fb, 8, ny, nm, t->text, sc, room + (gr ? 0 : 4));
    if (nw > room) nw = room;
    fb_fill_rect(fb, 8 + nw + sc * 2, ny, 5 * sc, 7 * sc, t->accent);
    if (gr) draw_perf_gear_btn(fb, 312 - GEAR_BTN, y + 9, GEAR_BTN, st->perf_focus == 4u, t);
    if (st->perf_focus == 1u) draw_focus(fb, 3, y - 2, 314, 41, t->accent);
    y += 41;
    fb_hline(fb, 6, y, 308, t->border);
    const int n = st->block_count, cols = n > 6 ? 2 : 1, rows = (n + cols - 1) / cols, cw = 304 / cols;
    int rh = rows ? (end - y - 2) / rows : 0;
    if (rh > 20) rh = 20;
    for (int i = 0; i < n; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        int x = 8 + i / rows * cw, ry = y + 2 + i % rows * rh, ty = fb_aa_vcenter_y(ry, rh, &font_small);
        bool lane = st->has_split && b->lane, on = b->active && (!lane || st->split_active);
        if (on) fb_fill_rect(fb, x, ry + rh / 2 - 4, 8, 8, b->color);
        else fb_draw_rrect(fb, x, ry + rh / 2 - 4, 8, 8, 0, t->dim, 1);
        int tx = x + 13;
        if (st->has_split) {                               /* (its row) */
            if (lane) fb_draw_text(fb, tx, ry + (rh - 7) / 2, b->lane == 1u ? "A" : "B", b->lane == 1u ? t->accent : t->amber, 1);
            tx += 9;
        }
        fb_draw_aa(fb, tx, ty, b->id, on ? b->color : t->muted, &font_small);
        tx += 32;
        int xe = x + cw - 6;
        if (cols == 1)
            for (int k = 1; k >= 0; k--) {                 /* (room for two settings) */
                if (!b->params[k].valid) continue;
                c_put(c_put(c_put(buf, b->params[k].label), " "), b->params[k].value);
                int w = fb_measure_aa(buf, &font_small);
                if (xe - w < tx + 70) break;
                fb_draw_aa(fb, xe - w, ty, buf, on ? t->muted : t->dim, &font_small);
                xe -= w + 12;
            }
        const char *m = b->model[0] ? b->model : b->name;
        if (fb_measure_aa(m, &font_small) <= xe - tx) fb_draw_aa(fb, tx, ty, m, on ? t->text : t->muted, &font_small);
        else fb_draw_text_max(fb, tx, ry + (rh - 7) / 2, m, on ? t->text : t->muted, 1, xe - tx);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y, 314, end - y, t->accent);
}

/* a grid of n cells over (6, y) 308 x h, in signal order */
typedef struct { int16_t x, y, w, h; } box_t;
static box_t grid_box(int i, int n, int y, int h)
{
    const int cols = n > 6 ? 4 : n > 4 ? 3 : n > 2 ? 2 : n ? n : 1, rows = n ? (n + cols - 1) / cols : 1, g = 3;
    const int w = (308 - (cols - 1) * g) / cols, rh = (h - (rows - 1) * g) / rows;
    return (box_t){(int16_t)(6 + i % cols * (w + g)), (int16_t)(y + i / cols * (rh + g)), (int16_t)w, (int16_t)rh};
}

/* (its row of the Split: the letter, or 0) */
static const char *lane_of(const ui_custom_home_state_t *st, const ui_custom_block_t *b) { return !st->has_split || !b->lane ? 0 : b->lane == 1u ? "A" : "B"; }
static bool is_on_now(const ui_custom_home_state_t *st, const ui_custom_block_t *b) { return b->active && (!lane_of(st, b) || st->split_active); }

/* ---- VINTAGE ---- the preset on the grille cloth; one amp panel: a section per block, with all its knobs */
static void home_vintage(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const int nh = 40, n = st->block_count;
    for (int yy = y; yy < y + nh; yy++)
        for (int x = 6; x < 314; x++) if (((x + yy) & 3) == 0 || ((x - yy) & 7) == 0) fb_px(fb, x, yy, t->border);
    fb_card_box(fb, 14, y + 2, 292, nh - 4, 4, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 22, y + 3, 276, nh - 6, st, t);
    y += nh + 3;
    const uint16_t rim = t->is_light ? t->text : 0, body = t->is_light ? t->muted : UI_RGB565(0x34, 0x2E, 0x2A), mark = t->is_light ? 0xFFFF : t->text;
    for (int i = 0; i < n; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const box_t c = grid_box(i, n, y, end - y);
        const bool on = is_on_now(st, b);
        fb_fill_rect(fb, c.x, c.y, c.w, c.h, t->surface2);
        fb_draw_rrect(fb, c.x, c.y, c.w, c.h, 3, blend565(t->surface2, t->accent, on ? 150 : 60), 1);
        draw_disc(fb, c.x + 8, c.y + 8, 4, on ? b->color : t->dim);        /* the jewel lamp */
        if (on) fb_fill_rect(fb, c.x + 6, c.y + 6, 2, 2, 0xFFFF);
        const char *s = fb_measure_aa(b->name, &font_small) <= c.w - 26 ? b->name : b->id;
        fb_draw_aa(fb, c.x + 15, fb_aa_vcenter_y(c.y + 1, 14, &font_small), s, on ? t->text : t->muted, &font_small);
        if (lane_of(st, b)) fb_draw_text(fb, c.x + c.w - 9, c.y + 4, lane_of(st, b), t->accent, 1);
        int np = 0;
        while (np < 3 && b->params[np].valid) np++;
        if (!np) continue;
        const bool lab = c.h >= 42;                        /* (their names, with room) */
        int r = (c.h - 14 - (lab ? 10 : 2)) / 2 - 3, pw = (c.w - 4) / 3;
        if (r > (pw - 6) / 2) r = (pw - 6) / 2;
        if (r > 17) r = 17;
        const int cy = c.y + 14 + (c.h - 14 - (lab ? 10 : 0)) / 2;
        for (int k = 0; k < np; k++) {
            const ui_custom_param_t *q = &b->params[k];
            const int cx = c.x + c.w / 2 + (2 * k - np + 1) * pw / 2;
            draw_knob(fb, cx, cy, r, q->pct, rim, body, on ? mark : t->is_light ? t->surface2 : t->muted, t->dim);
            if (!lab) continue;
            char l[8];
            int m = 0, mx = (pw - 3) / 6 < 7 ? (pw - 3) / 6 : 7;
            while (q->label[m] && m < mx) { l[m] = q->label[m]; m++; }
            l[m] = '\0';
            fb_draw_text_centered(fb, cx, c.y + c.h - 9, l, t->muted, 1);
        }
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 3, 314, end - y + 6, t->accent);
}

/* ---- NEON ---- */
static void home_neon(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int ch = st->has_split ? 46 : 34, sh = st->show_scenes ? 64 : 0, nh = end - y - ch - sh - 4;
    /* the sun behind the name, sliced towards the horizon */
    const int r = nh - 4 > 78 ? 78 : nh - 4, sx = 244, hy = y + nh - 2;
    for (int i = 0; i < r; i++) {
        int yy = hy - 1 - i, q = 0;
        while ((q + 1) * (q + 1) + i * i <= r * r) q++;
        if (i < r / 2 && i % 6 < 2 + (i < r / 4)) continue;
        fb_tint_rect(fb, sx - q, yy, 2 * q, 1, blend565(t->accent, t->amber, i * 255 / r), t->is_light ? 60 : 84);
    }
    fb_hline(fb, 0, hy, UI_CUSTOM_W, t->accent);
    fb_tint_rect(fb, 0, hy + 1, UI_CUSTOM_W, 1, t->accent, 90);
    fb_tint_rect(fb, 0, hy - 1, UI_CUSTOM_W, 1, t->accent, 90);
    draw_preset(fb, 10, y, 300, nh - 4, st, t);
    if (st->perf_focus == 1u) draw_focus(fb, 4, y - 1, 312, nh - 1, t->accent);
    y += nh + 4;
    /* the tubes */
    const int my = y + (end - sh - y) / 2, d = 11;
    int p = chain_cells(st, 8, 304, 46, 8, c, &xs, &xm), pw = p - (p > 30 ? 6 : 4);
    ids_fit(st, pw - 2);
    uint16_t wire = blend565(t->bg, t->accent, 150);
    if (st->block_count) {
        if (!st->has_split) fb_hline(fb, 8, my, 304, wire);
        else { fb_hline(fb, 8, my, xs - 8, wire); fb_hline(fb, xm, my, 312 - xm, wire); draw_fork(fb, xs, xm, my, d, 1, wire); }
    }
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        int h = c[i].row ? 19 : 26, x = c[i].x - pw / 2, by = my + (c[i].row == 1 ? -d : c[i].row ? d : 0) - h / 2;
        fb_fill_rect(fb, x, by, pw, h, c[i].on ? blend565(t->bg, b->color, 50) : t->bg);
        fb_draw_rrect(fb, x, by, pw, h, 3, c[i].on ? b->color : t->dim, 1);
        if (c[i].on) draw_glow(fb, x, by, pw, h, b->color, 110);
        draw_id(fb, c[i].x, by, h, pw - 2, b->id, c[i].on ? t->text : t->muted);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, my - ch / 2, 314, ch, t->accent);
    if (st->show_scenes) {
        const int top = end - sh + 3;
        for (int i = 0; i < 4; i++) {
            int x = 8 + (i & 1) * 154, sy = top + (i >> 1) * 31;
            bool act = st->active_scene == i;
            const char *s = st->scene_name[i];
            const struct lcd_font *f = fb_measure_aa(s, &font_title) <= 134 && act ? &font_title : &font_body;
            fb_card_box(fb, x, sy, 150, 27, 4, act ? t->accent : t->surface, act ? t->accent : t->border, 1);
            fb_draw_aa_centered(fb, x + 75, fb_aa_vcenter_y(sy, 27, f), s, act ? ink_on(t) : t->muted, f);
            if (act && st->perf_focus == 3u) draw_focus(fb, x, sy, 150, 27, t->text);
        }
        if (st->perf_focus == 2u) draw_focus(fb, 5, top - 3, 310, 64, t->text);
    }
}

/* ---- INK ---- */
static void home_ink(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int ch = st->has_split ? 50 : 32, nh = end - y - ch;
    draw_preset(fb, 6, y, 306, nh - 4, st, t);
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 1, 316, nh - 2, t->accent);
    y += nh;
    fb_fill_rect(fb, 8, y - 2, 304, 2, t->text);
    fb_hline(fb, 8, end - 1, 304, t->border);
    int p = chain_cells(st, 8, 304, 50, 7, c, &xs, &xm);
    const int my = y + ch / 2 - 1;
    ids_fit(st, p - 2);
    bool body = !st->has_split;                            /* (one size for all of them) */
    for (int i = 0; i < st->block_count; i++) body = body && fb_measure_aa(st->blocks[i].id, &font_body) <= p - 4;
    if (st->has_split)
        for (int k = 0; k < 2; k++) fb_vline(fb, k ? xm - 3 : xs + 2, y + 5, ch - 12, t->muted);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        int cy = my + (c[i].row == 1 ? -11 : c[i].row ? 11 : 0), w = fb_measure_aa(b->id, body ? &font_body : &font_small);
        if (body) fb_draw_aa_centered(fb, c[i].x, fb_aa_vcenter_y(cy - 11, 20, &font_body), b->id, c[i].on ? t->text : t->muted, &font_body);
        else { draw_id(fb, c[i].x, cy - 9, 16, p - 2, b->id, c[i].on ? t->text : t->muted); if (ids_small) w = fb_measure_text(b->id, 1); }
        if (c[i].on) fb_fill_rect(fb, c[i].x - w / 2, cy + (body ? 9 : 6), w, 3, b->color);
        else fb_fill_rect(fb, c[i].x - w / 2 - 2, cy - 1, w + 4, 1, t->muted);   /* (off: struck out) */
    }
    if (st->perf_focus == 6u) draw_focus(fb, 2, y + 1, 316, ch - 2, t->accent);
}

/* ---- RACK ---- */
static void home_rack(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    /* a unit with a display; another with a channel per block */
    fb_card_box(fb, 2, y, 316, 46, 2, t->surface, t->border, 1);
    fb_rframe_aa(fb, 14, y + 3, 292, 40, 3, 1, st->perf_focus == 1u ? t->accent : t->border, t->bg);
    draw_preset(fb, 18, y + 4, 282, 38, st, t);
    if (st->perf_focus == 1u) draw_focus(fb, 14, y + 3, 292, 40, t->accent);
    y += 48;
    const int h = end - y;
    fb_card_box(fb, 2, y, 316, h, 2, t->surface, t->border, 1);
    const int n = st->block_count, p = n > 6 ? 292 / n : 46;
    ids_fit(st, p - 2);
    const int x0 = 160 - n * p / 2, top = y + (st->has_split ? 26 : 22), bot = end - 15;
    for (int i = 0; i < n; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const ui_custom_param_t *q = &b->params[0];
        bool lane = st->has_split && b->lane, on = b->active && (!lane || st->split_active);
        int cx = x0 + i * p + p / 2;
        if (lane) {                                        /* (its row: a line over its channel) */
            uint16_t lc = !st->split_active ? t->dim : b->lane == 1u ? t->accent : t->amber;
            fb_fill_rect(fb, cx - p / 2 + 1, y + 4, p - 1, 2, lc);
            fb_draw_text(fb, cx - p / 2 + 4 + (p > 36 ? 4 : 0), top + 15, b->lane == 1u ? "A" : "B", lc, 1);
        }
        draw_id(fb, cx, top - 18, 12, p - 2, b->id, on ? t->text : t->muted);
        if (i) fb_vline(fb, cx - p / 2, top - 2, bot - top + 12, t->surface2);
        int kx = cx + 3;
        fb_rbox_aa(fb, cx - p / 2 + 4 + (p > 36 ? 4 : 0), top + 1, 5, 9, 1, on ? b->color : t->surface2);   /* lit: on */
        if (p < 26) kx = cx + 4;
        fb_fill_rect(fb, kx - 1, top, 3, bot - top, t->bg);
        for (int k = 0; k <= 4; k++) fb_fill_rect(fb, kx + 4, top + k * (bot - top - 1) / 4, 3, 1, t->dim);
        if (!q->valid) continue;
        int ky = bot - 4 - (bot - top - 8) * q->pct / 100;
        fb_fill_rect(fb, kx - 1, ky, 3, bot - ky, on ? b->color : t->dim);
        fb_rbox_aa(fb, kx - 6, ky - 4, 13, 8, 2, on ? t->text : t->muted);
        fb_hline(fb, kx - 5, ky, 11, t->surface);
        char lb[8];
        int m = 0, mx = (p - 1) / 6 < 7 ? (p - 1) / 6 : 7;
        while (q->label[m] && m < mx) { lb[m] = q->label[m]; m++; }
        lb[m] = '\0';
        fb_draw_text_centered(fb, cx, bot + 4, lb, on ? t->muted : t->dim, 1);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 2, y, 316, h, t->accent);
}

/* ---- PADS ---- */
static void home_pads(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    fb_card_box(fb, 6, y, 308, 40, 5, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 12, y + 1, 296, 38, st, t);
    y += 44;
    const int n = st->block_count, cols = n > 8 ? 4 : n > 4 ? (n + 1) / 2 : n ? n : 1, rows = n > 8 ? 3 : n > 4 ? 2 : 1;
    const int g = 4, w = (308 - (cols - 1) * g) / cols, h = (end - y - (rows - 1) * g) / rows;
    for (int i = 0; i < n; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        int x = 6 + i % cols * (w + g), py = y + i / cols * (h + g);
        bool lane = st->has_split && b->lane, on = b->active && (!lane || st->split_active);
        uint16_t f = on ? b->color : t->surface, ink = on ? ink_over(f) : t->muted;
        if (on) {
            fb_rbox_aa(fb, x, py, w, h, 6, f);
            fb_tint_rect(fb, x + 5, py + 1, w - 10, 2, 0xFFFF, 90);
        } else
            fb_rframe_aa(fb, x, py, w, h, 6, 1, t->dim, f);
        const char *s = fb_measure_aa(b->name, &font_body) <= w - (lane ? 24 : 8) ? b->name : b->id;
        bool sub = h >= 38 && b->model[0];
        fb_draw_aa_centered(fb, x + w / 2, fb_aa_vcenter_y(py, sub ? h - 12 - (h > 60 ? 8 : 0) : h, &font_body), s, ink, &font_body);
        if (sub) {
            int mw = fb_measure_aa(b->model, &font_small), my = h > 60 ? py + h / 2 + 4 : py + h - 19;
            if (mw <= w - 6) fb_draw_aa_centered(fb, x + w / 2, fb_aa_vcenter_y(my, 14, &font_small), b->model, ink, &font_small);
            else {
                int tw = fb_measure_text(b->model, 1), k = (w - 5) / 6 * 6 - 1;
                fb_draw_text_max(fb, x + (w - (tw < k ? tw : k)) / 2, my + 4, b->model, ink, 1, w - 5);
            }
        }
        if (lane) fb_draw_text(fb, x + 5, py + 5, b->lane == 1u ? "A" : "B", ink, 1);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 3, 314, end - y + 6, t->accent);
}

/* ---- BLUEPRINT ---- */
static void home_blueprint(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    char buf[24];
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    /* the title block */
    fb_card_box(fb, 6, y, 308, 42, 0, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 10, y + 2, 298, 38, st, t);
    y += 44;
    const int my = y + (end - y) / 2, d = 21;
    int p = chain_cells(st, 24, 272, 44, 9, c, &xs, &xm), bw = p - 5, bh = 24;
    if (bw > 30) bw = 30;
    ids_fit(st, bw - 2);
    const uint16_t wire = t->text;
    draw_disc(fb, 12, my, 5, wire); draw_disc(fb, 12, my, 3, t->bg);      /* the jacks */
    draw_disc(fb, 308, my, 5, wire); draw_disc(fb, 308, my, 3, t->bg);
    fb_draw_text(fb, 7, my + 9, "IN", t->muted, 1);
    fb_draw_text(fb, 297, my + 9, "OUT", t->muted, 1);
    if (st->has_split) {
        fb_hline(fb, 17, my, xs - 17, wire);
        fb_hline(fb, xm, my, 303 - xm, wire);
        draw_fork(fb, xs, xm, my, d, 1, st->split_active ? wire : t->dim);
        draw_disc(fb, xs, my, 3, wire); draw_disc(fb, xm, my, 3, wire);
    } else
        fb_hline(fb, 17, my, 286, wire);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const int h = c[i].row ? 20 : bh, x = c[i].x - bw / 2, cy = my + (c[i].row == 1 ? -d : c[i].row ? d : 0), by = cy - h / 2;
        fb_fill_rect(fb, x, by, bw, h, t->bg);
        if (c[i].on) fb_draw_rrect(fb, x, by, bw, h, 0, b->color, 1);
        else {
            draw_dashed_rect(fb, x, by, bw, h, t->dim);
            int uy = by - 4;                               /* (the signal goes round it) */
            uint16_t lc = c[i].row && !st->split_active ? t->dim : wire;
            fb_vline(fb, x - 2, uy, cy - uy, lc);
            fb_vline(fb, x + bw + 1, uy, cy - uy, lc);
            fb_hline(fb, x - 2, uy, bw + 4, lc);
            fb_hline(fb, x - 1, cy, 1, t->bg);
            fb_hline(fb, x + bw, cy, 1, t->bg);
        }
        draw_id(fb, c[i].x, by, h, bw, b->id, c[i].on ? t->text : t->muted);
        if (st->has_split || !b->params[0].valid) continue;
        /* a note: its first setting */
        bool up = i & 1;
        int nx = c[i].x, ly = up ? by - 18 : by + h, ny = up ? by - 30 : by + h + 14;
        if (!c[i].on && up) { fb_vline(fb, nx, ly + 1, 12, t->dim); }
        else fb_vline(fb, nx, up ? ly + 1 : ly, up ? 17 : 11, t->dim);
        const ui_custom_param_t *q = &b->params[0];
        c_put(buf, q->label);
        fb_draw_text_centered(fb, nx, up ? ny - 9 : ny, buf, t->muted, 1);
        fb_draw_text_centered(fb, nx, up ? ny : ny + 9, q->value, c[i].on ? t->text : t->muted, 1);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y, 314, end - y, t->accent);
}

/* ---- STAGE ---- */
static void draw_seg7(uint16_t *fb, int x, int y, int w, int h, int th, int d, uint16_t on, uint16_t off)
{
    static const uint8_t UI_CUSTOM_RO seg[11] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40};
    const int m = (h - th) / 2, v = m - 2;                 /* a b c d e f g: clockwise from the top, then the middle */
    const int16_t r[7][4] = {{(int16_t)(x + 2), (int16_t)y, (int16_t)(w - 4), (int16_t)th},
        {(int16_t)(x + w - th), (int16_t)(y + 2), (int16_t)th, (int16_t)(v + 2)}, {(int16_t)(x + w - th), (int16_t)(y + m + 2), (int16_t)th, (int16_t)(v + 2)},
        {(int16_t)(x + 2), (int16_t)(y + h - th), (int16_t)(w - 4), (int16_t)th}, {(int16_t)x, (int16_t)(y + m + 2), (int16_t)th, (int16_t)(v + 2)},
        {(int16_t)x, (int16_t)(y + 2), (int16_t)th, (int16_t)(v + 2)}, {(int16_t)(x + 2), (int16_t)(y + m), (int16_t)(w - 4), (int16_t)th}};
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 7; i++)
            if (((seg[d] >> i) & 1) == pass) fb_rbox_aa(fb, r[i][0], r[i][1], r[i][2], r[i][3], th / 2, pass ? on : off);
}

static void home_stage(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    char buf[8];
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int fh = st->show_bar ? 60 : 0, sh = st->show_scenes ? 28 : 0, ch = 20;
    const int nh = end - y - ch - 4 - (fh ? fh + 4 : 0) - (sh ? sh + 4 : 0);
    put_preset_num(buf, st);
    const int nd = c_strlen(buf), dh = nh - 10 > 64 ? 64 : nh - 10, dw = nd > 2 ? 28 : 36;
    uint16_t nc = st->preset_pending ? t->amber : t->accent;
    for (int i = 0; i < nd; i++)
        draw_seg7(fb, 10 + i * (dw + 7), y + (nh - dh) / 2, dw, dh, 8, buf[i] == '-' ? 10 : buf[i] - '0', nc, blend565(t->bg, nc, 28));
    int nx = 10 + nd * (dw + 7) + 6;
    const bool word = st->edited_word && st->preset_edited;
    if (word) fb_draw_aa(fb, nx, fb_aa_vcenter_y(y + nh - 14, 12, &font_small), ui_case(st->edited_txt), t->accent, &font_small);
    const int gr = gear_room(st);
    if (gr) draw_perf_gear_btn(fb, 312 - GEAR_BTN, y + (nh - GEAR_BTN) / 2, GEAR_BTN, st->perf_focus == 4u, t);
    draw_name_fit(fb, nx, y, 312 - nx - gr, nh - (word ? 14 : 0), preset_name(st), st->preset_edited && !word, st->name_size, t);
    if (st->perf_focus == 1u) draw_focus(fb, 3, y, 314, nh, t->accent);
    y += nh + 2;

    int p = chain_cells(st, 6, 308, 60, 3, c, &xs, &xm);   /* what is on, in a line */
    ids_fit(st, p - 4);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        int h = c[i].row ? 9 : ch - 1, by = y + (c[i].row == 2 ? 10 : 0), x = c[i].x - p / 2 + 1;
        if (c[i].on) fb_rbox_aa(fb, x, by, p - 2, h, 2, b->color);
        else fb_rframe_aa(fb, x, by, p - 2, h, 2, 1, t->dim, t->bg);
        uint16_t ink = c[i].on ? ink_over(b->color) : t->muted;
        if (c[i].row) fb_draw_text_centered(fb, c[i].x, by + 1, b->id, ink, 1);
        else draw_id(fb, c[i].x, by, h, p - 4, b->id, ink);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 3, 314, ch + 5, t->accent);
    y += ch + 4;
    if (sh) { draw_scenes(fb, 6, y, 308, sh, st, t); y += sh + 4; }
    if (fh)
        for (int i = 0; i < 2; i++) {                      /* each footswitch: its light's colour, its job */
            const ui_custom_fs_card_t *fs = &st->fs[i];
            uint16_t f = fs->led_color ? fs->led_color : t->dim, ink = ink_over(f);
            int x = 6 + i * 156, w = 152, cut = 0;
            fb_rbox_aa(fb, x, y, w, fh, 5, f);
            c_put(c_put(buf, i ? "FS2" : "FS1"), "");
            fb_draw_aa(fb, x + 9, fb_aa_vcenter_y(y + 3, 14, &font_small), buf, ink, &font_small);
            fb_draw_aa(fb, x + w - 9 - fb_measure_aa(fs->mode, &font_small), fb_aa_vcenter_y(y + 3, 14, &font_small), fs->mode, ink, &font_small);
            char l[sizeof(fs->label)];
            c_put(l, fs->label);
            const struct lcd_font *lf = name_fit(l, 2, w - 16, fh - 18, &cut);
            if (cut && lf->height * 27 / 16 > fh - 16) { lf = &font_body; cut = 0; }
            int pitch = lf->height * 27 / 32, ty = fb_aa_vcenter_y(y + 17, fh - 20 - (cut ? pitch : 0), lf);
            if (cut) { l[cut] = '\0'; fb_draw_aa_max(fb, x + 9, ty, l, ink, lf, w - 16); ty += pitch; }
            fb_draw_aa_max(fb, x + 9, ty, cut ? l + cut + 1 : l, ink, lf, w - 16);
        }
}

/* ---- PUNK, SKATE, VALVES, BRICKS ---- like BOARD: a thing per block, big, in signal order; off: unmistakably */
#define PAPER UI_RGB565(0xEC, 0xE8, 0xDA)

/* the preset in a box across the top (PUNK's and others' own colours: in t) */
static void chain_things(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end);

/* ---- shared by the styles of build 190 ---- */
#define C565(r, g, b) UI_RGB565(r, g, b)
#define SILVER C565(0xC8, 0xCC, 0xD4)
#define PINK C565(0xFF, 0x2E, 0x88)
#define ACID C565(0xE8, 0xF4, 0x20)

static int isqrt_i(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }
static int pct_of(const ui_custom_block_t *b, int k) { return b->params[k].valid ? b->params[k].pct : 50; }

static void tint_disc(uint16_t *fb, int cx, int cy, int r, uint16_t c, int a)
{
    for (int y = -r; y <= r; y++) { const int k = isqrt_i(r * r - y * y); fb_tint_rect(fb, cx - k, cy + y, 2 * k + 1, 1, c, a); }
}

/* a triangle n rows high from its tip at (cx, y): down (dir 1) or up */
static void draw_tri(uint16_t *fb, int cx, int y, int half, int n, int dir, uint16_t c)
{
    for (int k = 0; k < n; k++) fb_fill_rect(fb, cx - k * half / n, y + dir * k, 2 * (k * half / n) + 1, 1, c);
}

/* type with a thick line round it */
static void draw_outlined(uint16_t *fb, int x, int y, const char *s, const struct lcd_font *f, uint16_t c, uint16_t line)
{
    for (int dy = -2; dy <= 2; dy += 2)
        for (int dx = -2; dx <= 2; dx += 2)
            if (dx || dy) fb_draw_aa(fb, x + dx, y + dy + (dy > 0), s, line, f);
    fb_draw_aa(fb, x, y, s, c, f);
}

static void top_name(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int r)
{
    fb_card_box(fb, 6, y, 308, 42, r, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 12, y + 2, 296, 38, st, t);
}

/* a sticker: the white die cut, the black line, the colour */
static void sticker(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    fb_rbox_aa(fb, x, y, w, h, r, 0xFFFF);
    fb_rbox_aa(fb, x + 2, y + 2, w - 4, h - 4, r - 2, BLACK);
    fb_rbox_aa(fb, x + 4, y + 4, w - 8, h - 8, r - 4, c);
}

static void eye(uint16_t *fb, int x, int y, int r, const ui_custom_param_t *q, bool on)
{
    draw_disc(fb, x, y, r, BLACK);
    draw_disc(fb, x, y, r - 1, on ? 0xFFFF : 0x630C);
    if (!on) {
        for (int k = 2 - r; k <= r - 2; k++) {
            fb_fill_rect(fb, x + k, y + k, 2, 2, BLACK);
            fb_fill_rect(fb, x + k, y - k, 2, 2, BLACK);
        }
        return;
    }
    const int a = -135 + (q->valid ? q->pct : 50) * 27 / 10, d = r / 2;
    draw_disc(fb, x + d * isin(a) / 256, y - d * isin(a + 90) / 256, r / 2 > 2 ? r / 2 : 2, BLACK);
}

/* ---- PUNK ---- a flyer on tartan: the name cut out of magazines, safety pins, a studded belt; a plaster per block,
 * its two badges the first two settings; off: scrawled out. */
static void draw_wire(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t c)      /* 2 px thick */
{
    const int dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = ax > ay ? ax : ay;
    for (int k = 0; k <= n; k++) fb_fill_rect(fb, x0 + dx * k / (n ? n : 1), y0 + dy * k / (n ? n : 1), 2, 2, c);
}

/* a safety pin across a corner: its coil at (x, y), two wires open from it, its clasp at (x + dx, y + dy) */
static void draw_pin(uint16_t *fb, int x, int y, int dx, int dy)
{
    for (int k = 1; k >= 0; k--) {
        const uint16_t c = k ? BLACK : SILVER;
        const int px = x + k * 2, py = y + k * 2;
        fb_draw_rrect(fb, px - 5, py - 5, 11, 11, 5, c, 2);
        draw_wire(fb, px + 1, py - 5, px + dx, py + dy - 2, c);
        draw_wire(fb, px + 2, py + 4, px + dx * 2 / 3, py + 3 + dy / 3, c);
        draw_wire(fb, px + dx * 2 / 3, py + 3 + dy / 3, px + dx, py + dy + 2, c);
        fb_rbox_aa(fb, px + dx - 4, py + dy - 5, 10, 11, 5, c);
    }
}

static void draw_stud(uint16_t *fb, int cx, int cy)                /* a pyramid stud */
{
    for (int k = -4; k <= 4; k++) {
        const int h = 4 - (k < 0 ? -k : k);
        fb_fill_rect(fb, cx + k, cy - h, 1, h + 1, k < 0 ? 0xFFFF : SILVER);
        fb_fill_rect(fb, cx + k, cy + 1, 1, h, k < 0 ? C565(0x80, 0x84, 0x90) : C565(0x50, 0x54, 0x60));
    }
}

/* the preset as a ransom note: a cutting per letter. False: it doesn't fit in one line */
static bool draw_ransom(uint16_t *fb, int y, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    char num[8], ch[2] = {0, 0};
    const char *s = preset_name(st);
    const struct lcd_font *f = &font_title;
    const int gr = gear_room(st);
    put_preset_num(num, st);
    const int nw = fb_measure_aa(num, f) + 10;
    int w = nw + 6, n = 0;
    for (; s[n]; n++) {
        ch[0] = s[n];
        const int cw = fb_measure_aa(ch, f) + 4;
        w += s[n] == ' ' ? 6 : (cw < 13 ? 13 : cw) + 1;
    }
    if (st->preset_edited) w += 14;
    if (w > 298 - gr || (st->edited_word && st->preset_edited)) return false;
    int x = 8 + (298 - gr - w) / 2;
    fb_fill_rect(fb, x + 2, y + 6, nw, 34, BLACK);
    fb_fill_rect(fb, x, y + 4, nw, 34, st->preset_pending ? t->amber : C565(0xE0, 0x10, 0x30));
    fb_draw_aa(fb, x + 5, fb_aa_vcenter_y(y + 4, 34, f), num, 0xFFFF, f);
    x += nw + 6;
    for (int i = 0; i < n; i++) {
        if (s[i] == ' ') { x += 6; continue; }
        ch[0] = s[i];
        int gw = fb_measure_aa(ch, f), cw = gw + 4 < 13 ? 13 : gw + 4;
        const int kind = (i * 3 + (uint8_t)s[i]) % 4, dy = (i * 5 + 1) % 5 - 2;
        const uint16_t bg = kind == 0 ? 0xFFFF : kind == 1 ? BLACK : kind == 2 ? ACID : PAPER;
        fb_fill_rect(fb, x + 2, y + 8 + dy, cw, 30, BLACK);
        fb_fill_rect(fb, x, y + 6 + dy, cw, 30, bg);
        if (kind == 1) fb_draw_rrect(fb, x, y + 6 + dy, cw, 30, 0, 0xFFFF, 1);
        fb_draw_aa(fb, x + (cw - gw) / 2, fb_aa_vcenter_y(y + 6 + dy, 30, f), ch, kind == 1 ? 0xFFFF : BLACK, f);
        x += cw + 1;
    }
    if (st->preset_edited) draw_outlined(fb, x + 3, y + 4, "*", f, t->amber, BLACK);
    if (gr) draw_perf_gear_btn(fb, 310 - GEAR_BTN, y + (42 - GEAR_BTN) / 2, GEAR_BTN, st->perf_focus == 4u, t);
    return true;
}

/* a plaster standing up: a w x h strip with round ends, leaning `lean` px */
static void draw_strip(uint16_t *fb, int cx, int y, int w, int h, int lean, int grow, uint16_t c)
{
    const int W = w + 2 * grow, H = h + 2 * grow, r = W / 2;
    for (int k = 0; k < H; k++) {
        const int e = k < H - 1 - k ? k : H - 1 - k, d = r - e;
        const int in = e < r ? r - isqrt_i(r * r - d * d) : 0;
        fb_fill_rect(fb, cx - W / 2 + in + lean * (k - H / 2) / H, y - grow + k, W - 2 * in, 1, c);
    }
}

static void draw_plaster(uint16_t *fb, int i, int cx, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    const int lean = h >= 70 ? -15 + (i % 3) : 0;      /* (stuck on askew) */
    const uint16_t col = on ? b->color : C565(0x86, 0x7C, 0x74), dark = blend565(col, 0, 90);
    draw_strip(fb, cx + 2, y + 2, w, h, lean, 1, BLACK);
    draw_strip(fb, cx, y, w, h, lean, 2, BLACK);
    draw_strip(fb, cx, y, w, h, lean, 0, col);
    const int ph = h >= 70 ? 26 : h >= 40 ? 20 : 15, py = y + (h - ph) / 2;
    for (int e = 0; e < 2; e++) {                          /* the ends: air holes, a badge */
        const int ey = e ? py + ph + 1 : y + 3, eh = py - y - 4, sx = cx + lean * (ey + eh / 2 - y - h / 2) / h;
        if (eh < 8) continue;
        for (int yy = ey + 2 + (w < 24) * 2; yy < ey + eh - 2; yy += 5)
            for (int xx = sx - w / 2 + 5; xx < sx + w / 2 - 4; xx += 5)
                fb_fill_rect(fb, xx + ((yy / 5) & 1) * 2, yy, 2, 2, dark);
        if (!e && eh >= 20 && w >= 22 && b->params[e].valid) {   /* (one badge: the holes must show) */
            int r = w >= 34 ? 11 : w / 2 - 4;
            if (r > eh / 2 - 2) r = eh / 2 - 2;
            const int my = ey + eh / 2, a = -135 + b->params[e].pct * 27 / 10;
            draw_disc(fb, sx + 1, my + 1, r, BLACK);
            draw_disc(fb, sx, my, r, SILVER);
            draw_disc(fb, sx, my, r - 2, on ? BLACK : t->dim);
            for (int k = 0; k < r - 2; k++) fb_fill_rect(fb, sx + k * isin(a) / 256 - 1, my - k * isin(a + 90) / 256 - 1, 2, 2, on ? ACID : SILVER);
        }
    }
    const int gw = w - 4;                                  /* the gauze: the strip goes on round it */
    fb_rbox_aa(fb, cx - gw / 2 - 1, py - 1, gw + 2, ph + 2, 4, dark);
    fb_rbox_aa(fb, cx - gw / 2, py, gw, ph, 3, on ? PAPER : C565(0x50, 0x4A, 0x46));
    for (int yy = py + 2; yy < py + ph - 2; yy += 3)       /* (its weave) */
        for (int xx = cx - gw / 2 + 2 + (yy & 1); xx < cx + gw / 2 - 2; xx += 3) fb_px(fb, xx, yy, on ? C565(0xC0, 0xB8, 0xA8) : C565(0x68, 0x60, 0x5C));
    draw_id(fb, cx, py, ph, w - 4, b->id, on ? BLACK : 0xC618);
    if (!on) {                                             /* crossed out with a marker */
        const int top = py - (h >= 70 ? 20 : 4), n = h >= 70 ? ph + 40 : ph + 8;
        for (int k = 0; k < n; k++) {
            const int dx = k * (w + 2) / n;
            if (k > n / 2 - ph / 2 && k < n / 2 + ph / 2) continue;
            fb_fill_rect(fb, cx - w / 2 - 2 + dx, top + k, 4, 2, t->red);
            fb_fill_rect(fb, cx + w / 2 - 2 - dx, top + k, 4, 2, t->red);
        }
    }
}

static void home_punk(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const int ay = y + 44, ah = end - ay;
    fb_fill_rect(fb, 0, ay, UI_CUSTOM_W, ah, t->is_light ? C565(0xE8, 0xB0, 0xB0) : C565(0x6A, 0x0C, 0x18));  /* tartan */
    for (int x = 10; x < 320; x += 48) fb_tint_rect(fb, x, ay, 18, ah, 0, 90);
    for (int yy = ay + 14; yy < end; yy += 36) fb_tint_rect(fb, 0, yy, 320, 14, 0, 90);
    for (int x = 34; x < 320; x += 48) fb_tint_rect(fb, x, ay, 2, ah, ACID, 90);
    for (int yy = ay + 32; yy < end; yy += 36) fb_tint_rect(fb, 0, yy, 320, 2, 0xFFFF, 70);
    ui_custom_theme_t p = *t;                              /* the flyer */
    p.text = BLACK; p.muted = C565(0x50, 0x4C, 0x48); p.accent = C565(0xD8, 0x10, 0x30); p.surface = PAPER;
    fb_fill_rect(fb, 4, y - 1, 312, 43, C565(0x18, 0x14, 0x14));
    for (int x = 4; x < 316; x += 5) fb_fill_rect(fb, x, y - 1 - (x * 7) % 4, 5, (x * 7) % 4, C565(0x18, 0x14, 0x14));
    if (!draw_ransom(fb, y - 1, st, t)) {
        fb_fill_rect(fb, 10, y + 2, 300, 37, PAPER);
        draw_preset(fb, 16, y + 2, 288, 37, st, &p);
    }
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 3, 316, 47, t->accent);
    fb_fill_rect(fb, 0, ay - 1, 320, 10, C565(0x10, 0x10, 0x12));        /* the belt */
    for (int x = 8; x < 320; x += 16) draw_stud(fb, x, ay + 3);
    draw_pin(fb, 7, y - 2, 30, 0);
    draw_pin(fb, 311, y - 2, -32, 0);
    chain_things(fb, st, t, y + 56, end);
}

/* ---- SKATE ---- deck graphics without the deck: die-cut stickers of four creatures (a skull, a one-eyed flame, a
 * horned blob, a shark), graffiti type, spray paint. A creature per block, its pupils the first two settings; off:
 * grey, crossed eyes. */
static void shape(uint16_t *fb, int kind, int x, int y, int w, int h, int g, uint16_t c)   /* (grown by g) */
{
    const int cx = x + w / 2, r = w / 2 + g;
    if (kind == 0) {                                       /* a skull and its jaw */
        fb_rbox_aa(fb, x - g, y + 6 - g, w + 2 * g, h * 2 / 3 + 2 * g, r > 16 ? 16 : r, c);
        fb_rbox_aa(fb, x + 4 - g, y + h * 2 / 3 - g, w - 8 + 2 * g, h / 3 + 2 * g, 5, c);
    } else if (kind == 1) {                                /* a flame */
        fb_rbox_aa(fb, x - g, y + h / 4 - g, w + 2 * g, h * 3 / 4 + 2 * g, r > 16 ? 16 : r, c);
        draw_tri(fb, cx - 1, y - g, w / 4 + g, h / 4 + 6 + g, 1, c);
        draw_tri(fb, x + 6 - g / 2, y + 6 - g, 6 + g, h / 4 + g, 1, c);
        draw_tri(fb, x + w - 6 + g / 2, y + 3 - g, 6 + g, h / 4 + 3 + g, 1, c);
    } else if (kind == 2) {                                /* horns */
        fb_rbox_aa(fb, x - g, y + 10 - g, w + 2 * g, h - 10 + 2 * g, 7 + g, c);
        for (int k = 0; k < 2; k++) draw_tri(fb, k ? x + w - 3 + g / 2 : x + 3 - g / 2, y - g, 7 + g, 15 + g, 1, c);
    } else {                                               /* a shark's head, its fin */
        fb_rbox_aa(fb, x - g, y + 9 - g, w + 2 * g, h - 9 + 2 * g, r > 18 ? 18 : r, c);
        draw_tri(fb, cx + 3, y - g, w / 4 + g, 14 + g, 1, c);
    }
}

static void draw_creature(uint16_t *fb, int i, int x, int y, int w, int h, const ui_custom_block_t *b, bool on)
{
    const int cx = x + w / 2, kind = i & 3, bh = h - 20;   /* (below: its banner and drips) */
    const uint16_t col = on ? b->color : C565(0x6C, 0x6C, 0x74), dark = blend565(col, 0, 110);
    shape(fb, kind, x, y + 3, w, bh, 4, BLACK);
    shape(fb, kind, x, y, w, bh, 4, 0xFFFF);               /* the die cut, its shadow */
    shape(fb, kind, x, y, w, bh, 2, BLACK);
    shape(fb, kind, x, y, w, bh, 0, col);
    fb_tint_rect(fb, x + 2, y + bh / 3, 3, bh / 3, 0xFFFF, 130);         /* (the shine) */
    for (int yy = y + bh - 22; yy < y + bh - 3; yy += 4)                  /* (the halftone) */
        for (int xx = x + w - 11 + (yy & 4) / 2; xx < x + w - 2; xx += 4) fb_fill_rect(fb, xx, yy, 2, 2, dark);
    const bool big = bh >= 60;
    const int ey = y + (kind == 1 ? bh / 2 - 2 : big ? 24 : bh / 2 - 6);
    if (kind == 1) eye(fb, cx, ey, w / 2 - 3 > 13 ? 13 : w / 2 - 3, &b->params[0], on);
    else {
        int r = (w - 5) / 4;
        if (r > 8) r = 8;
        if (r < 4) r = 4;
        for (int k = 0; k < 2; k++) {
            if (kind == 0) draw_disc(fb, cx + (2 * k - 1) * (r + 1), ey, r + 2, BLACK);
            eye(fb, cx + (2 * k - 1) * (r + 1), ey, r, &b->params[k], on);
        }
        if (kind == 2)                                     /* (frowning) */
            for (int k = 0; k <= r + 2; k++) {
                fb_fill_rect(fb, cx - 2 * r - 2 + k, ey - r - 4 + k / 2, 2, 3, BLACK);
                fb_fill_rect(fb, cx + 2 * r + 1 - k, ey - r - 4 + k / 2, 2, 3, BLACK);
            }
    }
    if (big) {
        const int my = y + bh - 30, mw = w - 8;
        if (kind == 0) {                                   /* nose and teeth */
            draw_tri(fb, cx, my - 10, 4, 7, 1, BLACK);
            fb_fill_rect(fb, cx - mw / 2 + 2, my + 5, mw - 4, 2, BLACK);
            for (int xx = cx - mw / 2 + 5; xx < cx + mw / 2 - 3; xx += 6) fb_fill_rect(fb, xx, my + 1, 2, 11, BLACK);
        } else if (on) {
            const int mh = kind == 3 ? 20 : 15, top = kind == 3 ? my - 6 : my - 1;
            fb_rbox_aa(fb, cx - mw / 2, top, mw, mh, kind == 2 ? 7 : 4, BLACK);
            for (int k = 0; 6 * k + 7 < mw; k++) {         /* fangs */
                draw_tri(fb, cx - mw / 2 + 5 + 6 * k, top + 5, 3, 5, -1, 0xFFFF);
                if (kind == 3) draw_tri(fb, cx - mw / 2 + 8 + 6 * k, top + mh - 6, 3, 5, 1, 0xFFFF);
            }
            if (kind != 3) {                               /* its tongue */
                fb_rbox_aa(fb, cx - 5, top + mh - 6, 12, kind == 2 ? 13 : 10, 5, BLACK);
                fb_rbox_aa(fb, cx - 3, top + mh - 6, 8, kind == 2 ? 11 : 8, 4, PINK);
            }
        } else
            fb_fill_rect(fb, cx - mw / 3, my + 4, 2 * mw / 3, 3, BLACK);
    }
    const int ly = y + h - 18;                             /* the banner */
    fb_fill_rect(fb, x - 3, ly - 2, w + 6, 18, 0xFFFF);
    fb_fill_rect(fb, x - 1, ly, w + 2, 14, BLACK);
    draw_id(fb, cx, ly, 14, w - 2, b->id, on ? ACID : 0xC618);
    for (int k = 0; on && k < 2; k++)                      /* drips */
        fb_rbox_aa(fb, x + 4 + k * (w - 15) + (i & 1) * 3, ly + 13, 5, 6 + (i * 5 + k * 7) % 6, 2, col);
}

static void home_skate(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    for (int k = 0; k < 9; k++) {                          /* spray paint */
        const int sx = 20 + (k * 113) % 290, sy = y + 50 + (k * 37) % (end - y - 56);
        const uint16_t c = k % 3 == 0 ? PINK : k % 3 == 1 ? C565(0x10, 0xD0, 0xE0) : ACID;
        tint_disc(fb, sx, sy, 16 + k % 3 * 5, c, t->is_light ? 80 : 60);
        for (int d = 0; d < 8; d++) draw_disc(fb, sx + (d * 29 + k * 7) % 57 - 28, sy + (d * 17) % 45 - 22, 1 + (d == 0), c);
    }
    tint_disc(fb, 40, y + 20, 30, PINK, 200);              /* the splash behind the tag */
    fb_rbox_aa(fb, 10, y + 4, 300, 34, 17, C565(0x58, 0x20, 0xA0));
    for (int k = 0; k < 14; k++) draw_disc(fb, 22 + k * 21, k & 1 ? y + 37 : y + 5, 3 + (k * 7) % 5, C565(0x58, 0x20, 0xA0));
    char num[8];
    put_preset_num(num, st);
    const struct lcd_font *f = &font_title;
    const int gr = gear_room(st), nw = fb_measure_aa(num, f), mw = fb_measure_aa(preset_name(st), f);
    const int tagw = nw + 12 + mw + (st->preset_edited ? 14 : 0);
    if (tagw <= 290 - gr && !(st->edited_word && st->preset_edited)) {       /* the tag */
        int x = 14 + (290 - gr - tagw) / 2;
        const int ty = fb_aa_vcenter_y(y, 42, f);
        draw_outlined(fb, x, ty, num, f, st->preset_pending ? t->amber : ACID, BLACK);
        draw_outlined(fb, x + nw + 12, ty, preset_name(st), f, 0xFFFF, BLACK);
        if (st->preset_edited) draw_outlined(fb, x + nw + 16 + mw, ty - 3, "*", f, PINK, BLACK);
        if (gr) draw_perf_gear_btn(fb, 310 - GEAR_BTN, y + (42 - GEAR_BTN) / 2, GEAR_BTN, st->perf_focus == 4u, t);
    } else {
        ui_custom_theme_t p = *t;
        p.text = BLACK; p.muted = C565(0x50, 0x4C, 0x58); p.accent = C565(0xE0, 0x10, 0x70); p.surface = 0xFFFF;
        sticker(fb, 4, y - 2, 312, 45, 12, ACID);
        fb_rbox_aa(fb, 10, y + 3, 300, 35, 7, 0xFFFF);
        draw_preset(fb, 14, y + 2, 290, 37, st, &p);
    }
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 4, 316, 49, t->accent);
    for (int k = 0; k < 40; k++) fb_fill_rect(fb, k * 8, y + 43 + (k & 1) * 3, 8, 3, k & 1 ? BLACK : 0xFFFF);  /* checks */
    y += 54;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const int pw = chain_cells(st, 8, 304, 50, 6, c, &xs, &xm), w = pw - (pw > 30 ? 8 : 4);
    ids_fit(st, w);
    if (st->has_split) draw_fork(fb, xs, xm, my - 2, h / 4 - 1, 4, PINK);
    for (int i = 0; i < st->block_count; i++) {
        const int hh = c[i].row ? h / 2 - 4 : h - 7, cy = c[i].row == 1 ? y + h / 4 : c[i].row ? y + h * 3 / 4 : my - 3;
        draw_creature(fb, i, c[i].x - w / 2, cy - hh / 2, w, hh, &st->blocks[i], c[i].on);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 2, y - 3, 316, h + 5, t->accent);
}

/* ---- VALVES ---- an amplifier's chassis: a brass plate, and a tube per block that glows with its first setting
 * (its getter, plate, mica and filament), a knob under it for the second */
static void screw(uint16_t *fb, int x, int y)
{
    draw_disc(fb, x, y, 3, C565(0x30, 0x2C, 0x28));
    draw_disc(fb, x, y, 2, SILVER);
    fb_fill_rect(fb, x - 2, y, 4, 1, C565(0x40, 0x40, 0x40));
}

static void home_valves(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    ui_custom_theme_t p = *t;
    p.text = C565(0x20, 0x14, 0x04); p.muted = C565(0x50, 0x3C, 0x18); p.accent = C565(0x80, 0x18, 0x08); p.surface = C565(0xD8, 0xB8, 0x70);
    for (int k = 0; k < 42; k++) fb_fill_rect(fb, 6, y + k, 308, 1, blend565(C565(0xF0, 0xD8, 0x90), C565(0x90, 0x70, 0x30), k * 6));
    fb_draw_rrect(fb, 6, y, 308, 42, 3, st->perf_focus == 1u ? t->accent : C565(0x50, 0x3C, 0x18), 2);
    for (int k = 0; k < 4; k++) screw(fb, k & 1 ? 309 : 11, k & 2 ? y + 36 : y + 6);
    draw_preset(fb, 18, y + 2, 284, 38, st, &p);
    chain_things(fb, st, t, y + 45, end);
}

static void draw_tube(uint16_t *fb, int cx, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    const bool big = h >= 70;
    const int kh = big ? 16 : 0, lh = 14, gh = h - kh - lh - 5, gw = w > 34 ? 34 : w - 1, gx = cx - gw / 2;
    const int lv = on ? 35 + pct_of(b, 0) * 65 / 100 : 0;
    const uint16_t glow = C565(0xFF, 0x80, 0x18), glass = on ? C565(0x2C, 0x24, 0x24) : C565(0x1C, 0x1C, 0x20);
    if (on) tint_disc(fb, cx, y + gh * 2 / 3, gw / 2 + 2 + lv / 14, glow, 30 + lv / 2);
    fb_rbox_aa(fb, gx, y, gw, gh, gw / 2, on ? C565(0xB8, 0x98, 0x88) : t->dim);     /* the glass */
    fb_rbox_aa(fb, gx + 1, y + 1, gw - 2, gh - 2, gw / 2 - 1, glass);
    fb_rbox_aa(fb, cx - gw / 4, y + 3, gw / 2, big ? 8 : 5, 3, C565(0x90, 0x98, 0xA8));  /* the getter */
    const int py = y + (big ? 16 : 10), ph = gh - (big ? 26 : 14), pw = gw * 3 / 5;
    fb_fill_rect(fb, cx - gw / 2 + 2, py - 3, gw - 4, 2, SILVER);                    /* mica, above and below */
    fb_fill_rect(fb, cx - gw / 2 + 2, py + ph + 1, gw - 4, 2, SILVER);
    fb_fill_rect(fb, cx - pw / 2, py, pw, ph, on ? C565(0x58, 0x4C, 0x48) : C565(0x40, 0x40, 0x44));   /* the plate */
    fb_fill_rect(fb, cx - pw / 2 - 2, py + 2, 2, ph - 4, C565(0x80, 0x80, 0x88));
    fb_fill_rect(fb, cx + pw / 2, py + 2, 2, ph - 4, C565(0x80, 0x80, 0x88));
    for (int k = -1; k <= 1; k++) {                        /* its windows, the filament behind them */
        const int sx = cx + k * (pw / 3 + 0) - 1;
        fb_fill_rect(fb, sx, py + 3, 3, ph - 6, C565(0x18, 0x10, 0x10));
        if (on) {
            const int f = (ph - 6) * lv / 100;
            fb_fill_rect(fb, sx, py + ph - 3 - f, 3, f, glow);
            fb_fill_rect(fb, sx + 1, py + ph - 3 - f * 2 / 3, 1, f * 2 / 3, C565(0xFF, 0xE8, 0xA0));
            fb_tint_rect(fb, sx - 2, py + ph - 3 - f, 7, f, glow, 70);
        }
    }
    fb_tint_rect(fb, gx + 3, y + gw / 3, 2, gh - gw / 2 - 2, 0xFFFF, 120);           /* the shine */
    fb_tint_rect(fb, gx + gw - 5, y + gw / 3 + 4, 1, gh / 3, 0xFFFF, 80);
    fb_rbox_aa(fb, gx - 1, y + gh - 4, gw + 2, 9, 2, C565(0x14, 0x10, 0x10));        /* the socket */
    fb_fill_rect(fb, gx + 1, y + gh - 1, gw - 2, 3, on ? b->color : t->dim);
    const int ly = y + gh + 5;
    fb_rbox_aa(fb, cx - w / 2, ly, w, lh, 2, on ? C565(0xD8, 0xB8, 0x70) : C565(0x50, 0x48, 0x38));
    draw_id(fb, cx, ly, lh, w - 2, b->id, on ? BLACK : SILVER);
    if (big && b->params[1].valid)
        draw_knob(fb, cx, ly + lh + 9, 7, b->params[1].pct, SILVER, C565(0x1C, 0x18, 0x18), 0xFFFF, 0);
    (void)t;
}

/* ---- ARCADE ---- the machine: a marquee with its bulbs, a screen where each block is a sprite and its first setting
 * an energy bar, and a control panel with a lit button per block */
static void draw_sprite(uint16_t *fb, int kind, int x, int y, int s, uint16_t c)
{
    static const uint8_t UI_CUSTOM_RO art[4][8] = {        /* four little invaders */
        {0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x24, 0x5A, 0xA5}, {0x42, 0x24, 0x7E, 0xDB, 0xFF, 0xBD, 0xA5, 0x18},
        {0x3C, 0x7E, 0x99, 0x99, 0xFF, 0xFF, 0xDB, 0x89}, {0x18, 0x7E, 0xFF, 0x99, 0xFF, 0x66, 0xC3, 0x66}};
    for (int r = 0; r < 8; r++)
        for (int k = 0; k < 8; k++)
            if (art[kind][r] & (0x80 >> k)) fb_fill_rect(fb, x + k * s, y + r * s, s, s, c);
}

static void draw_button(uint16_t *fb, int cx, int cy, int r, uint16_t col, bool on)
{
    draw_disc(fb, cx, cy + 3, r + 2, BLACK);
    draw_disc(fb, cx, cy + 1, r + 2, C565(0x60, 0x64, 0x74));              /* the bezel */
    draw_disc(fb, cx, cy, r + 1, SILVER);
    draw_disc(fb, cx, cy, r - 1, BLACK);
    const uint16_t dome = on ? col : blend565(col, C565(0x20, 0x20, 0x28), 210);
    draw_disc(fb, cx, cy - (on ? 0 : -1), r - 2, blend565(dome, 0, 100));
    draw_disc(fb, cx, cy - (on ? 3 : 0), r - 3, dome);
    if (r >= 8) fb_rbox_aa(fb, cx - r / 2, cy - r / 2 - (on ? 3 : 0), r / 2 + 2, r / 4 + 1, r / 8 + 1, blend565(dome, 0xFFFF, on ? 170 : 60));
}

static void home_arcade(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t yellow = C565(0xFF, 0xD8, 0x10), red = C565(0xE8, 0x10, 0x40), blue = C565(0x10, 0x14, 0x48);
    ui_custom_theme_t p = *t;                              /* the marquee */
    p.text = 0xFFFF; p.accent = yellow; p.muted = C565(0xC0, 0xC0, 0xE0); p.surface = blue;
    fb_rbox_aa(fb, 2, y - 2, 316, 46, 8, red);
    for (int k = 0; k < 32; k++) fb_fill_rect(fb, 8, y + 4 + k, 304, 1, blend565(C565(0x40, 0x10, 0x80), blue, k * 8));
    for (int x = 10; x < 312; x += 12) {                   /* bulbs */
        fb_rbox_aa(fb, x, y - 1, 5, 5, 2, (x / 12) & 1 ? 0xFFFF : yellow);
        fb_rbox_aa(fb, x, y + 37, 5, 5, 2, (x / 12) & 1 ? yellow : 0xFFFF);
    }
    draw_preset(fb, 12, y + 4, 296, 32, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 2, 316, 46, t->accent);
    y += 47;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2, sh = st->has_split ? 0 : h * 9 / 20;   /* (the screen; none with a Split) */
    const int pw = chain_cells(st, 8, 304, 50, 6, c, &xs, &xm), w = pw - (pw > 30 ? 4 : 2);
    ids_fit(st, w);
    if (sh) {                                              /* the screen: stars */
        fb_fill_rect(fb, 2, y, 316, sh, C565(0x04, 0x04, 0x10));
        for (int k = 0; k < 46; k++) fb_fill_rect(fb, 5 + (k * 89) % 310, y + 2 + (k * 23) % (sh - 4), 1 + !(k % 9), 1 + !(k % 9), k % 3 ? C565(0x60, 0x60, 0x90) : 0xFFFF);
    }
    const int cy0 = y + sh;                                /* the control panel */
    for (int k = 0; k < end - cy0; k++) fb_fill_rect(fb, 2, cy0 + k, 316, 1, blend565(C565(0x28, 0x30, 0xA0), blue, k * 256 / (end - cy0)));
    fb_fill_rect(fb, 2, cy0, 316, 2, C565(0x80, 0x90, 0xFF));
    for (int k = 0; k < end - cy0 - 2; k++) {              /* (its side art) */
        fb_fill_rect(fb, 2, cy0 + 2 + k, k / 2 < 10 ? 10 - k / 2 : 0, 1, red);
        fb_fill_rect(fb, 318 - (k / 2 < 10 ? 10 - k / 2 : 0), cy0 + 2 + k, k / 2 < 10 ? 10 - k / 2 : 0, 1, yellow);
    }
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 3, yellow);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int cx = c[i].x;
        if (sh) {
            const int s = w >= 34 ? 4 : w >= 26 ? 3 : 2, sp = y + (sh - 8 - 8 * s) / 2 + 1 + (i & 1) * 2 - 1;
            draw_sprite(fb, i & 3, cx - 4 * s, sp, s, on ? b->color : C565(0x34, 0x34, 0x48));
            const int n = w >= 30 ? 5 : 4, lit = on ? 1 + pct_of(b, 0) * (n - 1) / 100 : 0;
            for (int k = 0; k < n; k++) fb_fill_rect(fb, cx - n * 3 + k * 6, y + sh - 6, 4, 4, k < lit ? b->color : C565(0x28, 0x28, 0x40));
        }
        const int top = sh ? cy0 + 2 : c[i].row == 1 ? y : c[i].row ? my + 1 : my - h / 4, hh = sh ? end - cy0 - 2 : h / 2 - 1;
        int r = (hh - 16) / 2 - 3;
        if (r > w / 2 - 2) r = w / 2 - 2;
        draw_button(fb, cx, top + 4 + r, r, b->color, on);
        const int ly = top + hh - 15;
        fb_rbox_aa(fb, cx - w / 2, ly, w, 14, 3, on ? yellow : C565(0x30, 0x34, 0x58));
        draw_id(fb, cx, ly, 14, w - 2, b->id, on ? BLACK : SILVER);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 2, y - 1, 316, h + 2, t->accent);
}

/* ---- VU ---- a studio rack: brushed aluminium, rack ears, a meter per block with its peak lamp; the needle at its
 * first setting */
static void home_vu(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t alu = t->is_light ? C565(0xC0, 0xC4, 0xCC) : C565(0x48, 0x4C, 0x54);
    for (int k = y - 2; k < end; k++)                      /* the brushed face */
        fb_fill_rect(fb, 0, k, UI_CUSTOM_W, 1, blend565(alu, (k * 7) % 5 < 2 ? 0xFFFF : 0, 14 + (k * 13) % 17));
    top_name(fb, st, t, y, 3);
    for (int k = 0; k < 4; k++) screw(fb, k & 1 ? 317 : 2, k & 2 ? end - 7 : y + 6);
    y += 45;
    const int n = st->block_count;
    for (int i = 0; i < n; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const box_t c = grid_box(i, n, y, end - y);
        const bool on = is_on_now(st, b), low = c.h < 46;  /* (the dial left, the name right) */
        const int pct = pct_of(b, 0), mw = low ? 34 : c.w, mh = low ? c.h : c.h - 14;
        const int dx = c.x + mw / 2, py = c.y + mh - 5;
        fb_rbox_aa(fb, c.x, c.y, c.w, c.h, 4, C565(0x14, 0x14, 0x18));                /* the bezel */
        fb_fill_rect(fb, c.x + 1, c.y, c.w - 2, 1, SILVER);
        const uint16_t face = on ? C565(0xF8, 0xE4, 0xA8) : C565(0x70, 0x6C, 0x60), ink = BLACK;
        for (int k = 0; k < mh - 6; k++)                   /* the lamp behind the face */
            fb_fill_rect(fb, c.x + 3, c.y + 3 + k, mw - 6, 1, on ? blend565(face, C565(0xE0, 0x90, 0x30), k * 150 / mh) : face);
        int len = mh - 13;
        if (len > mw / 2 - 5) len = mw / 2 - 5;
        for (int d = -50; d <= 50; d += 5) {               /* the scale, red at the top */
            const int r = len + 4, hh = d % 25 ? 2 : 4;
            for (int k = 0; k < hh; k++) fb_fill_rect(fb, dx + (r - k) * isin(d) / 256, py - (r - k) * isin(d + 90) / 256, 1 + (d >= 20), 1 + (d >= 20), d >= 20 ? C565(0xD0, 0x18, 0x10) : ink);
        }
        if (!low && mw >= 60) fb_draw_text(fb, c.x + 6, c.y + mh - 12, "VU", ink, 1);
        const int a = -50 + (on ? pct : 0), sn = isin(a), cs = isin(a + 90);
        for (int k = 0; k < len + 2; k++) {
            fb_fill_rect(fb, dx + 2 + k * sn / 256, py - k * cs / 256, 1, 1, C565(0xB0, 0x90, 0x60));     /* (its shadow) */
            fb_fill_rect(fb, dx + k * sn / 256, py - k * cs / 256, 2, 2, ink);
        }
        draw_disc(fb, dx, py + 1, 4, C565(0x30, 0x2C, 0x28));
        fb_tint_rect(fb, c.x + 4, c.y + 4, mw / 3, 2, 0xFFFF, 130);                   /* the glass */
        if (!low || c.w >= 70) {                           /* the peak lamp */
            const int lx = c.x + c.w - 8, ly = low ? c.y + c.h / 2 : c.y + 8;
            draw_disc(fb, lx, ly, 3, C565(0x20, 0x10, 0x10));
            draw_disc(fb, lx, ly, 2, on ? C565(0xFF, 0x30, 0x20) : C565(0x50, 0x20, 0x20));
        }
        const int ny = low ? c.y : c.y + mh - 1, nh = low ? c.h : 15;                 /* its label */
        const int nx = low ? c.x + mw : c.x + 2, nwid = low ? c.w - mw - 14 : c.w - 4;
        const char *s = fb_measure_aa(b->name, &font_small) <= nwid - 6 ? b->name : b->id;
        fb_fill_rect(fb, nx + 2, ny + (low ? 6 : 1), 3, nh - (low ? 12 : 3), on ? b->color : t->dim);
        draw_id(fb, nx + nwid / 2 + 2, ny, nh, nwid - 6, s, on ? 0xFFFF : C565(0x90, 0x90, 0x98));
        if (lane_of(st, b)) fb_draw_text(fb, c.x + 5, c.y + 6, lane_of(st, b), BLACK, 1);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 2, 314, end - y + 4, t->accent);
}

/* ---- BRICKS ---- toy bricks on a studded baseplate: the name on a long brick, a tower per block as high as its first
 * setting; off: its outline */
static void draw_brick(uint16_t *fb, int x, int y, int w, int h, uint16_t c, int studs)   /* (studs: on top) */
{
    for (int k = 0; k < studs; k++) {
        const int sx = x + (2 * k + 1) * (w - 4) / (2 * studs) - 4;
        fb_rbox_aa(fb, sx, y - 4, 9, 6, 2, blend565(c, 0, 60));
        fb_rbox_aa(fb, sx, y - 5, 9, 4, 2, blend565(c, 0xFFFF, 60));
    }
    fb_fill_rect(fb, x, y, w - 4, h, c);
    fb_fill_rect(fb, x + w - 4, y, 4, h, blend565(c, 0, 90));               /* its side */
    fb_fill_rect(fb, x, y, w - 4, 2, blend565(c, 0xFFFF, 100));
    fb_fill_rect(fb, x, y + h - 2, w - 4, 2, blend565(c, 0, 60));
    fb_fill_rect(fb, x + 1, y + 2, 2, h - 4, blend565(c, 0xFFFF, 50));
}

static void home_bricks(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t plate = t->is_light ? C565(0x98, 0xD0, 0xF8) : C565(0x10, 0x28, 0x58);   /* a studded plate */
    fb_fill_rect(fb, 0, y + 43, UI_CUSTOM_W, end - y - 43, plate);
    for (int yy = y + 46; yy + 9 < end; yy += 14)
        for (int x = 5; x < 312; x += 14) {
            fb_rbox_aa(fb, x + 1, yy + 1, 9, 9, 4, blend565(plate, 0, 90));
            fb_rbox_aa(fb, x, yy, 9, 9, 4, blend565(plate, 0xFFFF, 34));
        }
    ui_custom_theme_t p = *t;                              /* black on a white tile, on a red brick */
    p.text = BLACK; p.muted = C565(0x50, 0x50, 0x58); p.accent = C565(0xD0, 0x10, 0x10); p.surface = 0xFFFF;
    draw_brick(fb, 4, y + 4, 316, 38, C565(0xE0, 0x20, 0x20), 16);
    fb_rbox_aa(fb, 12, y + 7, 296, 32, 4, 0xFFFF);
    draw_preset(fb, 14, y + 6, 290, 34, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 2, 316, 47, t->accent);
    chain_things(fb, st, t, y + 50, end);
}

static void draw_tower(uint16_t *fb, int i, int cx, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    const int x = cx - w / 2, bh = h >= 70 ? 13 : 9, max = (h - 21) / bh;
    const int nb = !on || max < 2 ? 0 : (max + 1) / 2 + pct_of(b, 0) * (max - (max + 1) / 2) / 100;   /* (half at least) */
    const int studs = w >= 30 ? 2 : 1;
    for (int k = 0; k < nb; k++) {
        const int by = y + h - 17 - (k + 1) * bh;
        const uint16_t c = k & 1 ? blend565(b->color, 0xFFFF, 45) : b->color;
        draw_brick(fb, x + (k & 1) * 2 - 1, by, w, bh, c, k == nb - 1 ? studs : 0);
    }
    if (!on) draw_dashed_rect(fb, x, y + h - 17 - 2 * bh, w, 2 * bh, t->dim);
    draw_brick(fb, x - 1, y + h - 17, w + 2, 17, on ? b->color : C565(0x70, 0x74, 0x7C), on ? 0 : studs);
    fb_rbox_aa(fb, x + 1, y + h - 15, w - 5, 13, 2, on ? 0xFFFF : SILVER);    /* its name's tile */
    draw_id(fb, cx - 1, y + h - 15, 13, w - 5, b->id, BLACK);
    (void)i;
}

/* the chain of PUNK, VALVES and BRICKS: plasters, tubes, towers */
static void chain_things(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const bool punk = cur_style == UI_CSTYLE_PUNK, valves = cur_style == UI_CSTYLE_VALVES;
    int p = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = p - (p > 30 ? punk ? 7 : 5 : 3);
    ids_fit(st, w - 4);
    if (valves) {                                          /* the chassis */
        for (int k = 0; k < 16; k++) fb_fill_rect(fb, 2, end - 16 + k, 316, 1, blend565(C565(0x90, 0x94, 0x9C), BLACK, 60 + k * 10 + (k & 1) * 30));
        screw(fb, 7, end - 8);
        screw(fb, 312, end - 8);
    } else if (!punk) {                                    /* the baseplate */
        const uint16_t g = C565(0x18, 0x90, 0x40);
        fb_fill_rect(fb, 2, end - 5, 316, 7, g);
        for (int x = 6; x < 312; x += 12) fb_rbox_aa(fb, x, end - 8, 8, 5, 2, blend565(g, 0xFFFF, 60));
        end -= 7;
    }
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 3, punk ? BLACK : SILVER);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const int top = c[i].row == 1 ? y : c[i].row ? my + 2 : y, bot = c[i].row == 1 ? my - 3 : end;
        if (punk) draw_plaster(fb, i, c[i].x, top + 4, w, bot - top - 7, b, c[i].on, t);
        else if (valves) draw_tube(fb, c[i].x, top + 1, w, bot - top - 2, b, c[i].on, t);
        else draw_tower(fb, i, c[i].x, top + 3, w, bot - top - 3, b, c[i].on, t);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y, 314, h, t->accent);
}

/* ---- NOIR ---- a city at night in the rain: a hazy sun, far towers, a flying car and its beam; the preset on a
 * hologram; a vertical neon sign per block, its meter the first setting, its light on the wet street */
static void home_noir(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t amber = C565(0xFF, 0xA8, 0x20), cyan = C565(0x20, 0xE0, 0xE8), magenta = C565(0xF0, 0x20, 0x90);
    const uint16_t night = C565(0x0A, 0x06, 0x1C), dusk = C565(0xC0, 0x48, 0x20);
    const int sy = y + 44, street = end - 16;
    for (int yy = y - 4; yy < street; yy++) fb_fill_rect(fb, 0, yy, UI_CUSTOM_W, 1, yy < sy ? night : blend565(night, dusk, (yy - sy) * 256 / (street - sy)));
    tint_disc(fb, 232, sy + 24, 34, amber, 90);            /* the sun in the haze */
    tint_disc(fb, 232, sy + 24, 22, C565(0xFF, 0xD0, 0x60), 130);
    for (int k = 0; k < 17; k++) {                         /* far towers */
        const int x = k * 19 + (k * 7) % 5, h = 16 + (k * 29) % 40;
        fb_fill_rect(fb, x, street - h, 15 + k % 3 * 2, h, C565(0x1C, 0x0C, 0x24));
        for (int f = 4; f < h - 3; f += 7) fb_fill_rect(fb, x + 3 + (f * k) % 9, street - h + f, 2, 1, f & 8 ? amber : cyan);
    }
    for (int k = 0; k < 40; k++) fb_tint_rect(fb, 58 - k / 2, sy + 12 + k, 3 + k, 1, cyan, 90 - k * 2);   /* the car */
    fb_rbox_aa(fb, 46, sy + 3, 30, 8, 4, C565(0x30, 0x30, 0x48));
    fb_rbox_aa(fb, 55, sy, 12, 6, 3, cyan);
    fb_fill_rect(fb, 44, sy + 6, 4, 3, magenta);
    fb_fill_rect(fb, 74, sy + 6, 4, 3, amber);
    for (int k = y - 3; k < y + 42; k++) fb_tint_rect(fb, 6, k, 308, 1, cyan, k & 1 ? 26 : 50);            /* the hologram */
    ui_custom_theme_t p = *t;
    p.text = C565(0xE0, 0xFF, 0xFF); p.accent = amber; p.muted = cyan; p.surface = night;
    draw_preset(fb, 14, y, 292, 39, st, &p);
    fb_fill_rect(fb, 6, y - 3, 308, 1, cyan);
    fb_fill_rect(fb, 6, y + 41, 308, 1, cyan);
    for (int k = 0; k < 4; k++) {
        const int bx = k & 1 ? 312 : 4, by = k & 2 ? y + 32 : y - 3;
        fb_fill_rect(fb, bx, by, 4, 11, magenta);
    }
    if (st->perf_focus == 1u) draw_focus(fb, 3, y - 4, 314, 48, t->accent);
    fb_fill_rect(fb, 0, street, UI_CUSTOM_W, end - street, C565(0x08, 0x06, 0x12));      /* the wet street */
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int top = y + 45, h = street - top, my = top + h / 2;
    const int pw = chain_cells(st, 8, 304, 46, 7, c, &xs, &xm), w = pw - (pw > 30 ? 9 : 5);
    ids_fit(st, w);
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 2, cyan);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int cx = c[i].x, x = cx - w / 2;
        const int ch = c[i].row ? h / 2 - 2 : h - 14, ty = c[i].row == 2 ? my + 2 : top + (c[i].row ? 0 : 12 + (i & 1) * 4);
        const int hh = ch - (c[i].row ? 0 : 4) - 6;        /* the sign; under it its meter */
        const uint16_t col = on ? blend565(b->color, 0xFFFF, 30) : C565(0x50, 0x48, 0x60);
        fb_fill_rect(fb, cx - 1, ty - 4, 2, 4, col);
        if (on) draw_glow(fb, x, ty, w, hh, b->color, 200);
        fb_rbox_aa(fb, x, ty, w, hh, 4, col);
        fb_rbox_aa(fb, x + 2, ty + 2, w - 4, hh - 4, 3, C565(0x0C, 0x08, 0x18));
        if (on) fb_tint_rect(fb, x + 3, ty + 3, w - 6, hh - 6, b->color, 50);
        int n = 0;
        while (b->id[n]) n++;
        if (n && n * 13 <= hh - 4) {                       /* its letters, one over another */
            for (int k = 0; k < n; k++) {
                const char ch1[2] = {b->id[k], 0};
                const int ly = ty + (hh - n * 13) / 2 + k * 13;
                fb_draw_aa_centered(fb, cx, fb_aa_vcenter_y(ly, 13, &font_small), ch1, on ? 0xFFFF : C565(0x80, 0x78, 0x90), &font_small);
            }
        } else
            draw_id(fb, cx, ty, hh, w - 3, b->id, on ? 0xFFFF : C565(0x80, 0x78, 0x90));
        const int m = on ? 2 + pct_of(b, 0) * (w - 2) / 100 : 0;
        fb_fill_rect(fb, x, ty + hh + 2, w, 3, C565(0x28, 0x20, 0x38));
        fb_fill_rect(fb, x, ty + hh + 2, m > w ? w : m, 3, b->color);
        if (on && c[i].row != 1)                           /* on the wet street */
            for (int k = 1; k < end - street - 1; k += 2) fb_tint_rect(fb, x + 2 + (k & 2), street + k, w - 4, 1, b->color, 150 - k * 9);
    }
    for (int k = 0; k < 80; k++) {                         /* the rain */
        const int rx = (k * 131 + 17) % 316, ry = sy - 4 + (k * 59) % (end - sy - 6);
        for (int n = 0; n < 9; n += 3) fb_tint_rect(fb, rx - n / 3 + 3, ry + n, 1, 3, C565(0xA0, 0xD8, 0xFF), 30 + n * 8);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, top - 3, 314, h + 4, t->accent);
}

/* ---- TAROT ---- a reading on velvet: the name on a parchment scroll, a card per block with its emblem, the pips its
 * first setting; off: face down */
static void draw_emblem(uint16_t *fb, int kind, int cx, int cy, int r, uint16_t c, uint16_t face)
{
    if (kind == 0) {                                       /* the sun */
        for (int d = 0; d < 360; d += 45)
            for (int k = r / 2 + 3; k <= r + 1; k++) fb_fill_rect(fb, cx + k * isin(d) / 256 - 1, cy - k * isin(d + 90) / 256 - 1, 2, 2, c);
        draw_disc(fb, cx, cy, r / 2 + 1, c);
    } else if (kind == 1) {                                /* the moon */
        draw_disc(fb, cx, cy, r, c);
        draw_disc(fb, cx + r / 2, cy - r / 3, r * 3 / 4 + 1, face);
    } else if (kind == 2) {                                /* the star */
        for (int k = -r; k <= r; k++) {
            const int a = k < 0 ? -k : k, hw = (r - a) * (r - a) / (r + 2);
            fb_fill_rect(fb, cx - hw, cy + k, 2 * hw + 1, 1, c);
            fb_fill_rect(fb, cx + k, cy - hw, 1, 2 * hw + 1, c);
        }
    } else if (kind == 3) {                                /* the eye */
        for (int k = -r; k <= r; k++) {
            const int hh = (r * r - k * k) * 3 / (5 * r);
            fb_fill_rect(fb, cx + k, cy - hh, 1, 2 * hh + 1, c);
            if (hh > 2) fb_fill_rect(fb, cx + k, cy - hh + 2, 1, 2 * hh - 3, face);
        }
        draw_disc(fb, cx, cy, r / 3 + 1, c);
    } else if (kind == 4) {                                /* the crown */
        for (int k = -1; k <= 1; k++) {
            draw_tri(fb, cx + k * (r - 3), cy - r + (k ? 3 : 0), 4, r + (k ? -3 : 0), 1, c);
            draw_disc(fb, cx + k * (r - 3), cy - r + (k ? 3 : 0), 2, c);
        }
        fb_fill_rect(fb, cx - r + 1, cy, 2 * r - 1, r / 2 + 1, c);
    } else {                                               /* the bolt */
        for (int k = 0; k <= r; k++) {
            fb_fill_rect(fb, cx + r / 3 - k * r * 2 / (3 * r), cy - r + k, 6, 1, c);
            fb_fill_rect(fb, cx + r / 3 - k * r * 2 / (3 * r), cy + k, 6, 1, c);
        }
        fb_fill_rect(fb, cx - r / 2, cy - 1, r + 4, 3, c);
    }
}

static void home_tarot(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t gold = C565(0xD8, 0xB0, 0x40), velvet = t->is_light ? C565(0x88, 0x60, 0xA8) : C565(0x24, 0x0C, 0x38);
    const uint16_t cream = C565(0xF4, 0xE8, 0xC8);
    fb_fill_rect(fb, 0, y - 3, UI_CUSTOM_W, end - y + 3, velvet);
    for (int k = 0; k < 60; k++) {                         /* stars */
        const int sx = (k * 137 + 11) % 316, sy = y + (k * 61) % (end - y - 3);
        fb_fill_rect(fb, sx, sy, 1, 1, gold);
        if (!(k % 6)) { fb_fill_rect(fb, sx - 2, sy, 5, 1, gold); fb_fill_rect(fb, sx, sy - 2, 1, 5, gold); }
    }
    ui_custom_theme_t p = *t;                              /* the scroll */
    p.text = C565(0x30, 0x14, 0x08); p.muted = C565(0x60, 0x40, 0x20); p.accent = C565(0x98, 0x10, 0x20); p.surface = cream;
    fb_fill_rect(fb, 14, y + 1, 292, 38, cream);
    fb_fill_rect(fb, 14, y + 3, 292, 1, gold);
    fb_fill_rect(fb, 14, y + 36, 292, 1, gold);
    for (int k = 0; k < 2; k++) {                          /* (its rolls) */
        const int rx = k ? 302 : 6;
        fb_rbox_aa(fb, rx, y - 2, 12, 44, 6, C565(0xC8, 0xA8, 0x70));
        fb_fill_rect(fb, rx + 3, y + 2, 3, 36, cream);
        draw_disc(fb, rx + 6, y - 1, 3, gold);
        draw_disc(fb, rx + 6, y + 41, 3, gold);
    }
    draw_preset(fb, 20, y + 1, 280, 38, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 3, y - 3, 314, 48, t->accent);
    y += 47;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const int pw = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = pw - (pw > 30 ? 5 : 2);
    ids_fit(st, w - 4);
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 2, gold);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int hh = c[i].row ? h / 2 - 2 : h - 8;
        const int top = c[i].row == 1 ? y : c[i].row ? my + 1 : y + (on ? 1 : 6), x = c[i].x - w / 2, cx = c[i].x;
        fb_rbox_aa(fb, x + 2, top + 3, w, hh, 4, C565(0x10, 0x04, 0x18));
        fb_rbox_aa(fb, x, top, w, hh, 4, on ? gold : C565(0x80, 0x70, 0x48));
        const uint16_t face = on ? cream : C565(0x38, 0x1C, 0x50);
        fb_rbox_aa(fb, x + 2, top + 2, w - 4, hh - 4, 3, face);
        if (on) {
            const bool room = hh >= 60;
            if (room) {
                int r = w / 2 - 4;
                if (r > 13) r = 13;
                fb_draw_rrect(fb, x + 4, top + 4, w - 8, hh - 27, 2, b->color, 1);
                draw_emblem(fb, i % 6, cx, top + 4 + (hh - 27) / 2 - 3, r, blend565(b->color, 0, 60), face);
                const int n = w >= 30 ? 4 : 3, lit = 1 + pct_of(b, 0) * (n - 1) / 100;
                for (int k = 0; k < n; k++) {
                    const int px = cx - (n - 1) * 7 / 2 + k * 7, py = top + hh - 29;
                    draw_tri(fb, px, py, 3, 4, 1, k < lit ? blend565(b->color, 0, 60) : C565(0xC8, 0xB8, 0x98));
                    draw_tri(fb, px, py + 6, 3, 4, -1, k < lit ? blend565(b->color, 0, 60) : C565(0xC8, 0xB8, 0x98));
                }
            }
            const int ly = room ? top + hh - 19 : top + (hh - 15) / 2;
            fb_fill_rect(fb, x + 2, ly, w - 4, 15, b->color);
            draw_id(fb, cx, ly, 15, w - 5, b->id, ink_over(b->color));
        } else {
            for (int yy = top + 4; yy < top + hh - 4; yy++)          /* the back's lattice */
                for (int xx = x + 4; xx < x + w - 4; xx++)
                    if (!((xx + yy) % 7) || !((xx - yy + 700) % 7)) fb_px(fb, xx, yy, C565(0x80, 0x60, 0x90));
            const int ly = top + (hh - 15) / 2;
            fb_fill_rect(fb, x + 2, ly, w - 4, 15, face);
            draw_id(fb, cx, ly, 15, w - 5, b->id, C565(0xB8, 0xA8, 0xC0));
        }
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 2, 314, h + 2, t->accent);
}

/* ---- POTIONS ---- an alchemist's shelf: a bottle per block, filled to its first setting; off: empty */
static int bottle_half(int kind, int k, int h, int hw)     /* its half width, k rows under its mouth */
{
    const int nk = hw / 3 + 2, neck = h / 4;
    if (k < neck) return nk;
    if (kind == 0) {                                       /* a round flask on its long neck */
        const int cy = h - hw - 1, d = k - cy;
        if (d < -hw) return nk;
        const int v = d > hw ? 0 : isqrt_i(hw * hw - d * d);
        return d < 0 && v < nk ? nk : v;
    }
    const int in = kind == 1 ? 0 : 2, sh = k - neck, low = h - 1 - k;
    int v = hw - in;
    if (sh < 8) v = nk + (v - nk) * (sh + 1) / 8;          /* shoulders */
    if (low < (kind == 1 ? 3 : 8)) v -= (kind == 1 ? 3 : 8) - low - (kind == 2 ? low / 2 : 0);
    return v;
}

static void home_potions(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t stone = t->is_light ? C565(0xC8, 0xBC, 0xA8) : C565(0x24, 0x20, 0x2C), mortar = blend565(stone, 0, 90);
    const uint16_t wood = C565(0x80, 0x4C, 0x24), parch = C565(0xF0, 0xE0, 0xB8);
    fb_fill_rect(fb, 0, y - 3, UI_CUSTOM_W, end - y + 3, stone);
    for (int yy = y + 8, row = 0; yy < end; yy += 14, row++) {           /* the wall */
        fb_fill_rect(fb, 0, yy, UI_CUSTOM_W, 2, mortar);
        for (int x = row & 1 ? 14 : 34; x < 320; x += 40) fb_fill_rect(fb, x, yy - 12, 2, 12, mortar);
    }
    for (int k = 0; k < 2; k++) fb_fill_rect(fb, k ? 282 : 36, y - 4, 2, 8, C565(0xC0, 0xA0, 0x60));      /* the sign's ropes */
    fb_rbox_aa(fb, 6, y + 1, 308, 40, 5, C565(0x40, 0x22, 0x10));
    fb_rbox_aa(fb, 8, y + 3, 304, 36, 4, wood);
    ui_custom_theme_t p = *t;
    p.text = C565(0x30, 0x18, 0x04); p.muted = C565(0x60, 0x44, 0x20); p.accent = C565(0x90, 0x18, 0x10); p.surface = parch;
    fb_rbox_aa(fb, 14, y + 5, 292, 32, 3, parch);
    for (int k = 0; k < 4; k++) screw(fb, k & 1 ? 309 : 11, k & 2 ? y + 33 : y + 8);
    draw_preset(fb, 18, y + 2, 284, 38, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 3, y - 2, 314, 46, t->accent);
    y += 45;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const int pw = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = pw - (pw > 30 ? 4 : 2);
    ids_fit(st, w - 4);
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 3, C565(0xB8, 0x80, 0x38));     /* copper pipes */
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int kind = i % 3, cx = c[i].x, hw = w / 2;
        const int base = c[i].row == 1 ? my - 3 : end - 8, hh = c[i].row ? h / 2 - 10 : h - 14 - (i % 2) * 5, top = base - hh;
        if (c[i].row == 1) fb_fill_rect(fb, cx - hw - 3, base, w + 6, 4, wood);
        const uint16_t glass = on ? C565(0xC8, 0xE0, 0xF0) : C565(0x78, 0x7C, 0x88), in = blend565(stone, 0, 120);
        const int level = hh - 3 - (hh * 3 / 4 - 4) * (25 + pct_of(b, 0) * 3 / 4) / 100;
        if (on) tint_disc(fb, cx, base - hw, hw + 3, b->color, 60);
        for (int k = 0; k < hh; k++) {
            const int v = bottle_half(kind, k, hh, hw);
            if (v <= 0) continue;
            fb_fill_rect(fb, cx - v, top + k, 2 * v, 1, glass);
            if (v > 2 && k < hh - 2) {
                const uint16_t l = on && k >= level ? (k < level + 3 ? blend565(b->color, 0xFFFF, 110) : blend565(b->color, 0, (k - level) * 120 / hh)) : in;
                fb_fill_rect(fb, cx - v + 2, top + k, 2 * v - 4, 1, l);
            }
            if (k > hh / 4 + 6 && k < hh - 6 && v > 6) fb_tint_rect(fb, cx - v + 3, top + k, 2, 1, 0xFFFF, 150);
        }
        for (int k = 0; on && k < 5; k++) {                /* bubbles */
            const int by = hh - 6 - (k * 11 + i * 7) % (hh - level - 6 > 0 ? hh - level - 6 : 1);
            fb_fill_rect(fb, cx - 4 + (k * 7 + i) % 9, top + by, 2, 2, 0xFFFF);
        }
        const int nk = hw / 3 + 2;
        fb_fill_rect(fb, cx - nk - 1, top, 2 * nk + 2, 3, glass);
        fb_rbox_aa(fb, cx - nk + 1, top - 6, 2 * nk - 2, 8, 2, C565(0xB0, 0x78, 0x40));   /* the cork */
        fb_fill_rect(fb, cx - nk + 2, top - 5, 2 * nk - 4, 2, C565(0xD8, 0xA8, 0x68));
        const int ly = base - (hh >= 60 ? 24 : 17);        /* its label */
        fb_fill_rect(fb, cx - hw, ly, w, 14, on ? parch : C565(0x98, 0x90, 0x80));
        fb_fill_rect(fb, cx - hw, ly, w, 2, on ? b->color : C565(0x58, 0x54, 0x50));
        draw_id(fb, cx, ly + 1, 13, w - 2, b->id, BLACK);
    }
    fb_fill_rect(fb, 0, end - 8, UI_CUSTOM_W, 8, wood);    /* the shelf */
    fb_fill_rect(fb, 0, end - 8, UI_CUSTOM_W, 2, C565(0xB8, 0x80, 0x48));
    for (int x = 4; x < 310; x += 26) fb_fill_rect(fb, x, end - 4 + (x % 3) - 1, 16, 1, C565(0x50, 0x2C, 0x10));
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 2, 314, h + 2, t->accent);
}

/* ---- TAPES ---- a mixtape: the name written on its card, a cassette per block standing up, the tape on its reels the
 * first two settings; off: blank */
static void draw_reel(uint16_t *fb, int cx, int cy, int r, int pct, bool on)
{
    const int tr = r * (5 + pct / 20) / 10;                /* the tape wound on it */
    draw_disc(fb, cx, cy, r, C565(0x08, 0x08, 0x0A));
    draw_disc(fb, cx, cy, tr, on ? C565(0x70, 0x40, 0x28) : C565(0x38, 0x30, 0x2C));
    const int hr = r / 2 > 3 ? r / 2 : 3;
    draw_disc(fb, cx, cy, hr, on ? 0xFFFF : C565(0x90, 0x90, 0x90));
    for (int d = 0; d < 360; d += 60)
        for (int k = 1; k < hr; k++) fb_fill_rect(fb, cx + k * isin(d + pct * 2) / 256, cy - k * isin(d + 90 + pct * 2) / 256, 1, 1, BLACK);
    draw_disc(fb, cx, cy, 1, BLACK);
}

static void home_tapes(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t card = C565(0xF4, 0xEC, 0xD8), deck = t->is_light ? C565(0xB8, 0xB4, 0xAC) : C565(0x20, 0x20, 0x26);
    fb_fill_rect(fb, 0, y + 43, UI_CUSTOM_W, end - y - 43, deck);
    for (int yy = y + 46; yy < end - 2; yy += 5)           /* the speaker's holes */
        for (int x = 3 + (yy % 10 ? 2 : 0); x < 318; x += 5) fb_fill_rect(fb, x, yy, 2, 2, blend565(deck, 0, 120));
    ui_custom_theme_t p = *t;                              /* the card: ruled, two stripes */
    p.text = C565(0x10, 0x20, 0x70); p.muted = C565(0x60, 0x58, 0x50); p.accent = C565(0xD0, 0x20, 0x20); p.surface = card;
    fb_rbox_aa(fb, 6, y - 1, 308, 43, 4, card);
    fb_fill_rect(fb, 10, y + 34, 300, 1, C565(0x90, 0xB0, 0xD8));
    fb_fill_rect(fb, 6, y + 36, 308, 3, C565(0xE8, 0x58, 0x20));
    fb_fill_rect(fb, 6, y + 39, 308, 3, C565(0x18, 0x90, 0x98));
    draw_preset(fb, 14, y, 292, 35, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 3, y - 3, 314, 48, t->accent);
    y += 46;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const int pw = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = pw - (pw > 30 ? 4 : 2);
    ids_fit(st, w - 4);
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 3, C565(0x70, 0x40, 0x28));     /* the tape */
    else if (st->block_count) fb_fill_rect(fb, 4, my - 1, 312, 3, C565(0x70, 0x40, 0x28));
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int hh = c[i].row ? h / 2 - 3 : h - 4, cy = c[i].row == 1 ? y + h / 4 : c[i].row ? y + h * 3 / 4 : my;
        const int top = cy - hh / 2, x = c[i].x - w / 2, cx = c[i].x;
        const uint16_t shell = C565(0x30, 0x30, 0x38), label = on ? b->color : C565(0x68, 0x68, 0x70);
        fb_rbox_aa(fb, x + 2, top + 2, w, hh, 4, BLACK);
        fb_rbox_aa(fb, x, top, w, hh, 4, on ? C565(0xA8, 0xAC, 0xB8) : C565(0x58, 0x58, 0x60));
        fb_rbox_aa(fb, x + 1, top + 1, w - 2, hh - 2, 3, shell);
        fb_fill_rect(fb, x + 3, top + 6, w - 6, hh - 12, label);
        fb_fill_rect(fb, x + 3, top + 6, 3, hh - 12, on ? blend565(label, 0xFFFF, 100) : label);
        for (int k = 0; k < 4; k++) fb_fill_rect(fb, k & 1 ? x + w - 5 : x + 3, k & 2 ? top + hh - 5 : top + 3, 2, 2, SILVER);
        const bool reels = hh >= 70;
        const int ly = top + (hh - 15) / 2;
        if (reels) {
            int r = (w - 8) / 2;
            if (r > (hh - 15) / 4 - 4) r = (hh - 15) / 4 - 4;
            if (r > 12) r = 12;
            const int uy = (top + 6 + ly) / 2, dy = (ly + 15 + top + hh - 6) / 2;
            fb_rbox_aa(fb, cx - r - 2, uy - r - 2, 2 * r + 4, dy - uy + 2 * r + 4, r + 2, C565(0x18, 0x18, 0x1C));   /* the window */
            draw_reel(fb, cx, uy, r, pct_of(b, 0), on);
            draw_reel(fb, cx, dy, r, pct_of(b, 1), on);
        }
        fb_fill_rect(fb, x + 2, ly, w - 4, 15, on ? card : C565(0x90, 0x8C, 0x84));
        draw_id(fb, cx, ly, 15, w - 5, b->id, BLACK);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 2, 314, h + 2, t->accent);
}

/* ---- MODULAR ---- a synth rack: an LCD, a module per block with two knobs and its lamp, patch cables from each to the
 * next */
static void draw_jack(uint16_t *fb, int x, int y)
{
    draw_disc(fb, x, y, 4, C565(0x50, 0x54, 0x60));
    draw_disc(fb, x, y, 3, SILVER);
    draw_disc(fb, x, y, 2, BLACK);
}

static void draw_cable(uint16_t *fb, int x0, int x1, int y, int sag, uint16_t c)
{
    const int n = (x1 - x0) * 2;
    for (int k = 0; k <= n; k++) {
        const int x = x0 + k / 2, yy = y + 4 * sag * k * (n - k) / (n * n);
        fb_fill_rect(fb, x, yy + 1, 3, 3, BLACK);
        fb_fill_rect(fb, x - 1, yy - 1, 3, 3, c);
    }
    draw_disc(fb, x0, y, 3, c);
    draw_disc(fb, x1, y, 3, c);
}

static void home_modular(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t lcd = C565(0x98, 0xC8, 0x38), ink = C565(0x10, 0x24, 0x08), rail = C565(0x70, 0x74, 0x80);
    ui_custom_theme_t p = *t;                              /* the LCD */
    p.text = ink; p.muted = C565(0x34, 0x50, 0x18); p.accent = ink; p.surface = lcd;
    fb_rbox_aa(fb, 4, y - 2, 312, 45, 6, C565(0x14, 0x14, 0x18));
    fb_rbox_aa(fb, 10, y + 2, 300, 37, 3, lcd);
    for (int yy = y + 4; yy < y + 38; yy += 3) fb_tint_rect(fb, 10, yy, 300, 1, 0, 22);
    draw_preset(fb, 14, y + 2, 292, 37, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 4, 316, 49, t->accent);
    y += 46;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    fb_fill_rect(fb, 0, y - 1, UI_CUSTOM_W, h + 1, C565(0x0C, 0x0C, 0x10));
    const int pw = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = pw - 2;
    ids_fit(st, w - 4);
    for (int k = 0; k < 2; k++) {                          /* the rails */
        const int ry = k ? end - 6 : y;
        fb_fill_rect(fb, 0, ry, UI_CUSTOM_W, 6, rail);
        fb_fill_rect(fb, 0, ry, UI_CUSTOM_W, 1, SILVER);
        for (int x = 8; x < 320; x += 16) draw_disc(fb, x, ry + 3, 2, C565(0x20, 0x20, 0x24));
    }
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 3, ACID);
    int jy[UI_CUSTOM_MAX_BLOCKS], jd[UI_CUSTOM_MAX_BLOCKS];
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int top = c[i].row == 1 ? y + 4 : c[i].row ? my + 1 : y + 7, hh = c[i].row ? h / 2 - 5 : h - 14;
        const int x = c[i].x - w / 2, cx = c[i].x;
        const uint16_t face = on ? C565(0xD8, 0xDC, 0xE0) : C565(0x58, 0x5C, 0x64);
        fb_fill_rect(fb, x, top, w, hh, face);
        fb_fill_rect(fb, x + w - 1, top, 1, hh, C565(0x40, 0x44, 0x4C));
        fb_fill_rect(fb, x, top, w, 15, on ? b->color : C565(0x30, 0x34, 0x3C));      /* its name */
        draw_id(fb, cx, top, 15, w - 2, b->id, on ? ink_over(b->color) : SILVER);
        jy[i] = top + hh - 7;
        jd[i] = w >= 24 ? w / 4 + 1 : 4;
        if (hh >= 70) {
            int r = (w - 6) / 2;
            if (r > 11) r = 11;
            if (r > (hh - 48) / 4) r = (hh - 48) / 4;
            for (int k = 0; k < 2; k++)
                if (b->params[k].valid)
                    draw_knob(fb, cx, top + 20 + r + k * (2 * r + 6), r, b->params[k].pct, BLACK, on ? C565(0x28, 0x2A, 0x30) : C565(0x40, 0x42, 0x48), 0xFFFF, C565(0x60, 0x60, 0x68));
        }
        const int led = hh >= 70 ? top + hh - 19 : top + 19;
        draw_disc(fb, cx, led, 3, BLACK);
        draw_disc(fb, cx, led, 2, on ? C565(0xFF, 0x30, 0x20) : C565(0x40, 0x10, 0x10));
        if (hh >= 34) { draw_jack(fb, cx - jd[i], jy[i]); draw_jack(fb, cx + jd[i], jy[i]); }
    }
    for (int i = 0, k = 0; i + 1 < st->block_count; i++) {             /* the cables */
        if (c[i].row || c[i + 1].row || (st->has_split && st->blocks[i + 1].is_post != st->blocks[i].is_post)) continue;
        const uint16_t cc = k % 3 == 0 ? C565(0xFF, 0xC8, 0x10) : k % 3 == 1 ? C565(0xE8, 0x20, 0x40) : C565(0x10, 0xC0, 0xE0);
        k++;
        draw_cable(fb, c[i].x + jd[i], c[i + 1].x - jd[i + 1], jy[i], 9, cc);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 2, y - 1, 316, h + 1, t->accent);
}

__attribute__((noinline)) static void render_styled_perf_home(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    typedef void (*home_fn)(uint16_t *, const ui_custom_home_state_t *, const ui_custom_theme_t *, int, int);
    static const home_fn UI_CUSTOM_RO homes[] = {home_board, home_metro, home_terminal, home_vintage, home_neon, home_ink,
                                                 home_rack, home_pads, home_blueprint, home_stage,
                                                 home_punk, home_skate, home_valves, home_arcade, home_vu, home_bricks, home_noir,
                                                 home_tarot, home_potions, home_tapes, home_modular,
                                                home_board, home_board};   /* (the CUSTOMs: set_style makes them BOARD) */
    _Static_assert(sizeof(homes) / sizeof(homes[0]) == UI_CSTYLE_COUNT - UI_CSTYLE_BOARD, "a Home for each style");
    ui_style_backdrop(fb, t);
    draw_perf_top(fb, st, t, 8);
    int end = 237;
    if (cur_style != UI_CSTYLE_STAGE) {                    /* the footswitches and the scenes, under the rest */
        if (st->show_bar) {
            int h = cur_style == UI_CSTYLE_INK ? 40 : cur_style == UI_CSTYLE_NEON ? 30 : 24;
            draw_switches(fb, 6, end - h, 308, h, st, t);
            end -= h + 4;
        }
        if (st->show_scenes && cur_style != UI_CSTYLE_NEON) {
            int h = cur_style == UI_CSTYLE_INK ? 24 : 20;
            draw_scenes(fb, 6, end - h, 308, h, st, t);
            end -= h + 4;
        }
    }
    homes[cur_style - UI_CSTYLE_BOARD](fb, st, t, 34, end);
    if (!st->block_count && !st->has_split)
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(cur_style == UI_CSTYLE_STAGE ? end - 116
                            : cur_style == UI_CSTYLE_NEON ? end - 27 - (st->show_scenes ? 64 : 0)
                            : style_is(STY(INK)) ? end - 26 : end - 40, 20, &font_small),
                            ui_case("EMPTY CHAIN"), t->muted, &font_small);
    draw_overlays(fb, st, t, 199);
}
