/* One app and four SDK clients. Include after the upstream phone.h and proto.h.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#ifdef DIGAMMA_DUAL
extern int digamma_classic, digamma_hd, digamma_hd_wallpaper;

/* Each compat17 client owns its own registration and controller state. */
#define DECLARE_COMPAT_CLIENT(prefix) \
    const char *prefix##_dir(void); \
    void prefix##_log(const char *format, ...) __attribute__((format(printf, 1, 2))); \
    double prefix##_now(void); \
    void prefix##_int(int i, int32_t value); \
    void prefix##_text(int i, const char *text); \
    int prefix##_picture(int i, const void *data, uint32_t size); \
    int prefix##_video_supported(void); \
    int prefix##_video_visible(void); \
    int prefix##_pad_extended(void); \
    int prefix##_pad_state_extended(uint16_t *held, uint16_t *pressed); \
    int prefix##_digamma_skin_ready(void)
DECLARE_COMPAT_CLIENT(classic);
DECLARE_COMPAT_CLIENT(hd);
DECLARE_COMPAT_CLIENT(hdw);
int hdw_digamma_wallpaper_ready(void);
#undef DECLARE_COMPAT_CLIENT

#define DIGAMMA_COMPAT(fn) (digamma_hd_wallpaper ? hdw_##fn : digamma_hd ? hd_##fn : classic_##fn)

static inline uint16_t digamma_classic_buttons(uint16_t raw)
{
    /* compat17 sends Digamma's own button order, not DualSense masks.
     * Leave bit 10 (R2) to GTA, including during button-release checks. */
    static const uint16_t button[] = {
        PHONE_PAD_RIGHT, PHONE_PAD_LEFT, PHONE_PAD_UP, PHONE_PAD_DOWN,
        PHONE_PAD_CROSS, PHONE_PAD_SQUARE, PHONE_PAD_L1, PHONE_PAD_R1,
        PHONE_PAD_TRIANGLE, PHONE_PAD_L2, 0, PHONE_PAD_L3
    };
    uint16_t mapped = 0;
    for (unsigned i = 0; i < sizeof button / sizeof *button; ++i)
        if (raw & (1u << i)) mapped |= button[i];
    return mapped;
}

static inline int digamma_classic_pad_state(uint16_t *held, uint16_t *pressed)
{
    uint16_t down, edges;
    int fresh = DIGAMMA_COMPAT(pad_state_extended)(&down, &edges);
    *held = fresh ? digamma_classic_buttons(down) : 0;
    *pressed = fresh ? digamma_classic_buttons(edges) : 0;
    return fresh;
}

static inline uint32_t digamma_classic_caps(void)
{
    return (DIGAMMA_COMPAT(video_supported)() ? PH_CAP_LIVE_PAGE : 0) |
           (DIGAMMA_COMPAT(video_visible)() ? PH_CAP_LIVE_VISIBLE : 0) |
           (DIGAMMA_COMPAT(pad_extended)() ? PH_CAP_PAD : 0);
}

static inline void digamma_phone_int(int i, int32_t value)
{
    if (!digamma_classic) phone_int(i, value);
    else if ((unsigned)i < 4) DIGAMMA_COMPAT(int)(i, value);
}

static inline void digamma_phone_text(int i, const char *text)
{
    if (!digamma_classic) phone_text(i, text);
    else if ((unsigned)i < 6) DIGAMMA_COMPAT(text)(i, text);
}

#define phone_int digamma_phone_int
#define phone_text digamma_phone_text
#define classic_digamma_skin_ready() DIGAMMA_COMPAT(digamma_skin_ready)()
#define phone_dir() (digamma_classic ? DIGAMMA_COMPAT(dir)() : phone_dir())
#define phone_log(...) (digamma_classic ? DIGAMMA_COMPAT(log)(__VA_ARGS__) : phone_log(__VA_ARGS__))
#define phone_now() (digamma_classic ? DIGAMMA_COMPAT(now)() : phone_now())
#define phone_picture(...) (digamma_classic ? DIGAMMA_COMPAT(picture)(__VA_ARGS__) : phone_picture(__VA_ARGS__))
#define phone_live_picture_supported() (digamma_classic ? DIGAMMA_COMPAT(video_supported)() : phone_live_picture_supported())
#define phone_live_picture_visible() (digamma_classic ? DIGAMMA_COMPAT(video_visible)() : phone_live_picture_visible())
#define phone_host_caps() (digamma_classic ? digamma_classic_caps() : phone_host_caps())
#define phone_pad_state(...) (digamma_classic ? digamma_classic_pad_state(__VA_ARGS__) : phone_pad_state(__VA_ARGS__))
/* On compat17, page navigation belongs to the layout. */
#define phone_page(n) (digamma_classic ? (void)0 : phone_page(n))

#else
#define digamma_classic 0
#define digamma_hd 0
#define digamma_hd_wallpaper 0
#define hdw_digamma_wallpaper_ready() 0
#define classic_digamma_skin_ready() 0
#endif
