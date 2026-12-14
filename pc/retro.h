/* Optional libretro cores for Windows. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DIGAMMA_PC_RETRO_H
#define DIGAMMA_PC_RETRO_H

#include "emulation.h"
#include "rom_library.h"

/* Zero on success, negative if the DLL is absent, positive on an error. */
int pc_retro_load(const char *data_dir, const char *rom_path, const char *save_path,
                  enum digamma_section section);
const char *pc_retro_error(void);
const char *pc_retro_name(enum digamma_section section);
void pc_retro_set_audio(digamma_audio_sink sink);
void pc_retro_frame(uint16_t keys);
struct digamma_video pc_retro_pixels(void);
double pc_retro_frame_seconds(void);
int pc_retro_save(void);
/* Flush battery data at a pause boundary, including core-managed SNES saves. */
int pc_retro_suspend(void);
/* Each state is tied to the reporting core and its version. Flush exposed
 * battery RAM with pc_retro_save() immediately before a restore. */
const char *pc_retro_state_id(void);
size_t pc_retro_state_size(void);
int pc_retro_state_write(void *data, size_t size);
int pc_retro_state_read(const void *data, size_t size);
/* As with digamma_close(), call save first to retain changed battery RAM. */
void pc_retro_close(void);

#endif
