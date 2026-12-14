/* Persistent Windows save states. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DIGAMMA_PC_STATES_H
#define DIGAMMA_PC_STATES_H

#include <stddef.h>
#include <stdint.h>

enum { PC_STATE_WIDTH = 120, PC_STATE_HEIGHT = 80 };

/* Open after loading the cartridge, close before unloading it. Slot 0 is
 * Quick Resume, slots 1-3 are manual. Operations return zero on success
 * except for the two predicates available and exists. */
int pc_state_open(const char *root, const char *key, const char *rom_path, int retro);
void pc_state_close(void);
int pc_state_available(void);
int pc_state_save(int slot);
int pc_state_load(int slot);
int pc_state_exists(int slot);
/* The caller also matches the key against the current library before launch. */
int pc_state_recent(const char *root, char *key, size_t capacity, int *retro);
/* Tightly packed RGBA thumbnail and local time (17 bytes including the NUL). */
int pc_state_preview(int slot, uint8_t *rgba, char *time_text, size_t capacity);
const char *pc_state_error(void);

#endif
