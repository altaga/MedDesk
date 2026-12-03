/* The recorder must mark a silent stream unavailable exactly once, and only after its limit. */
#include <stdio.h>
#include <string.h>
#include "hub.h"

#define MS 1000000ull
#define GRACE (500 * MS)
#define T0 (1000000 * MS)

static int failures;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

static void hello(uint32_t device, uint32_t stale_ms)
{
    md_hello_t h = { .device_id = device, .stale_ms = stale_ms };
    hub_hello(&h);
}

static void sample(uint32_t device, md_signal_t signal, md_quality_t quality, uint64_t at)
{
    md_measurement_t m = { .timestamp_ns = at, .device_id = device, .signal = signal, .value = 1.0,
                           .quality = quality };
    hub_measurement(&m);
}

int main(void)
{
    md_measurement_t out[16];
    hub_init(1);
    check(hub_expire(T0, GRACE, out, 16) == 0, "nothing to mark before any data");

    hello(1, 1500);
    hello(2, 2500);
    sample(1, MD_SIGNAL_ECG_WAVEFORM, MD_QUALITY_GOOD, T0);
    sample(1, MD_SIGNAL_HEART_RATE, MD_QUALITY_GOOD, T0);
    sample(2, MD_SIGNAL_SPO2, MD_QUALITY_GOOD, T0);

    check(hub_expire(T0 + 2000 * MS, GRACE, out, 16) == 0, "not marked up to limit plus grace");
    unsigned n = hub_expire(T0 + 2001 * MS, GRACE, out, 16);
    check(n == 2, "both signals of the silent device marked, the other device left alone");
    for (unsigned i = 0; i < n; i++) {
        check(out[i].device_id == 1, "mark belongs to the silent device");
        check(out[i].quality == MD_QUALITY_UNAVAILABLE, "mark says unavailable");
        check(out[i].timestamp_ns == T0 + 2001 * MS, "mark is dated when it was made");
    }
    check(hub_expire(T0 + 2002 * MS, GRACE, out, 16) == 0, "marked only once");

    /* The adapter of device 2 reports its own silence: the recorder must not add a second mark. */
    sample(2, MD_SIGNAL_SPO2, MD_QUALITY_UNAVAILABLE, T0 + 2500 * MS);
    check(hub_expire(T0 + 60000 * MS, GRACE, out, 16) == 0, "an already unavailable stream is not marked");

    /* A stream that came back can be marked again. */
    sample(2, MD_SIGNAL_SPO2, MD_QUALITY_GOOD, T0 + 61000 * MS);
    check(hub_expire(T0 + 63000 * MS, GRACE, out, 16) == 0, "device 2 keeps its own, longer limit");
    check(hub_expire(T0 + 64001 * MS, GRACE, out, 16) == 1, "marked again after returning");

    /* No room for every mark: the rest follow on the next call. */
    sample(1, MD_SIGNAL_ECG_WAVEFORM, MD_QUALITY_GOOD, T0 + 70000 * MS);
    sample(1, MD_SIGNAL_HEART_RATE, MD_QUALITY_GOOD, T0 + 70000 * MS);
    check(hub_expire(T0 + 80000 * MS, GRACE, out, 1) == 1, "respects the output size");
    check(hub_expire(T0 + 80000 * MS, GRACE, out, 1) == 1, "the remaining stream follows");
    check(hub_expire(T0 + 80000 * MS, GRACE, out, 1) == 0, "then nothing is left");

    /* The live view agrees: no value of an expired stream is current. */
    static md_live_reply_t reply;
    md_live_query_t query = { 0, 0 };
    hub_snapshot(&query, T0 + 80000 * MS, &reply);
    for (unsigned i = 0; i < reply.nsignals; i++)
        check(reply.signal[i].quality == MD_QUALITY_UNAVAILABLE, "snapshot reports unavailable");
    check(reply.nwave > 0 && reply.wave[reply.nwave - 1].quality == MD_QUALITY_UNAVAILABLE,
          "the ECG trace ends in a gap");

    printf("%d failure(s)\n", failures);
    return failures != 0;
}
