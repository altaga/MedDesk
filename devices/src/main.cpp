// MAX30100 SpO2 check on TTGO LoRa32 V1, shown on the board's OLED.
//
// MAX30100 (right-hand header)      OLED (on board, fixed by the PCB)
//   VIN -> 3V3                        SDA -> GPIO 4
//   GND -> GND                        SCL -> GPIO 15
//   SCL -> GPIO 22                    RST -> GPIO 16
//   SDA -> GPIO 23
//
// Two separate I2C buses: Wire = MAX30100, Wire1 = OLED.
//
// SpO2 is estimated from the ratio of ratios of the raw RED and IR signals:
//   R = (AC_red / DC_red) / (AC_ir / DC_ir),  SpO2 = 110 - 25 * R
// That linear formula is a generic approximation. It is NOT calibrated for this
// sensor/module and the number is not a clinical measurement. The screen shows
// raw IR/RED, perfusion and R so you can judge whether the signal is sane.
// When there is no valid signal the screen shows "--", never a made-up value.
//
// Firmware updates arrive signed over the same USB serial link (ota_serial.cpp).

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <Wire.h>
#include <math.h>

#include "ota_serial.h"
#include "version.h"

// This TTGO has a 26 MHz crystal but the Arduino core assumes 40 MHz, so the
// UART runs at 26/40 of the requested rate. Asking for 115200 * 40/26 makes the
// PC see a true 115200 baud (matching monitor_speed in platformio.ini).
constexpr uint32_t SERIAL_BAUD_REQUEST = 177231;

// MAX30100
constexpr uint8_t PIN_SENSOR_SDA = 23;
constexpr uint8_t PIN_SENSOR_SCL = 22;
constexpr uint8_t MAX30100_ADDR = 0x57;
constexpr uint8_t REG_FIFO_WR_PTR = 0x02;
constexpr uint8_t REG_OVF_COUNTER = 0x03;
constexpr uint8_t REG_FIFO_RD_PTR = 0x04;
constexpr uint8_t REG_FIFO_DATA = 0x05;
constexpr uint8_t REG_MODE_CONFIG = 0x06;
constexpr uint8_t REG_SPO2_CONFIG = 0x07;
constexpr uint8_t REG_LED_CONFIG = 0x09;
constexpr uint8_t REG_REV_ID = 0xFE;
constexpr uint8_t REG_PART_ID = 0xFF;
constexpr uint8_t MODE_RESET = 0x40;
constexpr uint8_t MODE_SPO2 = 0x03;

// OLED (TTGO LoRa32 V1)
constexpr uint8_t PIN_OLED_SDA = 4;
constexpr uint8_t PIN_OLED_SCL = 15;
constexpr uint8_t PIN_OLED_RST = 16;
constexpr uint8_t OLED_ADDR = 0x3C;

Adafruit_SSD1306 oled(128, 64, &Wire1, PIN_OLED_RST);
static bool oledReady = false;
static bool sensorReady = false;

// 3 s window at 100 samples/s, SpO2 refreshed every 1 s.
constexpr uint16_t WINDOW = 300;
constexpr uint16_t STEP = 100;
static uint16_t irBuf[WINDOW];
static uint16_t redBuf[WINDOW];
static uint16_t head = 0;
static uint16_t filled = 0;
static uint16_t sinceCalc = 0;

struct Reading {
  bool valid;
  float spo2;
  float ratio;
  float perfusion;  // AC/DC of IR, in %
};
static Reading last = {false, 0, 0, 0};
static uint16_t lastIr = 0, lastRed = 0;
static const char *status = "Pon el dedo";

// Live trace: 128 points (one per OLED column), 50 points/s -> ~2.5 s on screen.
// The trace is the IR signal minus a slow running mean, so only the pulsatile
// part is drawn. Set INVERT_TRACE if the peaks point the wrong way for you.
constexpr uint8_t TRACE_LEN = 128;
constexpr bool INVERT_TRACE = false;
constexpr float TRACE_MIN_SPAN = 20.0f;  // counts; below this the line stays flat
static float trace[TRACE_LEN];
static uint8_t traceHead = 0;
static float irMean = 0;
static bool irMeanInit = false;
static float pairSum = 0;
static uint8_t pairCount = 0;

static void pushTrace(float v) {
  trace[traceHead] = v;
  traceHead = (traceHead + 1) % TRACE_LEN;
}

// Called for every sensor sample (100 per second).
static void feedTrace(uint16_t ir) {
  float ac = 0;
  if (ir < 5000) {
    irMeanInit = false;  // no finger: draw a flat line
  } else {
    if (!irMeanInit) {
      irMean = ir;
      irMeanInit = true;
    }
    irMean += 0.005f * (ir - irMean);  // ~2 s time constant
    ac = INVERT_TRACE ? (irMean - ir) : (ir - irMean);
  }
  pairSum += ac;
  if (++pairCount == 2) {
    pushTrace(pairSum / 2);
    pairSum = 0;
    pairCount = 0;
  }
}

static bool writeReg(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(MAX30100_ADDR);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

static bool readRegs(uint8_t reg, uint8_t *buf, size_t len) {
  Wire.beginTransmission(MAX30100_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MAX30100_ADDR, (int)len) != (int)len) return false;
  for (size_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

static void scan(TwoWire &bus, const char *name) {
  uint8_t n = 0;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    bus.beginTransmission(a);
    if (bus.endTransmission() == 0) {
      Serial.printf("[scan %s] device at 0x%02X\n", name, a);
      n++;
    }
  }
  if (!n) Serial.printf("[scan %s] nothing answered\n", name);
}

static bool initSensor() {
  uint8_t id = 0, rev = 0;
  if (!readRegs(REG_PART_ID, &id, 1) || !readRegs(REG_REV_ID, &rev, 1)) {
    Serial.println(F("[max30100] no response at 0x57"));
    return false;
  }
  Serial.printf("[max30100] PART_ID=0x%02X REV_ID=0x%02X\n", id, rev);
  if (id != 0x11) return false;

  writeReg(REG_MODE_CONFIG, MODE_RESET);
  delay(50);
  writeReg(REG_FIFO_WR_PTR, 0);
  writeReg(REG_OVF_COUNTER, 0);
  writeReg(REG_FIFO_RD_PTR, 0);
  writeReg(REG_SPO2_CONFIG, 0x47);  // hi-res, 100 sps, 1600 us pulse
  writeReg(REG_LED_CONFIG, 0x77);   // RED 24 mA, IR 24 mA
  writeReg(REG_MODE_CONFIG, MODE_SPO2);
  return true;
}

// Mean and RMS about the mean over the last WINDOW samples of one channel.
static void acdc(const uint16_t *buf, float &dc, float &ac) {
  double sum = 0;
  for (uint16_t i = 0; i < WINDOW; i++) sum += buf[i];
  dc = sum / WINDOW;
  double sq = 0;
  for (uint16_t i = 0; i < WINDOW; i++) {
    double d = buf[i] - dc;
    sq += d * d;
  }
  ac = sqrt(sq / WINDOW);
}

static void compute() {
  float dcIr, acIr, dcRed, acRed;
  acdc(irBuf, dcIr, acIr);
  acdc(redBuf, dcRed, acRed);

  last.valid = false;
  if (dcIr < 5000) {
    status = "Pon el dedo";
    return;
  }
  if (dcIr > 64000 || dcRed > 64000) {
    status = "Saturado";
    return;
  }
  last.perfusion = 100.0f * acIr / dcIr;
  if (acIr < 1 || acRed < 1 || last.perfusion < 0.1f || last.perfusion > 20.0f) {
    status = "Senal debil";
    return;
  }
  float r = (acRed / dcRed) / (acIr / dcIr);
  float s = 110.0f - 25.0f * r;
  last.ratio = r;
  if (s < 50.0f || s > 100.0f) {
    status = "Fuera rango";
    return;
  }
  last.spo2 = s;
  last.valid = true;
  status = "Midiendo";
}

static void draw() {
  if (!oledReady) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextWrap(false);

  // Left: SpO2 value. Right: status and raw counts.
  oled.setTextSize(3);
  oled.setCursor(0, 0);
  if (last.valid) {
    oled.printf("%.0f%%", last.spo2);
  } else {
    oled.print(F("--"));
  }
  oled.setTextSize(1);
  oled.setCursor(0, 23);
  oled.printf("v%d%s", FW_VERSION, otaPending() ? "?" : "");
  oled.setCursor(64, 0);
  oled.print(status);
  oled.setCursor(64, 9);
  oled.printf("IR %u", lastIr);
  oled.setCursor(64, 18);
  oled.printf("RED %u", lastRed);

  // Bottom: live trace, oldest point on the left.
  constexpr int Y_TOP = 31, Y_BOTTOM = 63;
  float mn = trace[0], mx = trace[0];
  for (uint8_t i = 1; i < TRACE_LEN; i++) {
    if (trace[i] < mn) mn = trace[i];
    if (trace[i] > mx) mx = trace[i];
  }
  float span = mx - mn;
  int prevY = (Y_TOP + Y_BOTTOM) / 2;
  for (uint8_t i = 0; i < TRACE_LEN; i++) {
    float v = trace[(traceHead + i) % TRACE_LEN];
    int y = (span < TRACE_MIN_SPAN)
                ? (Y_TOP + Y_BOTTOM) / 2
                : Y_BOTTOM - (int)((v - mn) / span * (Y_BOTTOM - Y_TOP));
    if (i > 0) oled.drawLine(i - 1, prevY, i, y, SSD1306_WHITE);
    prevY = y;
  }
  oled.display();
}

// Shown while an update is received. Measuring pauses.
static void drawUpdate(int percent) {
  if (!oledReady) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 8);
  oled.print(F("Actualizando firmware"));
  oled.drawRect(0, 28, 128, 12, SSD1306_WHITE);
  oled.fillRect(2, 30, 124 * percent / 100, 8, SSD1306_WHITE);
  oled.setCursor(0, 48);
  oled.printf("%d%%", percent);
  oled.display();
}

void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(SERIAL_BAUD_REQUEST);
  delay(1500);
  Serial.println();
  Serial.printf("=== MAX30100 SpO2 + OLED (TTGO LoRa32 V1) fw %d ===\n", FW_VERSION);

  Wire1.begin(PIN_OLED_SDA, PIN_OLED_SCL, 400000);
  // begin() pulses RST (GPIO16) first; scan only after that, otherwise the
  // panel is still in reset and nothing answers.
  oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR, true, false);
  scan(Wire1, "oled");
  Wire1.beginTransmission(OLED_ADDR);
  oledReady = Wire1.endTransmission() == 0;
  Serial.println(oledReady ? F("[oled] SSD1306 answered at 0x3C")
                           : F("[oled] no answer at 0x3C: check the display"));
  draw();

  Wire.begin(PIN_SENSOR_SDA, PIN_SENSOR_SCL, 100000);
  scan(Wire, "max30100");
  sensorReady = initSensor();
  if (!sensorReady) status = "Sin sensor";
  draw();
}

void loop() {
  static uint32_t lastDraw = 0, lastRetry = 0;

  // Before anything else, so a board with a broken sensor can still be updated.
  otaSerialLoop(sensorReady && filled == WINDOW, drawUpdate);

  if (!sensorReady) {
    if (millis() - lastRetry > 3000) {
      lastRetry = millis();
      sensorReady = initSensor();
      status = sensorReady ? "Pon el dedo" : "Sin sensor";
      draw();
    }
    return;
  }

  uint8_t wr, rd;
  if (!readRegs(REG_FIFO_WR_PTR, &wr, 1) || !readRegs(REG_FIFO_RD_PTR, &rd, 1)) {
    sensorReady = false;
    status = "Sin sensor";
    draw();
    return;
  }

  uint8_t n = (wr - rd) & 0x0F;
  while (n--) {
    uint8_t d[4];
    if (!readRegs(REG_FIFO_DATA, d, 4)) break;
    lastIr = (d[0] << 8) | d[1];
    lastRed = (d[2] << 8) | d[3];
    feedTrace(lastIr);
    irBuf[head] = lastIr;
    redBuf[head] = lastRed;
    head = (head + 1) % WINDOW;
    if (filled < WINDOW) filled++;
    if (++sinceCalc >= STEP && filled == WINDOW) {
      sinceCalc = 0;
      compute();
      if (last.valid) {
        Serial.printf("SpO2=%.1f R=%.2f PI=%.2f%% IR=%u RED=%u [%s]\n", last.spo2,
                      last.ratio, last.perfusion, lastIr, lastRed, status);
      } else {
        Serial.printf("SpO2=-- IR=%u RED=%u [%s]\n", lastIr, lastRed, status);
      }
    }
  }

  if (millis() - lastDraw > 80) {
    lastDraw = millis();
    draw();
  }
  delay(5);
}
