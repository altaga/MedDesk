# QNX on Raspberry Pi 5 (8 GB): development resources

Collected 2026-12-01. Sources read directly are marked ✅; sources seen only in search results are
marked 🔎.

> Scope: "everything on the internet" cannot be guaranteed. This list covers official QNX
> documentation, official repositories, codelabs and the most relevant community sources found.

## 1. Quick start (prebuilt image, recommended)

- ✅ **QSTI for Raspberry Pi (Quick Start Target Image)** — https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/intro.html
  - Requirements: Pi 4 or Pi 5 with **8 GB RAM or more** (recommended by the guide), microSD of at least 32 GB, USB keyboard and mouse (not Bluetooth), HDMI.
  - Steps: non-commercial QNX SDP 8.0 license (https://www.qnx.com/getqnx) → install QNX Software Center → install SDP 8.0 → install package `com.qnx.qnx800.quickstart.rpi5` → flash the `.img` with Raspberry Pi Imager ("Use custom").
  - Included samples: `gles2-gears`, `gles2-maze`, `vkcubepp`.
- ✅ **QNX OS on Raspberry Pi (system concepts)** — https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/qnxos_on_rpi.html
  - Shell (bash in QSTI, toybox utilities), file system (`/boot` FAT, `/data`, `/usr`, `/dev/shmem`), processes (`pidin`), resource managers.
  - Useful commands: `pidin info`, `pidin syspage=asinfo`, `cat /proc/vm/stats` (as root), `ls /dev/gpio` (`rpi_gpio` driver).
- 🔎 QSTI install and configuration guides: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/install.html and .../qsti/configure.html
- 🔎 Next steps: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti/next-steps.html

## 2. Building your own image (BSP)

- ✅ **BSP 8.0 for Raspberry Pi 5 (BCM2712), user guide** — https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp_raspberrypi.bcm2712.rpi5_8.0/topic/about.html
  - Supports Pi 5 **4 GB and 8 GB**, 64-bit only. Covers BSP structure, command-line or QNX Momentics IDE builds, microSD preparation and boot.
  - Hardware setup: use only the board's supply; **Raspberry Pi Debug Probe** for the UART console.
  - Other pages: Set up the hardware (https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp_raspberrypi.bcm2712.rpi5_8.0/topic/bsp_hw.html), Boot the board (…/topic/bsp_boot_board.html), System Layout (…/topic/hw_memory_layout.html), Driver Commands (…/topic/driver_commands.html), BSP Utilities (…/topic/bsp_utilities.html).
  - Drivers listed in the release notes (January 2026 build): Startup, I2C, Network, SD/MMC, Serial, SPI, PCI, USB OTG host, Watchdog. Release notes: https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp.releasenotes/topic/rel_sdp80.bsp.broadcom.rpi5.bcm2712.html
  - Graphics (Screen): https://www.qnx.com/developers/docs/BSP8.0/com.qnx.doc.bsp.releasenotes/topic/rel_gfx.sdp80.PUA2025-010.bsp.broadcom.rpi5.bcm2712.html
- 🔎 Pi 5 BSP source on GitHub: https://github.com/qnx/bsp_raspberrypi-bcm2712-rpi5 (mirror: https://gitee.com/welbon/bsp_raspberrypi-bcm2712-rpi5)
- 🔎 Custom image builder (CI/CD, Pi 4, Pi 5, QEMU): https://github.com/CICD-LTTS/ltts_qnx-image-build
- 🔎 Custom target image builds: https://gitlab.com/qnx/custom-target-image-builds/repo
- 🔎 QNX 8.0 Quick Start image for Raspberry Pi: https://gitlab.com/qnx/quick-start-images/raspberry-pi-qnx-8.0-quick-start-image
- 🔎 Video "Build a Custom QNX OS Image: Raspberry Pi 5 & x86-64 BSP Tutorial": https://www.youtube.com/watch?v=Ebqk64WpAL8

## 3. Development, build and debugging

- ✅ **Native development on the Pi (QNX Self-hosted Developer Desktop)** — https://qnx.software/en/blog/2026/developer-desktop-for-pi-4-and-5 (formerly devblog.qnx.com). Builds C/C++ with GCC, Clang, CMake and Ninja and debugs on the same machine. Guide: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.qdd/topic/about.html
- 🔎 **QNX Toolkit for VS Code** (remote debugging with `qnx-gdb`, pdebug). Remote file operations: https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxtoolkit.user_guide/topic/remote_file_system_operations.html
- 🔎 **CLion** with QNX projects, QEMU and Pi 5 over SSH: https://blog.jetbrains.com/clion/2026/11/getting-started-with-qnx/ — https://www.jetbrains.com/help/clion/qnx.html
- 🔎 VS Code remote debugging on QNX 8.0 (another board, example port/IP): https://olof-astrand.medium.com/adding-intellisense-and-remote-gdb-debugging-in-visual-studio-code-4d98c097519c

## 4. Official samples and demos

- ✅ **QNX-AI-workshop** — https://github.com/qnx/QNX-AI-workshop. Hand landmark detection with TFLite (MediaPipe) on Pi 5, plus ROS 2. Steps: `sudo ./configure.sh`, `./build.sh` (colcon), `./start.sh --ros-args -p camera_unit:=5`. Tested cameras: Pi Camera Module 3, Logitech C270/C920. Slides: https://github.com/qnx/QNX-AI-workshop/blob/main/qnx-aiworkshop-slides.pdf
- 🔎 **Raspberry Pi hardware component samples** (GPIO, sensors; C and Python; tested on Pi 4B, maintainer says it should work on Pi 5): https://github.com/qnx/Raspberry-Pi-Hardware-Component-Samples and https://gitlab.com/qnx/projects/hardware-component-samples/-/tree/main
- 🔎 QNX blog about the samples: https://devblog.qnx.com/sample-code-for-hardware-components-on-qnx-pi/
- 🔎 Sample apps: https://gitlab.com/qnx/sample-apps
- 🔎 Official GitHub organisation: https://github.com/qnx
- 🔎 6-DOF robot arm with gamepad on Pi 4/5 (ROS 2, QNX 8.0), in the qnx organisation.

## 5. Codelabs

- 🔎 **QNX Codelabs** — https://qnx.github.io/codelabs/ (repo: https://github.com/qnx/codelabs). Pi 5 topics found:
  - Multiple camera sources on Pi 5 (QNX 8.0).
  - Camera app with MediaPipe and native QNX APIs.
  - Face detection with Camera Module 3 (prebuilt MediaPipe).
  - NVMe SSD storage on Pi 5: https://qnx.github.io/codelabs/rpi5-using-nvme-ssd/index.html
  - Mender client (OTA updates) on Pi 5.
  - Note: the codelabs home page did not show the list when read; check on the site.

## 6. Connectivity, network and SSH

- 🔎 Outbound SSH via relay on a headless QNX 8 Pi 5 over Wi-Fi: https://github.com/lancestreuber/qnx-pi-headless-relay
- 🔎 Wi-Fi: edit `wpa_supplicant.conf` on the microSD; connect by IP or `.local`.
- ❌ No verified `pkgin`/pkgsrc guide for QNX 8 on Pi 5. The ROS wiki shows pkgsrc bootstrapped by hand on QNX: https://wiki.ros.org/Installation/QNX

## 7. ROS 2 and robotics

- ✅ QNX-AI-workshop includes ROS 2 integration (colcon build).
- 🔎 Robot arm project in the qnx organisation (ROS 2 on Pi 4/5, QNX 8.0).
- 🔎 tailscale-rs fork for QNX 8.0 (Pi 4 and 5): https://github.com/Brisk4t/tailscale-rs-qnx
- Linux context only (not QNX): https://www.hackster.io/news/dr-footleg-s-guide-gets-your-ros-2-raspberry-pi-5-project-up-and-running-with-zero-fuss-cc889bdabe69

## 8. GPIO, I2C, SPI, cameras

- ✅ GPIO driver: `rpi_gpio` (`/dev/gpio`).
- ✅ The BSP includes I2C, SPI, serial and PCI drivers (section 2).
- 🔎 GPIO/sensor samples in C and Python (section 4).
- 🔎 Cameras: codelabs (section 5) and QNX-AI-workshop (section 4).
- ❌ No QNX-specific I2C/SPI codelab found; the SPI/I2C guides that appeared are for Linux.

## 9. General learning material

- 🔎 "QNX Book" by Elad Lahav (QNX 8.0, Pi 4 based): https://gitlab.com/elahav/qnx-rpi-book — https://elahav.gitlab.io/qnx-rpi-book/gettingstarted.html
- 🔎 Olof Åstrand's QNX on Pi 4 series (QEMU, device tree, framebuffer): https://olof-astrand.medium.com/exploring-qemu-and-qnx-on-the-raspberry-pi-4-using-the-device-tree-serial-ports-and-qemu-412211aa5ce6
- 🔎 Pi 4 boot analysis (BSP): https://huangweiliang.github.io/2026/02/03/QNX-Startup/
- 🔎 QNX developer blog: https://devblog.qnx.com/
- 🔎 QNX Everywhere release notes: https://www.qnx.com/developers/docs/qnxeverywhere/rel_notes.html
- 🔎 Third-party overview (low confidence, recommends Pi 4): https://pidora.ca/qnx-on-raspberry-pi-the-professional-grade-os-you-didnt-know-you-needed/

## 10. Community and support

- 🔎 QNX Everywhere Discord: https://discord.gg/Jj4EkkrFTT
- 🔎 Reddit: https://www.reddit.com/r/QNX/
- 🔎 QNX Everywhere blog: https://qnx.software/en/blog?type=qnx+everywhere

## 11. License

- SDP 8.0 is free for **non-commercial** use (register at https://www.qnx.com/getqnx). Commercial use requires a paid license. Check the terms before commercial use.

## Open gaps

- No verified official `pkgin` guide for QNX 8 on Pi 5.
- No verified QNX 8 I2C/SPI/GPIO codelab for Pi 5 (GPIO samples exist in the hardware repo).
- VS Code extension links should be confirmed on the Marketplace.
- QNX versions and release notes change often; check dates before following a procedure.
