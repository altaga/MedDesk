/* Answers the same trivial request over a QNX native message channel and over a Unix domain socket. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <sys/un.h>

#define NAME "codelab_server"
#define SOCKET_PATH "/tmp/codelab.sock"

typedef union {
    uint16_t type;
    struct _pulse pulse;
    char bytes[64];
} request_t;

static void *socket_server(void *arg)
{
    int listener = *(int *)arg;
    for (;;) {
        int c = accept(listener, NULL, NULL);
        if (c < 0) continue;
        char byte;
        while (read(c, &byte, 1) == 1)
            if (write(c, &byte, 1) != 1) break;
        close(c);
    }
    return NULL;
}

int main(void)
{
    static int listener;
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    strcpy(a.sun_path, SOCKET_PATH);
    unlink(SOCKET_PATH);
    listener = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 1) != 0) {
        perror("socket");
        return 1;
    }
    name_attach_t *attach = name_attach(NULL, NAME, 0);
    if (!attach) {
        perror("name_attach");
        return 1;
    }
    pthread_t th;
    pthread_create(&th, NULL, socket_server, &listener);

    for (;;) {
        request_t in;
        int rcvid = MsgReceive(attach->chid, &in, sizeof in, NULL);
        if (rcvid == -1) continue;
        if (rcvid == 0) {
            if (in.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(in.pulse.scoid);
            continue;
        }
        if (in.type == _IO_CONNECT) MsgReply(rcvid, EOK, NULL, 0);                 /* name_open() */
        else if (in.type > _IO_BASE && in.type <= _IO_MAX) MsgError(rcvid, ENOSYS);
        else MsgReply(rcvid, EOK, NULL, 0);
    }
}
