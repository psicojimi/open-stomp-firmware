/* Open Stomp effect modules: what the pedal and a loaded module share (C and C++). An effect author never uses
 * this: tools/osfx.py build wraps the effect and writes the file.
 *
 * The file (.osfx, little-endian):
 *   struct osfx_header                     128 bytes
 *   struct osfx_knob     [nknobs]          32 bytes each
 *   char                 [nlabels][12]     the list knobs' labels, in knob order
 *   code                 code_size bytes   linked at 0: loaded into the pedal's module area (ITCM), run there
 *   data                 data_size bytes   linked at OSFX_DATA_BASE (64-byte aligned): copied into the module's RAM,
 *                                          then bss_size zeroes
 *   relocations          nreloc x u32      words holding an address, to move by where it was loaded:
 *                                            bit 31: the word is in data (else code); bit 30: the address points
 *                                            into data (else code); bits 0..29: the word's byte offset
 * crc: CRC-32 (IEEE) of the whole file with the crc field as zero.
 *
 * The module's RAM, from its start (64-byte aligned): stack (stack bytes, growing down to the start), struct
 * osfx_call, then from the next 64-byte boundary data and bss, then from the next one the arena (arena bytes:
 * Host::alloc). The pedal calls entry(&call) unprivileged (drivers/modfx.c): the module can
 * read and run its code, and write its RAM; anything else faults, and the pedal switches it off. */
#ifndef OSFX_ABI_H
#define OSFX_ABI_H
#include <stdint.h>

#define OSFX_MAGIC      0x5846534Fu     /* "OSFX" */
#define OSFX_FORMAT     2u              /* 2: the header's identity (id, author, version) */
#define OSFX_ABI        3u              /* struct osfx_call, and what START / PROCESS do (os::Slot's behaviour);
                                           2: stereo (y, chans); 3: up to 16 knobs (kn_more). An older module (2:
                                           at most 8 knobs) runs as it is: 3 only adds to the end. tools/osfx.py
                                           says 3 only for a module that needs it, so the others load anywhere */
#define OSFX_ABI_MIN    2u              /* the oldest the pedal loads */
#define OSFX_DATA_BASE  0x10000000u     /* where data is linked (code is linked at 0) */
#define OSFX_MAX_KNOBS  16
#define OSFX_CALL_KNOBS 8               /* of them in kn, the rest in kn_more (ABI 3) */
#define OSFX_MAX_BLOCK  64
#define OSFX_ABOUT_MAX  60

enum { OSFX_OP_START = 1, OSFX_OP_PROCESS = 2 };
enum { OSFX_FLAG_RING_OUT = 1u,         /* its output rings on after its input stops (a delay, a reverb) */
       OSFX_FLAG_STEREO = 2u,           /* it plays left and right (x, y); without it, the pedal gives it mono */
       OSFX_FLAG_SKIN = 4u,             /* build 194: the last bytes of `code` are a struct osfx_skin */
       OSFX_FLAG_VIEW = 8u,           /* build 202: a view sits at the end of `code`, before the skin if any */
       OSFX_FLAG_ART = 16u,             /* build 204: colour art in `code`, before the view and the skin */
       OSFX_FLAG_TAGS = 32u };          /* build 204: search words in `code`, before the art, view and skin */
#define OSFX_ID_LEN     24              /* the id: [a-z0-9] then [a-z0-9._-], e.g. "jane.fuzz-face": a preset
                                           finds its module by it (by its number, osfx_number) */

#define OSFX_F_CUT      1u              /* a silent preset change: an effect that is off is off at once (no fade) */
struct osfx_call {                      /* in the module's RAM: the pedal fills it, entry() reads and answers */
    uint32_t op;
    int32_t result;                     /* START: 1 started, 0 refused (memory, knobs) */
    int32_t n, on;                      /* PROCESS: samples in x (<= OSFX_MAX_BLOCK); the switch */
    float k_ctl, bpm, fs;               /* the knobs' glide this block; tempo; START: the sample rate */
    uint32_t arena_floats;              /* START: the arena (Host::alloc's memory) */
    float *arena;
    uint32_t flags;                     /* PROCESS: OSFX_F_* (SDK effects ignore them) */
    int32_t chans;                      /* PROCESS: 1 a mono block: x in, only x out is used (y unset; a stereo
                                           effect may skip its right side); 2 stereo: x left, y right, in and out
                                           (only for OSFX_FLAG_STEREO: the host copies x into y when the chain is
                                           still mono there) */
    uint32_t reserved;
    float kn[OSFX_CALL_KNOBS];          /* PROCESS: the knobs, in the effect's order (the first 8) */
    float x[OSFX_MAX_BLOCK];            /* PROCESS: the block, processed in place (a mono effect: only x) */
    float y[OSFX_MAX_BLOCK];            /* PROCESS, chans 2: the right side, in place */
    float kn_more[OSFX_MAX_KNOBS - OSFX_CALL_KNOBS];   /* ABI 3: the knobs from the 9th on */
};

struct osfx_header {
    uint32_t magic;
    uint16_t format, abi;
    uint32_t file_size, crc;
    uint32_t code_size, data_size, bss_size;
    uint32_t entry;                     /* offset in code (Thumb: odd) */
    uint32_t nreloc;
    uint32_t stack, arena;              /* bytes */
    uint32_t cost;                      /* instructions per 32-sample block (tools/osfx.py bench), 0: not measured */
    uint32_t flags;
    uint8_t kind, nknobs, nlabels;      /* kind: 0 Drive, 1 Mod, 2 Delay, 3 Reverb, 4 Other (os::Kind) */
    uint8_t block;                      /* build 177: 0 the kind's block, else 5 Amp, 6 Comp, 7 Gate, 8 Wah, 9 Eq (os::Kind): the block it is
                                           for; its kind is then Drive, and firmware before that (which doesn't read
                                           this) plays it in OD/FX */
    char name[24];
    /* format 2 */
    char id[OSFX_ID_LEN];               /* zero-padded; see OSFX_ID_LEN */
    char author[16];                    /* zero-padded */
    uint16_t version;                   /* the module's own (1, 2, ...): a newer one replaces an older one */
    uint16_t about_len;                 /* build 186: the short description (ASCII, no terminator), 0: none. It sits */
    uint32_t about_off;                 /* at this offset inside `code`, after the program: older firmware loads it as
                                           code it never runs, so the file still installs there */
};
struct osfx_knob {
    char name[16];
    float lo, hi, def;
    uint8_t unit, taper, nlabels, reserved;
};

/* build 194: how the pedal's CUSTOM style (build 196) draws the effect. Data only, never run; older firmware loads it as part of the
 * code and ignores it. All fields little-endian; a value out of range draws as 0. */
#define OSFX_SKIN_MAGIC 0x314E4B53u     /* "SKN1" */
#define OSFX_SKIN_NORMAL  1u            /* views: */
#define OSFX_SKIN_COMPACT 2u
struct osfx_face {
    uint8_t shape;                      /* 0 round, 1 square, 2 chamfer, 3 arch, 4 amp head (build 195) */
    uint8_t pattern;                    /* 0 plain, 1 stripes, 2 pinstripes, 3 diagonal, 4 checks, 5 dots, 6 two-tone,
                                           7 zigzag, 8 frame */
    uint8_t cap;                        /* the knobs: 0 black, 1 cream, 2 chrome, 3 accent (normal view only) */
    uint8_t plate;                      /* behind the name: 0 none, 1 light, 2 dark */
};
struct osfx_skin {
    uint32_t magic;
    uint8_t version, views;             /* 1; OSFX_SKIN_NORMAL | OSFX_SKIN_COMPACT */
    uint16_t body, accent, reserved;    /* RGB565 */
    struct osfx_face face[2];           /* [0] normal, [1] compact */
    uint16_t art[16];                   /* the normal view's emblem, 16x16, a row each, bit 15 the leftmost */
    uint16_t art_compact[12];           /* the compact one's, 12x12, bit 11 the leftmost */
};

/* build 202: what the pedal and the Managers draw on the effect's page. Data only; older firmware ignores it. At the
 * end of `code` (before the skin): the payload (4-byte aligned), then struct osfx_view_tail. Knobs are indices in the
 * effect's order, OSFX_NO_KNOB: none. */
/* build 204: the colour art CUSTOM prints on the pedal. Data only; older firmware ignores it. At the end of `code`,
 * before the view and the skin: struct osfx_art (4-byte aligned), then a struct osfx_view_tail (size = the art's, type
 * 1, version 1, magic OSFX_ART_MAGIC). Pixels are 4 bits, the left one in the high half: indices into pal. */
#define OSFX_TAGS_MAGIC 0x31474154u     /* "TAG1": the words (ASCII, zero-padded to 4 bytes), then a struct
                                           osfx_view_tail (size = the padded words', type 1, version 1) */
#define OSFX_TAGS_MAX   120u
#define OSFX_ART_MAGIC  0x31545241u     /* "ART1" */
struct osfx_art {
    uint16_t pal[16];                   /* RGB565; [0]: the skin's body colour (see-through in pic and mini) */
    uint8_t bg[1680];                   /* 40 x 84 */
    uint8_t pic[400];                   /* 32 x 25 */
    uint8_t mini[128];                  /* 16 x 16 */
};

#define OSFX_VIEW_MAGIC 0x31574956u     /* "VIW1" */
#define OSFX_VIEW_EQ    1u
#define OSFX_VIEW_MIC   2u
#define OSFX_VIEW_BANDS 12u
#define OSFX_NO_KNOB    0xFFu
struct osfx_view_tail { uint16_t size; uint8_t type, version; uint32_t magic; };   /* size: the payload's; version 1 */
struct osfx_view_eq {                   /* then bands x struct osfx_band. Level (dB) = knob x mul + add */
    uint8_t bands, level_knob, reserved[2];
    float level_mul, level_add;
};
struct osfx_band {
    uint8_t kind;                       /* 0 peak, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut */
    uint8_t f_knob, g_knob, reserved;
    float f, f_lo, f_hi;                /* Hz = clamp(knob x f, f_lo, f_hi); no knob: f */
    float g_mul, g_add;                 /* dB = knob x g_mul + g_add; no knob: g_add */
    float q, q_db;                      /* Q = q + q_db x |dB| (peaks) */
};
struct osfx_view_mic {
    uint8_t x, y, z, tilt, floor, spot, dist, mic;   /* knobs */
    uint8_t flip, reserved[3];          /* flip bit 0 x, 1 y, 2 z: the knob's high end is left / down / near */
};

/* a file's versions: ones this pedal loads (more than 8 knobs: ABI 3) */
static inline int osfx_loads(uint32_t format, uint32_t abi, uint32_t nknobs)
{
    return format == OSFX_FORMAT && abi >= OSFX_ABI_MIN && abi <= OSFX_ABI &&
           nknobs <= (abi >= 3u ? (uint32_t)OSFX_MAX_KNOBS : (uint32_t)OSFX_CALL_KNOBS);
}

#ifdef __cplusplus
static_assert(sizeof(osfx_header) == 128 && sizeof(osfx_knob) == 32 && sizeof(osfx_skin) == 76 &&
              sizeof(osfx_view_tail) == 8 && sizeof(osfx_view_eq) == 12 && sizeof(osfx_band) == 32 && sizeof(osfx_view_mic) == 12, "osfx: file layout");
#endif

/* A module's number: how a preset stores it (a block's type value; exact in a float). The firmware's own types keep
 * their small numbers (0, 1, ...) in presets; every other module is OSFX_NUM_BASE and up: FNV-1a of the id. */
#define OSFX_NUM_BASE   0x800000u
static inline uint32_t osfx_number(const char *id)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < OSFX_ID_LEN && id[i]; i++) { h ^= (uint8_t)id[i]; h *= 16777619u; }
    return OSFX_NUM_BASE | (h & 0x7FFFFFu);
}
#endif
