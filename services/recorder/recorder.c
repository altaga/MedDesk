/*
 * meddesk-recorder: receives measurements from the bus, keeps the latest state in memory for readers such
 * as the gateway and, while a recording is on, appends the measurements to a local file.
 * It runs at a low base priority; publishing adapters lend it theirs through native messages.
 * Disk work happens in a separate thread so a slow SD card never blocks a publisher.
 * Recording is started and stopped by command. A marker in shared memory (--state) says that it is on, so a
 * restart of this process carries on recording and a restart of the machine does not.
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
#include "catalog.h"
#include "hub.h"

#define RING 262144u            /* about 8 minutes of every stream if the disk cannot be written */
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
static pthread_cond_t wake;
static volatile sig_atomic_t stop;

static const char *dir = "data/recordings";
static const char *marker = "/dev/shmem/meddesk-recording";

/* Guarded by lock. */
static int capturing;                       /* measurements are being queued for a file */
static uint32_t pending;                    /* md_record_kind_t the writer thread has yet to carry out */
static char pending_id[MD_RECORDING_ID];
static catalog_t catalog;
static md_recording_t active;               /* the recording being written, id empty if none */

/* Main thread only: written at the start of every recording so that it can be read on its own. */
static md_rec_device_t known[MD_LIVE_DEVICES];
static unsigned nknown;

static void on_term(int s) { (void)s; stop = 1; }

static void push_locked(const item_t *it)
{
    if (!capturing) return;
    if (head - tail >= RING) dropped++;
    else ring[head++ % RING] = *it;
}

static void push(const item_t *it)
{
    pthread_mutex_lock(&lock);
    push_locked(it);
    pthread_mutex_unlock(&lock);
}

static item_t clock_item(void)
{
    struct timespec wall;
    item_t it = { .type = MD_REC_CLOCK };
    clock_gettime(CLOCK_REALTIME, &wall);
    it.u.c.monotonic_ns = md_now_ns();
    it.u.c.unix_ns = (uint64_t)wall.tv_sec * 1000000000ull + (uint64_t)wall.tv_nsec;
    return it;
}

/* Accepts a recording command; the writer thread carries it out. Returns 0 or an errno value. */
static int command(uint32_t kind, const char *id)
{
    int err = 0;
    item_t now = clock_item();
    pthread_mutex_lock(&lock);
    if (pending) {
        err = EBUSY;
    } else if (kind == MD_RECORD_START) {
        if (capturing) {
            err = EALREADY;
        } else {
            capturing = 1;
            push_locked(&now);
            for (unsigned i = 0; i < nknown; i++) {
                item_t it = { .type = MD_REC_DEVICE };
                it.u.d = known[i];
                push_locked(&it);
            }
        }
    } else if (kind == MD_RECORD_STOP) {
        if (!capturing) err = EALREADY;
        capturing = 0;
    } else if (kind == MD_RECORD_DELETE) {
        if (catalog_find(&catalog, id) < 0) err = ENOENT;     /* only listed files can be deleted */
        else if (!strcmp(id, active.id)) err = EBUSY;
    } else {
        err = EINVAL;
    }
    if (!err) {
        pending = kind;
        snprintf(pending_id, sizeof pending_id, "%s", id);
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return err;
}

static void remember(const md_rec_device_t *d)
{
    unsigned i = 0;
    while (i < nknown && known[i].device_id != d->device_id) i++;
    if (i == MD_LIVE_DEVICES) return;
    known[i] = *d;
    if (i == nknown) nknown++;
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

/* ---------------------------------------------------------------- writer thread: all disk work */

static void failed_write(void)
{
    /* Fail closed: do not pretend to record. The supervisor restarts us, not recording. */
    fprintf(stderr, "recorder: write failed: %s\n", strerror(errno));
    unlink(marker);
    _exit(1);
}

/* Keeps the length and size of the recording being written current. */
static void note_progress(int fd, uint64_t since_ns)
{
    struct stat st;
    uint64_t bytes = fstat(fd, &st) == 0 ? (uint64_t)st.st_size : 0;
    pthread_mutex_lock(&lock);
    active.bytes = bytes;
    active.seconds = (uint32_t)((md_now_ns() - since_ns) / 1000000000ull);
    catalog_put(&catalog, &active);
    pthread_mutex_unlock(&lock);
}

static int begin_file(void)
{
    static unsigned sequence;
    char name[MD_RECORDING_ID + 4], path[512];
    md_recording_t r;
    snprintf(name, sizeof name, "md-%lld-%d-%u.mdr", (long long)time(NULL), (int)getpid(), ++sequence);
    snprintf(path, sizeof path, "%s/%s", dir, name);
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0640);
    if (fd >= 0 && (catalog_parse(name, &r) != 0 || write(fd, MD_REC_MAGIC, 4) != 4)) {
        close(fd);
        unlink(path);
        fd = -1;
    }
    if (fd < 0) {
        fprintf(stderr, "recorder: cannot record to %s: %s\n", path, strerror(errno));
        pthread_mutex_lock(&lock);
        capturing = 0;
        tail = head;
        pthread_mutex_unlock(&lock);
        unlink(marker);
        return -1;
    }
    int flag = open(marker, O_WRONLY | O_CREAT, 0600);
    if (flag >= 0) close(flag);
    else fprintf(stderr, "recorder: cannot write %s: a restart would stop the recording\n", marker);
    pthread_mutex_lock(&lock);
    active = r;
    active.active = 1;
    catalog_put(&catalog, &active);
    pthread_mutex_unlock(&lock);
    fprintf(stderr, "recorder: recording to %s\n", path);
    return fd;
}

static void end_file(int *fd, uint64_t since_ns)
{
    if (*fd < 0) return;
    if (drain(*fd) != 0) failed_write();
    note_progress(*fd, since_ns);
    close(*fd);
    *fd = -1;
    pthread_mutex_lock(&lock);
    active.active = 0;
    catalog_put(&catalog, &active);
    memset(&active, 0, sizeof active);
    pthread_mutex_unlock(&lock);
}

static void delete_file(const char *id)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.mdr", dir, id);          /* id was found in the catalog */
    if (unlink(path) != 0 && errno != ENOENT) {
        fprintf(stderr, "recorder: cannot delete %s: %s\n", path, strerror(errno));
        return;
    }
    pthread_mutex_lock(&lock);
    catalog_remove(&catalog, catalog_find(&catalog, id));
    pthread_mutex_unlock(&lock);
    fprintf(stderr, "recorder: deleted %s\n", path);
}

static void *writer(void *arg)
{
    (void)arg;
    int fd = -1;
    uint64_t since_ns = 0;
    for (;;) {
        struct timespec until;
        char id[MD_RECORDING_ID];
        clock_gettime(CLOCK_MONOTONIC, &until);
        until.tv_sec += FLUSH_MS / 1000;
        pthread_mutex_lock(&lock);
        if (!pending && !stop) pthread_cond_timedwait(&wake, &lock, &until);
        uint32_t kind = pending;
        snprintf(id, sizeof id, "%s", pending_id);
        int stopping = stop;
        pthread_mutex_unlock(&lock);

        if (kind == MD_RECORD_START) {
            fd = begin_file();
            since_ns = md_now_ns();
        } else if (kind == MD_RECORD_STOP) {
            end_file(&fd, since_ns);
            unlink(marker);
            fprintf(stderr, "recorder: recording stopped\n");
        } else if (kind == MD_RECORD_DELETE) {
            delete_file(id);
        }
        if (fd >= 0) {
            if (drain(fd) != 0) failed_write();
            note_progress(fd, since_ns);
        }
        pthread_mutex_lock(&lock);
        if (kind) pending = 0;
        pthread_mutex_unlock(&lock);
        if (stopping) break;
    }
    end_file(&fd, since_ns);        /* the marker stays: whoever starts next carries on */
    return NULL;
}

int main(int argc, char **argv)
{
    int service_id = -1;
    uid_t reader = (uid_t)-1;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--dir")) dir = argv[i + 1];
        else if (!strcmp(argv[i], "--service-id")) service_id = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--reader-uid")) reader = (uid_t)atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--state")) marker = argv[i + 1];
    }
    setvbuf(stderr, NULL, _IOLBF, 0);
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);

    if (access(dir, W_OK) != 0) {
        fprintf(stderr, "recorder: cannot write in %s: %s\n", dir, strerror(errno));
        return 1;
    }
    catalog_scan(&catalog, dir);

    md_bus_server_t *bus = md_bus_listen(MD_BUS_RECORDER, MD_LISTEN_INHERIT);
    if (!bus) {
        fprintf(stderr, "recorder: cannot listen on the bus: %s\n", strerror(errno));
        return 1;
    }
    hub_init(md_now_ns());
    static md_live_reply_t reply;
    static md_recordings_reply_t list;
    pthread_condattr_t at;
    pthread_condattr_init(&at);
    pthread_condattr_setclock(&at, CLOCK_MONOTONIC);
    pthread_cond_init(&wake, &at);
    pthread_t th;
    if (pthread_create(&th, NULL, writer, NULL) != 0) return 1;
    int resume = access(marker, F_OK) == 0;
    if (resume) command(MD_RECORD_START, "");
    fprintf(stderr, "recorder: %u recordings in %s, %s\n", catalog.n, dir, resume ? "recording" : "not recording");

    int sup = md_bus_connect(MD_BUS_SUPERVISOR);
    if (sup >= 0) md_bus_heartbeat(sup, service_id);    /* report ready at once */
    uint64_t last_beat = md_now_ns();
    uint64_t last_clock = last_beat;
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
            remember(&it.u.d);
            push(&it);
            hub_hello(&ev.msg.u.hello);
        } else if (k == MD_EVT_MESSAGE && ev.msg.type == MD_MSG_STATE) {
            hub_state(&ev.msg.u.state, md_now_ns());     /* live only: not recorded */
        } else if (k == MD_EVT_MESSAGE) {
            for (unsigned i = 0; i < ev.msg.count; i++) take(&ev.msg.u.m[i]);
        } else if (k == MD_EVT_REQUEST) {
            /* Only the gateway's user may read or command; it authorises its own users. */
            if (ev.sender_uid != geteuid() && ev.sender_uid != reader) {
                md_bus_reject(&ev, EPERM);
            } else if (ev.msg.type == MD_MSG_LIVE) {
                hub_snapshot(&ev.msg.u.live, md_now_ns(), &reply);
                pthread_mutex_lock(&lock);
                reply.records_saved = saved;
                reply.records_dropped = dropped;
                reply.saved_ns = saved_ns;
                reply.recording = (uint32_t)capturing;
                reply.recordings_version = catalog.version;
                pthread_mutex_unlock(&lock);
                md_bus_reply(&ev, &reply, sizeof reply);
            } else if (ev.msg.type == MD_MSG_RECORDINGS) {
                pthread_mutex_lock(&lock);
                catalog_list(&catalog, &list);
                pthread_mutex_unlock(&lock);
                md_bus_reply(&ev, &list, sizeof list);
            } else if (ev.msg.type == MD_MSG_RECORD) {
                ev.msg.u.record.id[MD_RECORDING_ID - 1] = '\0';
                int err = command(ev.msg.u.record.kind, ev.msg.u.record.id);
                if (err) md_bus_reject(&ev, err);
                else md_bus_reply(&ev, NULL, 0);
            } else {
                md_bus_reject(&ev, ENOSYS);
            }
        }
        keep_priority(own.sched_priority);
        uint64_t now = md_now_ns();
        mark_silent(now);
        if (now - last_clock >= CLOCK_RECORD_NS) {
            item_t it = clock_item();
            push(&it);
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
    pthread_mutex_lock(&lock);
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(th, NULL);
    fprintf(stderr, "recorder: stopped, records=%llu dropped=%llu\n", written, dropped);
    return 0;
}
