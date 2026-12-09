// The screen of the 128x64 boards (SpO2 and ECG), so that both look the same:
//   top      MedDesk mark and name, and the instrument's state as a filled label
//   middle   the reading in large digits, with its name and unit beside it
//   bottom   the live curve
#pragma once
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>

constexpr int SCREEN_CURVE_POINTS = 128;  // one per column
constexpr int SCREEN_CURVE_TOP = 43, SCREEN_CURVE_BOTTOM = 63;

// MedDesk mark (brand/assets/logo): two posts with slanted tops and a notched core, column by column.
inline void screenMark(Adafruit_SSD1306 &d, int x, int y, int w, int gap, int h, int slant, int coreTop, int notch) {
  for (int c = 0; c < w; c++) {
    const int top = slant * c / (w - 1);
    d.drawFastVLine(x + c, y + top, h - top, SSD1306_WHITE);
    d.drawFastVLine(x + 3 * w + 2 * gap - 1 - c, y + top, h - top, SSD1306_WHITE);
    const int dip = notch - notch * abs(2 * c - (w - 1)) / (w - 1);
    d.drawFastVLine(x + w + gap + c, y + coreTop + dip, h - coreTop - dip, SSD1306_WHITE);
  }
}

inline void screenHeader(Adafruit_SSD1306 &d, const char *state) {
  screenMark(d, 0, 0, 3, 1, 11, 2, 5, 1);
  d.setTextColor(SSD1306_WHITE);
  d.setTextWrap(false);
  d.setTextSize(1);
  d.setCursor(14, 2);
  d.print(F("MedDesk"));
  if (*state) {
    const int width = 6 * strlen(state);
    d.fillRect(128 - width - 3, 0, width + 3, 11, SSD1306_WHITE);
    d.setTextColor(SSD1306_BLACK);
    d.setCursor(128 - width - 1, 2);
    d.print(state);
    d.setTextColor(SSD1306_WHITE);
  }
}

inline void screenSplash(Adafruit_SSD1306 &d) {
  d.clearDisplay();
  screenMark(d, 42, 2, 12, 4, 40, 10, 18, 5);
  d.setTextColor(SSD1306_WHITE);
  d.setTextSize(2);
  d.setCursor(22, 48);
  d.print(F("MedDesk"));
  d.display();
  delay(1500);
}

// Shown while an update is received. Measuring pauses.
inline void screenUpdate(Adafruit_SSD1306 &d, int percent) {
  d.clearDisplay();
  screenHeader(d, "");
  d.setCursor(0, 16);
  d.print(F("Updating firmware"));
  d.drawRect(0, 28, 128, 12, SSD1306_WHITE);
  d.fillRect(2, 30, 124 * percent / 100, 8, SSD1306_WHITE);
  d.setCursor(0, 48);
  d.printf("%d%%", percent);
  d.display();
}

// value: whole number, or 0 or less for "no reading" (shown as --).
// curve: ring of SCREEN_CURVE_POINTS values, oldest at `head`; null draws a flat line.
// minSpan: the curve is never magnified beyond this range, so noise on a quiet line stays small.
inline void screenReading(Adafruit_SSD1306 &d, const char *state, float value, const char *name, const char *unit,
                          const float *curve, int head, float minSpan) {
  d.clearDisplay();
  screenHeader(d, state);

  d.setTextSize(3);
  d.setCursor(0, 15);
  if (value > 0) d.printf("%.0f", value);
  else d.print(F("--"));
  d.setTextSize(1);
  d.setCursor(62, 15);
  d.print(name);
  d.setTextSize(2);
  d.setCursor(62, 25);
  d.print(unit);

  const int middle = (SCREEN_CURVE_TOP + SCREEN_CURVE_BOTTOM) / 2;
  if (!curve) {
    d.drawFastHLine(0, middle, SCREEN_CURVE_POINTS, SSD1306_WHITE);
  } else {
    float low = curve[0], high = curve[0];
    for (int i = 1; i < SCREEN_CURVE_POINTS; i++) {
      low = min(low, curve[i]);
      high = max(high, curve[i]);
    }
    const float span = max(high - low, minSpan);
    low -= (span - (high - low)) / 2;
    int previous = middle;
    for (int x = 0; x < SCREEN_CURVE_POINTS; x++) {
      const float v = curve[(head + x) % SCREEN_CURVE_POINTS];
      const int y = SCREEN_CURVE_BOTTOM - (int)((v - low) / span * (SCREEN_CURVE_BOTTOM - SCREEN_CURVE_TOP));
      if (x > 0) d.drawLine(x - 1, previous, x, y, SSD1306_WHITE);
      previous = y;
    }
  }
  d.display();
}
