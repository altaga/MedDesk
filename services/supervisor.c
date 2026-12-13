/*
 * meddesk-supervisor: starts the services listed in a configuration file, restarts any that exit
 * (reported by the kernel through waitpid) and kills any that stop sending heartbeats.
 * It answers status requests. With --fault-injection it also accepts, from the gateway it started,
 * commands that really kill or freeze a service, load the CPU or restart the network stack, to
 * demonstrate recovery.
 * Configuration line: <name> <priority> <executable> [args...]
 * An executable given by absolute path is a system driver (for example /system/bin/devc-serusb): it must be
 * owned by root and writable by nobody else, gets no --service-id and sends no heartbeats; it is restarted
 * when it exits.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include "meddesk/bus.h"

#define MAX_SERVICES 8
#define MAX_ARGS 24
#define HANG_NS 2000000000ull
#define START_GRACE_NS 3000000000ull
#define LOOP_WINDOW_NS 10000000000ull
#define LOOP_LIMIT 5
#define STALL_NS 1000000000ull         /* a longer gap between passes means we were not running */
#define OWN_PRIORITY 40
#define LOAD_PRIORITY 10            /* below every service in the example configuration */
#define LOAD_MAX_SECONDS 60
#define READER_SERVICE "gateway"
#define NETWORK_PRIORITY 60         /* the restart script must run whatever load is active */

typedef struct service {
    char line[512];
    char name[32];
    int priority;
    char path[512];
    char *argv[MAX_ARGS + 3];
    char id_str[8];
    pid_t pid;
    uint64_t started_ns, beat_ns, window_ns, died_ns;
    int restarts_in_window, awaiting_beat, driver;
    unsigned restarts;
    double recovery_ms;
} service_t;

extern char **environ;
static service_t svc[MAX_SERVICES];
static int nsvc;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t stop;
static int fault_injection;
static char load_path[512];
static pid_t load_pid = -1;
static uint64_t load_until_ns;
static char net_path[512];
static pid_t net_pid = -1;

static void on_term(int s) { (void)s; stop = 1; }

/*
 * Log lines are queued and written by their own thread: a busy disk or file system must never delay
 * supervision. The services write their own messages into a pipe that ends in the same queue, so that
 * no service ever waits for the file system to print a line either. When the queue is full, lines are
 * dropped rather than anyone being made to wait.
 */
#define LOG_LINES 512
static char log_line[LOG_LINES][200];
static unsigned log_head, log_tail;
static int log_closed;
static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t log_ready = PTHREAD_COND_INITIALIZER;
static int child_log[2] = { -1, -1 };           /* services write [1], the supervisor reads [0] */
static volatile sig_atomic_t children_gone;
static int log_fd = STDERR_FILENO;             /* private copy: services must not inherit it */

static void *logger(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&log_lock);
    for (;;) {
        while (log_tail == log_head && !log_closed) pthread_cond_wait(&log_ready, &log_lock);
        if (log_tail == log_head) break;
        char line[200];
        memcpy(line, log_line[log_tail++ % LOG_LINES], sizeof line);
        pthread_mutex_unlock(&log_lock);
        (void)!write(log_fd, line, strlen(line));
        pthread_mutex_lock(&log_lock);
    }
    pthread_mutex_unlock(&log_lock);
    return NULL;
}

/*
 * The newest lines of what the supervisor did, kept in memory for the dashboard. Taken after `lock` when
 * both are needed.
 */
static md_status_log_t recent[MD_STATUS_LOG];
static uint32_t recent_seq;
static pthread_mutex_t recent_lock = PTHREAD_MUTEX_INITIALIZER;

#define REPEAT_LINES 8
#define REPEAT_NS 3000000000ull     /* a failing service is retried every second */

static void remember(uint64_t t, const char *text)
{
    pthread_mutex_lock(&recent_lock);
    /*
     * A service that keeps failing (say, the gateway while the network is down) would repeat the same
     * three lines every second and push out what matters. A line equal to a recent one is left out and
     * the recent one takes its time; the file log keeps every line.
     */
    for (uint32_t back = 1; back <= REPEAT_LINES && back <= recent_seq && back <= MD_STATUS_LOG; back++) {
        md_status_log_t *old = &recent[(recent_seq - back) % MD_STATUS_LOG];
        if (t - old->t_ns < REPEAT_NS && !strncmp(old->text, text, sizeof old->text - 1)) {
            old->t_ns = t;              /* the line now shows its latest occurrence */
            pthread_mutex_unlock(&recent_lock);
            return;
        }
    }
    md_status_log_t *l = &recent[recent_seq % MD_STATUS_LOG];
    l->t_ns = t;
    l->seq = ++recent_seq;
    snprintf(l->text, sizeof l->text, "%s", text);
    l->text[strcspn(l->text, "\n")] = '\0';
    pthread_mutex_unlock(&recent_lock);
}

static void enqueue(const char *text)
{
    pthread_mutex_lock(&log_lock);
    if (log_head - log_tail < LOG_LINES) {
        snprintf(log_line[log_head++ % LOG_LINES], sizeof log_line[0], "%s", text);
        pthread_cond_signal(&log_ready);
    }
    pthread_mutex_unlock(&log_lock);
}

static void say(const char *name, const char *what, double ms)
{
    uint64_t t = md_now_ns();
    char buf[200];
    int n = ms < 0
        ? snprintf(buf, sizeof buf, "%llu.%06llu supervisor %s %s\n", (unsigned long long)(t / 1000000000ull),
                   (unsigned long long)(t % 1000000000ull / 1000), name, what)
        : snprintf(buf, sizeof buf, "%llu.%06llu supervisor %s %s %.3f ms\n", (unsigned long long)(t / 1000000000ull),
                   (unsigned long long)(t % 1000000000ull / 1000), name, what, ms);
    if (n > 0) enqueue(buf);
    char shown[MD_STATUS_LOG_TEXT];
    if (ms < 0) snprintf(shown, sizeof shown, "%s %s", name, what);
    else snprintf(shown, sizeof shown, "%s %s %.3f ms", name, what, ms);
    remember(t, shown);
}

/* Passes on what the services print, one whole line at a time. */
static void *forwarder(void *arg)
{
    (void)arg;
    char line[sizeof log_line[0]], chunk[512];
    size_t len = 0;
    for (;;) {
        struct pollfd p = { .fd = child_log[0], .events = POLLIN };
        int ready = poll(&p, 1, 100);
        if (ready == 0 && children_gone) break;
        if (ready <= 0) continue;
        ssize_t r = read(child_log[0], chunk, sizeof chunk);
        if (r == 0) break;
        for (ssize_t i = 0; i < r; i++) {
            if (len < sizeof line - 2) line[len++] = chunk[i];      /* long lines are cut */
            if (chunk[i] != '\n') continue;
            if (line[len - 1] != '\n') line[len++] = '\n';
            line[len] = '\0';
            enqueue(line);
            /* The network restart script reports its steps on its output. */
            if (!strncmp(line, "network: ", 9)) remember(md_now_ns(), line);
            len = 0;
        }
    }
    return NULL;
}

/* Services inherit the log pipe as their output, and nothing that lives on a disk. */
static int spawn_at(pid_t *pid, const char *path, int priority, char *const argv[])
{
    posix_spawnattr_t at;
    struct sched_param sp = { .sched_priority = priority };
    posix_spawnattr_init(&at);
    posix_spawnattr_setschedpolicy(&at, SCHED_RR);
    posix_spawnattr_setschedparam(&at, &sp);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSCHEDULER);
    int rc = posix_spawn(pid, path, NULL, &at, argv, environ);
    posix_spawnattr_destroy(&at);
    return rc;
}

/* Moves our own log file out of the way and puts the pipe in its place. */
static int open_child_log(void)
{
    int own = dup(STDERR_FILENO);
    if (own < 0 || fcntl(own, F_SETFD, FD_CLOEXEC) != 0) return -1;
    if (pipe(child_log) != 0 || fcntl(child_log[0], F_SETFD, FD_CLOEXEC) != 0
        || fcntl(child_log[1], F_SETFD, FD_CLOEXEC) != 0) return -1;
    log_fd = own;
    if (dup2(child_log[1], STDOUT_FILENO) < 0 || dup2(child_log[1], STDERR_FILENO) < 0) return -1;
    return 0;
}

static void start_service(service_t *s)
{
    pid_t pid;
    int rc = spawn_at(&pid, s->path, s->priority, s->argv);
    if (rc != 0) {
        s->pid = -1;
        say(s->name, strerror(rc), -1);
        return;
    }
    s->pid = pid;
    s->started_ns = s->beat_ns = md_now_ns();
    s->awaiting_beat = 1;
    char what[64];
    snprintf(what, sizeof what, "started (posix_spawn, priority %d)", s->priority);
    say(s->name, what, -1);
    if (s->driver) {
        /* A driver has no heartbeat: running is all the supervisor can know. */
        s->awaiting_beat = 0;
        if (s->died_ns) {
            s->recovery_ms = (double)(s->started_ns - s->died_ns) / 1e6;
            say(s->name, "driver running again after", s->recovery_ms);
        }
    }
}

static void *reaper(void *arg)
{
    (void)arg;
    while (!stop) {
        int status;
        pid_t p = waitpid(-1, &status, 0);
        if (p < 0) {
            if (errno == ECHILD) usleep(50000);
            continue;
        }
        uint64_t now = md_now_ns();
        pthread_mutex_lock(&lock);
        if (p == net_pid) {
            net_pid = -1;
            say("network", "restart script returned", -1);
        }
        if (p == load_pid) {
            load_pid = -1;
            load_until_ns = 0;
            say("load", "finished", -1);
        }
        for (int i = 0; i < nsvc && !stop; i++) {
            service_t *s = &svc[i];
            if (s->pid != p) continue;
            s->restarts++;
            say(s->name, "exited (the kernel reported it through waitpid)", -1);
            s->pid = -1;
            s->died_ns = now;
            if (now - s->window_ns > LOOP_WINDOW_NS) {
                s->window_ns = now;
                s->restarts_in_window = 0;
            }
            /* A service that keeps dying is retried by the main loop at a slower pace. */
            if (++s->restarts_in_window <= LOOP_LIMIT) start_service(s);
            else say(s->name, "is crash looping, delaying restart", -1);
        }
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

static int load_config(const char *file, const char *bindir)
{
    FILE *f = fopen(file, "r");
    if (!f) return -1;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#' || line[strspn(line, " \t")] == '\0') continue;
        if (nsvc == MAX_SERVICES) goto bad;
        service_t *s = &svc[nsvc];
        snprintf(s->line, sizeof s->line, "%s", line);
        char *save = NULL;
        char *name = strtok_r(s->line, " \t", &save);
        char *prio = strtok_r(NULL, " \t", &save);
        char *exe = strtok_r(NULL, " \t", &save);
        if (!name || !prio || !exe) goto bad;
        snprintf(s->name, sizeof s->name, "%s", name);
        s->priority = atoi(prio);
        if (s->priority < 1 || s->priority > 63) goto bad;
        if (exe[0] == '/') {
            /* Root runs it: whoever can edit the configuration must not be able to point it elsewhere. */
            struct stat st;
            if (stat(exe, &st) != 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 || (st.st_mode & 022)) goto bad;
            s->driver = 1;
            snprintf(s->path, sizeof s->path, "%s", exe);
        } else if (strchr(exe, '/')) {
            goto bad;
        } else {
            snprintf(s->path, sizeof s->path, "%s/%s", bindir, exe);
        }
        int argc = 0;
        s->argv[argc++] = s->path;
        for (char *a; (a = strtok_r(NULL, " \t", &save)) != NULL;) {
            if (argc >= MAX_ARGS) goto bad;
            s->argv[argc++] = a;
        }
        snprintf(s->id_str, sizeof s->id_str, "%d", nsvc);
        if (!s->driver) {
            s->argv[argc++] = "--service-id";
            s->argv[argc++] = s->id_str;
        }
        s->argv[argc] = NULL;
        s->pid = -1;
        s->recovery_ms = -1;
        nsvc++;
    }
    fclose(f);
    return nsvc > 0 ? 0 : -1;
bad:
    fclose(f);
    return -1;
}

static service_t *by_name(const char *name)
{
    for (int i = 0; i < nsvc; i++)
        if (!strncmp(svc[i].name, name, 16)) return &svc[i];
    return NULL;
}

static void fill_status(md_status_reply_t *r)
{
    memset(r, 0, sizeof *r);
    r->now_ns = md_now_ns();
    r->load_until_ns = load_until_ns;
    r->fault_injection = (uint32_t)fault_injection;
    r->nservices = (uint32_t)nsvc;
    for (int i = 0; i < nsvc && i < MD_STATUS_SERVICES; i++) {
        md_status_service_t *o = &r->service[i];
        snprintf(o->name, sizeof o->name, "%.15s", svc[i].name);
        o->state = svc[i].pid < 0 ? MD_SERVICE_DOWN
                 : svc[i].awaiting_beat ? MD_SERVICE_STARTING : MD_SERVICE_HEALTHY;
        o->priority = (uint32_t)svc[i].priority;
        o->restarts = svc[i].restarts;
        o->last_recovery_ms = svc[i].recovery_ms;
    }
    pthread_mutex_lock(&recent_lock);
    uint32_t n = recent_seq < MD_STATUS_LOG ? recent_seq : MD_STATUS_LOG;
    for (uint32_t i = 0; i < n; i++) r->log[i] = recent[(recent_seq - n + i) % MD_STATUS_LOG];
    r->nlog = n;
    pthread_mutex_unlock(&recent_lock);
}

static int start_load(unsigned seconds)
{
    if (load_pid > 0) return EBUSY;
    if (seconds < 1 || seconds > LOAD_MAX_SECONDS) return EINVAL;
    char secs[8];
    snprintf(secs, sizeof secs, "%u", seconds);
    char *args[] = { load_path, "--seconds", secs, NULL };
    pid_t pid;
    int rc = spawn_at(&pid, load_path, LOAD_PRIORITY, args);
    if (rc != 0) return rc;
    load_pid = pid;
    load_until_ns = md_now_ns() + (uint64_t)seconds * 1000000000ull;
    say("load", "started", -1);
    return 0;
}

/*
 * Kills the network stack and starts it again, without rebooting. The script arms a reboot first and
 * cancels it only when the network is back, so a failed restart cannot leave the board unreachable.
 */
static int restart_network(void)
{
    if (net_pid > 0) return EBUSY;
    char *args[] = { "/bin/sh", net_path, NULL };
    pid_t pid;
    int rc = spawn_at(&pid, "/bin/sh", NETWORK_PRIORITY, args);
    if (rc != 0) return rc;
    net_pid = pid;
    say("network", "fault injection: restart the network stack (io-sock)", -1);
    return 0;
}

/* Returns 0 or an errno value. The caller has already checked who is asking. */
static int run_fault(const md_fault_t *f)
{
    if (f->kind == MD_FAULT_LOAD) return start_load(f->seconds);
    if (f->kind == MD_FAULT_NETWORK) return restart_network();
    if (f->kind != MD_FAULT_KILL && f->kind != MD_FAULT_FREEZE) return EINVAL;
    if (!memchr(f->service, '\0', sizeof f->service)) return EINVAL;
    service_t *s = by_name(f->service);
    if (!s || !strcmp(s->name, READER_SERVICE)) return ENOENT;
    if (s->pid <= 0) return EBUSY;
    if (s->driver && f->kind == MD_FAULT_FREEZE) return EINVAL;    /* no heartbeat would reveal it */
    say(s->name, f->kind == MD_FAULT_KILL ? "fault injection: kill (SIGKILL)" : "fault injection: freeze (SIGSTOP)", -1);
    return kill(s->pid, f->kind == MD_FAULT_KILL ? SIGKILL : SIGSTOP) == 0 ? 0 : errno;
}

static void alive(service_t *s, uint64_t now)
{
    s->beat_ns = now;
    if (!s->awaiting_beat) return;
    s->awaiting_beat = 0;
    double ms = (double)(now - (s->died_ns ? s->died_ns : s->started_ns)) / 1e6;
    if (s->died_ns) s->recovery_ms = ms;
    say(s->name, s->died_ns ? "healthy again, first heartbeat after" : "healthy, first heartbeat after", ms);
}

static void handle_request(const md_event_t *ev)
{
    service_t *reader = by_name(READER_SERVICE);
    int from_reader = reader && reader->pid > 0 && ev->sender_pid == reader->pid;
    if (ev->msg.type == MD_MSG_STATUS && (from_reader || ev->sender_uid == geteuid())) {
        /* The reader runs as another user and cannot send pulses: its status requests prove it is alive. */
        if (from_reader) alive(reader, md_now_ns());
        md_status_reply_t r;
        fill_status(&r);
        md_bus_reply(ev, &r, sizeof r);
    } else if (ev->msg.type == MD_MSG_FAULT && fault_injection && from_reader) {
        int rc = run_fault(&ev->msg.u.fault);
        if (rc == 0) md_bus_reply(ev, NULL, 0);
        else md_bus_reject(ev, rc);
    } else {
        md_bus_reject(ev, EPERM);
    }
}

int main(int argc, char **argv)
{
    const char *config = NULL, *bindir = ".";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fault-injection")) fault_injection = 1;
        else if (!strcmp(argv[i], "--config") && i + 1 < argc) config = argv[++i];
        else if (!strcmp(argv[i], "--bin") && i + 1 < argc) bindir = argv[++i];
        else {
            config = NULL;
            break;
        }
    }
    if (!config || load_config(config, bindir) != 0) {
        fprintf(stderr, "usage: %s --config <file> [--bin <dir>] [--fault-injection]  (config missing or invalid)\n",
                argv[0]);
        return 2;
    }
    snprintf(load_path, sizeof load_path, "%s/meddesk-load", bindir);
    snprintf(net_path, sizeof net_path, "%s/netrestart", bindir);
    /* Supervision must keep running whatever the load, so do not depend on how we were launched. */
    struct sched_param own = { .sched_priority = OWN_PRIORITY };
    int perr = pthread_setschedparam(pthread_self(), SCHED_RR, &own);
    if (perr != 0) {
        fprintf(stderr, "supervisor: cannot set priority %d: %s\n", OWN_PRIORITY, strerror(perr));
        return 1;
    }
    pthread_t log_thread;
    signal(SIGPIPE, SIG_IGN);                   /* inherited: losing the log must not stop a service */
    if (open_child_log() != 0) {
        dprintf(log_fd, "supervisor: cannot create the log pipe: %s\n", strerror(errno));
        return 1;
    }
    if (pthread_create(&log_thread, NULL, logger, NULL) != 0) return 1;
    pthread_t forward_thread;
    if (pthread_create(&forward_thread, NULL, forwarder, NULL) != 0) return 1;
    if (fault_injection) say("all", "fault injection ENABLED", -1);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    md_bus_server_t *bus = md_bus_listen(MD_BUS_SUPERVISOR, MD_LISTEN_FIXED);
    if (!bus) {
        dprintf(log_fd, "supervisor: cannot listen (is another instance running?): %s\n", strerror(errno));
        return 1;
    }
    pthread_mutex_lock(&lock);
    for (int i = 0; i < nsvc; i++) start_service(&svc[i]);
    pthread_mutex_unlock(&lock);
    pthread_t th;
    if (pthread_create(&th, NULL, reaper, NULL) != 0) return 1;

    md_event_t ev;
    uint64_t pass_ns = md_now_ns();
    while (!stop) {
        md_event_kind_t k = md_bus_next(bus, &ev, 100);
        uint64_t now = md_now_ns();
        pthread_mutex_lock(&lock);
        /* If we could not run, silence says nothing about the others: give them time again. */
        if (now - pass_ns > STALL_NS) {
            say("all", "supervisor was delayed", (double)(now - pass_ns) / 1e6);
            for (int i = 0; i < nsvc; i++) svc[i].beat_ns = now;
        }
        pass_ns = now;
        if (k == MD_EVT_REQUEST) handle_request(&ev);
        if (k == MD_EVT_HEARTBEAT && ev.service_id >= 0 && ev.service_id < nsvc
            && ev.sender_pid == svc[ev.service_id].pid) {      /* nobody can vouch for another service */
            alive(&svc[ev.service_id], now);
        }
        for (int i = 0; i < nsvc && !stop; i++) {
            service_t *s = &svc[i];
            if (s->pid > 0 && !s->driver && now > s->started_ns + START_GRACE_NS && now > s->beat_ns + HANG_NS) {
                say(s->name, "sent no heartbeat for 2 s: killing it (SIGKILL)", -1);
                s->beat_ns = now;
                kill(s->pid, SIGKILL);              /* the reaper restarts it */
            } else if (s->pid < 0 && now > s->died_ns + 1000000000ull) {
                s->died_ns = now;
                start_service(s);
            }
        }
        pthread_mutex_unlock(&lock);
    }
    pthread_mutex_lock(&lock);
    if (load_pid > 0) kill(load_pid, SIGKILL);
    /* Adapters first, then the recorder (first in the file), so the last samples are saved. */
    for (int i = nsvc - 1; i >= 0; i--) {
        if (svc[i].pid > 0) kill(svc[i].pid, SIGTERM);
        usleep(200000);
    }
    pthread_mutex_unlock(&lock);
    usleep(1500000);
    children_gone = 1;
    pthread_join(forward_thread, NULL);
    say("all", "stopped", -1);
    pthread_mutex_lock(&log_lock);
    log_closed = 1;
    pthread_cond_signal(&log_ready);
    pthread_mutex_unlock(&log_lock);
    pthread_join(log_thread, NULL);
    return 0;
}
