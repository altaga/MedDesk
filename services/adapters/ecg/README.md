# ECG adapter

Reads the ECG 3 Click (MikroE, MAX30003) board over USB serial and publishes `MD_SIGNAL_ECG_WAVEFORM`
and `MD_SIGNAL_HEART_RATE`.

Firmware: [devices/ttgo-ecg](../../../devices/ttgo-ecg/) (TTGO LoRa32 V1 + MAX30003), 115200 baud.
On the QNX Pi the board appears as `/dev/serusb1` through `devc-serusb` (the CP2102 bridge).

```
meddesk-adapter-ecg --serial auto --device-id <id> --stale-ms 2000
```

`--serial auto` tries `/dev/serusb1…8` and keeps the port whose lines this parser recognises (3 lines). A port
that sends foreign lines or nothing for 5 s is released. The port in use is marked with
`/tmp/meddesk-serial-<port>.lock` (owner pid), so the SpO₂ adapter never reads it at the same time.
A fixed path (`--serial /dev/serusb1`) still works.

The port it identified is remembered in `/tmp/meddesk-serial-<adapter>.last` and tried first after a restart, so
the two adapters do not first probe each other's port (each wrong guess cost seconds). After a USB driver restart
the ports come back one by one, so an adapter waits up to 2 s for its remembered port before probing the others;
a remembered port that sends no byte within 1.5 s of being opened is opened again. The hint is dropped as soon as
the port turns out to belong to another instrument. Measured on the Pi with both boards plugged in: after a
USB driver kill both are back in 3.2–3.5 s (3 to 11 s before the hint); after an adapter kill, 2.4–2.9 s.

ESP32 boards wire the bridge's DTR and RTS to the chip's reset: on the Pi (devc-serusb, cp210x) both lines must be
high or the ESP32 stays in reset. The adapter raises them when it opens the port.

## Lines it reads

| Line | Meaning | Published |
| --- | --- | --- |
| `>ecg_mV:<v>` | one sample, millivolts | ECG waveform, quality GOOD while leads are on, UNAVAILABLE otherwise |
| `ecg=ok ... leads=on|off ... bpm=<n>` | status, once per second | heart rate when `bpm` is a number and leads are on |
| `ecg=ok ... bpm=--` | no valid beat | nothing |
| `ecg=not found` | chip did not answer | nothing; later samples are UNAVAILABLE |

Anything else is rejected and counted. Values outside −10…10 mV or 30…240 bpm are rejected too.

## State

`leads=` and `bpm=` are the board's judgement of the signal (see
[its firmware](../../../devices/ttgo-ecg/)), not the chip's lead-off detector.

| Seen | State |
| --- | --- |
| no board recognised on a port, or no known line for 4 s | no device |
| `ecg=not found` | no sensor |
| `leads=nocable` | no cable |
| `leads=off` | standby |
| `leads=on` and `bpm=--` | bad signal |
| `leads=on` and a heart rate | OK |

## Status

- Parser: `tests/unit/test_ecg.c` (`ctest --test-dir <build> -R ecg`). Verified on the Pi with the QNX
  aarch64 toolchain.
- Serial input: verified on the Pi against `/dev/serusb1` (the stream arrives, leads and bpm are parsed).
- Publishing to the bus needs `meddesk-recorder` running. Without it the adapter counts the samples as dropped.

## Not verified

- Heart-rate accuracy. The firmware computes BPM from the chip's R-to-R interval; it has not been checked
  against a reference.
- A real pulse. The Pi capture reported `leads=on`, but the values were small (about ±0.05 mV) and `bpm=--`,
  so no heartbeat was detected. Check the electrodes and their placement before trusting any BPM.
- Clinical use: this is a prototype. Nothing here is a clinical measurement.
