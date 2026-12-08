// Signed over-the-air update (docs/decisions/0006-signed-ota.md).
#pragma once
#include <stddef.h>

// Call every loop. `healthy` means the running firmware reaches MedDesk: a freshly installed image is
// kept only after it has been healthy for a while, otherwise the previous one is restored.
// `progress` is called while an update is being received (percent 0..100), to show it on screen.
void otaLoop(bool healthy, void (*progress)(int percent));

// True while the running image is new and not yet confirmed.
bool otaPending();
