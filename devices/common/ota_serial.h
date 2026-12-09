// Signed firmware update over the USB serial link (docs/decisions/0006-signed-ota.md).
#pragma once

// Call every loop: it reads the gateway's commands. `sensorOk` means the running firmware is measuring;
// a new image can only be confirmed while it is true. `progress` is called while an image is received.
// It is the only reader of the serial port: any other line goes to `other`.
void otaSerialLoop(bool sensorOk, void (*progress)(int percent), void (*other)(const char *line) = nullptr);

// True while the running image is new and not yet confirmed.
bool otaPending();
