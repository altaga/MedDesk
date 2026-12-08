// Signed firmware update over the USB serial link (docs/decisions/0006-signed-ota.md).
#pragma once

// Call every loop: it reads the gateway's commands. `sensorOk` means the running firmware is measuring;
// a new image can only be confirmed while it is true. `progress` is called while an image is received.
void otaSerialLoop(bool sensorOk, void (*progress)(int percent));

// True while the running image is new and not yet confirmed.
bool otaPending();
