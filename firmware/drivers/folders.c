#include "folders.h"
#include "flash.h"
#include "rt.h"

#define OFF_A  0x00E78000u
#define OFF_B  0x00E79000u
#define NONE   0xFFu

struct image {
    uint32_t magic, version, seq, crc;      /* crc: of everything after it */
    uint32_t n;
    char name[FOLDER_MAX][FOLDER_NAME];
    uint16_t place[PRESET_COUNT];
    uint8_t of[PRESET_COUNT];               /* NONE: not placed */
};
_Static_assert(sizeof(struct image) <= 0x1000u, "the folder index is one sector");
_Static_assert(OFF_B + 0x1000u <= FLASH_WRITABLE3_HI, "folders past their range");

/* (cold, like presets.c's buffer; NOLOAD: folders_load fills it) */
static struct image t __attribute__((section(".tuner.io"), aligned(4)));
static struct image tmp __attribute__((section(".tuner.io"), aligned(4)));
static uint32_t stored_crc, stored_seq;
static int stored, stored_b, ready;

static uint32_t body_crc(const struct image *m)
{
    return crc32_image((const uint8_t *)&m->n, sizeof *m - 16u, CRC_NO_SKIP);
}

static void reset(void)
{
    uint8_t *p = (uint8_t *)&t;
    for (unsigned i = 0; i < sizeof t; i++) p[i] = 0;
    t.n = 1;
    const char *g = "General";
    for (int i = 0; g[i]; i++) t.name[0][i] = g[i];
    for (int s = 0; s < PRESET_COUNT; s++) { t.of[s] = NONE; t.place[s] = 0; }
}

static int read_image(uint32_t off)                        /* into tmp; 1: valid */
{
    if (flash_read(off, &tmp, sizeof tmp)) return 0;
    return tmp.magic == 0x4446534Fu && tmp.version == 1 && tmp.n >= 1 && tmp.n <= FOLDER_MAX && body_crc(&tmp) == tmp.crc;
}

void folders_load(void)
{
    reset();
    ready = 1;
    stored = 0; stored_b = 0; stored_seq = 0; stored_crc = 0;
    for (int k = 0; k < 2; k++) {
        if (!read_image(k ? OFF_B : OFF_A) || (stored && tmp.seq <= stored_seq)) continue;
        t = tmp;
        stored = 1; stored_b = k; stored_seq = tmp.seq; stored_crc = tmp.crc;
    }
    for (int f = 0; f < FOLDER_MAX; f++) t.name[f][FOLDER_NAME - 1] = 0;
}

int folders_plain(void)
{
    if (t.n != 1) return 0;
    for (int s = 0; s < PRESET_COUNT; s++) if (t.of[s] != NONE && (t.of[s] != 0 || t.place[s] != s)) return 0;
    return 1;
}

int folders_save(void)
{
    uint32_t crc = body_crc(&t);
    if (stored ? crc == stored_crc : folders_plain()) return 0;
    uint32_t off = stored && !stored_b ? OFF_B : OFF_A;
    t.magic = 0x4446534Fu; t.version = 1; t.seq = stored_seq + 1u; t.crc = crc;
    int r = flash_erase_4k(off);
    if (!r) r = flash_program(off, &t, sizeof t);
    if (!r && !flash_same(off, &t, sizeof t)) r = -30;
    if (r) return r;
    stored = 1; stored_b = off == OFF_B; stored_seq = t.seq; stored_crc = crc;
    return 0;
}

int folders_count(void) { return ready ? (int)t.n : 1; }
const char *folder_name(int f) { return f >= 0 && f < folders_count() ? ready ? t.name[f] : "General" : 0; }
int folder_of(int slot) { return ready && slot >= 0 && slot < PRESET_COUNT && t.of[slot] != NONE ? t.of[slot] : -1; }
int folder_place_of(int slot) { return folder_of(slot) >= 0 ? t.place[slot] : -1; }

int folder_slot(int f, int place)
{
    if (!ready || f < 0 || place < 0) return -1;
    for (int s = 0; s < PRESET_COUNT; s++) if (t.of[s] == f && t.place[s] == place) return s;
    return -1;
}

static int members(int f)
{
    int n = 0;
    for (int s = 0; s < PRESET_COUNT; s++) n += t.of[s] == f;
    return n;
}
int folder_len(int f) { return f < 0 || f >= (int)t.n ? 0 : f ? members(f) : PRESET_COUNT; }

static void take_out(int slot)                             /* out of its folder (a list closes up) */
{
    int f = t.of[slot], p = t.place[slot];
    t.of[slot] = NONE; t.place[slot] = 0;
    if (f == NONE || f == 0) return;
    for (int s = 0; s < PRESET_COUNT; s++) if (t.of[s] == f && t.place[s] > p) t.place[s]--;
}

static int free_general(int want)                          /* `want` if empty, else the first empty place */
{
    if (want >= 0 && folder_slot(0, want) < 0) return want;
    for (int p = 0; p < PRESET_COUNT; p++) if (folder_slot(0, p) < 0) return p;
    return -1;
}

static void shift(int f, int from, int to)                 /* the places between move one along towards `from` */
{
    for (int s = 0; s < PRESET_COUNT; s++) {
        if (t.of[s] != f) continue;
        int p = t.place[s];
        if (from < to && p > from && p <= to) t.place[s]--;
        else if (to < from && p >= to && p < from) t.place[s]++;
    }
}

int folder_put(int slot, int f, int place)
{
    if (slot < 0 || slot >= PRESET_COUNT || f < 0 || f >= (int)t.n || t.of[slot] == NONE) return -1;
    if (place >= PRESET_COUNT) place = -1;
    if (t.of[slot] == f) {                                 /* within the folder: as preset_move does the slots */
        int from = t.place[slot];
        if (f && (place < 0 || place >= members(f))) place = members(f) - 1;
        if (!f && place < 0) place = free_general(-1);
        if (place < 0 || place == from) return 0;
        if (f || folder_slot(0, place) >= 0) shift(f, from, place);
        t.place[slot] = (uint16_t)place;
        return 0;
    }
    take_out(slot);
    if (f) {
        int n = members(f);
        if (place < 0 || place > n) place = n;
        for (int s = 0; s < PRESET_COUNT; s++) if (t.of[s] == f && t.place[s] >= place) t.place[s]++;
    } else {
        if (place < 0) place = free_general(-1);
        else if (folder_slot(0, place) >= 0) {             /* (taken: open a gap up to the next empty place) */
            int hole = place;
            while (hole < PRESET_COUNT && folder_slot(0, hole) >= 0) hole++;
            if (hole == PRESET_COUNT) hole = free_general(-1);
            shift(0, hole, place);
        }
    }
    t.of[slot] = (uint8_t)f; t.place[slot] = (uint16_t)place;
    return 0;
}

void folders_sync(const uint8_t *used)
{
    if (!ready) folders_load();
    for (int s = 0; s < PRESET_COUNT; s++)
        if (t.of[s] != NONE && (!used[s] || t.of[s] >= t.n)) take_out(s);
    for (int s = 0; s < PRESET_COUNT; s++)                 /* first those whose own place is empty */
        if (used[s] && t.of[s] == NONE && folder_slot(0, s) < 0) { t.of[s] = 0; t.place[s] = (uint16_t)s; }
    for (int s = 0; s < PRESET_COUNT; s++)
        if (used[s] && t.of[s] == NONE) {
            int p = free_general(-1);
            if (p >= 0) { t.of[s] = 0; t.place[s] = (uint16_t)p; }
        }
}

static void set_name(int f, const char *name)
{
    int k = 0;
    for (; name && k < FOLDER_NAME - 1 && name[k]; k++) t.name[f][k] = name[k] >= 32 && name[k] < 127 ? name[k] : '?';
    for (; k < FOLDER_NAME; k++) t.name[f][k] = 0;
}

int folder_new(const char *name)
{
    if (t.n >= FOLDER_MAX || !name || !name[0]) return -1;
    set_name((int)t.n, name);
    return (int)t.n++;
}
int folder_rename(int f, const char *name)
{
    if (f < 1 || f >= (int)t.n || !name || !name[0]) return -1;
    set_name(f, name);
    return 0;
}

int folder_delete(int f)
{
    if (f < 1 || f >= (int)t.n) return -1;
    for (;;) {                                             /* in the folder's order */
        int s = folder_slot(f, 0);
        if (s < 0) break;
        take_out(s);
        int p = free_general(s);
        if (p >= 0) { t.of[s] = 0; t.place[s] = (uint16_t)p; }
    }
    for (int s = 0; s < PRESET_COUNT; s++) if (t.of[s] != NONE && t.of[s] > f) t.of[s]--;
    for (int k = f; k < (int)t.n - 1; k++) set_name(k, t.name[k + 1]);
    t.n--;
    set_name((int)t.n, "");
    return 0;
}

int folder_reorder(int f, int to)
{
    if (f < 1 || f >= (int)t.n || to < 1 || to >= (int)t.n) return -1;
    int d = to > f ? 1 : -1;
    for (int k = f; k != to; k += d) {
        for (int c = 0; c < FOLDER_NAME; c++) {
            char x = t.name[k][c];
            t.name[k][c] = t.name[k + d][c];
            t.name[k + d][c] = x;
        }
        for (int s = 0; s < PRESET_COUNT; s++)
            if (t.of[s] == k) t.of[s] = (uint8_t)(k + d);
            else if (t.of[s] == k + d) t.of[s] = (uint8_t)k;
    }
    return 0;
}

void folders_slots_moved(int from, int to, int alone)
{
    uint8_t of = t.of[from];
    uint16_t pl = t.place[from];
    if (alone) {
        t.of[to] = of; t.place[to] = pl;
        t.of[from] = NONE; t.place[from] = 0;
        return;
    }
    int d = to > from ? 1 : -1;
    for (int s = from; s != to; s += d) { t.of[s] = t.of[s + d]; t.place[s] = t.place[s + d]; }
    t.of[to] = of; t.place[to] = pl;
}
