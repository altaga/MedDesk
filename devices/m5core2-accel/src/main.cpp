// Accelerometer of the M5Stack Core2 for AWS (onboard MPU6886), shown on screen and sent over
// Wi-Fi to MedDesk by MQTT, topic meddesk/accel (docs/protocols.md). Credentials: include/secrets.h.
//
// Screen and serial (115200) show X/Y/Z in g, the magnitude and a live trace of
// the magnitude. At rest the magnitude is close to 1 g (gravity). When the IMU
// is missing or stops answering the screen says so and shows no values.

#include <Arduino.h>
#include <ESPmDNS.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <math.h>
#include <mqtt_client.h>

#include "ota.h"
#include "secrets.h"
#include "version.h"

constexpr uint32_t SAMPLE_MS = 20;       // 50 Hz
constexpr uint32_t DRAW_MS = 100;        // 10 Hz screen
constexpr uint32_t PRINT_MS = 200;       // 5 Hz serial
constexpr uint32_t STALE_MS = 500;       // no new sample -> "sin datos"
constexpr uint32_t SEND_MS = 40;         // 25 messages per second
constexpr uint32_t RETRY_MS = 5000;
constexpr float TRACE_RANGE_G = 1.0f;    // trace shows 1 g +/- this

constexpr int TRACE_LEN = 320;
constexpr int TRACE_TOP = 140;
constexpr int TRACE_H = 98;

static float trace[TRACE_LEN];
static int traceHead = 0;
static M5Canvas canvas(&M5.Display);
static bool imuReady = false;

static float ax = 0, ay = 0, az = 0, mag = 0;
static uint32_t lastData = 0;

static const char *linkText = "Falta Wi-Fi en secrets.h";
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
  if (!WIFI_SSID[0]) return;
  if (WiFi.status() != WL_CONNECTED) {
    linkText = "Conectando Wi-Fi...";
    return;
  }
  if (mqttUp) {
    linkText = "Enviando a MedDesk";
    return;
  }
  linkText = "MedDesk no responde";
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

static int traceY(float g) {
  float d = constrain(g - 1.0f, -TRACE_RANGE_G, TRACE_RANGE_G);
  return TRACE_TOP + TRACE_H / 2 - (int)(d / TRACE_RANGE_G * (TRACE_H / 2));
}

static void draw(bool fresh) {
  canvas.fillSprite(TFT_BLACK);
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextSize(2);
  canvas.setCursor(8, 6);
  canvas.print("Acelerometro");
  canvas.setTextSize(1);
  canvas.setCursor(168, 4);
  canvas.setTextColor(mqttUp ? TFT_GREEN : TFT_ORANGE);
  canvas.print(linkText);
  canvas.setCursor(168, 18);
  canvas.setTextColor(TFT_DARKGREY);
  canvas.printf("firmware v%d%s", FW_VERSION, otaPending() ? " (verificando)" : "");
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextSize(2);

  if (!fresh) {
    canvas.setCursor(8, 60);
    canvas.setTextColor(TFT_ORANGE);
    canvas.print(imuReady ? "Sin datos del sensor" : "IMU no detectado");
    canvas.pushSprite(0, 0);
    return;
  }

  canvas.setTextSize(3);
  canvas.setCursor(8, 34);
  canvas.printf("X %+6.2f g", ax);
  canvas.setCursor(8, 62);
  canvas.printf("Y %+6.2f g", ay);
  canvas.setCursor(8, 90);
  canvas.printf("Z %+6.2f g", az);
  canvas.setTextSize(2);
  canvas.setCursor(8, 118);
  canvas.printf("|a| %.2f g", mag);

  canvas.drawFastHLine(0, traceY(1.0f), TRACE_LEN, TFT_DARKGREY);
  for (int i = 1; i < TRACE_LEN; i++) {
    float a = trace[(traceHead + i - 1) % TRACE_LEN];
    float b = trace[(traceHead + i) % TRACE_LEN];
    canvas.drawLine(i - 1, traceY(a), i, traceY(b), TFT_CYAN);
  }
  canvas.pushSprite(0, 0);
}

// Shown while an update is received. Sampling and sending pause, so MedDesk marks the stream unavailable.
static void drawUpdate(int percent) {
  canvas.fillSprite(TFT_BLACK);
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextSize(2);
  canvas.setCursor(8, 80);
  canvas.print("Actualizando firmware");
  canvas.drawRect(8, 120, 304, 24, TFT_WHITE);
  canvas.fillRect(10, 122, 300 * percent / 100, 20, TFT_CYAN);
  canvas.setCursor(8, 160);
  canvas.printf("%d%%", percent);
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setRotation(1);

  canvas.setColorDepth(8);
  canvas.createSprite(320, 240);
  for (int i = 0; i < TRACE_LEN; i++) trace[i] = 1.0f;

  if (WIFI_SSID[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  imuReady = M5.Imu.isEnabled();
  Serial.printf("\n=== Core2 accelerometer ===\nboard=%d imu_type=%d imu_ready=%d\n",
                (int)M5.getBoard(), (int)M5.Imu.getType(), imuReady);
}

void loop() {
  static uint32_t lastSample = 0, lastDraw = 0, lastPrint = 0;
  uint32_t now = millis();

  M5.update();

  if (imuReady && now - lastSample >= SAMPLE_MS) {
    lastSample = now;
    if (M5.Imu.update()) {
      auto d = M5.Imu.getImuData();
      ax = d.accel.x;
      ay = d.accel.y;
      az = d.accel.z;
      mag = sqrtf(ax * ax + ay * ay + az * az);
      trace[traceHead] = mag;
      traceHead = (traceHead + 1) % TRACE_LEN;
      lastData = now;
    }
  }

  bool fresh = lastData != 0 && now - lastData < STALE_MS;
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

  if (now - lastDraw >= DRAW_MS) {
    lastDraw = now;
    draw(fresh);
  }
  if (now - lastPrint >= PRINT_MS) {
    lastPrint = now;
    if (fresh) {
      Serial.printf("ax=%+.3f ay=%+.3f az=%+.3f mag=%.3f link=%s\n", ax, ay, az, mag, linkText);
    } else {
      Serial.println("accel=unavailable");
    }
  }
  delay(2);
}
