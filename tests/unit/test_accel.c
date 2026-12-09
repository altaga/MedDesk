/* Unit test of the wearable line parser (services/adapters/accel/accel.c). Runs on any host. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define MEDDESK_ACCEL_NO_MAIN
#include "../../services/adapters/accel/accel.c"

int main(void)
{
    md_measurement_t m[8];
    int sim = 1;

    assert(parse("MDDEV1 ACC 1 0.01 -0.02 0.99", m, &sim) == 3 && sim == 0);
    assert(m[2].signal == MD_SIGNAL_ACCEL_Z && state() == MD_STATE_OK);

    assert(parse("MDDEV1 MODEL 2 12.5 80.0 5.0 2.5", m, &sim) == 4);
    assert(m[0].signal == MD_SIGNAL_MODEL_BASELINE && m[0].value == 12.5 && m[0].quality == MD_QUALITY_GOOD);
    assert(m[1].signal == MD_SIGNAL_MODEL_BICEP_CURL && m[1].value == 80.0);
    assert(m[3].signal == MD_SIGNAL_MODEL_LATERAL_RAISE && m[3].value == 2.5);

    assert(parse("MDDEV1 MODEL 3 101 0 0 0", m, &sim) == -1);
    assert(parse("MDDEV1 MODEL 3 -1 0 0 0", m, &sim) == -1);
    assert(parse("MDDEV1 MODEL 3 nan 0 0 0", m, &sim) == -1);
    assert(parse("MDDEV1 MODEL 3 25 25 25", m, &sim) == -1);
    assert(parse("MDDEV1 MODEL 3 25 25 25 25 junk", m, &sim) == -1);

    assert(parse("MDDEV1 ACC-NOSENSOR 6", m, &sim) == 0 && state() == MD_STATE_NO_SENSOR);

    puts("test_accel: OK");
    return 0;
}
