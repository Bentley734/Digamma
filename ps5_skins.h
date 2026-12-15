/* Runtime gameplay artwork for the FruitBasket phone. SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stdint.h>

/* Custom indices are zero-based and can move after scanning. Persist the
 * filename stem returned by ps5_skin_name, then resolve it on each change. */
void ps5_skins_init(const char *root);
int ps5_skins_scan(void);
int ps5_skins_count(void);
const char *ps5_skin_name(int index);
int ps5_skin_find(const char *name);

enum { PS5_SKIN_TILES = 9 };

/* All skins use nine row-major 128 x 128 BC7 pictures below the screen.
 * The 256 x 256 lid holds the upper clamshell or opaque black glass.
 * Return 0 for a lower panel, 1 for a clamshell, or -1 on decode failure. */
int ps5_skin_decode(int index, uint8_t tiles[PS5_SKIN_TILES][16384], uint8_t lid[65536]);
