/* Unit test of the MAX30100 SpO2 line parser (services/adapters/spo2/spo2.c). Runs on any host. */
#include <assert.h>
#include <stdio.h>

#define MEDDESK_SPO2_NO_MAIN
#include "../../services/adapters/spo2/spo2.c"

int md_adapter_run(const md_adapter_def_t *def, int argc, char **argv)
{
    (void)def;
    (void)argc;
    (void)argv;
    return 0;
}

int main(void)
{
    md_measurement_t m[1];
    int sim = 1;

    const char *good = "SpO2=97.4 R=0.51 PI=1.83% IR=48211 RED=39120 [Midiendo]";
    const char *none = "SpO2=-- IR=7430 RED=9108 [Senal debil]";

    /* Up to three numbers in a row (a start-up transient) publish nothing. */
    for (int i = 0; i < 3; i++) assert(parse(good, m, &sim) == 0);
    assert(parse(none, m, &sim) == 0);
    for (int i = 0; i < 3; i++) assert(parse(good, m, &sim) == 0);
    assert(parse("[max30100] PART_ID=0x11 REV_ID=0x05", m, &sim) == 0);
    for (int i = 0; i < 3; i++) assert(parse(good, m, &sim) == 0);

    /* The fourth in a row, and the ones after it, are published. */
    assert(parse(good, m, &sim) == 1);
    assert(parse(good, m, &sim) == 1);
    assert(m[0].signal == MD_SIGNAL_SPO2);
    assert(m[0].value > 97.39 && m[0].value < 97.41);
    assert(m[0].quality == MD_QUALITY_GOOD);
    assert(sim == 0);

    /* The pulse curve flows only while the number does. */
    assert(parse("P=-212", m, &sim) == 1);
    assert(m[0].signal == MD_SIGNAL_PLETH_WAVEFORM && m[0].value == -212.0 && m[0].quality == MD_QUALITY_GOOD);
    assert(parse("P=", m, &sim) == -1);
    assert(parse("P=12x", m, &sim) == -1);
    assert(parse("P=70000", m, &sim) == -1);
    assert(parse("P=nan", m, &sim) == -1);
    assert(parse(none, m, &sim) == 0);
    assert(parse("P=40", m, &sim) == 0);

    /* No valid reading: nothing is published. */
    assert(parse("SpO2=-- IR=1203 RED=988 [Pon el dedo]", m, &sim) == 0);
    assert(parse("SpO2=-- IR=48000 RED=39000 [Senal debil]", m, &sim) == 0);

    /* Boot information and blank lines are not measurements and not errors. */
    assert(parse("", m, &sim) == 0);
    assert(parse("=== MAX30100 SpO2 + OLED (TTGO LoRa32 V1) ===", m, &sim) == 0);
    assert(parse("[max30100] PART_ID=0x11 REV_ID=0x05", m, &sim) == 0);
    assert(parse("[scan oled] device at 0x3C", m, &sim) == 0);

    /* Garbage and out-of-range values are rejected. */
    assert(parse("SpO2=120.0 R=0.1 PI=1.0% IR=1 RED=1 [Midiendo]", m, &sim) == -1);
    assert(parse("SpO2=nan R=0.1 PI=1.0% IR=1 RED=1 [Midiendo]", m, &sim) == -1);
    assert(parse("SpO2=97.0", m, &sim) == -1);
    assert(parse("SPO2 1 97", m, &sim) == -1);
    assert(parse("random", m, &sim) == -1);

    /* Condition of the instrument, from what the board says. */
    assert(parse("SpO2=-- IR=0 RED=0 [Sin sensor]", m, &sim) == 0 && state() == MD_STATE_NO_SENSOR);
    assert(parse("SpO2=-- IR=1203 RED=988 [Pon el dedo]", m, &sim) == 0 && state() == MD_STATE_STANDBY);
    assert(parse(none, m, &sim) == 0 && state() == MD_STATE_BAD_SIGNAL);
    assert(parse("[max30100] no response at 0x57", m, &sim) == 0 && state() == MD_STATE_NO_SENSOR);
    for (int i = 0; i < 3; i++) assert(parse(good, m, &sim) == 0 && state() == MD_STATE_STANDBY);
    assert(parse(good, m, &sim) == 1 && state() == MD_STATE_OK);

    puts("test_spo2: ok");
    return 0;
}
