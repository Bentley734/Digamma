#include "fruitymusic.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum {
    bridge_port = 9136,
    client_slots = 4,
    request_limit = 4096,
    pcm_samples = 1024,
    pcm_bytes = pcm_samples * 2,
    grain_ns = 10666667,
    io_timeout_ns = 2000000000,
    poll_ms = 25,
};

enum client_mode { request, reply, stream };
struct client {
    int fd;
    enum client_mode mode;
    int read_closed;
    size_t request_len, out_len, out_sent;
    uint64_t deadline, next_grain;
    char request_buf[request_limit + 1];
    uint8_t out[pcm_bytes + 160];
};

static pthread_mutex_t lifecycle = PTHREAD_MUTEX_INITIALIZER;
static pthread_t worker;
static int listener = -1;
static void (*get_pcm)(int16_t samples[pcm_samples]);
static atomic_int stopping, streaming;

static uint64_t clock_ns(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static int nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    return flags < 0 ? -1 : fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static int would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

static void close_client(struct client *client)
{
    if (client->fd < 0) return;
    close(client->fd);
    client->fd = -1;
    if (client->mode == stream) atomic_store(&streaming, 0);
}

static void send_reply(struct client *client, const char *status, const char *body, uint64_t now)
{
    const int size = snprintf((char *)client->out, sizeof client->out,
                              "HTTP/1.1 %s\r\nContent-Type: application/json\r\n"
                              "Content-Length: %zu\r\nCache-Control: no-store\r\n"
                              "Connection: close\r\n\r\n%s", status, strlen(body), body);
    if (size < 0 || (size_t)size >= sizeof client->out) {
        close_client(client);
        return;
    }
    client->mode = reply;
    client->out_len = (size_t)size;
    client->out_sent = 0;
    client->deadline = now + io_timeout_ns;
}

static int auth_token(const char *header, const char *end)
{
    static const char header_key[] = "Authorization:";
    static const char scheme[] = "MediaBrowser ";
    static const char token[] = ", Token=\"digamma-local\"";
    for (const char *line = header; line < end;) {
        const char *eol = strstr(line, "\r\n");
        if (!eol || eol > end) break;
        const size_t length = (size_t)(eol - line);
        if (length >= sizeof header_key + sizeof scheme + sizeof token - 3 &&
            !strncasecmp(line, header_key, sizeof header_key - 1)) {
            const char *value = line + sizeof header_key - 1;
            while (value < eol && (*value == ' ' || *value == '\t')) ++value;
            return (size_t)(eol - value) >= sizeof scheme + sizeof token - 2 &&
                   !memcmp(value, scheme, sizeof scheme - 1) &&
                   !memcmp(eol - (sizeof token - 1), token, sizeof token - 1);
        }
        line = eol + 2;
    }
    return 0;
}

static size_t append_chunk(uint8_t *out, const uint8_t *data, size_t size)
{
    const int header_size = snprintf((char *)out, 16, "%zx\r\n", size);
    memcpy(out + header_size, data, size);
    memcpy(out + header_size + size, "\r\n", 2);
    return (size_t)header_size + size + 2;
}

static void open_stream(struct client *client, uint64_t now)
{
    static const char headers[] =
        "HTTP/1.1 200 OK\r\nContent-Type: audio/wav\r\nTransfer-Encoding: chunked\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
    /* With FruityMusic's streaming WAV reader, PCM runs to the end of the
     * HTTP response. The RIFF and data lengths are unspecified. */
    static const uint8_t wav[] = {
        'R','I','F','F', 0xff,0xff,0xff,0xff, 'W','A','V','E',
        'f','m','t',' ', 16,0,0,0, 1,0, 2,0, 0x80,0xbb,0,0,
        0x00,0xee,0x02,0, 4,0, 16,0, 'd','a','t','a', 0xff,0xff,0xff,0xff,
    };
    if (atomic_load(&streaming)) {
        send_reply(client, "409 Conflict", "{}", now);
        return;
    }
    const size_t header_size = sizeof headers - 1;
    memcpy(client->out, headers, header_size);
    client->out_len = header_size + append_chunk(client->out + header_size, wav, sizeof wav);
    client->out_sent = 0;
    client->deadline = now + io_timeout_ns;
    client->next_grain = now;
    client->mode = stream;
    atomic_store(&streaming, 1);
}

static void respond(struct client *client, const char *end, uint64_t now)
{
    static const char users[] = "[{\"Id\":\"digamma\",\"Name\":\"Digamma\"}]";
    static const char me[] = "{\"Id\":\"digamma\",\"Name\":\"Digamma\"}";
    static const char items[] =
        "{\"Items\":[{\"Id\":\"digamma-live\",\"Name\":\"Digamma Live\",\"Type\":\"Audio\","
        "\"Album\":\"Digamma\",\"AlbumArtist\":\"Digamma\",\"RunTimeTicks\":0}],\"TotalRecordCount\":1}";
    char *start = client->request_buf;
    const char *eol = strstr(start, "\r\n");
    if (!eol || eol > end || eol - start < 14 || memcmp(start, "GET ", 4)) {
        send_reply(client, "400 Bad Request", "{}", now);
        return;
    }
    char *path = start + 4;
    char *path_end = memchr(path, ' ', (size_t)(eol - path));
    if (!path_end || strncmp(path_end + 1, "HTTP/1.", 7) || eol - path_end != 9 ||
        (eol[-1] != '0' && eol[-1] != '1')) {
        send_reply(client, "400 Bad Request", "{}", now);
        return;
    }
    if (!auth_token(eol + 2, end)) {
        send_reply(client, "401 Unauthorized", "{}", now);
        return;
    }
    *path_end = '\0';
    char *query = strchr(path, '?');
    if (query) *query = '\0';
    if (!strcmp(path, "/Users")) send_reply(client, "200 OK", users, now);
    else if (!strcmp(path, "/Users/Me")) send_reply(client, "200 OK", me, now);
    else if (!strcmp(path, "/Items") || !strcmp(path, "/Users/digamma/Items"))
        send_reply(client, "200 OK", items, now);
    else if (!strcmp(path, "/Audio/digamma-live/stream.wav")) open_stream(client, now);
    else send_reply(client, "404 Not Found", "{}", now);
}

static void read_request(struct client *client, uint64_t now)
{
    char *next = client->request_buf + client->request_len;
    ssize_t count = recv(client->fd, next, request_limit - client->request_len, 0);
    if (count <= 0) {
        if (!count || !would_block()) close_client(client);
        return;
    }
    if (memchr(next, '\0', (size_t)count)) {
        send_reply(client, "400 Bad Request", "{}", now);
        return;
    }
    client->request_len += (size_t)count;
    client->request_buf[client->request_len] = '\0';
    const char *end = strstr(client->request_buf, "\r\n\r\n");
    if (end) respond(client, end, now);
    else if (client->request_len == request_limit) {
        send_reply(client, "431 Request Header Fields Too Large", "{}", now);
    }
}

static void next_pcm(struct client *client, uint64_t now)
{
    int16_t samples[pcm_samples];
    uint8_t pcm[pcm_bytes];
    get_pcm(samples);
    for (size_t i = 0; i < pcm_samples; ++i) {
        const uint16_t sample = (uint16_t)samples[i];
        pcm[2 * i] = (uint8_t)sample;
        pcm[2 * i + 1] = (uint8_t)(sample >> 8);
    }
    client->out_len = append_chunk(client->out, pcm, sizeof pcm);
    client->out_sent = 0;
    client->deadline = now + io_timeout_ns;
    if (now - client->next_grain >= grain_ns) client->next_grain = now;
    client->next_grain += grain_ns;
}

static void write_pending(struct client *client)
{
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    const ssize_t sent = send(client->fd, client->out + client->out_sent,
                              client->out_len - client->out_sent, flags);
    if (sent <= 0) {
        if (!sent || !would_block()) close_client(client);
        return;
    }
    client->out_sent += (size_t)sent;
    if (client->out_sent != client->out_len) return;
    if (client->mode == reply) close_client(client);
    else client->out_sent = client->out_len = 0;
}

static void add_client(struct client clients[client_slots], uint64_t now)
{
    int fd = accept(listener, NULL, NULL);
    if (fd < 0) return;
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
    const int enabled = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof enabled)) {
        close(fd);
        return;
    }
#endif
    if (!nonblocking(fd)) {
        for (size_t i = 0; i < client_slots; ++i) {
            if (clients[i].fd >= 0) continue;
            clients[i] = (struct client){.fd = fd, .deadline = now + io_timeout_ns};
            return;
        }
    }
    close(fd);
}

static void *serve(void *unused)
{
    (void)unused;
    struct client clients[client_slots];
    for (size_t i = 0; i < client_slots; ++i) clients[i].fd = -1;
    while (!atomic_load(&stopping)) {
        uint64_t now = clock_ns();
        struct pollfd fds[client_slots + 1] = {{.fd = listener, .events = POLLIN}};
        int timeout = poll_ms;
        for (size_t i = 0; i < client_slots; ++i) {
            struct client *client = &clients[i];
            struct pollfd *fd = &fds[i + 1];
            if (client->fd >= 0 && (client->mode == request || client->out_len) && now >= client->deadline)
                close_client(client);
            fd->fd = client->fd;
            if (client->fd < 0) continue;
            if (client->mode == stream && !client->out_len) {
                if (now >= client->next_grain) next_pcm(client, now);
                else {
                    int wait = (int)((client->next_grain - now + 999999) / 1000000);
                    if (wait < timeout) timeout = wait;
                }
            }
            if (client->mode != reply && !client->read_closed) fd->events |= POLLIN;
            if (client->out_len) fd->events |= POLLOUT;
        }
        int ready = poll(fds, client_slots + 1, timeout);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0 || (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))) break;
        if (atomic_load(&stopping)) break;
        now = clock_ns();
        for (size_t i = 0; i < client_slots; ++i) {
            struct client *client = &clients[i];
            short events = fds[i + 1].revents;
            if (client->fd < 0) continue;
            if (events & (POLLERR | POLLHUP | POLLNVAL)) {
                close_client(client);
                continue;
            }
            if (events & POLLIN) {
                if (client->mode == request) read_request(client, now);
                else if (client->mode == stream) {
                    uint8_t byte;
                    ssize_t read = recv(client->fd, &byte, sizeof byte, 0);
                    if (!read) client->read_closed = 1;
                    else if (read > 0 || !would_block()) close_client(client);
                }
            }
            if (client->fd >= 0 && (events & POLLOUT) && client->out_len) write_pending(client);
        }
        if (fds[0].revents & POLLIN) add_client(clients, now);
    }
    for (size_t i = 0; i < client_slots; ++i) close_client(&clients[i]);
    return NULL;
}

int fruitymusic_start(void (*read_pcm)(int16_t samples[pcm_samples]))
{
    if (!read_pcm) { errno = EINVAL; return -1; }
    pthread_mutex_lock(&lifecycle);
    if (listener >= 0) {
        const int same = read_pcm == get_pcm;
        pthread_mutex_unlock(&lifecycle);
        if (!same) errno = EBUSY;
        return same ? 0 : -1;
    }
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(bridge_port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    int error = fd < 0 ? errno : 0;
    if (fd >= 0) {
        const int reuse = 1;
        if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse) || nonblocking(fd) ||
            bind(fd, (const struct sockaddr *)&address, sizeof address) || listen(fd, client_slots)) {
            error = errno;
        } else {
            listener = fd;
            get_pcm = read_pcm;
            atomic_store(&stopping, 0);
            atomic_store(&streaming, 0);
            error = pthread_create(&worker, NULL, serve, NULL);
        }
        if (error) {
            close(fd);
            listener = -1;
            get_pcm = NULL;
        }
    }
    pthread_mutex_unlock(&lifecycle);
    if (error) { errno = error; return -1; }
    return 0;
}

void fruitymusic_stop(void)
{
    pthread_mutex_lock(&lifecycle);
    if (listener >= 0) {
        atomic_store(&stopping, 1);
        pthread_join(worker, NULL);
        close(listener);
        listener = -1;
        get_pcm = NULL;
    }
    pthread_mutex_unlock(&lifecycle);
}

int fruitymusic_streaming(void)
{
    return atomic_load(&streaming);
}
