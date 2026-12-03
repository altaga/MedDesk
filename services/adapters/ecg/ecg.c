/* ECG adapter, MDSIM1 protocol over TCP (docs/protocols.md). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "meddesk/adapter.h"

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    unsigned long long seq;
    double mv, hr;
    int end = 0;
    if (!strcmp(line, "HELLO MDSIM1 ecg simulated=1")) {
        *simulated = 1;
        return 0;
    }
    if (!*simulated) return -1;     /* nothing is accepted before a known identity */
    if (sscanf(line, "ECG %llu %lf %lf%n", &seq, &mv, &hr, &end) != 3 || line[end] != '\0') return -1;
    if (!isfinite(mv) || !isfinite(hr) || mv < -10.0 || mv > 10.0 || hr < 0.0 || hr > 350.0) return -1;
    out[0].signal = MD_SIGNAL_ECG_WAVEFORM;
    out[0].value = mv;
    out[0].quality = MD_QUALITY_GOOD;
    out[1].signal = MD_SIGNAL_HEART_RATE;
    out[1].value = hr;
    out[1].quality = MD_QUALITY_GOOD;
    return 2;
}

int main(int argc, char **argv)
{
    static const md_adapter_def_t def = {
        "ecg", MD_TRANSPORT_TCP, 2, { MD_SIGNAL_ECG_WAVEFORM, MD_SIGNAL_HEART_RATE }, parse
    };
    return md_adapter_run(&def, argc, argv);
}
