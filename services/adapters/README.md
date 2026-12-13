# Adapters

One adapter process per instrument. Each reads one protocol, converts samples to `md_measurement_t`,
timestamps them, and publishes them on the bus.

| Adapter | Transport | Signals |
| --- | --- | --- |
| [ecg/](ecg/) | USB serial | ECG waveform, heart rate |
| [spo2/](spo2/) | USB serial | SpO₂, pulse curve |
| [accel/](accel/) | MQTT over Wi-Fi | Acceleration X, Y, Z and the movement model's four classes |

Each adapter also reports its instrument's state once a second: no device, no sensor, standby, bad signal
or OK, plus no cable for the ECG ([decision 0010](../../docs/decisions/0010-instrument-states.md)).
