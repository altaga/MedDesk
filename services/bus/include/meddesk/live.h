#ifndef MEDDESK_LIVE_H
#define MEDDESK_LIVE_H

/* Reply layouts for the bus requests. Both ends run on the same machine and are built together. */

#include <stdint.h>

#define MD_LIVE_DEVICES 8
#define MD_LIVE_SIGNALS 16
#define MD_LIVE_WAVE 256            /* waveform samples per reply */
#define MD_STATUS_SERVICES 8

typedef struct md_live_device {
    uint32_t id;
    uint32_t simulated;
    char name[16];
} md_live_device_t;

typedef struct md_live_signal {
    uint32_t device_id;
    uint32_t signal;                /* md_signal_t */
    uint32_t quality;               /* md_quality_t, already UNAVAILABLE when too old */
    uint32_t reserved;
    double value;
    uint64_t timestamp_ns;
} md_live_signal_t;

typedef struct md_live_wave {
    uint64_t timestamp_ns;
    float value;
    uint32_t quality;
} md_live_wave_t;

typedef struct md_live_reply {
    uint64_t instance;              /* changes when the recorder restarts */
    uint64_t now_ns;
    uint64_t next_cursor;
    uint64_t records_saved;         /* records made durable since this instance started */
    uint64_t records_dropped;
    uint64_t saved_ns;              /* last successful flush, 0 if none yet */
    uint32_t reset;                 /* the cursor in the query was not usable */
    uint32_t ndevices, nsignals, nwave;
    md_live_device_t device[MD_LIVE_DEVICES];
    md_live_signal_t signal[MD_LIVE_SIGNALS];
    md_live_wave_t wave[MD_LIVE_WAVE];
} md_live_reply_t;

typedef enum md_service_state {
    MD_SERVICE_DOWN = 0,
    MD_SERVICE_STARTING = 1,
    MD_SERVICE_HEALTHY = 2
} md_service_state_t;

typedef struct md_status_service {
    char name[16];
    uint32_t state;                 /* md_service_state_t */
    uint32_t priority;
    uint32_t restarts;              /* unexpected exits since the supervisor started */
    uint32_t reserved;
    double last_recovery_ms;        /* death to healthy again, negative if never restarted */
} md_status_service_t;

typedef struct md_status_reply {
    uint64_t now_ns;
    uint64_t load_until_ns;         /* end of a running load test, 0 if none */
    uint32_t nservices;
    uint32_t fault_injection;       /* 1 if the supervisor accepts fault commands */
    md_status_service_t service[MD_STATUS_SERVICES];
} md_status_reply_t;

typedef enum md_fault_kind {
    MD_FAULT_KILL = 1,              /* SIGKILL a service */
    MD_FAULT_FREEZE = 2,            /* SIGSTOP a service: detected through missing heartbeats */
    MD_FAULT_LOAD = 3               /* run a bounded CPU load below every MedDesk service */
} md_fault_kind_t;

typedef struct md_fault {
    uint32_t kind;                  /* md_fault_kind_t */
    uint32_t seconds;               /* MD_FAULT_LOAD only */
    char service[16];               /* MD_FAULT_KILL and MD_FAULT_FREEZE */
} md_fault_t;

#endif /* MEDDESK_LIVE_H */
