# Updating the instruments from the gateway

Design and limits: [decision 0006](../../docs/decisions/0006-signed-ota.md).

| Product | Board | Link | Firmware project |
| --- | --- | --- | --- |
| `m5core2-accel` | M5Stack Core2 (motion) | Wi-Fi | `devices/m5core2-accel` |
| `ttgo-spo2` | TTGO LoRa32 V1 + MAX30100 | USB serial | `devices` |

## Once

1. `python scripts/ota/ota_sign.py keygen` creates `~/.meddesk/ota_private.pem` (if it does not exist) and
   writes the public key into both projects. Keep a safe copy of the private key.
2. Flash each board by USB from the build PC: `pio run -t upload` in its project.

## Each release

On the build PC:

1. Raise `FW_VERSION` in the project's `include/version.h`.
2. `pio run` in the project.
3. `python scripts/ota/ota_sign.py pack <product>` writes `<product>-v<N>.mdota` in its build directory.
4. Copy the package and `ota_push.py` to the gateway.

On the gateway:

```sh
python3 ota_push.py auto <product>-v<N>.mdota
```

`auto` finds the motion sensor by its MQTT connection, and the SpO₂ board by the port its adapter reads.
An IP address or `/dev/serusbN` works too.

The board shows the progress and restarts. The Core2 shows `(verificando)` and the TTGO a `?` after the
version until the new one is confirmed.

`--no-confirm` (serial only) installs without confirming, to check that the previous version comes back. It
returns as soon as the adapter takes the port again, which restarts the board.

## When it refuses

| Answer | Meaning |
| --- | --- |
| `bad signature` | Signed with another key, or the header was changed |
| `not newer than the running version` | Raise `FW_VERSION` |
| `image does not match the signed hash` | The package is damaged or was changed |
| `running version not confirmed yet` | Wait for the confirmation, or for the rollback |
| `no board answering as ttgo-spo2` | Its firmware predates updates: flash it by USB once |
| `its adapter did not release the port` | The gateway runs an older adapter |
| `image is for another device`, `bad header`, `bad size` | Not a package for this device |
