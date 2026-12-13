/*
 * Benchmark tool (QNX): kills one service over and over, optionally with a CPU load running.
 *
 *   md_kill_loop <program path ending> <count> <period-ms> [<load program> <load priority> <load seconds>]
 *
 * Everything happens in this one process, started before the load: under a load above ordinary
 * priority, a shell that has to start another program for each step can stall until the load ends.
 * Run it as root, at a priority above the load.
 */
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>

extern char **environ;

static void pause_ms(long ms)
{
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&t, NULL);
}

/* The process whose first command line argument ends with the given text, or -1. */
static pid_t find(const char *ending)
{
    DIR *proc = opendir("/proc");
    if (!proc) return -1;
    pid_t found = -1;
    for (struct dirent *e; found < 0 && (e = readdir(proc)) != NULL;) {
        long pid = atol(e->d_name);
        if (pid <= 0 || pid == getpid()) continue;
        char path[64], line[512];
        snprintf(path, sizeof path, "/proc/%ld/cmdline", pid);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        ssize_t n = read(fd, line, sizeof line - 1);
        close(fd);
        if (n <= 0) continue;
        line[n] = '\0';
        line[strcspn(line, " ")] = '\0';                /* arguments are separated by NUL or space */
        size_t have = strlen(line), want = strlen(ending);
        if (have >= want && !strcmp(line + have - want, ending)) found = (pid_t)pid;
    }
    closedir(proc);
    return found;
}

int main(int argc, char **argv)
{
    if (argc != 4 && argc != 7) {
        fprintf(stderr, "usage: %s <program path ending> <count> <period-ms> [<load> <priority> <seconds>]\n", argv[0]);
        return 2;
    }
    int count = atoi(argv[2]);
    long period = atol(argv[3]);
    if (count < 1 || period < 100) return 2;
    pid_t load = -1;
    if (argc == 7) {
        posix_spawnattr_t at;
        struct sched_param sp = { .sched_priority = atoi(argv[5]) };
        char *args[] = { argv[4], "--seconds", argv[6], NULL };
        posix_spawnattr_init(&at);
        posix_spawnattr_setschedpolicy(&at, SCHED_RR);
        posix_spawnattr_setschedparam(&at, &sp);
        posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSCHEDULER);
        if (posix_spawn(&load, argv[4], NULL, &at, args, environ) != 0) {
            perror("load");
            return 1;
        }
        pause_ms(2000);
    }
    int killed = 0, missed = 0;
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (int i = 0; i < count; i++) {
        pid_t p = find(argv[1]);
        if (p > 0 && kill(p, SIGKILL) == 0) killed++;
        else missed++;
        pause_ms(period);
    }
    clock_gettime(CLOCK_MONOTONIC, &end);
    printf("md_kill_loop: killed=%d missed=%d in %ld s\n", killed, missed, (long)(end.tv_sec - start.tv_sec));
    fflush(stdout);
    if (load > 0) waitpid(load, NULL, 0);               /* so that the load has written its report */
    return missed == 0 ? 0 : 1;
}
