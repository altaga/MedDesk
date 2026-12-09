// Minimal MAX30003 (MikroE ECG 3 Click) SPI driver.
#pragma once
#include <Arduino.h>
#include <SPI.h>

class Max30003 {
 public:
  enum Register : uint8_t {
    STATUS = 0x01, EN_INT = 0x02, MNGR_INT = 0x04, SW_RST = 0x08,
    SYNCH = 0x09, FIFO_RST = 0x0A, INFO = 0x0F, CNFG_GEN = 0x10,
    CNFG_CAL = 0x12, CNFG_EMUX = 0x14, CNFG_ECG = 0x15,
    CNFG_RTOR1 = 0x1D, ECG_FIFO = 0x21, RTOR = 0x25,
  };

  static constexpr uint32_t STATUS_EINT = 1UL << 23;
  static constexpr uint32_t STATUS_DCLOFF = 1UL << 20;
  static constexpr uint32_t STATUS_PLL_UNLOCKED = 1UL << 8;
  static constexpr uint16_t SAMPLE_RATE = 128;
  static constexpr float GAIN = 20.0f;

  Max30003(SPIClass &spi, uint8_t cs) : spi_(spi), cs_(cs) {}

  uint32_t read(Register reg) { return transfer((reg << 1) | 1, 0); }
  void write(Register reg, uint32_t value) { transfer(reg << 1, value); }

  // Returns false if the chip does not answer with the INFO signature (0x5).
  bool begin() {
    pinMode(cs_, OUTPUT);
    digitalWrite(cs_, HIGH);
    write(SW_RST, 0);
    delay(100);
    read(INFO);
    info_ = read(INFO);
    return (info_ >> 20) == 0x5;
  }

  // calibration = true disconnects the electrodes and routes the chip's internal
  // 0.5 mV, 1 Hz square wave to the ECG channel.
  void configure(bool calibration) {
    write(SW_RST, 0);
    delay(100);
    // ECG channel on, DC lead-off 20 nA with +/-400 mV thresholds, 50 Mohm bias on both inputs.
    // With 5 nA, +/-300 mV and 100 Mohm, both inputs read below the threshold (STATUS bits PL and NL) for as
    // long as the electrodes were worn, while the ECG itself was clean. The detector is not trusted for contact: see
    // src/ecg_check.h.
    // Calibration keeps the bias on and the lead-off current off.
    // After a reset the analog front end takes about 10 s to settle.
    write(CNFG_GEN, calibration ? 0x080013 : 0x081353);
    write(CNFG_CAL, calibration ? 0x704800 : 0x004800);
    write(CNFG_EMUX, calibration ? 0x3B0000 : 0x000000);
    // 128 sps, 20 V/V, 0.5 Hz high-pass, 40 Hz low-pass.
    // The high-pass is bypassed in calibration so the square wave keeps its shape.
    write(CNFG_ECG, calibration ? 0x801000 : 0x805000);
    write(CNFG_RTOR1, 0x3FC600);
    // FIFO interrupt every 16 samples; RRINT clears when RTOR is read.
    write(MNGR_INT, 0x780014);
    // FIFO interrupt on INTB, push-pull (GPIO34 has no internal pull-up).
    write(EN_INT, 0x800001);
    delay(100);
    write(SYNCH, 0);
  }

  uint32_t info() const { return info_; }

  static float toMillivolts(uint32_t fifoWord) {
    int32_t raw = static_cast<int32_t>(fifoWord >> 6);
    if (raw & 0x20000) raw -= 0x40000;
    return raw * 1000.0f / (131072.0f * GAIN);
  }

 private:
  uint32_t transfer(uint8_t command, uint32_t value) {
    spi_.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(cs_, LOW);
    spi_.transfer(command);
    uint32_t result = static_cast<uint32_t>(spi_.transfer(value >> 16)) << 16;
    result |= static_cast<uint32_t>(spi_.transfer(value >> 8)) << 8;
    result |= spi_.transfer(value);
    digitalWrite(cs_, HIGH);
    spi_.endTransaction();
    return result;
  }

  SPIClass &spi_;
  uint8_t cs_;
  uint32_t info_ = 0;
};
