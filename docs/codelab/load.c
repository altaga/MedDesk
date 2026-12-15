/* Keeps every CPU busy for a fixed time, then exits on its own.
 * usage: codelab_load <seconds> [threads]      threads defaults to twice the number of CPUs
 * Each thread watches the clock, so the load always ends, even though nothing below it can run. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define MAX_THREADS 64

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
    long seconds = argc > 1 ? atol(argv[1]) : 0;
    long threads = argc > 2 ? atol(argv[2]) : sysconf(_SC_NPROCESSORS_ONLN) * 2;
    if (argc < 2 || argc > 3 || seconds < 1 || seconds > 60 || threads < 1 || threads > MAX_THREADS) {
        fprintf(stderr, "usage: %s <seconds 1..60> [threads 1..%d]\n", argv[0], MAX_THREADS);
        return 2;
    }
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    deadline = t.tv_sec + seconds;

    pthread_t th[MAX_THREADS];
    long n = 0;
    while (n < threads && pthread_create(&th[n], NULL, spin, NULL) == 0) n++;
    for (long i = 0; i < n; i++) pthread_join(th[i], NULL);
    printf("load    %ld threads for %ld s, finished\n", n, seconds);
    return n == threads ? 0 : 1;
}
