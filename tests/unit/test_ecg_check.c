/* The firmware's "is this an ECG" check (devices/ttgo-ecg/src/ecg_check.h), on synthetic signals.
 * With file names as arguments it also reports each capture of the board's serial lines, window by window. */
#include <stdio.h>
#include <string.h>

#include "../../devices/ttgo-ecg/src/ecg_check.h"

static int failures;
static void check(int ok, const char *what)
{
    if (!ok) { printf("FAIL: %s\n", what); failures++; }
}

static float noise(unsigned *seed)          /* -1 .. 1, repeatable */
{
    *seed = *seed * 1103515245u + 12345u;
    return (float)((*seed >> 8) & 0xffff) / 32768.0f - 1.0f;
}

/* Spikes of `mv` every `period` samples over a baseline with `hiss`. */
static void beats(float *x, int period, float mv, float hiss)
{
    unsigned seed = 7;
    for (int i = 0; i < ECG_CHECK_SAMPLES; i++) {
        int phase = i % period;
        float qrs = phase == 10 ? 0.5f : phase == 11 ? 1.0f : phase == 12 ? 0.4f : 0.0f;
        x[i] = mv * qrs + hiss * noise(&seed);
    }
}

static void synthetic(void)
{
    static float x[ECG_CHECK_SAMPLES];
    beats(x, 96, 0.4f, 0.005f);
    float bpm = ecg_check(x);
    check(bpm > 79 && bpm < 81, "regular beats every 0.75 s read as 80 BPM");

    unsigned seed = 3;
    for (int i = 0; i < ECG_CHECK_SAMPLES; i++) x[i] = 0.3f * noise(&seed);
    check(ecg_check(x) == 0, "noise is not an ECG");
    for (int i = 0; i < ECG_CHECK_SAMPLES; i++) x[i] = 0.002f * noise(&seed);
    check(ecg_check(x) == 0, "a flat line is not an ECG");
    for (int i = 0; i < ECG_CHECK_SAMPLES; i++) x[i] = 0.3f * sinf(2 * 3.14159265f * 5 * i / ECG_CHECK_RATE);
    check(ecg_check(x) == 0, "a sine wave is not an ECG");

    beats(x, 96, 0.4f, 0.005f);                 /* the same beats, unevenly spaced */
    memset(x + 200, 0, 60 * sizeof x[0]);
    x[205] = 0.4f; x[420] = 0.4f; x[560] = 0.4f;
    check(ecg_check(x) == 0, "uneven spikes are not read");
}

static void capture(const char *path)
{
    static float all[20000], window[ECG_CHECK_SAMPLES];
    int n = 0;
    char line[256];
    FILE *f = fopen(path, "r");
    if (!f) { check(0, path); return; }
    while (n < 20000 && fgets(line, sizeof line, f))
        if (sscanf(line, ">ecg_mV:%f", &all[n]) == 1) n++;
    fclose(f);
    int windows = 0, read = 0;
    float low = 999, high = 0;
    for (int a = 2 * ECG_CHECK_RATE; a + ECG_CHECK_SAMPLES <= n; a += ECG_CHECK_RATE) {
        memcpy(window, all + a, sizeof window);
        float bpm = ecg_check(window);
        windows++;
        if (bpm > 0) {
            read++;
            if (bpm < low) low = bpm;
            if (bpm > high) high = bpm;
        }
    }
    printf("%s: %d of %d windows read as ECG", path, read, windows);
    if (read) printf(", %.0f to %.0f BPM", low, high);
    printf("\n");
}

int main(int argc, char **argv)
{
    synthetic();
    for (int i = 1; i < argc; i++) capture(argv[i]);
    printf("%d failure(s)\n", failures);
    return failures != 0;
}
