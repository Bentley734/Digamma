"""Verify the opt-in FruityMusic stream using a real loopback client."""

import argparse
import contextlib
from http.client import HTTPConnection
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
HOST = "127.0.0.1"
PORT = 9136
KEY = "digamma-local"
USER = "digamma"
ITEM = "digamma-live"
GRANULE = 2048
LEFT = 1234
RIGHT = -4321
HEADERS = {"Authorization": f'MediaBrowser Client="FruityMusic", Device="PS5", Token="{KEY}"'}
CATALOG = (
    f"/Items?userId={USER}&IncludeItemTypes=Audio&Recursive=true"
    "&EnableImages=false&EnableUserData=false&Fields=AlbumArtist"
    "&SortBy=AlbumArtist,Album,ParentIndexNumber,IndexNumber,SortName&Limit=1"
)
STREAM = (
    f"/Audio/{ITEM}/stream.wav?static=false&container=wav&audioCodec=pcm_s16le"
    "&audioSampleRate=48000&audioChannels=2&maxAudioChannels=2&deviceId=FruityMusic-ps5"
)


SERVER = r"""
#include "fruitymusic.h"
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static atomic_int muted;

static void pcm(int16_t samples[1024])
{
    const int silent = atomic_load(&muted);
    for (unsigned i = 0; i < 1024; i += 2) {
        samples[i] = silent ? 0 : 1234;
        samples[i + 1] = silent ? 0 : -4321;
    }
}

int main(void)
{
    if (fruitymusic_start(pcm)) return 1;
    puts("ready");
    fflush(stdout);
    char command[24];
    while (fgets(command, sizeof command, stdin)) {
        command[strcspn(command, "\r\n")] = '\0';
        if (!strcmp(command, "mute")) atomic_store(&muted, 1);
        else if (!strcmp(command, "unmute")) atomic_store(&muted, 0);
        else if (!strcmp(command, "stop")) break;
        else if (!strcmp(command, "streaming")) {
            printf("%d\n", !!fruitymusic_streaming());
            fflush(stdout);
            continue;
        } else return 2;
        puts("ok");
        fflush(stdout);
    }
    fruitymusic_stop();
    return 0;
}
"""


# Reuse the stock client source with captured HTTP response bodies in place of
# libSceHttp. Python independently checks the real loopback requests above.
CLIENT = r"""
#include "jellyfin/jf.h"
#include "jellyfin/jf_pcm.h"
#include "net/net.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *users, *items, *wav;
char net_why[96];
struct net_stream { FILE *file; };

int net_get(const char *url, const char *headers, uint8_t **out, size_t *n,
            size_t max, volatile uint32_t *got)
{
    (void)got;
    assert(strstr(headers, "Token=\"digamma-local\""));
    const char *path = NULL;
    if (strstr(url, "/Users")) path = users;
    else if (strstr(url, "/Items?userId=digamma")) path = items;
    assert(path);
    FILE *f = fopen(path, "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    long length = ftell(f);
    assert(length > 0 && (size_t)length < max && !fseek(f, 0, SEEK_SET));
    *n = (size_t)length;
    *out = malloc(*n + 1);
    assert(*out && fread(*out, 1, *n, f) == *n);
    (*out)[*n] = 0;
    fclose(f);
    return 0;
}

int net_post(const char *url, const char *headers, const char *body, uint8_t **out, size_t max)
{
    (void)url; (void)headers; (void)body; (void)out; (void)max;
    return NET_ESETUP;
}

int net_open(const char *url, const char *headers, net_stream **s)
{
    assert(strstr(headers, "Token=\"digamma-local\""));
    assert(strstr(url, "/Audio/digamma-live/stream.wav?"));
    assert(strstr(url, "audioSampleRate=48000") && strstr(url, "audioChannels=2"));
    FILE *f = fopen(wav, "rb");
    assert(f);
    *s = malloc(sizeof **s);
    assert(*s);
    (*s)->file = f;
    return 0;
}

long net_read(net_stream *s, void *out, size_t n) { return (long)fread(out, 1, n, s->file); }
void net_close(net_stream *s) { fclose(s->file); free(s); }

static void log_message(const char *format, ...) { (void)format; }

static int track(const jf_item *item, void *data)
{
    (void)data;
    assert(!strcmp(item->id, "digamma-live") && !strcmp(item->name, "Digamma Live"));
    assert(item->secs == 0);
    return 0;
}

int main(int argc, char **argv)
{
    assert(argc == 5);
    users = argv[1];
    items = argv[2];
    wav = argv[3];
    assert(jf_load_library(argv[4], log_message, NULL, track, NULL, 1) == 1);
    char why[160];
    jf_pcm *reader = jf_pcm_open("digamma-live", 48000, 0, why, sizeof why);
    if (!reader) fprintf(stderr, "%s\n", why);
    assert(reader);
    int rate, channels;
    jf_pcm_format(reader, &rate, &channels);
    assert(rate == 48000 && channels == 2);
    int16_t block[1024];
    assert(jf_pcm_read(reader, block, 512) == 512);
    for (unsigned i = 0; i < 1024; i += 2)
        assert(block[i] == 1234 && block[i + 1] == -4321);
    jf_pcm_close(reader);
    return 0;
}
"""


def command(server, line, expected="ok"):
    server.stdin.write(line + "\n")
    server.stdin.flush()
    value = server.stdout.readline().strip()
    if expected is not None:
        assert value == expected, (line, value)
    return value


@contextlib.contextmanager
def request(path, headers=HEADERS):
    with contextlib.closing(HTTPConnection(HOST, PORT, timeout=5)) as connection:
        connection.request("GET", path, headers=headers)
        with connection.getresponse() as response:
            yield response


def check_wav(response):
    assert response.status == 200 and response.getheader("Transfer-Encoding") == "chunked"
    chunk = response.read(44)
    signature, length, kind, fmt, fmt_length, pcm, channels, hz, stride, frame, bits, data, size = (
        struct.unpack("<4sI4s4sIHHIIHH4sI", chunk)
    )
    assert (signature, kind, fmt, data) == (b"RIFF", b"WAVE", b"fmt ", b"data")
    assert (fmt_length, pcm, channels, hz, stride, frame, bits) == (16, 1, 2, 48000, 192000, 4, 16)
    assert length in (0, 0xFFFFFFFF) and size in (0, 0xFFFFFFFF)
    return chunk


def block(left, right):
    return struct.pack("<hh", left, right) * 512


def wait_streaming(server, active):
    deadline = time.monotonic() + 3
    expected = str(int(active))
    while command(server, "streaming", expected=None) != expected:
        assert time.monotonic() < deadline, f"streaming() did not reach {active}"
        time.sleep(0.01)


def run_wire_checks(server, scratch):
    with request("/Users", headers={"Authorization": 'MediaBrowser Token="invalid"'}) as res:
        assert res.status == 401
    with request("/Users") as res:
        assert res.status == 200
        users = res.read()
        assert json.loads(users)[0]["Id"] == USER
    with request("/Users/Me") as res:
        assert res.status == 200 and json.load(res)["Id"] == USER
    with request(CATALOG) as res:
        assert res.status == 200
        tracks = res.read()
        entries = json.loads(tracks)["Items"]
        assert len(entries) == 1 and entries[0]["Id"] == ITEM and entries[0]["Name"] == "Digamma Live"

    with request(STREAM) as stream:
        wav = check_wav(stream)
        wait_streaming(server, True)
        with request(STREAM) as second:
            assert second.status == 409
        start = time.monotonic()
        pcm = stream.read(GRANULE * 16)
        assert pcm == block(LEFT, RIGHT) * 16
        assert time.monotonic() - start > 0.06, "live PCM should arrive near the playback clock"

        command(server, "mute")
        # Permit a few already queued packets, then require silence in the same response.
        assert stream.read(GRANULE * 20)[-GRANULE:] == block(0, 0)
        command(server, "unmute")
        assert stream.read(GRANULE * 20)[-GRANULE:] == block(LEFT, RIGHT)
    wait_streaming(server, False)
    with request(STREAM) as stream:
        check_wav(stream)
        assert stream.read(GRANULE) == block(LEFT, RIGHT)
    wait_streaming(server, False)

    (scratch / "users.json").write_bytes(users)
    (scratch / "items.json").write_bytes(tracks)
    (scratch / "audio.wav").write_bytes(wav + pcm)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc")
    parser.add_argument("--fruitymusic", type=Path, help="stock FruityMusic source checkout")
    args = parser.parse_args()
    env = dict(os.environ)
    compiler = Path(args.cc)
    if compiler.parent != Path("."):
        env["PATH"] = str(compiler.resolve().parent) + os.pathsep + env["PATH"]
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-pthread"]

    with tempfile.TemporaryDirectory() as output:
        scratch = Path(output)
        server_c = scratch / "server.c"
        server_exe = scratch / "server.exe"
        server_c.write_text(SERVER, encoding="utf-8")
        subprocess.run(
            [args.cc, *flags, "-Werror", "-I", ROOT.as_posix(), server_c.as_posix(),
             (ROOT / "fruitymusic.c").as_posix(), "-o", server_exe.as_posix()],
            check=True, env=env,
        )
        with subprocess.Popen([server_exe], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env) as server:
            try:
                assert server.stdout.readline().strip() == "ready"
                run_wire_checks(server, scratch)
            finally:
                if server.poll() is None:
                    server.stdin.write("stop\n")
                    server.stdin.flush()
                    try:
                        server.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        server.kill()
                        raise
            assert server.returncode == 0
        print("FruityMusic wire checks passed for authorization, library, 48 kHz PCM, mute and reconnect")

        if args.fruitymusic:
            src = args.fruitymusic.resolve() / "src"
            client_c = scratch / "client.c"
            client_exe = scratch / "client.exe"
            client_c.write_text(CLIENT, encoding="utf-8")
            config = scratch / "jellyfin.txt"
            original = f"url=http://{HOST}:{PORT}\napi_key={KEY}\n"
            config.write_text(original, encoding="utf-8")
            sources = [src / "jellyfin" / file for file in ("jf.c", "jf_pcm.c", "json.c")]
            subprocess.run(
                [args.cc, *flags, "-I", src.as_posix(), client_c.as_posix(), *(path.as_posix() for path in sources),
                 "-o", client_exe.as_posix()], check=True, env=env,
            )
            subprocess.run(
                [client_exe, scratch / "users.json", scratch / "items.json", scratch / "audio.wav", config],
                check=True, timeout=5, env=env,
            )
            assert config.read_text(encoding="utf-8") == original
            print("Stock FruityMusic parsed the captured library and decoded the live WAV through its Jellyfin reader")


if __name__ == "__main__":
    main()
