/* Sixteen more styles (UI_CSTYLE_BOARD and later): each one's Performance Home, built from the same few pieces, and each
 * for a different use. Part of ui_home_custom.c. The rest of the screens take their look from fb_card_box, draw_tile,
 * draw_bar_pct, draw_top_bar_frame and ui_style_backdrop. Code in the SDRAM (.sdcode), no tables: .res is full.
 *
 *   BOARD      the chain as a pedalboard, two knobs of each pedal       RACK       a fader per block: its first setting
 *   METRO      the signal's path as an underground map                  PADS       the blocks as large pads
 *   TERMINAL   each block's model, as text                              BLUEPRINT  a circuit: values, and what is bypassed
 *   VINTAGE    an amp's panel: every block's knobs                      STAGE      the number and the footswitches, huge
 *   NEON       four large scenes                                        INK        type only: the easiest to read in the sun
 *   PUNK       patches on a photocopied flyer                           SKATE      a monster sticker per block
 *   NOIR       a rainy neon city, a tower per block
 *   VALVES     a glowing tube per block                                 BRICKS     a tower of bricks per block
 *   ARCADE     lit dome buttons                                         VU         a meter per block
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

/* ---- BOARD ---- */
static void draw_pedal(uint16_t *fb, int x, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    uint16_t body = on ? b->color : t->surface, ink = on ? ink_over(body) : t->muted;
    fb_tint_rect(fb, x + 2, y + h, w - 2, 2, 0, 120);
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
    fb_card_box(fb, 6, y, 308, 42, 4, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 12, y + 2, 296, 38, st, t);
    y += 46;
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
        int ph = c[i].row ? h / 2 - 7 : h - 14 > 84 ? 84 : h - 14, cy = c[i].row == 1 ? y + h / 4 + 1 : c[i].row ? y + h * 3 / 4 - 1 : my;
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
#define BLACK UI_RGB565(0x0C, 0x0C, 0x0E)

/* the preset in a box across the top (PUNK's and others' own colours: in t) */
static void top_name(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int r)
{
    fb_card_box(fb, 6, y, 308, 42, r, t->surface, st->perf_focus == 1u ? t->accent : t->border, st->perf_focus == 1u ? 2 : 1);
    draw_preset(fb, 12, y + 2, 296, 38, st, t);
}

static void chain_things(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end);

static void home_punk(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    ui_custom_theme_t p = *t;                              /* black type and red on a torn photocopy */
    p.text = BLACK; p.muted = UI_RGB565(0x50, 0x4C, 0x48); p.accent = UI_RGB565(0xD8, 0x10, 0x30); p.surface = PAPER;
    for (int yy = y + 46; yy < end; yy += 6)               /* the halftone */
        for (int x = 4 + (yy % 12 ? 3 : 0); x < 318; x += 6) fb_fill_rect(fb, x, yy, 2, 2, t->surface2);
    fb_fill_rect(fb, 6, y + 2, 308, 38, PAPER);
    for (int x = 6; x < 314; x += 6) {                     /* (torn edges) */
        int a = (x * 7) % 4;
        fb_fill_rect(fb, x, y + 2 - a, 6, a, PAPER);
        fb_fill_rect(fb, x, y + 40, 6, 3 - a, PAPER);
    }
    draw_preset(fb, 14, y + 2, 292, 38, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 4, y - 2, 312, 46, t->accent);
    fb_tint_rect(fb, 2, y - 1, 26, 8, t->amber, 150);      /* the tape */
    fb_tint_rect(fb, 292, y + 36, 26, 8, t->amber, 150);
    chain_things(fb, st, t, y + 46, end);
}

/* ---- SKATE ---- skate graphics: die-cut stickers of little monsters, comic lines, flat colours that clash, drips and a
 * checkerboard. A monster per block: the pupils of its eyes are its first two settings; off: crossed eyes. */
#define PINK UI_RGB565(0xFF, 0x2E, 0x88)
#define ACID UI_RGB565(0xE8, 0xF4, 0x20)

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

static void draw_monster(uint16_t *fb, int i, int x, int y, int w, int h, const ui_custom_block_t *b, bool on)
{
    const int cx = x + w / 2, kind = i % 3;
    const uint16_t col = on ? b->color : UI_RGB565(0x30, 0x30, 0x36);
    const int top = y + 9, bh = h - 17;                    /* (above: its hair; below: its drips) */
    for (int k = 0; k < 3; k++) {                          /* spikes, horns or a mohawk */
        if (kind == 1 && k == 1) continue;
        const int sx = kind == 2 ? cx - 6 + k * 4 : x + 4 + k * (w - 12) / 2;
        const int sh = kind == 2 ? 10 - (k & 1) * -1 : 9;
        for (int n = 0; n < sh; n++) fb_fill_rect(fb, sx + 2 - n / 3, top - sh + n + 3, 1 + 2 * (n / 3), 1, kind == 1 ? 0xFFFF : col);
    }
    for (int k = 0; on && k < 3; k++) {                    /* the drips */
        const int dx = x + 4 + k * (w - 13) / 2, dl = 4 + (i * 5 + k * 7) % 7;
        fb_rbox_aa(fb, dx, top + bh - 5, 5, dl + 4, 2, col);
    }
    sticker(fb, x, top, w, bh, w / 2 > 14 ? 14 : w / 2, col);
    const bool two = w >= 30;
    const int r = two ? (w - 10) / 4 : (w - 9) / 2, ey = top + 7 + (r > 8 ? 8 : r);
    for (int k = 0; k <= (int)two; k++) eye(fb, two ? cx + (2 * k - 1) * (r + 1) : cx, ey, r > 8 ? 8 : r, &b->params[k], on);
    const int ly = top + bh - 19;
    if (h >= 66) {                                         /* the grin and its teeth */
        const int my = (ey + 10 + ly) / 2 - 7, mw = w - 12;
        fb_rbox_aa(fb, cx - mw / 2, my, mw, on ? 14 : 4, on ? 6 : 1, BLACK);
        for (int k = 1; on && k + 4 < mw; k += 6) {
            fb_fill_rect(fb, cx - mw / 2 + k + 1, my + 1, 4, 3, 0xFFFF);
            fb_fill_rect(fb, cx - mw / 2 + k + 2, my + 4, 2, 2, 0xFFFF);
        }
        if (on && kind == 0) fb_rbox_aa(fb, cx - 3, my + 9, 8, 9, 3, PINK);     /* (its tongue) */
    }
    fb_fill_rect(fb, x + 1, ly, w - 2, 14, BLACK);         /* its name */
    draw_id(fb, cx, ly, 14, w - 4, b->id, on ? ACID : 0x8410);
}

static void home_skate(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    ui_custom_theme_t p = *t;                              /* black type, pink number, on a white sticker */
    p.text = BLACK; p.muted = UI_RGB565(0x50, 0x4C, 0x58); p.accent = UI_RGB565(0xE0, 0x10, 0x70); p.surface = 0xFFFF;
    for (int k = 0; k < 40; k++)                           /* paint spatter */
        draw_disc(fb, 4 + (k * 97) % 312, y + 46 + (k * 53) % (end - y - 46), 1 + (k % 7 == 0) * 2, k & 1 ? t->surface2 : t->border);
    sticker(fb, 4, y - 2, 312, 45, 12, ACID);
    fb_rbox_aa(fb, 10, y + 3, 300, 35, 7, 0xFFFF);
    draw_preset(fb, 14, y + 2, 290, 37, st, &p);
    if (st->perf_focus == 1u) draw_focus(fb, 2, y - 4, 316, 49, t->accent);
    for (int k = 0; k < 39; k++) fb_fill_rect(fb, 4 + k * 8, y + 44 + (k & 1) * 3, 8, 3, k & 1 ? PINK : 0xFFFF);  /* checks */
    y += 52;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const int pw = chain_cells(st, 6, 308, 50, 5, c, &xs, &xm), w = pw - (pw > 30 ? 4 : 2);
    ids_fit(st, w - 4);
    if (st->has_split) draw_fork(fb, xs, xm, my - 2, h / 4 - 1, 4, PINK);
    for (int i = 0; i < st->block_count; i++) {
        const int hh = c[i].row ? h / 2 - 1 : h, cy = c[i].row == 1 ? y + h / 4 : c[i].row ? y + h * 3 / 4 : my;
        draw_monster(fb, i, c[i].x - w / 2, cy - hh / 2, w, hh, &st->blocks[i], c[i].on);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 2, y - 2, 316, h + 4, t->accent);
}

static void home_valves(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    top_name(fb, st, t, y, 6);
    chain_things(fb, st, t, y + 46, end);
}

static void home_bricks(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    top_name(fb, st, t, y, 3);
    for (int x = 12; x < 308; x += 14) fb_rbox_aa(fb, x, y + 37, 8, 5, 2, t->surface2);
    chain_things(fb, st, t, y + 46, end);
}

/* one block of those: in (x, y) w x h */
static void draw_thing(uint16_t *fb, int i, int x, int y, int w, int h, const ui_custom_block_t *b, bool on, const ui_custom_theme_t *t)
{
    const int cx = x + w / 2;
    const uint16_t col = b->color, ink = on ? ink_over(col) : t->muted;
    switch (cur_style) {
    case UI_CSTYLE_PUNK: {                                 /* a patch pinned on, askew; off: sprayed out */
        const int dy = h >= 40 ? (i * 7) % 5 - 2 : 0;
        y += dy + 3; h -= 6;
        fb_fill_rect(fb, x + 2, y + 2, w, h, BLACK);
        fb_fill_rect(fb, x, y, w, h, on ? col : t->surface);
        fb_draw_rrect(fb, x, y, w, h, 0, on ? BLACK : t->dim, 2);
        fb_fill_rect(fb, cx - 7, y - 2, 14, 2, 0xC618);    /* the safety pin */
        fb_draw_rrect(fb, cx - 10, y - 4, 6, 6, 3, 0xC618, 1);
        if (h >= 60)
            for (int k = 0; k < 2; k++)                    /* two badges */
                if (b->params[k].valid) draw_knob(fb, cx, y + h / 2 + 8 + k * (h / 2 - 13) / 1 - k * 2, w >= 34 ? 8 : 6,
                                                  b->params[k].pct, on ? PAPER : t->dim, BLACK, PAPER, 0);
        if (!on)
            for (int k = 0; k < h - 4; k++) {
                int dx = k * (w - 6) / (h - 4);
                fb_fill_rect(fb, x + 2 + dx, y + 2 + k, 3, 2, t->red);
                fb_fill_rect(fb, x + w - 5 - dx, y + 2 + k, 3, 2, t->red);
            }
        const int ly = h >= 60 ? y + h / 2 - 16 : y + h / 2 - 7;
        fb_fill_rect(fb, x + 1, ly, w - 2, 15, BLACK);     /* its label-maker strip */
        draw_id(fb, cx, ly, 15, w - 4, b->id, on ? PAPER : 0x8410);
        break;
    }
    case UI_CSTYLE_VALVES: {                               /* a tube: it glows, higher with its first setting */
        const int bh = 16, gh = h - bh - 4, gw = w > 36 ? 36 : w, gx = cx - gw / 2;
        fb_rframe_aa(fb, gx + 1, y, gw - 2, gh + 6, gw / 2 - 1, 1, on ? blend565(t->bg, col, 170) : t->dim, t->surface);
        const int fill = gh * (30 + (b->params[0].valid ? b->params[0].pct * 7 / 10 : 40)) / 100;
        if (on) {
            for (int k = 0; k < fill; k++) fb_tint_rect(fb, gx + 3, y + gh - k, gw - 6, 1, col, 200 - k * 170 / fill);
            fb_tint_rect(fb, cx - 2, y + gh - fill * 3 / 4, 4, fill * 3 / 4, t->amber, 180);
        }
        for (int k = 8; k < gh - 4; k += 4)                /* the filament */
            fb_fill_rect(fb, cx - 4 + (k / 4 & 1) * 4, y + gh - k, 4, 2, on && k < fill ? 0xFFFF : t->dim);
        fb_tint_rect(fb, gx + 4, y + 6, 2, gh - 14, 0xFFFF, on ? 90 : 30);
        fb_rbox_aa(fb, cx - w / 2 + 1, y + gh, w - 2, bh, 3, on ? col : t->surface2);
        draw_id(fb, cx, y + gh, bh, w - 4, b->id, ink);
        for (int k = -1; k <= 1; k++) fb_fill_rect(fb, cx + k * (w / 4) - 1, y + h - 4, 2, 4, t->muted);
        break;
    }
    default: {                                             /* BRICKS: a tower as high as its first setting */
        const int bh = h >= 58 ? (h - 20) / 6 : 9, max = (h - 18) / bh, pct = b->params[0].valid ? b->params[0].pct : 50;
        const int nb = !on || max < 2 ? 0 : 2 + pct * (max - 2) / 100;    /* (two at least) */
        for (int k = -1; k < nb; k++) {
            const int by = y + h - 16 - (k + 1) * bh, hh = k < 0 ? 16 : bh - 1;
            if (on) {
                fb_fill_rect(fb, x, by, w, hh, col);
                fb_tint_rect(fb, x, by, w, 2, 0xFFFF, 90);
                fb_tint_rect(fb, x, by + hh - 2, w, 2, 0, 80);
            } else
                draw_dashed_rect(fb, x, by, w, hh, t->dim);
        }
        for (int k = 0; on && k < 2; k++) fb_rbox_aa(fb, x + 3 + k * (w - 14), y + h - 16 - nb * bh - 4, 8, 5, 2, col);
        draw_id(fb, cx, y + h - 16, 16, w - 2, b->id, ink);
    }
    }
}

static void chain_things(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    int p = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = p - (p > 30 ? 5 : 3);
    ids_fit(st, w - 4);
    if (cur_style == UI_CSTYLE_VALVES) fb_rbox_aa(fb, 4, end - 9, 312, 9, 2, t->border);   /* the chassis */
    if (cur_style == UI_CSTYLE_BRICKS) fb_fill_rect(fb, 4, end - 2, 312, 2, t->muted);
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 2, t->muted);
    if (cur_style == UI_CSTYLE_PUNK)                       /* a metal chain */
        for (int x = 4; x < 310; x += 9) fb_draw_rrect(fb, x, my - 3, 11, 6, 3, t->muted, 1);
    for (int i = 0; i < st->block_count; i++) {
        const int hh = c[i].row ? h / 2 - 3 : h - 2, cy = c[i].row == 1 ? y + h / 4 : c[i].row ? y + h * 3 / 4 : my;
        draw_thing(fb, i, c[i].x - w / 2, cy - hh / 2, w, hh, &st->blocks[i], c[i].on, t);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 2, 314, h + 4, t->accent);
}

/* ---- ARCADE ---- a lit dome button per block, the lamps round it: its first setting */
/* ---- VU ---- a meter per block: the needle at its first setting, the face lit while it is on */
static void home_grid(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const bool vu = cur_style == UI_CSTYLE_VU;
    top_name(fb, st, t, y, vu ? 4 : 10);
    y += 45;
    const int n = st->block_count;
    for (int i = 0; i < n; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const box_t c = grid_box(i, n, y, end - y);
        const bool on = is_on_now(st, b);
        const int cx = c.x + c.w / 2, pct = b->params[0].valid ? b->params[0].pct : 50;
        const bool low = c.h < 46;                         /* (the dial left, the name right) */
        const char *s = fb_measure_aa(b->name, &font_small) <= c.w - (low ? 33 : 8) ? b->name : b->id;
        const int dx = low ? c.x + 15 : cx, nx = low ? c.x + 29 : cx - fb_measure_aa(s, &font_small) / 2;
        const int ny = fb_aa_vcenter_y(low ? c.y : c.y + c.h - 14, low ? c.h : 13, &font_small);
        if (vu) {
            const uint16_t face = on ? UI_RGB565(0xF4, 0xE4, 0xB4) : t->surface, ink = on ? BLACK : t->muted;
            fb_rframe_aa(fb, c.x, c.y, c.w, c.h, 4, 2, t->border, face);
            fb_fill_rect(fb, c.x + 4, c.y + 2, c.w - 8, 3, on ? b->color : t->dim);
            const int py = c.y + c.h - (low ? 6 : 13);
            int len = py - c.y - 8;
            if (len > c.w / 2 - 6) len = c.w / 2 - 6;
            if (low && len > 13) len = 13;
            if (len > 8)
                for (int d = -50; d <= 50; d += 10)        /* the scale, red at the top */
                    fb_fill_rect(fb, dx + (len + 2) * isin(d) / 256, py - (len + 2) * isin(d + 90) / 256, 2, 2, d > 20 ? t->red : ink);
            const int a = -50 + (on ? pct : 0), sn = isin(a), cs = isin(a + 90);
            for (int k = 0; k < len; k++) fb_fill_rect(fb, dx + k * sn / 256, py - k * cs / 256, 2, 2, on ? BLACK : t->dim);
            draw_disc(fb, dx, py, 3, ink);
            fb_draw_aa(fb, nx, ny, s, ink, &font_small);
        } else {
            int r = low ? c.h / 2 - 5 : (c.h - 13) / 2 - 4;
            if (r > 22) r = 22;
            if (r > 12 && low) r = 12;
            const int cy = low ? c.y + c.h / 2 : c.y + 4 + r;
            const int cx = dx;
            if (r >= 9 && b->params[0].valid)              /* the lamps round it */
                for (int d = -135; d <= 135; d += 30)
                    fb_fill_rect(fb, cx + (r + 3) * isin(d) / 256 - 1, cy - (r + 3) * isin(d + 90) / 256 - 1, 2, 2,
                                 on && d <= -135 + pct * 27 / 10 ? b->color : t->dim);
            draw_disc(fb, cx, cy + 1, r, BLACK);
            draw_disc(fb, cx, cy, r - 1, on ? blend565(b->color, 0, 90) : t->dim);
            draw_disc(fb, cx, cy - 2, r - 3, on ? b->color : t->surface2);
            if (on) fb_rbox_aa(fb, cx - r / 2, cy - r / 2 - 2, r / 2 + 2, r / 4 + 1, r / 8 + 1, blend565(b->color, 0xFFFF, 150));
            fb_draw_aa(fb, nx, ny, s, on ? t->text : t->muted, &font_small);
        }
        if (lane_of(st, b)) fb_draw_text(fb, c.x + 4, c.y + 7, lane_of(st, b), vu && on ? BLACK : t->accent, 1);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 2, 314, end - y + 4, t->accent);
}

/* ---- NOIR ---- a city at night in the rain: an amber monitor, and a tower per block with its neon sign; the floors
 * lit are its first setting. Off: a dark tower. */
static void home_noir(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t, int y, int end)
{
    const uint16_t amber = UI_RGB565(0xFF, 0xA8, 0x20), cyan = UI_RGB565(0x20, 0xE0, 0xE8), magenta = UI_RGB565(0xF0, 0x20, 0x90);
    for (int yy = y + 44; yy < end; yy++)                  /* the haze over the streets */
        fb_tint_rect(fb, 0, yy, UI_CUSTOM_W, 1, blend565(magenta, amber, (yy - y - 44) * 255 / (end - y - 44)),
                     (yy - y - 44) * (t->is_light ? 60 : 90) / (end - y - 44));
    ui_custom_theme_t p = *t;                              /* the monitor: amber on black */
    p.text = UI_RGB565(0xFF, 0xD0, 0x70); p.accent = cyan; p.muted = amber; p.surface = UI_RGB565(0x14, 0x0C, 0x04);
    p.border = UI_RGB565(0x60, 0x3C, 0x08);
    fb_rframe_aa(fb, 6, y, 308, 42, 6, 1, st->perf_focus == 1u ? t->accent : p.border, p.surface);
    draw_preset(fb, 14, y + 2, 292, 38, st, &p);
    for (int yy = y + 3; yy < y + 40; yy += 3) fb_tint_rect(fb, 8, yy, 304, 1, 0, 70);     /* (its scan lines) */
    for (int k = 0; k < 4; k++) {                          /* corner marks */
        const int bx = k & 1 ? 304 : 4, by = k & 2 ? y + 40 : y - 2;
        fb_fill_rect(fb, bx, by + (k & 2 ? 3 : 0), 12, 2, magenta);
        fb_fill_rect(fb, bx + (k & 1 ? 10 : 0), by, 2, 5, magenta);
    }
    if (st->perf_focus == 1u) draw_focus(fb, 3, y - 3, 314, 48, t->accent);
    y += 47;
    cell_t c[UI_CUSTOM_MAX_BLOCKS];
    int xs, xm;
    const int h = end - y, my = y + h / 2;
    const int pw = chain_cells(st, 8, 304, 48, 7, c, &xs, &xm), w = pw - (pw > 30 ? 6 : 3);
    ids_fit(st, w - 4);
    if (st->has_split) draw_fork(fb, xs, xm, my - 1, h / 4 - 1, 1, cyan);
    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        const bool on = c[i].on;
        const int th = c[i].row ? h / 2 - 2 : h, x = c[i].x - w / 2, ty = c[i].row == 2 ? my + 2 : y;
        const int roof = ty + (c[i].row ? 0 : (i * 11) % 13), base = ty + th;
        fb_fill_rect(fb, x, roof + 4, w, base - roof - 4, UI_RGB565(0x08, 0x0A, 0x14));
        fb_fill_rect(fb, x + 4, roof, w - 8, 4, UI_RGB565(0x08, 0x0A, 0x14));
        fb_fill_rect(fb, c[i].x + (i & 1 ? 4 : -5), roof - 5, 1, 5, on ? magenta : t->dim);  /* the mast */
        const int floors = (base - roof - 9) / 6, lit = on ? 1 + (b->params[0].valid ? b->params[0].pct : 50) * (floors - 1) / 100 : 0;
        for (int f = 0; f < floors; f++)
            for (int wx = x + 3; wx + 3 <= x + w - 2; wx += 6)
                fb_fill_rect(fb, wx, base - 6 - f * 6, 3, 3, f < lit && (wx + f * 5 + i) % 7 ? amber : UI_RGB565(0x1C, 0x22, 0x34));
        fb_vline(fb, x, roof + 4, base - roof - 4, on ? blend565(0, b->color, 150) : t->dim);
        const int ny = roof + (base - roof) / 2 - 9;       /* its sign */
        fb_fill_rect(fb, x - 1, ny, w + 2, 17, UI_RGB565(0x06, 0x06, 0x10));
        fb_draw_rrect(fb, x - 1, ny, w + 2, 17, 2, on ? b->color : t->dim, 1);
        if (on) draw_glow(fb, x - 1, ny, w + 2, 17, b->color, 150);
        draw_id(fb, c[i].x, ny, 17, w - 3, b->id, on ? 0xFFFF : 0x8410);
    }
    for (int k = 0; k < 70; k++) {                         /* the rain */
        const int rx = (k * 131 + 17) % 316, ry = y - 4 + (k * 59) % (end - y - 4);
        for (int n = 0; n < 9; n += 3) fb_tint_rect(fb, rx - n / 3 + 3, ry + n, 1, 3, cyan, 60 + n * 8);
    }
    if (st->perf_focus == 6u) draw_focus(fb, 3, y - 3, 314, h + 5, t->accent);
}

__attribute__((noinline)) static void render_styled_perf_home(uint16_t *fb, const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    typedef void (*home_fn)(uint16_t *, const ui_custom_home_state_t *, const ui_custom_theme_t *, int, int);
    static const home_fn UI_CUSTOM_RO homes[] = {home_board, home_metro, home_terminal, home_vintage, home_neon, home_ink,
                                                 home_rack, home_pads, home_blueprint, home_stage,
                                                 home_punk, home_skate, home_valves, home_grid, home_grid, home_bricks, home_noir};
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
