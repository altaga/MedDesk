#ifndef MEDDESK_BUS_H
#define MEDDESK_BUS_H

/*
 * MedDesk bus: the only code allowed to call QNX IPC directly (see services/README.md).
 * Publishing is a synchronous native message, so the receiver inherits the sender's priority.
 */

#include <stddef.h>
#include <stdint.h>
#include "meddesk/measurement.h"

#define MD_BUS_RECORDER "meddesk_recorder"
#define MD_BUS_SUPERVISOR "meddesk_supervisor"
#define MD_BATCH_MAX 8

/* Message types must be above the range QNX reserves for I/O messages. */
#define MD_MSG_HELLO 0x4D01u
#define MD_MSG_DATA 0x4D02u

typedef struct md_hello {
    uint32_t device_id;
    uint32_t simulated;     /* taken from the instrument protocol identity */
    char name[16];
} md_hello_t;

typedef struct md_msg {
    uint16_t type;
    uint16_t count;         /* number of measurements when type == MD_MSG_DATA */
    uint32_t reserved;
    union {
        md_hello_t hello;
        md_measurement_t m[MD_BATCH_MAX];
    } u;
} md_msg_t;

typedef enum md_event_kind {
    MD_EVT_MESSAGE,
    MD_EVT_HEARTBEAT,
    MD_EVT_TIMEOUT,
    MD_EVT_ERROR
} md_event_kind_t;

typedef struct md_event {
    md_event_kind_t kind;
    int service_id;         /* valid for MD_EVT_HEARTBEAT */
    md_msg_t msg;           /* valid for MD_EVT_MESSAGE */
} md_event_t;

typedef struct md_bus_server md_bus_server_t;

/* Server side. */
md_bus_server_t *md_bus_listen(const char *name);
/* Waits up to timeout_ms. A received message is validated, copied into ev and acknowledged. */
md_event_kind_t md_bus_next(md_bus_server_t *server, md_event_t *ev, int timeout_ms);

/* Client side. All calls fail (return -1) instead of blocking forever. */
int md_bus_connect(const char *name);
int md_bus_send(int coid, const md_msg_t *msg);
int md_bus_heartbeat(int coid, int service_id);
void md_bus_close(int coid);

uint64_t md_now_ns(void);

#endif /* MEDDESK_BUS_H */
