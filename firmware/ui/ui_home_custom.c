/* Pixel-crisp RGB565 software renderer for Performance Home, Chain View and modal overlays.
 * Uses pure integer arithmetic, no heap allocation and no libc calls so it compiles identically
 * under freestanding ARM GCC (-ffreestanding -nostdlib -Werror) and desktop ui_preview. */
#include "ui_home_custom.h"
#include "lcd.h"
#include "ui_custom_screens.h"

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
    },
    /* 5 New Dark themes */
    {
        "Midnight Violet", false, false,
        UI_RGB565(0x0B, 0x09, 0x14), UI_RGB565(0x16, 0x12, 0x28),
        UI_RGB565(0x22, 0x1B, 0x3D), UI_RGB565(0x3A, 0x2F, 0x63),
        UI_RGB565(0xC0, 0x84, 0xFC), UI_RGB565(0x38, 0xBD, 0xF8), UI_RGB565(0x0D, 0x29, 0x40),
        UI_RGB565(0xF5, 0xF3, 0xFF), UI_RGB565(0x9C, 0x92, 0xBD), UI_RGB565(0x54, 0x4B, 0x73),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    {
        "Tokyo Neon", false, false,
        UI_RGB565(0x09, 0x0B, 0x12), UI_RGB565(0x13, 0x18, 0x26),
        UI_RGB565(0x1D, 0x25, 0x3A), UI_RGB565(0x32, 0x3F, 0x61),
        UI_RGB565(0xFF, 0x3D, 0x8B), UI_RGB565(0x22, 0xD3, 0xEE), UI_RGB565(0x0A, 0x2F, 0x3D),
        UI_RGB565(0xF8, 0xFA, 0xFC), UI_RGB565(0x8D, 0x9B, 0xB5), UI_RGB565(0x4A, 0x55, 0x6E),
        UI_RGB565(0x10, 0xB9, 0x81), UI_RGB565(0xF4, 0x3F, 0x5E)
    },
    {
        "Vintage Tube", false, false,
        UI_RGB565(0x11, 0x0C, 0x09), UI_RGB565(0x1E, 0x15, 0x10),
        UI_RGB565(0x2C, 0x1F, 0x18), UI_RGB565(0x4A, 0x34, 0x28),
        UI_RGB565(0xFF, 0x7A, 0x1A), UI_RGB565(0xFB, 0xBF, 0x24), UI_RGB565(0x3D, 0x2B, 0x08),
        UI_RGB565(0xFA, 0xF3, 0xEB), UI_RGB565(0xAD, 0x95, 0x82), UI_RGB565(0x61, 0x4E, 0x40),
        UI_RGB565(0x4A, 0xDE, 0x80), UI_RGB565(0xEF, 0x44, 0x44)
    },
    {
        "Cyber Lime", false, false,
        UI_RGB565(0x09, 0x0D, 0x0A), UI_RGB565(0x12, 0x1A, 0x14),
        UI_RGB565(0x1B, 0x28, 0x1E), UI_RGB565(0x2D, 0x44, 0x33),
        UI_RGB565(0xA3, 0xE6, 0x35), UI_RGB565(0x2D, 0xD4, 0xBF), UI_RGB565(0x0B, 0x36, 0x30),
        UI_RGB565(0xF0, 0xFD, 0xF4), UI_RGB565(0x81, 0xA3, 0x8A), UI_RGB565(0x41, 0x5E, 0x48),
        UI_RGB565(0x22, 0xC5, 0x5E), UI_RGB565(0xF8, 0x71, 0x71)
    },
    {
        "Abyssal Gold", false, false,
        UI_RGB565(0x07, 0x0D, 0x17), UI_RGB565(0x0F, 0x1A, 0x2C),
        UI_RGB565(0x17, 0x27, 0x42), UI_RGB565(0x29, 0x41, 0x6B),
        UI_RGB565(0xFA, 0xCC, 0x15), UI_RGB565(0x60, 0xA5, 0xFA), UI_RGB565(0x13, 0x29, 0x4B),
        UI_RGB565(0xF1, 0xF5, 0xF9), UI_RGB565(0x84, 0x9B, 0xBF), UI_RGB565(0x42, 0x56, 0x78),
        UI_RGB565(0x34, 0xD3, 0x99), UI_RGB565(0xFB, 0x71, 0x85)
    },
    /* 5 New Light themes */
    {
        "Studio Mint", true, false,
        UI_RGB565(0xEA, 0xF5, 0xF1), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xD5, 0xEB, 0xE3), UI_RGB565(0x93, 0xC2, 0xB1),
        UI_RGB565(0x04, 0x78, 0x57), UI_RGB565(0xD9, 0x77, 0x06), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x0B, 0x22, 0x1B), UI_RGB565(0x3E, 0x6B, 0x5D), UI_RGB565(0x82, 0xA8, 0x9C),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Nordic Ice", true, false,
        UI_RGB565(0xEE, 0xF4, 0xFA), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xDC, 0xE7, 0xF3), UI_RGB565(0x9B, 0xB2, 0xCC),
        UI_RGB565(0x1D, 0x4E, 0xD8), UI_RGB565(0xEA, 0x58, 0x0C), UI_RGB565(0xFF, 0xED, 0xD5),
        UI_RGB565(0x0F, 0x17, 0x2A), UI_RGB565(0x47, 0x5A, 0x75), UI_RGB565(0x8C, 0xA0, 0xBA),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Sunset Sand", true, false,
        UI_RGB565(0xFB, 0xF2, 0xE6), UI_RGB565(0xFF, 0xFB, 0xF5),
        UI_RGB565(0xEF, 0xE0, 0xCC), UI_RGB565(0xC9, 0xB0, 0x93),
        UI_RGB565(0xC2, 0x41, 0x0C), UI_RGB565(0x43, 0x38, 0xCA), UI_RGB565(0xE0, 0xE7, 0xFF),
        UI_RGB565(0x23, 0x17, 0x10), UI_RGB565(0x6E, 0x56, 0x47), UI_RGB565(0xA8, 0x91, 0x80),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    {
        "Lavender Mist", true, false,
        UI_RGB565(0xF3, 0xF0, 0xFA), UI_RGB565(0xFF, 0xFF, 0xFF),
        UI_RGB565(0xE4, 0xDC, 0xF5), UI_RGB565(0xB2, 0xA2, 0xD4),
        UI_RGB565(0x6D, 0x28, 0xD9), UI_RGB565(0xBE, 0x18, 0x5D), UI_RGB565(0xFC, 0xE7, 0xF3),
        UI_RGB565(0x1E, 0x13, 0x33), UI_RGB565(0x5A, 0x4B, 0x7A), UI_RGB565(0x9B, 0x8E, 0xB8),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xDC, 0x26, 0x26)
    },
    {
        "Desert Sage", true, false,
        UI_RGB565(0xED, 0xF0, 0xE6), UI_RGB565(0xF8, 0xFA, 0xF4),
        UI_RGB565(0xDC, 0xE2, 0xCE), UI_RGB565(0xA1, 0xAD, 0x8C),
        UI_RGB565(0x3F, 0x62, 0x12), UI_RGB565(0xB4, 0x53, 0x09), UI_RGB565(0xFE, 0xF3, 0xC7),
        UI_RGB565(0x1A, 0x22, 0x13), UI_RGB565(0x4E, 0x5B, 0x42), UI_RGB565(0x8B, 0x96, 0x7E),
        UI_RGB565(0x15, 0x80, 0x3D), UI_RGB565(0xB9, 0x1C, 0x1C)
    },
    /* 4 Catppuccin official themes (Latte light + Frappe/Macchiato/Mocha dark) */
    {
        "Catppuccin Latte", true, false,
        UI_RGB565(0xEF, 0xF1, 0xF5), UI_RGB565(0xDC, 0xE0, 0xE8),
        UI_RGB565(0xCC, 0xD0, 0xDA), UI_RGB565(0x9C, 0xA0, 0xB0),
        UI_RGB565(0x88, 0x39, 0xEF), UI_RGB565(0xDF, 0x8E, 0x1D), UI_RGB565(0xF5, 0xE6, 0xC8),
        UI_RGB565(0x4C, 0x4F, 0x69), UI_RGB565(0x6C, 0x6F, 0x85), UI_RGB565(0x9C, 0xA0, 0xB0),
        UI_RGB565(0x40, 0xA0, 0x2B), UI_RGB565(0xD2, 0x0F, 0x39)
    },
    {
        "Catppuccin Frappe", false, false,
        UI_RGB565(0x30, 0x34, 0x46), UI_RGB565(0x41, 0x45, 0x59),
        UI_RGB565(0x51, 0x57, 0x6D), UI_RGB565(0x62, 0x68, 0x80),
        UI_RGB565(0x81, 0xC8, 0xBE), UI_RGB565(0xE5, 0xC8, 0x90), UI_RGB565(0x42, 0x3A, 0x28),
        UI_RGB565(0xC6, 0xD0, 0xF5), UI_RGB565(0xA5, 0xAD, 0xCE), UI_RGB565(0x73, 0x79, 0x94),
        UI_RGB565(0xA6, 0xD1, 0x89), UI_RGB565(0xE7, 0x82, 0x84)
    },
    {
        "Catppuccin Macchiato", false, false,
        UI_RGB565(0x24, 0x27, 0x3A), UI_RGB565(0x36, 0x3A, 0x4F),
        UI_RGB565(0x49, 0x4D, 0x64), UI_RGB565(0x5B, 0x60, 0x78),
        UI_RGB565(0x8A, 0xAD, 0xF4), UI_RGB565(0xEE, 0xD4, 0x9F), UI_RGB565(0x3E, 0x37, 0x26),
        UI_RGB565(0xCA, 0xD3, 0xF5), UI_RGB565(0xA5, 0xAD, 0xCB), UI_RGB565(0x6E, 0x73, 0x8D),
        UI_RGB565(0xA6, 0xDA, 0x95), UI_RGB565(0xED, 0x87, 0x96)
    },
    {
        "Catppuccin Mocha", false, false,
        UI_RGB565(0x1E, 0x1E, 0x2E), UI_RGB565(0x31, 0x32, 0x44),
        UI_RGB565(0x45, 0x47, 0x5A), UI_RGB565(0x58, 0x5B, 0x70),
        UI_RGB565(0xCB, 0xA6, 0xF7), UI_RGB565(0xF9, 0xE2, 0xAF), UI_RGB565(0x3D, 0x35, 0x22),
        UI_RGB565(0xCD, 0xD6, 0xF4), UI_RGB565(0xA6, 0xAD, 0xC8), UI_RGB565(0x6C, 0x70, 0x86),
        UI_RGB565(0xA6, 0xE3, 0xA1), UI_RGB565(0xF3, 0x8B, 0xA8)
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
const uint8_t UI_CUSTOM_RO icon8_bt[8]   = {0x10, 0x18, 0x54, 0x38, 0x38, 0x54, 0x18, 0x10};
const uint8_t UI_CUSTOM_RO icon8_usb[8]  = {0x10, 0x38, 0x12, 0x52, 0x56, 0x30, 0x10, 0x38};
const uint8_t UI_CUSTOM_RO icon8_bat[8]  = {0x00, 0x7E, 0x43, 0x7B, 0x7B, 0x43, 0x7E, 0x00};
static const uint8_t UI_CUSTOM_RO icon8_gear[8] = {0x24, 0x7E, 0xDB, 0x42, 0x42, 0xDB, 0x7E, 0x24};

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

UI_CUSTOM_COLD void fb_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t c)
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

UI_CUSTOM_COLD void fb_card_box(uint16_t *fb, int x, int y, int w, int h, int r,
                                uint16_t fill, uint16_t edge, int thick)
{
    fb_fill_rrect(fb, x, y, w, h, r, fill);
    fb_draw_rrect(fb, x, y, w, h, r, edge, thick);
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

UI_CUSTOM_COLD void fb_draw_aa_max(uint16_t *fb, int x, int y, const char *s,
                                   uint16_t fg, const struct lcd_font *f, int max_px)
{
    if (!s || !f) return;
    int pen = x;
    int fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb_c = fg & 31;
    for (; *s; s++) {
        char ch = *s;
        if (ch < 0x20 || ch > 0x7E) ch = '?';
        const struct lcd_glyph *g = &f->g[ch - 0x20];
        if (max_px > 0 && (pen - x + (int)g->adv) > max_px) break;
        if (!f->rle && g->w > 0 && g->h > 0) {
            int stride = ((int)g->w + 1) >> 1;
            const uint8_t *px_base = f->px + g->off;
            for (int gy = 0; gy < (int)g->h; gy++) {
                int py = y + (int)g->y0 + gy;
                if ((unsigned)py >= (unsigned)UI_CUSTOM_H) continue;
                const uint8_t *src = px_base + gy * stride;
                uint16_t *row = fb + py * UI_CUSTOM_W;
                for (int gx = 0; gx < (int)g->w; gx++) {
                    int px = pen + (int)g->x0 + gx;
                    if ((unsigned)px >= (unsigned)UI_CUSTOM_W) continue;
                    int a = (src[gx >> 1] >> ((gx & 1) * 4)) & 15;
                    if (!a) continue;
                    if (a == 15) {
                        row[px] = fg;
                    } else {
                        uint16_t bg = row[px];
                        int br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
                        int r = br + (fr - br) * a / 15;
                        int g_c = bgc + (fgc - bgc) * a / 15;
                        int b = bb + (fb_c - bb) * a / 15;
                        row[px] = (uint16_t)((r << 11) | (g_c << 5) | b);
                    }
                }
            }
        }
        pen += (int)g->adv;
    }
}

UI_CUSTOM_COLD void fb_draw_aa(uint16_t *fb, int x, int y, const char *s,
                               uint16_t fg, const struct lcd_font *f)
{
    fb_draw_aa_max(fb, x, y, s, fg, f, 0);
}

UI_CUSTOM_COLD int fb_measure_aa(const char *s, const struct lcd_font *f)
{
    return (s && f) ? lcd_text_width(s, f) : 0;
}

UI_CUSTOM_COLD void fb_draw_aa_centered(uint16_t *fb, int cx, int y, const char *s,
                                        uint16_t fg, const struct lcd_font *f)
{
    int tw = fb_measure_aa(s, f);
    fb_draw_aa_max(fb, cx - tw / 2, y, s, fg, f, 0);
}

UI_CUSTOM_COLD int fb_aa_vcenter_y(int by, int bh, const struct lcd_font *f)
{
    if (!f) return by;
    const struct lcd_glyph *cap = &f->g['H' - 0x20];
    return by + (bh - (int)cap->h) / 2 - (int)cap->y0;
}

UI_CUSTOM_COLD void fb_draw_battery_big(uint16_t *fb, int x, int y, int8_t pct, bool chg,
                                        const ui_custom_theme_t *t)
{
    uint16_t col = chg ? t->amber
                 : (pct >= 0 && pct <= 15) ? t->red
                 : (pct < 0) ? t->muted : t->green;
    fb_draw_rrect(fb, x, y, 18, 11, 2, col, 1);
    fb_fill_rect(fb, x + 18, y + 3, 2, 5, col);
    if (pct >= 0) {
        int p = pct > 100 ? 100 : (int)pct;
        int fw = (14 * p + 50) / 100;
        if (p > 0 && fw < 1) fw = 1;
        if (fw > 0) fb_fill_rect(fb, x + 2, y + 2, fw, 7, col);
    } else {
        fb_fill_rect(fb, x + 5, y + 4, 8, 3, t->dim);
    }
    if (chg) {
        uint16_t bolt = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
        fb_fill_rect(fb, x + 8, y + 2, 3, 3, bolt);
        fb_fill_rect(fb, x + 7, y + 5, 5, 1, bolt);
        fb_fill_rect(fb, x + 9, y + 6, 3, 3, bolt);
    }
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
    fb_draw_text(fb, x + 8, y + 8, tag, t->muted, 1);
    fb_draw_text_max(fb, x + 32, y + 8, fs->mode, fs->led_color, 1, w - 40);
    const struct lcd_font *lf = (fb_measure_aa(fs->label, &font_body) <= w - 14) ? &font_body : &font_small;
    fb_draw_aa_max(fb, x + 8, fb_aa_vcenter_y(y + 17, h - 19, lf), fs->label, t->text, lf, w - 16);
}

UI_CUSTOM_COLD static int draw_hero_line(uint16_t *fb, int nx, int y, int nw, const char *ln,
                                          uint16_t col, bool allow_scale4)
{
    int w4 = allow_scale4 ? fb_measure_text(ln, 4) : (nw + 1);
    int w3 = fb_measure_text(ln, 3);
    int w;
    if (w4 <= nw) {
        fb_draw_text_max(fb, nx, y, ln, col, 4, nw);
        w = w4;
    } else if (w3 <= nw) {
        fb_draw_text_max(fb, nx, y, ln, col, 3, nw);
        w = w3;
    } else if (fb_measure_aa(ln, &font_title) <= nw) {
        fb_draw_aa_max(fb, nx, y - 3, ln, col, &font_title, nw);
        w = fb_measure_aa(ln, &font_title);
    } else {
        fb_draw_text_max(fb, nx, y + 3, ln, col, 2, nw);
        w = fb_measure_text(ln, 2);
        if (w > nw) w = nw;
    }
    return nx + w;
}

UI_CUSTOM_COLD void ui_render_performance_home(uint16_t *fb, const ui_custom_home_state_t *st,
                                               const ui_custom_theme_t *t)
{
    char buf[24];
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top Bar (y = 0..25) */
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 26, t->surface);
    fb_hline(fb, 0, 25, UI_CUSTOM_W, t->border);

    {
        char *o = buf;
        *o++ = 'P';
        if (st->preset_num > 0) o = c_put_pad2(o, st->preset_num);
        else o = c_put(o, "--");
        *o++ = '/';
        c_put_u(o, st->preset_total ? st->preset_total : 100u);
        int pw = fb_measure_aa(buf, &font_small) + 12;
        if (pw < 56) pw = 56;
        fb_fill_rrect(fb, 6, 4, pw, 18, 3, st->preset_pending ? t->amber : t->accent);
        fb_draw_aa_centered(fb, 6 + pw / 2, fb_aa_vcenter_y(4, 18, &font_small), buf, ink_on_acc, &font_small);

        o = c_put_u(buf, st->bpm ? st->bpm : 120u);
        c_put(o, " BPM");
        fb_draw_aa(fb, 6 + pw + 5, fb_aa_vcenter_y(0, 26, &font_small), buf, t->muted, &font_small);
    }

    {
        uint16_t dc = dsp_load_color(st->dsp_load, t);
        int fill_w = (28 * (int)(st->dsp_load > 100u ? 100u : st->dsp_load) + 50) / 100;
        if (st->dsp_load > 0 && fill_w < 2) fill_w = 2;
        fb_draw_aa(fb, 133, fb_aa_vcenter_y(0, 26, &font_small), "DSP", t->muted, &font_small);
        fb_fill_rrect(fb, 160, 10, 28, 6, 2, t->surface2);
        if (fill_w > 0) fb_fill_rrect(fb, 160, 10, fill_w, 6, 2, dc);
        char *o = c_put_u(buf, st->dsp_load);
        c_put(o, "%");
        fb_draw_aa(fb, 191, fb_aa_vcenter_y(0, 26, &font_small), buf, dc, &font_small);
    }

    if (st->has_menu_icon) {
        bool mfoc = (st->perf_focus == 5u);
        fb_card_box(fb, 228, 4, 42, 18, 3, mfoc ? t->accent : t->surface2,
                    mfoc ? t->text : t->border, mfoc ? 2 : 1);
        fb_draw_aa_centered(fb, 249, fb_aa_vcenter_y(4, 18, &font_small), "MENU",
                            mfoc ? ink_on_acc : t->accent, &font_small);
    }

    {
        uint16_t bt_c  = st->bt_connected ? t->accent : t->dim;
        uint16_t usb_c = st->usb_connected ? t->accent : t->muted;
        fb_draw_icon8(fb, 274, 9, icon8_bt, bt_c);
        fb_draw_icon8(fb, 285, 9, icon8_usb, usb_c);
        fb_draw_battery_big(fb, 296, 7, st->battery_pct, st->battery_charging, t);
    }

    /* 2. Hero Area (y = 28..102): enlarged Preset Number + Preset Name (no NAM/IR subtitle row) */
    {
        uint16_t num_c = st->preset_pending ? t->amber : t->accent;
        if (st->preset_num >= 100u) {
            c_put_u(buf, st->preset_num);
            fb_draw_text(fb, 6, st->preset_pending ? 38 : 44, buf, num_c, 5);
        } else {
            if (st->preset_num > 0) c_put_pad2(buf, st->preset_num);
            else c_put(buf, "--");
            fb_draw_text(fb, 8, st->preset_pending ? 32 : 39, buf, num_c, 7);
        }
        if (st->preset_pending) {
            fb_card_box(fb, 8, 85, 74, 16, 3, t->amber_dark, t->amber, 1);
            fb_draw_aa_centered(fb, 45, fb_aa_vcenter_y(85, 16, &font_small), "WAIT...", t->amber, &font_small);
        }
    }

    {
        int box_x = (st->preset_num >= 100u) ? 96 : 90;
        int box_w = 314 - box_x;
        if (st->perf_focus == 1u)
            fb_card_box(fb, box_x, 28, box_w, 74, 4, t->surface, t->accent, 2);

        int nx = box_x + 5, nw = box_w - 10;
        const char *l1 = st->name_line1, *l2 = st->name_line2;
        int l1_end = nx, star_y = 34;

        if (!l2[0]) {
            const char *ln = l1[0] ? l1 : "NO PRESET";
            bool s4 = fb_measure_text(ln, 4) <= nw;
            int y = s4 ? 51 : (fb_measure_text(ln, 3) <= nw ? 54 : 53);
            l1_end = draw_hero_line(fb, nx, y, nw, ln, t->text, true);
            star_y = y;
        } else {
            int l2_lim = (st->perf_focus == 1u) ? (nw - 42) : nw;
            bool both4 = fb_measure_text(l1, 4) <= nw && fb_measure_text(l2, 4) <= l2_lim;
            l1_end = draw_hero_line(fb, nx, both4 ? 34 : 35, nw, l1, t->text, both4);
            draw_hero_line(fb, nx, both4 ? 67 : 64, both4 ? l2_lim : nw, l2, t->text, both4);
        }

        if (st->preset_edited) {
            int sx = (l1_end < 296) ? (l1_end + 4) : 296;
            fb_draw_char(fb, sx, star_y, '*', t->accent, 2);
        }
    }
    if (st->perf_focus == 1u) {
        fb_fill_rrect(fb, 271, 86, 40, 14, 2, t->accent);
        fb_draw_aa_centered(fb, 291, fb_aa_vcenter_y(86, 14, &font_small), "LIST", ink_on_acc, &font_small);
    }

    /* 3. Scenes Strip (y = 105..143) */
    if (st->perf_focus == 2u) {
        fb_draw_rrect(fb, 3, 105, UI_CUSTOM_W - 6, 38, 6, t->accent, 2);
    }
    if (st->show_scenes) {
        static const char *const UI_CUSTOM_RO sc_labels[4] = {
            "S1 CLN", "S2 LEAD", "S3 AMB", "S4 SOLO"
        };
        const int sc_w = 72, sc_gap = 6, sc_x0 = 7, sc_y = 109;
        bool sc_pick = (st->perf_focus == 3u);
        for (int i = 0; i < 4; i++) {
            int sx = sc_x0 + i * (sc_w + sc_gap);
            bool act = ((int)st->active_scene == i);
            int ty = fb_aa_vcenter_y(sc_y, 30, &font_small);
            if (act) {
                fb_card_box(fb, sx, sc_y, sc_w, 30, 5, sc_pick ? t->accent : t->amber_dark,
                            sc_pick ? t->text : ((st->perf_focus == 2u) ? t->accent : t->amber), 2);
                if (sc_pick) {
                    fb_draw_text(fb, sx + 3, sc_y + 11, "<", ink_on_acc, 1);
                    fb_draw_aa_centered(fb, sx + sc_w / 2, ty, sc_labels[i], ink_on_acc, &font_small);
                    fb_draw_text(fb, sx + sc_w - 8, sc_y + 11, ">", ink_on_acc, 1);
                } else {
                    fb_fill_rect(fb, sx + 5, sc_y + 13, 4, 4, t->amber);
                    fb_draw_aa_max(fb, sx + 12, ty, sc_labels[i], t->text, &font_small, sc_w - 15);
                }
            } else {
                fb_card_box(fb, sx, sc_y, sc_w, 30, 5, t->surface, t->border, 1);
                fb_draw_aa_centered(fb, sx + sc_w / 2, ty, sc_labels[i], t->muted, &font_small);
            }
        }
        if (sc_pick) {
            fb_fill_rrect(fb, 112, 98, 96, 15, 2, t->accent);
            fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(98, 15, &font_small), "TURN: SCENE", ink_on_acc, &font_small);
        }
    }

    /* 4. Compact Chain Strip (y = 146..180) */
    if (st->perf_focus == 6u)
        fb_card_box(fb, 3, 146, UI_CUSTOM_W - 6, 34, 5, t->surface, t->accent, 2);
    fb_hline(fb, 8, 163, UI_CUSTOM_W - 16, t->border);

    if (st->block_count == 0) {
        fb_card_box(fb, 102, 151, 116, 24, 4, t->surface, st->perf_focus == 6u ? t->accent : t->dim, 1);
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(151, 24, &font_small), "EMPTY CHAIN",
                            st->perf_focus == 6u ? t->accent : t->dim, &font_small);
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
            int py = 151;
            uint16_t tc = b->active ? t->text : t->dim;
            fb_card_box(fb, px, py, pill_w, 24, 4, b->active ? b->bg : t->surface,
                        b->active ? b->color : t->dim, 1);
            if (fb_measure_aa(b->id, &font_small) <= pill_w - 4)
                fb_draw_aa_centered(fb, px + pill_w / 2, fb_aa_vcenter_y(py, 24, &font_small), b->id, tc, &font_small);
            else
                fb_draw_text_centered(fb, px + pill_w / 2, py + 9, b->id, tc, 1);
        }
    }
    if (st->perf_focus == 6u) {
        fb_fill_rrect(fb, 258, 171, 56, 15, 2, t->accent);
        fb_draw_aa_centered(fb, 286, fb_aa_vcenter_y(171, 15, &font_small), "CHAIN>", ink_on_acc, &font_small);
    }

    /* 5. Dual Footswitch Bar (y = 186..234) */
    draw_fs_card(fb, 8, 186, 148, 48, "FS1", &st->fs[0], t);
    draw_fs_card(fb, 164, 186, 148, 48, "FS2", &st->fs[1], t);

    /* Modal & transient overlays */
    if (st->menu_open) ui_draw_floating_menu(fb, st, t);
    if (st->hold_pct > 0) ui_draw_hold_overlay(fb, st, t);
    if (st->popup_text[0]) ui_draw_popup_toast(fb, st, t);
}

/* ---- Screen 2: Chain View (320x240) ------------------------------------------------------------ */
UI_CUSTOM_COLD static void draw_add_tile(uint16_t *fb, int x, int y, int w, int h, bool is_sel,
                                         const ui_custom_theme_t *t)
{
    fb_card_box(fb, x, y, w, h, 4, is_sel ? t->surface2 : t->surface, is_sel ? t->accent : t->border, 1);
    int cx = x + w / 2, cy = y + h / 2;
    uint16_t pc = is_sel ? t->accent : t->muted;
    fb_fill_rect(fb, cx - 4, cy - 1, 9, 2, pc);
    fb_fill_rect(fb, cx - 1, cy - 4, 2, 9, pc);
    if (is_sel)
        fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, 5, t->text, 2);
}

UI_CUSTOM_FN static void draw_block_tile(uint16_t *fb, int x, int y, int w, int h, int idx, bool dim_row,
                            const ui_custom_home_state_t *st, const ui_custom_theme_t *t)
{
    const ui_custom_block_t *b = &st->blocks[idx];
    bool is_sel = (st->chain_focus == UI_CF_BLOCK && (int)st->selected_block == idx);

    fb_card_box(fb, x, y, w, h, 5, (b->active && !dim_row) ? b->bg : t->surface,
                b->active ? (dim_row ? t->border : b->color) : t->dim, 1);

    uint16_t ic_col  = !b->active ? t->dim : (dim_row ? t->muted : b->color);
    uint16_t lbl_col = !b->active ? t->dim : (dim_row ? t->muted : t->text);
    int icon_y = y + (h >= 42 ? 6 : 4);
    int lbl_y  = y + h - (h >= 42 ? 18 : 16);
    fb_draw_icon14(fb, x + (w - 14) / 2, icon_y, b->icon, ic_col);
    if (fb_measure_aa(b->id, &font_small) <= w - 4)
        fb_draw_aa_centered(fb, x + w / 2, lbl_y, b->id, lbl_col, &font_small);
    else
        fb_draw_text_centered(fb, x + w / 2, y + h - (h >= 42 ? 13 : 12), b->id, lbl_col, 1);

    if (is_sel) {
        uint16_t ring = st->moving_block ? t->accent : t->text;
        fb_draw_rrect(fb, x - 2, y - 2, w + 4, h + 4, 6, ring, 2);
        if (st->moving_block) {
            fb_draw_text(fb, x + 2, y - 10, "<", t->accent, 1);
            fb_draw_text(fb, x + w - 7, y - 10, ">", t->accent, 1);
        }
    }
}

UI_CUSTOM_FN static void render_fixed_or_linear_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                           const ui_custom_theme_t *t)
{
    int n = st->block_count;
    uint16_t wire = t->muted;

    if (n == 0) {
        bool add_sel = (st->chain_focus == UI_CF_ADD || st->chain_focus == UI_CF_ADD0);
        fb_fill_rrect(fb, 48, 76, 224, 34, 5, add_sel ? t->surface2 : t->surface);
        fb_draw_rrect(fb, 48, 76, 224, 34, 5, add_sel ? t->accent : t->border, add_sel ? 2 : 1);
        fb_draw_aa_centered(fb, 160, fb_aa_vcenter_y(76, 34, &font_small), "EMPTY CHAIN (+ TO ADD)",
                            add_sel ? t->accent : t->muted, &font_small);
        return;
    }

    /* Reference 8-block 2x4 snake layout (Fixed chain without Add tiles) */
    if (!st->free_chain && n == 8) {
        static const int UI_CUSTOM_RO fx[4] = {36, 96, 156, 216};
        fb_draw_text(fb, 6, 53, "IN", t->muted, 1);
        fb_hline(fb, 20, 57, 16, wire);
        fb_hline(fb, 78, 57, 18, wire);
        fb_hline(fb, 138, 57, 18, wire);
        fb_hline(fb, 198, 57, 18, wire);

        /* Wrap-around snake wire from Row 1 to Row 2 */
        fb_hline(fb, 258, 57, 18, wire);
        fb_vline(fb, 276, 57, 32, wire);
        fb_hline(fb, 24, 89, 252, wire);
        fb_vline(fb, 24, 89, 32, wire);
        fb_hline(fb, 24, 121, 12, wire);

        fb_hline(fb, 78, 121, 18, wire);
        fb_hline(fb, 138, 121, 18, wire);
        fb_hline(fb, 198, 121, 18, wire);
        fb_hline(fb, 258, 121, 24, wire);
        fb_draw_text(fb, 285, 117, "OUT", t->muted, 1);

        for (int i = 0; i < 4; i++) draw_block_tile(fb, fx[i], 35, 42, 44, i, false, st, t);
        for (int i = 0; i < 4; i++) draw_block_tile(fb, fx[i], 99, 42, 44, 4 + i, false, st, t);
        return;
    }

    /* Single centered row for 1..4 blocks */
    if (n <= 4) {
        int tw = 44, th = 46, gap = st->has_add ? 10 : 18, add_w = 20, add_gap = 6;
        int span = n * tw + (n - 1) * gap
                 + (st->has_add0 ? (add_w + add_gap) : 0)
                 + (st->has_add  ? (add_w + add_gap) : 0);
        int x0 = (UI_CUSTOM_W - span) / 2;
        if (x0 < 28) x0 = 28;
        fb_draw_text(fb, x0 - 24, 88, "IN", t->muted, 1);
        fb_hline(fb, x0 - 10, 92, 10, wire);
        int cur_x = x0;
        if (st->has_add0) {
            draw_add_tile(fb, cur_x, 73, add_w, 38, st->chain_focus == UI_CF_ADD0, t);
            fb_hline(fb, cur_x + add_w, 92, add_gap, wire);
            cur_x += add_w + add_gap;
        }
        for (int i = 0; i < n; i++) {
            int bx = cur_x + i * (tw + gap);
            if (i + 1 < n) fb_hline(fb, bx + tw, 92, gap, wire);
            draw_block_tile(fb, bx, 69, tw, th, i, false, st, t);
        }
        cur_x += n * tw + (n - 1) * gap;
        if (st->has_add) {
            fb_hline(fb, cur_x, 92, add_gap, wire);
            cur_x += add_gap;
            draw_add_tile(fb, cur_x, 73, add_w, 38, st->chain_focus == UI_CF_ADD, t);
            cur_x += add_w;
        }
        fb_hline(fb, cur_x, 92, 10, wire);
        fb_draw_text(fb, cur_x + 13, 88, "OUT", t->muted, 1);
        return;
    }

    /* Two-row adaptive snake layout for 5..12 blocks */
    int cols = (n + 1) / 2;
    if (cols < 4) cols = 4;
    int tw = (cols <= 4) ? 42 : (cols == 5 ? 36 : 31);
    int th = 44, add_w = 18;
    int x0 = st->has_add0 ? 52 : 36;
    int avail = st->has_add0 ? 214 : 238;
    int gap = cols > 1 ? (avail - cols * tw) / (cols - 1) : 0;
    if (gap < 4) gap = 4;
    int r1 = cols < n ? cols : n;
    int r2 = n - r1;

    fb_draw_text(fb, 6, 53, "IN", t->muted, 1);
    if (st->has_add0) {
        fb_hline(fb, 20, 57, 8, wire);
        draw_add_tile(fb, 28, 39, add_w, 36, st->chain_focus == UI_CF_ADD0, t);
        fb_hline(fb, 28 + add_w, 57, x0 - (28 + add_w), wire);
    } else {
        fb_hline(fb, 20, 57, x0 - 20, wire);
    }
    for (int i = 0; i < r1; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r1) fb_hline(fb, bx + tw, 57, gap, wire);
        draw_block_tile(fb, bx, 35, tw, th, i, false, st, t);
    }
    int r1_end = x0 + (r1 - 1) * (tw + gap) + tw;
    int turn_x = r1_end + 12;
    if (turn_x > 308) turn_x = 308;
    int ret_x = st->has_add0 ? 18 : 24;
    fb_hline(fb, r1_end, 57, turn_x - r1_end, wire);
    fb_vline(fb, turn_x, 57, 32, wire);
    fb_hline(fb, ret_x, 89, turn_x - ret_x, wire);
    fb_vline(fb, ret_x, 89, 32, wire);
    fb_hline(fb, ret_x, 121, x0 - ret_x, wire);

    for (int i = 0; i < r2; i++) {
        int bx = x0 + i * (tw + gap);
        if (i + 1 < r2) fb_hline(fb, bx + tw, 121, gap, wire);
        draw_block_tile(fb, bx, 99, tw, th, r1 + i, false, st, t);
    }
    int r2_end = x0 + (r2 > 0 ? (r2 - 1) * (tw + gap) + tw : 0);
    if (st->has_add) {
        fb_hline(fb, r2_end, 121, 6, wire);
        draw_add_tile(fb, r2_end + 6, 103, add_w, 36, st->chain_focus == UI_CF_ADD, t);
        r2_end += 6 + add_w;
    }
    int out_w = (314 - r2_end >= 28) ? 10 : 6;
    fb_hline(fb, r2_end, 121, out_w, wire);
    fb_draw_text(fb, r2_end + out_w + 3, 117, r2_end + out_w + 22 <= 318 ? "OUT" : "O", t->muted, 1);
}

UI_CUSTOM_FN static void render_split_view_canvas(uint16_t *fb, const ui_custom_home_state_t *st,
                                                  const ui_custom_theme_t *t)
{
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    int rowa_idx[UI_CUSTOM_MAX_BLOCKS], rowb_idx[UI_CUSTOM_MAX_BLOCKS];
    int na = 0, nb = 0;

    for (int i = 0; i < st->block_count; i++) {
        if (st->blocks[i].lane == 1u) rowa_idx[na++] = i;
        else if (st->blocks[i].lane == 2u) rowb_idx[nb++] = i;
    }

    /* Sub-header inside Split View: [< BACK]  [SPL OPTIONS] */
    bool bsel = (st->chain_focus == UI_CF_BACK);
    bool ssel = (st->chain_focus == UI_CF_SPLIT);
    fb_fill_rrect(fb, 8, 28, 56, 18, 3, bsel ? t->accent : t->surface2);
    fb_draw_rrect(fb, 8, 28, 56, 18, 3, bsel ? t->text : t->border, bsel ? 2 : 1);
    fb_draw_aa_centered(fb, 36, fb_aa_vcenter_y(28, 18, &font_small), "< BACK", bsel ? ink_on_acc : t->text, &font_small);

    fb_fill_rrect(fb, 70, 28, 110, 18, 3, ssel ? t->accent : st->split_block.bg);
    fb_draw_rrect(fb, 70, 28, 110, 18, 3, ssel ? t->text : st->split_block.color, ssel ? 2 : 1);
    fb_draw_aa_centered(fb, 125, fb_aa_vcenter_y(28, 18, &font_small), "SPLIT OPTIONS",
                        ssel ? ink_on_acc : t->text, &font_small);

    fb_draw_aa(fb, 204, fb_aa_vcenter_y(28, 18, &font_small), "PARALLEL A / B", t->muted, &font_small);

    int max_ab = na > nb ? na : nb;
    const int tw = (max_ab > 4) ? 40 : 48, th = 42, gap = (max_ab > 4) ? 8 : 12, add_w = 24, x0 = 36;
    uint16_t wire_a = st->split_active ? t->muted : t->border;
    uint16_t wire_b = st->split_active ? t->muted : t->border;

    /* Row A (y = 53..95) */
    fb_draw_aa(fb, 10, fb_aa_vcenter_y(53, th, &font_small), "A", t->accent, &font_small);
    fb_hline(fb, 22, 74, x0 - 22, wire_a);
    int cur_x = x0;
    for (int i = 0; i < na; i++) {
        if (i > 0) fb_hline(fb, cur_x - gap, 74, gap, wire_a);
        draw_block_tile(fb, cur_x, 53, tw, th, rowa_idx[i], !st->split_active, st, t);
        cur_x += tw + gap;
    }
    if (st->split_add_a) {
        if (na > 0) fb_hline(fb, cur_x - gap, 74, gap, wire_a);
        draw_add_tile(fb, cur_x, 56, add_w, 36, st->chain_focus == UI_CF_ADDA, t);
        cur_x += add_w;
    } else if (na > 0) {
        cur_x -= gap;
    }
    if (cur_x < 292) fb_hline(fb, cur_x, 74, 296 - cur_x, wire_a);

    /* Row B (y = 104..146) */
    fb_draw_aa(fb, 10, fb_aa_vcenter_y(104, th, &font_small), "B", t->amber, &font_small);
    fb_hline(fb, 22, 125, x0 - 22, wire_b);
    cur_x = x0;
    for (int i = 0; i < nb; i++) {
        if (i > 0) fb_hline(fb, cur_x - gap, 125, gap, wire_b);
        draw_block_tile(fb, cur_x, 104, tw, th, rowb_idx[i], !st->split_active, st, t);
        cur_x += tw + gap;
    }
    if (st->split_add_b) {
        if (nb > 0) fb_hline(fb, cur_x - gap, 125, gap, wire_b);
        draw_add_tile(fb, cur_x, 107, add_w, 36, st->chain_focus == UI_CF_ADDB, t);
        cur_x += add_w;
    } else if (nb > 0) {
        cur_x -= gap;
    }
    if (cur_x < 292) fb_hline(fb, cur_x, 125, 296 - cur_x, wire_b);
}

UI_CUSTOM_FN static void render_free_split_routing(uint16_t *fb, const ui_custom_home_state_t *st,
                                      const ui_custom_theme_t *t)
{
    if (st->split_view) {
        render_split_view_canvas(fb, st, t);
        return;
    }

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

    bool row_b_focused = (st->chain_focus == UI_CF_BLOCK &&
                          st->selected_block >= 0 &&
                          st->selected_block < st->block_count &&
                          st->blocks[st->selected_block].lane == 2u);
    bool dim_a = !st->split_active || row_b_focused;
    bool dim_b = !st->split_active || !row_b_focused;

    uint16_t wire_main = t->muted;
    uint16_t wire_a    = dim_a ? t->border : t->muted;
    uint16_t wire_b    = dim_b ? t->border : t->muted;

    int npar = na > nb ? na : (nb > 0 ? nb : 1);
    int total_cols = npre + npar + npost;
    bool compact = (total_cols > 5) || (st->has_add && total_cols >= 5);
    int tw = compact ? (total_cols >= 8 ? 25 : (total_cols == 7 ? 27 : (total_cols == 6 ? 30 : 32)))
                     : (total_cols == 5 ? 35 : 40);
    int th = 42;
    int gap = compact ? 3 : 5;
    int fork_gap = compact ? (total_cols >= 7 ? 7 : 8) : 10;
    int spl_w = compact ? 20 : 24;
    int add_w = compact ? 16 : 18;
    int par_gap = compact ? 4 : 6;

    int span = total_cols * tw + spl_w
             + (npre > 1 ? (npre - 1) * gap : 0)
             + (npar > 1 ? (npar - 1) * par_gap : 0)
             + (npost > 1 ? (npost - 1) * gap : 0)
             + (npre > 0 ? 6 : 2) + fork_gap * 3 + (npost > 0 ? 6 : 2)
             + (st->has_add0 ? add_w + 4 : 0)
             + (st->has_add  ? add_w + 4 : 0);
    int x = (UI_CUSTOM_W - span) / 2;
    if (x < 16) x = 16;

    fb_draw_text(fb, 3, 86, "IN", t->muted, 1);
    fb_hline(fb, 15, 90, x - 15, wire_main);

    if (st->has_add0) {
        draw_add_tile(fb, x, 72, add_w, 36, st->chain_focus == UI_CF_ADD0, t);
        fb_hline(fb, x + add_w, 90, 4, wire_main);
        x += add_w + 4;
    }

    for (int i = 0; i < npre; i++) {
        int bx = x + i * (tw + gap);
        if (i + 1 < npre) fb_hline(fb, bx + tw, 90, gap, wire_main);
        draw_block_tile(fb, bx, 69, tw, th, pre_idx[i], false, st, t);
    }
    if (npre > 0) {
        int pre_end = x + (npre - 1) * (tw + gap) + tw;
        fb_hline(fb, pre_end, 90, 6, wire_main);
        x = pre_end + 6;
    }

    /* Selectable SPL node */
    int spl_x = x;
    int split_x = spl_x + spl_w + fork_gap / 2;
    int par_x0  = split_x + fork_gap;
    int par_end = par_x0 + npar * tw + (npar - 1) * par_gap;
    int mix_x   = par_end + fork_gap;

    fb_hline(fb, spl_x + spl_w, 90, split_x - (spl_x + spl_w), wire_main);
    fb_vline(fb, split_x, 58, 64, wire_main);
    fb_hline(fb, split_x, 58, par_x0 - split_x, wire_a);
    fb_hline(fb, split_x, 121, par_x0 - split_x, wire_b);

    {
        bool spl_sel = (st->chain_focus == UI_CF_SPLIT);
        fb_fill_rrect(fb, spl_x, 75, spl_w, 30, 4, st->split_active ? st->split_block.bg : t->surface);
        fb_draw_rrect(fb, spl_x, 75, spl_w, 30, 4, st->split_active ? st->split_block.color : t->dim, 1);
        fb_draw_text_centered(fb, spl_x + spl_w / 2, 87, "SPL", st->split_active ? t->text : t->dim, 1);
        if (spl_sel) {
            uint16_t ring = st->moving_block ? t->accent : t->text;
            fb_draw_rrect(fb, spl_x - 2, 73, spl_w + 4, 34, 5, ring, 2);
        }
    }

    /* Row A (top) */
    if (na == 0) {
        fb_hline(fb, par_x0, 58, mix_x - par_x0, wire_a);
    } else {
        for (int i = 0; i < na; i++) {
            int bx = par_x0 + i * (tw + par_gap);
            if (i + 1 < na) fb_hline(fb, bx + tw, 58, par_gap, wire_a);
            draw_block_tile(fb, bx, 37, tw, th, rowa_idx[i], dim_a, st, t);
        }
        int end_a = par_x0 + (na - 1) * (tw + par_gap) + tw;
        fb_hline(fb, end_a, 58, mix_x - end_a, wire_a);
    }

    /* Row B (bottom) */
    if (nb == 0) {
        fb_hline(fb, par_x0, 121, mix_x - par_x0, wire_b);
    } else {
        for (int i = 0; i < nb; i++) {
            int bx = par_x0 + i * (tw + par_gap);
            if (i + 1 < nb) fb_hline(fb, bx + tw, 121, par_gap, wire_b);
            draw_block_tile(fb, bx, 100, tw, th, rowb_idx[i], dim_b, st, t);
        }
        int end_b = par_x0 + (nb - 1) * (tw + par_gap) + tw;
        fb_hline(fb, end_b, 121, mix_x - end_b, wire_b);
    }

    /* Mix merge & 3x3 accent node */
    fb_vline(fb, mix_x, 58, 64, wire_main);
    fb_fill_rect(fb, mix_x - 1, 89, 3, 3, t->accent);

    int post_end = mix_x;
    if (npost > 0) {
        int post_x0 = mix_x + fork_gap;
        fb_hline(fb, mix_x, 90, post_x0 - mix_x, wire_main);
        for (int i = 0; i < npost; i++) {
            int bx = post_x0 + i * (tw + gap);
            if (i + 1 < npost) fb_hline(fb, bx + tw, 90, gap, wire_main);
            draw_block_tile(fb, bx, 69, tw, th, post_idx[i], false, st, t);
        }
        post_end = post_x0 + (npost - 1) * (tw + gap) + tw;
    }
    if (st->has_add) {
        fb_hline(fb, post_end, 90, 4, wire_main);
        post_end += 4;
        draw_add_tile(fb, post_end, 72, add_w, 36, st->chain_focus == UI_CF_ADD, t);
        post_end += add_w;
    }
    int out_w = (314 - post_end >= 24) ? 7 : 3;
    fb_hline(fb, post_end, 90, out_w, wire_main);
    fb_draw_text(fb, post_end + out_w + 1, 86, (post_end + out_w + 19 <= 318) ? "OUT" : "O", t->muted, 1);
}

UI_CUSTOM_FN static void draw_inspector_msg(uint16_t *fb, const ui_custom_theme_t *t, uint16_t stripe_col,
                                            const char *title, const char *badge, const char *desc)
{
    fb_fill_rect(fb, 7, 162, 3, 48, stripe_col);
    int st_w = fb_measure_aa(badge, &font_small) + 12;
    if (st_w < 30) st_w = 30;
    int st_x = UI_CUSTOM_W - 14 - st_w;
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(161, 18, &font_small), title, t->text, &font_small, st_x - 22);
    fb_fill_rrect(fb, st_x, 162, st_w, 16, 3, t->surface2);
    fb_draw_rrect(fb, st_x, 162, st_w, 16, 3, stripe_col, 1);
    fb_draw_aa_centered(fb, st_x + st_w / 2, fb_aa_vcenter_y(162, 16, &font_small), badge, stripe_col, &font_small);
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(182, 26, &font_small), desc, t->muted, &font_small, UI_CUSTOM_W - 28);
}

UI_CUSTOM_FN static void draw_inspector_block(uint16_t *fb, const ui_custom_home_state_t *st,
                                              const ui_custom_theme_t *t, const ui_custom_block_t *sel,
                                              bool is_split)
{
    char buf[40];
    fb_fill_rect(fb, 7, 162, 3, 48, sel->active ? sel->color : t->dim);

    const char *st_txt = sel->active ? "ON" : "BYPASS";
    char move_badge[12];
    if (st->moving_block && st->move_total > 0u) {
        char *mo = c_put(move_badge, "POS ");
        mo = c_put_u(mo, st->move_pos);
        *mo++ = '/';
        c_put_u(mo, st->move_total);
        st_txt = move_badge;
    }
    int st_w = fb_measure_aa(st_txt, &font_small) + 12;
    if (st_w < 32) st_w = 32;
    int st_x = UI_CUSTOM_W - 14 - st_w;

    char *o = buf;
    if (st->moving_block) o = c_put(o, "MOVING ");
    o = c_put(o, sel->name);
    if (!st->moving_block && sel->model[0]) {
        o = c_put(o, "  ");
        c_put(o, sel->model);
    }
    fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(161, 18, &font_small), buf,
                   st->moving_block ? t->accent : t->text, &font_small, st_x - 22);

    fb_fill_rrect(fb, st_x, 162, st_w, 16, 3, st->moving_block ? t->surface2 : (sel->active ? sel->bg : t->surface2));
    fb_draw_rrect(fb, st_x, 162, st_w, 16, 3, st->moving_block ? t->accent : (sel->active ? sel->color : t->dim), 1);
    fb_draw_aa_centered(fb, st_x + st_w / 2, fb_aa_vcenter_y(162, 16, &font_small), st_txt,
                        st->moving_block ? t->accent : (sel->active ? sel->color : t->muted), &font_small);

    if (st->moving_block) {
        fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(182, 26, &font_small),
                       "TURN KNOB TO REORDER  |  CLICK TO PLACE", t->muted, &font_small, UI_CUSTOM_W - 28);
        return;
    }
    if (is_split && !st->split_view && !sel->params[0].valid) {
        fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(182, 26, &font_small),
                       "PRESS KNOB TO EDIT PARALLEL ROWS A / B", t->muted, &font_small, UI_CUSTOM_W - 28);
        return;
    }

    for (int p = 0; p < 3; p++) {
        const ui_custom_param_t *prm = &sel->params[p];
        int px = 16 + p * 98;
        if (prm->valid) {
            int lw = fb_measure_text(prm->label, 1);
            int vx = px + lw + 5;
            int vw = 88 - (lw + 5);
            fb_draw_text(fb, px, 186, prm->label, t->muted, 1);
            if (vw > 0 && fb_measure_aa(prm->value, &font_small) <= vw)
                fb_draw_aa_max(fb, vx, 181, prm->value, t->text, &font_small, vw);
            else if (vw > 0)
                fb_draw_text_max(fb, vx, 186, prm->value, t->text, 1, vw);
            fb_fill_rrect(fb, px, 201, 88, 6, 2, t->surface2);
            int pw = (88 * (int)(prm->pct > 100u ? 100u : prm->pct) + 50) / 100;
            if (pw < 2) pw = 2;
            fb_fill_rrect(fb, px, 201, pw, 6, 2, sel->active ? sel->color : t->dim);
        } else {
            fb_draw_aa(fb, px, 181, "---", t->dim, &font_small);
            fb_fill_rrect(fb, px, 201, 88, 6, 2, t->surface2);
        }
    }
}

UI_CUSTOM_COLD void ui_render_chain_view(uint16_t *fb, const ui_custom_home_state_t *st,
                                         const ui_custom_theme_t *t)
{
    char buf[36];
    uint16_t ink_on_acc = t->is_light ? UI_RGB565(0xFF, 0xFF, 0xFF) : t->bg;
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, UI_CUSTOM_H, t->bg);

    /* 1. Top Bar (y = 0..25) - reflects exact knob order: Menu/Back -> Preset -> Gear -> Scene */
    fb_fill_rect(fb, 0, 0, UI_CUSTOM_W, 26, t->surface);
    fb_hline(fb, 0, 25, UI_CUSTOM_W, t->border);

    int tx = 6;
    if (st->has_menu_icon) {
        bool mfoc = (st->chain_focus == UI_CF_MENU);
        int mw = st->is_perf_mode ? 26 : 42;
        const char *ml = st->is_perf_mode ? "<<" : "MENU";
        fb_card_box(fb, 4, 4, mw, 18, 3, mfoc ? t->accent : t->surface2,
                    mfoc ? t->text : t->border, mfoc ? 2 : 1);
        fb_draw_aa_centered(fb, 4 + mw / 2, fb_aa_vcenter_y(4, 18, &font_small), ml,
                            mfoc ? ink_on_acc : t->accent, &font_small);
        tx = 4 + mw + 4;
    }

    {
        bool pfoc = (st->chain_focus == UI_CF_PRESET);
        char *o = buf;
        *o++ = 'P';
        if (st->preset_num > 0) o = c_put_pad2(o, st->preset_num);
        else o = c_put(o, "--");
        *o++ = ' ';
        o = c_put(o, st->short_name[0] ? st->short_name : "NO PRESET");
        if (st->preset_edited) c_put(o, "*");
        int pw = st->has_menu_icon ? (st->is_perf_mode ? 96 : 82) : 110;
        int py = fb_aa_vcenter_y(4, 18, &font_small);
        if (pfoc) {
            fb_card_box(fb, tx, 4, pw, 18, 3, t->accent, t->text, 1);
            fb_draw_aa_max(fb, tx + 4, py, buf, ink_on_acc, &font_small, pw - 8);
        } else {
            fb_draw_aa_max(fb, tx + 2, py, buf, t->text, &font_small, pw - 4);
        }
        tx += pw + 3;
    }

    if (st->has_preset_page) {
        bool gfoc = (st->chain_focus == UI_CF_GEAR);
        fb_card_box(fb, tx, 4, 18, 18, 3, gfoc ? t->accent : t->surface2,
                    gfoc ? t->text : t->border, gfoc ? 2 : 1);
        fb_draw_icon8(fb, tx + 5, 9, icon8_gear, gfoc ? ink_on_acc : t->muted);
        tx += 21;
    }

    if (st->show_scenes) {
        static const char *const UI_CUSTOM_RO sc_short[4] = {
            "S1 CLN", "S2 LEAD", "S3 AMB", "S4 SOLO"
        };
        const char *sc = sc_short[st->active_scene & 3u];
        bool sfoc  = (st->chain_focus == UI_CF_SCENE);
        bool spick = (st->chain_focus == UI_CF_SCENE_PICK);
        fb_card_box(fb, tx, 4, 60, 18, 3, spick ? t->accent : t->amber_dark,
                    spick ? t->text : (sfoc ? t->accent : t->amber), (sfoc || spick) ? 2 : 1);
        fb_draw_aa_centered(fb, tx + 30, fb_aa_vcenter_y(4, 18, &font_small), sc,
                            spick ? ink_on_acc : (sfoc ? t->text : t->amber), &font_small);
        tx += 63;
    }

    {
        uint16_t dc = dsp_load_color(st->dsp_load, t);
        int avail = 264 - tx;
        char *o = c_put_u(buf, st->dsp_load);
        c_put(o, "%");
        if (avail >= 58) {
            int bw = (avail >= 72) ? 32 : 20;
            int fill_w = (bw * (int)(st->dsp_load > 100u ? 100u : st->dsp_load) + 50) / 100;
            if (st->dsp_load > 0 && fill_w < 2) fill_w = 2;
            fb_fill_rrect(fb, tx, 10, bw, 6, 2, t->surface2);
            if (fill_w > 0) fb_fill_rrect(fb, tx, 10, fill_w, 6, 2, dc);
            fb_draw_aa(fb, tx + bw + 3, fb_aa_vcenter_y(0, 26, &font_small), buf, dc, &font_small);
        } else if (avail >= 30) {
            fb_draw_aa(fb, tx, fb_aa_vcenter_y(0, 26, &font_small), buf, dc, &font_small);
        }
    }

    {
        const char *mstr = st->split_view ? "SPLIT" : (st->free_chain ? "FREE" : "FIX");
        fb_card_box(fb, 268, 4, 46, 18, 3, t->surface2, t->accent, 1);
        fb_draw_aa_centered(fb, 291, fb_aa_vcenter_y(4, 18, &font_small), mstr, t->accent, &font_small);
    }

    /* 2. Routing Canvas (y = 26..156) */
    if (st->free_chain && st->has_split)
        render_free_split_routing(fb, st, t);
    else
        render_fixed_or_linear_routing(fb, st, t);

    /* 3. Context-Aware Inspector Card (y = 158..214) */
    fb_card_box(fb, 6, 158, UI_CUSTOM_W - 12, 56, 5, t->surface,
                (st->chain_focus != UI_CF_BLOCK || st->moving_block) ? t->accent : t->border, 1);

    if (st->chain_focus == UI_CF_PRESET) {
        char *o = c_put(buf, "PRESET ");
        if (st->preset_num > 0) o = c_put_pad2(o, st->preset_num);
        else o = c_put(o, "--");
        *o++ = ' ';
        c_put(o, st->short_name[0] ? st->short_name : "NO PRESET");
        draw_inspector_msg(fb, t, t->accent, buf, "LIST", "PRESS KNOB TO BROWSE & LOAD PRESETS");
    } else if (st->chain_focus == UI_CF_GEAR) {
        draw_inspector_msg(fb, t, t->accent, "PRESET SETTINGS", "OPT", "CHAIN MODE, CLEAR CHAIN, SAVE / RENAME");
    } else if (st->chain_focus == UI_CF_SCENE || st->chain_focus == UI_CF_SCENE_PICK) {
        static const char *const UI_CUSTOM_RO sc_full[4] = {
            "SCENE 1: CLEAN", "SCENE 2: LEAD", "SCENE 3: AMBIENT", "SCENE 4: SOLO"
        };
        bool spick = (st->chain_focus == UI_CF_SCENE_PICK);
        draw_inspector_msg(fb, t, t->amber, sc_full[st->active_scene & 3u],
                           spick ? "TURN" : "PICK",
                           spick ? "TURN KNOB TO SWITCH SCENE, PRESS WHEN DONE"
                                 : "PRESS KNOB TO SELECT SCENE (1-4)");
    } else if (st->chain_focus == UI_CF_MENU) {
        draw_inspector_msg(fb, t, t->accent,
                           st->is_perf_mode ? "BACK TO PERFORMANCE HOME" : "QUICK MENU",
                           st->is_perf_mode ? "PERF" : "MENU",
                           st->is_perf_mode ? "PRESS KNOB TO RETURN TO PERFORMANCE VIEW"
                                            : "SAVE, TUNER, LOOPER, DRUMS, MIXER");
    } else if (st->chain_focus == UI_CF_ADD0 || st->chain_focus == UI_CF_ADD ||
               st->chain_focus == UI_CF_ADDA || st->chain_focus == UI_CF_ADDB) {
        const char *where = st->chain_focus == UI_CF_ADD0 ? "ADD BLOCK (START)"
                          : st->chain_focus == UI_CF_ADDA ? "ADD TO SPLIT ROW A"
                          : st->chain_focus == UI_CF_ADDB ? "ADD TO SPLIT ROW B"
                                                          : "ADD BLOCK (END)";
        draw_inspector_msg(fb, t, t->accent, where, "ADD +", "PRESS KNOB TO INSERT A BLOCK INTO CHAIN");
    } else if (st->chain_focus == UI_CF_BACK) {
        draw_inspector_msg(fb, t, t->accent, "EXIT SPLIT VIEW", "BACK", "PRESS KNOB TO RETURN TO MAIN CHAIN");
    } else if (st->chain_focus == UI_CF_SPLIT && st->has_split) {
        draw_inspector_block(fb, st, t, &st->split_block, true);
    } else if (st->block_count > 0) {
        int sidx = (st->selected_block >= 0 && st->selected_block < st->block_count)
                 ? st->selected_block : 0;
        draw_inspector_block(fb, st, t, &st->blocks[sidx], false);
    } else {
        fb_fill_rect(fb, 7, 162, 3, 48, t->dim);
        fb_draw_aa(fb, 16, fb_aa_vcenter_y(161, 18, &font_small), "NO BLOCK SELECTED", t->muted, &font_small);
        fb_draw_aa_max(fb, 16, fb_aa_vcenter_y(182, 26, &font_small),
                       "PRESS KNOB TO ADD BLOCKS TO FREE CHAIN", t->dim, &font_small, UI_CUSTOM_W - 28);
    }

    /* 4. Bottom Context Hint Bar (y = 217..239) */
    fb_fill_rect(fb, 0, 217, UI_CUSTOM_W, 23, t->surface);
    fb_hline(fb, 0, 217, UI_CUSTOM_W, t->border);
    {
        const char *hint = st->moving_block
            ? "[ENC] MOVE  [CLK] PLACE  [HOME] CANCEL"
            : (st->chain_focus == UI_CF_SCENE_PICK
                ? "[ENC] SCENE 1-4  [CLK/HOME] DONE"
                : (st->chain_focus != UI_CF_BLOCK
                    ? "[ENC] NAVIGATE  [CLK] OPEN  [HOME] BACK"
                    : (st->is_tiny_stomp
                        ? "[ENC] NAV  [CLK] EDIT  [HOLD] BACK/MOVE"
                        : "[HOME] PERF  [ENC] NAV  [HOLD] MOVE")));
        if (fb_measure_aa(hint, &font_small) <= UI_CUSTOM_W - 10)
            fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(217, 23, &font_small), hint, t->muted, &font_small);
        else
            fb_draw_text_centered(fb, UI_CUSTOM_W / 2, 225, hint, t->muted, 1);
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
    static const char *const UI_CUSTOM_RO items[UI_CUSTOM_MENU_ITEMS] = {
        "SYSTEM SETTINGS", "PRESET OPTIONS", "SAVE PRESET", "HOME VIEW",
        "TUNER", "LOOPER", "DRUM MACHINE", "MIXER & OUT", "GLOBAL EQ"
    };
    fb_dim_screen(fb, t->is_light);

    const int mx = 32, my = 12, mw = 256, mh = 216;
    fb_card_box(fb, mx, my, mw, mh, 6, t->surface, t->accent, 2);

    fb_draw_aa(fb, mx + 10, fb_aa_vcenter_y(my + 2, 20, &font_small), "QUICK MENU", t->accent, &font_small);
    const char *hw = st->is_tiny_stomp ? "TINY" : "DUAL";
    fb_card_box(fb, mx + mw - 50, my + 4, 40, 16, 3, t->surface2, t->border, 1);
    fb_draw_aa_centered(fb, mx + mw - 30, fb_aa_vcenter_y(my + 4, 16, &font_small), hw, t->muted, &font_small);
    fb_hline(fb, mx + 6, my + 23, mw - 12, t->border);

    for (int i = 0; i < UI_CUSTOM_MENU_ITEMS; i++) {
        int rx = mx + 8;
        int ry = my + 27 + i * 19;
        int rw = mw - 16;
        int rh = 18;
        bool sel = ((int)st->menu_idx == i);

        if (sel) {
            fb_card_box(fb, rx, ry, rw, rh, 4, t->surface2, t->accent, 1);
            fb_fill_rect(fb, rx + 1, ry + 3, 2, rh - 6, t->accent);
        }
        fb_draw_aa(fb, rx + 8, fb_aa_vcenter_y(ry, rh, &font_small), items[i],
                   sel ? t->text : t->muted, &font_small);

        const char *pill = st->menu_pills[i];
        if (pill[0]) {
            int pw = fb_measure_aa(pill, &font_small) + 12;
            int px = rx + rw - pw - 4;
            fb_card_box(fb, px, ry + 1, pw, 16, 3, sel ? t->bg : t->surface2,
                        sel ? t->accent : t->border, 1);
            fb_draw_aa_centered(fb, px + pw / 2, fb_aa_vcenter_y(ry + 1, 16, &font_small),
                                pill, sel ? t->accent : t->dim, &font_small);
        }
    }

    fb_hline(fb, mx + 6, my + mh - 18, mw - 12, t->border);
    fb_draw_aa_centered(fb, mx + mw / 2, fb_aa_vcenter_y(my + mh - 17, 16, &font_small),
                        "[CLK] OK  [ESC/HOLD] BACK", t->muted, &font_small);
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

    int pw = fb_measure_aa(st->popup_text, &font_small) + 24;
    if (pw > UI_CUSTOM_W - 16) pw = UI_CUSTOM_W - 16;
    int ph = 22;
    int px = (UI_CUSTOM_W - pw) / 2;
    int py = 28;

    fb_fill_rrect(fb, px, py, pw, ph, 4, t->surface2);
    fb_draw_rrect(fb, px, py, pw, ph, 4, border_col, 1);
    fb_fill_rect(fb, px + 6, py + 9, 4, 4, border_col);
    fb_draw_aa_max(fb, px + 14, fb_aa_vcenter_y(py, ph, &font_small),
                   st->popup_text, t->text, &font_small, pw - 18);
}

UI_CUSTOM_COLD void ui_draw_hold_overlay(uint16_t *fb, const ui_custom_home_state_t *st,
                                         const ui_custom_theme_t *t)
{
    if (st->hold_pct == 0) return;
    const int ow = 184, oh = 46;
    const int ox = (UI_CUSTOM_W - ow) / 2;
    const int oy = (UI_CUSTOM_H - oh) / 2;
    const char *lbl = st->hold_label[0] ? st->hold_label : "HOLD: BACK";

    fb_fill_rrect(fb, ox, oy, ow, oh, 6, t->surface2);
    fb_draw_rrect(fb, ox, oy, ow, oh, 6, t->amber, 2);
    fb_draw_aa_centered(fb, UI_CUSTOM_W / 2, fb_aa_vcenter_y(oy + 2, 22, &font_small), lbl, t->text, &font_small);

    int bar_w = ow - 32;
    int pct = st->hold_pct > 100u ? 100 : (int)st->hold_pct;
    int fill_w = (bar_w * pct + 50) / 100;
    if (fill_w < 2) fill_w = 2;
    fb_fill_rrect(fb, ox + 16, oy + 28, bar_w, 8, 3, t->bg);
    fb_fill_rrect(fb, ox + 16, oy + 28, fill_w, 8, 3, t->amber);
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
