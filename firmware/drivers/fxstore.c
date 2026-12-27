/* v77: installed effect modules and the registry (fxstore.h) */
#include "fxstore.h"
#include "flash.h"
#include "modfx.h"
#include "rt.h"

extern const uint8_t fxpack_z[];       /* tools/fxmods.py: the pack, compressed ("FXPZ"; or as it is: "FXPK") */
extern uint8_t fxpack_ram[];           /* (.sdram, the pack's size) where it is unpacked */
#define PACKZ_MAGIC 0x5A505846u        /* "FXPZ" */
static const uint8_t *fxpack;          /* the pack, unpacked (0 until pack(): none if it doesn't unpack) */

/* only the main loop's, and rarely: in flash (as fxmods.c; not what writes the flash) */
#ifdef FXMODS_NO_COLD
#define COLD
#else
#define COLD __attribute__((section(".res.code"), noinline))
#endif

#define PACK_MAGIC 0x4B505846u                             /* "FXPK" */
#define REC_MAGIC  0x54535846u                             /* "FXST" */
#define HID_MAGIC  0x44485846u                             /* "FXHD" */
#define HID_MAX    64

struct fxstore_rec {                                       /* a place's first 64 bytes */
    uint32_t magic, size, crc, num;                        /* crc: the file's own (its header's) */
    char id[OSFX_ID_LEN];
    uint32_t reserved[6];
};
struct hidden {                                            /* place 0's first sector */
    uint32_t magic, n;
    char id[HID_MAX][OSFX_ID_LEN];
    uint32_t crc;                                          /* of everything before it */
};

static __attribute__((section(".sdram"), aligned(8))) struct fxreg R[FXREG_MAX];
static __attribute__((section(".sdram"), aligned(8))) struct hidden H;
static int nreg, used;
static uint32_t gen = 1;


/* tools/fxmods.py: LZMA (its raw stream; lc 1, lp 1, pb 1), written from the format's public-domain specification: a
 * range decoder over adaptive bits, literals after the byte before them and, after a match, the byte it would have
 * gone on with, matches at new or one of the last four distances. (Build 178; LZ4 before, a third bigger.) */
enum { LEN_LOW = 2, LEN_MID = 18, LEN_HIGH = 34, LEN_N = 290,        /* a length coder: two choices, 2 x 8 low, 2 x 8 middle, 256 */
       P_MATCH = 0, P_REP = 24, P_G0 = 36, P_G1 = 48, P_G2 = 60, P_LONG = 72, P_SLOT = 96, P_SPEC = 352, P_ALIGN = 480,
       P_LEN = 496, P_RLEN = P_LEN + LEN_N, P_LIT = P_RLEN + LEN_N, P_N = P_LIT + 4 * 0x300 };
static __attribute__((section(".sdram"))) uint16_t unz_p[P_N];
struct unz { const uint8_t *s, *e; uint32_t range, code; int bad; };
COLD static uint32_t uz_norm(struct unz *z)
{
    if (z->range < 1u << 24) {
        z->range <<= 8;
        z->code = z->code << 8 | (z->s < z->e ? *z->s++ : (z->bad = 1, 0));
    }
    return z->range;
}
COLD static uint32_t uz_bit(struct unz *z, uint16_t *p)
{
    uint32_t v = *p, b = (uz_norm(z) >> 11) * v;
    if (z->code < b) { z->range = b; *p = (uint16_t)(v + ((2048u - v) >> 5)); return 0; }
    z->range -= b; z->code -= b; *p = (uint16_t)(v - (v >> 5));
    return 1;
}
COLD static uint32_t uz_tree(struct unz *z, uint16_t *p, int n)
{
    uint32_t m = 1;
    for (int i = 0; i < n; i++) m = m << 1 | uz_bit(z, p + m);
    return m - (1u << n);
}
COLD static uint32_t uz_rev(struct unz *z, uint16_t *p, int n)       /* (lowest bit first) */
{
    uint32_t m = 1, v = 0;
    for (int i = 0; i < n; i++) { uint32_t b = uz_bit(z, p + m); m = m << 1 | b; v |= b << i; }
    return v;
}
COLD static uint32_t uz_len(struct unz *z, uint16_t *p, uint32_t ps)
{
    if (!uz_bit(z, p)) return 2 + uz_tree(z, p + LEN_LOW + 8 * ps, 3);
    if (!uz_bit(z, p + 1)) return 10 + uz_tree(z, p + LEN_MID + 8 * ps, 3);
    return 18 + uz_tree(z, p + LEN_HIGH, 8);
}
/* n bytes out of the zn in s, or 0 */
COLD static uint32_t unlz(const uint8_t *s, uint32_t zn, uint8_t *d, uint32_t n)
{
    uint16_t *p = unz_p;
    struct unz z = {s, s + zn, ~0u, 0, 0};
    uint32_t o = 0, st = 0, r0 = 0, r1 = 0, r2 = 0, r3 = 0;
    for (int i = 0; i < P_N; i++) p[i] = 1024;
    for (int i = 0; i < 5 && z.s < z.e; i++) z.code = z.code << 8 | *z.s++;
    while (o < n && !z.bad) {
        uint32_t ps = o & 1u, len;
        if (!uz_bit(&z, p + P_MATCH + 2 * st + ps)) {      /* a literal */
            uint16_t *q = p + P_LIT + 0x300u * ((o & 1u) << 1 | (o ? d[o - 1] >> 7 : 0u));
            uint32_t m = 1;
            if (st >= 7) {
                uint32_t mb = d[o - r0 - 1];
                do {
                    uint32_t mt = mb >> 7 & 1u, b = uz_bit(&z, q + ((1u + mt) << 8) + m);
                    mb <<= 1; m = m << 1 | b;
                    if (mt != b) break;
                } while (m < 0x100);
            }
            while (m < 0x100) m = m << 1 | uz_bit(&z, q + m);
            d[o++] = (uint8_t)m;
            st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6;
            continue;
        }
        if (!uz_bit(&z, p + P_REP + st)) {                 /* a match at a new distance */
            r3 = r2; r2 = r1; r1 = r0;
            len = uz_len(&z, p + P_LEN, ps);
            st = st < 7 ? 7 : 10;
            uint32_t c = len - 2 < 3 ? len - 2 : 3, sl = uz_tree(&z, p + P_SLOT + 64 * c, 6);
            r0 = sl;
            if (sl >= 4) {
                int nb = (int)(sl >> 1) - 1;
                r0 = (2u | (sl & 1u)) << nb;
                if (sl < 14) r0 += uz_rev(&z, p + P_SPEC + r0 - sl, nb);
                else {
                    uint32_t v = 0;
                    for (int i = 0; i < nb - 4; i++) {
                        z.range = uz_norm(&z) >> 1;
                        v <<= 1;
                        if (z.code >= z.range) { z.code -= z.range; v |= 1; }
                    }
                    r0 += (v << 4) + uz_rev(&z, p + P_ALIGN, 4);
                }
            }
        } else {                                           /* one of the last four */
            if (!uz_bit(&z, p + P_G0 + st)) {
                if (!uz_bit(&z, p + P_LONG + 2 * st + ps)) {   /* (one byte) */
                    st = st < 7 ? 9 : 11;
                    if (r0 >= o) return 0;
                    d[o] = d[o - r0 - 1]; o++;
                    continue;
                }
            } else {
                uint32_t t = r1;
                if (uz_bit(&z, p + P_G1 + st)) {
                    t = r2;
                    if (uz_bit(&z, p + P_G2 + st)) { t = r3; r3 = r2; }
                    r2 = r1;
                }
                r1 = r0; r0 = t;
            }
            len = uz_len(&z, p + P_RLEN, ps);
            st = st < 7 ? 8 : 11;
        }
        if (r0 >= o || len > n - o) return 0;
        while (len--) { d[o] = d[o - r0 - 1]; o++; }
    }
    return o == n && !z.bad ? n : 0;
}
static void pack(void)                 /* once (the first registry build, at start-up) */
{
    if (fxpack) return;
    if (rd32le(fxpack_z) == PACK_MAGIC) { fxpack = fxpack_z; return; }     /* (as it is: the QEMU DSP check) */
    if (rd32le(fxpack_z) != PACKZ_MAGIC) return;
    uint32_t n = rd32le(fxpack_z + 4), crc = rd32le(fxpack_z + 8), zn = rd32le(fxpack_z + 12);
    if (unlz(fxpack_z + 16, zn, fxpack_ram, n) == n && crc32_image(fxpack_ram, n, CRC_NO_SKIP) == crc &&
        rd32le(fxpack_ram) == PACK_MAGIC) fxpack = fxpack_ram;
}
_Static_assert(FXSTORE_AREA1 + 14u * FXSTORE_PLACE == FXSTORE_BASE, "places 64..77 end where the store begins");
_Static_assert(FXSTORE_AREA2 + 25u * FXSTORE_PLACE == 0x00A90000u, "places 78..102 end at IR slot 101");
_Static_assert(FXSTORE_AREA3 + 50u * FXSTORE_PLACE == 0x00DB0000u, "places 103..152 end at preset 101");
_Static_assert(FXSTORE_PLACES == 63 + 14 + 25 + 50 && FXSTORE_PLACES < 256, "the places (fxreg.at: a byte)");
static uint32_t place_off(int p)
{
    uint32_t i = (uint32_t)p;
    if (i < 64u)  return FXSTORE_BASE  + i * FXSTORE_PLACE;
    if (i < 78u)  return FXSTORE_AREA1 + (i - 64u) * FXSTORE_PLACE;
    if (i < 103u) return FXSTORE_AREA2 + (i - 78u) * FXSTORE_PLACE;
    return FXSTORE_AREA3 + (i - 103u) * FXSTORE_PLACE;
}
#define NO_KIND 255
static int kind_of(const struct osfx_header *h)
{
    static const uint8_t t[10] = {1, 5, 6, 7, 1, 10, 11, 0, 8, 4};   /* osfx.py KINDS -> the block's (os_dsp.h DSP_KIND) */
    uint8_t k = h->format >= 2 && h->block ? h->block : h->kind;
    return k < sizeof t ? t[k] : NO_KIND;
}
static void cpy(char *d, const char *s, int n) { int i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; d[i] = 0; }
static int same(const char *a, const char *b) { for (int i = 0; i < OSFX_ID_LEN; i++) { if (a[i] != b[i]) return 0; if (!a[i]) return 1; } return 1; }

int fxreg_count(void) { return nreg; }
const struct fxreg *fxreg_at(int i) { return i >= 0 && i < nreg ? &R[i] : 0; }
uint32_t fxreg_gen(void) { return gen; }
int fxstore_used(void) { return used; }

static int id_ok(const char *id)
{
    int i = 0;
    for (; i < OSFX_ID_LEN && id[i]; i++) {
        char c = id[i];
        int al = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!al && (i == 0 || (c != '.' && c != '_' && c != '-'))) return 0;
    }
    return i > 0;
}

/* an entry from a file's header and knobs (f: the file's start, in RAM or the pack) */
static void fill(struct fxreg *r, const uint8_t *f, uint32_t size)
{
    const struct osfx_header *h = (const struct osfx_header *)f;
    r->kind = (uint8_t)kind_of(h);
    r->nknobs = h->nknobs > OSFX_MAX_KNOBS ? OSFX_MAX_KNOBS : h->nknobs;
    r->nlabels = h->nlabels > FXREG_LABELS ? FXREG_LABELS : h->nlabels;
    r->flags = h->flags; r->size = size; r->cost = h->cost;
    cpy(r->name, h->name, 24);
    if (h->format >= 2) { cpy(r->id, h->id, OSFX_ID_LEN); cpy(r->author, h->author, 16); r->version = h->version; }
    else { r->id[0] = r->author[0] = 0; r->version = 0; }
    r->num = r->id[0] ? osfx_number(r->id) : 0;
    const uint8_t *k = f + (h->format >= 2 ? sizeof(struct osfx_header) : 80u);   /* (format 1: an 80-byte header) */
    int left = h->nlabels;
    for (int i = 0; i < r->nknobs; i++) {
        __builtin_memcpy(&r->knob[i], k + 32u * (uint32_t)i, 32);
        r->knob[i].name[15] = 0;
        if (r->knob[i].nlabels > left) r->knob[i].nlabels = (uint8_t)left;   /* (labels it doesn't have: none) */
        left -= r->knob[i].nlabels;
    }
    const uint8_t *l = k + 32u * h->nknobs;
    for (int i = 0; i < r->nlabels; i++) { cpy(r->label[i], (const char *)l + 12 * i, 11); }
    r->about[0] = 0;
    r->skin.magic = 0;
    r->view_type = 0; r->view_len = 0; r->view_at = 0;
    r->art_at = 0;
    r->tags_at = 0; r->tags_len = 0;
}

/* build 194: where the skin is in the file (0: none): the last bytes of `code` */
static uint32_t skin_at(const struct osfx_header *h, uint32_t size)
{
    if (h->format < 2 || !(h->flags & OSFX_FLAG_SKIN) || h->code_size < sizeof(struct osfx_skin) || h->code_size > size) return 0;
    uint32_t at = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels + h->code_size - (uint32_t)sizeof(struct osfx_skin);
    return at < size && sizeof(struct osfx_skin) <= size - at ? at : 0;
}

/* build 202: the view at the end of `code` (before the skin): read where the module lies in flash */
static void view_read(struct fxreg *r, const struct osfx_header *h, uint32_t off, uint32_t size)
{
    struct osfx_view_tail t;
    if (h->format < 2 || !(h->flags & OSFX_FLAG_VIEW) || h->code_size > size) return;
    uint32_t skin = h->flags & OSFX_FLAG_SKIN ? (uint32_t)sizeof(struct osfx_skin) : 0u;
    if (h->code_size < skin + sizeof t) return;
    uint32_t end = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels + h->code_size - skin - (uint32_t)sizeof t;
    if (end + sizeof t > size || flash_read(off + end, &t, sizeof t)) return;
    if (t.magic != OSFX_VIEW_MAGIC || t.version != 1 || t.size > end) return;
    if (t.type == OSFX_VIEW_EQ ? t.size < sizeof(struct osfx_view_eq) ||
                                 t.size > sizeof(struct osfx_view_eq) + OSFX_VIEW_BANDS * sizeof(struct osfx_band)
                               : t.type != OSFX_VIEW_MIC || t.size != sizeof(struct osfx_view_mic)) return;
    r->view_type = t.type; r->view_len = t.size; r->view_at = off + end - t.size;
}

/* build 204: the colour art, before the view (if any) and the skin; call after view_read */
static void art_read(struct fxreg *r, const struct osfx_header *h, uint32_t off, uint32_t size)
{
    struct osfx_view_tail t;
    if (h->format < 2 || !(h->flags & OSFX_FLAG_ART) || h->code_size > size) return;
    uint32_t end = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels + h->code_size;
    uint32_t after = h->flags & OSFX_FLAG_SKIN ? (uint32_t)sizeof(struct osfx_skin) : 0u;
    if (h->flags & OSFX_FLAG_VIEW) {
        if (!r->view_type) return;
        end = r->view_at - off;                            /* (the view's payload starts 4-byte aligned after the art) */
        after = 0;
    }
    if (end < after + sizeof t + sizeof(struct osfx_art) || end > size) return;
    end -= after + (uint32_t)sizeof t;
    if (flash_read(off + end, &t, sizeof t)) return;
    if (t.magic != OSFX_ART_MAGIC || t.version != 1 || t.type != 1 || t.size != sizeof(struct osfx_art)) return;
    r->art_at = off + end - (uint32_t)sizeof(struct osfx_art);
}

/* build 204: the search words, before whatever else sits at the end of `code`; call after view_read and art_read */
static void tags_read(struct fxreg *r, const struct osfx_header *h, uint32_t off, uint32_t size)
{
    struct osfx_view_tail t;
    if (h->format < 2 || !(h->flags & OSFX_FLAG_TAGS) || h->code_size > size) return;
    uint32_t end = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels + h->code_size;
    if (h->flags & OSFX_FLAG_ART) { if (!r->art_at) return; end = r->art_at - off; }
    else if (h->flags & OSFX_FLAG_VIEW) { if (!r->view_type) return; end = r->view_at - off; }
    else if (h->flags & OSFX_FLAG_SKIN) end -= (uint32_t)sizeof(struct osfx_skin);
    if (end < sizeof t || end > size) return;
    end -= (uint32_t)sizeof t;
    if (flash_read(off + end, &t, sizeof t)) return;
    if (t.magic != OSFX_TAGS_MAGIC || t.version != 1 || t.type != 1 || t.size > OSFX_TAGS_MAX || t.size > end) return;
    r->tags_at = off + end - t.size; r->tags_len = t.size;
}

/* a module without a skin of its own: one made up from its number, the same each time */
static void skin_auto(struct osfx_skin *s, uint32_t num)
{
    static const uint16_t pal[12][2] = {{0xC8E4, 0xFF9B}, {0x1B5F, 0xFFE0}, {0x2589, 0xFFFF}, {0x8A3A, 0xFE60},
                                        {0xFC00, 0x18E3}, {0x0451, 0xF79E}, {0xF81F, 0x07FF}, {0x39E7, 0xFD20},
                                        {0xF6B2, 0xA000}, {0x5D1C, 0x1082}, {0x9E66, 0x2945}, {0x6008, 0xFC9F}};
    uint32_t h = num * 2654435761u;
    h ^= h >> 15;
    const struct osfx_face f = {(uint8_t)(h % 4u), (uint8_t)(1u + (h >> 4) % 8u), (uint8_t)((h >> 9) % 4u), (uint8_t)(1u + (h >> 12) % 2u)};
    __builtin_memset(s, 0, sizeof *s);
    s->magic = OSFX_SKIN_MAGIC; s->version = 1; s->views = OSFX_SKIN_NORMAL | OSFX_SKIN_COMPACT;
    s->body = pal[(h >> 16) % 12u][0]; s->accent = pal[(h >> 16) % 12u][1];
    s->face[0] = s->face[1] = f;
}

/* an installed one's: its own (checked), else (a new effect) one made up; one that replaces a factory effect without
 * its own keeps the factory's look */
static void skin_read(struct fxreg *r, const struct osfx_header *h, uint32_t off, uint32_t size)
{
    uint32_t at = skin_at(h, size);
    if (at && !flash_read(off + at, &r->skin, sizeof r->skin) && r->skin.magic == OSFX_SKIN_MAGIC && r->skin.version == 1 &&
        (r->skin.views & (OSFX_SKIN_NORMAL | OSFX_SKIN_COMPACT)))
        return;
    r->skin.magic = 0;
    if (r->val >= (int32_t)OSFX_NUM_BASE) skin_auto(&r->skin, r->num);
}

/* where the description is in the file (0: none) */
static uint32_t about_at(const struct osfx_header *h, uint32_t size)
{
    if (h->format < 2 || !h->about_len || h->about_len > OSFX_ABOUT_MAX || h->about_off > h->code_size ||
        h->about_len > h->code_size - h->about_off) return 0;
    uint32_t at = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels + h->about_off;
    return at < size && h->about_len <= size - at ? at : 0;
}
static void about_clean(char *s, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) if (s[i] < 32 || s[i] > 126) s[i] = ' ';
    s[n] = 0;
}

static int hidden(const char *id)
{
    for (uint32_t i = 0; i < H.n && i < HID_MAX; i++) if (same(H.id[i], id)) return 1;
    return 0;
}
static void read_hidden(void)
{
    H.n = 0;
    if (flash_read(FXSTORE_BASE, &H, sizeof H) || H.magic != HID_MAGIC || H.n > HID_MAX ||
        crc32_image((const uint8_t *)&H, (uint32_t)((const uint8_t *)&H.crc - (const uint8_t *)&H), CRC_NO_SKIP) != H.crc)
        { H.magic = HID_MAGIC; H.n = 0; }
}
static const char *write_hidden(void)
{
    H.magic = HID_MAGIC;
    H.crc = crc32_image((const uint8_t *)&H, (uint32_t)((const uint8_t *)&H.crc - (const uint8_t *)&H), CRC_NO_SKIP);
    if (flash_erase_4k(FXSTORE_BASE)) return "flash";
    if (H.n && flash_program(FXSTORE_BASE, &H, sizeof H)) return "flash";
    return 0;
}

static __attribute__((section(".ocram"), aligned(8))) uint8_t head[sizeof(struct osfx_header) + 32u * OSFX_MAX_KNOBS +
                                                                 12u * FXREG_LABELS];
COLD int fxreg_build(void)
{
    nreg = 0; used = 0;
    read_hidden();
    pack();
    if (fxpack && rd32le(fxpack) == PACK_MAGIC) {                      /* the factory modules, in the pack's order */
        uint32_t n = rd32le(fxpack + 4);
        for (uint32_t i = 0; i < n && i < 64u && nreg < FXREG_MAX; i++) {
            const uint8_t *e = fxpack + 8 + 12u * i;
            struct fxreg *r = &R[nreg];
            const uint8_t *m = fxpack + rd32le(e + 4);
            fill(r, m, rd32le(e + 8));
            uint32_t at = about_at((const struct osfx_header *)m, rd32le(e + 8));
            if (at) {
                uint32_t len = ((const struct osfx_header *)m)->about_len;
                __builtin_memcpy(r->about, m + at, len);
                about_clean(r->about, len);
            }
            r->kind = e[0];                                /* (the pack's own: the engine's kind) */
            r->val = e[1];
            r->at = (uint8_t)i;
            r->where = r->id[0] && hidden(r->id) ? FXR_HIDDEN : FXR_FACTORY;
            nreg++;
        }
    }
    int nf = nreg;
    for (int p = 1; p <= FXSTORE_PLACES && nreg < FXREG_MAX; p++) {
        struct fxstore_rec rec;
        if (flash_read(place_off(p), &rec, sizeof rec) || rec.magic != REC_MAGIC || rec.size > FXSTORE_FILE_MAX ||
            rec.size < sizeof(struct osfx_header)) continue;
        uint32_t want = rec.size < sizeof head ? rec.size : (uint32_t)sizeof head;
        if (flash_read(place_off(p) + 64u, head, want) || rd32le(head) != OSFX_MAGIC) continue;
        used++;
        struct fxreg *r = &R[nreg];
        fill(r, head, rec.size);
        if (r->kind == NO_KIND || !r->id[0]) continue;
        r->where = FXR_INSTALLED;
        const struct osfx_header *h = (const struct osfx_header *)head;
        uint32_t at = about_at(h, rec.size);
        if (at && !flash_read(place_off(p) + 64u + at, r->about, h->about_len)) about_clean(r->about, h->about_len);
        else r->about[0] = 0;
        r->at = (uint8_t)p;
        r->val = (int32_t)r->num;
        for (int i = 0; i < nf; i++)                       /* a factory module's id: it replaces that one */
            if (same(R[i].id, r->id) && R[i].kind == r->kind) { r->val = R[i].val; R[i].where = FXR_REPLACED; }
        skin_read(r, h, place_off(p) + 64u, rec.size);
        view_read(r, h, place_off(p) + 64u, rec.size);
        art_read(r, h, place_off(p) + 64u, rec.size);
        tags_read(r, h, place_off(p) + 64u, rec.size);
        nreg++;
    }
    gen++;
    return nreg;
}

static const struct fxreg *lookup(int kind, int32_t val, int also_hidden)
{
    for (int pass = 0; pass < 2; pass++)                   /* (an installed one first: it may replace a factory one) */
        for (int i = 0; i < nreg; i++) {
            const struct fxreg *r = &R[i];
            if (r->kind != kind || (pass == 0) != (r->where == FXR_INSTALLED)) continue;
            if (r->val != val && !(val >= (int32_t)OSFX_NUM_BASE && r->num == (uint32_t)val)) continue;
            if (r->where == FXR_REPLACED) continue;
            if (r->where == FXR_HIDDEN && !also_hidden) continue;
            return r;
        }
    return 0;
}
const struct fxreg *fxreg_find(int kind, int32_t val) { return lookup(kind, val, 1); }
const struct fxreg *fxreg_play(int kind, int32_t val, const uint8_t **file, uint32_t *flash_off)
{
    const struct fxreg *r = lookup(kind, val, 0);
    *file = 0; *flash_off = 0;
    if (!r) return 0;
    if (r->where == FXR_INSTALLED) *flash_off = place_off(r->at) + 64u;
    else *file = fxpack + rd32le(fxpack + 8 + 12u * r->at + 4);
    return r;
}
const char *fxreg_knob_label(const struct fxreg *r, int knob, int i)
{
    if (!r || knob < 0 || knob >= r->nknobs) return "?";
    int first = 0;                                         /* labels: the list knobs', in knob order */
    for (int k = 0; k < knob; k++) first += r->knob[k].nlabels;
    int j = first + i;
    return i >= 0 && i < r->knob[knob].nlabels && j < r->nlabels ? r->label[j] : "?";
}

/* ---- installing ------------------------------------------------------------------------------------------------ */
static int place_of(const char *id)
{
    for (int i = 0; i < nreg; i++) if (R[i].where == FXR_INSTALLED && same(R[i].id, id)) return R[i].at;
    return 0;
}
static int free_place(void)
{
    for (int p = 1; p <= FXSTORE_PLACES; p++) {
        struct fxstore_rec rec;
        if (!flash_read(place_off(p), &rec, sizeof rec) && rec.magic != REC_MAGIC) return p;
    }
    return 0;
}
const char *fxstore_put(const uint8_t *f, uint32_t len, const struct fxreg **got)
{
    const struct osfx_header *h = (const struct osfx_header *)f;
    *got = 0;
    if (len < sizeof *h || h->magic != OSFX_MAGIC) return "not a module";
    if (!osfx_loads(h->format, h->abi, 0)) return h->format > OSFX_FORMAT || h->abi > OSFX_ABI ?
        "made for newer firmware" : "made for older firmware";
    if (h->file_size != len) return "length";
    if (len > FXSTORE_FILE_MAX) return "too big";
    if (crc32_image(f, len, 12) != h->crc) return "damaged";
    uint32_t o = (uint32_t)sizeof *h + 32u * h->nknobs + 12u * h->nlabels;
    if (!osfx_loads(h->format, h->abi, h->nknobs) || kind_of(h) == NO_KIND || o + h->code_size + h->data_size + 4u * h->nreloc != len ||
        h->stack < 256u || !(h->entry & 1u) || h->entry >= h->code_size) return "damaged";
    uint32_t nl = 0;                                       /* (the list knobs' labels: as many as there are) */
    for (int i = 0; i < h->nknobs; i++) nl += f[sizeof *h + 32u * (uint32_t)i + 30];
    if (nl != h->nlabels) return "damaged";
    char id[OSFX_ID_LEN + 1];
    cpy(id, h->id, OSFX_ID_LEN);
    if (!id_ok(id)) return "bad id";
    int kind = kind_of(h);
    if (h->code_size > fxmods_code_size()) return "code too big";
    if (modfx_ram_need(h) > fxmods_ram_room(kind)) return "needs too much memory";
    uint32_t num = osfx_number(id);
    for (int i = 0; i < nreg; i++)                         /* (two ids, one number: refused) */
        if (R[i].num == num && !same(R[i].id, id)) return "id clash";
    for (int i = 0; i < nreg; i++)
        if (same(R[i].id, id) && R[i].kind != kind && R[i].where != FXR_INSTALLED) return "id taken by another kind";
                                                           /* (build 177: an installed one may move to another kind of
                                                              block: an amp from OD/FX to AMP) */
    int old = place_of(id), p = free_place();
    if (!p) return "full";
    uint32_t a = place_off(p);
    struct fxstore_rec rec = {REC_MAGIC, len, h->crc, num, {0}, {0}};
    for (int i = 0; i < OSFX_ID_LEN && id[i]; i++) rec.id[i] = id[i];
    for (uint32_t s = 0; s < 64u + len; s += 4096u) if (flash_erase_4k(a + s)) return "flash";
    if (flash_program(a + 64u, f, len) || !flash_same(a + 64u, f, len)) return "flash";
    if (flash_program(a, &rec, sizeof rec) || !flash_same(a, &rec, sizeof rec)) return "flash";
    if (old && flash_erase_4k(place_off(old))) return "flash";   /* (the new one is in: the old goes) */
    fxreg_build();
    for (int i = 0; i < nreg; i++) if (R[i].where == FXR_INSTALLED && R[i].at == p) *got = &R[i];
    return 0;
}

const char *fxstore_del(uint32_t num)
{
    for (int i = 0; i < nreg; i++) {
        const struct fxreg *r = &R[i];
        if (r->num != num) continue;
        if (r->where == FXR_INSTALLED) {
            if (flash_erase_4k(place_off(r->at))) return "flash";
        } else if (r->where == FXR_FACTORY) {
            if (H.n >= HID_MAX) return "full";
            for (int j = 0; j < OSFX_ID_LEN; j++) H.id[H.n][j] = r->id[j];
            H.n++;
            const char *e = write_hidden();
            if (e) return e;
        } else continue;                                   /* (hidden or replaced already: the installed one) */
        fxreg_build();
        return 0;
    }
    return "no such module";
}

const char *fxstore_restore(uint32_t num)
{
    if (num) {                                             /* one hidden factory module */
        const struct fxreg *r = 0;
        for (int i = 0; i < nreg && !r; i++) if (R[i].num == num && R[i].where == FXR_HIDDEN) r = &R[i];
        if (!r) return "no such module";
        uint32_t k = 0;
        for (uint32_t j = 0; j < H.n; j++)
            if (!same(H.id[j], r->id)) { if (k != j) __builtin_memcpy(H.id[k], H.id[j], OSFX_ID_LEN); k++; }
        H.n = k;
    } else {
        if (!H.n) return 0;
        H.n = 0;
    }
    const char *e = write_hidden();
    fxreg_build();
    return e;
}
