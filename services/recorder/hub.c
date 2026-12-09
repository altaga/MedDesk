#include "hub.h"

#include <string.h>

#define WAVE_RING 4096u                 /* ECG 250/s and pulse 50/s share it: about 13 s */
#define WAVE_BACKLOG 2048u              /* what a new reader receives first */
#define DEFAULT_STALE_MS 2000u
#define STATE_LIMIT_NS 3000000000ull    /* an adapter reports every second */

static uint64_t instance_id;
static md_live_device_t device[MD_LIVE_DEVICES];
static uint32_t device_stale_ms[MD_LIVE_DEVICES];
static unsigned ndevices;
static md_live_signal_t latest[MD_LIVE_SIGNALS];
static unsigned nsignals;
static md_live_wave_t wave[WAVE_RING];
static uint64_t wave_head;
static md_live_state_t state[MD_LIVE_DEVICES];
static uint64_t state_ns[MD_LIVE_DEVICES];
static unsigned nstates;

void hub_init(uint64_t instance)
{
    instance_id = instance;
}

static int find_device(uint32_t id)
{
    for (unsigned i = 0; i < ndevices; i++)
        if (device[i].id == id) return (int)i;
    return -1;
}

void hub_hello(const md_hello_t *h)
{
    int i = find_device(h->device_id);
    if (i < 0) {
        if (ndevices == MD_LIVE_DEVICES) return;
        i = (int)ndevices++;
    }
    device[i].id = h->device_id;
    device[i].simulated = h->simulated;
    memcpy(device[i].name, h->name, sizeof device[i].name);
    device[i].name[sizeof device[i].name - 1] = '\0';
    device_stale_ms[i] = h->stale_ms ? h->stale_ms : DEFAULT_STALE_MS;
}

void hub_state(const md_live_state_t *s, uint64_t now_ns)
{
    unsigned i = 0;
    while (i < nstates && state[i].device_id != s->device_id) i++;
    if (i == nstates) {
        if (nstates == MD_LIVE_DEVICES) return;
        nstates++;
    }
    state[i] = *s;
    state[i].name[sizeof state[i].name - 1] = '\0';
    state_ns[i] = now_ns;
}

void hub_measurement(const md_measurement_t *m)
{
    if (m->signal == MD_SIGNAL_ECG_WAVEFORM || m->signal == MD_SIGNAL_PLETH_WAVEFORM) {
        md_live_wave_t *w = &wave[wave_head++ % WAVE_RING];
        w->timestamp_ns = m->timestamp_ns;
        w->value = (float)m->value;
        w->quality = (uint32_t)m->quality;
        w->signal = (uint32_t)m->signal;
    }
    md_live_signal_t *s = NULL;
    for (unsigned i = 0; i < nsignals; i++)
        if (latest[i].device_id == m->device_id && latest[i].signal == (uint32_t)m->signal) s = &latest[i];
    if (!s) {
        if (nsignals == MD_LIVE_SIGNALS) return;
        s = &latest[nsignals++];
        s->device_id = m->device_id;
        s->signal = (uint32_t)m->signal;
    }
    s->quality = (uint32_t)m->quality;
    s->value = m->value;
    s->timestamp_ns = m->timestamp_ns;
}

/* How long a stream of this device may stay silent before its last value stops being current. */
static uint64_t limit_ns(uint32_t device_id)
{
    int d = find_device(device_id);
    return (uint64_t)(d < 0 ? DEFAULT_STALE_MS : device_stale_ms[d]) * 1000000ull;
}

static int older_than(const md_live_signal_t *s, uint64_t now_ns, uint64_t age_ns)
{
    return now_ns > s->timestamp_ns && now_ns - s->timestamp_ns > age_ns;
}

unsigned hub_expire(uint64_t now_ns, uint64_t grace_ns, md_measurement_t *out, unsigned max)
{
    unsigned n = 0;
    for (unsigned i = 0; i < nsignals && n < max; i++) {
        const md_live_signal_t *s = &latest[i];
        if (s->quality == MD_QUALITY_UNAVAILABLE || !older_than(s, now_ns, limit_ns(s->device_id) + grace_ns))
            continue;
        md_measurement_t mark = { .timestamp_ns = now_ns, .device_id = s->device_id,
                                  .signal = (md_signal_t)s->signal, .quality = MD_QUALITY_UNAVAILABLE };
        hub_measurement(&mark);
        out[n++] = mark;
    }
    return n;
}

void hub_snapshot(const md_live_query_t *q, uint64_t now_ns, md_live_reply_t *r)
{
    memset(r, 0, sizeof *r);
    r->instance = instance_id;
    r->now_ns = now_ns;
    r->ndevices = ndevices;
    memcpy(r->device, device, ndevices * sizeof device[0]);
    r->nstates = nstates;
    for (unsigned i = 0; i < nstates; i++) {
        r->state[i] = state[i];
        /* A dead adapter's last word must not stand. */
        if (now_ns > state_ns[i] && now_ns - state_ns[i] > STATE_LIMIT_NS) r->state[i].state = MD_STATE_UNKNOWN;
    }
    r->nsignals = nsignals;
    memcpy(r->signal, latest, nsignals * sizeof latest[0]);
    for (unsigned i = 0; i < nsignals; i++) {
        md_live_signal_t *s = &r->signal[i];
        /* An adapter that died cannot announce it: age alone makes its values unavailable. */
        if (older_than(s, now_ns, limit_ns(s->device_id))) s->quality = MD_QUALITY_UNAVAILABLE;
    }
    uint64_t oldest = wave_head > WAVE_BACKLOG ? wave_head - WAVE_BACKLOG : 0;
    uint64_t cursor = q->cursor;
    if (q->instance != instance_id || cursor > wave_head || cursor < oldest) {
        cursor = oldest;
        r->reset = 1;
    }
    while (cursor < wave_head && r->nwave < MD_LIVE_WAVE)
        r->wave[r->nwave++] = wave[cursor++ % WAVE_RING];
    r->next_cursor = cursor;
}
