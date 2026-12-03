/*
 * meddesk-recorder: receives measurements from the bus and appends them to a local file.
 * It runs at a low base priority; publishing adapters lend it theirs through native messages.
 * Disk writes happen in a separate thread so a slow SD card never blocks a publisher.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#include "meddesk/bus.h"
#include "meddesk/record.h"

#define RING 32768u
#define FLUSH_MS 1000

typedef struct item {
    uint16_t type;
    union {
        md_rec_measurement_t m;
        md_rec_device_t d;
    } u;
} item_t;

static item_t ring[RING];
static unsigned head, tail;
static unsigned long long dropped, written;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t stop;

static void on_term(int s) { (void)s; stop = 1; }

static void push(const item_t *it)
{
    pthread_mutex_lock(&lock);
    if (head - tail >= RING) dropped++;
    else ring[head++ % RING] = *it;
    pthread_mutex_unlock(&lock);
}

/* Writes everything queued, then makes it durable. Returns -1 if the data could not be saved. */
static int drain(int fd)
{
    static unsigned char buf[RING * (MD_REC_MAX_PAYLOAD + 8)];
    size_t n = 0;
    pthread_mutex_lock(&lock);
    while (tail != head) {
        item_t *it = &ring[tail++ % RING];
        uint16_t len = (uint16_t)(it->type == MD_REC_DEVICE ? sizeof it->u.d : sizeof it->u.m);
        n += md_rec_encode(buf + n, it->type, &it->u, len);
        written++;
    }
    pthread_mutex_unlock(&lock);
    if (n == 0) return 0;
    for (size_t off = 0; off < n;) {
        ssize_t w = write(fd, buf + off, n - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        off += (size_t)w;
    }
    return fsync(fd);
}

static void *writer(void *arg)
{
    int fd = *(int *)arg;
    struct timespec pause = { FLUSH_MS / 1000, (FLUSH_MS % 1000) * 1000000L };
    while (!stop) {
        nanosleep(&pause, NULL);
        if (drain(fd) != 0) {
            /* Fail closed: do not pretend to record. The supervisor restarts us. */
            fprintf(stderr, "recorder: write failed: %s\n", strerror(errno));
            _exit(1);
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    const char *dir = "data/recordings";
    int service_id = -1;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--dir")) dir = argv[i + 1];
        else if (!strcmp(argv[i], "--service-id")) service_id = atoi(argv[i + 1]);
    }
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);

    char path[512];
    snprintf(path, sizeof path, "%s/md-%lld-%d.mdr", dir, (long long)time(NULL), (int)getpid());
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0640);
    if (fd < 0) {
        fprintf(stderr, "recorder: cannot create %s: %s\n", path, strerror(errno));
        return 1;
    }
    if (write(fd, MD_REC_MAGIC, 4) != 4) return 1;

    md_bus_server_t *bus = md_bus_listen(MD_BUS_RECORDER);
    if (!bus) {
        fprintf(stderr, "recorder: cannot listen on the bus: %s\n", strerror(errno));
        return 1;
    }
    pthread_t th;
    if (pthread_create(&th, NULL, writer, &fd) != 0) return 1;
    fprintf(stderr, "recorder: writing %s\n", path);

    int sup = md_bus_connect(MD_BUS_SUPERVISOR);
    if (sup >= 0) md_bus_heartbeat(sup, service_id);    /* report ready at once */
    uint64_t last_beat = md_now_ns();
    md_event_t ev;
    while (!stop) {
        md_event_kind_t k = md_bus_next(bus, &ev, 200);
        if (k == MD_EVT_MESSAGE && ev.msg.type == MD_MSG_HELLO) {
            item_t it = { .type = MD_REC_DEVICE };
            it.u.d.device_id = ev.msg.u.hello.device_id;
            it.u.d.simulated = ev.msg.u.hello.simulated;
            memcpy(it.u.d.name, ev.msg.u.hello.name, sizeof it.u.d.name);
            push(&it);
        } else if (k == MD_EVT_MESSAGE) {
            for (unsigned i = 0; i < ev.msg.count; i++) {
                const md_measurement_t *m = &ev.msg.u.m[i];
                item_t it = { .type = MD_REC_MEASUREMENT };
                it.u.m.timestamp_ns = m->timestamp_ns;
                it.u.m.device_id = m->device_id;
                it.u.m.signal = (uint32_t)m->signal;
                it.u.m.value = m->value;
                it.u.m.quality = (uint32_t)m->quality;
                push(&it);
            }
        }
        uint64_t now = md_now_ns();
        if (now - last_beat >= 500000000ull) {
            if (sup < 0) sup = md_bus_connect(MD_BUS_SUPERVISOR);
            if (sup >= 0 && md_bus_heartbeat(sup, service_id) != 0) {
                md_bus_close(sup);
                sup = -1;
            }
            last_beat = now;
        }
    }
    pthread_join(th, NULL);
    int rc = drain(fd);
    close(fd);
    fprintf(stderr, "recorder: stopped, records=%llu dropped=%llu\n", written, dropped);
    return rc == 0 ? 0 : 1;
}
