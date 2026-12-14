/* PS5 in-game saves and Quick Resume. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DIGAMMA_PS5_STATES_H
#define DIGAMMA_PS5_STATES_H

#include <stddef.h>
#include <stdint.h>

enum { PS5_STATE_WIDTH = 120, PS5_STATE_HEIGHT = 80 };

/* Called on the app thread, after loading the cartridge and before closing it.
 * Slot 0 holds Quick Resume. Slots 1 through 3 belong to the player.
 * Operations return zero on success, except for the two boolean predicates. */
int ps5_state_open(const char *root, const char *key, const char *rom_path);
void ps5_state_close(void);
int ps5_state_available(void);
int ps5_state_save(int slot);
int ps5_state_load(int slot);
int ps5_state_exists(int slot);
/* Always match this key against the current library before launching. */
int ps5_state_recent(const char *root, char *key, size_t capacity);
/* Either output may be NULL. RGBA is packed and time_text needs 17 bytes. */
int ps5_state_preview(int slot, uint8_t *rgba, char *time_text, size_t capacity);
const char *ps5_state_error(void);

#endif
