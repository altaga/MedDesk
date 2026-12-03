/* Blood pressure adapter, MDSIM1 protocol over UDP: every datagram carries its identity. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "meddesk/adapter.h"

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    unsigned long long seq;
    double sys, dia;
    int end = 0;
    if (sscanf(line, "MDSIM1 BP simulated=1 %llu %lf %lf%n", &seq, &sys, &dia, &end) != 3 || line[end] != '\0')
        return -1;
    if (!isfinite(sys) || !isfinite(dia) || sys < 30.0 || sys > 300.0 || dia < 10.0 || dia > 200.0 || dia >= sys)
        return -1;
    *simulated = 1;
    out[0].signal = MD_SIGNAL_NIBP_SYSTOLIC;
    out[0].value = sys;
    out[0].quality = MD_QUALITY_GOOD;
    out[1].signal = MD_SIGNAL_NIBP_DIASTOLIC;
    out[1].value = dia;
    out[1].quality = MD_QUALITY_GOOD;
    return 2;
}

int main(int argc, char **argv)
{
    static const md_adapter_def_t def = {
        "bp", MD_TRANSPORT_UDP, 2, { MD_SIGNAL_NIBP_SYSTOLIC, MD_SIGNAL_NIBP_DIASTOLIC }, parse
    };
    return md_adapter_run(&def, argc, argv);
}
