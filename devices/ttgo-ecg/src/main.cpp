// TTGO LoRa32 V1 + MikroE ECG 3 Click (MAX30003).
// Serial 115200: ">ecg_mV:<value>" samples plus one status line per second.
// Send 'c' and Enter to toggle the chip's internal calibration signal, 's' and Enter to toggle samples.
// Firmware updates arrive signed over the same USB serial link (../../common/ota_serial.cpp).
// LoRa is not used: ECG CS (GPIO5) and MISO (GPIO19) share the radio's SCK and MISO.
#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Max30003.h>

#include "ecg_check.h"
#include "oled_screen.h"
#include "ota_serial.h"
#include "version.h"

constexpr uint8_t ECG_SCK = 22;
constexpr uint8_t ECG_MOSI = 23;
constexpr uint8_t ECG_MISO = 19;
constexpr uint8_t ECG_CS = 5;
constexpr uint8_t ECG_INT = 34;

constexpr uint8_t OLED_ADDRESS = 0x3C;
constexpr int WIDTH = SCREEN_CURVE_POINTS;

Adafruit_SSD1306 display(WIDTH, 64, &Wire, OLED_RST);
SPIClass ecgSpi(HSPI);
Max30003 ecg(ecgSpi, ECG_CS);

bool displayReady = false;
bool ecgReady = false;
bool calibration = false;
bool streamSamples = true;
bool pllUnlocked = false;
float trace[WIDTH] = {};
int traceHead = 0;
uint32_t sampleCount = 0;
uint32_t interruptCount = 0;
uint32_t overflowCount = 0;
float minMv = 0, maxMv = 0;
float bpm = 0;  // 0 while the signal is not a readable ECG
uint8_t leadOffBits = 0;  // which lead-off comparators fired since the last report (STATUS bits 3..0)
bool bodyThere = false;  // not readable, but the chip sees something on both inputs
bool noCable = false;    // the electrode cable is not plugged in

// The last 5 s, for ecg_check(). A pulse is shown after 3 readable seconds in a row and dropped after 2
// unreadable ones: open electrodes were seen passing the check twice in a row, never three times.
float recent[ECG_CHECK_SAMPLES];
int recentHead = 0, recentFilled = 0;
int goodStreak = 0, badStreak = 0;
bool readable = false;

void forgetSignal() {
  recentHead = recentFilled = goodStreak = badStreak = 0;
  readable = bodyThere = noCable = false;
  bpm = 0;
}

void judgeSignal() {
  static float window[ECG_CHECK_SAMPLES];
  float found = 0;
  if (!calibration && recentFilled == ECG_CHECK_SAMPLES) {
    for (int i = 0; i < ECG_CHECK_SAMPLES; i++) window[i] = recent[(recentHead + i) % ECG_CHECK_SAMPLES];
    found = ecg_check(window);
  }
  if (found > 0) {
    badStreak = 0;
    if (++goodStreak >= 3) readable = true;
    if (readable) bpm = found;
  } else {
    goodStreak = 0;
    if (++badStreak >= 2) {
      readable = false;
      bpm = 0;
    }
  }
  // With these dry electrodes both inputs read below the lead-off threshold while worn, and neither on the
  // table. It only chooses between "weak signal" and "electrodes off"; it never produces a number.
  bodyThere = (leadOffBits & 0x05) == 0x05;
  // Two open inputs: the source current takes IN+ above its limit (PH) and IN- below (NL). Measured with the
  // cable unplugged (always 0x9), on the table (0x0) and worn (0x5).
  noCable = !calibration && (leadOffBits & 0x09) == 0x09;
  if (noCable) {
    readable = false;
    goodStreak = 0;
    bpm = 0;
  }
}

void resetWindow() {
  sampleCount = 0;
  interruptCount = 0;
  minMv = 1e6f;
  maxMv = -1e6f;
}

// Mains interference: a notch at 60 Hz (set 50 where the grid is 50 Hz), 4 Hz wide, applied to the samples
// shown and sent. The chip's own filters (0.5 Hz high-pass, 40 Hz low-pass) stay on.
constexpr float MAINS_HZ = 60.0f;
constexpr float NOTCH_WIDTH_HZ = 4.0f;
float notchIn[2], notchOut[2];
bool notchPrimed = false;

float removeMains(float x) {
  static const float w = 2.0f * PI * MAINS_HZ / Max30003::SAMPLE_RATE;
  static const float alpha = tanf(PI * NOTCH_WIDTH_HZ / Max30003::SAMPLE_RATE);
  static const float b0 = 1.0f / (1.0f + alpha), b1 = -2.0f * cosf(w) * b0, a2 = (1.0f - alpha) * b0;
  if (!notchPrimed) {  // start settled on the first value, not ringing up from zero
    notchIn[0] = notchIn[1] = notchOut[0] = notchOut[1] = x;
    notchPrimed = true;
  }
  const float y = b0 * x + b1 * notchIn[0] + b0 * notchIn[1] - b1 * notchOut[0] - a2 * notchOut[1];
  notchIn[1] = notchIn[0];
  notchIn[0] = x;
  notchOut[1] = notchOut[0];
  notchOut[0] = y;
  return y;
}

void drainFifo() {
  for (int i = 0; i < 32; ++i) {
    const uint32_t word = ecg.read(Max30003::ECG_FIFO);
    const uint8_t tag = (word >> 3) & 0x7;
    if (tag == 0x7) {  // overflow
      ecg.write(Max30003::FIFO_RST, 0);
      notchPrimed = false;  // samples were lost
      forgetSignal();
      ++overflowCount;
      return;
    }
    if (tag == 0x6) return;  // empty
    // The calibration square wave is left as the chip gives it.
    const float raw = Max30003::toMillivolts(word);
    const float mv = calibration ? raw : removeMains(raw);
    trace[traceHead] = mv;
    traceHead = (traceHead + 1) % WIDTH;
    ++sampleCount;
    recent[recentHead] = mv;
    recentHead = (recentHead + 1) % ECG_CHECK_SAMPLES;
    if (recentFilled < ECG_CHECK_SAMPLES) ++recentFilled;
    minMv = min(minMv, mv);
    maxMv = max(maxMv, mv);
    if (streamSamples) Serial.printf(">ecg_mV:%.4f\n", mv);
    if (tag == 0x2 || tag == 0x3) return;  // last sample in FIFO
  }
}

void serviceEcg() {
  const uint32_t status = ecg.read(Max30003::STATUS);
  pllUnlocked = status & Max30003::STATUS_PLL_UNLOCKED;
  if (status & Max30003::STATUS_DCLOFF) leadOffBits |= status & 0x0F;
  if (status & Max30003::STATUS_EINT) {
    drainFifo();
  }
}

// The same names the gateway and the web page use.
static const char *stateName() {
  if (!ecgReady) return "NO SENSOR";
  if (calibration) return "CALIBRATE";
  if (noCable) return "NO CABLE";
  if (readable) return "OK";
  return bodyThere ? "BAD SIGNAL" : "STANDBY";
}

void drawScreen() {
  if (!displayReady) return;
  // The same layout as the SpO2 board: a flat line while nobody is connected, a number only when readable.
  const bool empty = !ecgReady || (!calibration && !readable && !bodyThere);
  screenReading(display, otaPending() ? "VERIFYING" : stateName(), readable ? bpm : 0, "HEART RATE", "BPM",
                empty ? nullptr : trace, traceHead, 0.2f);
}

void report() {
  if (!ecgReady) {
    Serial.printf("ecg=not found (INFO=0x%06X)\n", ecg.info());
    return;
  }
  const bool any = sampleCount > 0;
  Serial.printf("ecg=ok mode=%s samples/s=%u int=%u pll=%s leads=%s min=%.3f max=%.3f overflows=%u bpm=",
                calibration ? "calibration" : "electrodes", sampleCount, interruptCount,
                pllUnlocked ? "unlocked" : "locked",
                calibration ? "n/a" : noCable ? "nocable" : readable || bodyThere ? "on" : "off",
                any ? minMv : 0.0f, any ? maxMv : 0.0f, overflowCount);
  if (readable) Serial.printf("%.0f loff=%X\n", bpm, leadOffBits);
  else Serial.printf("-- loff=%X\n", leadOffBits);
  leadOffBits = 0;
}

volatile uint32_t pendingInterrupts = 0;
void IRAM_ATTR onEcgInterrupt() { pendingInterrupts = pendingInterrupts + 1; }

void startEcg() {
  ecgReady = ecg.begin();
  if (ecgReady) ecg.configure(calibration);
  notchPrimed = false;
  forgetSignal();
}

// Shown while an update is received. Measuring pauses.
void drawUpdate(int percent) {
  if (displayReady) screenUpdate(display, percent);
}

// Lines from the serial port that are not part of an update.
void onCommand(const char *line) {
  if (!strcmp(line, "c")) {
    calibration = !calibration;
    startEcg();
    resetWindow();
  } else if (!strcmp(line, "s")) {
    streamSamples = !streamSamples;
  }
}

void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);

  // Keep the on-board radio deselected so it never drives the shared MISO.
  pinMode(LORA_CS, OUTPUT);
  digitalWrite(LORA_CS, HIGH);

  Wire.begin(OLED_SDA, OLED_SCL);
  const bool allocated = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS, true, false);
  Wire.beginTransmission(OLED_ADDRESS);
  displayReady = allocated && Wire.endTransmission() == 0;
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  if (displayReady) screenSplash(display);

  ecgSpi.begin(ECG_SCK, ECG_MISO, ECG_MOSI, -1);
  pinMode(ECG_INT, INPUT);
  attachInterrupt(digitalPinToInterrupt(ECG_INT), onEcgInterrupt, FALLING);
  startEcg();
  resetWindow();
}

void loop() {
  static uint32_t lastReport = 0, lastDraw = 0, lastRetry = 0;

  // Before anything else, so a board with a broken chip can still be updated.
  otaSerialLoop(ecgReady, drawUpdate, onCommand);

  if (ecgReady) {
    noInterrupts();
    interruptCount += pendingInterrupts;
    pendingInterrupts = 0;
    interrupts();
    // Poll as well as use INT so a loose INT wire shows up as int=0, not as silence.
    static uint32_t lastPoll = 0;
    if (digitalRead(ECG_INT) == LOW || millis() - lastPoll >= 50) {
      lastPoll = millis();
      serviceEcg();
    }
  } else if (millis() - lastRetry >= 2000) {
    lastRetry = millis();
    startEcg();
  }

  if (millis() - lastDraw >= 100) {
    lastDraw = millis();
    drawScreen();
  }
  if (millis() - lastReport >= 1000) {
    lastReport = millis();
    if (ecgReady) judgeSignal();
    report();
    resetWindow();
  }
}
