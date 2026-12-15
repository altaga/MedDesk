/* Answers the same trivial request over a QNX native message channel and over a Unix domain socket.
 * usage: codelab_server [fixed]
 * With "fixed", the message channel is created with _NTO_CHF_FIXED_PRIORITY: the server then keeps its own
 * priority instead of taking on the priority of whoever sends to it. */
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

int main(int argc, char **argv)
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
    dispatch_t *dpp = NULL;                         /* NULL: name_attach() creates an ordinary channel */
    if (argc > 1 && !strcmp(argv[1], "fixed")) {
        int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT | _NTO_CHF_COID_DISCONNECT);
        if (chid == -1 || !(dpp = dispatch_create_channel(chid, 0))) {
            perror("fixed-priority channel");
            return 1;
        }
    }
    name_attach_t *attach = name_attach(dpp, NAME, 0);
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
