/*
 * ECG adapter for the TTGO LoRa32 V1 + MikroE ECG 3 Click (MAX30003), firmware in
 * OneDrive/Documentos/PlatformIO/Projects/TTGO-LoRa32-V1. The board streams over USB serial at
 * 115200 baud, through the CP2102 bridge, to /dev/serusb1 on the QNX Pi (devc-serusb).
 *
 * Lines it sends (the firmware is the reference, not docs/protocols.md):
 *   >ecg_mV:<value>                       one sample per line, millivolts at the electrodes
 *   ecg=ok mode=electrodes ... leads=on|off|nocable ... bpm=<n>|--     status, once per second
 *   ecg=not found (INFO=0x...)            the chip did not answer
 *
 * Rules for this adapter:
 *  - A sample is GOOD only while the last status said leads=on. Otherwise it is UNAVAILABLE.
 *  - Heart rate is published only when the firmware reports a number. "--" publishes nothing.
 *  - Condition: chip not found = no sensor; cable unplugged = no cable; leads off = standby; leads on without a beat = bad signal.
 *  - The stream is a physical sensor, so simulated is always 0.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "meddesk/adapter.h"

#define ECG_MV_LIMIT 10.0
#define BPM_MIN 30.0
#define BPM_MAX 240.0

static int leads_on = 0;     /* last status line: leads=on. Starts unknown, so unavailable. */
static md_state_t condition = MD_STATE_STANDBY;     /* from the status line, once a second */

static md_state_t state(void) { return condition; }

static int parse(const char *line, md_measurement_t *out, int *simulated)
{
    *simulated = 0;

    if (!strncmp(line, ">ecg_mV:", 8)) {
        double mv;
        int end = 0;
        if (sscanf(line + 8, "%lf%n", &mv, &end) != 1 || line[8 + end] != '\0') return -1;
        if (!isfinite(mv) || mv < -ECG_MV_LIMIT || mv > ECG_MV_LIMIT) return -1;
        out[0].signal = MD_SIGNAL_ECG_WAVEFORM;
        out[0].value = mv;
        out[0].quality = leads_on ? MD_QUALITY_GOOD : MD_QUALITY_UNAVAILABLE;
        return 1;
    }

    if (!strcmp(line, "ecg=not found") || !strncmp(line, "ecg=not found ", 14)) {
        leads_on = 0;
        condition = MD_STATE_NO_SENSOR;
        return 0;
    }

    if (!strncmp(line, "ecg=ok ", 7)) {
        const char *leads = strstr(line, " leads=");
        const char *bpm = strstr(line, " bpm=");
        if (!leads || !bpm) return -1;
        int unplugged = !strncmp(leads + 7, "nocable", 7);
        if (!strncmp(leads + 7, "on ", 3) || !strcmp(leads + 7, "on")) leads_on = 1;
        else if (!strncmp(leads + 7, "off", 3) || unplugged) leads_on = 0;
        else return -1;

        /* The firmware sends "--" when it has no valid beat. Publish nothing in that case. */
        if (!leads_on || !strncmp(bpm + 5, "--", 2)) {
            condition = unplugged ? MD_STATE_NO_CABLE : leads_on ? MD_STATE_BAD_SIGNAL : MD_STATE_STANDBY;
            return 0;
        }
        char *end = NULL;
        double hr = strtod(bpm + 5, &end);
        if (end == bpm + 5 || !isfinite(hr) || hr < BPM_MIN || hr > BPM_MAX) return -1;
        condition = MD_STATE_OK;
        out[0].signal = MD_SIGNAL_HEART_RATE;
        out[0].value = hr;
        out[0].quality = MD_QUALITY_GOOD;
        return 1;
    }

    return -1;
}

#ifndef MEDDESK_ECG_NO_MAIN
int main(int argc, char **argv)
{
    static const md_adapter_def_t def = {
        "ecg", MD_TRANSPORT_SERIAL, 2, { MD_SIGNAL_ECG_WAVEFORM, MD_SIGNAL_HEART_RATE }, parse, state
    };
    return md_adapter_run(&def, argc, argv);
}
#endif
