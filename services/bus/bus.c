#include "meddesk/bus.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/siginfo.h>

#define MD_PULSE_HEARTBEAT (_PULSE_CODE_MINAVAIL + 1)
#define MD_SEND_TIMEOUT_NS 250000000ull

struct md_bus_server {
    name_attach_t *attach;
};

uint64_t md_now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

md_bus_server_t *md_bus_listen(const char *name, md_listen_mode_t mode)
{
    md_bus_server_t *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    dispatch_t *dpp = NULL;
    if (mode == MD_LISTEN_FIXED) {
        int chid = ChannelCreate(_NTO_CHF_FIXED_PRIORITY | _NTO_CHF_DISCONNECT |
                                 _NTO_CHF_COID_DISCONNECT | _NTO_CHF_UNBLOCK);
        if (chid != -1) dpp = dispatch_create_channel(chid, 0);
        if (!dpp) {
            free(s);
            return NULL;
        }
    }
    s->attach = name_attach(dpp, name, 0);
    if (!s->attach) {
        free(s);
        return NULL;
    }
    return s;
}

static size_t msg_size(const md_msg_t *msg)
{
    size_t head = offsetof(md_msg_t, u);
    if (msg->type == MD_MSG_HELLO) return head + sizeof msg->u.hello;
    if (msg->type == MD_MSG_LIVE) return head + sizeof msg->u.live;
    if (msg->type == MD_MSG_STATUS) return head;
    if (msg->type == MD_MSG_FAULT) return head + sizeof msg->u.fault;
    if (msg->type == MD_MSG_RECORD) return head + sizeof msg->u.record;
    if (msg->type == MD_MSG_RECORDINGS) return head;
    if (msg->type == MD_MSG_STATE) return head + sizeof msg->u.state;
    if (msg->type == MD_MSG_DATA && msg->count >= 1 && msg->count <= MD_BATCH_MAX)
        return head + (size_t)msg->count * sizeof msg->u.m[0];
    return 0;
}

static void identify(md_event_t *ev, int scoid)
{
    struct _client_info ci;
    ev->sender_pid = -1;
    ev->sender_uid = (uid_t)-1;
    if (ConnectClientInfo(scoid, &ci, 0) == 0) {
        ev->sender_pid = ci.pid;
        ev->sender_uid = ci.cred.euid;
    }
}

md_event_kind_t md_bus_next(md_bus_server_t *server, md_event_t *ev, int timeout_ms)
{
    union {
        uint16_t type;
        struct _pulse pulse;
        md_msg_t msg;
    } in;
    struct _msg_info info;
    struct sigevent unblock;
    uint64_t ns = (uint64_t)timeout_ms * 1000000ull;

    uint64_t deadline = md_now_ns() + ns;
    for (;;) {
        uint64_t now = md_now_ns();
        ns = deadline > now ? deadline - now : 1;
        SIGEV_UNBLOCK_INIT(&unblock);
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, &unblock, &ns, NULL);
        int rcvid = MsgReceive(server->attach->chid, &in, sizeof in, &info);
        if (rcvid == -1) {
            ev->kind = (errno == ETIMEDOUT) ? MD_EVT_TIMEOUT : MD_EVT_ERROR;
            return ev->kind;
        }
        if (rcvid == 0) {
            if (in.pulse.code == MD_PULSE_HEARTBEAT) {
                ev->kind = MD_EVT_HEARTBEAT;
                ev->service_id = in.pulse.value.sival_int;
                identify(ev, in.pulse.scoid);
                return ev->kind;
            }
            if (in.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(in.pulse.scoid);
            else if (in.pulse.code == _PULSE_CODE_UNBLOCK) MsgError(in.pulse.value.sival_int, EINTR);
            continue;
        }
        if (in.type == _IO_CONNECT) {           /* name_open() handshake */
            MsgReply(rcvid, EOK, NULL, 0);
            continue;
        }
        if (in.type > _IO_BASE && in.type <= _IO_MAX) {
            MsgError(rcvid, ENOSYS);
            continue;
        }
        /* Reject anything malformed or truncated: never act on partial data. */
        size_t got = info.msglen > 0 ? (size_t)info.msglen : 0;
        size_t need = got >= offsetof(md_msg_t, u) ? msg_size(&in.msg) : 0;
        if (need == 0 || got < need) {
            MsgError(rcvid, EBADMSG);
            continue;
        }
        identify(ev, info.scoid);
        memset(&ev->msg, 0, sizeof ev->msg);
        memcpy(&ev->msg, &in.msg, need);
        if (ev->msg.type == MD_MSG_HELLO || ev->msg.type == MD_MSG_DATA || ev->msg.type == MD_MSG_STATE) {
            /* Only processes of our own user may publish. */
            if (ev->sender_uid != geteuid()) {
                MsgError(rcvid, EPERM);
                continue;
            }
            MsgReply(rcvid, EOK, NULL, 0);
            ev->kind = MD_EVT_MESSAGE;
        } else {
            ev->reply_id = rcvid;
            ev->kind = MD_EVT_REQUEST;
        }
        return ev->kind;
    }
}

int md_bus_connect(const char *name)
{
    return name_open(name, 0);
}

int md_bus_send(int coid, const md_msg_t *msg)
{
    size_t n = msg_size(msg);
    if (n == 0) {
        errno = EINVAL;
        return -1;
    }
    struct sigevent unblock;
    uint64_t ns = MD_SEND_TIMEOUT_NS;
    SIGEV_UNBLOCK_INIT(&unblock);
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &unblock, &ns, NULL);
    return MsgSend(coid, msg, n, NULL, 0) == -1 ? -1 : 0;
}

int md_bus_call(int coid, const md_msg_t *msg, void *reply, size_t reply_len)
{
    size_t n = msg_size(msg);
    if (n == 0) {
        errno = EINVAL;
        return -1;
    }
    struct sigevent unblock;
    uint64_t ns = MD_SEND_TIMEOUT_NS;
    iov_t out, in;
    SETIOV(&out, (void *)msg, n);
    SETIOV(&in, reply, reply_len);
    SIGEV_UNBLOCK_INIT(&unblock);
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, &unblock, &ns, NULL);
    if (MsgSendv(coid, &out, 1, &in, 1) == -1) return -1;
    return 0;
}

void md_bus_reply(const md_event_t *ev, const void *data, size_t len)
{
    MsgReply(ev->reply_id, EOK, data, len);
}

void md_bus_reject(const md_event_t *ev, int error)
{
    MsgError(ev->reply_id, error);
}

int md_bus_heartbeat(int coid, int service_id)
{
    return MsgSendPulse(coid, -1, MD_PULSE_HEARTBEAT, service_id) == -1 ? -1 : 0;
}

void md_bus_close(int coid)
{
    if (coid >= 0) name_close(coid);
}
