/* Accelerometer adapter: MDDEV1 lines carried over MQTT (docs/protocols.md). */
#include <math.h>
#include <stdio.h>
#include "meddesk/adapter.h"

#define MAX_G 16.0

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    unsigned long long seq;
    double g[3];
    int end = 0;
    if (sscanf(line, "MDDEV1 ACC %llu %lf %lf %lf%n", &seq, &g[0], &g[1], &g[2], &end) != 4 || line[end] != '\0')
        return -1;
    for (int i = 0; i < 3; i++) {
        if (!isfinite(g[i]) || fabs(g[i]) > MAX_G) return -1;
        out[i].signal = (md_signal_t)(MD_SIGNAL_ACCEL_X + i);
        out[i].value = g[i];
        out[i].quality = MD_QUALITY_GOOD;
    }
    *simulated = 0;                 /* the identity is in every line: this is a physical sensor */
    return 3;
}

int main(int argc, char **argv)
{
    static const md_adapter_def_t def = { "accel", MD_TRANSPORT_MQTT, 3,
        { MD_SIGNAL_ACCEL_X, MD_SIGNAL_ACCEL_Y, MD_SIGNAL_ACCEL_Z }, parse };
    return md_adapter_run(&def, argc, argv);
}
