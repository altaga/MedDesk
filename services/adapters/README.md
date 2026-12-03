# Adapters

One adapter process per instrument. Each reads one protocol, converts samples to `md_measurement_t`,
timestamps them, and publishes them on the bus.

| Adapter | Transport (planned) | Signals |
| --- | --- | --- |
| [ecg/](ecg/) | TCP | ECG waveform, heart rate |
| [spo2/](spo2/) | TCP | SpO₂ |
| [bp/](bp/) | UDP | Non-invasive blood pressure |

Status: implemented for the simulator protocol [MDSIM1](../../docs/protocols.md) only. No real instrument
is supported.
