/*
 * meddesk-supervisor: starts the services listed in a configuration file, restarts any that exit
 * (reported by the kernel through waitpid) and kills any that stop sending heartbeats.
 * Configuration line: <name> <priority> <executable> [args...]
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#include "meddesk/bus.h"

#define MAX_SERVICES 8
#define MAX_ARGS 24
#define HANG_NS 2000000000ull
#define START_GRACE_NS 3000000000ull
#define LOOP_WINDOW_NS 10000000000ull
#define LOOP_LIMIT 5

typedef struct service {
    char line[512];
    char name[32];
    int priority;
    char path[512];
    char *argv[MAX_ARGS + 3];
    char id_str[8];
    pid_t pid;
    uint64_t started_ns, beat_ns, window_ns, died_ns;
    int restarts_in_window, awaiting_beat;
} service_t;

extern char **environ;
static service_t svc[MAX_SERVICES];
static int nsvc;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t stop;

static void on_term(int s) { (void)s; stop = 1; }

static void say(const char *name, const char *what, double ms)
{
    uint64_t t = md_now_ns();
    char buf[200];
    int n = ms < 0
        ? snprintf(buf, sizeof buf, "%llu.%06llu supervisor %s %s\n", (unsigned long long)(t / 1000000000ull),
                   (unsigned long long)(t % 1000000000ull / 1000), name, what)
        : snprintf(buf, sizeof buf, "%llu.%06llu supervisor %s %s %.3f ms\n", (unsigned long long)(t / 1000000000ull),
                   (unsigned long long)(t % 1000000000ull / 1000), name, what, ms);
    if (n > 0) (void)!write(STDERR_FILENO, buf, (size_t)n);
}

static void start_service(service_t *s)
{
    posix_spawnattr_t at;
    struct sched_param sp = { .sched_priority = s->priority };
    posix_spawnattr_init(&at);
    posix_spawnattr_setschedpolicy(&at, SCHED_RR);
    posix_spawnattr_setschedparam(&at, &sp);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSCHEDULER);
    pid_t pid;
    int rc = posix_spawn(&pid, s->path, NULL, &at, s->argv, environ);
    posix_spawnattr_destroy(&at);
    if (rc != 0) {
        s->pid = -1;
        say(s->name, strerror(rc), -1);
        return;
    }
    s->pid = pid;
    s->started_ns = s->beat_ns = md_now_ns();
    s->awaiting_beat = 1;
    say(s->name, "started", -1);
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
        for (int i = 0; i < nsvc && !stop; i++) {
            service_t *s = &svc[i];
            if (s->pid != p) continue;
            say(s->name, "exited", -1);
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
        if (!name || !prio || !exe || strchr(exe, '/')) goto bad;
        snprintf(s->name, sizeof s->name, "%s", name);
        s->priority = atoi(prio);
        if (s->priority < 1 || s->priority > 63) goto bad;
        snprintf(s->path, sizeof s->path, "%s/%s", bindir, exe);
        int argc = 0;
        s->argv[argc++] = s->path;
        for (char *a; (a = strtok_r(NULL, " \t", &save)) != NULL;) {
            if (argc >= MAX_ARGS) goto bad;
            s->argv[argc++] = a;
        }
        snprintf(s->id_str, sizeof s->id_str, "%d", nsvc);
        s->argv[argc++] = "--service-id";
        s->argv[argc++] = s->id_str;
        s->argv[argc] = NULL;
        s->pid = -1;
        nsvc++;
    }
    fclose(f);
    return nsvc > 0 ? 0 : -1;
bad:
    fclose(f);
    return -1;
}

int main(int argc, char **argv)
{
    const char *config = NULL, *bindir = ".";
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--config")) config = argv[i + 1];
        else if (!strcmp(argv[i], "--bin")) bindir = argv[i + 1];
    }
    if (!config || load_config(config, bindir) != 0) {
        fprintf(stderr, "usage: %s --config <file> [--bin <dir>]  (config missing or invalid)\n", argv[0]);
        return 2;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    md_bus_server_t *bus = md_bus_listen(MD_BUS_SUPERVISOR);
    if (!bus) {
        fprintf(stderr, "supervisor: cannot listen (is another instance running?): %s\n", strerror(errno));
        return 1;
    }
    pthread_mutex_lock(&lock);
    for (int i = 0; i < nsvc; i++) start_service(&svc[i]);
    pthread_mutex_unlock(&lock);
    pthread_t th;
    if (pthread_create(&th, NULL, reaper, NULL) != 0) return 1;

    md_event_t ev;
    while (!stop) {
        md_event_kind_t k = md_bus_next(bus, &ev, 100);
        uint64_t now = md_now_ns();
        pthread_mutex_lock(&lock);
        if (k == MD_EVT_HEARTBEAT && ev.service_id >= 0 && ev.service_id < nsvc) {
            service_t *s = &svc[ev.service_id];
            s->beat_ns = now;
            if (s->awaiting_beat) {
                s->awaiting_beat = 0;
                say(s->name, "healthy after", (double)(now - (s->died_ns ? s->died_ns : s->started_ns)) / 1e6);
            }
        }
        for (int i = 0; i < nsvc && !stop; i++) {
            service_t *s = &svc[i];
            if (s->pid > 0 && now > s->started_ns + START_GRACE_NS && now > s->beat_ns + HANG_NS) {
                say(s->name, "stopped sending heartbeats, killing", -1);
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
    /* Adapters first, then the recorder (first in the file), so the last samples are saved. */
    for (int i = nsvc - 1; i >= 0; i--) {
        if (svc[i].pid > 0) kill(svc[i].pid, SIGTERM);
        usleep(200000);
    }
    pthread_mutex_unlock(&lock);
    usleep(1500000);
    say("all", "stopped", -1);
    return 0;
}
