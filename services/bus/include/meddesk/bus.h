#ifndef MEDDESK_BUS_H
#define MEDDESK_BUS_H

/*
 * MedDesk bus: the only code allowed to call QNX IPC directly (see services/README.md).
 * Publishing is a synchronous native message, so the receiver inherits the sender's priority.
 * Every received event carries the sender's identity as reported by the kernel, so servers can
 * decide who may publish, query or command.
 */

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include "meddesk/live.h"
#include "meddesk/measurement.h"

#define MD_BUS_RECORDER "meddesk_recorder"
#define MD_BUS_SUPERVISOR "meddesk_supervisor"
#define MD_BATCH_MAX 8

/* Message types must be above the range QNX reserves for I/O messages. */
#define MD_MSG_HELLO 0x4D01u      /* published: acknowledged by the bus */
#define MD_MSG_DATA 0x4D02u       /* published: acknowledged by the bus */
#define MD_MSG_LIVE 0x4D03u       /* request to the recorder, replies md_live_reply_t */
#define MD_MSG_STATUS 0x4D04u     /* request to the supervisor, replies md_status_reply_t */
#define MD_MSG_FAULT 0x4D05u      /* request to the supervisor, replies with success or errno */
#define MD_MSG_RECORD 0x4D06u     /* request to the recorder: start, stop or delete; success or errno */
#define MD_MSG_RECORDINGS 0x4D07u /* request to the recorder, replies md_recordings_reply_t */
#define MD_MSG_STATE 0x4D08u      /* published: acknowledged by the bus */

typedef struct md_hello {
    uint32_t device_id;
    uint32_t simulated;     /* taken from the instrument protocol identity */
    uint32_t stale_ms;      /* silence after which a value must no longer be shown as current */
    uint32_t reserved;
    char name[16];
} md_hello_t;

typedef struct md_live_query {
    uint64_t instance;      /* recorder instance of the previous reply, 0 on first query */
    uint64_t cursor;        /* next waveform sample wanted */
} md_live_query_t;

typedef struct md_msg {
    uint16_t type;
    uint16_t count;         /* number of measurements when type == MD_MSG_DATA */
    uint32_t reserved;
    union {
        md_hello_t hello;
        md_measurement_t m[MD_BATCH_MAX];
        md_live_query_t live;
        md_fault_t fault;
        md_record_cmd_t record;
        md_live_state_t state;
    } u;
} md_msg_t;

typedef enum md_event_kind {
    MD_EVT_MESSAGE,         /* HELLO, DATA or STATE, already acknowledged */
    MD_EVT_REQUEST,         /* any other type: the caller must reply or reject */
    MD_EVT_HEARTBEAT,
    MD_EVT_TIMEOUT,
    MD_EVT_ERROR
} md_event_kind_t;

typedef struct md_event {
    md_event_kind_t kind;
    int service_id;         /* valid for MD_EVT_HEARTBEAT */
    int reply_id;           /* valid for MD_EVT_REQUEST */
    pid_t sender_pid;       /* kernel-reported, -1 if unknown */
    uid_t sender_uid;       /* kernel-reported effective user */
    md_msg_t msg;           /* valid for MD_EVT_MESSAGE and MD_EVT_REQUEST */
} md_event_t;

typedef struct md_bus_server md_bus_server_t;

typedef enum md_listen_mode {
    MD_LISTEN_INHERIT,      /* each message raises or lowers the server to its sender's priority */
    MD_LISTEN_FIXED         /* the server keeps its own priority, whoever writes to it */
} md_listen_mode_t;

/* Server side. */
md_bus_server_t *md_bus_listen(const char *name, md_listen_mode_t mode);
/* Waits up to timeout_ms. A published message is validated, copied into ev and acknowledged,
 * unless its sender's user differs from this process's user: then it is refused. */
md_event_kind_t md_bus_next(md_bus_server_t *server, md_event_t *ev, int timeout_ms);
/* Neither call blocks, so a stuck client cannot stall the server. */
void md_bus_reply(const md_event_t *ev, const void *data, size_t len);
void md_bus_reject(const md_event_t *ev, int error);

/* Client side. All calls fail (return -1) instead of blocking forever. */
int md_bus_connect(const char *name);
int md_bus_send(int coid, const md_msg_t *msg);
/* Sends a request and waits for its reply of exactly reply_len bytes (may be 0). */
int md_bus_call(int coid, const md_msg_t *msg, void *reply, size_t reply_len);
int md_bus_heartbeat(int coid, int service_id);
void md_bus_close(int coid);

uint64_t md_now_ns(void);

#endif /* MEDDESK_BUS_H */
