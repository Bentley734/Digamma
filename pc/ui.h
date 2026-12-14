/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "emulation.h"
#include "rom_library.h"
#include "player.h"

enum screen { HOME, LIBRARY, SETTINGS, PLAY };
/* Option IDs are byte offsets in preferences.bin. Append new settings. */
enum option {
    THEME, SCALING, VIDEO, SWAP, MUTE, BACKEND, MENU_STYLE, GTA_STICKS,
    SPEED, OPTIONS,
    /* The volume row uses the existing mute flag and remembers the last gain. */
    VOLUME = OPTIONS, PREF_COUNT
};
enum { VOLUME_STEPS = 20 };
enum tool { SLOT_AUTO, SLOT_ONE, SLOT_TWO, SLOT_THREE, TOOL_VOLUME, TOOL_SPEED, TOOL_COUNT };
/* Stored IDs and artwork resource order are stable, including Plain at 2. */
enum game_skin {
    SKIN_BLACK, SKIN_PINK, SKIN_PLAIN, SKIN_PIKACHU, SKIN_BULBASAUR,
    SKIN_CHARMANDER, SKIN_SQUIRTLE, SKIN_RAYQUAZA_SP, SKIN_COUNT
};
/* Append new styles to preserve stored menu selections. */
enum menu_style {
    IPHONE, IPHONE_DARK, LIQUID_GLASS, LIQUID_GLASS_DARK, GOLDEN_HOUR, VICE_PINK,
    GOLDEN_HOUR_DARK, VICE_PINK_DARK, MENU_STYLES
};
enum { ROWS = 7, SYSTEMS = DIGAMMA_SECTION_COUNT };

/* Keep related settings together without changing saved IDs. */
static inline enum option option_at_row(int row)
{
    static const enum option order[] = {
        MENU_STYLE, THEME, SCALING, VIDEO, SWAP, GTA_STICKS, SPEED, MUTE, BACKEND
    };
    _Static_assert(sizeof order / sizeof *order == OPTIONS, "List each setting");
    return order[row];
}

struct ui {
    enum screen page;
    int cursor, first, section, counts[SYSTEMS], pad;
    const char *games[DIGAMMA_ROM_LIMIT];
    uint8_t prefs[PREF_COUNT];
    char loaded[DIGAMMA_ROM_KEY_MAX + 1], notice[200];
    int retro, help, pad_shortcuts, pad_hint, phone_host;
    char recent[DIGAMMA_ROM_KEY_MAX + 1];
    int recent_retro, tools, tool, confirm, fast;
    char feedback[128];
};

static inline unsigned fast_factor(const struct ui *u) { return 2u << u->prefs[SPEED]; }
static inline unsigned volume_level(const struct ui *u)
{
    return u->prefs[MUTE] ? 0 : u->prefs[VOLUME]*5u;
}

int view_init(void);
void view_destroy(void);
const uint8_t *view_draw(const struct ui *ui, struct digamma_video video);
