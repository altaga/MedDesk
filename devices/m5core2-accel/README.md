# Wireless wearable (M5Stack Core2)

Runs a movement model on the device and sends its raw output and its acceleration to MedDesk over Wi-Fi ([decision 0011](../../docs/decisions/0011-exercise-recognition-on-the-wearable.md)).
Wear it in the same position as in Armic: the model only knows movements recorded that way.

## Build

1. Wi-Fi networks (any number, it joins the strongest one in range) and MQTT credentials in `include/secrets.h` (ignored by git).
2. The model: copy the Arduino library exported by Edge Impulse (project "Armic") to
   `lib/Armic_inferencing/`. It is ignored by git because its license restricts redistribution.
   Without it the firmware sends acceleration only and the screen shows no class.
3. `pio run`, then update over Wi-Fi ([scripts/ota](../../scripts/ota/)).
