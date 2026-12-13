# 0011: The wearable runs a movement model on the device

Status: Implemented (2026-12-08)

## Context

The wireless Core2 shows that an instrument does not have to be fixed to the desk. Raw acceleration says
little by itself. The same author's earlier project, Armic-AI-Node, already has an Edge Impulse model for
this board (accelerometer and gyroscope at 50 Hz, 2 s windows; rest, bicep curl, lateral raise, elbow
flexion).

## Decision

The Core2 runs that model and sends its raw output, one probability per class, with the acceleration
([protocol](../protocols.md#mddev1-over-mqtt)). Armic's stillness filter, confidence threshold and
repetition counter are deliberately left out: the screen and the web show what the model says, as it says it.
The gateway does not infer anything; it validates, shows and records those numbers.

The model is fed acceleration in g and rotation in degrees per second. Armic-AI-Node fed it m/s²; the
export's normalisation data (mean squared magnitude of acceleration about 1.1) shows it was trained in g.

## Safety review

[safety-scope.md](../safety-scope.md) requires one before adding any AI interpretation.

| Question | Answer |
|---|---|
| What is interpreted? | The movement of a sensor worn on the arm. Not a body signal, not a person's health. |
| What is claimed? | Only the model's probability for four movement classes. Nothing about whether a movement is done well, safely or enough, and no exercise is declared or counted. |
| What happens when it is wrong? | Misleading bars on screen. No alarm, no advice and no other function depends on them. |
| Known limits | The model has no "other" class, so any movement, or none, is spread over its four. Without a stillness filter a resting sensor may show an exercise. Its accuracy has not been measured in MedDesk. A new output arrives every 2 s. |
| Data | The model was trained by the author on their own movements; who else it works for is unknown. |

This is not a rehabilitation or diagnostic feature. Any claim of that kind needs a new review.

## Consequences

- Four signals added (10 to 13), and the adapter publishes seven in all.
- The Edge Impulse export is not in the repository: its license does not allow passing it on freely. A
  build needs it copied into `devices/m5core2-accel/lib/Armic_inferencing/`.
