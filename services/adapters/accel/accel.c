/* Accelerometer adapter: MDDEV1 lines carried over MQTT (docs/protocols.md). */
#include <math.h>
#include <stdio.h>
#include "meddesk/adapter.h"

#define MAX_G 16.0
#define CLASSES 4                  /* of the wearable's movement model */

static md_state_t condition = MD_STATE_STANDBY;     /* until the first line */

static md_state_t state(void) { return condition; }

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    unsigned long long seq;
    double g[3];
    int end = 0;
    /* The instrument is there but its accelerometer gives nothing. */
    if (sscanf(line, "MDDEV1 ACC-NOSENSOR %llu%n", &seq, &end) == 1 && line[end] == '\0') {
        condition = MD_STATE_NO_SENSOR;
        return 0;
    }
    /* The movement model's raw output, one percentage per class. */
    double pct[CLASSES];
    end = 0;
    if (sscanf(line, "MDDEV1 MODEL %llu %lf %lf %lf %lf%n", &seq, &pct[0], &pct[1], &pct[2], &pct[3], &end) == 5
        && line[end] == '\0') {
        for (int i = 0; i < CLASSES; i++) {
            if (!isfinite(pct[i]) || pct[i] < 0.0 || pct[i] > 100.0) return -1;
            out[i].signal = (md_signal_t)(MD_SIGNAL_MODEL_BASELINE + i);
            out[i].value = pct[i];
            out[i].quality = MD_QUALITY_GOOD;
        }
        *simulated = 0;
        condition = MD_STATE_OK;
        return CLASSES;
    }
    end = 0;
    if (sscanf(line, "MDDEV1 ACC %llu %lf %lf %lf%n", &seq, &g[0], &g[1], &g[2], &end) != 4 || line[end] != '\0')
        return -1;
    for (int i = 0; i < 3; i++) {
        if (!isfinite(g[i]) || fabs(g[i]) > MAX_G) return -1;
        out[i].signal = (md_signal_t)(MD_SIGNAL_ACCEL_X + i);
        out[i].value = g[i];
        out[i].quality = MD_QUALITY_GOOD;
    }
    *simulated = 0;                 /* the identity is in every line: this is a physical sensor */
    condition = MD_STATE_OK;
    return 3;
}

#ifndef MEDDESK_ACCEL_NO_MAIN
int main(int argc, char **argv)
{
    static const md_adapter_def_t def = { "accel", MD_TRANSPORT_MQTT, 7,
        { MD_SIGNAL_ACCEL_X, MD_SIGNAL_ACCEL_Y, MD_SIGNAL_ACCEL_Z, MD_SIGNAL_MODEL_BASELINE,
          MD_SIGNAL_MODEL_BICEP_CURL, MD_SIGNAL_MODEL_ELBOW_FLEXION, MD_SIGNAL_MODEL_LATERAL_RAISE }, parse, state };
    return md_adapter_run(&def, argc, argv);
}
#endif
