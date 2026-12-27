/* The styles of UI_CSTYLE_BOARD and later: each one's Performance Home, built from the same few pieces. Part of
 * ui_home_custom.c. The rest of the screens take their look from fb_card_box, draw_tile and draw_bar_pct. Code in the
 * SDRAM (.sdcode), no tables: .res is full.
 *
 *   BOARD   the chain as a pedalboard, two knobs of each pedal    METRO   the signal's path as an underground map
 *   NOIR    a rainy neon city, a sign per block                   TAROT   a card per block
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

/* the top bar of these Homes and of BRUTAL's and SOFT's */
__attribute__((noinline)) static void draw_perf_top(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int lx)
{
    char buf[16];
    draw_top_bar_frame(fb, t);
    if (st->has_menu_icon) { draw_menu_icon(fb, lx - 2, st->perf_focus == 5u, t); lx += 28; }
    c_put(c_put_u(buf, st->bpm), " BPM");
    fb_draw_aa(fb, lx, fb_aa_vcenter_y(0, 30, &font_small), buf, t->muted, &font_small);
    draw_playing(fb, lx + fb_measure_aa(buf, &font_small) + 7, 9, st->show_dsp ? 132 : 200, st, t);
    if (st->show_dsp) draw_dsp_text(fb, 0, st->dsp_load, t, true);
    draw_top_status_right(fb, st, t, !style_is(STY_SQUARE));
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
        fb_card_box(fb, bx, y, bw, h, 3, act ? t->accent : t->surface, act ? t->accent : t->border, 1);
        draw_id(fb, bx + bw / 2, y, h, bw - 2, st->scene_name[i], c);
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

/* a grid of n cells over (6, y) 308 x h, in signal order */
typedef struct { int16_t x, y, w, h; } box_t;

/* ---- PUNK, SKATE, VALVES, BRICKS ---- like BOARD: a thing per block, big, in signal order; off: unmistakably */
#define PAPER UI_RGB565(0xEC, 0xE8, 0xDA)

/* the preset in a box across the top (PUNK's and others' own colours: in t) */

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

__attribute__((noinline)) static void render_styled_perf_home(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    ui_style_backdrop(fb, t);
    draw_perf_top(fb, st, t, 8);
    int end = 237;
    if (st->show_bar) {                                    /* the footswitches and the scenes, under the rest */
        draw_switches(fb, 6, end - 24, 308, 24, st, t);
        end -= 28;
    }
    if (st->show_scenes) {
        draw_scenes(fb, 6, end - 20, 308, 20, st, t);
        end -= 24;
    }
    switch (cur_style) {                                   /* (the CUSTOMs: set_style makes them BOARD) */
    case UI_CSTYLE_METRO: home_metro(fb, st, t, 34, end); break;
    case UI_CSTYLE_NOIR:  home_noir(fb, st, t, 34, end); break;
    case UI_CSTYLE_TAROT: home_tarot(fb, st, t, 34, end); break;
    default:              home_board(fb, st, t, 34, end); break;
    }
    if (!st->block_count && !st->has_split)
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(end - 40, 20, &font_small),
                            ui_case("EMPTY CHAIN"), t->muted, &font_small);
    draw_overlays(fb, st, t, 199);
}
