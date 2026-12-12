#include "audio.h"
#include "fruitymusic.h"
#include "phone.h"

#include <netinet/in.h>
#include <pthread.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* Ordinary PS5 AudioOut ABI as used by the public SDL PS5 audio backend. */
int32_t sceAudioOutInit(void);
int32_t sceAudioOutOpen(int32_t user, int32_t type, int32_t index,
                       uint32_t samples, uint32_t rate, uint32_t format);
int32_t sceAudioOutOutput(int32_t handle, const void *samples);
int32_t sceAudioOutSetVolume(int32_t handle, uint32_t channels, int32_t *volume);
int32_t sceAudioOutClose(int32_t handle);

enum {
    rate = 48000, grain = 512, channels = 2,
    capacity = grain * 16, start_buffer = grain * 4,
    main_port = 0, background_port = 1, system_user = 0xff, s16_stereo = 1,
    stereo_volume = 3, unity_volume = 32768,
    lease_port = 9134, lease_pcm = 1, lease_release = 2, lease_ack = 3,
    peer_ready = 1, ack_limit = 180000, probe_time = 160000, probe_interval = 20000,
    us_per_second = 1000000, grain_us = grain * us_per_second / rate,
    grain_fraction = grain * us_per_second % rate,
};

static const uint32_t lease_magic = UINT32_C(0x31564150);
static const uint32_t audio_already_initialized = UINT32_C(0x8026000e);

/* Plexify's existing decoded PCM handoff. The connected socket limits this
 * exchange to the local receiver. It carries no audio until a ready ACK. */
struct lease_header {
    uint64_t session, stamp;
    uint32_t magic;
    uint16_t kind, flags;
};

struct lease_packet {
    struct lease_header header;
    int16_t pcm[grain * channels];
};

_Static_assert(sizeof(struct lease_header) == 24, "lease header");
_Static_assert(sizeof(struct lease_packet) == 2072, "lease PCM");

struct peer {
    int fd;
    uint64_t session, sent, ack;
    int ready;
};

enum route { no_route, negotiating, native, plexify };
enum status { silent, starting, using_background, using_main, using_plexify, unavailable, waiting_for_plexify, using_phone, phone_unavailable };

static struct {
    pthread_mutex_t lock;
    pthread_cond_t update;
    pthread_t thread;
    enum status status;
    int active, running, stopping;
    enum digamma_output output;
    int phone_handle, fruitymusic_error, fruitymusic_primed;
    double phone_next;
    uint64_t session;
    size_t read, count;
    unsigned source_rate, source_channels, phase;
    int16_t previous[channels], pcm[capacity][channels];
    int have_previous;
    struct digamma_audio_stats stats;
} audio = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .update = PTHREAD_COND_INITIALIZER,
};

static uint64_t now_us(void)
{
    struct timespec time = {0};
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * us_per_second + (unsigned long)time.tv_nsec / 1000;
}

static void wait_us(uint64_t usec)
{
    struct timespec until = {0};
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += (time_t)(usec / us_per_second);
    until.tv_nsec += (long)(usec % us_per_second) * 1000;
    if (until.tv_nsec >= 1000000000) {
        ++until.tv_sec;
        until.tv_nsec -= 1000000000;
    }
    pthread_cond_timedwait(&audio.update, &audio.lock, &until);
}

static void append(int16_t left, int16_t right)
{
    size_t index = (audio.read + audio.count) % capacity;
    audio.pcm[index][0] = left;
    audio.pcm[index][1] = right;
    if (audio.count < capacity) ++audio.count;
    else audio.read = (audio.read + 1) % capacity;
}

void digamma_audio_feed(const int16_t *samples, size_t frames, unsigned hz, unsigned count)
{
    if (!samples || !frames || (count != 1 && count != channels) ||
        hz < 8000 || hz > 192000 || frames > hz / 2) return;

    pthread_mutex_lock(&audio.lock);
    if (!audio.active) {
        pthread_mutex_unlock(&audio.lock);
        return;
    }
    audio.stats.input_frames += frames;
    if (audio.source_rate != hz || audio.source_channels != count) {
        audio.source_rate = hz;
        audio.source_channels = count;
        audio.phase = 0;
        audio.have_previous = 0;
    }

    for (size_t i = 0; i < frames; ++i, samples += count) {
        int16_t left = samples[0], right = samples[count - 1];
        if (hz == rate) {
            append(left, right);
            continue;
        }
        if (audio.have_previous) {
            while (audio.phase < rate) {
                int phase = (int)audio.phase, old = rate - phase;
                append((int16_t)((audio.previous[0] * old + left * phase) / rate),
                       (int16_t)((audio.previous[1] * old + right * phase) / rate));
                audio.phase += hz;
            }
            audio.phase -= rate;
        }
        audio.previous[0] = left;
        audio.previous[1] = right;
        audio.have_previous = 1;
    }
    pthread_cond_signal(&audio.update);
    pthread_mutex_unlock(&audio.lock);
}

static int fill_block(int16_t out[grain * channels], int primed)
{
    if (audio.count < (size_t)(primed ? grain : start_buffer)) {
        memset(out, 0, grain * channels * sizeof *out);
        return 0;
    }
    const size_t tail = capacity - audio.read;
    const size_t first = tail < grain ? tail : grain;
    memcpy(out, &audio.pcm[audio.read], first * sizeof audio.pcm[0]);
    memcpy(out + first * channels, audio.pcm, (grain - first) * sizeof audio.pcm[0]);
    audio.read = (audio.read + grain) % capacity;
    audio.count -= grain;
    return 1;
}

static int peer_open(struct peer *peer, uint64_t session)
{
    const struct sockaddr_in local = {
        .sin_family = AF_INET,
        .sin_port = htons(lease_port),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return -1;
    if (connect(fd, (const struct sockaddr *)&local, sizeof local)) {
        close(fd);
        return -1;
    }
    *peer = (struct peer){.fd = fd, .session = session};
    return 0;
}

static struct lease_header header(const struct peer *peer, uint64_t stamp, uint16_t kind)
{
    return (struct lease_header){
        .session = peer->session, .stamp = stamp, .magic = lease_magic, .kind = kind,
    };
}

static int peer_send(struct peer *peer, const int16_t pcm[grain * channels], uint64_t now)
{
    if (now <= peer->sent) return 0;
    struct lease_packet packet = {.header = header(peer, now, lease_pcm)};
    memcpy(packet.pcm, pcm, sizeof packet.pcm);
    if (send(peer->fd, &packet, sizeof packet, MSG_DONTWAIT) != (ssize_t)sizeof packet) return 0;
    peer->sent = now;
    return 1;
}

static int peer_ready_at(struct peer *peer, uint64_t now)
{
    for (unsigned i = 0; i < 8; ++i) {
        union {
            struct lease_header value;
            uint8_t bytes[sizeof(struct lease_header) + 1];
        } ack;
        ssize_t size = recv(peer->fd, ack.bytes, sizeof ack.bytes, MSG_DONTWAIT);
        if (size < 0) break;
        if (size != (ssize_t)sizeof ack.value || ack.value.magic != lease_magic ||
            ack.value.kind != lease_ack || ack.value.session != peer->session ||
            ack.value.stamp <= peer->ack || ack.value.stamp > peer->sent ||
            ack.value.stamp > now || now - ack.value.stamp > ack_limit) continue;
        peer->ack = ack.value.stamp;
        peer->ready = (ack.value.flags & peer_ready) != 0;
    }
    return peer->ready && now - peer->ack <= ack_limit;
}

static void peer_close(struct peer *peer)
{
    if (peer->fd < 0) return;
    if (peer->sent) {
        uint64_t stamp = now_us();
        if (stamp <= peer->sent) stamp = peer->sent + 1;
        struct lease_header release = header(peer, stamp, lease_release);
        send(peer->fd, &release, sizeof release, MSG_DONTWAIT);
    }
    close(peer->fd);
    *peer = (struct peer){.fd = -1};
}

static void close_native(int *handle)
{
    if (*handle <= 0) return;
    const int old = *handle;
    *handle = -1;
    pthread_mutex_unlock(&audio.lock);
    sceAudioOutClose(old);
    pthread_mutex_lock(&audio.lock);
}

static void record_output(const int16_t block[grain * channels], int samples)
{
    audio.stats.output_frames += grain;
    if (!samples) return;
    for (size_t i = 0; i < grain * channels; ++i) {
        int value = block[i];
        unsigned peak = (unsigned)(value < 0 ? -value : value);
        if (peak > audio.stats.peak) audio.stats.peak = peak;
    }
}

/* Keep SDK calls on the app thread. Allow one block of lead and keep
 * only the latest two video frames when the emulator catches up. */
void digamma_audio_tick(double now)
{
#ifdef PHONE_AUDIO_TV
    if (audio.output != OUTPUT_PHONE || !audio.active || now < audio.phone_next) return;
    if (audio.phone_handle <= 0) {
        audio.phone_handle = phone_audio_open(PHONE_AUDIO_TV | PHONE_AUDIO_PAD | PHONE_AUDIO_APP_SHOWN);
        if (audio.phone_handle <= 0) {
            audio.status = phone_unavailable;
            audio.phone_next = now + 1;
            return;
        }
        audio.phone_next = 0;
    }
    if (audio.count > 3 * grain) {
        audio.read = (audio.read + audio.count - 3 * grain) % capacity;
        audio.count = 3 * grain;
    }
    if (audio.count < grain) return;
    int16_t block[grain * channels];
    fill_block(block, 1);
    int sent = phone_audio_write(audio.phone_handle, block, grain);
    if (sent == grain) {
        audio.status = using_phone;
        record_output(block, 1);
    } else {
        audio.status = phone_unavailable;
        audio.stats.output_error = sent;
    }
    const double duration = (double)grain / rate;
    if (audio.phone_next < now - duration) audio.phone_next = now - duration;
    audio.phone_next += duration;
#else
    (void)now;
#endif
}

static void fruitymusic_pcm(int16_t block[grain * channels])
{
    pthread_mutex_lock(&audio.lock);
    if (audio.active && audio.output == OUTPUT_FRUITYMUSIC) {
        audio.fruitymusic_primed = fill_block(block, audio.fruitymusic_primed);
        record_output(block, audio.fruitymusic_primed);
    } else {
        memset(block, 0, grain * channels * sizeof *block);
    }
    pthread_mutex_unlock(&audio.lock);
}

static void *playback(void *ignored)
{
    (void)ignored;
    static const int16_t silence[grain * channels];
    _Alignas(64) int16_t block[grain * channels];
    struct peer peer = {.fd = -1};
    enum route route = no_route;
    int primed = 0, initialized = 0, handle = -1, use_main = 0;
    int32_t init_result = 0;
    uint64_t session = 0, deadline = 0, next = 0;
    unsigned fraction = 0;

    pthread_mutex_lock(&audio.lock);
    while (!audio.stopping) {
        if (session != audio.session || !audio.active) {
            peer_close(&peer);
            close_native(&handle);
            if (audio.stopping) break;
            session = audio.session;
            route = no_route;
            primed = use_main = 0;
            next = deadline = 0;
            fraction = 0;
        }
        if (!audio.active || audio.output != OUTPUT_PS5) {
            pthread_cond_wait(&audio.update, &audio.lock);
            continue;
        }

        const uint64_t now = now_us();
        if (route == no_route) {
            const uint64_t token = (now ^ ((uint64_t)(unsigned)getpid() << 32) ^ (session << 1)) | 1;
            route = peer_open(&peer, token) ? native : negotiating;
            deadline = now + probe_time;
            next = 0;
        }
        if (route == negotiating) {
            if (peer_ready_at(&peer, now)) {
                route = plexify;
                next = now;
            } else if (now >= deadline) {
                peer_close(&peer);
                route = native;
                next = 0;
            } else {
                if (now >= next) {
                    peer_send(&peer, silence, now);
                    next = now + probe_interval;
                }
                wait_us(3000);
                continue;
            }
        }
        if (route == plexify) {
            if (now < next) {
                wait_us(next - now);
                continue;
            }
            const int ready = peer_ready_at(&peer, now);
            audio.status = ready ? using_plexify : waiting_for_plexify;
            if (ready) primed = fill_block(block, primed);
            else primed = 0;
            if (peer_send(&peer, ready ? block : silence, now))
                record_output(ready ? block : silence, primed);
            if (now - next > grain_us) { next = now; fraction = 0; }
            next += grain_us;
            fraction += grain_fraction;
            if (fraction >= rate) { ++next; fraction -= rate; }
            continue;
        }

        if (handle <= 0) {
            if (now < next) {
                wait_us(next - now);
                continue;
            }
            pthread_mutex_unlock(&audio.lock);
            if (!initialized) {
                init_result = sceAudioOutInit();
                initialized = init_result >= 0 || (uint32_t)init_result == audio_already_initialized;
            }
            int tried_background = initialized && !use_main;
            int tried_main = initialized && use_main;
            int32_t background_result = 0, main_result = 0, volume_result = 0;
            if (tried_background) {
                background_result = sceAudioOutOpen(system_user, background_port, 0, grain, rate, s16_stereo);
                handle = background_result;
                tried_main = handle <= 0;
            }
            if (tried_main) {
                main_result = sceAudioOutOpen(system_user, main_port, 0, grain, rate, s16_stereo);
                handle = main_result;
            }
            if (handle > 0) {
                int32_t volume[8] = {unity_volume, unity_volume, unity_volume, unity_volume,
                                     unity_volume, unity_volume, unity_volume, unity_volume};
                volume_result = sceAudioOutSetVolume(handle, stereo_volume, volume);
            }
            pthread_mutex_lock(&audio.lock);
            if (audio.stopping || session != audio.session) continue;
            audio.stats.init_result = init_result;
            if (tried_background) audio.stats.background_result = background_result;
            if (tried_main) audio.stats.main_result = main_result;
            audio.stats.volume_result = volume_result;
            if (handle <= 0) {
                audio.status = unavailable;
                next = now_us() + us_per_second;
                continue;
            }
            audio.status = tried_main ? using_main : using_background;
        }
        primed = fill_block(block, primed);
        pthread_mutex_unlock(&audio.lock);
        const int result = sceAudioOutOutput(handle, block);
        pthread_mutex_lock(&audio.lock);
        if (session == audio.session) {
            if (result < 0) audio.stats.output_error = result;
            else record_output(block, primed);
        }
        if (result < 0) {
            close_native(&handle);
            if (session == audio.session && !audio.stopping) {
                use_main = audio.status == using_background;
                audio.status = unavailable;
                next = use_main ? 0 : now_us() + us_per_second;
                primed = 0;
            }
        }
    }
    peer_close(&peer);
    close_native(&handle);
    pthread_mutex_unlock(&audio.lock);
    return NULL;
}

static void new_session(int enable)
{
#ifdef PHONE_AUDIO_TV
    if (audio.phone_handle > 0) {
        phone_audio_close(audio.phone_handle);
        audio.phone_handle = 0;
    }
    audio.phone_next = 0;
#endif
    audio.active = enable;
    audio.status = enable ? starting : silent;
    ++audio.session;
    audio.read = audio.count = audio.phase = 0;
    audio.have_previous = 0;
    audio.fruitymusic_primed = 0;
    audio.stats = (struct digamma_audio_stats){0};
    pthread_cond_signal(&audio.update);
}

int digamma_audio_set_output(enum digamma_output output)
{
    pthread_mutex_lock(&audio.lock);
    if (audio.active || audio.stopping) {
        pthread_mutex_unlock(&audio.lock);
        return -1;
    }
    audio.output = output;
    pthread_mutex_unlock(&audio.lock);

    int result = 0;
    if (output == OUTPUT_FRUITYMUSIC) result = fruitymusic_start(fruitymusic_pcm);
    else fruitymusic_stop();

    pthread_mutex_lock(&audio.lock);
    audio.fruitymusic_error = result != 0;
    pthread_mutex_unlock(&audio.lock);
    return result;
}

int digamma_audio_active(int active)
{
    int result = 0;
    pthread_mutex_lock(&audio.lock);
    if (audio.stopping || (audio.output == OUTPUT_FRUITYMUSIC && audio.fruitymusic_error)) result = active ? -1 : 0;
    else {
        if (active && audio.output == OUTPUT_PS5 && !audio.running) {
            result = pthread_create(&audio.thread, NULL, playback, NULL);
            audio.running = result == 0;
        }
        if (!result && audio.active != !!active) new_session(!!active);
    }
    pthread_mutex_unlock(&audio.lock);
    return result;
}

void digamma_audio_shutdown(void)
{
    pthread_mutex_lock(&audio.lock);
    int join = !audio.stopping && audio.running;
    audio.stopping = 1;
    new_session(0);
    pthread_mutex_unlock(&audio.lock);
    fruitymusic_stop();
    if (join) pthread_join(audio.thread, NULL);
}

const char *digamma_audio_status(void)
{
    static const char *const labels[] = {
        "Game audio off",
        "Starting game audio",
        "Game audio on PS5 background output",
        "Game audio on PS5 main output",
        "Game audio through Plexify",
        "PS5 audio output unavailable",
        "Waiting for Plexify audio",
        "Game audio through Phone",
        "Phone audio unavailable",
    };
    pthread_mutex_lock(&audio.lock);
    const char *label = labels[audio.status];
    int live_source = audio.output == OUTPUT_FRUITYMUSIC && audio.active;
    pthread_mutex_unlock(&audio.lock);
    if (live_source) return fruitymusic_streaming() ? "Game audio streaming to FruityMusic"
                                                    : "Waiting for FruityMusic to play Digamma Live";
    return label;
}

void digamma_audio_stats(struct digamma_audio_stats *out)
{
    pthread_mutex_lock(&audio.lock);
    *out = audio.stats;
    pthread_mutex_unlock(&audio.lock);
}
