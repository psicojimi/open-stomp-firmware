/* Pixel-crisp RGB565 renderer for all remaining screens (320x240), matching the exact geometry,
 * colours, typography and widgets of the 6 reference screens (Amp/Cab, Param EQ, Tuner,
 * Looper & Drums, Mixer, Settings) plus Preset Lists, Name Page and Splash.
 * Pure integer arithmetic, zero heap, zero libc, placed in .res (UI_CUSTOM_*). */
#include "ui_custom_screens.h"

#define CAT_AMP_FG UI_RGB565(0x22, 0xD3, 0xEE)
#define CAT_AMP_BG UI_RGB565(0x08, 0x2A, 0x33)
#define CAT_CAB_FG UI_RGB565(0x14, 0xB8, 0xA6)
#define CAT_CAB_BG UI_RGB565(0x07, 0x29, 0x26)
#define CAT_EQ_FG  UI_RGB565(0x3B, 0x82, 0xF6)
#define CAT_EQ_BG  UI_RGB565(0x0D, 0x1E, 0x3A)
#define CAT_RED_BG UI_RGB565(0x33, 0x0D, 0x16)
#define CAT_GRN_BG UI_RGB565(0x0B, 0x29, 0x1E)

/* ---- Integer primitives ------------------------------------------------------------------------ */
UI_CUSTOM_FN static int i_abs(int v) { return v < 0 ? -v : v; }

UI_CUSTOM_FN static void fb_draw_line(uint16_t *fb, int x0, int y0, int x1, int y1, uint16_t c)
{
    int dx = i_abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -i_abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fb_px(fb, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

UI_CUSTOM_COLD static void fb_draw_pill_hl(uint16_t *fb, int x, int y, int w, int h, const char *s,
                                         uint16_t fill, uint16_t edge, uint16_t ink, bool hl)
{
    fb_fill_rrect(fb, x, y, w, h, 3, fill);
    if (hl || edge != fill)
        fb_draw_rrect(fb, x, y, w, h, 3, edge, hl ? 2 : 1);
    if (h >= 15 && fb_measure_aa(s, &font_small) <= w - 4)
        fb_draw_aa_centered(fb, x + w / 2, fb_aa_vcenter_y(y, h, &font_small), s, ink, &font_small);
    else
        fb_draw_text_centered(fb, x + w / 2, y + (h - 7) / 2, s, ink, 1);
}

UI_CUSTOM_COLD static void fb_draw_pill(uint16_t *fb, int x, int y, int w, int h, const char *s,
                                      uint16_t fill, uint16_t edge, uint16_t ink)
{
    fb_draw_pill_hl(fb, x, y, w, h, s, fill, edge, ink, false);
}

#define draw_card_box fb_card_box

UI_CUSTOM_COLD static void draw_bar_pct(uint16_t *fb, int x, int y, int w, int h, uint8_t pct,
                                        uint16_t fg, uint16_t bg)
{
    fb_fill_rrect(fb, x, y, w, h, 2, bg);
    int p = pct > 100u ? 100 : (int)pct;
    int fw = (w * p + 50) / 100;
    if (p > 0 && fw < 2) fw = 2;
    if (fw > 0) fb_fill_rrect(fb, x, y, fw, h, 2, fg);
}

UI_CUSTOM_COLD static void draw_val_fit_c(uint16_t *fb, int cx, int y, int h, int maxw,
                                          const char *s, uint16_t col, int mono_y)
{
    if (fb_measure_aa(s, &font_body) <= maxw)
        fb_draw_aa_centered(fb, cx, fb_aa_vcenter_y(y, h, &font_body), s, col, &font_body);
    else if (fb_measure_aa(s, &font_small) <= maxw)
        fb_draw_aa_centered(fb, cx, fb_aa_vcenter_y(y, h, &font_small), s, col, &font_small);
    else
        fb_draw_text_centered(fb, cx, mono_y, s, col, 1);
}

UI_CUSTOM_COLD static void draw_kv_pair(uint16_t *fb, int x, int cw, int ay, int my,
                                        const char *lbl, const char *val, uint16_t lc, uint16_t vc)
{
    int vw = fb_measure_aa(val, &font_small);
    int lw = fb_measure_aa(lbl, &font_small);
    if (lw + vw + 22 <= cw) {
        fb_draw_aa(fb, x + 8, ay, lbl, lc, &font_small);
        fb_draw_aa(fb, x + cw - vw - 8, ay, val, vc, &font_small);
    } else {
        int vw5 = fb_measure_text(val, 1);
        fb_draw_text_max(fb, x + 8, my, lbl, lc, 1, cw - vw5 - 20);
        fb_draw_text(fb, x + cw - vw5 - 8, my, val, vc, 1);
    }
}

UI_CUSTOM_COLD static void draw_on_byp_pill(uint16_t *fb, const ui_custom_theme_t *t,
                                            uint16_t fg, uint16_t bg, bool active, bool on_sel)
{
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    fb_draw_pill_hl(fb, 272, 4, 42, 18, active ? "ON" : "BYP",
                    on_sel ? (active ? fg : t->accent) : (active ? bg : t->surface2),
                    on_sel ? t->text : (active ? fg : t->dim),
                    on_sel ? ink_on_acc : (active ? fg : t->muted),
                    on_sel);
}

/* ---- Shared Top Bar, Mini DSP, Bottom Hint Bar & Popup Toast ----------------------------------- */
UI_CUSTOM_FN static void draw_top_bar_base(uint16_t *fb, const ui_custom_theme_t *t, const char *pill_txt,
                                           uint16_t pill_col, const char *sub_txt, bool tiny, bool back_sel)
{
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 26, t->surface);
    fb_hline(fb, 0, 25, UI_CUSTOM_W, t->border);

    int pw = fb_measure_aa(pill_txt, &font_small) + 12;
    if (pw < 26) pw = 26;
    fb_fill_rrect(fb, 6, 4, pw, 18, 3, pill_col);
    fb_draw_aa_centered(fb, 6 + pw / 2, fb_aa_vcenter_y(4, 18, &font_small), pill_txt,
                        ink_on_acc, &font_small);

    int sx = 12 + pw;
    int max_x = tiny ? 224 : 196;
    if (sub_txt && sub_txt[0] && sx < max_x) {
        fb_draw_aa_max(fb, sx, fb_aa_vcenter_y(0, 26, &font_small), sub_txt,
                       t->text, &font_small, max_x - sx);
    }

    if (tiny) {
        fb_draw_pill_hl(fb, 228, 4, 42, 18, back_sel ? "BACK" : "MENU",
                        back_sel ? t->accent : t->surface2,
                        back_sel ? t->text : t->accent,
                        back_sel ? ink_on_acc : t->accent, back_sel);
    }
}

UI_CUSTOM_FN static void draw_mini_dsp(uint16_t *fb, const ui_custom_theme_t *t, int x, uint8_t load)
{
    char buf[8];
    uint16_t dc = dsp_load_color(load, t);
    int fw = (28 * (int)(load > 100u ? 100u : load) + 50) / 100;
    if (fw < 2 && load > 0) fw = 2;
    fb_fill_rrect(fb, x, 10, 28, 6, 2, t->surface2);
    if (fw > 0) fb_fill_rrect(fb, x, 10, fw, 6, 2, dc);
    char *o = c_put_u(buf, load);
    c_put(o, "%");
    fb_draw_aa(fb, x + 31, fb_aa_vcenter_y(0, 26, &font_small), buf, dc, &font_small);
}

UI_CUSTOM_FN static void draw_bottom_hint(uint16_t *fb, const ui_custom_theme_t *t, const char *txt)
{
    fb_fill_rect(fb, 0, 217, UI_CUSTOM_W, 23, t->surface);
    fb_hline(fb, 0, 217, UI_CUSTOM_W, t->border);
    if (fb_measure_aa(txt, &font_small) <= UI_CUSTOM_W - 10)
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(217, 23, &font_small), txt, t->muted, &font_small);
    else
        fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 225, txt, t->muted, 1);
}

UI_CUSTOM_FN static void draw_popup_capsule(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    if (!s->popup_text[0]) return;
    uint16_t bc = t->accent;
    switch (s->popup_level) {
    case UI_CTOAST_GREEN: bc = t->green; break;
    case UI_CTOAST_AMBER: bc = t->amber; break;
    case UI_CTOAST_RED:   bc = t->red;   break;
    case UI_CTOAST_MUTED: bc = t->muted; break;
    default:              bc = t->accent; break;
    }
    int pw = fb_measure_aa(s->popup_text, &font_small) + 24;
    if (pw > UI_CUSTOM_W - 16) pw = UI_CUSTOM_W - 16;
    int px = (UI_CUSTOM_W - pw) / 2;
    fb_fill_rrect(fb, px, 28, pw, 22, 4, t->surface2);
    fb_draw_rrect(fb, px, 28, pw, 22, 4, bc, 1);
    fb_fill_rect(fb, px + 6, 37, 4, 4, bc);
    fb_draw_aa_max(fb, px + 14, fb_aa_vcenter_y(28, 22, &font_small),
                   s->popup_text, t->text, &font_small, pw - 18);
}

/* ---- SCREEN 1: BLOCK EDIT (NAM AMP 2x3 Grid & IR CAB Filter Curve + 2x2 Grid) ---------------- */
UI_CUSTOM_FN static void render_block_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    uint16_t fg = s->cat_fg ? s->cat_fg : CAT_AMP_FG;
    uint16_t bg = s->cat_bg ? s->cat_bg : CAT_AMP_BG;
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    bool active = !s->has_on || s->block_active;

    draw_top_bar_base(fb, t, s->top_pill[0] ? s->top_pill : "BLK", fg, s->top_sub,
                      s->is_tiny_stomp, s->back_sel);

    if (s->has_amp_cab_toggle) {
        int sub_x = s->is_tiny_stomp ? 172 : 206;
        int sub_w = s->is_tiny_stomp ? 52 : 58;
        fb_draw_pill(fb, sub_x, 4, sub_w, 18, s->amp_cab_label[0] ? s->amp_cab_label : "AMP|CAB",
                     t->surface2, t->border, t->accent);
    } else if (!s->is_tiny_stomp && s->dsp_show) {
        draw_mini_dsp(fb, t, 198, s->dsp_load);
    }

    if (s->has_on) draw_on_byp_pill(fb, t, fg, bg, active, s->on_sel);

    bool mr = s->has_model_row;
    if (mr) {
        /* Prominent Type / Model Selector Row (y = 29..53) */
        bool hl = s->sub_sel;
        const char *mlbl = s->model_lbl[0] ? s->model_lbl : "TYPE";
        draw_card_box(fb, 6, 29, 308, 24, 4, hl ? t->surface2 : t->surface,
                      hl ? t->text : t->border, hl ? 2 : 1);
        if (hl) fb_fill_rect(fb, 12, 30, 296, 2, fg);
        fb_fill_rect(fb, 7, 33, 3, 16, hl ? t->accent : fg);

        fb_draw_aa(fb, 15, fb_aa_vcenter_y(29, 24, &font_small), mlbl,
                   hl ? t->text : t->muted, &font_small);
        int lx = 15 + fb_measure_aa(mlbl, &font_small) + 8;
        int vmax = 252 - lx;
        uint16_t mvc = active ? (hl ? t->accent : t->text) : t->dim;
        if (fb_measure_aa(s->model_val, &font_body) <= vmax)
            fb_draw_aa_max(fb, lx, fb_aa_vcenter_y(29, 24, &font_body), s->model_val, mvc, &font_body, vmax);
        else
            fb_draw_aa_max(fb, lx, fb_aa_vcenter_y(29, 24, &font_small), s->model_val, mvc, &font_small, vmax);

        fb_draw_pill_hl(fb, 258, 33, 50, 16, "SELECT",
                        hl ? fg : t->surface2, hl ? t->text : t->border,
                        hl ? ink_on_acc : t->accent, hl);
    }

    if (!s->is_cab_mode) {
        /* 2x3 Grid of Parameter Cards */
        const int cw = 98, ch = mr ? 74 : 84, gx = 6, gy = mr ? 6 : 8, x0 = 7, y0 = mr ? 58 : 32;
        for (int i = 0; i < (int)s->nparams && i < 6; i++) {
            const ui_scr_param_t *pr = &s->params[i];
            if (!pr->valid) continue;
            int col = i % 3, row = i / 3;
            int x = x0 + col * (cw + gx), y = y0 + row * (ch + gy);
            bool hl = pr->selected || pr->editing;
            uint16_t edge = pr->editing ? t->accent : (pr->is_remove ? (hl ? t->red : t->border) : (pr->selected ? t->text : t->border));

            draw_card_box(fb, x, y, cw, ch, 5, hl ? t->surface2 : t->surface, edge, hl ? 2 : 1);
            if (hl) fb_fill_rect(fb, x + 6, y + 1, cw - 12, 2, pr->editing ? t->accent : (pr->is_remove ? t->red : fg));

            uint16_t lc = pr->is_remove ? t->red : (pr->readonly ? t->dim : t->muted);
            int lmax = pr->badge[0] ? 58 : (cw - 16);
            if (fb_measure_aa(pr->label, &font_small) <= lmax)
                fb_draw_aa_max(fb, x + 8, y + 4, pr->label, lc, &font_small, lmax);
            else
                fb_draw_text_max(fb, x + 8, y + 9, pr->label, lc, 1, lmax);

            if (pr->badge[0]) {
                int bx = x + cw - 28;
                fb_fill_rrect(fb, bx, y + 5, 22, 12, 2, t->amber_dark);
                fb_draw_rrect(fb, bx, y + 5, 22, 12, 2, t->amber, 1);
                fb_draw_text_centered(fb, bx + 11, y + 8, pr->badge, t->amber, 1);
            }

            uint16_t vc = pr->is_remove ? t->red : (active ? (pr->editing ? t->accent : t->text) : t->dim);
            draw_val_fit_c(fb, x + cw / 2, y + (mr ? 18 : 22), mr ? 32 : 36, cw - 12, pr->value, vc, y + (mr ? 31 : 36));

            if (pr->is_remove) {
                fb_draw_text_centered(fb, x + cw / 2, y + (mr ? 54 : 62), "PRESS: DEL", t->muted, 1);
            } else {
                int by = y + (mr ? 56 : 64);
                fb_fill_rrect(fb, x + 8, by, cw - 16, 6, 2, t->surface2);
                int fw = ((cw - 16) * (int)(pr->pct > 100u ? 100u : pr->pct) + 50) / 100;
                if (pr->pct > 0u && fw < 2) fw = 2;
                if (fw > 0) fb_fill_rrect(fb, x + 8, by, fw, 6, 2, active ? fg : t->dim);
            }
        }
    } else {
        /* IR CAB MODE: Upper filter curve graph */
        const int gx = 6, gy = mr ? 57 : 30, gw = 308, gh = mr ? 66 : 82;
        draw_card_box(fb, gx, gy, gw, gh, 5, t->surface, t->border, 1);
        for (int k = 1; k < 4; k++) fb_vline(fb, gx + (gw * k) / 4, gy + 4, gh - 8, t->surface2);
        int top_y = gy + (mr ? 22 : 26), bot_y = gy + gh - 8;
        fb_hline(fb, gx + 4, top_y, gw - 8, t->surface2);

        int lc = (int)s->lcut_hz;
        if (lc < 20) lc = 20;
        if (lc > 240) lc = 240;
        int hc10 = (int)s->hcut_khz_x10;
        if (hc10 < 20) hc10 = 20;
        if (hc10 > 140) hc10 = 140;

        int lc_x = gx + 14 + ((lc - 20) * 76) / 220;
        int hc_x = gx + gw - 14 - ((140 - hc10) * 90) / 120;

        for (int px = lc_x - 18; px <= hc_x + 20; px += 3) {
            int py = top_y;
            if (px < lc_x) py = top_y + ((lc_x - px) * (bot_y - top_y)) / 18;
            else if (px > hc_x) py = top_y + ((px - hc_x) * (bot_y - top_y)) / 20;
            if (px > gx + 3 && px < gx + gw - 3 && py < bot_y)
                fb_vline(fb, px, py, bot_y - py, active ? bg : t->surface2);
        }

        uint16_t lc_col = active ? fg : t->dim;
        fb_draw_line(fb, gx + 6, bot_y, lc_x - 18, bot_y, lc_col);
        fb_draw_line(fb, lc_x - 18, bot_y, lc_x, top_y, lc_col);
        fb_draw_line(fb, lc_x, top_y, hc_x, top_y, lc_col);
        fb_draw_line(fb, hc_x, top_y, hc_x + 20, bot_y, lc_col);
        fb_draw_line(fb, hc_x + 20, bot_y, gx + gw - 6, bot_y, lc_col);

        char buf[20], *o;
        o = c_put(buf, "LCUT ");
        o = c_put_u(o, (uint32_t)lc);
        c_put(o, "HZ");
        fb_draw_aa(fb, gx + 10, gy + 4, buf, t->muted, &font_small);

        o = c_put(buf, "HCUT ");
        o = c_put_u(o, (uint32_t)(hc10 / 10));
        *o++ = '.';
        o = c_put_u(o, (uint32_t)(hc10 % 10));
        c_put(o, "KHZ");
        fb_draw_aa(fb, gx + gw - fb_measure_aa(buf, &font_small) - 10, gy + 4, buf, t->muted, &font_small);

        /* Lower 2x2 Parameter Cards */
        const int cw = 151, ch = mr ? 40 : 44, cx0 = 6, cy0 = mr ? 127 : 118;
        for (int i = 0; i < (int)s->nparams && i < 4; i++) {
            const ui_scr_param_t *pr = &s->params[i];
            if (!pr->valid) continue;
            int col = i % 2, row = i / 2;
            int x = cx0 + col * (cw + 6), y = cy0 + row * (ch + 6);
            bool hl = pr->selected || pr->editing;
            draw_card_box(fb, x, y, cw, ch, 5, hl ? t->surface2 : t->surface,
                          pr->editing ? t->accent : (pr->is_remove ? (hl ? t->red : t->border) : (pr->selected ? t->text : t->border)),
                          hl ? 2 : 1);

            uint16_t lc2 = pr->is_remove ? t->red : t->muted;
            uint16_t vc = pr->is_remove ? t->red : (active ? (pr->editing ? t->accent : t->text) : t->dim);
            draw_kv_pair(fb, x, cw, y + (mr ? 3 : 4), y + (mr ? 7 : 9), pr->label, pr->value, lc2, vc);

            if (pr->is_remove)
                fb_draw_text_centered(fb, x + cw / 2, y + (mr ? 23 : 26), "PRESS TO REMOVE", t->muted, 1);
            else
                draw_bar_pct(fb, x + 8, y + (mr ? 25 : 27), cw - 16, 6, pr->pct, active ? fg : t->dim, t->surface2);
        }
    }

    draw_bottom_hint(fb, t, s->hint[0] ? s->hint
                                        : (s->is_tiny_stomp ? "[ENC] VAL  [CLK] EDIT  [HOLD] BACK"
                                                            : "[HOME] CHAIN  [ENC] VAL  [FS2] BYP"));
}

/* ---- SCREEN 2: PARAMETRIC EQ ------------------------------------------------------------------- */
UI_CUSTOM_FN static void render_eq_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    uint16_t fg = s->cat_fg ? s->cat_fg : CAT_EQ_FG;
    uint16_t bg = s->cat_bg ? s->cat_bg : CAT_EQ_BG;
    bool active = !s->has_on || s->block_active;

    draw_top_bar_base(fb, t, "EQ", fg, s->top_sub[0] ? s->top_sub : "PARAMETRIC 4-B",
                      s->is_tiny_stomp, s->back_sel);
    if (!s->is_tiny_stomp && s->dsp_show) draw_mini_dsp(fb, t, 188, s->dsp_load);

    draw_on_byp_pill(fb, t, fg, bg, active, s->on_sel);

    /* Upper Frequency Response Graph (y = 28..122) */
    const int gx = 6, gy = 28, gw = 308, gh = 94, mid_y = gy + gh / 2;
    fb_fill_rrect(fb, gx, gy, gw, gh, 5, t->surface);
    fb_draw_rrect(fb, gx, gy, gw, gh, 5, t->border, 1);

    static const int UI_CUSTOM_RO fx[4] = {6 + 54, 6 + 126, 6 + 178, 6 + 252};
    static const char *const UI_CUSTOM_RO fl[4] = {"100", "500", "1K", "4K"};
    for (int i = 0; i < 4; i++) {
        fb_vline(fb, fx[i], gy + 4, gh - 14, t->surface2);
        fb_draw_text_centered(fb, fx[i], gy + gh - 10, fl[i], t->dim, 1);
    }
    fb_hline(fb, gx + 4, mid_y, gw - 8, t->border);

    uint16_t curve_c = active ? fg : t->dim;
    int prev_x = gx + 8, prev_y = s->eq_curve_y[0];
    for (int i = 0; i < UI_SCR_EQ_PTS; i++) {
        int px = gx + 8 + i * 2;
        if (px > gx + gw - 8) break;
        int py = s->eq_curve_y[i];
        if (py < gy + 6) py = gy + 6;
        if (py > gy + gh - 14) py = gy + gh - 14;
        if (active && (i & 1) == 0 && py != mid_y) {
            int top = py < mid_y ? py : mid_y;
            int hh = i_abs(py - mid_y);
            fb_vline(fb, px, top, hh, bg);
        }
        if (i > 0) fb_draw_line(fb, prev_x, prev_y, px, py, curve_c);
        prev_x = px;
        prev_y = py;
    }

    for (int i = 0; i < UI_SCR_EQ_BANDS; i++) {
        int nx = (int)s->eq_band_x[i] + gx;
        int ny = (int)s->eq_band_y[i];
        if (nx < gx + 8) nx = gx + 8;
        if (nx > gx + gw - 8) nx = gx + gw - 8;
        if (ny < gy + 8) ny = gy + 8;
        if (ny > gy + gh - 14) ny = gy + gh - 14;
        bool bsel = (i == (int)s->eq_band);
        fb_fill_rect(fb, nx - 3, ny - 3, 7, 7, bsel ? t->text : curve_c);
        if (bsel) fb_draw_rrect(fb, nx - 5, ny - 5, 11, 11, 2, t->text, 1);
    }

    /* Band Selector Row (y = 127..149) or Remove-from-Chain focus banner */
    if (s->rm_sel) {
        draw_card_box(fb, 6, 127, 308, 22, 4, CAT_RED_BG, t->red, 2);
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(127, 22, &font_small),
                            "REMOVE FROM CHAIN  [CLK]", t->red, &font_small);
    } else {
        const int bw = 72, bgap = 6, bx0 = 7;
        for (int i = 0; i < UI_SCR_EQ_BANDS; i++) {
            int x = bx0 + i * (bw + bgap);
            bool bsel = (i == (int)s->eq_band);
            fb_fill_rrect(fb, x, 127, bw, 22, 4, bsel ? bg : t->surface);
            fb_draw_rrect(fb, x, 127, bw, 22, 4, bsel ? fg : t->border, bsel ? 2 : 1);
            if (fb_measure_aa(s->eq_band_tags[i], &font_small) <= bw - 4)
                fb_draw_aa_centered(fb, x + bw / 2, fb_aa_vcenter_y(127, 22, &font_small),
                                    s->eq_band_tags[i], bsel ? t->text : t->muted, &font_small);
            else
                fb_draw_text_centered(fb, x + bw / 2, 134, s->eq_band_tags[i], bsel ? t->text : t->muted, 1);
        }
    }

    /* 3 Parameter Cards for Selected Band (y = 154..211) */
    static const char *const UI_CUSTOM_RO pk[3] = {"FREQ", "GAIN", "Q"};
    const int cw = 98, ch = 57, cx0 = 7;
    for (int i = 0; i < 3; i++) {
        int x = cx0 + i * (cw + 6), y = 154;
        bool psel = (i == (int)s->eq_param_sel);
        draw_card_box(fb, x, y, cw, ch, 5, psel ? t->surface2 : t->surface, psel ? t->text : t->border, psel ? 2 : 1);
        if (psel) fb_fill_rect(fb, x + 6, y + 1, cw - 12, 2, fg);
        fb_draw_text(fb, x + 8, y + 6, pk[i], t->muted, 1);
        uint16_t vc = active ? t->text : t->dim;
        draw_val_fit_c(fb, x + cw / 2, y + 15, 24, cw - 12, s->eq_vals[i], vc, y + 23);

        int bx = x + 8, by = y + 43, bar_w = cw - 16;
        fb_fill_rrect(fb, bx, by, bar_w, 5, 2, t->surface2);
        if (i == 1) {
            int mid_x = bx + bar_w / 2;
            int gn = s->eq_gain_norm;
            int span = ((bar_w / 2) * i_abs(gn) + 50) / 100;
            if (span < 2 && gn != 0) span = 2;
            if (gn >= 0) fb_fill_rect(fb, mid_x, by, span, 5, active ? fg : t->dim);
            else fb_fill_rect(fb, mid_x - span, by, span, 5, active ? t->amber : t->dim);
            fb_vline(fb, mid_x, by - 1, 7, t->text);
        } else {
            int fw = (bar_w * (int)(s->eq_pcts[i] > 100u ? 100u : s->eq_pcts[i]) + 50) / 100;
            if (fw < 2 && s->eq_pcts[i] > 0u) fw = 2;
            if (fw > 0) fb_fill_rrect(fb, bx, by, fw, 5, 2, active ? fg : t->dim);
        }
    }

    draw_bottom_hint(fb, t, s->hint[0] ? s->hint
                                        : (s->is_tiny_stomp ? "[ENC] VAL  [CLK] BAND  [HOLD] BACK"
                                                            : "[HOME] CHAIN  [FS1] BAND  [FS2] BYP"));
}

/* ---- SCREEN 3: CHROMATIC TUNER ----------------------------------------------------------------- */
UI_CUSTOM_COLD void ui_render_tuner(uint16_t *fb, const ui_custom_tuner_t *tn, const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO str_lbl[6] = {"E2", "A2", "D3", "G3", "B3", "E4"};
    char buf[36], *o;

    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    o = c_put(buf, "A");
    c_put_u(o, tn->a4_hz ? tn->a4_hz : 440u);
    o = buf + c_strlen(buf);
    c_put(o, " HZ");
    draw_top_bar_base(fb, t, "TUNER", t->accent, buf, tn->is_tiny_stomp, false);

    int mx = tn->is_tiny_stomp ? 172 : 230;
    fb_draw_pill(fb, mx, 4, 50, 18, tn->mute ? "MUTE" : "THRU",
                 tn->mute ? CAT_RED_BG : CAT_GRN_BG, tn->mute ? t->red : t->green,
                 tn->mute ? t->red : t->green);
    fb_draw_battery_big(fb, 294, 7, tn->battery_pct, false, t);

    int cents = tn->cents;
    if (cents < -50) cents = -50;
    if (cents > 50) cents = 50;
    bool in_tune = tn->valid && i_abs(cents) <= 2;
    bool close_tune = tn->valid && i_abs(cents) <= 12;
    uint16_t note_col = !tn->valid ? t->muted
                      : (in_tune ? t->green : (close_tune ? t->amber : t->red));

    /* Giant 6x centered note letter */
    fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 38, tn->valid && tn->note[0] ? tn->note : "--", note_col, 6);

    if (tn->valid) {
        if (in_tune) {
            fb_draw_text(fb, 98, 52, "[", t->green, 3);
            fb_draw_text(fb, 206, 52, "]", t->green, 3);
        } else if (cents < 0) {
            fb_draw_text(fb, 58, 54, ">>>", note_col, 2);
        } else {
            fb_draw_text(fb, 226, 54, "<<<", note_col, 2);
        }
    }

    /* Numeric cents + Hz readout */
    if (!tn->valid) {
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 98, "PLAY A NOTE  |  PRESS: MUTE", t->muted, &font_small);
    } else {
        o = buf;
        if (in_tune) {
            o = c_put(o, "IN TUNE  |  ");
        } else {
            if (cents > 0) *o++ = '+';
            else { *o++ = '-'; }
            o = c_put_u(o, (uint32_t)i_abs(cents));
            o = c_put(o, " CENTS  |  ");
        }
        o = c_put_u(o, tn->hz_x10 / 10u);
        *o++ = '.';
        o = c_put_u(o, tn->hz_x10 % 10u);
        c_put(o, " HZ");
        fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, 98, buf, in_tune ? t->green : t->text, &font_small);
    }

    /* 21-Segment High-Contrast Cents Meter (y = 124..160) */
    const int bars = 21, bw = 10, bgap = 4;
    const int total_w = bars * bw + (bars - 1) * bgap;
    const int mx0 = (UI_CUSTOM_W - total_w) / 2;
    const int active_idx = ((cents + 50) * (bars - 1) + 50) / 100;
    const int center_idx = 10;

    for (int i = 0; i < bars; i++) {
        int bx = mx0 + i * (bw + bgap);
        bool is_center = (i == center_idx);
        int bh = is_center ? 36 : 24;
        int by = is_center ? 124 : 130;

        bool lit = false;
        if (tn->valid) {
            if (in_tune && is_center) lit = true;
            else if (!in_tune) {
                if (cents < 0 && i >= active_idx && i <= center_idx) lit = true;
                if (cents > 0 && i <= active_idx && i >= center_idx) lit = true;
            }
        }
        uint16_t col = t->surface2;
        if (lit) {
            if (is_center) col = in_tune ? t->green : t->text;
            else if (i_abs(i - center_idx) <= 3) col = t->amber;
            else col = t->red;
        }
        fb_fill_rrect(fb, bx, by, bw, bh, 2, col);
        if (is_center && !lit) fb_draw_rrect(fb, bx, by, bw, bh, 2, t->border, 1);
    }

    /* 6 String Reference Pills (y = 178..204) */
    const int sw = 46, sgap = 5, sx0 = 10;
    for (int i = 0; i < 6; i++) {
        int x = sx0 + i * (sw + sgap);
        bool sel = tn->valid && (i == (int)tn->string_idx);
        fb_fill_rrect(fb, x, 178, sw, 26, 4, sel ? t->surface2 : t->surface);
        fb_draw_rrect(fb, x, 178, sw, 26, 4, sel ? t->accent : t->border, sel ? 2 : 1);
        fb_draw_aa_centered(fb, x + sw / 2, fb_aa_vcenter_y(178, 26, &font_small),
                            str_lbl[i], sel ? t->text : t->muted, &font_small);
    }

    draw_bottom_hint(fb, t, tn->is_tiny_stomp ? "[CLK] MUTE/THRU  [HOLD] EXIT"
                                              : "[FS1] MUTE/THRU  [FS2] EXIT TUNER");
}

/* ---- SCREEN 4: LOOPER & DRUMS ------------------------------------------------------------------ */
UI_CUSTOM_COLD static void draw_ld_slider(uint16_t *fb, const ui_custom_theme_t *t, int x, int y,
                                          int w, int h, int bar_dy, const char *txt, uint8_t pct,
                                          uint16_t bar_c, bool foc, bool editing)
{
    if (foc) draw_card_box(fb, x, y, w, h, 3, t->surface2, editing ? t->accent : t->text, 2);
    fb_draw_aa(fb, x + 4, y + 2, txt, foc ? (editing ? t->accent : t->text) : t->muted, &font_small);
    draw_bar_pct(fb, x + 4, y + bar_dy, w - 8, 5, pct, bar_c, foc ? t->bg : t->surface2);
}

UI_CUSTOM_FN static void render_looper_drums_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO st_lbl[6] = {"STOP", "REC", "PLAY", "OVD", "STOP", "ARM"};
    static const char *const UI_CUSTOM_RO lp_btns[3] = {"UNDO", "REDO", "CLEAR"};
    char buf[36], *o;
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    uint16_t hl_edge = s->ld_editing ? t->accent : t->text;

    o = c_put_u(buf, s->bpm ? s->bpm : 120u);
    c_put(o, " BPM");
    draw_top_bar_base(fb, t, "LOOP+DRUM", t->accent, buf, s->is_tiny_stomp, s->back_sel);

    int rx = s->is_tiny_stomp ? 178 : 200;
    fb_draw_pill_hl(fb, rx, 4, 44, 18, s->lp_post ? "POST" : "PRE",
                    (s->ld_focus == 3u) ? t->accent : t->surface2,
                    (s->ld_focus == 3u) ? hl_edge : t->border,
                    (s->ld_focus == 3u) ? ink_on_acc : t->accent,
                    s->ld_focus == 3u);
    if (!s->is_tiny_stomp && s->dsp_show) draw_mini_dsp(fb, t, 250, s->dsp_load);

    /* LOOPER CARD (y = 28..126) */
    int lst = s->lp_state % 6;
    uint16_t sc_fg = (lst == 1 || lst == 5) ? t->red : (lst == 2 ? t->green : (lst == 3 ? t->amber : t->muted));
    uint16_t sc_bg = (lst == 1 || lst == 5) ? CAT_RED_BG : (lst == 2 ? CAT_GRN_BG : (lst == 3 ? t->amber_dark : t->surface2));

    draw_card_box(fb, 6, 28, 308, 98, 5, t->surface, t->border, 1);
    fb_fill_rect(fb, 7, 32, 3, 90, sc_fg);

    draw_card_box(fb, 16, 36, 56, 24, 4, sc_bg, (s->ld_focus == 1u) ? t->text : sc_fg, 2);
    fb_draw_aa_centered(fb, 44, fb_aa_vcenter_y(36, 24, &font_small), st_lbl[lst], sc_fg, &font_small);

    uint32_t cs = s->lp_cur_tenths / 10u;
    uint32_t ms = s->lp_max_secs ? s->lp_max_secs : 135u;
    o = c_put_pad2(buf, cs / 60u);
    *o++ = ':';
    o = c_put_pad2(o, cs % 60u);
    *o++ = '.';
    o = c_put_u(o, s->lp_cur_tenths % 10u);
    o = c_put(o, " / ");
    o = c_put_pad2(o, ms / 60u);
    *o++ = ':';
    c_put_pad2(o, ms % 60u);
    fb_draw_aa(fb, 80, 34, buf, t->text, &font_small);

    if (s->ld_focus == 4u && s->ld_extra_lbl[0]) {
        draw_card_box(fb, 194, 32, 114, 30, 4, t->surface2, hl_edge, 2);
        fb_draw_text_max(fb, 200, 36, s->ld_extra_lbl, t->muted, 1, 102);
        fb_draw_aa_max(fb, 200, 45, s->ld_extra_val, s->ld_editing ? t->accent : t->text, &font_small, 102);
    } else {
        o = c_put(buf, "LAYERS: ");
        c_put_u(o, s->lp_layers);
        fb_draw_aa(fb, 80, 49, buf, t->muted, &font_small);
    }

    /* Loop Progress Bar (y = 68..86) */
    draw_card_box(fb, 16, 68, 288, 18, 4, t->surface2, t->border, 1);
    int fw = (284 * (int)(s->lp_pos_pct > 100u ? 100u : s->lp_pos_pct) + 50) / 100;
    if (fw < 4) fw = 4;
    fb_fill_rrect(fb, 18, 70, fw, 14, 3, sc_bg);
    fb_fill_rect(fb, 18 + fw - 2, 69, 3, 16, sc_fg);

    for (int k = 0; k < 3; k++)
        fb_draw_pill(fb, 16 + k * 54, 94, 50, 22, lp_btns[k], t->surface2, t->border, t->text);

    o = c_put(buf, "LVL ");
    o = c_put_u(o, s->lp_lvl_pct);
    c_put(o, "%");
    draw_ld_slider(fb, t, 180, 90, 128, 30, 20, buf, s->lp_lvl_pct, t->accent, s->ld_focus == 2u, s->ld_editing);

    /* DRUM MACHINE CARD (y = 132..212) */
    draw_card_box(fb, 6, 132, 308, 80, 5, t->surface, t->border, 1);
    fb_draw_aa(fb, 16, 136, "DRUMS", t->text, &font_small);
    fb_draw_pill_hl(fb, 72, 136, 46, 18, s->dr_run ? "RUN" : "STOP",
                    (s->ld_focus == 5u) ? (s->dr_run ? t->green : t->accent) : (s->dr_run ? CAT_GRN_BG : t->surface2),
                    (s->ld_focus == 5u) ? t->text : (s->dr_run ? t->green : t->dim),
                    (s->ld_focus == 5u) ? ink_on_acc : (s->dr_run ? t->green : t->muted),
                    s->ld_focus == 5u);

    if (s->ld_focus == 6u)
        draw_card_box(fb, 121, 134, 187, 22, 3, t->surface2, hl_edge, 2);
    o = c_put(buf, "PAT ");
    o = c_put_pad2(o, s->dr_pat_idx ? s->dr_pat_idx : 1u);
    *o++ = '/';
    o = c_put_pad2(o, s->dr_pat_total ? s->dr_pat_total : 15u);
    o = c_put(o, ": ");
    c_put(o, s->dr_pat_name[0] ? s->dr_pat_name : "ROCK GROOVE");
    fb_draw_aa_max(fb, 125, 136, buf, t->accent, &font_small, 180);

    if (s->ld_focus == 9u && s->ld_extra_lbl[0]) {
        draw_card_box(fb, 14, 162, 146, 42, 4, t->surface2, hl_edge, 2);
        fb_draw_text_max(fb, 20, 167, s->ld_extra_lbl, t->muted, 1, 134);
        fb_draw_aa_max(fb, 20, 181, s->ld_extra_val, s->ld_editing ? t->accent : t->text, &font_small, 134);
    } else {
        /* 4 Beat Indicator Boxes */
        for (int b = 0; b < 4; b++) {
            int bx = 16 + b * 36;
            bool ab = s->dr_run && (b == (int)(s->dr_beat & 3u));
            uint16_t bc = (b == 0) ? t->amber : t->accent;
            draw_card_box(fb, bx, 164, 30, 36, 4, ab ? bc : t->surface2, ab ? t->text : t->border, 1);
            buf[0] = (char)('1' + b);
            buf[1] = '\0';
            fb_draw_text_centered(fb, bx + 15, 175, buf, ab ? ink_on_acc : t->muted, 2);
        }
    }

    int bnum = (int)(s->bpm ? s->bpm : 120u) - 60;
    if (bnum < 0) bnum = 0;
    if (bnum > 140) bnum = 140;
    o = c_put(buf, "BPM ");
    c_put_u(o, s->bpm ? s->bpm : 120u);
    draw_ld_slider(fb, t, 166, 159, 140, 26, 18, buf, (uint8_t)((bnum * 100) / 140), t->amber, s->ld_focus == 7u, s->ld_editing);

    o = c_put(buf, "VOL ");
    o = c_put_u(o, s->dr_vol_pct);
    c_put(o, "%");
    draw_ld_slider(fb, t, 166, 184, 140, 26, 18, buf, s->dr_vol_pct, t->accent, s->ld_focus == 8u, s->ld_editing);

    draw_bottom_hint(fb, t, s->hint[0] ? s->hint
                                        : (s->is_tiny_stomp ? "[FS1] REC/PLAY  [FS2] DRUMS  [HOLD] BACK"
                                                            : "[FS1] REC/PLAY  [FS2] DRUMS  [HOLD] CLR"));
}

/* ---- SCREEN 5: MIXER & AUDIO I/O --------------------------------------------------------------- */
UI_CUSTOM_FN static void draw_vu_row(uint16_t *fb, const ui_custom_theme_t *t, const char *lbl,
                                     int y, uint8_t lit, uint8_t peak)
{
    fb_draw_text(fb, 14, y + 4, lbl, t->muted, 1);
    const int segs = 28, sw = 7, sgap = 2, sx0 = 52;
    for (int i = 0; i < segs; i++) {
        int sx = sx0 + i * (sw + sgap);
        uint16_t c = t->surface2;
        if (i < (int)lit) {
            if (i >= 24) c = t->red;
            else if (i >= 18) c = t->amber;
            else c = t->green;
        }
        fb_fill_rect(fb, sx, y, sw, 14, c);
    }
    int pk = peak >= segs ? segs - 1 : peak;
    fb_fill_rect(fb, sx0 + pk * (sw + sgap) + 5, y - 1, 2, 16, t->text);
}

UI_CUSTOM_FN static void render_mixer_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    draw_top_bar_base(fb, t, "MIXER", t->accent, "", s->is_tiny_stomp, s->back_sel);
    fb_draw_pill(fb, 64, 4, 86, 18, s->mix_stereo ? "OUT:STEREO" : "OUT:MONO", t->surface2, t->green, t->green);
    fb_draw_pill(fb, 154, 4, 68, 18, s->mix_usb_wet ? "USB:WET" : "USB:DRY", t->surface2, t->border, t->accent);
    if (!s->is_tiny_stomp && s->dsp_show) draw_mini_dsp(fb, t, 246, s->dsp_load);

    /* Stereo Master VU Meters (y = 30..106) */
    fb_fill_rrect(fb, 6, 30, 308, 76, 5, t->surface);
    fb_draw_rrect(fb, 6, 30, 308, 76, 5, t->border, 1);
    draw_vu_row(fb, t, "OUT L", 40, s->mix_vu_l, s->mix_pk_l);
    draw_vu_row(fb, t, "OUT R", 62, s->mix_vu_r, s->mix_pk_r);

    fb_draw_text(fb, 52,  88, "-48", t->dim, 1);
    fb_draw_text(fb, 114, 88, "-24", t->dim, 1);
    fb_draw_text(fb, 176, 88, "-12", t->dim, 1);
    fb_draw_text(fb, 232, 88, "-6",  t->amber, 1);
    fb_draw_text(fb, 288, 88, "0DB", t->red, 1);

    /* 4 Mixer Channels 2x2 Grid (y = 114..212) */
    const int cw = 151, ch = 46, cx0 = 6, cy0 = 114;
    for (int i = 0; i < (int)s->nparams && i < 4; i++) {
        const ui_scr_param_t *pr = &s->params[i];
        if (!pr->valid) continue;
        int col = i % 2, row = i / 2;
        int x = cx0 + col * (cw + 6), y = cy0 + row * (ch + 6);
        bool hl = pr->selected || pr->editing;
        draw_card_box(fb, x, y, cw, ch, 5, hl ? t->surface2 : t->surface,
                      pr->editing ? t->accent : (pr->selected ? t->text : t->border), hl ? 2 : 1);

        uint16_t vc = pr->editing ? t->accent : t->text;
        draw_kv_pair(fb, x, cw, y + 5, y + 9, pr->label, pr->value, t->muted, vc);

        draw_bar_pct(fb, x + 8, y + 27, cw - 16, 6, pr->pct, i == 0 ? t->green : t->accent,
                     hl ? t->bg : t->surface2);
    }

    draw_bottom_hint(fb, t, s->hint[0] ? s->hint
                                        : (s->is_tiny_stomp ? "[ENC] LVL  [CLK] EDIT  [HOLD] BACK"
                                                            : "[FS1] STEREO/MONO  [FS2] DIM  [ENC] LVL"));
}

/* ---- SCREEN 6: PRESET & SETTINGS (+ Lists & Pickers in same 6-row card layout) ---------------- */
UI_CUSTOM_FN static void render_rows_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    draw_top_bar_base(fb, t, s->top_pill[0] ? s->top_pill : "SETTINGS", t->accent,
                      s->top_sub, s->is_tiny_stomp, s->back_sel);

    if (s->show_save_pill) {
        int sx = s->is_tiny_stomp ? 178 : 268;
        fb_draw_pill(fb, sx, 4, 46, 18, "SAVE", CAT_GRN_BG, t->green, t->green);
    } else if (!s->is_tiny_stomp && s->dsp_show) {
        draw_mini_dsp(fb, t, 246, s->dsp_load);
    }

    bool has_tabs = (s->ntabs > 0);
    if (has_tabs) {
        const int tw = 74, tgap = 4, tx0 = 6;
        for (int i = 0; i < (int)s->ntabs && i < 4; i++) {
            int x = tx0 + i * (tw + tgap);
            bool sel = (i == (int)s->active_tab);
            draw_card_box(fb, x, 27, tw, 20, 4, sel ? t->surface2 : t->surface, sel ? t->accent : t->border, sel ? 2 : 1);
            if (fb_measure_aa(s->tabs[i], &font_small) <= tw - 4)
                fb_draw_aa_centered(fb, x + tw / 2, fb_aa_vcenter_y(27, 20, &font_small),
                                    s->tabs[i], sel ? t->text : t->muted, &font_small);
            else
                fb_draw_text_centered(fb, x + tw / 2, 34, s->tabs[i], sel ? t->text : t->muted, 1);
        }
    }

    int y0 = has_tabs ? 52 : 30;
    int rh = has_tabs ? 24 : 28;
    int pitch = has_tabs ? 26 : 30;

    for (int i = 0; i < (int)s->nrows && i < UI_SCR_MAX_ROWS; i++) {
        const ui_scr_row_t *r = &s->rows[i];
        int rx = 6, ry = y0 + i * pitch, rw = 300;
        bool sel = r->selected;

        draw_card_box(fb, rx, ry, rw, rh, 4, sel ? t->surface2 : t->surface,
                      r->editing ? t->text : (sel ? t->accent : t->border), (sel || r->editing) ? 2 : 1);
        if (sel) fb_fill_rect(fb, rx + 1, ry + 3, 3, rh - 6, t->accent);

        int ty = fb_aa_vcenter_y(ry, rh, &font_small);
        int lx = rx + 10;
        if (r->num[0]) {
            fb_draw_aa(fb, lx, ty, r->num, sel ? t->accent : t->dim, &font_small);
            lx += 26;
        }
        uint16_t kc = r->is_remove ? t->red : (r->dimmed ? t->dim : (sel ? t->text : t->muted));
        int avail_row = rw - (lx - rx) - 10;
        int pw = 0;
        if (r->value[0]) {
            int kw_aa = fb_measure_aa(r->key, &font_small);
            int vw_aa = fb_measure_aa(r->value, &font_small);
            pw = vw_aa + 12;
            if (pw > 158) pw = 158;
            if (kw_aa + pw + 8 > avail_row && avail_row - kw_aa - 8 >= 80)
                pw = avail_row - kw_aa - 8;
        }
        int vw = r->value[0] ? (pw + 8) : 0;
        int kmax = avail_row - vw;
        if (fb_measure_aa(r->key, &font_small) <= kmax)
            fb_draw_aa(fb, lx, ty, r->key, kc, &font_small);
        else
            fb_draw_text_max(fb, lx, ry + (rh - 7) / 2, r->key, kc, 1, kmax);

        if (r->value[0]) {
            int vx = rx + rw - pw - 6;
            uint16_t vc = r->current ? t->green : (sel ? t->accent : t->text);
            draw_card_box(fb, vx, ry + 3, pw, rh - 6, 3, sel ? t->bg : t->surface2,
                          r->editing ? t->text : (sel ? t->accent : t->border), 1);
            if (fb_measure_aa(r->value, &font_small) <= pw - 6)
                fb_draw_aa_centered(fb, vx + pw / 2, fb_aa_vcenter_y(ry + 3, rh - 6, &font_small),
                                    r->value, vc, &font_small);
            else
                fb_draw_text_max(fb, vx + 4, ry + (rh - 7) / 2, r->value, vc, 1, pw - 8);
        } else if (r->current) {
            fb_fill_rrect(fb, rx + rw - 14, ry + (rh - 6) / 2, 6, 6, 2, t->accent);
        }
    }

    /* 2px Right Scrollbar Track + Thumb */
    int sb_y = has_tabs ? 54 : 32;
    int sb_h = has_tabs ? 154 : 178;
    fb_fill_rect(fb, 311, sb_y, 2, sb_h, t->surface2);
    int tot = (int)s->total_rows;
    int th = (tot > UI_SCR_MAX_ROWS) ? (sb_h * UI_SCR_MAX_ROWS) / tot : 30;
    if (th < 14) th = 14;
    if (th > sb_h) th = sb_h;
    int max_top = tot > UI_SCR_MAX_ROWS ? (tot - UI_SCR_MAX_ROWS) : 1;
    int pos = (int)s->top_row;
    if (pos > max_top) pos = max_top;
    int ty = sb_y + ((sb_h - th) * pos) / max_top;
    fb_fill_rect(fb, 311, ty, 2, th, t->accent);

    draw_bottom_hint(fb, t, s->hint[0] ? s->hint
                                        : (s->is_tiny_stomp ? "[ENC] SCROLL  [CLK] EDIT  [HOLD] BACK"
                                                            : "[HOME] EXIT  [ENC] SELECT  [CLK] EDIT"));
}

/* ---- PRESET NAME PAGE -------------------------------------------------------------------------- */
UI_CUSTOM_FN static void render_name_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    draw_top_bar_base(fb, t, "NAME", t->accent, s->top_sub, s->is_tiny_stomp, false);
    draw_card_box(fb, 6, 30, 308, 44, 5, t->surface, t->border, 1);
    fb_draw_aa(fb, 14, 31, "PRESET NAME", t->muted, &font_small);
    if (s->nm_len > 0) {
        char buf[UI_SCR_NAME_LEN + 1];
        for (int i = 0; i < (int)s->nm_len && i < UI_SCR_NAME_LEN; i++) buf[i] = s->nm[i];
        buf[s->nm_len] = '\0';
        fb_draw_text_max(fb, 14, 50, buf, t->text, 2, 292);
    } else {
        fb_draw_text(fb, 14, 50, "(NO NAME)", t->dim, 2);
    }

    const int step = 13, x0 = (UI_CUSTOM_W - UI_SCR_NAME_LEN * step) / 2 + 1, y = 92;
    for (int i = 0; i < UI_SCR_NAME_LEN; i++) {
        bool cur = (i == (int)s->nm_cur), used = (i < (int)s->nm_len);
        int cx = x0 + i * step;
        draw_card_box(fb, cx, y, step - 1, 24, 3, cur ? t->accent : (used ? t->surface2 : t->surface),
                      cur ? t->accent : t->border, 1);
        if (s->nm[i] != ' ' && s->nm[i] != '\0') {
            char ch[2] = {s->nm[i], '\0'};
            fb_draw_text_centered(fb, cx + (step - 1) / 2, y + 8, ch, cur ? t->bg : t->text, 1);
        }
    }
    fb_fill_rect(fb, x0 + (int)s->nm_cur * step + 2, y + 27, step - 5, 2, t->accent);

    fb_draw_aa(fb, 14, 134, "TURN: LETTER   PRESS: NEXT LETTER", t->muted, &font_small);
    fb_draw_aa(fb, 14, 152, s->is_tiny_stomp ? "FOOTSWITCHES: MOVE CURSOR"
                                             : "FOOTSWITCHES: MOVE   SYS: DELETE", t->muted, &font_small);
    fb_draw_aa(fb, 14, 170, s->is_tiny_stomp ? "HOLD: STORE / DELETE / BACK"
                                             : "SAVE: STORE   HOME: BACK", t->muted, &font_small);

    draw_bottom_hint(fb, t, s->is_tiny_stomp ? "[ENC] CHAR  [CLK] NEXT  [HOLD] OPTIONS"
                                              : "[ENC] CHAR  [SAVE] STORE  [HOME] BACK");
}

/* ---- Dispatch & Splash ------------------------------------------------------------------------- */
UI_CUSTOM_COLD void ui_render_screen(uint16_t *fb, const ui_scr_t *s, const ui_custom_theme_t *t)
{
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);
    switch (s->kind) {
    case UI_SCR_BLOCK:       render_block_screen(fb, s, t); break;
    case UI_SCR_EQ:          render_eq_screen(fb, s, t); break;
    case UI_SCR_LOOPER_DRUM: render_looper_drums_screen(fb, s, t); break;
    case UI_SCR_MIXER:       render_mixer_screen(fb, s, t); break;
    case UI_SCR_NAME_PAGE:   render_name_screen(fb, s, t); break;
    default:                 render_rows_screen(fb, s, t); break;
    }
    draw_popup_capsule(fb, s, t);
}

#ifdef AEON_SPLASH
/* Exact 47x10 pixel-grid bitmap of "AEON" from Upheaval TT (upheavtt.ttf) */
static const uint64_t UI_CUSTOM_RO aeon_upheaval[10] = {
    0x3FF7FF3FE78FULL,
    0x7FF7FF7FF7CFULL,
    0x78F78078F7EFULL,
    0x78F78078F7FFULL,
    0x7FF7F078F7FFULL,
    0x7FF7F078F7BFULL,
    0x78F78078F79FULL,
    0x78F78078F78FULL,
    0x78F7FF7FF78FULL,
    0x78F3FF3FE78FULL
};

UI_CUSTOM_COLD static void draw_aeon_upheaval(uint16_t *fb, int x0, int y0, int scale, uint16_t c)
{
    for (int r = 0; r < 10; r++) {
        uint64_t row = aeon_upheaval[r];
        for (int col = 0; col < 47; col++) {
            if ((row >> (46 - col)) & 1ULL) {
                int extra = (col / 12) * scale; /* +1 native pixel (+4px) between A, E, O, N */
                fb_fill_rect(fb, x0 + col * scale + extra, y0 + r * scale, scale, scale, c);
            }
        }
    }
}

UI_CUSTOM_COLD void ui_render_splash(uint16_t *fb, const char *line, const ui_custom_theme_t *t)
{
    int i;
    uint16_t neon_c = t->accent;
    uint16_t neon_m = t->is_mono ? t->muted : t->red;

    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* Bold 3px HUD corner brackets */
    for (int c = 0; c < 4; c++) {
        bool right = (c & 1) != 0, bot = (c & 2) != 0;
        uint16_t cc = bot ? neon_m : neon_c;
        fb_fill_rect(fb, right ? (UI_CUSTOM_W - 34) : 12, bot ? (UI_CUSTOM_H - 15) : 12, 22, 3, cc);
        fb_fill_rect(fb, right ? (UI_CUSTOM_W - 15) : 12, bot ? (UI_CUSTOM_H - 34) : 12, 3, 22, cc);
    }

    /* Upheaval TT "AEON" wordmark (47x10 @ 4x + 3x4px extra spacing = 200x40) */
    const int scale = 4;
    const int tx = (UI_CUSTOM_W - (47 + 3) * scale) / 2;
    const int ty = 56;
    draw_aeon_upheaval(fb, tx + 2, ty + 1, scale, neon_m);
    draw_aeon_upheaval(fb, tx - 2, ty - 1, scale, neon_c);
    draw_aeon_upheaval(fb, tx, ty, scale, t->text);

    fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 110, "NEURAL AUDIO ENGINE", neon_c, 1);

    /* Segmented cyber boot-progress bar */
    const int nseg = 22, seg_w = 8, seg_g = 3;
    int bar_w = nseg * seg_w + (nseg - 1) * seg_g;
    int bx0 = (UI_CUSTOM_W - bar_w) / 2;
    int by = 140;
    draw_card_box(fb, bx0 - 6, by - 4, bar_w + 12, 16, 3, t->surface, t->border, 1);
    for (i = 0; i < nseg; i++) {
        int sx = bx0 + i * (seg_w + seg_g);
        uint16_t sc = (i < 14) ? neon_c : (i < 17 ? t->green : (i == 17 ? neon_m : t->surface2));
        fb_fill_rect(fb, sx, by, seg_w, 8, sc);
    }

    /* Firmware build / status line */
    if (line) fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 170, line, t->muted, 1);

    /* Clean minimal footer */
    fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 214, "FREE FIRMWARE  GPL-3.0", t->dim, 1);
}
#else
UI_CUSTOM_COLD void ui_render_splash(uint16_t *fb, const char *line, const ui_custom_theme_t *t)
{
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);
    const char *name = "OPEN STOMP";
    int w = fb_measure_text(name, 4), x = (UI_CUSTOM_W - w) / 2;
    fb_draw_text(fb, x, 92, name, t->text, 4);
    fb_draw_text(fb, x, 92, "OPEN", t->accent, 4);
    fb_fill_rrect(fb, UI_CUSTOM_W / 2 - 30, 132, 60, 3, 1, t->accent);
    if (line) fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 150, line, t->muted, 1);
    fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 216, "FREE FIRMWARE  GPL-3.0", t->dim, 1);
}
#endif

UI_CUSTOM_FN static uint32_t hash_bytes(uint32_t h, const void *p, unsigned n)
{
    const uint8_t *b = (const uint8_t *)p;
    while (n--) h = (h ^ *b++) * 16777619u;
    return h;
}

UI_CUSTOM_COLD void ui_custom_screen_present(const ui_scr_t *s, bool force_full)
{
    static uint32_t last_scr UI_CUSTOM_OCRAM;
    uint32_t h = hash_bytes(2166136261u, s, sizeof(*s)) | 1u;
    if (!force_full && h == last_scr) return;
    last_scr = h;
    uint16_t *fb = ui_custom_framebuffer();
    ui_render_screen(fb, s, ui_custom_get_theme(s->theme_idx));
    ui_custom_flush(force_full);
}

UI_CUSTOM_COLD void ui_custom_tuner_present(const ui_custom_tuner_t *tn, bool force_full)
{
    static uint32_t last_tn UI_CUSTOM_OCRAM;
    uint32_t h = hash_bytes(2166136261u, tn, sizeof(*tn)) | 1u;
    if (!force_full && h == last_tn) return;
    last_tn = h;
    uint16_t *fb = ui_custom_framebuffer();
    ui_render_tuner(fb, tn, ui_custom_get_theme(tn->theme_idx));
    ui_custom_flush(force_full);
}

UI_CUSTOM_COLD void ui_custom_splash_present(const char *line, uint8_t theme_idx)
{
    uint16_t *fb = ui_custom_framebuffer();
    ui_render_splash(fb, line, ui_custom_get_theme(theme_idx));
    ui_custom_flush(true);
}
