// Signed firmware update over USB serial, sent by the gateway (scripts/ota/ota_push.py). Shared by the
// serial boards; each one names itself with OTA_PRODUCT in its include/version.h.
//
// Gateway to board, one line each:
//   MDOTA?                    -> MDOTA HELLO <product> <version> <confirmed|pending>
//   MDOTA1 <product> <version> <size> <sha256 hex> <signature base64>
//                             -> MDOTA READY, or MDOTA ERR <why>
//     then the image in blocks of 1024 bytes, each answered with MDOTA ACK <bytes so far>
//                             -> MDOTA OK and restart, or MDOTA ERR <why>
//   MDOTA CONFIRM <version>   -> MDOTA CONFIRMED <version>
//
// The signature (ECDSA P-256, SHA-256) covers the header up to and including the hash and is checked
// before anything is written to flash. The private key stays on the build PC.
// A new image is provisional until the gateway confirms it, which proves the board can still be heard
// and can still hear. Without that, after 90 s or any restart, the previous image comes back.

#include <Arduino.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>

#include "ota_key.h"
#include "ota_serial.h"
#include "version.h"

// Without this the Arduino core marks a new image as good before setup() runs, which disables rollback.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

constexpr char PRODUCT[] = OTA_PRODUCT;
constexpr size_t BLOCK = 1024;
constexpr uint32_t BLOCK_TIMEOUT_MS = 5000;
constexpr uint32_t CONFIRM_LIMIT_MS = 90000;
bool unconfirmed = false;

bool pendingVerify() {
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
         state == ESP_OTA_IMG_PENDING_VERIFY;
}

void refuse(const char *why) { Serial.printf("MDOTA ERR %s\n", why); }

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

// Receives the image announced by a verified header. Returns only on failure.
void receive(size_t size, const char *expectedSha, void (*progress)(int)) {
  if (!Update.begin(size)) return refuse("no space");
  mbedtls_md_context_t md;
  mbedtls_md_init(&md);
  if (mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0) != 0 || mbedtls_md_starts(&md) != 0) {
    mbedtls_md_free(&md);
    Update.abort();
    return refuse("hash setup");
  }
  Serial.setTimeout(BLOCK_TIMEOUT_MS);
  Serial.println("MDOTA READY");

  static uint8_t block[BLOCK];
  size_t received = 0;
  int shown = -1;
  const char *failure = nullptr;
  while (received < size && !failure) {
    const size_t want = min(BLOCK, size - received);
    if (Serial.readBytes(block, want) != want) {
      failure = "timeout";
    } else if (mbedtls_md_update(&md, block, want) != 0 || Update.write(block, want) != want) {
      failure = "flash write";
    } else {
      received += want;
      const int percent = (int)(received * 100ULL / size);
      if (percent / 5 != shown / 5) {
        shown = percent;
        progress(percent);
      }
      Serial.printf("MDOTA ACK %u\n", (unsigned)received);
    }
  }
  Serial.setTimeout(1000);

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
    return refuse(failure);
  }
  if (!Update.end(true)) return refuse("image rejected");
  Serial.println("MDOTA OK");
  Serial.flush();
  delay(200);
  ESP.restart();
}

void install(const char *line, void (*progress)(int)) {
  char magic[8], product[24], sha[65], signature[140];
  unsigned long version = 0, size = 0;
  int end = 0;
  if (sscanf(line, "%7s %23s %lu %lu %64s %139s%n", magic, product, &version, &size, sha, signature, &end) != 6 ||
      line[end] != '\0' || strcmp(magic, "MDOTA1") != 0 || strlen(sha) != 64)
    return refuse("bad header");
  if (strcmp(product, PRODUCT) != 0) return refuse("image is for another device");

  // What was signed, rebuilt from the parsed values.
  char message[160];
  snprintf(message, sizeof message, "MDOTA1 %s %lu %lu %s", product, version, size, sha);
  if (!signatureValid(message, signature)) return refuse("bad signature");

  if (version <= FW_VERSION) return refuse("not newer than the running version");
  // Updating now would overwrite the only image known to work.
  if (unconfirmed) return refuse("running version not confirmed yet");
  const esp_partition_t *spare = esp_ota_get_next_update_partition(nullptr);
  if (!spare || size == 0 || size > spare->size) return refuse("bad size");
  receive(size, sha, progress);
}

void confirm(unsigned long version, bool sensorOk) {
  if (version != FW_VERSION) return refuse("another version is running");
  if (unconfirmed) {
    if (!sensorOk) return refuse("sensor is not measuring");
    if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) return refuse("could not confirm");
    unconfirmed = false;
  }
  Serial.printf("MDOTA CONFIRMED %d\n", FW_VERSION);
}

void command(const char *line, bool sensorOk, void (*progress)(int), void (*other)(const char *)) {
  unsigned long version = 0;
  if (!strcmp(line, "MDOTA?"))
    Serial.printf("MDOTA HELLO %s %d %s\n", PRODUCT, FW_VERSION, unconfirmed ? "pending" : "confirmed");
  else if (sscanf(line, "MDOTA CONFIRM %lu", &version) == 1)
    confirm(version, sensorOk);
  else if (!strncmp(line, "MDOTA1 ", 7))
    install(line, progress);
  else if (other)
    other(line);
}

}  // namespace

bool otaPending() { return unconfirmed; }

void otaSerialLoop(bool sensorOk, void (*progress)(int), void (*other)(const char *)) {
  static bool checked = false;
  if (!checked) {
    checked = true;
    unconfirmed = pendingVerify();
  }

  static char line[320];
  static size_t used = 0;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\n') {
      line[used] = '\0';
      used = 0;
      command(line, sensorOk, progress, other);
    } else if (used + 1 >= sizeof line) {
      used = 0;
    } else if (c != '\r') {
      line[used++] = c;
    }
  }

  if (unconfirmed && millis() >= CONFIRM_LIMIT_MS) {
    Serial.println("[ota] new image not confirmed, restoring the previous one");
    Serial.flush();
    esp_ota_mark_app_invalid_rollback_and_reboot();
    unconfirmed = false;  // only reached if there is no previous image to go back to
  }
}
