# Scripts

| File | What it does |
| --- | --- |
| [build_qnx.sh](build_qnx.sh) | Cross-compiles the services for QNX 8.0 |
| [install.sh](install.sh) | Installs them on the Raspberry Pi |
| [netrestart.sh](netrestart.sh) | Restarts the network stack, with a reboot armed as a safety net |
| [add_wifi.sh](add_wifi.sh) | Adds a Wi-Fi network to the Raspberry Pi |
| [export_fhir.py](export_fhir.py) | Turns a recording into a FHIR R4 bundle |
| [ota/](ota/) | Signs a firmware update and sends it to a board |
| [web/](web/) | The web view's bridge, and the WebRTC library built for QNX |

## Updating the instruments from the gateway

Design and limits: [decision 0006](../docs/decisions.md#0006-firmware-updates-are-signed-on-the-build-pc-and-delivered-by-the-gateway).

| Product | Board | Link | Firmware project |
| --- | --- | --- | --- |
| `m5core2-accel` | M5Stack Core2 (motion) | Wi-Fi | `devices/m5core2-accel` |
| `ttgo-spo2` | TTGO LoRa32 V1 + MAX30100 | USB serial | `devices/ttgo-spo2` |
| `ttgo-ecg` | TTGO LoRa32 V1 + MAX30003 | USB serial | `devices/ttgo-ecg` |

### Once

1. `python scripts/ota/ota_sign.py keygen` creates `~/.meddesk/ota_private.pem` (if it does not exist) and
   writes the public key into each project. Keep a safe copy of the private key.
2. Flash each board by USB from the build PC: `pio run -t upload` in its project.

### Each release

On the build PC:

1. Raise `FW_VERSION` in the project's `include/version.h`.
2. `pio run` in the project.
3. `python scripts/ota/ota_sign.py pack <product>` writes `<product>-v<N>.mdota` in its build directory.
4. Copy the package and `ota_push.py` to the gateway.

On the gateway:

```sh
python3 ota_push.py auto <product>-v<N>.mdota
```

`auto` finds the motion sensor by its MQTT connection, and a serial board by the port its adapter reads.
An IP address or `/dev/serusbN` works too.

The board shows the progress and restarts. Until the new version is confirmed, the screen says it is verifying.

`--no-confirm` (serial only) installs without confirming, to check that the previous version comes back. It
returns as soon as the adapter takes the port again, which restarts the board.

### When it refuses

| Answer | Meaning |
| --- | --- |
| `bad signature` | Signed with another key, or the header was changed |
| `not newer than the running version` | Raise `FW_VERSION` |
| `image does not match the signed hash` | The package is damaged or was changed |
| `running version not confirmed yet` | Wait for the confirmation, or for the rollback |
| `no board answering as <product>` | Its firmware predates updates: flash it by USB once |
| `its adapter did not release the port` | The gateway runs an older adapter |
| `image is for another device`, `bad header`, `bad size` | Not a package for this device |

## Web view

Design and limits: [decision 0007](../docs/decisions.md#0007-viewers-on-the-web-connect-to-the-gateway-by-webrtc). The page and its API are in
[`dashboard/`](../dashboard/) (`api/`, `vercel.json`).

### Once

1. In `dashboard/`: `vercel link`, then add a Redis store (`vercel integration add upstash/upstash-kv`).
2. Set three random secrets of at least 32 characters as production environment variables:
   `ACCESS_KEY` (what viewers type), `SESSION_SECRET` and `INGEST_SECRET` (what the gateway signs with).
3. `vercel deploy --prod`.
4. Build `rtcpeer` with [`web/build.sh`](web/build.sh).
5. On the gateway, in the MedDesk directory: copy `bridge.py` and `start.sh` to `cloud/`, `rtcpeer` to
   `build/`, and put `INGEST_SECRET` in `cloud/ingest.secret` (mode 600).

### Each time the gateway boots

```sh
sh cloud/start.sh https://<project>.vercel.app    # sh cloud/start.sh stop to stop
```

Its log is `cloud/bridge.log`. `start.sh` passes the operator key, so web viewers get the fault buttons while
the supervisor runs with `--fault-injection` (see [decision 0007](../docs/decisions.md#0007-viewers-on-the-web-connect-to-the-gateway-by-webrtc)). To
make the web view watch-only, remove `--operator-key-file` from `start.sh`.

## WebRTC data channels on QNX

A feasibility port of [libdatachannel](https://github.com/paullouisageneau/libdatachannel) v0.24.8 to
QNX 8.0 on aarch64. The web view uses it ([`web/rtcpeer.cpp`](web/rtcpeer.cpp)); `build.sh` builds
that program too.

### Build and test

```sh
bash scripts/web/build.sh /path/to/work      # clones the pinned sources, patches, builds
scp /path/to/work/out/rtctest <target>:/tmp/ && ssh <target> /tmp/rtctest loop
```

`rtctest answer <offer file> <answer file> <seconds>` answers an offer made by a browser and echoes what
arrives, with the two session descriptions copied by hand.

### What had to change for QNX

| Problem | Fix |
| --- | --- |
| libjuice did not know QNX and drew ICE credentials from `rand()` | `qnx-libjuice-random.patch`: OpenSSL's generator, abort if it fails |
| usrsctp declared `sockaddr_conn` without the BSD length byte (bind failed with `EAFNOSUPPORT`) | `qnx-usrsctp-sockaddr.patch` and `-DHAVE_SCONN_LEN` |
| `CMSG_ALIGN` is only declared for the QNX kernel | defined on the command line |

Media tracks and the library's WebSocket support are compiled out. TLS is the OpenSSL 3 that QNX ships.

### Measured on a Raspberry Pi 5

- Two peers in one process: channel open after 88 ms; 1000 messages of 10 kB out and back in 1.4 s.
- A Chromium browser on the same LAN: channel open after 80 ms; 200 of 200 echoes of 1.3 kB; round trip
  3 ms median, 5.7 ms at the 95th percentile; direct UDP.

Not tested: a browser outside the LAN (needs a STUN server, and behind some NATs a TURN relay), long runs,
several viewers at once.
