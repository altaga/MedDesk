/* Sends requests for a few seconds and prints how long the slowest one took.
 * usage: codelab_client msg|socket <wait-seconds> <run-seconds>
 * It connects first and waits, so that the load can start between connecting and measuring. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <sys/un.h>

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

int main(int argc, char **argv)
{
    if (argc != 4 || (strcmp(argv[1], "msg") && strcmp(argv[1], "socket"))) {
        fprintf(stderr, "usage: %s msg|socket <wait-seconds> <run-seconds>\n", argv[0]);
        return 2;
    }
    int native = !strcmp(argv[1], "msg");
    int fd;
    if (native) {
        fd = name_open("codelab_server", 0);
    } else {
        struct sockaddr_un a = { .sun_family = AF_UNIX };
        strcpy(a.sun_path, "/tmp/codelab.sock");
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) != 0) fd = -1;
    }
    if (fd < 0) {
        perror("connect");
        return 1;
    }
    sleep((unsigned)atoi(argv[2]));

    double end = now_ms() + atof(argv[3]) * 1e3, worst = 0;
    unsigned long long calls = 0;
    uint16_t request = 0x4000;              /* above the range reserved for I/O messages */
    char byte = 'x';
    while (now_ms() < end) {
        double before = now_ms();
        if (native) {
            if (MsgSend(fd, &request, sizeof request, NULL, 0) == -1) break;
        } else if (write(fd, &byte, 1) != 1 || read(fd, &byte, 1) != 1) {
            break;
        }
        double took = now_ms() - before;
        if (took > worst) worst = took;
        calls++;
        usleep(1000);                       /* leave the CPU: this is not a busy loop */
    }
    printf("%-6s calls=%llu worst=%.3f ms\n", argv[1], calls, worst);
    return 0;
}
