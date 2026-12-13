/*
 * SpO2 adapter for the TTGO LoRa32 V1 + MAX30100 board (firmware in devices/ttgo-spo2/src/main.cpp). The board
 * streams over USB serial at 115200 baud, through the CP2102 bridge, to /dev/serusbN on the QNX Pi.
 *
 * Lines it sends (the firmware is the reference):
 *   SpO2=<pct> R=<ratio> PI=<pi>% IR=<n> RED=<n> [<status>]     valid reading, once per second
 *   SpO2=-- IR=<n> RED=<n> [<status>]                           no valid reading (no finger, weak...)
 *   P=<n>                                                       pulse curve, 50 per second
 *   [scan ...], [max30100] ..., [oled] ..., === ... ===          boot information
 *
 * Rules for this adapter:
 *  - SpO2 is published only when the firmware reports a number. "--" publishes nothing, so the stream
 *    goes unavailable after --stale-ms instead of showing an old value.
 *  - The first MIN_STREAK - 1 numbers in a row are held back. Observed on the Pi: the board reported
 *    84.9 % with no finger on the sensor, from the transient at start-up. The firmware computes over a
 *    3 s window once a second, so one transient can appear in at most three consecutive numbers.
 *  - The pulse curve is published only while the number is, so that start-up noise never looks like a pulse.
 *  - The firmware's SpO2 is an uncalibrated estimate (110 - 25 R); it is not a clinical measurement.
 *  - The stream is a physical sensor, so simulated is always 0.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "meddesk/adapter.h"

#define MIN_STREAK 4
#define PLETH_LIMIT 65535.0     /* the sensor reads 16 bits */

static int streak;      /* valid numbers in a row since the last "--" or board restart */
static md_state_t condition = MD_STATE_STANDBY;

static md_state_t state(void) { return condition; }

/* What the firmware says, in brackets, about a line without a reading. */
static md_state_t without_reading(const char *line)
{
    if (strstr(line, "[Sin sensor]")) return MD_STATE_NO_SENSOR;
    if (strstr(line, "[Pon el dedo]")) return MD_STATE_STANDBY;
    return MD_STATE_BAD_SIGNAL;         /* weak, saturated or out of range */
}

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    *simulated = 0;

    if (!strncmp(line, "SpO2=", 5)) {
        if (!strncmp(line + 5, "--", 2)) {
            streak = 0;
            condition = without_reading(line);
            return 0;
        }
        char *end = NULL;
        double pct = strtod(line + 5, &end);
        if (end == line + 5 || *end != ' ' || !isfinite(pct) || pct < 50.0 || pct > 100.0) return -1;
        if (!strstr(end, " R=") || !strstr(end, " IR=") || !strstr(end, " RED=")) return -1;
        if (streak < MIN_STREAK) streak++;
        if (streak < MIN_STREAK) {
            condition = MD_STATE_STANDBY;       /* still acquiring */
            return 0;
        }
        condition = MD_STATE_OK;
        out[0].signal = MD_SIGNAL_SPO2;
        out[0].value = pct;
        out[0].quality = MD_QUALITY_GOOD;
        return 1;
    }

    if (!strncmp(line, "P=", 2)) {
        char *end = NULL;
        double v = strtod(line + 2, &end);
        if (end == line + 2 || *end != '\0' || !isfinite(v) || fabs(v) > PLETH_LIMIT) return -1;
        if (streak < MIN_STREAK) return 0;
        out[0].signal = MD_SIGNAL_PLETH_WAVEFORM;
        out[0].value = v;
        out[0].quality = MD_QUALITY_GOOD;
        return 1;
    }

    /* Boot information and blank lines carry no measurement. Boot information means a new start. */
    if (line[0] == '[' || !strncmp(line, "===", 3)) {
        streak = 0;
        if (!strncmp(line, "[max30100] no response", 22)) condition = MD_STATE_NO_SENSOR;
        return 0;
    }
    if (line[0] == '\0') return 0;

    return -1;
}

#ifndef MEDDESK_SPO2_NO_MAIN
int main(int argc, char **argv)
{
    static const md_adapter_def_t def = { "spo2", MD_TRANSPORT_SERIAL, 2, { MD_SIGNAL_SPO2, MD_SIGNAL_PLETH_WAVEFORM }, parse, state };
    return md_adapter_run(&def, argc, argv);
}
#endif
