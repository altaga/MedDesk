/*
 * Adapter runtime: one network input, strict parsing, timestamp on arrival, publish on the bus,
 * heartbeat to the supervisor, and explicit "unavailable" marks when the instrument goes quiet.
 * TCP and UDP instrument links are unauthenticated; MQTT links require a password. None is encrypted.
 * --allow restricts any of them to one source address.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>

#include "meddesk/adapter.h"
#include "meddesk/bus.h"
#include "meddesk/mqtt.h"

#define LINE_MAX_LEN 128
#define SECRET_MAX 64
#define LOGIN_NS 3000000000ull          /* an MQTT client must authenticate within this */
#define SILENT_NS 30000000000ull        /* an MQTT session without any packet is closed */
#define LATENCY_BUCKETS 20000           /* 1 us each; slower sends are counted in the last one */

/* Time each publish took, from sending until the recorder had accepted it. */
static uint32_t latency[LATENCY_BUCKETS];
static unsigned long long latency_count;
static uint64_t latency_max_ns;

static void measure(uint64_t ns)
{
    uint64_t us = ns / 1000u;
    latency[us < LATENCY_BUCKETS ? us : LATENCY_BUCKETS - 1]++;
    latency_count++;
    if (ns > latency_max_ns) latency_max_ns = ns;
}

static unsigned percentile(double p)
{
    unsigned long long seen = 0, want = (unsigned long long)(p * (double)latency_count);
    for (unsigned i = 0; i < LATENCY_BUCKETS; i++) {
        seen += latency[i];
        if (seen > want) return i + 1;      /* upper edge of the bucket */
    }
    return LATENCY_BUCKETS;
}

typedef struct state {
    const md_adapter_def_t *def;
    uint32_t device_id;
    int recorder, supervisor, service_id;
    int available, simulated, announced, announced_simulated;
    uint32_t stale_ms;
    uint64_t last_data_ns, last_beat_ns;
    unsigned long long published, dropped, rejected;
} state_t;

static volatile sig_atomic_t stop;
static void on_term(int s) { (void)s; stop = 1; }

static int publish(state_t *st, const md_msg_t *msg)
{
    if (st->recorder < 0) {
        st->recorder = md_bus_connect(MD_BUS_RECORDER);
        st->announced = 0;
    }
    if (st->recorder < 0) return -1;
    if (msg->type == MD_MSG_DATA && (!st->announced || st->announced_simulated != st->simulated)) {
        md_msg_t hello = { .type = MD_MSG_HELLO };
        hello.u.hello.device_id = st->device_id;
        hello.u.hello.simulated = (uint32_t)st->simulated;
        hello.u.hello.stale_ms = st->stale_ms;
        snprintf(hello.u.hello.name, sizeof hello.u.hello.name, "%s", st->def->name);
        if (md_bus_send(st->recorder, &hello) != 0) goto broken;
        st->announced = 1;
        st->announced_simulated = st->simulated;
    }
    uint64_t before = md_now_ns();
    if (md_bus_send(st->recorder, msg) != 0) goto broken;
    measure(md_now_ns() - before);
    return 0;
broken:
    md_bus_close(st->recorder);
    st->recorder = -1;
    return -1;
}

static void handle_line(state_t *st, const char *line)
{
    md_msg_t msg = { .type = MD_MSG_DATA };
    int n = st->def->parse(line, msg.u.m, &st->simulated);
    if (n < 0) {
        st->rejected++;
        return;
    }
    if (n == 0) return;
    uint64_t now = md_now_ns();
    for (int i = 0; i < n; i++) {
        msg.u.m[i].timestamp_ns = now;
        msg.u.m[i].device_id = st->device_id;
    }
    msg.count = (uint16_t)n;
    st->last_data_ns = now;
    if (!st->available) fprintf(stderr, "%s: stream available\n", st->def->name);
    st->available = 1;
    if (publish(st, &msg) == 0) st->published += (unsigned)n;
    else st->dropped += (unsigned)n;
}

/* No data for too long: say so, once, instead of leaving the last value looking current. */
static void check_stale(state_t *st, uint64_t stale_ns)
{
    uint64_t now = md_now_ns();
    if (!st->available || now - st->last_data_ns < stale_ns) return;
    md_msg_t msg = { .type = MD_MSG_DATA, .count = (uint16_t)st->def->nsignals };
    for (int i = 0; i < st->def->nsignals; i++) {
        msg.u.m[i].timestamp_ns = now;
        msg.u.m[i].device_id = st->device_id;
        msg.u.m[i].signal = st->def->signals[i];
        msg.u.m[i].quality = MD_QUALITY_UNAVAILABLE;
    }
    if (publish(st, &msg) != 0) return;   /* retry on the next pass */
    st->available = 0;
    fprintf(stderr, "%s: stream UNAVAILABLE (no data for %.0f ms)\n", st->def->name,
            (double)(now - st->last_data_ns) / 1e6);
}

static void heartbeat(state_t *st)
{
    uint64_t now = md_now_ns();
    if (now - st->last_beat_ns < 500000000ull) return;
    st->last_beat_ns = now;
    if (st->supervisor < 0) st->supervisor = md_bus_connect(MD_BUS_SUPERVISOR);
    if (st->supervisor >= 0 && md_bus_heartbeat(st->supervisor, st->service_id) != 0) {
        md_bus_close(st->supervisor);
        st->supervisor = -1;
    }
}

/* One MQTT connection. Slot 0 is the authenticated instrument, slot 1 is waiting to authenticate. */
typedef struct session {
    int fd;
    size_t used;
    uint64_t seen_ns;
    uint8_t buf[MD_MQTT_MAX];
} session_t;

static void drop(session_t *s)
{
    if (s->fd >= 0) close(s->fd);
    s->fd = -1;
    s->used = 0;
}

static void reply(const session_t *s, uint8_t type, int has_code, uint8_t code)
{
    uint8_t out[4] = { type, (uint8_t)(has_code ? 2 : 0), 0, code };
    (void)send(s->fd, out, has_code ? 4u : 2u, MSG_DONTWAIT);
}

/* A new connection only replaces the instrument after it has proved it knows the password. */
static void mqtt_read(state_t *st, session_t *links, int slot, const char *secret)
{
    session_t *s = &links[slot];
    ssize_t n = recv(s->fd, s->buf + s->used, sizeof s->buf - s->used, 0);
    if (n <= 0) {
        drop(s);
        return;
    }
    s->used += (size_t)n;
    s->seen_ns = md_now_ns();

    char topic[32];
    snprintf(topic, sizeof topic, "meddesk/%s", st->def->name);

    while (s->fd >= 0) {
        md_mqtt_packet_t p;
        md_mqtt_kind_t kind = md_mqtt_parse(s->buf, s->used, &p);
        if (kind == MD_MQTT_NEED_MORE) return;
        if (slot == 1) {
            int ok = kind == MD_MQTT_CONNECT &&
                     (md_mqtt_equals(p.user, p.user_len, st->def->name) &
                      md_mqtt_equals(p.password, p.password_len, secret));
            if (!ok) {
                st->rejected++;
                fprintf(stderr, "%s: MQTT login refused\n", st->def->name);
                if (kind == MD_MQTT_CONNECT) reply(s, 0x20, 1, 5);      /* not authorized */
                drop(s);
                return;
            }
            reply(s, 0x20, 1, 0);
            drop(&links[0]);
            links[0] = *s;
            s->fd = -1;
            s->used = 0;
            s = &links[0];
            slot = 0;
            st->announced = 0;
            fprintf(stderr, "%s: MQTT instrument connected\n", st->def->name);
        } else if (kind == MD_MQTT_PUBLISH && md_mqtt_equals(p.topic, p.topic_len, topic) &&
                   p.payload_len <= LINE_MAX_LEN) {
            char line[LINE_MAX_LEN + 1];
            memcpy(line, p.payload, p.payload_len);
            line[p.payload_len] = '\0';
            handle_line(st, line);
        } else if (kind == MD_MQTT_PING) {
            reply(s, 0xD0, 0, 0);
        } else {
            if (kind != MD_MQTT_BYE) st->rejected++;
            drop(s);
            return;
        }
        memmove(s->buf, s->buf + p.size, s->used - p.size);
        s->used -= p.size;
    }
}

/* Leaves secret empty, which refuses every login, unless the file holds a usable password. */
static void read_secret(const char *path, char *secret)
{
    secret[0] = '\0';
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return;
    if (fgets(secret, SECRET_MAX + 1, f)) secret[strcspn(secret, "\r\n")] = '\0';
    fclose(f);
    if (strlen(secret) < 16) secret[0] = '\0';
}

static int open_input(md_transport_t t, int port)
{
    int s = socket(AF_INET, t == MD_TRANSPORT_UDP ? SOCK_DGRAM : SOCK_STREAM, 0);
    if (s < 0) return -1;
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)port);
    if (bind(s, (struct sockaddr *)&a, sizeof a) != 0 || (t != MD_TRANSPORT_UDP && listen(s, 2) != 0)) {
        close(s);
        return -1;
    }
    return s;
}

int md_adapter_run(const md_adapter_def_t *def, int argc, char **argv)
{
    state_t st = { .def = def, .recorder = -1, .supervisor = -1, .service_id = -1 };
    int port = 0, stale_ms = 2000;
    in_addr_t allow = 0;
    const char *secret_file = NULL;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--port")) port = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--device-id")) st.device_id = (uint32_t)atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--stale-ms")) stale_ms = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--service-id")) st.service_id = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--secret-file")) secret_file = argv[i + 1];
        else if (!strcmp(argv[i], "--allow")) {
            if (inet_pton(AF_INET, argv[i + 1], &allow) != 1) {
                fprintf(stderr, "%s: bad --allow address\n", def->name);
                return 2;
            }
        }
    }
    if (port <= 0 || port > 65535 || st.device_id == 0 || stale_ms <= 0) {
        fprintf(stderr, "%s: --port, --device-id and --stale-ms are required\n", def->name);
        return 2;
    }
    st.stale_ms = (uint32_t)stale_ms;
    setvbuf(stderr, NULL, _IOLBF, 0);
    signal(SIGTERM, on_term);
    signal(SIGPIPE, SIG_IGN);

    int in = open_input(def->transport, port);
    if (in < 0) {
        fprintf(stderr, "%s: cannot listen on port %d: %s\n", def->name, port, strerror(errno));
        return 1;
    }
    fprintf(stderr, "%s: listening on %s port %d\n", def->name,
            def->transport == MD_TRANSPORT_UDP ? "UDP" : def->transport == MD_TRANSPORT_TCP ? "TCP" : "MQTT", port);

    int client = -1;
    static session_t links[2];
    links[0].fd = links[1].fd = -1;
    char secret[SECRET_MAX + 1] = "";
    if (def->transport == MD_TRANSPORT_MQTT) {
        read_secret(secret_file, secret);
        if (!secret[0]) fprintf(stderr, "%s: no usable --secret-file, every login will be refused\n", def->name);
    }
    char buf[LINE_MAX_LEN + 1];
    size_t used = 0;
    int overflow = 0;
    heartbeat(&st);                 /* report ready as soon as the input is open */
    while (!stop) {
        fd_set r;
        FD_ZERO(&r);
        FD_SET(in, &r);
        int top = in;
        if (client >= 0) {
            FD_SET(client, &r);
            if (client > top) top = client;
        }
        for (int i = 0; i < 2; i++) {
            if (links[i].fd < 0) continue;
            FD_SET(links[i].fd, &r);
            if (links[i].fd > top) top = links[i].fd;
        }
        struct timeval tv = { 0, 100000 };
        int ready = select(top + 1, &r, NULL, NULL, &tv);
        if (ready < 0 && errno != EINTR) break;

        if (ready > 0 && def->transport == MD_TRANSPORT_UDP && FD_ISSET(in, &r)) {
            struct sockaddr_in from;
            socklen_t fl = sizeof from;
            ssize_t n = recvfrom(in, buf, sizeof buf, 0, (struct sockaddr *)&from, &fl);
            if (n > 0 && (!allow || from.sin_addr.s_addr == allow)) {
                if (n > LINE_MAX_LEN) st.rejected++;
                else {
                    buf[n] = '\0';
                    buf[strcspn(buf, "\r\n")] = '\0';
                    handle_line(&st, buf);
                }
            }
        } else if (ready > 0 && def->transport == MD_TRANSPORT_TCP) {
            if (client >= 0 && FD_ISSET(client, &r)) {
                char chunk[512];
                ssize_t n = recv(client, chunk, sizeof chunk, 0);
                if (n <= 0) {
                    close(client);
                    client = -1;
                } else {
                    for (ssize_t i = 0; i < n; i++) {
                        if (chunk[i] == '\n') {
                            buf[used] = '\0';
                            if (overflow) st.rejected++;
                            else handle_line(&st, buf);
                            used = 0;
                            overflow = 0;
                        } else if (used < LINE_MAX_LEN) {
                            if (chunk[i] != '\r') buf[used++] = chunk[i];
                        } else {
                            overflow = 1;
                        }
                    }
                }
            }
            if (FD_ISSET(in, &r)) {
                struct sockaddr_in from;
                socklen_t fl = sizeof from;
                int c = accept(in, (struct sockaddr *)&from, &fl);
                if (c >= 0) {
                    if (allow && from.sin_addr.s_addr != allow) close(c);
                    else {
                        if (client >= 0) close(client);   /* newest connection wins: instrument reconnect */
                        client = c;
                        used = 0;
                        overflow = 0;
                        st.simulated = 0;
                        st.announced = 0;
                    }
                }
            }
        } else if (ready > 0 && def->transport == MD_TRANSPORT_MQTT) {
            for (int i = 0; i < 2; i++)
                if (links[i].fd >= 0 && FD_ISSET(links[i].fd, &r)) mqtt_read(&st, links, i, secret);
            if (FD_ISSET(in, &r)) {
                struct sockaddr_in from;
                socklen_t fl = sizeof from;
                int c = accept(in, (struct sockaddr *)&from, &fl);
                if (c >= 0) {
                    if (allow && from.sin_addr.s_addr != allow) close(c);
                    else {
                        drop(&links[1]);
                        links[1].fd = c;
                        links[1].seen_ns = md_now_ns();
                    }
                }
            }
        }
        uint64_t now = md_now_ns();
        if (links[0].fd >= 0 && now - links[0].seen_ns > SILENT_NS) drop(&links[0]);
        if (links[1].fd >= 0 && now - links[1].seen_ns > LOGIN_NS) drop(&links[1]);
        check_stale(&st, (uint64_t)stale_ms * 1000000ull);
        heartbeat(&st);
    }
    fprintf(stderr, "%s: stopped, published=%llu dropped=%llu rejected=%llu\n",
            def->name, st.published, st.dropped, st.rejected);
    if (latency_count)
        fprintf(stderr, "%s: publish_us n=%llu p50<=%u p99<=%u p999<=%u max=%.1f\n", def->name, latency_count,
                percentile(0.50), percentile(0.99), percentile(0.999), (double)latency_max_ns / 1e3);
    return 0;
}
