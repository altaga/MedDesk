#ifndef MEDDESK_ADAPTER_H
#define MEDDESK_ADAPTER_H

/* Runtime shared by adapters. Each adapter executable supplies one md_adapter_def_t. */

#include "meddesk/measurement.h"

typedef enum md_transport { MD_TRANSPORT_TCP, MD_TRANSPORT_UDP, MD_TRANSPORT_MQTT, MD_TRANSPORT_SERIAL } md_transport_t;

typedef struct md_adapter_def {
    const char *name;
    md_transport_t transport;
    int nsignals;
    md_signal_t signals[3];
    /*
     * Parses one protocol line. Returns the number of measurements written to out (value, signal,
     * quality), 0 for a valid identity line, or -1 to reject. Sets *simulated from the identity.
     */
    int (*parse)(const char *line, md_measurement_t *out, int *simulated);
} md_adapter_def_t;

int md_adapter_run(const md_adapter_def_t *def, int argc, char **argv);

#endif /* MEDDESK_ADAPTER_H */
