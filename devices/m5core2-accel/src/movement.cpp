#include "movement.h"

// Baseline, Bicepcurl, Elbowflexion, Lateralraise: the order in the exported model.
const char *const MOVE_NAMES[MOVE_CLASSES] = {"Baseline", "Bicep curl", "Elbow flexion", "Lateral raise"};

// The Edge Impulse export is not in the repository (its license does not allow it). Without it the board is a
// plain accelerometer: no output is ever produced, so none is sent and the screen shows "--".
#if __has_include(<Armic_inferencing.h>)

#include <Arduino.h>
#include <Armic_inferencing.h>

static_assert(EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == 6, "the model takes accelerometer and gyroscope");
static_assert(EI_CLASSIFIER_LABEL_COUNT == MOVE_CLASSES, "a new model needs new names and signals");

// The model takes acceleration in g: its normalisation data has a mean squared magnitude of about 1.
// Armic-AI-Node multiplies by 9.81 here, which hands the model values it never saw (decision 0011).
static constexpr float MAX_ACCEL_G = 2.0f;  // Armic reads the accelerometer in its 2 g range

static float buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static size_t filled = 0;
static uint32_t windowStart = 0, windowMs = 0, inferenceMs = 0;
static Movement result = {};

bool movementSample(float ax, float ay, float az, float gx, float gy, float gz) {
  if (filled == 0) windowStart = millis();
  float *sample = buffer + filled * EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME;
  const float accel[3] = {ax, ay, az};
  for (int i = 0; i < 3; i++) sample[i] = constrain(accel[i], -MAX_ACCEL_G, MAX_ACCEL_G);
  sample[3] = gx;
  sample[4] = gy;
  sample[5] = gz;
  if (++filled < EI_CLASSIFIER_RAW_SAMPLE_COUNT) return false;
  filled = 0;
  windowMs = millis() - windowStart;

  signal_t signal;
  if (numpy::signal_from_buffer(buffer, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, &signal) != 0) return false;
  ei_impulse_result_t out = {};
  const uint32_t before = millis();
  if (run_classifier(&signal, &out, false) != EI_IMPULSE_OK) return false;
  inferenceMs = millis() - before;

  for (int i = 0; i < MOVE_CLASSES; i++) result.percent[i] = out.classification[i].value * 100.0f;
  result.known = true;
  return true;
}

void movementGap() { filled = 0; }

const Movement &movement() { return result; }
uint32_t movementWindowMs() { return windowMs; }
uint32_t movementInferenceMs() { return inferenceMs; }

#else

bool movementSample(float, float, float, float, float, float) { return false; }
void movementGap() {}

const Movement &movement() {
  static const Movement none = {};
  return none;
}
uint32_t movementWindowMs() { return 0; }
uint32_t movementInferenceMs() { return 0; }

#endif
