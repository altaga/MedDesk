/* Unit test of the ECG 3 Click line parser (services/adapters/ecg/ecg.c). Runs on any host. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define MEDDESK_ECG_NO_MAIN
#include "../../services/adapters/ecg/ecg.c"

/* md_adapter_run is provided by the QNX adapter runtime; the parser test does not need it. */
int md_adapter_run(const md_adapter_def_t *def, int argc, char **argv)
{
    (void)def;
    (void)argc;
    (void)argv;
    return 0;
}

static int run(const char *line, md_measurement_t *out, int *simulated)
{
    return parse(line, out, simulated);
}

int main(void)
{
    md_measurement_t m[2];
    int sim = 1;

    /* Before any status line, samples are unavailable, not good. */
    assert(run(">ecg_mV:-0.0172", m, &sim) == 1);
    assert(m[0].signal == MD_SIGNAL_ECG_WAVEFORM);
    assert(m[0].quality == MD_QUALITY_UNAVAILABLE);
    assert(sim == 0);

    /* Leads off (no electrodes): no heart rate, and the status says so. */
    const char *off = "ecg=ok mode=electrodes samples/s=122 int=7 pll=locked leads=off min=-0.048 max=0.003 overflows=0 bpm=--";
    assert(run(off, m, &sim) == 0);
    assert(state() == MD_STATE_STANDBY);
    assert(run(">ecg_mV:0.0021", m, &sim) == 1);
    assert(m[0].quality == MD_QUALITY_UNAVAILABLE);

    /* Leads on, no valid beat yet: samples good, still no heart rate. */
    const char *on_nobeat = "ecg=ok mode=electrodes samples/s=138 int=8 pll=locked leads=on min=-0.049 max=0.010 overflows=0 bpm=--";
    assert(run(on_nobeat, m, &sim) == 0);
    assert(state() == MD_STATE_BAD_SIGNAL);
    assert(run(">ecg_mV:0.4500", m, &sim) == 1);
    assert(m[0].quality == MD_QUALITY_GOOD);
    assert(m[0].value > 0.44 && m[0].value < 0.46);

    /* Leads on with a beat: heart rate published from the firmware's number. */
    const char *on_beat = "ecg=ok mode=electrodes samples/s=138 int=8 pll=locked leads=on min=-0.1 max=1.2 overflows=0 bpm=72";
    assert(run(on_beat, m, &sim) == 1);
    assert(state() == MD_STATE_OK);
    assert(m[0].signal == MD_SIGNAL_HEART_RATE);
    assert(m[0].value == 72.0);
    assert(m[0].quality == MD_QUALITY_GOOD);

    /* Garbage and out-of-range values are rejected, never turned into data. */
    assert(run(">ecg_mV:nan", m, &sim) == -1);
    assert(run(">ecg_mV:99", m, &sim) == -1);
    assert(run(">ecg_mV:0.1 trailing", m, &sim) == -1);
    assert(run("ecg=ok leads=on bpm=5", m, &sim) == -1);
    assert(run("random text", m, &sim) == -1);

    /* Chip not answering: nothing is published, and later samples are unavailable. */
    assert(run("ecg=not found (INFO=0x000000)", m, &sim) == 0);
    assert(state() == MD_STATE_NO_SENSOR);

    assert(run("ecg=ok mode=electrodes leads=nocable min=-0.2 max=0.3 bpm=-- loff=9", m, &sim) == 0);
    assert(state() == MD_STATE_NO_CABLE);
    assert(run(">ecg_mV:0.1", m, &sim) == 1 && m[0].quality == MD_QUALITY_UNAVAILABLE);
    assert(run(">ecg_mV:0.1", m, &sim) == 1);
    assert(m[0].quality == MD_QUALITY_UNAVAILABLE);

    puts("test_ecg: ok");
    return 0;
}
