"""Exercise Digamma's audio worker with mock PS5 ports and a local PCM receiver."""

import argparse
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]

PRELUDE = r"""
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "audio.h"
#include "fruitymusic.h"

#define PHONE_AUDIO_TV 1
#define PHONE_AUDIO_PAD 2
#define PHONE_AUDIO_APP_SHOWN 0
static int phone_writes, phone_closed, phone_ready;
static int phone_audio_open(unsigned flags)
{
    assert(flags == (PHONE_AUDIO_TV | PHONE_AUDIO_PAD | PHONE_AUDIO_APP_SHOWN));
    return phone_ready ? 42 : -1;
}
static int phone_audio_close(int handle)
{
    assert(handle == 42);
    ++phone_closed;
    return 0;
}
static int phone_audio_write(int handle, const int16_t *pcm, unsigned frames)
{
    assert(handle == 42 && frames == 512);
    for (unsigned i = 0; i < frames; ++i)
        assert(pcm[2*i] == 700 && pcm[2*i+1] == -700);
    ++phone_writes;
    return phone_ready ? frames : 0;
}

#define AF_INET 2
#define SOCK_DGRAM 2
#define IPPROTO_UDP 17
#define INADDR_LOOPBACK 0x7f000001u
#define MSG_DONTWAIT 0x80

struct sockaddr { unsigned family; };
struct sockaddr_in { unsigned sin_family; uint16_t sin_port; struct { uint32_t s_addr; } sin_addr; };
static uint16_t htons(uint16_t port) { return port; }
static uint32_t htonl(uint32_t address) { return address; }
static int socket(int family, int type, int protocol);
static int connect(int fd, const struct sockaddr *address, size_t size);
static ssize_t send(int fd, const void *data, size_t size, int flags);
static ssize_t recv(int fd, void *data, size_t size, int flags);
static int mock_close_socket(int fd);
#define close mock_close_socket
"""

HARNESS = r"""
static pthread_mutex_t mock_lock = PTHREAD_MUTEX_INITIALIZER;
static int receiver_mode, pending_ack, sent_audio, sent_silence, releases;
static int native_opened, native_closed, native_audio;
static int fail_background_open, fail_background_write, background_opened, main_opened, volume_set;
static struct lease_header next_ack;
static void (*local_read)(int16_t block[1024]);

int fruitymusic_start(void (*read_pcm)(int16_t block[1024]))
{
    assert(read_pcm);
    local_read = read_pcm;
    return 0;
}
void fruitymusic_stop(void) { local_read = NULL; }
int fruitymusic_streaming(void) { return local_read != NULL; }

static void millisecond(void)
{
    struct timespec delay = {.tv_nsec = 1000000};
    nanosleep(&delay, NULL);
}

static void receiver(int mode)
{
    pthread_mutex_lock(&mock_lock);
    receiver_mode = mode;
    pthread_mutex_unlock(&mock_lock);
}

static int counter(int *value)
{
    pthread_mutex_lock(&mock_lock);
    int total = *value;
    pthread_mutex_unlock(&mock_lock);
    return total;
}

static void wait_count(int *value, int minimum)
{
    for (unsigned attempt = 0; attempt < 1500; ++attempt) {
        if (counter(value) >= minimum) return;
        millisecond();
    }
    fprintf(stderr, "Timed out waiting for %d events, saw %d (%s)\n",
            minimum, counter(value), digamma_audio_status());
    assert(0);
}

static void wait_status(const char *label)
{
    for (unsigned attempt = 0; attempt < 1500; ++attempt) {
        if (!strcmp(digamma_audio_status(), label)) return;
        millisecond();
    }
    fprintf(stderr, "Expected %s, saw %s\n", label, digamma_audio_status());
    assert(0);
}

static int socket(int family, int type, int protocol)
{
    assert(family == AF_INET && type == SOCK_DGRAM && protocol == IPPROTO_UDP);
    return 17;
}

static int connect(int fd, const struct sockaddr *address, size_t size)
{
    const struct sockaddr_in *in = (const struct sockaddr_in *)address;
    assert(fd == 17 && size == sizeof *in && in->sin_family == AF_INET);
    assert(in->sin_port == lease_port && in->sin_addr.s_addr == INADDR_LOOPBACK);
    return 0;
}

static ssize_t send(int fd, const void *data, size_t size, int flags)
{
    struct lease_header incoming;
    assert(fd == 17 && size >= sizeof incoming && flags == MSG_DONTWAIT);
    memcpy(&incoming, data, sizeof incoming);
    assert(incoming.magic == lease_magic && incoming.session && incoming.stamp);
    pthread_mutex_lock(&mock_lock);
    if (incoming.kind == lease_release) {
        assert(size == sizeof incoming);
        ++releases;
    } else {
        assert(incoming.kind == lease_pcm && size == sizeof(struct lease_packet));
        const struct lease_packet *packet = data;
        if (packet->pcm[0]) {
            assert(packet->pcm[0] == 700 && packet->pcm[1] == 700);
            ++sent_audio;
        } else ++sent_silence;
        if (receiver_mode) {
            next_ack = incoming;
            next_ack.kind = lease_ack;
            next_ack.flags = receiver_mode == 2 ? peer_ready : 0;
            pending_ack = 1;
        }
    }
    pthread_mutex_unlock(&mock_lock);
    return (ssize_t)size;
}

static ssize_t recv(int fd, void *data, size_t size, int flags)
{
    assert(fd == 17 && size > sizeof next_ack && flags == MSG_DONTWAIT);
    pthread_mutex_lock(&mock_lock);
    ssize_t result = -1;
    if (pending_ack) {
        memcpy(data, &next_ack, sizeof next_ack);
        pending_ack = 0;
        result = sizeof next_ack;
    }
    pthread_mutex_unlock(&mock_lock);
    return result;
}

static int mock_close_socket(int fd)
{
    assert(fd == 17);
    pthread_mutex_lock(&mock_lock);
    pending_ack = 0;
    pthread_mutex_unlock(&mock_lock);
    return 0;
}

int32_t sceAudioOutInit(void) { return (int32_t)audio_already_initialized; }

int32_t sceAudioOutOpen(int32_t user, int32_t type, int32_t index,
                       uint32_t samples, uint32_t hz, uint32_t format)
{
    assert(user == system_user && (type == background_port || type == main_port) && index == 0);
    assert(samples == grain && hz == rate && format == s16_stereo);
    pthread_mutex_lock(&mock_lock);
    ++native_opened;
    int handle;
    if (type == background_port) {
        ++background_opened;
        handle = fail_background_open ? -19 : 29;
    } else {
        ++main_opened;
        handle = 30;
    }
    pthread_mutex_unlock(&mock_lock);
    return handle;
}

int32_t sceAudioOutSetVolume(int32_t handle, uint32_t mask, int32_t *values)
{
    assert((handle == 29 || handle == 30) && mask == stereo_volume);
    assert(values[0] == unity_volume && values[1] == unity_volume);
    pthread_mutex_lock(&mock_lock);
    ++volume_set;
    pthread_mutex_unlock(&mock_lock);
    return 0;
}

int32_t sceAudioOutOutput(int32_t handle, const void *pcm)
{
    assert(handle == 29 || handle == 30);
    if (handle == 29 && counter(&fail_background_write)) return -21;
    const int16_t *samples = pcm;
    if (samples[0]) {
        assert(samples[0] == 900 && samples[1] == 900);
        pthread_mutex_lock(&mock_lock);
        ++native_audio;
        pthread_mutex_unlock(&mock_lock);
    }
    struct timespec grain_time = {.tv_nsec = grain_us * 1000};
    nanosleep(&grain_time, NULL);
    return 0;
}

int32_t sceAudioOutClose(int32_t handle)
{
    assert(handle == 29 || handle == 30);
    pthread_mutex_lock(&mock_lock);
    ++native_closed;
    pthread_mutex_unlock(&mock_lock);
    return 0;
}

static void check_interpolation(void)
{
    audio.active = 1;    // Check an exact tiny batch before starting the worker.
    const int16_t ramp[] = {0, 1000, 2000};
    digamma_audio_feed(ramp, 1, 24000, 1);
    digamma_audio_feed(ramp + 1, 2, 24000, 1);
    assert(audio.count == 4);
    for (size_t sample = 0; sample < audio.count; ++sample)
        assert(audio.pcm[sample][0] == (int16_t)(sample * 500) &&
               audio.pcm[sample][1] == audio.pcm[sample][0]);
    digamma_audio_active(0);
}

static void feed_mono(int16_t value)
{
    int16_t samples[4096];
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) samples[i] = value;
    digamma_audio_feed(samples, sizeof samples / sizeof samples[0], 24000, 1);
}

int main(void)
{
    check_interpolation();
    assert(!digamma_audio_set_output(OUTPUT_PHONE));
    assert(!digamma_audio_active(1));
    digamma_audio_tick(1.0);  // Service not ready yet.
    assert(!phone_writes && !audio.running);
    feed_mono(100);
    int16_t stereo[4096];
    for (int i = 0; i < 4096; ++i) stereo[i] = i % 2 ? -700 : 700;
    digamma_audio_feed(stereo, 2048, 32768, 2);
    phone_ready = 1;
    digamma_audio_tick(2.0);
    assert(phone_writes == 1 && audio.count == 2 * grain);
    digamma_audio_tick(2.004);
    digamma_audio_tick(2.008);
    assert(phone_writes == 2);
    phone_ready = 0;
    digamma_audio_tick(2.012);
    assert(phone_writes == 3 && !audio.count && audio.stats.output_frames == 2 * grain);
    assert(!digamma_audio_active(0) && phone_closed == 1);
    digamma_audio_tick(3.0);
    assert(phone_writes == 3);

    // One second of 60 Hz video on FruitBasket's 4 ms live tick.
    phone_ready = 1;
    assert(!digamma_audio_active(1));
    unsigned frames = 0;
    for (unsigned tick = 0; tick < 250; ++tick) {
        unsigned target = (tick * 60 / 250 + 1) * 32768 / 60;
        if (target > frames) digamma_audio_feed(stereo, target - frames, 32768, 2);
        frames = target;
        digamma_audio_tick(3.0 + tick * 0.004);
        assert(audio.stats.output_frames <= tick * 192 + 2 * grain);
    }
    assert(frames == 32768 && audio.stats.output_frames == 93 * grain);
    assert(!digamma_audio_active(0) && phone_closed == 2);
    assert(!digamma_audio_set_output(OUTPUT_PS5));

    receiver(1);   // The peer sees the lease, but cannot yet play audio.
    assert(digamma_audio_active(1) == 0);
    feed_mono(700);
    wait_count(&sent_silence, 1);
    assert(counter(&sent_audio) == 0 && counter(&native_opened) == 0);
    receiver(2);
    wait_status("Game audio through Plexify");
    wait_count(&sent_audio, 2);

    // Missing audio or a transport interruption keeps the same route.
    receiver(0);
    wait_status("Waiting for Plexify audio");
    assert(counter(&native_opened) == 0);
    assert(digamma_audio_active(0) == 0);
    wait_count(&releases, 1);
    wait_status("Game audio off");
    feed_mono(700);   // Muted samples must not leak into the next route.

    // A legacy receiver that never becomes ready must release the probe.
    receiver(1);
    const int network_before = counter(&sent_audio);
    assert(digamma_audio_active(1) == 0);
    feed_mono(900);
    wait_count(&native_audio, 2);
    wait_status("Game audio on PS5 background output");
    assert(counter(&native_opened) == 1 && counter(&background_opened) == 1);
    assert(counter(&releases) == 2 && counter(&sent_audio) == network_before);
    struct digamma_audio_stats stats;
    digamma_audio_stats(&stats);
    assert(stats.input_frames == 4096 && stats.output_frames >= grain && stats.peak == 900);
    assert((uint32_t)stats.init_result == audio_already_initialized && stats.background_result == 29);
    assert(counter(&volume_set) == 1);
    assert(digamma_audio_active(0) == 0);
    wait_count(&native_closed, 1);

    // Main stays available if the background port rejects either open or output.
    receiver(0);
    pthread_mutex_lock(&mock_lock);
    fail_background_open = 1;
    pthread_mutex_unlock(&mock_lock);
    assert(digamma_audio_active(1) == 0);
    feed_mono(900);
    wait_status("Game audio on PS5 main output");
    digamma_audio_stats(&stats);
    assert(stats.background_result == -19 && stats.main_result == 30);
    assert(digamma_audio_active(0) == 0);
    wait_count(&native_closed, 2);
    pthread_mutex_lock(&mock_lock);
    fail_background_open = 0;
    fail_background_write = 1;
    pthread_mutex_unlock(&mock_lock);
    assert(digamma_audio_active(1) == 0);
    feed_mono(900);
    wait_status("Game audio on PS5 main output");
    assert(counter(&background_opened) == 3 && counter(&main_opened) == 2);
    assert(counter(&volume_set) == 4);
    digamma_audio_stats(&stats);
    assert(stats.output_error == -21);

    assert(digamma_audio_active(0) == 0);
    wait_count(&native_closed, 4);
    int direct_before_source = counter(&native_opened);
    int probe_before_source = counter(&sent_silence);
    assert(digamma_audio_set_output(OUTPUT_FRUITYMUSIC) == 0 && local_read);
    int16_t block[grain * channels];
    local_read(block);
    assert(block[0] == 0 && block[1] == 0);
    assert(digamma_audio_active(1) == 0);
    feed_mono(900);
    local_read(block);
    assert(block[0] == 900 && block[1] == 900);
    assert(!strcmp(digamma_audio_status(), "Game audio streaming to FruityMusic"));
    digamma_audio_stats(&stats);
    assert(stats.input_frames == 4096 && stats.output_frames == grain && stats.peak == 900);
    assert(counter(&native_opened) == direct_before_source && counter(&sent_silence) == probe_before_source);
    assert(digamma_audio_active(0) == 0);
    local_read(block);
    for (size_t i = 0; i < grain * channels; ++i) assert(!block[i]);
    assert(digamma_audio_set_output(OUTPUT_PS5) == 0 && !local_read);
    assert(!digamma_audio_set_output(OUTPUT_PHONE));
    assert(!digamma_audio_active(1));
    phone_ready = 1;
    digamma_audio_tick(4.0);
    digamma_audio_shutdown();
    assert(phone_closed == 3);
    assert(digamma_audio_active(1) == -1);
    puts("Passed Phone pacing and release, interpolation, exclusive FruityMusic and Plexify routing, PS5 fallback and mute/release");
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    source = (ROOT / "audio.c").read_text(encoding="utf-8")
    portable_body = source[source.index("/* Ordinary PS5 AudioOut ABI"):]
    with tempfile.TemporaryDirectory() as folder:
        scratch = Path(folder)
        test = scratch / "audio_test.c"
        result = scratch / "audio-test.exe"
        test.write_text(PRELUDE + portable_body + HARNESS, encoding="utf-8")
        subprocess.run([args.cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", ROOT, test, "-pthread", "-o", result], check=True)
        subprocess.run([result], check=True)


if __name__ == "__main__":
    main()
