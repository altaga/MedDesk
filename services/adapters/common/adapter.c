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
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <termios.h>
#include <time.h>
#ifdef __QNX__
#include <devctl.h>
#include <sys/dcmd_chr.h>
#endif

#include "meddesk/adapter.h"
#include "meddesk/bus.h"
#include "meddesk/mqtt.h"

#define LINE_MAX_LEN 128
#define HEARD_NS 4000000000ull          /* no recognised line for this long: no device */
#define STATE_EVERY_NS 1000000000ull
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
    uint64_t heard_ns, state_ns;        /* last recognised line, last report of the condition */
    md_state_t reported;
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
    if (msg->type == MD_MSG_DATA) measure(md_now_ns() - before);
    return 0;
broken:
    md_bus_close(st->recorder);
    st->recorder = -1;
    return -1;
}

/* Returns what the parser returned: measurements published, 0 for a recognised line without data, -1. */
static int handle_line(state_t *st, const char *line)
{
    md_msg_t msg = { .type = MD_MSG_DATA };
    int n = st->def->parse(line, msg.u.m, &st->simulated);
    if (n < 0) {
        st->rejected++;
        return n;
    }
    uint64_t now = md_now_ns();
    if (line[0]) st->heard_ns = now;
    if (n == 0) return 0;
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
    return n;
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

/* Tells the recorder the condition of the instrument: at once when it changes, and once a second. */
static void report_state(state_t *st, int linked)
{
    uint64_t now = md_now_ns();
    int heard = linked && st->heard_ns && now - st->heard_ns < HEARD_NS;
    md_state_t state = heard ? st->def->state() : MD_STATE_NO_DEVICE;
    if (state == st->reported && now - st->state_ns < STATE_EVERY_NS) return;
    md_msg_t msg = { .type = MD_MSG_STATE };
    msg.u.state.device_id = st->device_id;
    msg.u.state.state = (uint32_t)state;
    snprintf(msg.u.state.name, sizeof msg.u.state.name, "%s", st->def->name);
    st->state_ns = now;
    if (publish(st, &msg) == 0) st->reported = state;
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

/* Serial line at 115200 8N1, raw: no echo, no line discipline, no signal characters. */
static int open_serial(const char *path)
{
    int fd = open(path, O_RDONLY | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return -1;
    struct termios t;
    if (tcgetattr(fd, &t) != 0) {
        close(fd);
        return -1;
    }
    t.c_iflag = 0;
    t.c_oflag = 0;
    t.c_lflag = 0;
    /* No HUPCL: closing the port must not toggle the modem lines either. */
    t.c_cflag = (t.c_cflag & ~(tcflag_t)(CSIZE | PARENB | CSTOPB | HUPCL)) | CS8 | CREAD | CLOCAL;
#ifdef __QNX__
    /*
     * No hardware flow control (devc-serusb enables it by default): these boards do not wire CTS, so
     * nothing written to them would leave, and RTS must stay under our control (see below).
     */
    t.c_cflag &= ~(tcflag_t)(IHFLOW | OHFLOW);
#endif
    if (cfsetispeed(&t, B115200) != 0 || cfsetospeed(&t, B115200) != 0 || tcsetattr(fd, TCSANOW, &t) != 0) {
        close(fd);
        return -1;
    }
#ifdef __QNX__
    /*
     * ESP32 boards with a USB-UART bridge wire RTS and DTR to the chip's EN and IO0 pins (auto-reset).
     * Measured on the Pi with devc-serusb (cp210x) and a TTGO LoRa32 V1: with both lines low the
     * ESP32 stays in reset and sends nothing; with both high it boots and streams. Raise both.
     */
    int lines = _CTL_DTR_CHG | _CTL_DTR | _CTL_RTS_CHG | _CTL_RTS;
    int rc = devctl(fd, DCMD_CHR_SERCTL, &lines, sizeof lines, NULL);
    if (rc != EOK) fprintf(stderr, "serial %s: cannot set DTR/RTS: %s\n", path, strerror(rc));
#endif
    tcflush(fd, TCIFLUSH);
    return fd;
}

/*
 * Serial link. With "--serial auto" the adapter does not care which /dev/serusbN its board got: it tries
 * the ports in turn and keeps the one whose lines its parser recognises. Identical USB bridges are
 * numbered in plug-in order, so a fixed path breaks as soon as the boards are plugged in another order.
 *
 * A port in use is marked with /tmp/meddesk-serial-<port>.lock holding the owner's pid and name, so two
 * adapters never read the same port once one has it (both would get half of the lines). A lock whose pid
 * is gone is stale and taken over.
 *
 * The port an adapter identified is remembered in /tmp/meddesk-serial-<adapter>.last and tried first the
 * next time, so a restarted adapter (or one whose USB driver was restarted) does not first probe its
 * neighbour's port: a wrong guess costs seconds before the port is given back. The hint is dropped as soon
 * as that port turns out not to be ours. After a USB driver restart the ports come back one by one, so the
 * adapter waits up to SERIAL_HINT_WAIT_NS for its remembered port before it probes the others; a remembered
 * port that sends no byte at all within SERIAL_HINT_QUIET_NS is opened again at once (the ECG board was
 * seen silent after an open until the next one).
 *
 * A firmware update (scripts/ota/ota_push.py) borrows the port: it writes its pid to
 * /tmp/meddesk-serial-<port>.update, and the adapter lets go until that process ends or the file is older
 * than SERIAL_UPDATE_MAX_S. The stream goes unavailable meanwhile.
 */
#define SERIAL_SCAN_MAX 8
#define SERIAL_RETRY_NS 250000000ull         /* how often an adapter without a port looks for one */
/* After letting a port go, stay away longer than that, or the adapter it belongs to never finds it free. */
#define SERIAL_YIELD_NS 2500000000ull
#define SERIAL_CLAIM_LINES 3                /* recognised lines needed to keep a port */
#define SERIAL_PROBE_NS 5000000000ull       /* give up on a port that shows none in this time */
#define SERIAL_PROBE_REJECTS 20             /* ... or that sends this many foreign lines first */
#define SERIAL_LOST_REJECTS 300             /* a kept port that only sends foreign lines: board swapped */
#define SERIAL_UPDATE_MAX_S 300             /* longest a firmware update may hold a port */
#define SERIAL_SILENT_NS 10000000000ull     /* a kept port without a byte: reopen it */
#define SERIAL_HINT_WAIT_NS 2000000000ull   /* how long to wait for the remembered port to appear */
#define SERIAL_HINT_QUIET_NS 1500000000ull  /* the remembered port without a byte since open: reopen */

typedef struct serial_link {
    const char *spec;           /* a device path, or "auto" */
    int fd, claimed, next;
    char path[64], lock[96];
    char hint[64];              /* the port this adapter identified last time, "" if none */
    uint64_t opened_ns, retry_ns, data_ns;
    uint64_t looking_ns;        /* when the adapter started looking for a port */
    int got_bytes;              /* the open port sent at least one byte */
    unsigned recognised, rejects;
} serial_link_t;

/* Is a firmware update using the port this lock belongs to? */
static int update_requested(const char *lock)
{
    char request[96];
    snprintf(request, sizeof request, "%.*s.update", (int)(strlen(lock) - strlen(".lock")), lock);
    FILE *f = fopen(request, "r");
    if (!f) return 0;
    int owner = 0;
    struct stat info;
    int recent = fstat(fileno(f), &info) == 0 && time(NULL) - info.st_mtime < SERIAL_UPDATE_MAX_S;
    if (fscanf(f, "%d", &owner) != 1) owner = 0;
    fclose(f);
    return recent && owner > 0 && (kill(owner, 0) == 0 || errno == EPERM);
}

static int lock_port(const char *lock, const char *name)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        int fd = open(lock, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd >= 0) {
            char owner[48];
            int len = snprintf(owner, sizeof owner, "%d %s\n", (int)getpid(), name);
            if (write(fd, owner, (size_t)len) != len) { close(fd); unlink(lock); return -1; }
            close(fd);
            return 0;
        }
        if (errno != EEXIST) return -1;
        FILE *f = fopen(lock, "r");
        int owner = 0;
        if (f) {
            if (fscanf(f, "%d", &owner) != 1) owner = 0;
            fclose(f);
        }
        if (owner > 0 && owner != (int)getpid() && (kill(owner, 0) == 0 || errno == EPERM)) return -1;
        unlink(lock);                       /* stale: its owner is gone */
    }
    return -1;
}

static void hint_file(const state_t *st, char *out, size_t size)
{
    snprintf(out, size, "/tmp/meddesk-serial-%s.last", st->def->name);
}

static void hint_load(const state_t *st, serial_link_t *s)
{
    char file[96];
    hint_file(st, file, sizeof file);
    s->hint[0] = '\0';
    FILE *f = fopen(file, "r");
    if (!f) return;
    if (!fgets(s->hint, sizeof s->hint, f)) s->hint[0] = '\0';
    fclose(f);
    s->hint[strcspn(s->hint, "\n")] = '\0';
    if (strncmp(s->hint, "/dev/serusb", 11) != 0) s->hint[0] = '\0';   /* only a port we would scan */
}

static void hint_save(const state_t *st, serial_link_t *s)
{
    char file[96], tmp[104];
    hint_file(st, file, sizeof file);
    snprintf(tmp, sizeof tmp, "%s.new", file);
    snprintf(s->hint, sizeof s->hint, "%s", s->path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    int ok = fprintf(f, "%s\n", s->hint) > 0;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, file) != 0) unlink(tmp);
}

static void hint_drop(const state_t *st, serial_link_t *s)
{
    char file[96];
    if (!s->hint[0]) return;
    hint_file(st, file, sizeof file);
    unlink(file);
    s->hint[0] = '\0';
}

static void serial_release(state_t *st, serial_link_t *s, const char *why)
{
    if (s->fd < 0) return;
    close(s->fd);
    s->fd = -1;
    unlink(s->lock);
    fprintf(stderr, "%s: serial %s released (%s)\n", st->def->name, s->path, why);
    s->claimed = 0;
    st->heard_ns = 0;
    s->retry_ns = md_now_ns() + SERIAL_YIELD_NS;
    s->looking_ns = s->retry_ns;
}

/* Opens the fixed port, or the next free candidate in auto mode. */
static void serial_try_open(state_t *st, serial_link_t *s, uint64_t now)
{
    int autoscan = !strcmp(s->spec, "auto");
    /* In auto mode the remembered port goes first, then the ports in turn. */
    int hinted = autoscan && s->hint[0];
    /* Ports come back one by one: give ours a moment before taking another adapter's by mistake. */
    if (hinted && access(s->hint, F_OK) != 0 && now - s->looking_ns < SERIAL_HINT_WAIT_NS) return;
    for (int tries = 0; tries < (autoscan ? SERIAL_SCAN_MAX + hinted : 1); tries++) {
        if (hinted && tries == 0) {
            snprintf(s->path, sizeof s->path, "%s", s->hint);
        } else if (autoscan) {
            snprintf(s->path, sizeof s->path, "/dev/serusb%d", s->next + 1);
            s->next = (s->next + 1) % SERIAL_SCAN_MAX;
        } else {
            snprintf(s->path, sizeof s->path, "%s", s->spec);
        }
        if (access(s->path, F_OK) != 0) continue;
        const char *base = strrchr(s->path, '/');
        snprintf(s->lock, sizeof s->lock, "/tmp/meddesk-serial-%s.lock", base ? base + 1 : s->path);
        if (update_requested(s->lock)) continue;
        if (lock_port(s->lock, st->def->name) != 0) continue;     /* another adapter has it */
        s->fd = open_serial(s->path);
        if (s->fd < 0) {
            unlink(s->lock);
            continue;
        }
        s->opened_ns = s->data_ns = now;
        s->got_bytes = 0;
        s->recognised = s->rejects = 0;
        s->claimed = !autoscan;                   /* a fixed path is ours by configuration */
        fprintf(stderr, "%s: %s serial %s at 115200\n", st->def->name, autoscan ? "probing" : "reading", s->path);
        return;
    }
}

/* Feeds one line and decides, in auto mode, whether the port is ours. */
static void serial_line(state_t *st, serial_link_t *s, const char *line)
{
    int n = handle_line(st, line);
    if (n >= 0 && line[0]) {
        s->recognised++;
        s->rejects = 0;
        if (!s->claimed && s->recognised >= SERIAL_CLAIM_LINES) {
            s->claimed = 1;
            fprintf(stderr, "%s: serial %s identified as %s\n", st->def->name, s->path, st->def->name);
            if (strcmp(s->hint, s->path) != 0) hint_save(st, s);
        }
    } else if (n < 0) {
        s->rejects++;
        if (!s->claimed && s->recognised == 0 && s->rejects >= SERIAL_PROBE_REJECTS) {
            if (!strcmp(s->hint, s->path)) hint_drop(st, s);
            serial_release(st, s, "another instrument");
        } else if (s->claimed && strcmp(s->spec, "auto") == 0 && s->rejects >= SERIAL_LOST_REJECTS) {
            hint_drop(st, s);
            serial_release(st, s, "only foreign lines: board swapped?");
        }
    }
}

int md_adapter_run(const md_adapter_def_t *def, int argc, char **argv)
{
    state_t st = { .def = def, .recorder = -1, .supervisor = -1, .service_id = -1 };
    int port = 0, stale_ms = 2000;
    in_addr_t allow = 0;
    const char *secret_file = NULL;
    const char *serial_path = NULL;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--port")) port = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--serial")) serial_path = argv[i + 1];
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
    int serial = def->transport == MD_TRANSPORT_SERIAL;
    if (st.device_id == 0 || stale_ms <= 0 || (serial ? !serial_path : (port <= 0 || port > 65535))) {
        fprintf(stderr, "%s: --device-id and --stale-ms are required, plus --serial (serial) or --port (network)\n",
                def->name);
        return 2;
    }
    st.stale_ms = (uint32_t)stale_ms;
    setvbuf(stderr, NULL, _IOLBF, 0);
    signal(SIGTERM, on_term);
    signal(SIGPIPE, SIG_IGN);

    int in = -1;
    serial_link_t sl = { .spec = serial_path, .fd = -1 };
    if (serial) {
        uint64_t start = md_now_ns();
        sl.retry_ns = start + SERIAL_RETRY_NS;
        sl.looking_ns = start;
        if (!strcmp(serial_path, "auto")) hint_load(&st, &sl);
        serial_try_open(&st, &sl, start);
        if (sl.fd < 0)      /* not plugged in yet: keep running, the loop retries */
            fprintf(stderr, "%s: no serial port for %s yet; retrying\n", def->name, serial_path);
    } else {
        in = open_input(def->transport, port);
        if (in < 0) {
            fprintf(stderr, "%s: cannot listen on port %d: %s\n", def->name, port, strerror(errno));
            return 1;
        }
        fprintf(stderr, "%s: listening on %s port %d\n", def->name,
                def->transport == MD_TRANSPORT_UDP ? "UDP" : def->transport == MD_TRANSPORT_TCP ? "TCP" : "MQTT", port);
    }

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
        int top = -1;
        if (in >= 0) {
            FD_SET(in, &r);
            top = in;
        }
        if (sl.fd >= 0) {
            FD_SET(sl.fd, &r);
            if (sl.fd > top) top = sl.fd;
        }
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

        if (ready > 0 && serial && sl.fd >= 0 && FD_ISSET(sl.fd, &r)) {
            /* Serial lines: the device sends one line per record. Read in bulk, split on '\n'. */
            char chunk[512];
            ssize_t n = read(sl.fd, chunk, sizeof chunk);
            if (n > 0) {
                sl.data_ns = md_now_ns();
                sl.got_bytes = 1;
            }
            if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
                serial_release(&st, &sl, "device gone");
                used = 0;
                overflow = 0;
            }
            for (ssize_t i = 0; n > 0 && i < n && sl.fd >= 0; i++) {
                if (chunk[i] == '\n') {
                    buf[used] = '\0';
                    if (overflow) st.rejected++;
                    else serial_line(&st, &sl, buf);
                    used = 0;
                    overflow = 0;
                } else if (used < LINE_MAX_LEN) {
                    if (chunk[i] != '\r') buf[used++] = chunk[i];
                } else {
                    overflow = 1;
                }
            }
        } else if (ready > 0 && def->transport == MD_TRANSPORT_UDP && FD_ISSET(in, &r)) {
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
        if (serial && sl.fd >= 0 && update_requested(sl.lock)) serial_release(&st, &sl, "firmware update");
        /* In auto mode, a port that showed nothing of ours in time goes back to the pool. */
        /* Our remembered port, opened but mute: open it again now rather than after the probe time. */
        if (serial && sl.fd >= 0 && !sl.claimed && !sl.got_bytes && !strcmp(sl.hint, sl.path)
            && now - sl.opened_ns > SERIAL_HINT_QUIET_NS) {
            serial_release(&st, &sl, "remembered port silent: reopening");
            sl.retry_ns = sl.looking_ns = now;
        }
        if (serial && sl.fd >= 0 && !sl.claimed && now - sl.opened_ns > SERIAL_PROBE_NS) {
            if (!strcmp(sl.hint, sl.path)) hint_drop(&st, &sl);
            serial_release(&st, &sl, "nothing recognised");
        }
        /*
         * Seen on the Pi: the ECG port went silent right after start while its board was fine, until it was
         * opened again. Reopening also raises DTR/RTS, which brings back a board held in reset.
         */
        if (serial && sl.fd >= 0 && sl.claimed && now > sl.data_ns && now - sl.data_ns > SERIAL_SILENT_NS)
            serial_release(&st, &sl, "silent: reopening");
        if (serial && sl.fd < 0) {
            used = 0;
            overflow = 0;
        }
        /* No port (unplugged, reset, or none of ours yet): try again every SERIAL_RETRY_NS. retry_ns is when. */
        if (serial && sl.fd < 0 && now >= sl.retry_ns) {
            sl.retry_ns = now + SERIAL_RETRY_NS;
            serial_try_open(&st, &sl, now);
        }
        if (links[0].fd >= 0 && now - links[0].seen_ns > SILENT_NS) drop(&links[0]);
        if (links[1].fd >= 0 && now - links[1].seen_ns > LOGIN_NS) drop(&links[1]);
        check_stale(&st, (uint64_t)stale_ms * 1000000ull);
        report_state(&st, serial ? sl.fd >= 0 && sl.claimed
                          : def->transport == MD_TRANSPORT_MQTT ? links[0].fd >= 0 : 1);
        heartbeat(&st);
    }
    if (serial) serial_release(&st, &sl, "stopping");
    fprintf(stderr, "%s: stopped, published=%llu dropped=%llu rejected=%llu\n",
            def->name, st.published, st.dropped, st.rejected);
    if (latency_count)
        fprintf(stderr, "%s: publish_us n=%llu p50<=%u p99<=%u p999<=%u max=%.1f\n", def->name, latency_count,
                percentile(0.50), percentile(0.99), percentile(0.999), (double)latency_max_ns / 1e3);
    return 0;
}
