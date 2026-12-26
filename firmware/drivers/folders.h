/* Preset folders (build 193). Presets stay in their slots (presets.h); this is only the index: which folder each
 * slot is in and its place there. Folder 0 is General: PRESET_COUNT places, some empty, so that with no folders a
 * preset's place is its slot, as before. The others are compact lists.
 * Stored in two sectors written in turn (the newer valid one counts):
 *   0x00E78000, 0x00E79000 (the stock app's old resources, as presets 101..300)
 * Nothing is written while the index is the plain one (General only, place = slot) and none was ever stored. */
#pragma once
#include <stdint.h>
#include "presets.h"

#define FOLDER_MAX  16                    /* General included */
#define FOLDER_NAME 24                    /* bytes, including the terminating 0 */

void folders_load(void);                                /* at start, before folders_sync */
void folders_sync(const uint8_t *used);                 /* after a scan: every used slot gets a place, others none */
int folders_save(void);                                 /* writes if it changed; 0, or < 0 */
int folders_count(void);
const char *folder_name(int f);                         /* 0: none */
int folder_len(int f);                                  /* places: General PRESET_COUNT, the others their presets */
int folder_slot(int f, int place);                      /* -1: empty */
int folder_of(int slot);                                /* -1: none */
int folder_place_of(int slot);                          /* -1: none */
int folder_new(const char *name);                       /* its number, or -1 */
int folder_rename(int f, const char *name);             /* f >= 1 */
int folder_delete(int f);                               /* f >= 1: its presets go to General */
int folder_reorder(int f, int to);                      /* both >= 1 */
/* the preset in `slot` to place `place` of folder f (< 0 or past the end: the end; General: the first empty place) */
int folder_put(int slot, int f, int place);
/* a slot-order move (preset_move) happened: the entries follow their presets */
void folders_slots_moved(int from, int to, int alone);
int folders_plain(void);                                /* General only, every place = its slot */
