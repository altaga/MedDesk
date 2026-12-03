/*
 * meddesk-load: keeps every CPU busy for a bounded time. Used by fault injection and benchmarks to
 * show what happens to the services when something else on the system wants all the CPU.
 * It ends on its own: each thread watches the clock.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAX_THREADS 64
#define MAX_SECONDS 3600

static time_t deadline;

static void *spin(void *arg)
{
    struct timespec t;
    volatile uint64_t x = 0;
    (void)arg;
    do {
        for (int i = 0; i < 100000; i++) x += (uint64_t)i;
        clock_gettime(CLOCK_MONOTONIC, &t);
    } while (t.tv_sec < deadline);
    return NULL;
}

int main(int argc, char **argv)
{
    long seconds = 0, threads = sysconf(_SC_NPROCESSORS_ONLN) * 2;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--seconds")) seconds = atol(argv[i + 1]);
        else if (!strcmp(argv[i], "--threads")) threads = atol(argv[i + 1]);
    }
    if (seconds < 1 || seconds > MAX_SECONDS || threads < 1 || threads > MAX_THREADS) {
        fprintf(stderr, "usage: %s --seconds 1..%d [--threads 1..%d]\n", argv[0], MAX_SECONDS, MAX_THREADS);
        return 2;
    }
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    deadline = t.tv_sec + seconds;
    pthread_t th[MAX_THREADS];
    long n = 0;
    while (n < threads && pthread_create(&th[n], NULL, spin, NULL) == 0) n++;
    for (long i = 0; i < n; i++) pthread_join(th[i], NULL);
    struct timespec used;
    struct sched_param sp;
    int policy;
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &used) == 0 && pthread_getschedparam(pthread_self(), &policy, &sp) == 0)
        printf("meddesk-load: priority=%d threads=%ld wall=%ld s cpu=%.1f s cores=%ld\n", sp.sched_priority, n,
               seconds, (double)used.tv_sec + (double)used.tv_nsec / 1e9, sysconf(_SC_NPROCESSORS_ONLN));
    return n == threads ? 0 : 1;
}
