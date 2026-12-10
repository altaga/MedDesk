#include "feed.h"

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "meddesk/bus.h"

#define POLL_NS 100000000L
#define WAVE_RING 4096u
#define WAVE_BATCH 3000u                /* most samples in one message: they always fit */
#define RECORDING_FRESH_NS 3000000000ull

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed;
static pthread_mutex_t command_lock = PTHREAD_MUTEX_INITIALIZER;

static md_live_reply_t live;
static md_status_reply_t status;
static int recorder_up, supervisor_up;
static uint64_t sequence;
static md_live_wave_t wave[WAVE_RING];
static uint64_t wave_head, wave_base;       /* wave_base: first sample after the last gap in history */
static int command_coid = -1, record_coid = -1;
static md_recordings_reply_t recordings;
static uint64_t recordings_generation;      /* 0 until the first list arrives */

/* Asks for the list of recordings only when the recorder says that it changed. */
static void collect_recordings(int coid, uint64_t instance, uint64_t version)
{
    static md_recordings_reply_t r;
    static uint64_t have_instance, have_version;
    static int have;
    if (have && instance == have_instance && version == have_version) return;
    md_msg_t q = { .type = MD_MSG_RECORDINGS };
    if (md_bus_call(coid, &q, &r, sizeof r) != 0) return;
    have = 1;
    have_instance = instance;
    have_version = version;
    pthread_mutex_lock(&lock);
    recordings = r;
    recordings_generation++;
    pthread_mutex_unlock(&lock);
}

static void collect_live(int *coid)
{
    static md_live_reply_t r;
    static uint64_t instance, cursor;
    md_msg_t q = { .type = MD_MSG_LIVE };
    int ok = 0;
    /* A reply carries a bounded batch; ask again while the recorder has more. */
    for (int round = 0; round < 8; round++) {
        if (*coid < 0) *coid = md_bus_connect(MD_BUS_RECORDER);
        if (*coid < 0) break;
        q.u.live.instance = instance;
        q.u.live.cursor = cursor;
        if (md_bus_call(*coid, &q, &r, sizeof r) != 0) {
            md_bus_close(*coid);
            *coid = -1;
            ok = 0;
            break;
        }
        ok = 1;
        instance = r.instance;
        cursor = r.next_cursor;
        pthread_mutex_lock(&lock);
        if (r.reset) wave_base = wave_head;
        for (unsigned i = 0; i < r.nwave && i < MD_LIVE_WAVE; i++) wave[wave_head++ % WAVE_RING] = r.wave[i];
        live = r;
        pthread_mutex_unlock(&lock);
        if (r.nwave < MD_LIVE_WAVE) break;
    }
    pthread_mutex_lock(&lock);
    recorder_up = ok;
    pthread_mutex_unlock(&lock);
    if (ok) collect_recordings(*coid, r.instance, r.recordings_version);
}

static void collect_status(int *coid)
{
    static md_status_reply_t r;
    md_msg_t q = { .type = MD_MSG_STATUS };
    int ok = 0;
    if (*coid < 0) *coid = md_bus_connect(MD_BUS_SUPERVISOR);
    if (*coid >= 0) {
        /* This request also tells the supervisor that the gateway is alive. */
        ok = md_bus_call(*coid, &q, &r, sizeof r) == 0;
        if (!ok) {
            md_bus_close(*coid);
            *coid = -1;
        }
    }
    pthread_mutex_lock(&lock);
    supervisor_up = ok;
    if (ok) status = r;
    pthread_mutex_unlock(&lock);
}

static void *collector(void *arg)
{
    (void)arg;
    int rec = -1, sup = -1;
    struct timespec pause = { 0, POLL_NS };
    for (;;) {
        collect_status(&sup);
        collect_live(&rec);
        pthread_mutex_lock(&lock);
        sequence++;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
        nanosleep(&pause, NULL);
    }
    return NULL;
}

int feed_start(void)
{
    pthread_condattr_t at;
    pthread_condattr_init(&at);
    pthread_condattr_setclock(&at, CLOCK_MONOTONIC);
    pthread_cond_init(&changed, &at);
    pthread_t th;
    return pthread_create(&th, NULL, collector, NULL) == 0 ? 0 : -1;
}

void feed_wait(uint64_t *seen, int timeout_ms)
{
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec += timeout_ms / 1000;
    until.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&lock);
    while (sequence == *seen)
        if (pthread_cond_timedwait(&changed, &lock, &until) != 0) break;
    *seen = sequence;
    pthread_mutex_unlock(&lock);
}

typedef struct out {
    char *p;
    size_t size, n;
} out_t;

static void put(out_t *o, const char *fmt, ...)
{
    if (o->n >= o->size) return;
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(o->p + o->n, o->size - o->n, fmt, ap);
    va_end(ap);
    o->n = w < 0 || (size_t)w >= o->size - o->n ? o->size : o->n + (size_t)w;
}

/* Names come from our own processes, but nothing unexpected is allowed into the output. */
static void put_name(out_t *o, const char *name, size_t max)
{
    put(o, "\"");
    for (size_t i = 0; i < max && name[i]; i++) {
        char c = name[i];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') put(o, "%c", c);
    }
    put(o, "\"");
}

static const char *signal_name(uint32_t s)
{
    switch (s) {
    case MD_SIGNAL_ECG_WAVEFORM: return "ecg_waveform";
    case MD_SIGNAL_HEART_RATE: return "heart_rate";
    case MD_SIGNAL_SPO2: return "spo2";
    case MD_SIGNAL_ACCEL_X: return "accel_x";
    case MD_SIGNAL_ACCEL_Y: return "accel_y";
    case MD_SIGNAL_ACCEL_Z: return "accel_z";
    case MD_SIGNAL_PLETH_WAVEFORM: return "pleth_waveform";
    case MD_SIGNAL_MODEL_BASELINE: return "model_baseline";
    case MD_SIGNAL_MODEL_BICEP_CURL: return "model_bicep_curl";
    case MD_SIGNAL_MODEL_ELBOW_FLEXION: return "model_elbow_flexion";
    case MD_SIGNAL_MODEL_LATERAL_RAISE: return "model_lateral_raise";
    default: return NULL;
    }
}

static const char *state_name(uint32_t s)
{
    switch (s) {
    case MD_STATE_NO_DEVICE: return "no_device";
    case MD_STATE_NO_SENSOR: return "no_sensor";
    case MD_STATE_STANDBY: return "standby";
    case MD_STATE_BAD_SIGNAL: return "bad_signal";
    case MD_STATE_OK: return "ok";
    case MD_STATE_NO_CABLE: return "no_cable";
    default: return "unknown";
    }
}

static double age_ms(uint64_t now, uint64_t then)
{
    return now > then ? (double)(now - then) / 1e6 : 0.0;
}

static void put_recorder(out_t *o, uint64_t now)
{
    if (!recorder_up) {
        put(o, "\"recorder\":{\"up\":false},\"devices\":[],\"states\":[],\"signals\":[]");
        return;
    }
    int saving = live.recording && live.saved_ns && now - live.saved_ns < RECORDING_FRESH_NS;
    put(o, "\"recorder\":{\"up\":true,\"recording\":%s,\"saving\":%s,\"saved\":%llu,\"dropped\":%llu}",
        live.recording ? "true" : "false", saving ? "true" : "false",
        (unsigned long long)live.records_saved, (unsigned long long)live.records_dropped);
    put(o, ",\"devices\":[");
    for (unsigned i = 0; i < live.ndevices && i < MD_LIVE_DEVICES; i++) {
        put(o, "%s{\"id\":%u,\"name\":", i ? "," : "", live.device[i].id);
        put_name(o, live.device[i].name, sizeof live.device[i].name);
        put(o, ",\"simulated\":%s}", live.device[i].simulated ? "true" : "false");
    }
    put(o, "],\"states\":[");
    for (unsigned i = 0; i < live.nstates && i < MD_LIVE_DEVICES; i++) {
        put(o, "%s{\"device\":%u,\"name\":", i ? "," : "", live.state[i].device_id);
        put_name(o, live.state[i].name, sizeof live.state[i].name);
        put(o, ",\"state\":\"%s\"}", state_name(live.state[i].state));
    }
    put(o, "],\"signals\":[");
    int n = 0;
    for (unsigned i = 0; i < live.nsignals && i < MD_LIVE_SIGNALS; i++) {
        const md_live_signal_t *s = &live.signal[i];
        const char *name = signal_name(s->signal);
        if (!name) continue;
        const char *quality = s->quality == MD_QUALITY_GOOD ? "good"
                            : s->quality == MD_QUALITY_DEGRADED ? "degraded" : "unavailable";
        put(o, "%s{\"device\":%u,\"signal\":\"%s\",\"quality\":\"%s\",\"age_ms\":%.0f,\"value\":",
            n++ ? "," : "", s->device_id, name, quality, age_ms(now, s->timestamp_ns));
        /* An unavailable stream never carries a value. */
        if (s->quality != MD_QUALITY_UNAVAILABLE && isfinite(s->value)) put(o, "%.4g}", s->value);
        else put(o, "null}");
    }
    put(o, "]");
}

static void put_services(out_t *o, uint64_t now)
{
    if (!supervisor_up) {
        put(o, ",\"supervisor\":{\"up\":false},\"services\":[]");
        return;
    }
    double load_left = status.load_until_ns > now ? (double)(status.load_until_ns - now) / 1e6 : 0.0;
    put(o, ",\"supervisor\":{\"up\":true,\"fault_injection\":%s,\"load_remaining_ms\":%.0f},\"services\":[",
        status.fault_injection ? "true" : "false", load_left);
    for (unsigned i = 0; i < status.nservices && i < MD_STATUS_SERVICES; i++) {
        const md_status_service_t *s = &status.service[i];
        const char *state = s->state == MD_SERVICE_HEALTHY ? "healthy"
                          : s->state == MD_SERVICE_STARTING ? "starting" : "down";
        put(o, "%s{\"name\":", i ? "," : "");
        put_name(o, s->name, sizeof s->name);
        put(o, ",\"state\":\"%s\",\"priority\":%u,\"restarts\":%u,\"last_recovery_ms\":", state, s->priority, s->restarts);
        if (s->last_recovery_ms >= 0) put(o, "%.3f}", s->last_recovery_ms);
        else put(o, "null}");
    }
    put(o, "]");
}

/* Text from our own supervisor: printable ASCII only, quotes and backslashes dropped. */
static void put_text(out_t *o, const char *text, size_t max)
{
    put(o, "\"");
    for (size_t i = 0; i < max && text[i]; i++) {
        char c = text[i];
        if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\') put(o, "%c", c);
    }
    put(o, "\"");
}

/* What the supervisor did recently, oldest first, with how long ago. */
static void put_log(out_t *o, uint64_t now)
{
    if (!supervisor_up) return;
    put(o, ",\"log\":[");
    for (uint32_t i = 0; i < status.nlog && i < MD_STATUS_LOG; i++) {
        const md_status_log_t *l = &status.log[i];
        put(o, "%s{\"seq\":%u,\"ago_ms\":%.0f,\"text\":", i ? "," : "", l->seq,
            now > l->t_ns ? (double)(now - l->t_ns) / 1e6 : 0.0);
        put_text(o, l->text, sizeof l->text);
        put(o, "}");
    }
    put(o, "]");
}

static void put_recordings(out_t *o, uint64_t *listed)
{
    if (!recorder_up || *listed == recordings_generation) return;
    *listed = recordings_generation;
    put(o, ",\"recordings\":{\"total\":%u,\"items\":[", recordings.total);
    for (unsigned i = 0; i < recordings.n && i < MD_RECORDINGS; i++) {
        const md_recording_t *r = &recordings.item[i];
        put(o, "%s{\"id\":", i ? "," : "");
        put_name(o, r->id, sizeof r->id);
        put(o, ",\"started\":%llu,\"seconds\":%u,\"bytes\":%llu,\"active\":%s}", (unsigned long long)r->started_s,
            r->seconds, (unsigned long long)r->bytes, r->active ? "true" : "false");
    }
    put(o, "]}");
}

/* The samples of one curve between two positions of the shared ring. */
static void put_wave(out_t *o, const char *name, uint32_t signal, uint64_t from, uint64_t to, int reset)
{
    put(o, ",\"%s\":{\"reset\":%s,\"samples\":[", name, reset ? "true" : "false");
    for (int n = 0; from < to; from++) {
        const md_live_wave_t *w = &wave[from % WAVE_RING];
        if (w->signal != signal) continue;
        put(o, "%s[%.1f,", n++ ? "," : "", (double)w->timestamp_ns / 1e6);
        if (w->quality != MD_QUALITY_UNAVAILABLE && isfinite(w->value)) put(o, "%.3f]", w->value);
        else put(o, "null]");
    }
    put(o, "]}");
}

size_t feed_json(char *out, size_t size, uint64_t *cursor, unsigned backlog, uint64_t *listed)
{
    out_t o = { out, size, 0 };
    pthread_mutex_lock(&lock);
    uint64_t now = md_now_ns();
    put(&o, "{\"now_ms\":%.1f,", (double)now / 1e6);
    put_recorder(&o, now);
    put_services(&o, now);
    put_log(&o, now);
    put_recordings(&o, listed);

    uint64_t oldest = wave_head > WAVE_RING ? wave_head - WAVE_RING : 0;
    if (oldest < wave_base) oldest = wave_base;
    int reset = 0;
    if (*cursor > wave_head || *cursor < oldest) {
        *cursor = wave_head > backlog ? wave_head - backlog : 0;
        if (*cursor < oldest) *cursor = oldest;
        reset = 1;
    }
    uint64_t from = *cursor, to = recorder_up ? wave_head : from;
    if (to - from > WAVE_BATCH) to = from + WAVE_BATCH;
    put_wave(&o, "ecg", MD_SIGNAL_ECG_WAVEFORM, from, to, reset);
    put_wave(&o, "pleth", MD_SIGNAL_PLETH_WAVEFORM, from, to, reset);
    put(&o, "}");
    *cursor = to;
    pthread_mutex_unlock(&lock);
    return o.n < o.size ? o.n : 0;
}

int feed_fault(const md_fault_t *fault)
{
    md_msg_t msg = { .type = MD_MSG_FAULT };
    msg.u.fault = *fault;
    int rc = EHOSTUNREACH;
    pthread_mutex_lock(&command_lock);
    if (command_coid < 0) command_coid = md_bus_connect(MD_BUS_SUPERVISOR);
    if (command_coid >= 0) {
        rc = md_bus_call(command_coid, &msg, NULL, 0) == 0 ? 0 : errno;
        if (rc != 0 && rc != EPERM && rc != ENOENT && rc != EBUSY && rc != EINVAL) {
            md_bus_close(command_coid);
            command_coid = -1;
            rc = EHOSTUNREACH;
        }
    }
    pthread_mutex_unlock(&command_lock);
    return rc;
}

int feed_record(const md_record_cmd_t *cmd)
{
    md_msg_t msg = { .type = MD_MSG_RECORD };
    msg.u.record = *cmd;
    int rc = EHOSTUNREACH;
    pthread_mutex_lock(&command_lock);
    /* A connection kept from before may lead to a recorder that has since restarted: try a new one once. */
    for (int attempt = 0; attempt < 2 && rc == EHOSTUNREACH; attempt++) {
        if (record_coid < 0) record_coid = md_bus_connect(MD_BUS_RECORDER);
        if (record_coid < 0) break;
        rc = md_bus_call(record_coid, &msg, NULL, 0) == 0 ? 0 : errno;
        if (rc != 0 && rc != EPERM && rc != ENOENT && rc != EBUSY && rc != EALREADY && rc != EINVAL) {
            md_bus_close(record_coid);
            record_coid = -1;
            rc = EHOSTUNREACH;
        }
    }
    pthread_mutex_unlock(&command_lock);
    return rc;
}
