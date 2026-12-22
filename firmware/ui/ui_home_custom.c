/* Pixel-crisp RGB565 software renderer for Performance Home, Chain View and modal overlays.
 * Uses pure integer arithmetic, no heap allocation and no libc calls so it compiles identically
 * under freestanding ARM GCC (-ffreestanding -nostdlib -Werror) and desktop ui_preview. */
#include "ui_home_custom.h"
#include "lcd.h"

/* ---- 12 Curated RGB565 palettes (6 dark + 6 light) ------------------------------------------- */
static const ui_custom_theme_t UI_CUSTOM_RO custom_themes[UI_CTHEME_COUNT] = {
    /* 6 Dark themes */
    {
        "Obsidian Cyan", false, false,
        UI_RGB565(0x0A, 0x0C, 0x10), UI_RGB565(0x15, 0x19, 0x22),
        UI_RGB565(0x1E, 0x24, 0x33), UI_RGB565(0x2A, 0x32, 0x44),
        UI_RGB565(0x22, 0xD3, 0xEE), UI_RGB565(0xF5, 0x9E, 0x0B), UI_RGB565(0x3B, 0x27, 0x06),
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x7C, 0x87, 0x9C), UI_RGB565(0x3E, 0x46, 0x56),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xF4, 0x3F, 0x5E)
    },
    {
        "Studio Amber", false, false,
        UI_RGB565(0x0C, 0x0A, 0x09), UI_RGB565(0x1A, 0x16, 0x14),
        UI_RGB565(0x26, 0x20, 0x1C), UI_RGB565(0x3B, 0x31, 0x2B),
        UI_RGB565(0xF5, 0x9E, 0x0B), UI_RGB565(0x38, 0xBD, 0xF8), UI_RGB565(0x0C, 0x2D, 0x42),
        UI_RGB565(0xFA, 0xF8, 0xF5), UI_RGB565(0x9A, 0x8F, 0x86), UI_RGB565(0x4A, 0x40, 0x3A),
        UI_RGB565(0x22, 0xC5, 0x5E), UI_RGB565(0xEF, 0x44, 0x44)
    },
    {
        "OLED Mono", false, true,
        UI_RGB565(0x00, 0x00, 0x00), UI_RGB565(0x11, 0x11, 0x11),
        UI_RGB565(0x1D, 0x1D, 0x1D), UI_RGB565(0x33, 0x33, 0x33),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0x27, 0x27, 0x2A),
        UI_RGB565(0xFF, 0xFF, 0xFF), UI_RGB565(0x88, 0x88, 0x88), UI_RGB565(0x44, 0x44, 0x44),
        UI_RGB565(0xD4, 0xD4, 0xD8), UI_RGB565(0xF4, 0x3F, 0x5E)
    },
    {
        "Emerald Stage", false, false,
        UI_RGB565(0x07, 0x0D, 0x0B), UI_RGB565(0x11, 0x1E, 0x19),
        UI_RGB565(0x19, 0x2B, 0x24), UI_RGB565(0x26, 0x42, 0x37),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x3D, 0x2E, 0x06),
        UI_RGB565(0xEC, 0xFD, 0xF5), UI_RGB565(0x6E, 0x93, 0x85), UI_RGB565(0x34, 0x4D, 0x43),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Crimson Night", false, false,
        UI_RGB565(0x0B, 0x07, 0x09), UI_RGB565(0x17, 0x0E, 0x12),
        UI_RGB565(0x24, 0x16, 0x1D), UI_RGB565(0x3E, 0x25, 0x31),
        UI_RGB565(0xF4, 0x3F, 0x5E), UI_RGB565(0xFB, 0x92, 0x3C), UI_RGB565(0x38, 0x1A, 0x09),
        UI_RGB565(0xFC, 0xE7, 0xF3), UI_RGB565(0xA6, 0x7C, 0x8E), UI_RGB565(0x4D, 0x33, 0x3F),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Nordic Slate", false, false,
        UI_RGB565(0x11, 0x16, 0x1F), UI_RGB565(0x1A, 0x22, 0x30),
        UI_RGB565(0x24, 0x2E, 0x40), UI_RGB565(0x36, 0x44, 0x5C),
        UI_RGB565(0x7D, 0xD3, 0xFC), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x36, 0x2B, 0x10),
        UI_RGB565(0xE8, 0xEF, 0xF7), UI_RGB565(0x8F, 0xA1, 0xB8), UI_RGB565(0x4A, 0x58, 0x70),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xF8, 0x71, 0x71)
    },
    /* 6 Light themes */
    {
        "Daylight Pure", true, false,
        UI_RGB565(0xF8, 0xFA, 0xFC), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xE2, 0xE8, 0xF0), UI_RGB565(0x94, 0xA3, 0xB8),
        UI_RGB565(0x02, 0x84, 0xC7), UI_RGB565(0xD9, 0x77, 0x06), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x0F, 0x17, 0x2A), UI_RGB565(0x47, 0x55, 0x69), UI_RGB565(0x94, 0xA3, 0xB8),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Tweed Paper", true, false,
        UI_RGB565(0xF5, 0xEF, 0xE4), UI_RGB565(0xFC, 0xF9, 0xF2),
        UI_RGB565(0xEA, 0xE0, 0xCE), UI_RGB565(0xC2, 0xB2, 0x98),
        UI_RGB565(0xB4, 0x53, 0x09), UI_RGB565(0x0F, 0x76, 0x6E), UI_RGB565(0xCC, 0xFB, 0xF1),
        UI_RGB565(0x29, 0x1F, 0x16), UI_RGB565(0x6E, 0x5E, 0x4E), UI_RGB565(0xA8, 0x97, 0x82),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Braun Lab", true, false,
        UI_RGB565(0xE9, 0xED, 0xF2), UI_RGB565(0xF6, 0xF8, 0xFA),
        UI_RGB565(0xDC, 0xE2, 0xEA), UI_RGB565(0xAE, 0xB8, 0xC6),
        UI_RGB565(0xEA, 0x58, 0x0C), UI_RGB565(0x02, 0x84, 0xC7), UI_RGB565(0xE0, 0xF2, 0xFE),
        UI_RGB565(0x18, 0x1C, 0x22), UI_RGB565(0x5B, 0x65, 0x74), UI_RGB565(0x97, 0xA2, 0xB2),
        UI_RGB565(0x16, 0xA3, 0x4A), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Retro LCD", true, false,
        UI_RGB565(0xD8, 0xE2, 0xD0), UI_RGB565(0xE4, 0xEC, 0xDD),
        UI_RGB565(0xC6, 0xD4, 0xBC), UI_RGB565(0x89, 0x9E, 0x7F),
        UI_RGB565(0x16, 0x65, 0x34), UI_RGB565(0xB4, 0x53, 0x09), UI_RGB565(0xED, 0xE2, 0xC8),
        UI_RGB565(0x14, 0x22, 0x16), UI_RGB565(0x45, 0x5C, 0x47), UI_RGB565(0x7F, 0x94, 0x7E),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Solarized Light", true, false,
        UI_RGB565(0xFD, 0xF6, 0xE3), UI_RGB565(0xEE, 0xE8, 0xD5),
        UI_RGB565(0xE4, 0xDD, 0xC8), UI_RGB565(0xB8, 0xB0, 0x9C),
        UI_RGB565(0x26, 0x8B, 0xD2), UI_RGB565(0xCB, 0x4B, 0x16), UI_RGB565(0xF6, 0xE2, 0xD3),
        UI_RGB565(0x07, 0x36, 0x42), UI_RGB565(0x58, 0x6E, 0x75), UI_RGB565(0x93, 0xA1, 0xA1),
        UI_RGB565(0x2A, 0xA1, 0x98), UI_RGB565(0xDC, 0x32, 0x2F)
    },
    {
        "E-Ink Mono", true, true,
        UI_RGB565(0xF4, 0xF4, 0xF5), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xE4, 0xE4, 0xE7), UI_RGB565(0xA1, 0xA1, 0xAA),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x27, 0x27, 0x2A), UI_RGB565(0xE4, 0xE4, 0xE7),
        UI_RGB565(0x09, 0x09, 0x0B), UI_RGB565(0x52, 0x52, 0x5B), UI_RGB565(0xA1, 0xA1, 0xAA),
        UI_RGB565(0x18, 0x18, 0x1B), UI_RGB565(0xDC, 0x26, 0x26)
    }
};

/* ---- 5x7 crisp bitmap font (ASCII 0x20..0x5F, 5 vertical column masks of 7 bits) --------------- */
static const uint8_t UI_CUSTOM_RO font5x7[64][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, /* ' ' */
    {0x00, 0x00, 0x5F, 0x00, 0x00}, /* '!' */
    {0x00, 0x07, 0x00, 0x07, 0x00}, /* '"' */
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, /* '#' */
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, /* '$' */
    {0x23, 0x13, 0x08, 0x64, 0x62}, /* '%' */
    {0x36, 0x49, 0x55, 0x22, 0x50}, /* '&' */
    {0x00, 0x05, 0x03, 0x00, 0x00}, /* '\'' */
    {0x00, 0x1C, 0x22, 0x41, 0x00}, /* '(' */
    {0x00, 0x41, 0x22, 0x1C, 0x00}, /* ')' */
    {0x14, 0x08, 0x3E, 0x08, 0x14}, /* '*' */
    {0x08, 0x08, 0x3E, 0x08, 0x08}, /* '+' */
    {0x00, 0x50, 0x30, 0x00, 0x00}, /* ',' */
    {0x08, 0x08, 0x08, 0x08, 0x08}, /* '-' */
    {0x00, 0x60, 0x60, 0x00, 0x00}, /* '.' */
    {0x20, 0x10, 0x08, 0x04, 0x02}, /* '/' */
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, /* '0' */
    {0x00, 0x42, 0x7F, 0x40, 0x00}, /* '1' */
    {0x42, 0x61, 0x51, 0x49, 0x46}, /* '2' */
    {0x21, 0x41, 0x45, 0x4B, 0x31}, /* '3' */
    {0x18, 0x14, 0x12, 0x7F, 0x10}, /* '4' */
    {0x27, 0x45, 0x45, 0x45, 0x39}, /* '5' */
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, /* '6' */
    {0x01, 0x71, 0x09, 0x05, 0x03}, /* '7' */
    {0x36, 0x49, 0x49, 0x49, 0x36}, /* '8' */
    {0x06, 0x49, 0x49, 0x29, 0x1E}, /* '9' */
    {0x00, 0x36, 0x36, 0x00, 0x00}, /* ':' */
    {0x00, 0x56, 0x36, 0x00, 0x00}, /* ';' */
    {0x08, 0x14, 0x22, 0x41, 0x00}, /* '<' */
    {0x14, 0x14, 0x14, 0x14, 0x14}, /* '=' */
    {0x00, 0x41, 0x22, 0x14, 0x08}, /* '>' */
    {0x02, 0x01, 0x51, 0x09, 0x06}, /* '?' */
    {0x32, 0x49, 0x79, 0x41, 0x3E}, /* '@' */
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, /* 'A' */
    {0x7F, 0x49, 0x49, 0x49, 0x36}, /* 'B' */
    {0x3E, 0x41, 0x41, 0x41, 0x22}, /* 'C' */
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, /* 'D' */
    {0x7F, 0x49, 0x49, 0x49, 0x41}, /* 'E' */
    {0x7F, 0x09, 0x09, 0x09, 0x01}, /* 'F' */
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, /* 'G' */
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, /* 'H' */
    {0x00, 0x41, 0x7F, 0x41, 0x00}, /* 'I' */
    {0x20, 0x40, 0x41, 0x3F, 0x01}, /* 'J' */
    {0x7F, 0x08, 0x14, 0x22, 0x41}, /* 'K' */
    {0x7F, 0x40, 0x40, 0x40, 0x40}, /* 'L' */
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, /* 'M' */
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, /* 'N' */
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, /* 'O' */
    {0x7F, 0x09, 0x09, 0x09, 0x06}, /* 'P' */
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, /* 'Q' */
    {0x7F, 0x09, 0x19, 0x29, 0x46}, /* 'R' */
    {0x46, 0x49, 0x49, 0x49, 0x31}, /* 'S' */
    {0x01, 0x01, 0x7F, 0x01, 0x01}, /* 'T' */
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, /* 'U' */
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, /* 'V' */
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, /* 'W' */
    {0x63, 0x14, 0x08, 0x14, 0x63}, /* 'X' */
    {0x07, 0x08, 0x70, 0x08, 0x07}, /* 'Y' */
    {0x61, 0x51, 0x49, 0x45, 0x43}, /* 'Z' */
    {0x00, 0x7F, 0x41, 0x41, 0x00}, /* '[' */
    {0x02, 0x04, 0x08, 0x10, 0x20}, /* '\\' */
    {0x00, 0x41, 0x41, 0x7F, 0x00}, /* ']' */
    {0x04, 0x02, 0x01, 0x02, 0x04}, /* '^' */
    {0x40, 0x40, 0x40, 0x40, 0x40}  /* '_' */
};
static const uint8_t UI_CUSTOM_RO glyph_x_lower[5] = {0x44, 0x28, 0x10, 0x28, 0x44}; /* 'x' (2x, 4x12) */
static const uint8_t UI_CUSTOM_RO glyph_pipe[5]    = {0x00, 0x00, 0x7F, 0x00, 0x00}; /* '|' */

/* ---- 14x14 1-bit block icons (MSB bit 13 = column 0, bit 0 = column 13) ----------------------- */
static const uint16_t UI_CUSTOM_RO icons14[UI_CICON_COUNT][14] = {
    /* GAT */
    {0x0000, 0x00C0, 0x00C0, 0x03F0, 0x04C8, 0x08C4, 0x1F3E, 0x08C4, 0x04C8, 0x03F0, 0x00C0, 0x00C0, 0x0000, 0x0000},
    /* OD */
    {0x0000, 0x07F8, 0x0804, 0x0B34, 0x0804, 0x0FFC, 0x0804, 0x09E4, 0x09E4, 0x0804, 0x07F8, 0x0000, 0x0000, 0x0000},
    /* NAM */
    {0x0000, 0x1FFE, 0x1002, 0x173A, 0x152A, 0x173A, 0x1002, 0x1FFE, 0x16DA, 0x1002, 0x1FFE, 0x0C0C, 0x0000, 0x0000},
    /* CAB */
    {0x0000, 0x0FFC, 0x0804, 0x0BF4, 0x0A14, 0x0AD4, 0x0AD4, 0x0A14, 0x0BF4, 0x0804, 0x0FFC, 0x0618, 0x0000, 0x0000},
    /* EQ */
    {0x0000, 0x0888, 0x0888, 0x1C88, 0x089C, 0x0888, 0x09C8, 0x0888, 0x0888, 0x0888, 0x0000, 0x0000, 0x0000, 0x0000},
    /* MOD */
    {0x0000, 0x0000, 0x0700, 0x0880, 0x1040, 0x2022, 0x0014, 0x000C, 0x0000, 0x0700, 0x0880, 0x1042, 0x003C, 0x0000},
    /* DLY */
    {0x0000, 0x0300, 0x0480, 0x0848, 0x0844, 0x0852, 0x0852, 0x0844, 0x0848, 0x0480, 0x0300, 0x0000, 0x0000, 0x0000},
    /* RVB */
    {0x0000, 0x01E0, 0x0618, 0x09E4, 0x1212, 0x14C9, 0x1529, 0x14C9, 0x1212, 0x09E4, 0x0618, 0x01E0, 0x0000, 0x0000},
    /* WAH */
    {0x0000, 0x0000, 0x001C, 0x0074, 0x01C8, 0x0710, 0x1C20, 0x1040, 0x1FFE, 0x0804, 0x0FFC, 0x0000, 0x0000, 0x0000},
    /* SPL */
    {0x0000, 0x0000, 0x007E, 0x00C0, 0x0180, 0x0300, 0x1E00, 0x1E00, 0x0300, 0x0180, 0x00C0, 0x007E, 0x0000, 0x0000}
};

/* ---- 8x8 1-bit status icons (MSB bit 7 = column 0, bit 0 = column 7) --------------------------- */
const uint8_t UI_CUSTOM_RO icon8_bt[8]  = {0x10, 0x18, 0x54, 0x38, 0x38, 0x54, 0x18, 0x10};
const uint8_t UI_CUSTOM_RO icon8_usb[8] = {0x10, 0x38, 0x12, 0x52, 0x56, 0x30, 0x10, 0x38};
const uint8_t UI_CUSTOM_RO icon8_bat[8] = {0x00, 0x7E, 0x43, 0x7B, 0x7B, 0x43, 0x7E, 0x00};

/* ---- Off-screen RGB565 backbuffer in SDRAM (supports in-place integer dimming) ----------------- */
static uint16_t custom_fb[UI_CUSTOM_W * UI_CUSTOM_H] UI_CUSTOM_SDRAM;
static uint32_t band_sums[UI_CUSTOM_H / LCD_BAND] UI_CUSTOM_OCRAM;

/* ---- Tiny freestanding string & number helpers ------------------------------------------------- */
UI_CUSTOM_FN int c_strlen(const char *s)
{
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

UI_CUSTOM_FN char *c_put(char *o, const char *s)
{
    if (s) {
        while (*s) *o++ = *s++;
    }
    *o = '\0';
    return o;
}

UI_CUSTOM_FN char *c_put_u(char *o, uint32_t v)
{
    char tmp[11];
    int n = 0;
    do {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v);
    while (n) *o++ = tmp[--n];
    *o = '\0';
    return o;
}

UI_CUSTOM_FN char *c_put_pad2(char *o, uint32_t v)
{
    if (v >= 100u) *o++ = (char)('0' + ((v / 100u) % 10u));
    *o++ = (char)('0' + ((v / 10u) % 10u));
    *o++ = (char)('0' + (v % 10u));
    *o = '\0';
    return o;
}

/* ---- Crisp RGB565 framebuffer primitives ------------------------------------------------------- */
UI_CUSTOM_FN void fb_px(uint16_t *fb, int x, int y, uint16_t c)
{
    if ((unsigned)x < UI_CUSTOM_W && (unsigned)y < UI_CUSTOM_H)
        fb[y * UI_CUSTOM_W + x] = c;
}

UI_CUSTOM_FN void fb_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
{
    int x1 = x < 0 ? 0 : x;
    int y1 = y < 0 ? 0 : y;
    int x2 = x + w > UI_CUSTOM_W ? UI_CUSTOM_W : x + w;
    int y2 = y + h > UI_CUSTOM_H ? UI_CUSTOM_H : y + h;
    if (x1 >= x2 || y1 >= y2) return;
    for (int py = y1; py < y2; py++) {
        uint16_t *row = fb + py * UI_CUSTOM_W;
        for (int px = x1; px < x2; px++)
            row[px] = c;
    }
}

UI_CUSTOM_FN void fb_hline(uint16_t *fb, int x, int y, int w, uint16_t c)
{
    fb_fill_rect(fb, x, y, w, 1, c);
}

UI_CUSTOM_FN void fb_vline(uint16_t *fb, int x, int y, int h, uint16_t c)
{
    fb_fill_rect(fb, x, y, 1, h, c);
}

/* Exact pixel-for-pixel mirror of fillRoundRect / drawRoundRect from the user's HTML simulator */
UI_CUSTOM_COLD void fb_fill_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c)
{
    if (w <= 0 || h <= 0) return;
    int m = (w < h ? w : h) / 2;
    if (r > m) r = m;
    if (r <= 0) {
        fb_fill_rect(fb, x, y, w, h, c);
        return;
    }
    fb_fill_rect(fb, x + r, y, w - 2 * r, h, c);
    fb_fill_rect(fb, x, y + r, r, h - 2 * r, c);
    fb_fill_rect(fb, x + w - r, y + r, r, h - 2 * r, c);
    for (int dy = 0; dy < r; dy++) {
        for (int dx = 0; dx < r; dx++) {
            if ((r - 1 - dx) * (r - 1 - dx) + (r - 1 - dy) * (r - 1 - dy) <= r * r - r) {
                fb_px(fb, x + dx, y + dy, c);
                fb_px(fb, x + w - 1 - dx, y + dy, c);
                fb_px(fb, x + dx, y + h - 1 - dy, c);
                fb_px(fb, x + w - 1 - dx, y + h - 1 - dy, c);
            }
        }
    }
}

UI_CUSTOM_COLD void fb_draw_rrect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t c, int thick)
{
    if (w <= 0 || h <= 0 || thick <= 0) return;
    for (int t = 0; t < thick; t++) {
        int tx = x + t, ty = y + t, tw = w - 2 * t, th = h - 2 * t;
        int tr = r - t;
        if (tr < 0) tr = 0;
        if (tw <= 0 || th <= 0) break;
        int m = (tw < th ? tw : th) / 2;
        if (tr > m) tr = m;
        fb_hline(fb, tx + tr, ty, tw - 2 * tr, c);
        fb_hline(fb, tx + tr, ty + th - 1, tw - 2 * tr, c);
        fb_vline(fb, tx, ty + tr, th - 2 * tr, c);
        fb_vline(fb, tx + tw - 1, ty + tr, th - 2 * tr, c);
        if (tr > 0) {
            fb_px(fb, tx + 1, ty + 1, c);
            fb_px(fb, tx + tw - 2, ty + 1, c);
            fb_px(fb, tx + 1, ty + th - 2, c);
            fb_px(fb, tx + tw - 2, ty + th - 2, c);
        }
    }
}

UI_CUSTOM_FN static const uint8_t *glyph5x7(char ch)
{
    if (ch == 'x') return glyph_x_lower;
    if (ch == '|') return glyph_pipe;
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
    if (ch >= 0x20 && ch <= 0x5F) return font5x7[(int)(ch - 0x20)];
    return font5x7[0];
}

UI_CUSTOM_COLD static void fb_draw_char(uint16_t *fb, int x, int y, char ch, uint16_t c, int scale)
{
    const uint8_t *g = glyph5x7(ch);
    for (int col = 0; col < 5; col++) {
        uint8_t bits = g[col];
        if (!bits) continue;
        for (int row = 0; row < 7; row++) {
            if (bits & (1u << row)) {
                if (scale == 1)
                    fb_px(fb, x + col, y + row, c);
                else
                    fb_fill_rect(fb, x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

UI_CUSTOM_COLD void fb_draw_text_max(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale, int max_px)
{
    if (!s) return;
    int cx = x;
    int gw = 5 * scale;
    for (int i = 0; s[i]; i++) {
        if (max_px > 0 && (cx - x + gw) > max_px) break;
        fb_draw_char(fb, cx, y, s[i], c, scale);
        cx += 6 * scale;
    }
}

UI_CUSTOM_COLD void fb_draw_text(uint16_t *fb, int x, int y, const char *s, uint16_t c, int scale)
{
    fb_draw_text_max(fb, x, y, s, c, scale, 0);
}

UI_CUSTOM_COLD int fb_measure_text(const char *s, int scale)
{
    int n = c_strlen(s);
    return n > 0 ? (n * 6 * scale - scale) : 0;
}

UI_CUSTOM_COLD void fb_draw_text_centered(uint16_t *fb, int cx, int y, const char *s, uint16_t c, int scale)
{
    int tw = fb_measure_text(s, scale);
    fb_draw_text(fb, cx - tw / 2, y, s, c, scale);
}

UI_CUSTOM_COLD void fb_draw_icon8(uint16_t *fb, int x, int y, const uint8_t rows[8], uint16_t c)
{
    for (int r = 0; r < 8; r++) {
        uint8_t bits = rows[r];
        for (int col = 0; col < 8; col++) {
            if (bits & (0x80u >> col))
                fb_px(fb, x + col, y + r, c);
        }
    }
}

UI_CUSTOM_COLD void fb_draw_icon14(uint16_t *fb, int x, int y, uint8_t icon_id, uint16_t c)
{
    if (icon_id >= UI_CICON_COUNT) icon_id = UI_CICON_OD;
    const uint16_t *rows = icons14[icon_id];
    for (int r = 0; r < 14; r++) {
        uint16_t bits = rows[r];
        for (int col = 0; col < 14; col++) {
            if (bits & (0x2000u >> col))
                fb_px(fb, x + col, y + r, c);
        }
    }
}

/* Pure integer RGB565 dimming adapted for both Dark and Light themes */
UI_CUSTOM_FN static void fb_dim_screen(uint16_t *fb, bool is_light)
{
    const uint16_t slate = UI_RGB565(0x1E, 0x29, 0x3B);
    const uint32_t s = ((uint32_t)slate | ((uint32_t)slate << 16)) & 0x07E0F81Fu;
    for (int i = 0; i < UI_CUSTOM_W * UI_CUSTOM_H; i++) {
        uint16_t c = fb[i];
        if (is_light) {
            uint32_t d = ((uint32_t)c | ((uint32_t)c << 16)) & 0x07E0F81Fu;
            uint32_t r = ((d * 17u + s * 15u) >> 5) & 0x07E0F81Fu;
            fb[i] = (uint16_t)(r | (r >> 16));
        } else {
            fb[i] = (uint16_t)(((c >> 2) & 0x39E7u) + ((c >> 3) & 0x18E3u));
        }
    }
}

UI_CUSTOM_FN uint16_t dsp_load_color(uint8_t load, const ui_custom_theme_t *t)
{
    if (load >= 90u) return t->red;
    if (load >= 75u) return t->amber;
    return t->green;
}

UI_CUSTOM_COLD const ui_custom_theme_t *ui_custom_get_theme(uint8_t idx)
{
    if (idx >= UI_CTHEME_COUNT) idx = UI_CTHEME_OBSIDIAN_CYAN;
    return &custom_themes[idx];
}

/* ---- Screen 1: Performance Home (320x240) ------------------------------------------------------ */
UI_CUSTOM_FN static void draw_fs_card(uint16_t *fb, int x, int y, int w, int h, const char *tag,
                         const ui_custom_fs_card_t *fs, const ui_custom_theme_t *t)
{
    fb_fill_rrect(fb, x, y, w, h, 5, t->surface);
    fb_draw_rrect(fb, x, y, w, h, 5, t->border, 1);
    fb_fill_rect(fb, x + 4, y + 1, w - 8, 4, fs->led_color);
    fb_draw_text(fb, x + 10, y + 14, tag, t->muted, 1);
    fb_draw_text_max(fb, x + 36, y + 14, fs->label, t->text, 1, w - 44);
    fb_draw_text_max(fb, x + 10, y + 28, fs->mode, fs->led_color, 1, w - 20);
}

UI_CUSTOM_COLD void ui_render_performance_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                               const ui_custom_theme_t *t)
{
    char buf[24];
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top Bar (y = 0..23) */
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 24, t->surface);
    fb_hline(fb, 0, 23, UI_CUSTOM_W, t->border);

    {
        char *o = buf;
        *o++ = 'P';
        if (st->preset_num > 0) o = c_put_pad2(o, st->preset_num);
        else o = c_put(o, "--");
        *o++ = '/';
        c_put_u(o, st->preset_total ? st->preset_total : 100u);
        int pw = fb_measure_text(buf, 1) + 12;
        if (pw < 54) pw = 54;
        fb_fill_rrect(fb, 6, 4, pw, 15, 3, t->accent);
        fb_draw_text_centered(fb, 6 + pw / 2, 8, buf, t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg, 1);

        o = c_put_u(buf, st->bpm ? st->bpm : 120u);
        c_put(o, " BPM");
        fb_draw_text(fb, 8 + pw + 6, 8, buf, t->muted, 1);
    }

    {
        uint16_t dc = dsp_load_color(st->dsp_load, t);
        int fill_w = (44 * (int)(st->dsp_load > 100u ? 100u : st->dsp_load) + 50) / 100;
        if (st->dsp_load > 0 && fill_w < 2) fill_w = 2;
        fb_draw_text(fb, 130, 8, "DSP", t->muted, 1);
        fb_fill_rrect(fb, 152, 9, 44, 5, 2, t->surface2);
        if (fill_w > 0) fb_fill_rrect(fb, 152, 9, fill_w, 5, 2, dc);
        char *o = c_put_u(buf, st->dsp_load);
        c_put(o, "%");
        fb_draw_text(fb, 200, 8, buf, dc, 1);
    }

    if (st->is_tiny_stomp) {
        bool mfoc = (st->perf_focus == 5u || st->perf_focus == 7u || st->perf_focus == 8u);
        fb_fill_rrect(fb, 232, 4, 34, 15, 3, mfoc ? t->accent : t->surface2);
        if (!mfoc) fb_draw_rrect(fb, 232, 4, 34, 15, 3, t->accent, 1);
        fb_draw_text_centered(fb, 249, 8, "MENU", mfoc ? t->bg : t->accent, 1);
    }

    {
        uint16_t bt_c  = st->bt_connected ? t->accent : t->dim;
        uint16_t usb_c = st->usb_connected ? t->accent : t->muted;
        uint16_t bat_c = st->battery_charging ? t->amber
                       : (st->battery_pct >= 0 && st->battery_pct <= 15) ? t->red
                       : (st->battery_pct < 0) ? t->muted : t->green;
        fb_draw_icon8(fb, 272, 8, icon8_bt, bt_c);
        fb_draw_icon8(fb, 286, 8, icon8_usb, usb_c);
        fb_draw_icon8(fb, 302, 8, icon8_bat, bat_c);
    }

    /* 2. Hero Area (y = 26..108) */
    if (st->preset_num >= 100u) {
        c_put_u(buf, st->preset_num);
        fb_draw_text(fb, 8, 43, buf, t->accent, 4);
    } else {
        if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
        else c_put(buf, "--");
        fb_draw_text(fb, 12, 36, buf, t->accent, 6);
    }

    if (st->perf_focus == 1u || st->perf_focus == 4u)
        fb_draw_rrect(fb, 100, 30, 214, 58, 4, t->accent, 1);

    fb_draw_text_max(fb, 104, 34, st->name_line1, t->text, 3, 208);
    fb_draw_text_max(fb, 104, 62, st->name_line2, t->text, 3, 208);
    if (st->preset_edited) {
        int l1w = fb_measure_text(st->name_line1, 3);
        int sx = 104 + (l1w < 194 ? l1w + 4 : 194);
        fb_draw_char(fb, sx, 34, '*', t->accent, 2);
    }
    fb_draw_text_max(fb, 104, 92, st->subtitle, t->muted, 1, 210);

    /* 3. Scenes Strip (y = 112..144) */
    {
        static const char *const UI_CUSTOM_RO sc_labels[4] = {
            "S1 CLN", "S2 LEAD", "S3 AMB", "S4 SOLO"
        };
        const int sc_w = 72, sc_gap = 6, sc_x0 = 7, sc_y = 112;
        for (int i = 0; i < 4; i++) {
            int sx = sc_x0 + i * (sc_w + sc_gap);
            bool act = ((int)st->active_scene == i);
            if (act) {
                fb_fill_rrect(fb, sx, sc_y, sc_w, 30, 5, t->amber_dark);
                fb_draw_rrect(fb, sx, sc_y, sc_w, 30, 5,
                              (st->perf_focus == 2u || st->perf_focus == 3u) ? t->accent : t->amber, 2);
                fb_fill_rect(fb, sx + 6, sc_y + 13, 4, 4, t->amber);
                fb_draw_text(fb, sx + 14, sc_y + 12, sc_labels[i], t->text, 1);
            } else {
                fb_fill_rrect(fb, sx, sc_y, sc_w, 30, 5, t->surface);
                fb_draw_rrect(fb, sx, sc_y, sc_w, 30, 5, t->border, 1);
                fb_draw_text_centered(fb, sx + sc_w / 2, sc_y + 12, sc_labels[i], t->muted, 1);
            }
        }
    }

    /* 4. Compact Chain Strip (y = 152..182) */
    fb_hline(fb, 8, 166, UI_CUSTOM_W - 16, t->border);
    if (st->perf_focus == 6u)
        fb_draw_rrect(fb, 4, 152, UI_CUSTOM_W - 8, 28, 5, t->accent, 1);

    if (st->block_count == 0) {
        fb_fill_rrect(fb, 110, 156, 100, 20, 4, t->surface);
        fb_draw_rrect(fb, 110, 156, 100, 20, 4, t->dim, 1);
        fb_draw_text_centered(fb, 160, 163, "EMPTY CHAIN", t->dim, 1);
    } else {
        int n = st->block_count > UI_CUSTOM_MAX_BLOCKS ? UI_CUSTOM_MAX_BLOCKS : st->block_count;
        int pill_w = 34, pill_gap = 5;
        if (n > 8) {
            pill_gap = 2;
            pill_w = (306 - (n - 1) * pill_gap) / n;
        }
        int total_w = n * pill_w + (n - 1) * pill_gap;
        int start_x = (n == 8) ? 7 : (UI_CUSTOM_W - total_w) / 2;
        for (int i = 0; i < n; i++) {
            const ui_custom_block_t *b = &st->blocks[i];
            int px = start_x + i * (pill_w + pill_gap);
            int py = 156;
            if (b->active) {
                fb_fill_rrect(fb, px, py, pill_w, 20, 4, b->bg);
                fb_draw_rrect(fb, px, py, pill_w, 20, 4, b->color, 1);
                fb_draw_text_centered(fb, px + pill_w / 2, py + 7, b->id, t->text, 1);
            } else {
                fb_fill_rrect(fb, px, py, pill_w, 20, 4, t->surface);
                fb_draw_rrect(fb, px, py, pill_w, 20, 4, t->dim, 1);
                fb_draw_text_centered(fb, px + pill_w / 2, py + 7, b->id, t->dim, 1);
            }
        }
    }

    /* 5. Dual Footswitch Bar (y = 190..234) */
    draw_fs_card(fb, 8, 190, 148, 42, "FS1", &st->fs[0], t);
    draw_fs_card(fb, 164, 190, 148, 42, "FS2", &st->fs[1], t);

    /* Modal & transient overlays */
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

/* ---- Screen 2: Chain View (320x240) ------------------------------------------------------------ */
UI_CUSTOM_FN static void draw_block_tile(uint16_t *fb, int x, int y, int w, int h, int idx, bool dim_row,
                            const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    const ui_custom_block_t *b = &st->blocks[idx];
    bool is_sel = ((int)st->selected_block == idx);

    if (b->active) {
        fb_fill_rrect(fb, x, y, w, h, 5, dim_row ? t->surface : b->bg);
        fb_draw_rrect(fb, x, y, w, h, 5, dim_row ? t->border : b->color, 1);
    } else {
        fb_fill_rrect(fb, x, y, w, h, 5, t->surface);
        fb_draw_rrect(fb, x, y, w, h, 5, t->dim, 1);
    }

    uint16_t ic_col  = !b->active ? t->dim : (dim_row ? t->muted : b->color);
    uint16_t lbl_col = !b->active ? t->dim : (dim_row ? t->muted : t->text);
    fb_draw_icon14(fb, x + (w - 14) / 2, y + 5, b->icon, ic_col);
    fb_draw_text_centered(fb, x + w / 2, y + h - 12, b->id, lbl_col, 1);

    if (is_sel) {
        uint16_t ring = st->moving_block ? t->accent : t->text;
        fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, 6, ring, 2);
    }
}

UI_CUSTOM_FN static void render_fixed_or_linear_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                           const ui_custom_theme_t *t)
{
    int n = st->block_count;
    uint16_t wire = t->muted;

    if (n == 0) {
        fb_fill_rrect(fb, 64, 76, 192, 34, 5, t->surface);
        fb_draw_rrect(fb, 64, 76, 192, 34, 5, t->border, 1);
        fb_draw_text_centered(fb, 160, 90, "EMPTY CHAIN (+ TO ADD)", t->muted, 1);
        return;
    }

    /* Reference 8-block 2x4 snake layout */
    if (!st->free_chain && n == 8) {
        static const int UI_CUSTOM_RO fx[4] = {38, 98, 158, 218};
        fb_draw_text(fb, 8, 58, "IN", t->muted, 1);
        fb_hline(fb, 22, 62, 16, wire);
        fb_hline(fb, 72, 62, 26, wire);
        fb_hline(fb, 132, 62, 26, wire);
        fb_hline(fb, 192, 62, 26, wire);

        /* Wrap-around snake wire from Row 1 to Row 2 */
        fb_hline(fb, 252, 62, 20, wire);
        fb_vline(fb, 272, 62, 30, wire);
        fb_hline(fb, 26, 92, 246, wire);
        fb_vline(fb, 26, 92, 30, wire);
        fb_hline(fb, 26, 122, 12, wire);

        fb_hline(fb, 72, 122, 26, wire);
        fb_hline(fb, 132, 122, 26, wire);
        fb_hline(fb, 192, 122, 26, wire);
        fb_hline(fb, 252, 122, 22, wire);
        fb_draw_text(fb, 278, 118, "OUT", t->muted, 1);

        for (int i = 0; i < 4; i++) draw_block_tile(fb, fx[i], 44, 34, 36, i, false, st, t);
        for (int i = 0; i < 4; i++) draw_block_tile(fb, fx[i], 104, 34, 36, 4 + i, false, st, t);
        return;
    }

    /* Single centered row for 1..4 blocks */
    if (n <= 4) {
        int tw = 34, gap = 22;
        int span = n * tw + (n - 1) * gap;
        int x0 = (UI_CUSTOM_W - span) / 2;
        fb_draw_text(fb, x0 - 24, 88, "IN", t->muted, 1);
        fb_hline(fb, x0 - 10, 92, 10, wire);
        for (int i = 0; i < n; i++) {
            int bx = x0 + i * (tw + gap);
            if (i + 1 < n) fb_hline(fb, bx + tw, 92, gap, wire);
            draw_block_tile(fb, bx, 74, tw, 36, i, false, st, t);
        }
        fb_hline(fb, x0 + span, 92, 10, wire);
        fb_draw_text(fb, x0 + span + 13, 88, "OUT", t->muted, 1);
        return;
    }

    /* Two-row adaptive snake layout for 5..12 blocks */
    int cols = (n + 1) / 2;
    if (cols < 4) cols = 4;
    int tw = (cols <= 4) ? 34 : (cols == 5 ? 32 : 28);
    int avail = 236;
    int gap = cols > 1 ? (avail - cols * tw) / (cols - 1) : 0;
    int r1 = cols < n ? cols : n;
    int r2 = n - r1;
    int x0 = 38;

    fb_draw_text(fb, 8, 58, "IN", t->muted, 1);
    fb_hline(fb, 22, 62, x0 - 22, wire);
    for (int i = 0; i < r1; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r1) fb_hline(fb, bx + tw, 62, gap, wire);
        draw_block_tile(fb, bx, 44, tw, 36, i, false, st, t);
    }
    int r1_end = x0 + (r1 - 1) * (tw + gap) + tw;
    int turn_x = r1_end + 14;
    if (turn_x > 306) turn_x = 306;
    fb_hline(fb, r1_end, 62, turn_x - r1_end, wire);
    fb_vline(fb, turn_x, 62, 30, wire);
    fb_hline(fb, 26, 92, turn_x - 26, wire);
    fb_vline(fb, 26, 92, 30, wire);
    fb_hline(fb, 26, 122, x0 - 26, wire);

    for (int i = 0; i < r2; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r2) fb_hline(fb, bx + tw, 122, gap, wire);
        draw_block_tile(fb, bx, 104, tw, 36, r1 + i, false, st, t);
    }
    int r2_end = x0 + (r2 > 0 ? (r2 - 1) * (tw + gap) + tw : 0);
    fb_hline(fb, r2_end, 122, 14, wire);
    fb_draw_text(fb, r2_end + 18, 118, r2_end + 38 <= 316 ? "OUT" : "O", t->muted, 1);
}

UI_CUSTOM_FN static void render_free_split_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                      const ui_custom_theme_t *t)
{
    int pre_idx[UI_CUSTOM_MAX_BLOCKS], rowa_idx[UI_CUSTOM_MAX_BLOCKS];
    int rowb_idx[UI_CUSTOM_MAX_BLOCKS], post_idx[UI_CUSTOM_MAX_BLOCKS];
    int npre = 0, na = 0, nb = 0, npost = 0;

    for (int i = 0; i < st->block_count; i++) {
        const ui_custom_block_t *b = &st->blocks[i];
        if (b->lane == 1u) rowa_idx[na++] = i;
        else if (b->lane == 2u) rowb_idx[nb++] = i;
        else if (b->is_post) post_idx[npost++] = i;
        else pre_idx[npre++] = i;
    }

    bool row_b_focused = (st->selected_block >= 0 &&
                          st->selected_block < st->block_count &&
                          st->blocks[st->selected_block].lane == 2u);
    bool dim_a = !st->split_active || row_b_focused;
    bool dim_b = !st->split_active || !row_b_focused;

    uint16_t wire_main = t->muted;
    uint16_t wire_a    = dim_a ? t->border : t->muted;
    uint16_t wire_b    = dim_b ? t->border : t->muted;

    /* Exact reference coordinates when <= 2 pre, <= 2 per parallel row, <= 2 post */
    int npar = na > nb ? na : (nb > 0 ? nb : 1);
    int total_cols = npre + npar + npost;
    int tw = 34, gap = 8, fork_gap = 12;
    if (total_cols > 6) {
        tw = total_cols >= 8 ? 26 : 30;
        gap = 4;
        fork_gap = 8;
    }

    int span = total_cols * tw
             + (npre > 1 ? (npre - 1) * gap : 0)
             + (npar > 1 ? (npar - 1) * (tw == 34 ? 10 : gap) : 0)
             + (npost > 1 ? (npost - 1) * gap : 0)
             + (npre > 0 ? fork_gap : 4) + fork_gap + (npost > 0 ? fork_gap : 4) + fork_gap;
    int par_gap = (tw == 34 && total_cols <= 6) ? 10 : gap;
    int x = (npre == 2 && npar == 2 && npost == 2 && tw == 34) ? 24 : (UI_CUSTOM_W - span) / 2 + 6;
    if (x < 18) x = 18;

    fb_draw_text(fb, 4, 88, "IN", t->muted, 1);
    fb_hline(fb, 17, 91, x - 17, wire_main);

    for (int i = 0; i < npre; i++) {
        int bx = x + i * (tw + gap);
        if (i + 1 < npre) fb_hline(fb, bx + tw, 91, gap, wire_main);
        draw_block_tile(fb, bx, 74, tw, 36, pre_idx[i], false, st, t);
    }
    if (npre > 0) {
        int pre_end = x + (npre - 1) * (tw + gap) + tw;
        int split_x = (npre == 2 && npar == 2 && npost == 2 && tw == 34) ? 110 : pre_end + fork_gap;
        fb_hline(fb, pre_end, 91, split_x - pre_end, wire_main);
        x = split_x;
    }

    int split_x = x;
    int par_x0  = split_x + fork_gap;
    int par_end = par_x0 + npar * tw + (npar - 1) * par_gap;
    int mix_x   = (npre == 2 && npar == 2 && npost == 2 && tw == 34) ? 210 : par_end + fork_gap;

    /* Split fork & 3x3 accent node */
    fb_vline(fb, split_x, 62, 61, wire_main);
    fb_hline(fb, split_x, 62, par_x0 - split_x, wire_a);
    fb_hline(fb, split_x, 122, par_x0 - split_x, wire_b);
    fb_fill_rect(fb, split_x - 1, 90, 3, 3, t->accent);

    /* Row A (top) */
    if (na == 0) {
        fb_hline(fb, par_x0, 62, mix_x - par_x0, wire_a);
    } else {
        for (int i = 0; i < na; i++) {
            int bx = par_x0 + i * (tw + par_gap);
            if (i + 1 < na) fb_hline(fb, bx + tw, 62, par_gap, wire_a);
            draw_block_tile(fb, bx, 44, tw, 36, rowa_idx[i], dim_a, st, t);
        }
        int end_a = par_x0 + (na - 1) * (tw + par_gap) + tw;
        fb_hline(fb, end_a, 62, mix_x - end_a, wire_a);
    }

    /* Row B (bottom) */
    if (nb == 0) {
        fb_hline(fb, par_x0, 122, mix_x - par_x0, wire_b);
    } else {
        for (int i = 0; i < nb; i++) {
            int bx = par_x0 + i * (tw + par_gap);
            if (i + 1 < nb) fb_hline(fb, bx + tw, 122, par_gap, wire_b);
            draw_block_tile(fb, bx, 104, tw, 36, rowb_idx[i], dim_b, st, t);
        }
        int end_b = par_x0 + (nb - 1) * (tw + par_gap) + tw;
        fb_hline(fb, end_b, 122, mix_x - end_b, wire_b);
    }

    /* Mix merge & 3x3 accent node */
    fb_vline(fb, mix_x, 62, 61, wire_main);
    fb_fill_rect(fb, mix_x - 1, 90, 3, 3, t->accent);

    int post_x0 = mix_x + fork_gap;
    if (npost > 0) {
        fb_hline(fb, mix_x, 91, post_x0 - mix_x, wire_main);
        for (int i = 0; i < npost; i++) {
            int bx = post_x0 + i * (tw + gap);
            if (i + 1 < npost) fb_hline(fb, bx + tw, 91, gap, wire_main);
            draw_block_tile(fb, bx, 74, tw, 36, post_idx[i], false, st, t);
        }
        int post_end = post_x0 + (npost - 1) * (tw + gap) + tw;
        int out_w = (314 - post_end >= 24) ? 7 : 6;
        fb_hline(fb, post_end, 91, out_w, wire_main);
        fb_draw_text(fb, post_end + out_w + 1, 88, (post_end + out_w + 19 <= 318) ? "OUT" : "O", t->muted, 1);
    } else {
        fb_hline(fb, mix_x, 91, 14, wire_main);
        fb_draw_text(fb, mix_x + 17, 88, (mix_x + 35 <= 318) ? "OUT" : "O", t->muted, 1);
    }
}

UI_CUSTOM_COLD void ui_render_chain_view(uint16_t *fb, const ui_custom_home_state_t *st,
                                         const ui_custom_theme_t *t)
{
    char buf[36];
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top Bar (y = 0..23) */
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 24, t->surface);
    fb_hline(fb, 0, 23, UI_CUSTOM_W, t->border);

    {
        char *o = buf;
        *o++ = 'P';
        if (st->preset_num > 0) o = c_put_pad2(o, st->preset_num);
        else o = c_put(o, "--");
        *o++ = ' ';
        c_put(o, st->short_name[0] ? st->short_name : "NO PRESET");
        fb_draw_text_max(fb, 6, 8, buf, t->text, 1, 86);
    }

    {
        static const char *const UI_CUSTOM_RO sc_short[4] = {
            "S1 CLN", "S2 LEAD", "S3 AMB", "S4 SOLO"
        };
        const char *sc = sc_short[st->active_scene & 3u];
        fb_fill_rrect(fb, 96, 4, 48, 15, 3, t->amber_dark);
        fb_draw_rrect(fb, 96, 4, 48, 15, 3, t->amber, 1);
        fb_draw_text_centered(fb, 120, 8, sc, t->amber, 1);
    }

    {
        uint16_t dc = dsp_load_color(st->dsp_load, t);
        int fill_w = (40 * (int)(st->dsp_load > 100u ? 100u : st->dsp_load) + 50) / 100;
        if (st->dsp_load > 0 && fill_w < 2) fill_w = 2;
        fb_fill_rrect(fb, 154, 9, 40, 5, 2, t->surface2);
        if (fill_w > 0) fb_fill_rrect(fb, 154, 9, fill_w, 5, 2, dc);
        char *o = c_put_u(buf, st->dsp_load);
        c_put(o, "%");
        fb_draw_text(fb, 199, 8, buf, dc, 1);
    }

    if (st->is_tiny_stomp) {
        fb_fill_rrect(fb, 236, 4, 36, 15, 3, t->surface2);
        fb_draw_rrect(fb, 236, 4, 36, 15, 3, t->accent, 1);
        fb_draw_text_centered(fb, 254, 8, "MENU", t->accent, 1);
    }

    {
        const char *mstr = st->free_chain ? "FREE" : "FIX";
        fb_fill_rrect(fb, 278, 4, 36, 15, 3, t->surface2);
        fb_draw_rrect(fb, 278, 4, 36, 15, 3, t->accent, 1);
        fb_draw_text_centered(fb, 296, 8, mstr, t->accent, 1);
    }

    /* 2. Routing Canvas (y = 26..162) */
    if (st->free_chain && st->has_split)
        render_free_split_routing(fb, st, t);
    else
        render_fixed_or_linear_routing(fb, st, t);

    /* 3. Selected Block Inspector Card (y = 166..212) */
    fb_fill_rrect(fb, 6, 166, UI_CUSTOM_W - 12, 46, 5, t->surface);
    fb_draw_rrect(fb, 6, 166, UI_CUSTOM_W - 12, 46, 5, t->border, 1);

    if (st->block_count > 0) {
        int sidx = (st->selected_block >= 0 && st->selected_block < st->block_count)
                 ? st->selected_block : 0;
        const ui_custom_block_t *sel = &st->blocks[sidx];
        fb_fill_rect(fb, 7, 170, 3, 38, sel->active ? sel->color : t->dim);

        const char *st_txt = sel->active ? "ON" : "BYPASS";
        int st_w = sel->active ? 26 : 46;
        int st_x = UI_CUSTOM_W - 14 - st_w;

        char *o = c_put(buf, sel->name);
        if (sel->model[0]) {
            o = c_put(o, "  ");
            c_put(o, sel->model);
        }
        fb_draw_text_max(fb, 16, 173, buf, t->text, 1, st_x - 22);

        fb_fill_rrect(fb, st_x, 170, st_w, 13, 3, sel->active ? sel->bg : t->surface2);
        fb_draw_rrect(fb, st_x, 170, st_w, 13, 3, sel->active ? sel->color : t->dim, 1);
        fb_draw_text_centered(fb, st_x + st_w / 2, 173, st_txt, sel->active ? sel->color : t->muted, 1);

        for (int p = 0; p < 3; p++) {
            const ui_custom_param_t *prm = &sel->params[p];
            int px = 16 + p * 98;
            if (prm->valid) {
                o = c_put(buf, prm->label);
                *o++ = ' ';
                c_put(o, prm->value);
                fb_draw_text_max(fb, px, 188, buf, t->muted, 1, 86);
                fb_fill_rrect(fb, px, 199, 86, 5, 2, t->surface2);
                int pw = (86 * (int)(prm->pct > 100u ? 100u : prm->pct) + 50) / 100;
                if (pw < 2) pw = 2;
                fb_fill_rrect(fb, px, 199, pw, 5, 2, sel->active ? sel->color : t->dim);
            } else {
                fb_draw_text(fb, px, 188, "---", t->dim, 1);
                fb_fill_rrect(fb, px, 199, 86, 5, 2, t->surface2);
            }
        }
    } else {
        fb_fill_rect(fb, 7, 170, 3, 38, t->dim);
        fb_draw_text(fb, 16, 173, "NO BLOCK SELECTED", t->muted, 1);
        fb_draw_text(fb, 16, 190, "USE + TO ADD BLOCKS TO FREE CHAIN", t->dim, 1);
    }

    /* 4. Bottom Context Hint Bar (y = 218..239) */
    fb_fill_rect(fb, 0, 218, UI_CUSTOM_W, 22, t->surface);
    fb_hline(fb, 0, 218, UI_CUSTOM_W, t->border);
    {
        const char *hint = st->moving_block
            ? "[ENC] MOVE  [CLK] PLACE  [HOME] CANCEL"
            : (st->is_tiny_stomp
                ? "[ENC] EDIT  [2x] BYPASS  [HOLD] BACK"
                : "[HOME] PERF  [ENC] EDIT  [HOLD] BYPASS");
        fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 226, hint, t->muted, 1);
    }

    /* Modal & transient overlays */
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

/* ---- RGB565 Modal & Transient Overlays (pure integer arithmetic, zero heap) -------------------- */
UI_CUSTOM_COLD void ui_draw_floating_menu(uint16_t *fb, const ui_custom_home_state_t *st,
                                          const ui_custom_theme_t *t)
{
    static const char *const UI_CUSTOM_RO items[6] = {
        "SAVE PRESET", "TUNER", "LOOPER", "DRUM MACHINE", "MIXER & OUT", "CHAIN MODE"
    };
    fb_dim_screen(fb, t->is_light);

    const int mx = 54, my = 34, mw = 212, mh = 172;
    fb_fill_rrect(fb, mx, my, mw, mh, 6, t->surface);
    fb_draw_rrect(fb, mx, my, mw, mh, 6, t->accent, 2);

    fb_draw_text(fb, mx + 10, my + 9, "QUICK MENU", t->accent, 1);
    const char *hw = st->is_tiny_stomp ? "TINY" : "DUAL";
    fb_fill_rrect(fb, mx + mw - 42, my + 6, 32, 13, 3, t->surface2);
    fb_draw_rrect(fb, mx + mw - 42, my + 6, 32, 13, 3, t->border, 1);
    fb_draw_text_centered(fb, mx + mw - 26, my + 9, hw, t->muted, 1);
    fb_hline(fb, mx + 6, my + 23, mw - 12, t->border);

    for (int i = 0; i < 6; i++) {
        int rx = mx + 8;
        int ry = my + 28 + i * 21;
        int rw = mw - 16;
        int rh = 19;
        bool sel = ((int)st->menu_idx == i);

        if (sel) {
            fb_fill_rrect(fb, rx, ry, rw, rh, 4, t->surface2);
            fb_draw_rrect(fb, rx, ry, rw, rh, 4, t->accent, 1);
            fb_fill_rect(fb, rx + 1, ry + 3, 2, rh - 6, t->accent);
        }
        fb_draw_text(fb, rx + 8, ry + 6, items[i], sel ? t->text : t->muted, 1);

        const char *pill = st->menu_pills[i];
        if (pill[0]) {
            int pw = fb_measure_text(pill, 1) + 10;
            int px = rx + rw - pw - 5;
            fb_fill_rrect(fb, px, ry + 3, pw, 13, 3, sel ? t->bg : t->surface2);
            fb_draw_rrect(fb, px, ry + 3, pw, 13, 3, sel ? t->accent : t->border, 1);
            fb_draw_text_centered(fb, px + pw / 2, ry + 6, pill, sel ? t->accent : t->dim, 1);
        }
    }

    fb_hline(fb, mx + 6, my + mh - 18, mw - 12, t->border);
    fb_draw_text_centered(fb, mx + mw / 2, my + mh - 12, "[CLK] OK  [ESC/HOLD] BACK", t->muted, 1);
}

UI_CUSTOM_COLD void ui_draw_popup_toast(uint16_t *fb, const ui_custom_home_state_t *st,
                                        const ui_custom_theme_t *t)
{
    if (!st->popup_text[0]) return;
    uint16_t border_col = t->accent;
    switch (st->popup_level) {
    case UI_CTOAST_GREEN: border_col = t->green; break;
    case UI_CTOAST_AMBER: border_col = t->amber; break;
    case UI_CTOAST_RED:   border_col = t->red;   break;
    case UI_CTOAST_MUTED: border_col = t->muted; break;
    default:              border_col = t->accent; break;
    }

    int pw = fb_measure_text(st->popup_text, 1) + 22;
    if (pw > UI_CUSTOM_W - 16) pw = UI_CUSTOM_W - 16;
    int ph = 18;
    int px = (UI_CUSTOM_W - pw) / 2;
    int py = 28;

    fb_fill_rrect(fb, px, py, pw, ph, 4, t->surface2);
    fb_draw_rrect(fb, px, py, pw, ph, 4, border_col, 1);
    fb_fill_rect(fb, px + 6, py + 7, 4, 4, border_col);
    fb_draw_text_max(fb, px + 14, py + 6, st->popup_text, t->text, 1, pw - 18);
}

UI_CUSTOM_COLD void ui_draw_hold_overlay(uint16_t *fb, const ui_custom_home_state_t *st,
                                         const ui_custom_theme_t *t)
{
    if (st->hold_pct == 0) return;
    const int ow = 160, oh = 42;
    const int ox = (UI_CUSTOM_W - ow) / 2;
    const int oy = (UI_CUSTOM_H - oh) / 2;
    const char *lbl = st->hold_label[0] ? st->hold_label : "HOLD: BACK";

    fb_fill_rrect(fb, ox, oy, ow, oh, 6, t->surface2);
    fb_draw_rrect(fb, ox, oy, ow, oh, 6, t->amber, 2);
    fb_draw_text_centered(fb, UI_CUSTOM_W / 2, oy + 10, lbl, t->text, 1);

    int bar_w = ow - 32;
    int pct = st->hold_pct > 100u ? 100 : (int)st->hold_pct;
    int fill_w = (bar_w * pct + 50) / 100;
    if (fill_w < 2) fill_w = 2;
    fb_fill_rrect(fb, ox + 16, oy + 24, bar_w, 8, 3, t->bg);
    fb_fill_rrect(fb, ox + 16, oy + 24, fill_w, 8, 3, t->amber);
}

/* Flush only changed 8-line bands through lcd_window / lcd_put so DMA dirty-band tracking on the
 * real ST7789V panel, Unicorn's panel verifier and desktop ui_preview all stay synchronised. */
UI_CUSTOM_FN static uint32_t hash_band(const uint16_t *p)
{
    const uint32_t *w = (const uint32_t *)p;
    uint32_t h = 2166136261u;
    for (int i = 0; i < (LCD_BAND * UI_CUSTOM_W) / 2; i++)
        h = (h ^ w[i]) * 16777619u;
    return h ? h : 1u;
}

UI_CUSTOM_COLD uint16_t *ui_custom_framebuffer(void)
{
    return custom_fb;
}

UI_CUSTOM_COLD void ui_custom_flush(bool force_full)
{
    const int nbands = UI_CUSTOM_H / LCD_BAND;
    for (int b = 0; b < nbands; b++) {
        const uint16_t *src = custom_fb + b * LCD_BAND * UI_CUSTOM_W;
        uint32_t sum = hash_band(src);
        if (force_full || band_sums[b] != sum) {
            band_sums[b] = sum;
            lcd_window(0, b * LCD_BAND, UI_CUSTOM_W, LCD_BAND);
            for (int i = 0; i < LCD_BAND * UI_CUSTOM_W; i++)
                lcd_put(src[i]);
        }
    }
}

UI_CUSTOM_COLD void ui_custom_present(const ui_custom_home_state_t *st, bool force_full)
{
    const ui_custom_theme_t *t = ui_custom_get_theme(st->theme_idx);
    if (st->chain_view)
        ui_render_chain_view(custom_fb, st, t);
    else
        ui_render_performance_home(custom_fb, st, t);
    ui_custom_flush(force_full);
}
