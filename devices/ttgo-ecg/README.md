# ECG board firmware

TTGO LoRa32 V1 + MikroE ECG 3 Click (MAX30003). Serial lines read by the
[ECG adapter](../../services/adapters/ecg/).

- The samples shown and sent pass a 60 Hz notch (`MAINS_HZ`, 4 Hz wide) after the chip's own 0.5 to 40 Hz
  filters. Recordings therefore hold the filtered signal.
- Contact and heart rate are judged from the signal ([src/ecg_check.h](src/ecg_check.h)), not by the chip,
  which failed with dry copper electrodes. Test: `tests/unit/test_ecg_check.c`.
- First install by USB: `pio run -t upload`. Later versions go from the gateway
  ([scripts/ota](../../scripts/ota/)).
- Typing `c` and Enter in a serial monitor toggles the chip's calibration signal, `s` the samples.
- Building this project replaces PlatformIO's `tool-esptoolpy`, which the other two boards also use with
  another version. If their build then says `No module named 'esptool'`, copy
  `~/.platformio/tools/tool-esptoolpy/` over `~/.platformio/packages/tool-esptoolpy/`.
