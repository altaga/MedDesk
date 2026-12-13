# Build and run

Written for whoever has to verify that MedDesk builds for and runs on QNX 8.0. It assumes you already have a
QNX license, the SDP and a board that boots.

| Item | Version used |
| --- | --- |
| Operating system | QNX 8.0, Quick Start Target Image for Raspberry Pi 5 of 2026-09-02 (kernel 2026-06-05) |
| Target | Raspberry Pi 5, 8 GB, `aarch64le` |
| Toolchain | QNX SDP 8.0.6, `ntoaarch64-gcc` 12.2.0 |
| Dashboard | Node.js 22 |
| Firmware | PlatformIO, Arduino framework |
| QEMU | not tested |

Getting the license, the SDP and a first boot is covered by a separate
[codelab draft](codelab/qnx-rpi5-setup-from-signup.md).

## 1. Services, on the build computer

The services are cross-compiled. The compiler on the Raspberry Pi image lacks a header the serial adapters need
(`sys/dcmd_chr.h`).

```sh
QNX_SDP=<directory with qnxsdp-env.sh> bash scripts/build_qnx.sh      # results in build-qnx/
```

That produces seven QNX programs and `test_hub`. On Windows, run it from Git Bash.

## 2. Dashboard, on the build computer

```sh
cd dashboard && npm ci && npm run build      # results in dashboard/dist/
```

## 3. Copy to the Raspberry Pi

`<target>` is the board's SSH name. The services expect to be started from this directory.

```sh
ssh <target> mkdir -p meddesk/build meddesk/dashboard
scp -r config scripts <target>:meddesk/
scp build-qnx/* <target>:meddesk/build/
scp -r dashboard/dist <target>:meddesk/dashboard/
```

The ECG and SpO₂ boards need QNX's USB serial driver, which the Quick Start image does not include. Copy it from
the SDP, as root, to `/system/bin/devc-serusb`, owned by root and not writable by anyone else:

```
<SDP>/target/qnx/aarch64le/sbin/devc-serusb
```

The supervisor starts the driver. Do not start it by hand as well.

## 4. Install and start, on the Raspberry Pi

```sh
cd meddesk
sudo sh scripts/install.sh
sudo /usr/local/meddesk/bin/meddesk-supervisor --config config/system.example.conf --bin /usr/local/meddesk/bin
```

Programs are installed on a different file system from the recordings on purpose
([decision 0004](decisions/0004-nothing-critical-waits-for-the-disk.md)). Stop everything with Ctrl+C.

`--fault-injection` at the end of the last command turns on the kill and freeze buttons.

## 5. Open the dashboard

The gateway listens on the board's loopback interface only, so the page is reached through SSH:

```sh
ssh -L 8080:127.0.0.1:8080 <target>          # then open http://localhost:8080
```

Sign in with a key that the gateway created on its first start, in `meddesk/data/secrets/`: `viewer.key` to watch,
`operator.key` to record and inject faults. Read it with `sudo cat`.

Without any instrument connected, the page opens, all processes are healthy and every instrument says
**No device**. That already shows the services running on QNX.

## 6. Instruments

Wiring is in [hardware](hardware.md). Each board is a PlatformIO project:

| Board | Project |
| --- | --- |
| SpO₂ | [`devices/ttgo-spo2/`](../devices/ttgo-spo2/) |
| ECG | [`devices/ttgo-ecg/`](../devices/ttgo-ecg/) |
| Wearable | [`devices/m5core2-accel/`](../devices/m5core2-accel/) |

- Both USB boards can go into any port, in any order: each adapter finds its board by what it says.
- The wearable needs `include/secrets.h`, made from `secrets.example.h`, and the same password of 16 to 64
  characters in `meddesk/data/secrets/accel.mqtt` on the Raspberry Pi.
- The wearable's Edge Impulse model cannot be redistributed. Without it the firmware sends acceleration only.

## 7. Check it

```sh
cmake -S services -B build-host && cmake --build build-host && ctest --test-dir build-host     # any computer
python -m unittest discover -s tests/unit                                                     # any computer
./build/test_hub                                                                              # on the Raspberry Pi
```

What each test covers, and which ones are out of date, is in [tests/](../tests/).
The QNX-specific behaviour can be seen alone, without instruments, in the
[priority inheritance codelab](codelab/priority-inheritance/).
