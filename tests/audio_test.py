"""Exercise Digamma's audio routes with mocks and optionally FruitBasket's speaker mixer."""

import argparse
import os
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

#define PHONE_AUDIO_TV 1
#define PHONE_AUDIO_PAD 2
#define PHONE_AUDIO_APP_SHOWN 0
static int phone_audio_open(unsigned flags);
static int phone_audio_close(int handle);
static int phone_audio_write(int handle, const int16_t *pcm, unsigned frames);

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
static int receiver_mode, pending_ack, sent_audio, sent_silence, releases, probes;
static int native_opened, native_closed, native_audio;
static int fail_background_open, fail_background_write, background_opened, main_opened, volume_set;
static struct lease_header next_ack;
static pthread_t app_thread;
static int phone_ready, phone_attempts, phone_handle, phone_writes, phone_closed;
static unsigned phone_flags;
static int16_t phone_block[grain * channels];

static int phone_audio_open(unsigned flags)
{
    assert(pthread_equal(pthread_self(), app_thread) && !phone_handle);
    phone_flags = flags;
    ++phone_attempts;
    if (!phone_ready) return -1;
    phone_handle = 40 + phone_attempts;
    return phone_handle;
}

static int phone_audio_close(int handle)
{
    assert(pthread_equal(pthread_self(), app_thread) && handle > 0 && handle == phone_handle);
    phone_handle = 0;
    ++phone_closed;
    return 0;
}

static int phone_audio_write(int handle, const int16_t *pcm, unsigned frames)
{
    assert(pthread_equal(pthread_self(), app_thread) && handle > 0 && handle == phone_handle);
    assert(frames == 512 && pcm);
    memcpy(phone_block, pcm, sizeof phone_block);
    ++phone_writes;
    return phone_ready ? (int)frames : 0;
}

static void check_phone_pcm(int16_t left, int16_t right)
{
    for (size_t i = 0; i < grain; ++i)
        assert(phone_block[2*i] == left && phone_block[2*i+1] == right);
}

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
    pthread_mutex_lock(&mock_lock);
    ++probes;
    pthread_mutex_unlock(&mock_lock);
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
    int16_t source[start_buffer * channels], block[grain * channels];
    for (int i = 0; i < start_buffer * channels; ++i) source[i] = (int16_t)(i - grain);
    digamma_audio_feed(source, start_buffer, rate, channels);
    assert(fill_block(block, 0));
    assert(!memcmp(block + 4 * channels, source, (grain - 4) * channels * sizeof *source));
    digamma_audio_active(0);
}

static void feed_mono(int16_t value)
{
    int16_t samples[4096];
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) samples[i] = value;
    digamma_audio_feed(samples, sizeof samples / sizeof samples[0], 24000, 1);
}

static void check_phone(void)
{
    assert(digamma_audio_set_output(OUTPUT_PS5, SPEAKERS_CONTROLLER) == -1);
    assert(digamma_audio_set_output(OUTPUT_PS5, SPEAKERS_BOTH) == -1);
    assert(digamma_audio_set_output(OUTPUT_PHONE, 0) == -1);
    assert(digamma_audio_set_output(OUTPUT_PHONE, 4) == -1);
    assert(!digamma_audio_set_output(OUTPUT_PHONE, SPEAKERS_BOTH));
    assert(!digamma_audio_active(1));
    assert(digamma_audio_set_output(OUTPUT_PS5, SPEAKERS_TV) == -1);
    digamma_audio_tick(1.0);  // Service not ready yet.
    assert(phone_flags == (PHONE_AUDIO_TV | PHONE_AUDIO_PAD | PHONE_AUDIO_APP_SHOWN));
    assert(phone_attempts == 1 && !phone_writes && !audio.running);
    feed_mono(100);  // Stale backlog must lose out to the newer stereo samples.
    int16_t stereo[4096];
    for (int i = 0; i < 4096; ++i) stereo[i] = i % 2 ? -700 : 700;
    digamma_audio_feed(stereo, 2048, 32768, 2);
    phone_ready = 1;
    digamma_audio_tick(1.996);
    assert(phone_attempts == 1 && !phone_writes);
    digamma_audio_tick(2.0);
    assert(phone_attempts == 2 && phone_writes == 1 && audio.count == 2 * grain);
    check_phone_pcm(700, -700);
    assert(!digamma_audio_active(1));  // Idempotent activation keeps the same stream.
    digamma_audio_tick(2.004);
    digamma_audio_tick(2.008);
    assert(phone_writes == 2);
    check_phone_pcm(700, -700);
    phone_ready = 0;  // A zero write drops this block without starting another output.
    digamma_audio_tick(2.012);
    assert(phone_writes == 3 && !audio.count && audio.stats.output_frames == 2 * grain);
    assert(!audio.running && !counter(&native_opened) && !counter(&probes));
    phone_ready = 1;
    digamma_audio_feed(stereo, grain, rate, channels);
    digamma_audio_tick(2.024);
    assert(phone_writes == 4 && !audio.count && audio.stats.output_frames == 3 * grain);
    check_phone_pcm(700, -700);
    assert(!digamma_audio_active(0) && phone_closed == 1 && !phone_handle);
    assert(!digamma_audio_active(0) && phone_closed == 1);
    digamma_audio_tick(2.5);
    assert(phone_attempts == 2 && phone_writes == 4);

    // One second of 60 Hz video on FruitBasket's 4 ms live tick.
    assert(!digamma_audio_set_output(OUTPUT_PHONE, SPEAKERS_TV));
    assert(!digamma_audio_active(1));
    unsigned frames = 0;
    for (unsigned tick = 0; tick < 250; ++tick) {
        unsigned target = (tick * 60 / 250 + 1) * 32768 / 60;
        if (target > frames) digamma_audio_feed(stereo, target - frames, 32768, 2);
        frames = target;
        digamma_audio_tick(3.0 + tick * 0.004);
        assert(audio.stats.output_frames <= tick * 192 + 2 * grain);
        check_phone_pcm(700, -700);
    }
    assert(phone_flags == (PHONE_AUDIO_TV | PHONE_AUDIO_APP_SHOWN));
    assert(frames == 32768 && audio.stats.output_frames == 93 * grain);
    assert(!digamma_audio_active(0) && phone_closed == 2 && !phone_handle);
}

static void check_phone_volume(void)
{
    assert(!digamma_audio_set_output(OUTPUT_PHONE, SPEAKERS_CONTROLLER));
    assert(!digamma_audio_active(1));
    const int writes = phone_writes;
    digamma_audio_tick(4.0);
    assert(phone_flags == (PHONE_AUDIO_PAD | PHONE_AUDIO_APP_SHOWN));
    assert(phone_writes == writes);  // No PCM has arrived in this session yet.
    digamma_audio_volume(75);
    feed_mono(1200);
    digamma_audio_tick(4.004);
    assert(phone_writes == writes + 1);
    check_phone_pcm(900, 900);
    struct digamma_audio_stats stats;
    digamma_audio_stats(&stats);
    assert(stats.input_frames == 4096 && stats.output_frames == grain && stats.peak == 900);

    // Changes also apply to samples queued before the adjustment.
    digamma_audio_volume(25);
    digamma_audio_tick(4.016);
    assert(phone_writes == writes + 2);
    check_phone_pcm(300, 300);
    digamma_audio_volume(0);
    digamma_audio_tick(4.028);
    assert(phone_writes == writes + 3);
    check_phone_pcm(0, 0);
    feed_mono(1200);
    digamma_audio_volume(150);
    digamma_audio_tick(4.040);
    assert(phone_writes == writes + 4 && audio.count == 2 * grain);
    check_phone_pcm(1200, 1200);
    assert(!digamma_audio_active(0) && !audio.count && phone_closed == 3);
    feed_mono(111);  // Ignore input between sessions.
    assert(!digamma_audio_active(1));
    digamma_audio_tick(4.044);
    assert(phone_handle && phone_writes == writes + 4);
    int16_t stereo[start_buffer * channels];
    for (size_t i = 0; i < start_buffer; ++i) {
        stereo[2*i] = INT16_MIN;
        stereo[2*i+1] = INT16_MAX;
    }
    digamma_audio_feed(stereo, start_buffer, rate, channels);
    digamma_audio_tick(4.048);
    assert(phone_writes == writes + 5 && !memcmp(stereo, phone_block, sizeof phone_block));
    digamma_audio_volume(50);
    digamma_audio_tick(4.060);
    assert(phone_writes == writes + 6);
    check_phone_pcm(-16384, 16383);
    assert(!digamma_audio_active(0) && phone_closed == 4 && !phone_handle);
    assert(!audio.running && !counter(&native_opened) && !counter(&probes));
}

#ifdef TEST_FRUITBASKET_MIX
#include "mix.h"

static void check_radio_mix(void)
{
    // A stereo radio client stays on the TV while audiod feeds the v8 speaker buses.
    static struct stream radio = {.route = SPK_TV, .vol = 32768, .padvol = -1, .version = 7};
    static struct stream app = {.route = SPK_TV | SPK_PAD, .vol = 32768, .padvol = -1, .version = 8};
    const enum digamma_speakers routes[] = {SPEAKERS_TV, SPEAKERS_CONTROLLER, SPEAKERS_BOTH};
    enum { PLAYING, MUTED, RESUMED, STOPPED, STEPS,
           RADIO_FRAMES = grain * STEPS * (sizeof routes / sizeof *routes) };
    _Static_assert(grain % GRAIN == 0 && RADIO_FRAMES >= 4800 && RADIO_FRAMES <= RCAP,
                   "radio needs the speaker service's initial stereo buffer");
    int16_t music[2 * RADIO_FRAMES], game[2 * grain];
    for (int i = 0; i < RADIO_FRAMES; ++i) {
        music[2*i] = 1000 + i;       // Distinct samples reveal skips or restarted playback.
        music[2*i+1] = -800 - i;
    }
    for (int i = 0; i < grain; ++i) {
        game[2*i] = 1000 + 2*i;
        game[2*i+1] = -400;         // Nonzero controller downmix of 300 + i.
    }
    enqueue(&radio, music, RADIO_FRAMES, 0);
    int pos = 0;
    double now = 4.1;
    for (size_t r = 0; r < sizeof routes / sizeof *routes; ++r) {
        assert(!digamma_audio_set_output(OUTPUT_PHONE, routes[r]));
        assert(!digamma_audio_active(1));
        for (int step = PLAYING; step < STEPS; ++step) {
            if (step == STOPPED) assert(!digamma_audio_active(0));
            digamma_audio_volume(step == MUTED ? 0 : 100);
            int writes = phone_writes;
            digamma_audio_feed(game, grain, rate, channels);
            digamma_audio_tick(now);
            now += 0.012;
            if (step == STOPPED) {
                assert(phone_writes == writes && !phone_handle);
            } else {
                assert(phone_ready && phone_writes == writes + 1 && phone_flags == (unsigned)routes[r]);
                // Model audiod at unity gain and zero delay. Use Digamma's actual SDK write.
                int16_t buses[3 * grain];
                for (int i = 0; i < grain; ++i) {
                    int l = phone_block[2*i], right = phone_block[2*i+1];
                    buses[3*i] = phone_flags & PHONE_AUDIO_TV ? l : 0;
                    buses[3*i+1] = phone_flags & PHONE_AUDIO_TV ? right : 0;
                    buses[3*i+2] = phone_flags & PHONE_AUDIO_PAD ? (l + right) / 2 : 0;
                }
                enqueue(&app, buses, grain, 1);
            }
            const int audible = step == PLAYING || step == RESUMED;
            const int tv = audible && routes[r] != SPEAKERS_CONTROLLER;
            const int pad = audible && routes[r] != SPEAKERS_TV;
            for (int part = 0; part < grain; part += GRAIN) {
                struct mix out = {0};
                assert(mix_stream(&radio, &out) == SPK_TV);
                assert(mix_stream(&app, &out) == ((tv ? SPK_TV : 0) | (pad ? SPK_PAD : 0)));
                for (int i = 0; i < GRAIN; ++i, ++pos) {
                    int frame = part + i;
                    assert(clip(out.tv[2*i]) == music[2*pos] + (tv ? game[2*frame] : 0));
                    assert(clip(out.tv[2*i+1]) == music[2*pos+1] + (tv ? game[2*frame+1] : 0));
                    assert(clip(out.pad[i]) == (pad ? 300 + frame : 0));
                }
            }
            assert(radio.playing && radio.count == RADIO_FRAMES - pos && !app.count);
        }
    }
    assert(pos == RADIO_FRAMES && !counter(&native_opened) && !counter(&probes));
    puts("Passed FruitBasket speaker mix with continuous radio through TV, controller, both, mute and stop");
}
#endif

int main(void)
{
    app_thread = pthread_self();
    check_interpolation();
    check_phone();
    check_phone_volume();
#ifdef TEST_FRUITBASKET_MIX
    check_radio_mix();
#endif
    assert(!digamma_audio_set_output(OUTPUT_PS5, SPEAKERS_TV));

    receiver(1);   // The peer sees the lease, but cannot yet play audio.
    digamma_audio_volume(50);
    assert(digamma_audio_active(1) == 0);
    feed_mono(1400);  // The Plexify mock expects 700 on both channels.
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
    digamma_audio_volume(75);
    assert(digamma_audio_active(1) == 0);
    feed_mono(1200);  // The native port mock expects 900.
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
    feed_mono(1200);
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
    feed_mono(1200);
    wait_status("Game audio on PS5 main output");
    assert(counter(&background_opened) == 3 && counter(&main_opened) == 2);
    assert(counter(&volume_set) == 4);
    digamma_audio_stats(&stats);
    assert(stats.output_error == -21);

    assert(digamma_audio_active(0) == 0);
    wait_count(&native_closed, 4);
    // The legacy worker remains alive but must stay idle while Phone owns playback.
    const int direct_before = counter(&native_opened), probes_before = counter(&probes);
    const int writes_before = phone_writes;
    const int closed_before = phone_closed;
    assert(!digamma_audio_set_output(OUTPUT_PHONE, SPEAKERS_CONTROLLER));
    assert(!digamma_audio_active(1));
    digamma_audio_volume(50);
    feed_mono(1400);
    digamma_audio_tick(5.0);
    assert(phone_flags == (PHONE_AUDIO_PAD | PHONE_AUDIO_APP_SHOWN));
    assert(phone_writes == writes_before + 1);
    check_phone_pcm(700, 700);
    phone_ready = 0;
    digamma_audio_tick(5.012);
    assert(phone_writes == writes_before + 2);
    digamma_audio_stats(&stats);
    assert(stats.output_frames == grain);
    digamma_audio_shutdown();
    assert(phone_closed == closed_before + 1 && !phone_handle);
    assert(counter(&native_opened) == direct_before && counter(&probes) == probes_before);
    assert(digamma_audio_set_output(OUTPUT_PHONE, SPEAKERS_TV) == -1);
    assert(digamma_audio_active(1) == -1);
    puts("Passed Phone speakers, pacing, retries and flush, interpolation, per-route gain, Plexify and PS5 fallback");
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    parser.add_argument("--fruitbasket", type=Path, help="also test the speaker mixer in a FruitBasket 0.2.9 checkout")
    args = parser.parse_args()
    mixer_flags = []
    if args.fruitbasket:
        audiod = args.fruitbasket / "sdk/audiod"
        if not (audiod / "mix.h").is_file():
            parser.error(f"Cannot find FruitBasket's speaker mixer in {audiod}")
        mixer_flags = ["-DTEST_FRUITBASKET_MIX", "-I", audiod]
    source = (ROOT / "audio.c").read_text(encoding="utf-8")
    portable_body = source[source.index("/* Ordinary PS5 AudioOut ABI"):]
    with tempfile.TemporaryDirectory() as folder:
        scratch = Path(folder)
        test = scratch / "audio_test.c"
        result = scratch / "audio-test.exe"
        test.write_text(PRELUDE + portable_body + HARNESS, encoding="utf-8")
        subprocess.run([args.cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-I", ROOT, *mixer_flags, test, "-pthread", "-o", result], check=True)
        # LLVM-MinGW ships the pthread runtime alongside Clang.
        env = dict(os.environ)
        if Path(args.cc).parent != Path("."):
            env["PATH"] = str(Path(args.cc).resolve().parent) + os.pathsep + env["PATH"]
        subprocess.run([result], check=True, env=env, timeout=30)


if __name__ == "__main__":
    main()
