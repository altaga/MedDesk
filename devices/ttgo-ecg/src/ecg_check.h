// Is this window an ECG that can be read? Plain C, so the gateway's compiler can test it on captures
// (tests/unit/test_ecg_check.c).
//
// Why not the chip: with dry copper electrodes the MAX30003's lead-off detector said "off" while they were
// worn and "on" while they lay on the table, and its R-to-R detector then reported 32 to 52 BPM from noise.
// An ECG is told from that noise by the signal itself: beats stand out of a quiet line, evenly spaced.
// The limits come from captures of one person with those electrodes. This is not a diagnostic detector: a
// very irregular rhythm would be shown as unreadable.
#pragma once
#include <math.h>
#include <stdlib.h>

#define ECG_CHECK_RATE 128
#define ECG_CHECK_SAMPLES (5 * ECG_CHECK_RATE)

#define ECG_CHECK_MIN_MV 0.08f        // beats smaller than this: flat line
#define ECG_CHECK_QUIET_RATIO 0.15f   // 60 % of the samples stay this close to the baseline, of the peaks
#define ECG_CHECK_SPREAD 0.35f        // longest minus shortest beat interval, of the median one

static inline int ecg_check_compare(const void *a, const void *b) {
  const float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y);
}

// x: the last ECG_CHECK_SAMPLES samples in mV, oldest first. Returns the heart rate, or 0 if unreadable.
static inline float ecg_check(const float *x) {
  static float sorted[ECG_CHECK_SAMPLES], energy[ECG_CHECK_SAMPLES];
  const int n = ECG_CHECK_SAMPLES;
  int i;

  for (i = 0; i < n; i++) sorted[i] = x[i];
  qsort(sorted, n, sizeof sorted[0], ecg_check_compare);
  const float baseline = sorted[n / 2];
  for (i = 0; i < n; i++) sorted[i] = fabsf(x[i] - baseline);
  qsort(sorted, n, sizeof sorted[0], ecg_check_compare);
  const float quiet = sorted[(n - 1) * 60 / 100], peak = sorted[(n - 1) * 99 / 100];
  if (peak < ECG_CHECK_MIN_MV || quiet > ECG_CHECK_QUIET_RATIO * peak) return 0;

  // Beats: the steepest slopes, at least 0.3 s apart.
  energy[0] = 0;
  for (i = 1; i < n; i++) energy[i] = (x[i] - x[i - 1]) * (x[i] - x[i - 1]);
  for (i = 0; i < n; i++) sorted[i] = energy[i];
  qsort(sorted, n, sizeof sorted[0], ecg_check_compare);
  const float threshold = 0.35f * sorted[(n - 1) * 995 / 1000];

  float interval[24];
  int beats = 0, intervals = 0, last = -1000, previous = 0;
  for (i = 0; i < n; i++) {
    if (energy[i] <= threshold) continue;
    if (i - last > ECG_CHECK_RATE * 3 / 10) {
      if (beats++ && intervals < 24) interval[intervals++] = (float)(i - previous);
      previous = i;
    }
    last = i;
  }
  if (intervals < 2) return 0;
  qsort(interval, intervals, sizeof interval[0], ecg_check_compare);
  const float median = 0.5f * (interval[(intervals - 1) / 2] + interval[intervals / 2]);
  if (interval[intervals - 1] - interval[0] > ECG_CHECK_SPREAD * median) return 0;
  const float bpm = 60.0f * ECG_CHECK_RATE / median;
  return bpm >= 30 && bpm <= 220 ? bpm : 0;
}
