// Signed over-the-air update of the Core2.
//
// The gateway (scripts/ota/ota_push.py) connects to TCP port 3300 and sends one header line, then the image:
//   MDOTA1 m5core2-accel <version> <size> <sha256 hex> <signature base64>\n
// The signature (ECDSA P-256, SHA-256) covers the header up to and including the hash. The private key
// stays on the build PC; this file only knows the public key (include/ota_key.h).
//
// Order, so that nothing unauthenticated ever reaches the flash:
//   1. check the header: product, newer version, size, signature      -> "READY" or "ERR <why>"
//   2. write the image to the spare partition while hashing it
//   3. switch partitions only if the hash matches the signed one      -> "OK" and restart
// A new image must then reach MedDesk, or the bootloader goes back to the previous one.

#include <Arduino.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>

#include "ota.h"
#include "ota_key.h"
#include "version.h"

// Without this the Arduino core marks a new image as good before setup() runs, which disables rollback.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

constexpr uint16_t OTA_PORT = 3300;
constexpr char PRODUCT[] = "m5core2-accel";
constexpr uint32_t HEADER_TIMEOUT_MS = 2000;     // short: a silent client must not stall sampling for long
constexpr uint32_t DATA_TIMEOUT_MS = 10000;      // no byte for this long: abort
constexpr uint32_t TRANSFER_LIMIT_MS = 180000;
constexpr uint32_t HEALTHY_FOR_MS = 10000;       // a new image is confirmed after this long connected
constexpr uint32_t CONFIRM_LIMIT_MS = 90000;     // ... and rolled back if that never happens

WiFiServer server(OTA_PORT);
bool unconfirmed = false;   // the running image is new and not yet confirmed

bool pendingVerify() {
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
         state == ESP_OTA_IMG_PENDING_VERIFY;
}

bool readLine(WiFiClient &client, char *line, size_t size) {
  size_t used = 0;
  const uint32_t start = millis();
  while (millis() - start < HEADER_TIMEOUT_MS) {
    const int c = client.read();
    if (c < 0) {
      if (!client.connected()) return false;
      delay(1);
      continue;
    }
    if (c == '\n') {
      line[used] = '\0';
      return true;
    }
    if (used + 1 >= size) return false;
    line[used++] = (char)c;
  }
  return false;
}

bool signatureValid(const char *message, const char *signatureB64) {
  uint8_t signature[96];
  size_t signatureLen = 0;
  if (mbedtls_base64_decode(signature, sizeof signature, &signatureLen, (const unsigned char *)signatureB64,
                            strlen(signatureB64)) != 0)
    return false;
  uint8_t hash[32];
  if (mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const unsigned char *)message, strlen(message),
                 hash) != 0)
    return false;
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  const bool ok =
      mbedtls_pk_parse_public_key(&key, (const unsigned char *)OTA_PUBLIC_KEY, sizeof OTA_PUBLIC_KEY) == 0 &&
      mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, sizeof hash, signature, signatureLen) == 0;
  mbedtls_pk_free(&key);
  return ok;
}

void refuse(WiFiClient &client, const char *why) {
  client.printf("ERR %s\n", why);
  Serial.printf("ota: refused: %s\n", why);
}

// Receives the image announced by a verified header. Returns only on failure.
void receive(WiFiClient &client, size_t size, const char *expectedSha, void (*progress)(int)) {
  if (!Update.begin(size)) return refuse(client, "no space");
  mbedtls_md_context_t md;
  mbedtls_md_init(&md);
  if (mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) != 0 || mbedtls_md_starts(&md) != 0) {
    mbedtls_md_free(&md);
    Update.abort();
    return refuse(client, "hash setup");
  }
  client.print("READY\n");

  static uint8_t chunk[1024];
  size_t received = 0;
  int shown = -1;
  const uint32_t start = millis();
  uint32_t lastByte = start;
  const char *failure = nullptr;
  while (received < size && !failure) {
    const size_t want = min(sizeof chunk, size - received);
    const int n = client.available() ? client.read(chunk, want) : 0;
    if (n > 0) {
      lastByte = millis();
      mbedtls_md_update(&md, chunk, n);
      if (Update.write(chunk, n) != (size_t)n) failure = "flash write";
      received += n;
      const int percent = (int)(received * 100ULL / size);
      if (percent / 5 != shown / 5) {
        shown = percent;
        progress(percent);
      }
    } else {
      if (!client.connected()) failure = "connection lost";
      else if (millis() - lastByte > DATA_TIMEOUT_MS) failure = "timeout";
      delay(1);
    }
    if (millis() - start > TRANSFER_LIMIT_MS) failure = "too slow";
  }

  uint8_t hash[32];
  mbedtls_md_finish(&md, hash);
  mbedtls_md_free(&md);
  if (!failure) {
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", hash[i]);
    if (strcmp(hex, expectedSha) != 0) failure = "image does not match the signed hash";
  }
  if (failure) {
    Update.abort();
    return refuse(client, failure);
  }
  if (!Update.end(true)) return refuse(client, "image rejected");
  client.print("OK\n");
  client.flush();
  Serial.println("ota: installed, restarting");
  delay(500);
  ESP.restart();
}

void serve(WiFiClient &client, void (*progress)(int)) {
  char line[320], magic[8], product[24], sha[65], signature[140];
  unsigned long version = 0, size = 0;
  int end = 0;
  if (!readLine(client, line, sizeof line) ||
      sscanf(line, "%7s %23s %lu %lu %64s %139s%n", magic, product, &version, &size, sha, signature, &end) != 6 ||
      line[end] != '\0' || strcmp(magic, "MDOTA1") != 0 || strlen(sha) != 64)
    return refuse(client, "bad header");
  if (strcmp(product, PRODUCT) != 0) return refuse(client, "image is for another device");

  // What was signed, rebuilt from the parsed values.
  char message[160];
  snprintf(message, sizeof message, "MDOTA1 %s %lu %lu %s", product, version, size, sha);
  if (!signatureValid(message, signature)) return refuse(client, "bad signature");

  if (version <= FW_VERSION) return refuse(client, "not newer than the running version");
  // Updating now would overwrite the only image known to work.
  if (pendingVerify()) return refuse(client, "running version not confirmed yet");
  const esp_partition_t *spare = esp_ota_get_next_update_partition(nullptr);
  if (!spare || size == 0 || size > spare->size) return refuse(client, "bad size");

  Serial.printf("ota: receiving version %lu (%lu bytes)\n", version, size);
  receive(client, size, sha, progress);
}

// Keeps a new image once it has proved it reaches MedDesk; otherwise goes back.
void confirm(bool healthy) {
  static bool checked = false;
  static uint32_t healthySince = 0;
  if (!checked) {
    checked = true;
    unconfirmed = pendingVerify();
    if (unconfirmed) Serial.println("ota: new image, waiting to reach MedDesk");
  }
  if (!unconfirmed) return;
  const uint32_t now = millis();
  if (!healthy) healthySince = 0;
  else if (!healthySince) healthySince = now;
  if (healthySince && now - healthySince >= HEALTHY_FOR_MS) {
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
      unconfirmed = false;
      Serial.println("ota: new image confirmed");
    }
  } else if (now >= CONFIRM_LIMIT_MS) {
    Serial.println("ota: new image never reached MedDesk, restoring the previous one");
    delay(200);
    esp_ota_mark_app_invalid_rollback_and_reboot();
    unconfirmed = false;   // only reached if there is no previous image to go back to
  }
}

}  // namespace

bool otaPending() { return unconfirmed; }

void otaLoop(bool healthy, void (*progress)(int)) {
  confirm(healthy);
  static bool listening = false;
  if (WiFi.status() != WL_CONNECTED) return;
  if (!listening) {
    server.begin();
    listening = true;
    Serial.printf("ota: version %d listening on %s:%u\n", FW_VERSION, WiFi.localIP().toString().c_str(), OTA_PORT);
  }
  WiFiClient client = server.accept();
  if (!client) return;
  serve(client, progress);
  client.stop();
}
