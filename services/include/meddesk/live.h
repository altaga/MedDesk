#ifndef MEDDESK_LIVE_H
#define MEDDESK_LIVE_H

/* Reply layouts for the bus requests. Both ends run on the same machine and are built together. */

#include <stdint.h>

#define MD_LIVE_DEVICES 8
#define MD_LIVE_SIGNALS 16
#define MD_LIVE_WAVE 256            /* waveform samples per reply */
#define MD_STATUS_SERVICES 8
#define MD_STATUS_LOG 32            /* newest supervisor log lines per status reply */
#define MD_STATUS_LOG_TEXT 100
#define MD_RECORDINGS 64            /* newest recordings per reply */
#define MD_RECORDING_ID 40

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

/* Published by each adapter about once a second, and passed on to readers. */
typedef struct md_live_state {
    uint32_t device_id;
    uint32_t state;                 /* md_state_t */
    char name[16];                  /* the adapter's service name */
} md_live_state_t;

typedef struct md_live_wave {
    uint64_t timestamp_ns;
    float value;
    uint32_t quality;
    uint32_t signal;                /* md_signal_t: which curve */
    uint32_t reserved;
} md_live_wave_t;

typedef struct md_live_reply {
    uint64_t instance;              /* changes when the recorder restarts */
    uint64_t now_ns;
    uint64_t next_cursor;
    uint64_t records_saved;         /* records made durable since this instance started */
    uint64_t records_dropped;
    uint64_t saved_ns;              /* last successful flush, 0 if none yet */
    uint32_t reset;                 /* the cursor in the query was not usable */
    uint32_t recording;             /* 1 while measurements are being stored */
    uint32_t reserved;
    uint64_t recordings_version;    /* changes when the list of recordings does */
    uint32_t ndevices, nsignals, nwave, nstates;
    md_live_state_t state[MD_LIVE_DEVICES];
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

/* What the supervisor did, for the dashboard's log. Oldest first; seq grows by one per line. */
typedef struct md_status_log {
    uint64_t t_ns;                  /* md_now_ns() when it happened */
    uint32_t seq;
    char text[MD_STATUS_LOG_TEXT];
} md_status_log_t;

typedef struct md_status_reply {
    uint64_t now_ns;
    uint64_t load_until_ns;         /* end of a running load test, 0 if none */
    uint32_t nservices;
    uint32_t fault_injection;       /* 1 if the supervisor accepts fault commands */
    md_status_service_t service[MD_STATUS_SERVICES];
    uint32_t nlog;
    uint32_t reserved;
    md_status_log_t log[MD_STATUS_LOG];
} md_status_reply_t;

typedef enum md_fault_kind {
    MD_FAULT_KILL = 1,              /* SIGKILL a service */
    MD_FAULT_FREEZE = 2,            /* SIGSTOP a service: detected through missing heartbeats */
    MD_FAULT_LOAD = 3,              /* run a bounded CPU load below every MedDesk service */
    MD_FAULT_NETWORK = 4            /* kill the network stack and start it again, without rebooting */
} md_fault_kind_t;

typedef struct md_fault {
    uint32_t kind;                  /* md_fault_kind_t */
    uint32_t seconds;               /* MD_FAULT_LOAD only */
    char service[16];               /* MD_FAULT_KILL and MD_FAULT_FREEZE */
} md_fault_t;

typedef struct md_recording {
    char id[MD_RECORDING_ID];       /* file name without ".mdr" */
    uint64_t started_s;             /* Unix time, as the gateway knew it */
    uint64_t bytes;
    uint32_t seconds;
    uint32_t active;                /* still being written */
} md_recording_t;

typedef struct md_recordings_reply {
    uint64_t version;
    uint32_t n;                     /* entries below, newest first */
    uint32_t total;                 /* recordings that exist */
    md_recording_t item[MD_RECORDINGS];
} md_recordings_reply_t;

typedef enum md_record_kind {
    MD_RECORD_START = 1,
    MD_RECORD_STOP = 2,
    MD_RECORD_DELETE = 3
} md_record_kind_t;

typedef struct md_record_cmd {
    uint32_t kind;                  /* md_record_kind_t */
    char id[MD_RECORDING_ID];       /* MD_RECORD_DELETE only */
} md_record_cmd_t;

#endif /* MEDDESK_LIVE_H */
