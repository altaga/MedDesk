/* SpO2 adapter, MDSIM1 protocol over TCP (docs/protocols.md). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "meddesk/adapter.h"

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    unsigned long long seq;
    double pct;
    int end = 0;
    if (!strcmp(line, "HELLO MDSIM1 spo2 simulated=1")) {
        *simulated = 1;
        return 0;
    }
    if (!*simulated) return -1;
    if (sscanf(line, "SPO2 %llu %lf%n", &seq, &pct, &end) != 2 || line[end] != '\0') return -1;
    if (!isfinite(pct) || pct < 0.0 || pct > 100.0) return -1;
    out[0].signal = MD_SIGNAL_SPO2;
    out[0].value = pct;
    out[0].quality = MD_QUALITY_GOOD;
    return 1;
}

int main(int argc, char **argv)
{
    static const md_adapter_def_t def = { "spo2", MD_TRANSPORT_TCP, 1, { MD_SIGNAL_SPO2 }, parse };
    return md_adapter_run(&def, argc, argv);
}
