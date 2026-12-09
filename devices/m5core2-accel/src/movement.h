// Armic's Edge Impulse model, run on the device. Its output is passed on as it comes: one probability per
// class, with no filter, threshold or counting. It describes movement only, not anybody's health.
#pragma once
#include <stdint.h>

// Classes in the model's own order, shared with the gateway (docs/protocols.md).
constexpr int MOVE_CLASSES = 4;
extern const char *const MOVE_NAMES[MOVE_CLASSES];

struct Movement {
  bool known;                // false until the first window has been classified
  float percent[MOVE_CLASSES];
};

// One IMU sample at 50 Hz: acceleration in g, rotation in degrees per second. Returns true when a
// window (2 s) was just classified.
bool movementSample(float ax, float ay, float az, float gx, float gy, float gz);

// Drops a half-filled window, after a gap in the samples.
void movementGap();

const Movement &movement();
uint32_t movementWindowMs();    // how long the last window took to fill; 2000 at the trained rate
uint32_t movementInferenceMs();
