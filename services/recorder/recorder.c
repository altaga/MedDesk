/*
 * meddesk-recorder: receives measurements from the bus, appends them to a local file and keeps the
 * latest state in memory for readers such as the gateway.
 * It runs at a low base priority; publishing adapters lend it theirs through native messages.
 * Disk writes happen in a separate thread so a slow SD card never blocks a publisher.
 * A stream that falls silent without its adapter saying so is marked unavailable here.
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
#include "hub.h"

#define RING 262144u            /* about 8 minutes of the three streams if the disk cannot be written */
#define CHUNK 4096u
#define FLUSH_MS 1000
#define CLOCK_RECORD_NS 60000000000ull
/* A live adapter marks its own silent stream at the limit; the recorder steps in only after this. */
#define MARK_GRACE_NS 500000000ull

typedef struct item {
    uint16_t type;
    union {
        md_rec_measurement_t m;
        md_rec_device_t d;
        md_rec_clock_t c;
    } u;
} item_t;

static item_t ring[RING];
static unsigned head, tail;
static unsigned long long dropped, written;
static unsigned long long saved;           /* made durable */
static uint64_t saved_ns;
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

static void push_clock(void)
{
    struct timespec wall;
    item_t it = { .type = MD_REC_CLOCK };
    clock_gettime(CLOCK_REALTIME, &wall);
    it.u.c.monotonic_ns = md_now_ns();
    it.u.c.unix_ns = (uint64_t)wall.tv_sec * 1000000000ull + (uint64_t)wall.tv_nsec;
    push(&it);
}

/* Queues a measurement for the file and updates the live state. */
static void take(const md_measurement_t *m)
{
    item_t it = { .type = MD_REC_MEASUREMENT };
    it.u.m.timestamp_ns = m->timestamp_ns;
    it.u.m.device_id = m->device_id;
    it.u.m.signal = (uint32_t)m->signal;
    it.u.m.value = m->value;
    it.u.m.quality = (uint32_t)m->quality;
    push(&it);
    hub_measurement(m);
}

/* Records "unavailable" for streams whose adapter can no longer do it. */
static void mark_silent(uint64_t now_ns)
{
    md_measurement_t gone[MD_LIVE_SIGNALS];
    unsigned n = hub_expire(now_ns, MARK_GRACE_NS, gone, MD_LIVE_SIGNALS);
    for (unsigned i = 0; i < n; i++) {
        take(&gone[i]);
        fprintf(stderr, "recorder: device %u signal %u marked unavailable: silent and not reported\n",
                gone[i].device_id, (unsigned)gone[i].signal);
    }
}

/* Writes everything queued, then makes it durable. Returns -1 if the data could not be saved. */
static int drain(int fd)
{
    static item_t batch[CHUNK];
    static unsigned char buf[CHUNK * (MD_REC_MAX_PAYLOAD + 8)];
    for (;;) {
        unsigned taken = 0;
        /* Only copy while holding the lock: the thread that receives messages waits for it. */
        pthread_mutex_lock(&lock);
        while (tail != head && taken < CHUNK) batch[taken++] = ring[tail++ % RING];
        written += taken;
        unsigned long long total = written;
        pthread_mutex_unlock(&lock);
        if (taken == 0) return 0;
        size_t n = 0;
        for (unsigned i = 0; i < taken; i++) {
            const item_t *it = &batch[i];
            uint16_t len = (uint16_t)(it->type == MD_REC_DEVICE ? sizeof it->u.d
                                      : it->type == MD_REC_CLOCK ? sizeof it->u.c : sizeof it->u.m);
            n += md_rec_encode(buf + n, it->type, &it->u, len);
        }
        for (size_t off = 0; off < n;) {
            ssize_t w = write(fd, buf + off, n - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                return -1;
            }
            off += (size_t)w;
        }
        if (fsync(fd) != 0) return -1;
        pthread_mutex_lock(&lock);
        saved = total;
        saved_ns = md_now_ns();
        pthread_mutex_unlock(&lock);
    }
}

/* A message from a lower-priority reader must not leave us below our own priority. */
static void keep_priority(int base)
{
    struct sched_param sp;
    int policy;
    if (pthread_getschedparam(pthread_self(), &policy, &sp) == 0 && sp.sched_priority < base) {
        sp.sched_priority = base;
        pthread_setschedparam(pthread_self(), policy, &sp);
    }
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
    uid_t reader = (uid_t)-1;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--dir")) dir = argv[i + 1];
        else if (!strcmp(argv[i], "--service-id")) service_id = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--reader-uid")) reader = (uid_t)atoi(argv[i + 1]);
    }
    setvbuf(stderr, NULL, _IOLBF, 0);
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

    md_bus_server_t *bus = md_bus_listen(MD_BUS_RECORDER, MD_LISTEN_INHERIT);
    if (!bus) {
        fprintf(stderr, "recorder: cannot listen on the bus: %s\n", strerror(errno));
        return 1;
    }
    hub_init(md_now_ns());
    static md_live_reply_t reply;
    pthread_t th;
    if (pthread_create(&th, NULL, writer, &fd) != 0) return 1;
    fprintf(stderr, "recorder: writing %s\n", path);

    int sup = md_bus_connect(MD_BUS_SUPERVISOR);
    if (sup >= 0) md_bus_heartbeat(sup, service_id);    /* report ready at once */
    uint64_t last_beat = md_now_ns();
    uint64_t last_clock = last_beat;
    push_clock();
    struct sched_param own;
    int policy;
    if (pthread_getschedparam(pthread_self(), &policy, &own) != 0) return 1;
    md_event_t ev;
    while (!stop) {
        md_event_kind_t k = md_bus_next(bus, &ev, 200);
        if (k == MD_EVT_MESSAGE && ev.msg.type == MD_MSG_HELLO) {
            item_t it = { .type = MD_REC_DEVICE };
            it.u.d.device_id = ev.msg.u.hello.device_id;
            it.u.d.simulated = ev.msg.u.hello.simulated;
            memcpy(it.u.d.name, ev.msg.u.hello.name, sizeof it.u.d.name);
            push(&it);
            hub_hello(&ev.msg.u.hello);
        } else if (k == MD_EVT_MESSAGE) {
            for (unsigned i = 0; i < ev.msg.count; i++) take(&ev.msg.u.m[i]);
        } else if (k == MD_EVT_REQUEST) {
            if (ev.msg.type != MD_MSG_LIVE) md_bus_reject(&ev, ENOSYS);
            else if (ev.sender_uid != geteuid() && ev.sender_uid != reader) md_bus_reject(&ev, EPERM);
            else {
                hub_snapshot(&ev.msg.u.live, md_now_ns(), &reply);
                pthread_mutex_lock(&lock);
                reply.records_saved = saved;
                reply.records_dropped = dropped;
                reply.saved_ns = saved_ns;
                pthread_mutex_unlock(&lock);
                md_bus_reply(&ev, &reply, sizeof reply);
            }
        }
        keep_priority(own.sched_priority);
        uint64_t now = md_now_ns();
        mark_silent(now);
        if (now - last_clock >= CLOCK_RECORD_NS) {
            push_clock();
            last_clock = now;
        }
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
