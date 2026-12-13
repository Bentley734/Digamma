#ifndef DIGAMMA_AUDIO_H
#define DIGAMMA_AUDIO_H

#include <stddef.h>
#include <stdint.h>

/* Each foreground playback session chooses its output once. Disabling audio
 * discards queued samples and releases any active Plexify lease. */
enum digamma_output { OUTPUT_PS5, OUTPUT_PHONE = 2 };  /* 1 was FruityMusic */
int digamma_audio_set_output(enum digamma_output output);
void digamma_audio_tick(double now);
int digamma_audio_active(int active);
void digamma_audio_feed(const int16_t *samples, size_t frames, unsigned rate, unsigned channels);
void digamma_audio_shutdown(void);

/* The returned status points to an immutable string. */
const char *digamma_audio_status(void);

struct digamma_audio_stats {
    uint64_t input_frames, output_frames;
    unsigned peak;
    int32_t init_result, background_result, main_result, volume_result, output_error;
};
void digamma_audio_stats(struct digamma_audio_stats *out);

#endif
