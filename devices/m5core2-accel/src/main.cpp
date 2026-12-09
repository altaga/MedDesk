// Wearable edge node on the M5Stack Core2 for AWS (onboard MPU6886). It runs a movement model on the device
// (movement.h) and sends its raw output and the acceleration over Wi-Fi to MedDesk by MQTT, topic
// meddesk/accel (docs/protocols.md). Credentials: include/secrets.h.
//
// Screen: state, the model's probability for each class, and X/Y/Z in g. When the IMU is missing or stops
// answering the screen says so and shows no values.

#include <Arduino.h>
#include <ESPmDNS.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <mqtt_client.h>

#include "movement.h"
#include "ota.h"
#include "secrets.h"
#include "version.h"

constexpr uint32_t SAMPLE_MS = 20;       // 50 Hz
constexpr uint32_t DRAW_MS = 200;        // 5 Hz screen, drawn on the other core
constexpr uint32_t PRINT_MS = 200;       // 5 Hz serial
constexpr uint32_t STALE_MS = 500;       // no new sample -> no data
constexpr uint32_t SEND_MS = 40;         // 25 messages per second
constexpr uint32_t RETRY_MS = 5000;
constexpr uint32_t MOVE_MS = 500;        // repeats the last result, so it stays current at the gateway

// The panel is 320x240. In M5GFX, rotation 0 is landscape and rotation 1 would be portrait.
constexpr int SCREEN_W = 320, SCREEN_H = 240;

static M5Canvas canvas(&M5.Display);
// Pushing the screen takes longer than one sample period, so a task on core 0 draws. The mutex keeps it
// off the canvas while the update progress is drawn from the loop.
static SemaphoreHandle_t screenLock;
static volatile bool freshNow = false;
static volatile uint32_t updateDrawnAt = 0;
static bool imuReady = false;

static float ax = 0, ay = 0, az = 0;

// The last seconds of each axis for the traces, one point every other sample (25 Hz). Written by the loop,
// read by the draw task: a point drawn a moment late is harmless.
constexpr int TRACE_X = 28, TRACE_N = 204;
static float trace[3][TRACE_N];
static volatile int traceHead = 0, traceCount = 0;
static uint32_t lastData = 0;

struct KnownNetwork {
  const char *ssid, *password;
};
static const KnownNetwork NETWORKS[] = WIFI_NETWORKS;
static WiFiMulti wifiMulti;

// Scanning and joining block for seconds, so a task on core 0 does it and the sampling never waits. run()
// picks the strongest known network in range, and is called again whenever the link is lost.
static void wifiTask(void *) {
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) wifiMulti.run(8000);
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

static const char *linkText = "Add Wi-Fi to secrets.h";
static uint32_t seq = 0;

// ESP-IDF's MQTT client runs in its own task, so a gateway that does not answer never stalls the
// sampling or the screen (PubSubClient blocks while it reconnects).
static esp_mqtt_client_handle_t mqtt = nullptr;
static volatile bool mqttUp = false;
static char brokerUri[40];

static void onMqtt(void *, esp_event_base_t, int32_t event, void *) {
  if (event == MQTT_EVENT_CONNECTED) mqttUp = true;
  if (event == MQTT_EVENT_DISCONNECTED) mqttUp = false;
}

// MQTT_HOST is an IP address or a "name.local": a phone hotspot may hand out another address each
// time. Returns 0.0.0.0 when it is not found.
static IPAddress gatewayAddress() {
  IPAddress ip;
  if (ip.fromString(MQTT_HOST)) return ip;
  static bool mdnsReady = false;
  if (!mdnsReady) mdnsReady = MDNS.begin("core2-accel");
  String name = MQTT_HOST;
  name.replace(".local", "");
  return mdnsReady ? MDNS.queryHost(name, 1000) : IPAddress();
}

// Starts the client, and follows the gateway if its address changes while disconnected.
static void keepLink(uint32_t now) {
  static uint32_t lastTry = 0;
  if (!sizeof NETWORKS) return;
  if (WiFi.status() != WL_CONNECTED) {
    linkText = "Connecting Wi-Fi...";
    return;
  }
  if (mqttUp) {
    linkText = "Sending to MedDesk";
    return;
  }
  linkText = "MedDesk not answering";
  if (lastTry && now - lastTry < RETRY_MS) return;
  lastTry = now;

  IPAddress ip = gatewayAddress();
  if (ip == IPAddress()) return;
  char uri[sizeof brokerUri];
  snprintf(uri, sizeof uri, "mqtt://%s:%d", ip.toString().c_str(), MQTT_PORT);
  if (mqtt && !strcmp(uri, brokerUri)) return;  // the client retries by itself
  strcpy(brokerUri, uri);
  if (mqtt) {
    esp_mqtt_client_set_uri(mqtt, brokerUri);
    return;
  }
  esp_mqtt_client_config_t cfg = {};
  cfg.broker.address.uri = brokerUri;
  cfg.credentials.client_id = "core2-accel";
  cfg.credentials.username = "accel";
  cfg.credentials.authentication.password = MQTT_PASSWORD;
  cfg.session.keepalive = 15;
  mqtt = esp_mqtt_client_init(&cfg);
  esp_mqtt_client_register_event(mqtt, MQTT_EVENT_ANY, onMqtt, nullptr);
  esp_mqtt_client_start(mqtt);
}

// MedDesk mark (brand/assets/logo): two posts with slanted tops and a notched core, column by column.
static void drawMark(M5Canvas &g, int x, int y, int w, int gap, int h, int slant, int coreTop, int notch,
                     uint32_t body, uint32_t core) {
  for (int c = 0; c < w; c++) {
    const int top = slant * c / (w - 1);
    g.drawFastVLine(x + c, y + top, h - top, body);
    g.drawFastVLine(x + 3 * w + 2 * gap - 1 - c, y + top, h - top, body);
    const int dip = notch - notch * abs(2 * c - (w - 1)) / (w - 1);
    g.drawFastVLine(x + w + gap + c, y + coreTop + dip, h - coreTop - dip, core);
  }
}

constexpr uint32_t BRAND_LIGHT = 0xF7F9F8;
constexpr uint32_t BRAND_TEAL = 0x4FC3BE;

static void drawHeader() {
  drawMark(canvas, 8, 4, 7, 3, 24, 6, 11, 3, BRAND_LIGHT, BRAND_TEAL);
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextSize(1);
  canvas.setTextColor(BRAND_LIGHT);
  canvas.setCursor(42, 6);
  canvas.print("MedDesk");
  canvas.setFont(&fonts::Font0);
  canvas.drawFastHLine(0, 31, SCREEN_W, BRAND_TEAL);
}

static void drawSplash() {
  canvas.fillSprite(TFT_BLACK);
  drawMark(canvas, 115, 50, 24, 9, 79, 21, 35, 10, BRAND_LIGHT, BRAND_TEAL);
  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextSize(1);
  canvas.setTextColor(BRAND_LIGHT);
  canvas.setTextDatum(textdatum_t::top_center);
  canvas.drawString("MedDesk", SCREEN_W / 2, 152);
  canvas.setTextDatum(textdatum_t::top_left);
  canvas.setFont(&fonts::Font0);
  canvas.pushSprite(0, 0);
  delay(1500);
}

static void text(const char *s, int x, int y, int size, uint32_t color) {
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  canvas.setCursor(x, y);
  canvas.print(s);
}

static void textRight(const char *s, int y, int size, uint32_t color) {
  canvas.setTextSize(size);
  text(s, SCREEN_W - 8 - canvas.textWidth(s), y, size, color);
}

// 320x240: header with the state, the model's output for each class, and a trace per axis.
static void draw(bool fresh) {
  canvas.fillSprite(TFT_BLACK);
  drawHeader();
  // The state, with the names the gateway and the web page use. Without a link the gateway sees no device.
  const char *state = !mqttUp ? "NO LINK" : fresh ? "OK" : "NO SENSOR";
  textRight(state, 3, 2, mqttUp && fresh ? TFT_GREEN : TFT_ORANGE);
  textRight(otaPending() ? "Verifying update" : linkText, 21, 1, TFT_DARKGREY);

  if (!fresh) {
    text(imuReady ? "No sensor data" : "IMU not detected", 8, 100, 2, TFT_ORANGE);
    canvas.pushSprite(0, 0);
    return;
  }

  const Movement &m = movement();
  for (int i = 0; i < MOVE_CLASSES; i++) {
    const int y = 36 + 17 * i;
    text(MOVE_NAMES[i], 8, y, 2, TFT_WHITE);
    canvas.drawRect(172, y, 84, 15, TFT_DARKGREY);
    if (m.known) canvas.fillRect(174, y + 2, (int)(0.8f * m.percent[i] + 0.5f), 11, BRAND_TEAL);
    char value[8] = "--";
    if (m.known) snprintf(value, sizeof value, "%.0f%%", m.percent[i]);
    textRight(value, y, 2, TFT_WHITE);
  }

  // One trace per axis, fixed at +-2 g (what the model sees) with the live value on the right.
  canvas.drawFastHLine(0, 107, SCREEN_W, TFT_DARKGREY);
  const float axis[3] = {ax, ay, az};
  const uint32_t color[3] = {0xFF6B6B, BRAND_TEAL, 0xF2C14E};
  const int count = traceCount, head = traceHead;
  for (int i = 0; i < 3; i++) {
    const int mid = 110 + 42 * i + 21;
    canvas.drawFastHLine(TRACE_X, mid, TRACE_N, 0x2104);
    char name[2] = {"XYZ"[i], 0};
    text(name, 8, mid - 8, 2, color[i]);
    int px = 0, py = 0;
    for (int k = 0; k < count; k++) {
      const float v = constrain(trace[i][(head + TRACE_N - count + k) % TRACE_N], -2.0f, 2.0f);
      const int x = TRACE_X + k, y = mid - (int)(v * 9.5f);
      if (k) canvas.drawLine(px, py, x, y, color[i]);
      px = x;
      py = y;
    }
    char line[10];
    snprintf(line, sizeof line, "%+.2f", axis[i]);
    textRight(line, mid - 8, 2, TFT_WHITE);
  }
  canvas.pushSprite(0, 0);
}

// Shown while an update is received. Sampling and sending pause, so MedDesk marks the stream unavailable.
static void drawUpdate(int percent) {
  updateDrawnAt = millis();
  xSemaphoreTake(screenLock, portMAX_DELAY);
  canvas.fillSprite(TFT_BLACK);
  drawHeader();
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextSize(2);
  canvas.setCursor(8, 80);
  canvas.print("Updating firmware");
  canvas.drawRect(8, 120, 304, 24, TFT_WHITE);
  canvas.fillRect(10, 122, 300 * percent / 100, 20, BRAND_TEAL);
  canvas.setCursor(8, 160);
  canvas.printf("%d%%", percent);
  canvas.pushSprite(0, 0);
  xSemaphoreGive(screenLock);
}

static void drawTask(void *) {
  for (;;) {
    if (millis() - updateDrawnAt > 1000 || !updateDrawnAt) {  // not over the update progress
      xSemaphoreTake(screenLock, portMAX_DELAY);
      draw(freshNow);
      xSemaphoreGive(screenLock);
    }
    vTaskDelay(pdMS_TO_TICKS(DRAW_MS));
  }
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setRotation(0);  // landscape

  canvas.setColorDepth(8);
  canvas.createSprite(SCREEN_W, SCREEN_H);
  drawSplash();

  if (sizeof NETWORKS) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    for (const KnownNetwork &n : NETWORKS) wifiMulti.addAP(n.ssid, n.password);
    xTaskCreatePinnedToCore(wifiTask, "wifi", 6144, nullptr, 1, nullptr, 0);
  }

  imuReady = M5.Imu.isEnabled();
  screenLock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(drawTask, "draw", 8192, nullptr, 1, nullptr, 0);
  Serial.printf("\n=== Core2 accelerometer ===\nboard=%d imu_type=%d imu_ready=%d\n",
                (int)M5.getBoard(), (int)M5.Imu.getType(), imuReady);
}

void loop() {
  static uint32_t lastSample = 0, lastPrint = 0;
  uint32_t now = millis();

  M5.update();

  if (imuReady && now - lastSample >= SAMPLE_MS) {
    // Keeps the average at 50 Hz; after a long pause it starts over instead of catching up in a burst.
    lastSample = now - lastSample < 3 * SAMPLE_MS ? lastSample + SAMPLE_MS : now;
    if (M5.Imu.update()) {
      auto d = M5.Imu.getImuData();
      ax = d.accel.x;
      ay = d.accel.y;
      az = d.accel.z;
      if (lastData && now - lastData > STALE_MS) {
        movementGap();
        traceCount = 0;
      }
      lastData = now;
      static bool everyOther = false;
      everyOther = !everyOther;
      if (everyOther) {
        const int h = traceHead;
        trace[0][h] = ax;
        trace[1][h] = ay;
        trace[2][h] = az;
        traceHead = (h + 1) % TRACE_N;
        if (traceCount < TRACE_N) traceCount = traceCount + 1;
      }
      if (movementSample(ax, ay, az, d.gyro.x, d.gyro.y, d.gyro.z)) {
        const float *p = movement().percent;
        Serial.printf("model=%.1f,%.1f,%.1f,%.1f window_ms=%lu inference_ms=%lu\n", p[0], p[1], p[2], p[3],
                      (unsigned long)movementWindowMs(), (unsigned long)movementInferenceMs());
      }
    }
  }

  bool fresh = lastData != 0 && now - lastData < STALE_MS;
  freshNow = fresh;
  keepLink(now);
  otaLoop(mqttUp, drawUpdate);

  // Nothing is sent without a fresh sample, so the gateway marks the stream unavailable.
  static uint32_t lastSend = 0;
  if (fresh && mqttUp && now - lastSend >= SEND_MS) {
    lastSend = now;
    char msg[96];
    snprintf(msg, sizeof msg, "MDDEV1 ACC %lu %.4f %.4f %.4f", (unsigned long)seq++, ax, ay, az);
    esp_mqtt_client_publish(mqtt, "meddesk/accel", msg, 0, 0, 0);
  }

  // The model's last output. Only while samples are fresh, like everything else.
  static uint32_t lastMove = 0;
  if (fresh && mqttUp && movement().known && now - lastMove >= MOVE_MS) {
    lastMove = now;
    const float *p = movement().percent;
    char msg[64];
    snprintf(msg, sizeof msg, "MDDEV1 MODEL %lu %.1f %.1f %.1f %.1f", (unsigned long)seq++, p[0], p[1], p[2], p[3]);
    esp_mqtt_client_publish(mqtt, "meddesk/accel", msg, 0, 0, 0);
  }

  // With no sample to send, say that the board is here and its sensor is not.
  static uint32_t lastSay = 0;
  if (!fresh && mqttUp && now - lastSay >= 1000) {
    lastSay = now;
    char msg[48];
    snprintf(msg, sizeof msg, "MDDEV1 ACC-NOSENSOR %lu", (unsigned long)seq++);
    esp_mqtt_client_publish(mqtt, "meddesk/accel", msg, 0, 0, 0);
  }

  if (now - lastPrint >= PRINT_MS) {
    lastPrint = now;
    if (fresh) {
      Serial.printf("ax=%+.3f ay=%+.3f az=%+.3f link=%s\n", ax, ay, az, linkText);
    } else {
      Serial.println("accel=unavailable");
    }
  }
  delay(2);
}
